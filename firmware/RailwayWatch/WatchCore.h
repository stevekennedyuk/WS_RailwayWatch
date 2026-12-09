#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <math.h>
#include <stdio.h>
#include <time.h>
#include "fonts.h"
#include "DialFont.h"

namespace railway {
constexpr int Width=400, Height=400, FrameBytes=80000;
// SPI storage is square; visible glass is circular. Keep a two-pixel inset.
constexpr int DialCenter=200, DialRadius=198;
inline bool insideDial(int x,int y) {
    const int dx=x-DialCenter,dy=y-DialCenter;
    return dx*dx+dy*dy<=DialRadius*DialRadius;
}
constexpr uint8_t Black=0, White=1, Red=3;
constexpr uint32_t MinEpoch=946684800U, MaxEpoch=4102444799U;
struct Face {
    uint8_t hour=10, minute=10, second=30;
    uint8_t weekday=0, dayOfMonth=1; // Sunday=0, matching tm_wday
    bool valid=false, showSeconds=true;
    uint32_t notificationId=0;
    char message[121]={};
};
inline void captureLocalTime(Face& face,time_t utc,int16_t offsetMinutes) {
    time_t local=utc+int32_t(offsetMinutes)*60;
    tm date={};gmtime_r(&local,&date);
    face.hour=date.tm_hour;face.minute=date.tm_min;face.second=date.tm_sec;
    face.weekday=date.tm_wday;face.dayOfMonth=date.tm_mday;
}
class Canvas {
    uint8_t* data;
public:
    explicit Canvas(uint8_t* p):data(p){}
    void clear(){ memset(data,0x11,FrameBytes); }
    void pixel(int x,int y,uint8_t c) {
        if(x<0||y<0||x>=Width||y>=Height||!insideDial(x,y))return;
        auto &b=data[y*200+x/2];
        b=(x&1)? uint8_t((b&0xf0)|c):uint8_t((b&0x0f)|(c<<4));
    }
    void circle(float cx,float cy,float radius,uint8_t c) {
        for(int y=int(cy-radius);y<=int(cy+radius+1);++y)
            for(int x=int(cx-radius);x<=int(cx+radius+1);++x)
                if((x-cx)*(x-cx)+(y-cy)*(y-cy)<=radius*radius)pixel(x,y,c);
    }
    // Flat-ended rectangular batons, clockwise from twelve.
    void baton(float angle,float inner,float outer,float width,uint8_t c) {
        float s=sinf(angle), co=cosf(angle);
        float reach=fmaxf(fabsf(inner),fabsf(outer))+width;
        for(int y=int(200-reach);y<=int(200+reach);++y)
            for(int x=int(200-reach);x<=int(200+reach);++x) {
                float dx=x-200,dy=y-200;
                float along=dx*s-dy*co, across=dx*co+dy*s;
                if(along>=inner&&along<=outer&&fabsf(across)<=width/2)pixel(x,y,c);
            }
    }
    void text(int x,int y,const char* value,int scale=1) {
        const int stride=(Font12.Width+7)/8;
        for(;*value;++value,x+=Font12.Width*scale) {
            unsigned char ch=*value;
            if(ch<32||ch>126)ch='?';
            const auto* glyph=Font12.table+(ch-32)*stride*Font12.Height;
            for(int row=0;row<Font12.Height;++row)
                for(int col=0;col<Font12.Width;++col)
                    if(glyph[row*stride+col/8]&(0x80>>(col%8)))
                        for(int dy=0;dy<scale;++dy)for(int dx=0;dx<scale;++dx)
                            pixel(x+col*scale+dx,y+row*scale+dy,Black);
        }
    }
    static int sansWidth(const char* value,int scale,int spacing) {
        const int count=int(strlen(value));return count?count*5*scale+(count-1)*spacing:0;
    }
    void sansText(int x,int y,const char* value,int scale,int spacing) {
        for(;*value;++value,x+=5*scale+spacing) {
            const uint8_t* glyph=dialGlyph(*value);if(!glyph)continue;
            for(int row=0;row<7;++row)for(int col=0;col<5;++col)
                if(glyph[row]&(1<<(4-col)))
                    for(int dy=0;dy<scale;++dy)for(int dx=0;dx<scale;++dx)
                        pixel(x+col*scale+dx,y+row*scale+dy,Black);
        }
    }
    void dialHeading() {
        // Reference proportions: wide-tracked heading, then a separate small rail line.
        sansText((Width-sansWidth("MONDAINE",2,3))/2,92,"MONDAINE",2,3);
        constexpr int badgeX=156,badgeY=115;
        for(int y=0;y<9;++y)for(int x=0;x<22;++x)pixel(badgeX+x,badgeY+y,Red);
        // Small railway emblem drawn in the same native panel palette.
        for(int x=4;x<18;++x)pixel(badgeX+x,badgeY+4,White);
        for(int y=1;y<8;++y)pixel(badgeX+11,badgeY+y,White);
        for(int i=0;i<3;++i) {
            pixel(badgeX+3+i,badgeY+4-i,White);pixel(badgeX+3+i,badgeY+4+i,White);
            pixel(badgeX+18-i,badgeY+4-i,White);pixel(badgeX+18-i,badgeY+4+i,White);
        }
        sansText(184,116,"SBB CFF FFS",1,1);
    }
    void centered(int y,const char* s){text((Width-int(strlen(s))*Font12.Width)/2,y,s);}
    void pairing(uint32_t code) {
        for(int y=250;y<315;++y)for(int x=75;x<325;++x)pixel(x,y,White);
        char label[20];snprintf(label,sizeof(label),"PAIR: %06lu",(unsigned long)code);
        centered(270,label);centered(290,"ENTER ON PHONE");
    }
    void calendar(const Face& f) {
        static const char* const days[]={"SUN","MON","TUE","WED","THU","FRI","SAT"};
        const char* day=f.valid&&f.weekday<7?days[f.weekday]:"---";
        char date[3]="--";
        if(f.valid&&f.dayOfMonth>=1&&f.dayOfMonth<=31)
            snprintf(date,sizeof(date),"%02u",unsigned(f.dayOfMonth));
        // Two independent apertures just inside the three o'clock baton.
        auto box=[&](int left,int right,const char* label) {
            constexpr int top=181,bottom=218,scale=3;
            for(int y=top;y<=bottom;++y)for(int x=left;x<=right;++x)
                pixel(x,y,(x==left||x==right||y==top||y==bottom)?Black:White);
            sansText((left+right+1-sansWidth(label,scale,3))/2,
                     (top+bottom+1-7*scale)/2,label,scale,3);
        };
        box(245,309,day);box(315,357,date);
    }
    void draw(const Face& f) {
        clear();
        constexpr float tau=6.28318530718f;
        for(int i=0;i<60;++i)
            baton(i*tau/60,i%5?178:(i==15?166:140),189,i%5?4:16,Black);
        dialHeading();
        calendar(f); // Physical-style windows sit beneath the moving hands.
        if(f.valid) {
            baton(((f.hour%12)+f.minute/60.f)*tau/12,-43,124,21,Black);
            baton((f.minute+f.second/60.f)*tau/60,-29,176,14,Black);
            circle(200,200,10,Black);
            if(f.showSeconds) {
                float a=f.second*tau/60;
                baton(a,-60,130,4,Red);
                circle(200+130*sinf(a),200-130*cosf(a),15,Red);
                circle(200,200,7,Red);
                circle(200,200,2,White);
                circle(200,200,1,Black);
            }
        } else centered(251,"SET TIME VIA BLE");
        if(f.notificationId) {
            // Compact notification card inside the lower dial; hands remain central.
            for(int y=260;y<335;++y)for(int x=76;x<324;++x)pixel(x,y,White);
            circle(91,277,4,Red);
            text(105,272,"NOTIFICATION");
            const size_t length=strlen(f.message);
            for(size_t row=0;row<4 && row*30<length;++row) {
                char line[31]={};
                size_t count=length-row*30;if(count>30)count=30;
                memcpy(line,f.message+row*30,count);centered(288+row*12,line);
            }
        }
    }
};
inline uint32_t le32(const uint8_t* p){return uint32_t(p[0])|(uint32_t(p[1])<<8)|(uint32_t(p[2])<<16)|(uint32_t(p[3])<<24);}
inline int16_t le16(const uint8_t* p){return int16_t(uint16_t(p[0])|(uint16_t(p[1])<<8));}
inline void put32(uint8_t* p,uint32_t v){for(int i=0;i<4;++i)p[i]=v>>(8*i);}
inline bool validOffset(int16_t v){return v>=-720&&v<=840;}
// MTU-23-safe protocol. Every command fits a 20-byte ATT value.
inline bool validPacket(const uint8_t* p,size_t n) {
    if(!n||n>20)return false;
    switch(p[0]) {
    case 1:return n==7&&le32(p+1)>=MinEpoch&&le32(p+1)<=MaxEpoch&&validOffset(le16(p+5));
    case 2:return n==3&&validOffset(le16(p+1));
    case 3:return n==2&&p[1]<=1;
    case 0x10:case 0x11:
        if(n<6||le32(p+1)==0)return false;
        for(size_t i=5;i<n;++i)if(p[i]<32||p[i]>126)return false;
        return true;
    case 0x12:case 0x13:return n==5&&le32(p+1)!=0;
    default:return false;
    }
}
struct Notification {
    uint32_t id=0;
    size_t length=0;
    char text[121]={};
    bool append(const uint8_t* p,size_t n) {
        if(!validPacket(p,n)||(p[0]!=0x10&&p[0]!=0x11))return false;
        if(p[0]==0x10){id=le32(p+1);length=0;text[0]=0;}
        if(id!=le32(p+1)||length+n-5>120)return false;
        memcpy(text+length,p+5,n-5);length+=n-5;text[length]=0;return true;
    }
};
}
