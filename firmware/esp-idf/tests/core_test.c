#include "watch_core.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint8_t pixel(const uint8_t *p,int x,int y){uint8_t v=p[y*200+x/2];return x%2?v&15:v>>4;}
int main(int argc,char **argv) {
    setenv("TZ","UTC0",1);tzset();
    uint8_t packet[20]={1};watch_put32(packet+1,1796818200);packet[5]=60;
    assert(watch_valid_packet(packet,7));assert(!watch_valid_packet(packet,6));assert(!watch_valid_packet(NULL,7));
    watch_put32(packet+1,0);assert(!watch_valid_packet(packet,7));
    watch_put32(packet+1,WATCH_MIN_EPOCH);packet[5]=0xff;packet[6]=0x7f;assert(!watch_valid_packet(packet,7));
    uint8_t seconds[]={3,2};assert(!watch_valid_packet(seconds,2));
    watch_notification_t n={0};uint8_t first[]={0x10,42,0,0,0,'H','e','l','l','o'};
    uint8_t next[]={0x11,42,0,0,0,' ','w','o','r','l','d'};
    assert(watch_notification_append(&n,first,sizeof(first)));assert(watch_notification_append(&n,next,sizeof(next)));
    assert(strcmp(n.text,"Hello world")==0);next[1]=43;assert(!watch_notification_append(&n,next,sizeof(next)));
    uint8_t chunk[20]={0x11,42};memset(chunk+5,'x',15);
    while(n.length+15<=120)assert(watch_notification_append(&n,chunk,20));
    size_t length=n.length;assert(!watch_notification_append(&n,chunk,20));assert(n.length==length);
    watch_refresh_t r={.automatic_ms=300000,.state_change_ms=60000};
    assert(watch_refresh_ready(&r,0,false,false));watch_refresh_submitted(&r,0);
    assert(!watch_refresh_ready(&r,59999,false,true));assert(watch_refresh_ready(&r,60000,false,true));
    assert(!watch_refresh_ready(&r,299999,false,false));assert(watch_refresh_ready(&r,300000,false,false));
    watch_refresh_request(&r);watch_refresh_request(&r);assert(!watch_refresh_ready(&r,1,true,false));
    assert(watch_refresh_ready(&r,2,false,false));watch_refresh_submitted(&r,2);assert(!watch_refresh_ready(&r,3,false,false));
    r.automatic_ms=0;assert(!watch_refresh_ready(&r,900000,false,false));
    r.automatic_ms=300000;watch_refresh_submitted(&r,0xfffffff0U);
    assert(!watch_refresh_ready(&r,20,false,false));assert(watch_refresh_ready(&r,(uint32_t)(0xfffffff0U+300000U),false,false));
    watch_face_t face={.valid=true,.show_seconds=true};watch_capture_local_time(&face,1709164800,0);
    assert(face.weekday==4&&face.day_of_month==29);watch_capture_local_time(&face,1709164800,-60);
    assert(face.weekday==3&&face.day_of_month==28&&face.hour==23);
    watch_capture_local_time(&face,1735686000,60);assert(face.weekday==3&&face.day_of_month==1&&face.hour==0);
    uint8_t registers[7];uint32_t decoded;
    const uint32_t epochs[]={WATCH_MIN_EPOCH,1709164800U,1735689600U,WATCH_MAX_EPOCH};
    for(size_t i=0;i<sizeof(epochs)/sizeof(epochs[0]);++i){assert(watch_rtc_encode(epochs[i],registers));assert(watch_rtc_decode(registers,&decoded));assert(decoded==epochs[i]);}
    registers[0]|=0x80;assert(!watch_rtc_decode(registers,&decoded));
    uint8_t invalid[]={0,0,0,0x30,5,0x02,0x24};assert(!watch_rtc_decode(invalid,&decoded)); // Feb 30
    invalid[3]=0x29;invalid[6]=0x23;assert(!watch_rtc_decode(invalid,&decoded)); // non-leap Feb 29
    invalid[6]=0xfa;assert(!watch_rtc_decode(invalid,&decoded));
    uint8_t *guard=malloc(WATCH_FRAME_BYTES+32);assert(guard);memset(guard,0xa5,WATCH_FRAME_BYTES+32);
    uint8_t *pixels=guard+16;
    face.hour=10;face.minute=8;face.second=37;face.weekday=3;face.day_of_month=9;
    watch_render(pixels,&face,0);
    assert(pixel(pixels,200,20)==0);assert(pixel(pixels,245,181)==0);assert(pixel(pixels,315,181)==0);
    for(int i=0;i<16;++i){assert(guard[i]==0xa5);assert(guard[WATCH_FRAME_BYTES+16+i]==0xa5);}
    for(int state=0;state<4;++state) {
        watch_face_t view=face;if(state==1){view.notification_id=1;memset(view.message,'W',120);view.message[120]=0;}
        if(state==2)view.valid=false;
        watch_render(pixels,&view,state==3?888888:0);
        for(int y=0;y<400;++y)for(int x=0;x<400;++x){uint8_t c=pixel(pixels,x,y);assert(c==0||c==1||c==3);if(!watch_inside_dial(x,y))assert(c==1);}
    }
    if(argc>1) {
        watch_render(pixels,&face,0);FILE *out=fopen(argv[1],"wb");assert(out);fprintf(out,"P6\n400 400\n255\n");
        for(int y=0;y<400;++y)for(int x=0;x<400;++x){uint8_t c=pixel(pixels,x,y);uint8_t rgb[]={c==0?0:c==3?218:255,c==1?255:0,c==1?255:0};
            if(!watch_inside_dial(x,y))rgb[0]=rgb[1]=rgb[2]=232;fwrite(rgb,1,3,out);}
        fclose(out);
    }
    free(guard);puts("C tests passed: protocol, assembly, refresh, RTC validity/rollover, calendar, round layouts and framebuffer guards.");
}
