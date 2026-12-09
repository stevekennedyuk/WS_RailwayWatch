#include "watch_core.h"
#include <string.h>
uint32_t watch_le32(const uint8_t *p) {
    return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);
}
int16_t watch_le16(const uint8_t *p){return (int16_t)((uint16_t)p[0]|((uint16_t)p[1]<<8));}
void watch_put32(uint8_t *p,uint32_t value){for(int i=0;i<4;++i)p[i]=(uint8_t)(value>>(8*i));}
bool watch_valid_offset(int16_t offset){return offset>=-720&&offset<=840;}
bool watch_valid_packet(const uint8_t *p,size_t n) {
    if(!p||!n||n>20)return false;
    switch(p[0]) {
    case 1:return n==7&&watch_le32(p+1)>=WATCH_MIN_EPOCH&&watch_le32(p+1)<=WATCH_MAX_EPOCH&&watch_valid_offset(watch_le16(p+5));
    case 2:return n==3&&watch_valid_offset(watch_le16(p+1));
    case 3:return n==2&&p[1]<=1;
    case 0x10:case 0x11:
        if(n<6||!watch_le32(p+1))return false;
        for(size_t i=5;i<n;++i)if(p[i]<32||p[i]>126)return false;
        return true;
    case 0x12:case 0x13:return n==5&&watch_le32(p+1)!=0;
    default:return false;
    }
}
bool watch_notification_append(watch_notification_t *n,const uint8_t *p,size_t length) {
    if(!watch_valid_packet(p,length)||(p[0]!=0x10&&p[0]!=0x11))return false;
    if(p[0]==0x10){n->id=watch_le32(p+1);n->length=0;n->text[0]=0;}
    if(n->id!=watch_le32(p+1)||n->length+length-5>120)return false;
    memcpy(n->text+n->length,p+5,length-5);n->length+=length-5;n->text[n->length]=0;return true;
}
void watch_capture_local_time(watch_face_t *face,time_t utc,int16_t offset) {
    time_t local=utc+(int32_t)offset*60;struct tm date={0};gmtime_r(&local,&date);
    face->hour=date.tm_hour;face->minute=date.tm_min;face->second=date.tm_sec;
    face->weekday=date.tm_wday;face->day_of_month=date.tm_mday;
}
bool watch_refresh_ready(const watch_refresh_t *r,uint32_t now,bool busy,bool changed) {
    if(busy)return false;
    uint32_t elapsed=now-r->last_started;
    return !r->started||r->button_pending||(r->automatic_ms&&elapsed>=r->automatic_ms)||(changed&&elapsed>=r->state_change_ms);
}
void watch_refresh_request(watch_refresh_t *r){r->button_pending=true;}
void watch_refresh_submitted(watch_refresh_t *r,uint32_t now){r->started=true;r->last_started=now;r->button_pending=false;}
static int decimal(uint8_t value){return (value>>4)*10+(value&15);}
static uint8_t bcd(int value){return (uint8_t)(((value/10)<<4)|(value%10));}
bool watch_rtc_decode(const uint8_t b[7],uint32_t *epoch) {
    if((b[0]&0x80)||b[0]>0x59||b[1]>0x59||b[2]>0x23||b[3]<1||b[3]>0x31||b[4]>6||b[5]<1||b[5]>0x12)return false;
    const int indices[]={0,1,2,3,5,6};
    for(size_t i=0;i<sizeof(indices)/sizeof(indices[0]);++i)
        if((b[indices[i]]&15)>9||(b[indices[i]]>>4)>9)return false;
    struct tm date={0};date.tm_sec=decimal(b[0]);date.tm_min=decimal(b[1]);date.tm_hour=decimal(b[2]);
    date.tm_mday=decimal(b[3]);date.tm_mon=decimal(b[5])-1;date.tm_year=decimal(b[6])+100;
    // Firmware sets TZ=UTC0 before this function. Host tests do likewise.
    struct tm original=date;time_t value=mktime(&date);
    if(value<WATCH_MIN_EPOCH||value>WATCH_MAX_EPOCH||date.tm_mday!=original.tm_mday||date.tm_mon!=original.tm_mon)return false;
    *epoch=(uint32_t)value;return true;
}
bool watch_rtc_encode(uint32_t epoch,uint8_t b[7]) {
    if(epoch<WATCH_MIN_EPOCH||epoch>WATCH_MAX_EPOCH)return false;
    time_t value=epoch;struct tm date={0};gmtime_r(&value,&date);
    b[0]=bcd(date.tm_sec);b[1]=bcd(date.tm_min);b[2]=bcd(date.tm_hour);b[3]=bcd(date.tm_mday);
    b[4]=date.tm_wday;b[5]=bcd(date.tm_mon+1);b[6]=bcd(date.tm_year-100);return true;
}
