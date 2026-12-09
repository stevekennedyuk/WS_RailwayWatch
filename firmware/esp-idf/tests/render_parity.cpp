#include "watch_core.h"
#include "WatchCore.h"
#include "RefreshPolicy.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>
int main() {
    std::vector<uint8_t> cpp(WATCH_FRAME_BYTES),c(WATCH_FRAME_BYTES);
    for(int state=0;state<8;++state) {
        railway::Face legacy;legacy.valid=state!=0;legacy.hour=state==4?3:10;
        legacy.minute=state==4?15:8;legacy.second=state==4?15:37;legacy.weekday=state%7;
        legacy.dayOfMonth=state==7?31:9;legacy.showSeconds=state!=5;
        if(state==2||state==6){legacy.notificationId=42;memset(legacy.message,'W',120);legacy.message[120]=0;}
        watch_face_t face={};face.valid=legacy.valid;face.hour=legacy.hour;face.minute=legacy.minute;face.second=legacy.second;
        face.weekday=legacy.weekday;face.day_of_month=legacy.dayOfMonth;face.show_seconds=legacy.showSeconds;
        face.notification_id=legacy.notificationId;memcpy(face.message,legacy.message,sizeof(face.message));
        railway::Canvas canvas(cpp.data());canvas.draw(legacy);if(state==3||state==6)canvas.pairing(888888);
        watch_render(c.data(),&face,state==3||state==6?888888:0);
        if(c!=cpp){fprintf(stderr,"Renderer differs in state %d\n",state);return 1;}
    }
    uint32_t random=123456;uint8_t bytes[32]={};
    for(int i=0;i<10000;++i){for(auto &byte:bytes){random=random*1664525U+1013904223U;byte=random>>24;}
        size_t length=i%25;assert(watch_valid_packet(bytes,length)==railway::validPacket(bytes,length));}
    puts("Parity passed: 8 complete C/C++ framebuffer comparisons and 10,000 packet-validation comparisons.");
}
