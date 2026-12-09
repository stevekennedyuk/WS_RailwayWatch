#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include "sdkconfig.h"
#include "esp_err.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "watch_core.h"
#include "watch_board.h"
#include "watch_ble.h"
#include "EPD_1in69e.h"

static const char *TAG="watch";
static QueueHandle_t commands,frames;
static nvs_handle_t preferences;
static atomic_uchar display_state;
static bool time_valid,show_seconds=true;
static int16_t utc_offset;
static watch_face_t face;
static watch_notification_t staging;
static uint32_t sequence;
static uint8_t last_opcode,last_result;
typedef struct {watch_face_t face;uint32_t pairing_code;} frame_t;
static watch_refresh_t refresh={.automatic_ms=CONFIG_WATCH_AUTOMATIC_REFRESH_SECONDS*1000U,
    .state_change_ms=CONFIG_WATCH_STATE_CHANGE_REFRESH_SECONDS*1000U};

static void publish_status(void) {
    uint8_t bytes[20]={1,last_opcode,last_result,
        (time_valid?1:0)|(watch_ble_connected()?2:0)|(watch_ble_pairing_open()?4:0)|(show_seconds?8:0)};
    watch_put32(bytes+4,sequence);watch_put32(bytes+8,time_valid?(uint32_t)time(NULL):0);
    bytes[12]=(uint8_t)utc_offset;bytes[13]=(uint16_t)utc_offset>>8;
    bytes[14]=atomic_load(&display_state);bytes[15]=CONFIG_WATCH_STATE_CHANGE_REFRESH_SECONDS;
    watch_put32(bytes+16,face.notification_id);watch_ble_update_status(bytes);
}
static void set_clock(uint32_t epoch) {
    struct timeval now={.tv_sec=(time_t)epoch};ESP_ERROR_CHECK(settimeofday(&now,NULL)==0?ESP_OK:ESP_FAIL);
    time_valid=true;
}
static bool save_offset(int16_t value) {
    esp_err_t error=nvs_set_i16(preferences,"offset",value);
    if(error==ESP_OK)error=nvs_commit(preferences);
    if(error!=ESP_OK){ESP_LOGE(TAG,"Save offset: %s",esp_err_to_name(error));last_result=5;return false;}
    utc_offset=value;return true;
}
static bool apply_command(const watch_packet_t *packet) {
    ++sequence;last_opcode=packet->size?packet->data[0]:0;last_result=0;
    if(!watch_valid_packet(packet->data,packet->size)){last_result=1;return false;}
    const uint8_t *bytes=packet->data;
    switch(bytes[0]) {
    case 1:
        if(!watch_board_rtc_write(watch_le32(bytes+1))){last_result=3;return false;}
        set_clock(watch_le32(bytes+1));save_offset(watch_le16(bytes+5));return true;
    case 2:return save_offset(watch_le16(bytes+1));
    case 3: {
        esp_err_t error=nvs_set_u8(preferences,"seconds",bytes[1]);
        if(error==ESP_OK)error=nvs_commit(preferences);
        if(error!=ESP_OK){last_result=5;ESP_LOGE(TAG,"Save seconds preference: %s",esp_err_to_name(error));return false;}
        show_seconds=bytes[1]!=0;return true;
    }
    case 0x10:case 0x11:
        if(!watch_notification_append(&staging,bytes,packet->size))last_result=4;
        return false;
    case 0x12:
        if(staging.id!=watch_le32(bytes+1)||!staging.length){last_result=4;return false;}
        face.notification_id=staging.id;memcpy(face.message,staging.text,sizeof(face.message));
        memset(&staging,0,sizeof(staging));return true;
    case 0x13:
        if(face.notification_id!=watch_le32(bytes+1)){last_result=4;return false;}
        face.notification_id=0;face.message[0]=0;return true;
    default:return false;
    }
}
static void display_task(void *arg) {
    (void)arg;uint8_t *pixels=NULL;frame_t frame;
    for(;;) {
        xQueueReceive(frames,&frame,portMAX_DELAY);atomic_store(&display_state,1);
        if(!pixels)pixels=heap_caps_malloc(WATCH_FRAME_BYTES,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
        if(!pixels)pixels=heap_caps_malloc(WATCH_FRAME_BYTES,MALLOC_CAP_8BIT);
        if(!pixels){ESP_LOGE(TAG,"Framebuffer allocation failed");atomic_store(&display_state,2);continue;}
        watch_render(pixels,&frame.face,frame.pairing_code);
        bool ok=EPD_1IN69E_Init(0xff);
        if(ok){EPD_1IN69E_Display(pixels);ok=EPD_1IN69E_Healthy();}
        EPD_1IN69E_Sleep();ok=ok&&EPD_1IN69E_Healthy();
        atomic_store(&display_state,ok?0:2);
    }
}
void app_main(void) {
    setenv("TZ","UTC0",1);tzset();
    // Preserve preferences/bonds on initialization errors instead of silently erasing NVS.
    ESP_ERROR_CHECK(nvs_flash_init());ESP_ERROR_CHECK(nvs_open("railway",NVS_READWRITE,&preferences));
    if(nvs_get_i16(preferences,"offset",&utc_offset)!=ESP_OK||!watch_valid_offset(utc_offset))utc_offset=0;
    uint8_t saved_seconds=1;nvs_get_u8(preferences,"seconds",&saved_seconds);show_seconds=saved_seconds!=0;
    ESP_ERROR_CHECK(watch_board_init());
    uint32_t epoch;if(watch_board_rtc_read(&epoch))set_clock(epoch);
    commands=xQueueCreate(8,sizeof(watch_packet_t));frames=xQueueCreate(1,sizeof(frame_t));
    ESP_ERROR_CHECK(commands&&frames?ESP_OK:ESP_ERR_NO_MEM);
    publish_status();ESP_ERROR_CHECK(watch_ble_start(commands));
    ESP_ERROR_CHECK(xTaskCreatePinnedToCore(display_task,"watch_display",6144,NULL,1,NULL,1)==pdPASS?ESP_OK:ESP_ERR_NO_MEM);
    ESP_LOGI(TAG,"KEY: press to refresh/dismiss; hold 2 seconds to pair");
    bool dirty=true,held=false,was_down=false,was_pairing=false;uint32_t pressed_at=0,last_status=0;
    for(;;) {
        uint32_t now=watch_millis();bool down=watch_board_key_down();
        if(down&&!was_down){pressed_at=now;held=false;}
        if(down&&!held&&(uint32_t)(now-pressed_at)>=2000) {
            held=true;watch_ble_open_pairing();dirty=true;watch_refresh_request(&refresh);
        }
        if(!down&&was_down&&!held&&(uint32_t)(now-pressed_at)>=40) {
            face.notification_id=0;face.message[0]=0;dirty=true;watch_refresh_request(&refresh);
        }
        was_down=down;
        bool pairing=watch_ble_pairing_open();
        if(was_pairing!=pairing){was_pairing=pairing;dirty=true;}
        watch_packet_t packet;
        while(xQueueReceive(commands,&packet,0)==pdTRUE){dirty=apply_command(&packet)||dirty;publish_status();}
        if(watch_ble_take_overflow()){++sequence;last_opcode=0;last_result=2;publish_status();}
        if((uint32_t)(now-last_status)>=5000){last_status=now;publish_status();}
        if(watch_refresh_ready(&refresh,now,atomic_load(&display_state)==1,dirty)) {
            face.valid=time_valid;face.show_seconds=show_seconds;
            if(time_valid)watch_capture_local_time(&face,time(NULL),utc_offset);
            frame_t frame={.face=face,.pairing_code=pairing?watch_ble_pairing_code():0};
            atomic_store(&display_state,1);xQueueOverwrite(frames,&frame);
            watch_refresh_submitted(&refresh,now);dirty=false;
        }
        watch_delay_ms(10);
    }
}
