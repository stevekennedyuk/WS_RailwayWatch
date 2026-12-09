#include <Arduino.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLE2902.h>
#include <BLESecurity.h>
#include <Preferences.h>
#include <esp_gap_ble_api.h>
#include <esp_system.h>
#include <sys/time.h>
#include <atomic>
#include "EPD_1in69e.h"
#include "Board.h"
#include "WatchConfig.h"
#include "RefreshPolicy.h"

constexpr char ServiceUuid[]="f9ba1000-8c7d-4f7e-9a31-2ba9d5016900";
constexpr char CommandUuid[]="f9ba1001-8c7d-4f7e-9a31-2ba9d5016900";
constexpr char StatusUuid[]="f9ba1002-8c7d-4f7e-9a31-2ba9d5016900";
railway::RefreshPolicy refresh(railway::AutomaticRefreshMs,railway::StateChangeRefreshMs);
SemaphoreHandle_t boardBus;
QueueHandle_t commands, frames;
BLECharacteristic* statusCharacteristic;
BLEServer* server;
Preferences prefs;
std::atomic<bool> connected{false}, authenticated{false}, dropped{false}, trustedPeer{false};
std::atomic<uint32_t> pairingUntil{0}, pairingCode{0};
std::atomic<uint8_t> displayState{0}; // 0 idle, 1 busy, 2 failed
struct Packet {uint8_t size;uint8_t data[20];};
struct Frame {railway::Face face;uint32_t code;};
bool timeValid=false, showSeconds=true;
int16_t utcOffset=0;
railway::Notification staging;
railway::Face face;
uint32_t sequence=0;
uint8_t lastOpcode=0,lastResult=0;
bool pairingOpen(){return int32_t(pairingUntil.load()-millis())>0;}

bool bonded(const esp_bd_addr_t address) {
 int count=esp_ble_get_bond_device_num();
 if(count<=0)return false;
 auto* list=static_cast<esp_ble_bond_dev_t*>(malloc(count*sizeof(esp_ble_bond_dev_t)));
 if(!list)return false;
 bool found=false;
 if(esp_ble_get_bond_device_list(&count,list)==ESP_OK)
  for(int i=0;i<count;++i)if(memcmp(list[i].bd_addr,address,6)==0)found=true;
 free(list);return found;
}
class Security:public BLESecurityCallbacks {
 uint32_t onPassKeyRequest() override{return pairingCode;}
 void onPassKeyNotify(uint32_t code) override{Serial.printf("Pairing passkey: %06lu\n",(unsigned long)code);}
 bool onConfirmPIN(uint32_t) override{return false;} // display-only, never auto-confirm comparison
 bool onSecurityRequest() override{return pairingOpen()||trustedPeer;}
 void onAuthenticationComplete(esp_ble_auth_cmpl_t result) override {
  authenticated=result.success;
  if(!result.success)server->disconnect(server->getConnId());
 }
};
class ServerEvents:public BLEServerCallbacks {
 void onConnect(BLEServer* s,esp_ble_gatts_cb_param_t* param) override {
  connected=true;authenticated=false;trustedPeer=bonded(param->connect.remote_bda);
  if(!pairingOpen()&&!trustedPeer){s->disconnect(param->connect.conn_id);return;}
  esp_ble_set_encryption(param->connect.remote_bda,ESP_BLE_SEC_ENCRYPT_MITM);
 }
 void onDisconnect(BLEServer*) override {connected=false;authenticated=false;trustedPeer=false;BLEDevice::startAdvertising();}
};
class Commands:public BLECharacteristicCallbacks {
 void onWrite(BLECharacteristic* c) override {
  if(!authenticated)return;
  auto value=c->getValue();Packet p={};
  if(value.length()<=20){p.size=value.length();memcpy(p.data,value.c_str(),p.size);}
  if(xQueueSend(commands,&p,0)!=pdTRUE)dropped=true;
 }
};
void startBluetooth() {
 BLEDevice::init("Railway Watch");
 BLEDevice::setEncryptionLevel(ESP_BLE_SEC_ENCRYPT_MITM);
 BLEDevice::setSecurityCallbacks(new Security());
 auto* security=new BLESecurity();
 security->setAuthenticationMode(ESP_LE_AUTH_REQ_SC_MITM_BOND);
 security->setCapability(ESP_IO_CAP_OUT);
 security->setInitEncryptionKey(ESP_BLE_ENC_KEY_MASK|ESP_BLE_ID_KEY_MASK);
 security->setRespEncryptionKey(ESP_BLE_ENC_KEY_MASK|ESP_BLE_ID_KEY_MASK);
 pairingCode=100000+(esp_random()%900000);
 security->setStaticPIN(pairingCode);
 server=BLEDevice::createServer();server->setCallbacks(new ServerEvents());
 auto* service=server->createService(ServiceUuid);
 auto* rx=service->createCharacteristic(CommandUuid,BLECharacteristic::PROPERTY_WRITE);
 rx->setAccessPermissions(ESP_GATT_PERM_WRITE_ENC_MITM);rx->setCallbacks(new Commands());
 statusCharacteristic=service->createCharacteristic(StatusUuid,BLECharacteristic::PROPERTY_READ|BLECharacteristic::PROPERTY_NOTIFY);
 statusCharacteristic->setAccessPermissions(ESP_GATT_PERM_READ_ENC_MITM);
 auto* cccd=new BLE2902();
 cccd->setAccessPermissions(ESP_GATT_PERM_READ_ENC_MITM|ESP_GATT_PERM_WRITE_ENC_MITM);
 statusCharacteristic->addDescriptor(cccd);
 service->start();
 auto* advertising=BLEDevice::getAdvertising();
 advertising->addServiceUUID(ServiceUuid);advertising->setScanResponse(true);
 BLEDevice::startAdvertising();
}
void publishStatus() {
 uint8_t out[20]={1,lastOpcode,lastResult,uint8_t((timeValid?1:0)|(connected?2:0)|(pairingOpen()?4:0)|(showSeconds?8:0))};
 railway::put32(out+4,sequence);
 railway::put32(out+8,timeValid?uint32_t(time(nullptr)):0);
 out[12]=utcOffset&255;out[13]=uint16_t(utcOffset)>>8;
 out[14]=displayState;out[15]=railway::StateChangeRefreshMs/1000;railway::put32(out+16,face.notificationId);
 statusCharacteristic->setValue(out,sizeof(out));
 if(connected&&authenticated)statusCharacteristic->notify();
}
void setSystemClock(uint32_t epoch){timeval tv={time_t(epoch),0};settimeofday(&tv,nullptr);timeValid=true;}
// Only the display task touches the framebuffer and panel. I2C power accesses
// share boardBus with the RTC. BLE never waits for a display operation.
void displayTask(void*) {
 auto* pixels=static_cast<uint8_t*>(ps_malloc(railway::FrameBytes));
 if(!pixels)pixels=static_cast<uint8_t*>(malloc(railway::FrameBytes));
 if(!pixels){displayState=2;vTaskDelete(nullptr);return;}
 railway::Canvas canvas(pixels);Frame snapshot;
 for(;;) {
  xQueueReceive(frames,&snapshot,portMAX_DELAY);displayState=1;
  canvas.draw(snapshot.face);
  if(snapshot.code)canvas.pairing(snapshot.code);
  bool ok=EPD_1IN69E_Init(0xff);
  if(ok){EPD_1IN69E_Display(pixels);ok=EPD_1IN69E_Healthy();}
  EPD_1IN69E_Sleep();displayState=ok?0:2;
 }
}
// Results: 0 OK, 1 invalid, 2 queue overflow, 3 RTC I/O, 4 notification state.
bool apply(const Packet& p) {
 ++sequence;lastOpcode=p.size?p.data[0]:0;lastResult=0;
 if(!railway::validPacket(p.data,p.size)){lastResult=1;return false;}
 const uint8_t* b=p.data;
 switch(b[0]) {
 case 1:
  if(!rtcWrite(railway::le32(b+1))){lastResult=3;return false;}
  setSystemClock(railway::le32(b+1));utcOffset=railway::le16(b+5);prefs.putShort("offset",utcOffset);return true;
 case 2:utcOffset=railway::le16(b+1);prefs.putShort("offset",utcOffset);return true;
 case 3:showSeconds=b[1];prefs.putBool("seconds",showSeconds);return true;
 case 0x10:case 0x11:
  if(!staging.append(b,p.size))lastResult=4;
  return false;
 case 0x12:
  if(staging.id!=railway::le32(b+1)||!staging.length){lastResult=4;return false;}
  face.notificationId=staging.id;memcpy(face.message,staging.text,sizeof(face.message));
  staging={};return true;
 case 0x13:
  if(face.notificationId!=railway::le32(b+1)){lastResult=4;return false;}
  face.notificationId=0;face.message[0]=0;return true;
 }
 return false;
}
void setup() {
 boardBus=xSemaphoreCreateMutex();commands=xQueueCreate(8,sizeof(Packet));frames=xQueueCreate(1,sizeof(Frame));
 if(!boardBus||!commands||!frames)abort();
 DEV_Module_Init();pinMode(1,INPUT_PULLUP);
 setenv("TZ","UTC0",1);tzset();
 prefs.begin("railway",false);utcOffset=prefs.getShort("offset",0);
 if(!railway::validOffset(utcOffset))utcOffset=0;
 showSeconds=prefs.getBool("seconds",true);
 uint32_t epoch;if(rtcRead(epoch))setSystemClock(epoch);
 startBluetooth();
 if(xTaskCreatePinnedToCore(displayTask,"display",6144,nullptr,1,nullptr,1)!=pdPASS)abort();
 Serial.println("Hold KEY for 2 seconds to pair. Short press refreshes the dial and dismisses a notification.");
}
void loop() {
 static bool dirty=true, held=false, wasDown=false;
 static uint32_t pressedAt=0,lastStatus=0;
 static bool wasPairing=false;
 uint32_t now=millis();bool down=digitalRead(1)==LOW;
 if(down&&!wasDown){pressedAt=now;held=false;}
 if(down&&!held&&now-pressedAt>=2000) {
  held=true;pairingUntil=now+120000;dirty=true;refresh.requestButton();
  Serial.printf("Pairing open for 120 seconds. Passkey %06lu\n",(unsigned long)pairingCode.load());
 }
 if(!down&&wasDown&&!held&&now-pressedAt>=40) {
  face.notificationId=0;face.message[0]=0;dirty=true;refresh.requestButton();
 }
 wasDown=down;
 if(wasPairing!=pairingOpen()){wasPairing=pairingOpen();dirty=true;}
 Packet p;
 while(xQueueReceive(commands,&p,0)==pdTRUE){dirty=apply(p)||dirty;publishStatus();}
 if(dropped.exchange(false)){++sequence;lastOpcode=0;lastResult=2;publishStatus();}
 if(now-lastStatus>=5000){lastStatus=now;publishStatus();}
 // Button requests coalesce while busy, then capture the latest time on submission.
 if(refresh.ready(now,displayState==1,dirty)) {
  face.valid=timeValid;face.showSeconds=showSeconds;
  if(timeValid) {
   time_t local=time(nullptr)+int32_t(utcOffset)*60;tm t;gmtime_r(&local,&t);
   face.hour=t.tm_hour;face.minute=t.tm_min;face.second=t.tm_sec;
  }
  Frame f={face,pairingOpen()?pairingCode.load():0};
  displayState=1; // Reserve worker before enqueueing, including its scheduling delay.
  xQueueOverwrite(frames,&f);
  refresh.submitted(now);dirty=false;
 }
 delay(10);
}
