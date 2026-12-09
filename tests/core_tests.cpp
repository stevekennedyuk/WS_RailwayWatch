#include "WatchCore.h"
#include "RefreshPolicy.h"
#include <assert.h>
#include <stdio.h>
#include <vector>
using namespace railway;
static uint8_t at(const std::vector<uint8_t>& b,int x,int y){auto v=b[y*200+x/2];return x%2?v&15:v>>4;}
int main(int argc,char** argv) {
 // Occasional automatic refresh, explicit button override, and coalescing.
 RefreshPolicy refresh(300000,60000);
 assert(refresh.ready(0,false,false));refresh.submitted(0);
 assert(!refresh.ready(59999,false,true));
 assert(refresh.ready(60000,false,true));
 assert(!refresh.ready(299999,false,false));
 assert(refresh.ready(300000,false,false));
 refresh.requestButton();assert(!refresh.ready(1,true,false));
 refresh.requestButton();assert(refresh.ready(2,false,false));refresh.submitted(2);
 assert(!refresh.ready(3,false,false));
 RefreshPolicy manual(0,60000);manual.submitted(1);
 assert(!manual.ready(900000,false,false));
 manual.requestButton();assert(manual.ready(900000,false,false));
 RefreshPolicy rollover(300000,60000);rollover.submitted(0xfffffff0U);
 assert(!rollover.ready(20,false,false));
 assert(rollover.ready(uint32_t(0xfffffff0U+300000U),false,false));
 uint8_t t[7]={1};put32(t+1,1796818200);t[5]=60;
 assert(validPacket(t,7));assert(!validPacket(t,6));
 put32(t+1,0);assert(!validPacket(t,7));
 put32(t+1,MinEpoch);t[5]=0xff;t[6]=0x7f;assert(!validPacket(t,7));
 uint8_t offset[]={2,0x3c,0};assert(validPacket(offset,3));
 uint8_t seconds[]={3,2};assert(!validPacket(seconds,2));
 Notification n;
 uint8_t first[]={0x10,42,0,0,0,'H','e','l','l','o'};
 assert(n.append(first,sizeof(first)));
 uint8_t next[]={0x11,42,0,0,0,' ','w','o','r','l','d'};
 assert(n.append(next,sizeof(next)));assert(strcmp(n.text,"Hello world")==0);
 next[1]=43;assert(!n.append(next,sizeof(next)));assert(strcmp(n.text,"Hello world")==0);
 next[1]=42;next[5]=0;assert(!validPacket(next,sizeof(next)));
 uint8_t chunk[20]={0x11,42};memset(chunk+5,'x',15);
 while(n.length+15<=120)assert(n.append(chunk,20));
 size_t length=n.length;assert(!n.append(chunk,20));assert(n.length==length);
 assert(!validPacket(chunk,21));assert(!validPacket(chunk,0));
 // Guard framebuffer against clipping writes, and inspect face geometry/palette.
 std::vector<uint8_t> guarded(FrameBytes+32,0xa5);
 Canvas c(guarded.data()+16);c.clear();c.pixel(-1,0,Red);c.pixel(400,0,Red);c.pixel(0,400,Red);
 c.pixel(0,0,Red);assert(guarded[16]==0x11);
 c.pixel(200,200,Red);c.pixel(201,200,Black);assert(guarded[16+200*200+100]==0x30);
 // Calendar follows local midnight, including leap day and year rollover.
 Face calendar;captureLocalTime(calendar,1709164800,0); // 2024-02-29 00:00 UTC
 assert(calendar.weekday==4&&calendar.dayOfMonth==29&&calendar.hour==0);
 captureLocalTime(calendar,1709164800,-60);
 assert(calendar.weekday==3&&calendar.dayOfMonth==28&&calendar.hour==23);
 captureLocalTime(calendar,1709251200,0); // 2024-03-01
 assert(calendar.weekday==5&&calendar.dayOfMonth==1);
 captureLocalTime(calendar,1735689600,-60); // 2025-01-01 UTC, still Dec 31 locally
 assert(calendar.weekday==2&&calendar.dayOfMonth==31&&calendar.hour==23);
 captureLocalTime(calendar,1735686000,60); // local Jan 1, 2025
 assert(calendar.weekday==3&&calendar.dayOfMonth==1&&calendar.hour==0);
 Face face;face.valid=true;face.hour=10;face.minute=10;face.second=30;
 face.weekday=3;face.dayOfMonth=9;c.draw(face);
 for(int i=0;i<16;++i){assert(guarded[i]==0xa5);assert(guarded[FrameBytes+16+i]==0xa5);}
 std::vector<uint8_t> frame(guarded.begin()+16,guarded.end()-16);
 assert(at(frame,200,20)==Black);assert(at(frame,200,45)==Black);
 assert(at(frame,20,200)==Black);
 assert(at(frame,362,200)==White&&at(frame,370,200)==Black); // calendar / short 3 markerassert(at(frame,200,343)==Red);
 assert(at(frame,0,0)==White);
 assert(at(frame,245,181)==Black&&at(frame,309,218)==Black);
 assert(at(frame,315,181)==Black&&at(frame,357,218)==Black);
 assert(at(frame,312,200)==White); // gap between the two boxes
 assert(at(frame,246,217)==White); // white aperture interior
 size_t red=0,black=0;
 for(int y=0;y<400;++y)for(int x=0;x<400;++x){auto v=at(frame,x,y);assert(v==Black||v==White||v==Red);red+=v==Red;black+=v==Black;}
 assert(red>700&&black>8000);
 // Check every overlay, including a maximum-length message, against round glass.
 auto roundLayout=[&](){
  for(int y=0;y<400;++y)for(int x=0;x<400;++x)
   if(!insideDial(x,y)){uint8_t value=guarded[16+y*200+x/2];assert((x%2?value&15:value>>4)==White);}
 };
 roundLayout();
 Face message=face;message.notificationId=42;memset(message.message,'W',120);message.message[120]=0;
 c.draw(message);roundLayout();
 c.pairing(888888);roundLayout();
 // Every weekday and date fits; even hands passing over the windows remain clipped.
 for(int day=1;day<=31;++day){Face dateFace=face;dateFace.weekday=day%7;dateFace.dayOfMonth=day;
  dateFace.hour=3;dateFace.minute=15;dateFace.second=15;c.draw(dateFace);roundLayout();}
 Face unset;c.draw(unset);roundLayout();
 c.draw(face);
 // Preview matches the reference's hand separation, while calendar remains current-style.
 Face preview=face;preview.minute=8;preview.second=37;c.draw(preview);
 frame.assign(guarded.begin()+16,guarded.end()-16);
 if(argc>1){FILE* f=fopen(argv[1],"wb");assert(f);fprintf(f,"P6\n400 400\n255\n");
  for(int y=0;y<400;++y)for(int x=0;x<400;++x){uint8_t v=at(frame,x,y);uint8_t rgb[3]={uint8_t(v==Black?0:v==Red?218:255),uint8_t(v==White?255:0),uint8_t(v==White?255:0)};if(!insideDial(x,y))rgb[0]=rgb[1]=rgb[2]=232;fwrite(rgb,1,3,f);}fclose(f);}
 puts("Passed: refresh scheduling, BLE validation, notification assembly, bounds, local calendar rollover, day/date windows, round-screen overlays, dial geometry and palette.");
}
