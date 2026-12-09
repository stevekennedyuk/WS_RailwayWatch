#pragma once
#include <Arduino.h>
#include <Wire.h>
#include <time.h>
#include "WatchCore.h"
extern SemaphoreHandle_t boardBus;
class BusLock {
public:
 BusLock(){xSemaphoreTake(boardBus,portMAX_DELAY);}
 ~BusLock(){xSemaphoreGive(boardBus);}
};
inline bool rtcRead(uint32_t& epoch) {
 BusLock lock;
 Wire.beginTransmission(0x51);Wire.write(0x00);
 if(Wire.endTransmission(false)||Wire.requestFrom(uint8_t(0x51),uint8_t(1))!=1)return false;
 if(Wire.read()&0x22)return false; // stopped or 12-hour mode
 Wire.beginTransmission(0x51); Wire.write(0x04);
 if(Wire.endTransmission(false)!=0||Wire.requestFrom(uint8_t(0x51),uint8_t(7))!=7)return false;
 uint8_t b[7];for(auto &v:b)v=Wire.read();
 if(b[0]&0x80)return false; // oscillator-stop flag: do not trust retained time
 auto dec=[](uint8_t v)->int{return (v>>4)*10+(v&15);};
 if((b[0]&0x7f)>0x59||b[1]>0x59||b[2]>0x23||b[3]<1||b[3]>0x31||b[5]<1||b[5]>0x12)return false;
 for(int i: {0,1,2,3,5,6})if((b[i]&15)>9)return false;
 tm t={};t.tm_sec=dec(b[0]);t.tm_min=dec(b[1]);t.tm_hour=dec(b[2]);
 t.tm_mday=dec(b[3]);t.tm_mon=dec(b[5])-1;t.tm_year=dec(b[6])+100;
 // TZ is set to UTC at boot. Round-trip catches invalid calendar dates.
 tm original=t;time_t v=mktime(&t);
 if(v<railway::MinEpoch||v>railway::MaxEpoch||t.tm_mday!=original.tm_mday||t.tm_mon!=original.tm_mon)return false;
 epoch=uint32_t(v);return true;
}
inline bool rtcWrite(uint32_t epoch) {
 BusLock lock;time_t v=epoch;tm t;gmtime_r(&v,&t);
 auto bcd=[](int x)->uint8_t{return ((x/10)<<4)|(x%10);};
 // Stop oscillator while changing calendar, preserving other control bits.
 Wire.beginTransmission(0x51);Wire.write(0x00);
 if(Wire.endTransmission(false)||Wire.requestFrom(uint8_t(0x51),uint8_t(1))!=1)return false;
 uint8_t ctrl=Wire.read() & ~0x02; // use 24-hour mode
 auto control=[&](uint8_t c){Wire.beginTransmission(0x51);Wire.write(0x00);Wire.write(c);return Wire.endTransmission()==0;};
 if(!control(ctrl|0x20))return false;
 Wire.beginTransmission(0x51);Wire.write(0x04);
 uint8_t bytes[]={bcd(t.tm_sec),bcd(t.tm_min),bcd(t.tm_hour),bcd(t.tm_mday),uint8_t(t.tm_wday),bcd(t.tm_mon+1),bcd(t.tm_year-100)};
 Wire.write(bytes,sizeof(bytes));bool ok=Wire.endTransmission()==0;
 return control(ctrl&~0x20)&&ok;
}
