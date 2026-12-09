#include "watch_core.h"
#include "fonts.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
typedef struct { uint8_t *pixels; } canvas_t;
enum {Black=0,White=1,Red=3};
bool watch_inside_dial(int x,int y) {
    int dx=x-200,dy=y-200;return dx*dx+dy*dy<=198*198;
}

#include <stdint.h>

// Original 5x7 sans-serif bitmap alphabet. Rows use the low five bits.
// Keeping the dial font in source avoids external font/image dependencies.
static const uint8_t* dial_glyph(char c) {
    static const char keys[]="ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-";
    static const uint8_t rows[][7]={
        {14,17,17,31,17,17,17}, {30,17,17,30,17,17,30},
        {14,17,16,16,16,17,14}, {30,17,17,17,17,17,30},
        {31,16,16,30,16,16,31}, {31,16,16,30,16,16,16},
        {14,17,16,23,17,17,14}, {17,17,17,31,17,17,17},
        {14,4,4,4,4,4,14}, {7,2,2,2,18,18,12},
        {17,18,20,24,20,18,17}, {16,16,16,16,16,16,31},
        {17,27,21,21,17,17,17}, {17,25,25,21,19,19,17},
        {14,17,17,17,17,17,14}, {30,17,17,30,16,16,16},
        {14,17,17,17,21,18,13}, {30,17,17,30,20,18,17},
        {15,16,16,14,1,1,30}, {31,4,4,4,4,4,4},
        {17,17,17,17,17,17,14}, {17,17,17,17,17,10,4},
        {17,17,17,21,21,21,10}, {17,17,10,4,10,17,17},
        {17,17,10,4,4,4,4}, {31,1,2,4,8,16,31},
        {14,17,19,21,25,17,14}, {4,12,4,4,4,4,14},
        {14,17,1,2,4,8,31}, {30,1,1,14,1,1,30},
        {2,6,10,18,31,2,2}, {31,16,16,30,1,1,30},
        {14,16,16,30,17,17,14}, {31,1,2,4,8,8,8},
        {14,17,17,14,17,17,14}, {14,17,17,15,1,1,14},
        {0,0,0,31,0,0,0},
    };
    for(unsigned i=0;i<sizeof(keys)-1;++i)if(keys[i]==c)return rows[i];
    return NULL;
}

static void clear(canvas_t *canvas) { memset(canvas->pixels,0x11,WATCH_FRAME_BYTES); }

static void pixel(canvas_t *canvas,int x,int y,uint8_t c) {
    if(x<0||y<0||x>=WATCH_WIDTH||y>=WATCH_HEIGHT||!watch_inside_dial(x,y))return;
    uint8_t *b=&canvas->pixels[y*200+x/2];
    *b=(x&1)?(uint8_t)((*b&0xf0)|c):(uint8_t)((*b&0x0f)|(c<<4));
}

static void circle(canvas_t *canvas,float cx,float cy,float radius,uint8_t c) {
        for(int y=(int)(cy-radius);y<=(int)(cy+radius+1);++y)
            for(int x=(int)(cx-radius);x<=(int)(cx+radius+1);++x)
                if((x-cx)*(x-cx)+(y-cy)*(y-cy)<=radius*radius)pixel(canvas,x,y,c);
    }

static void baton(canvas_t *canvas,float angle,float inner,float outer,float width,uint8_t c) {
        float s=sinf(angle), co=cosf(angle);
        float reach=fmaxf(fabsf(inner),fabsf(outer))+width;
        for(int y=(int)(200-reach);y<=(int)(200+reach);++y)
            for(int x=(int)(200-reach);x<=(int)(200+reach);++x) {
                float dx=x-200,dy=y-200;
                float along=dx*s-dy*co, across=dx*co+dy*s;
                if(along>=inner&&along<=outer&&fabsf(across)<=width/2)pixel(canvas,x,y,c);
            }
    }

static void text(canvas_t *canvas,int x,int y,const char *value,int scale) {
        const int stride=(Font12.Width+7)/8;
        for(;*value;++value,x+=Font12.Width*scale) {
            unsigned char ch=*value;
            if(ch<32||ch>126)ch='?';
            const uint8_t* glyph=Font12.table+(ch-32)*stride*Font12.Height;
            for(int row=0;row<Font12.Height;++row)
                for(int col=0;col<Font12.Width;++col)
                    if(glyph[row*stride+col/8]&(0x80>>(col%8)))
                        for(int dy=0;dy<scale;++dy)for(int dx=0;dx<scale;++dx)
                            pixel(canvas,x+col*scale+dx,y+row*scale+dy,Black);
        }
    }

static int sansWidth(const char *value,int scale,int spacing) {
        const int count=(int)strlen(value);return count?count*5*scale+(count-1)*spacing:0;
    }

static void sansText(canvas_t *canvas,int x,int y,const char *value,int scale,int spacing) {
        for(;*value;++value,x+=5*scale+spacing) {
            const uint8_t* glyph=dial_glyph(*value);if(!glyph)continue;
            for(int row=0;row<7;++row)for(int col=0;col<5;++col)
                if(glyph[row]&(1<<(4-col)))
                    for(int dy=0;dy<scale;++dy)for(int dx=0;dx<scale;++dx)
                        pixel(canvas,x+col*scale+dx,y+row*scale+dy,Black);
        }
    }

static void dialHeading(canvas_t *canvas) {
        // Reference proportions: wide-tracked heading, then a separate small rail line.
        sansText(canvas,(WATCH_WIDTH-sansWidth("MONDAINE",2,3))/2,92,"MONDAINE",2,3);
        const int badgeX=156,badgeY=115;
        for(int y=0;y<9;++y)for(int x=0;x<22;++x)pixel(canvas,badgeX+x,badgeY+y,Red);
        // Small railway emblem drawn in the same native panel palette.
        for(int x=4;x<18;++x)pixel(canvas,badgeX+x,badgeY+4,White);
        for(int y=1;y<8;++y)pixel(canvas,badgeX+11,badgeY+y,White);
        for(int i=0;i<3;++i) {
            pixel(canvas,badgeX+3+i,badgeY+4-i,White);pixel(canvas,badgeX+3+i,badgeY+4+i,White);
            pixel(canvas,badgeX+18-i,badgeY+4-i,White);pixel(canvas,badgeX+18-i,badgeY+4+i,White);
        }
        sansText(canvas,184,116,"SBB CFF FFS",1,1);
    }

static void centered(canvas_t *canvas,int y,const char *value) { text(canvas,(WATCH_WIDTH-(int)strlen(value)*Font12.Width)/2,y,value,1); }

static void pairing(canvas_t *canvas,uint32_t code) {
        for(int y=250;y<315;++y)for(int x=75;x<325;++x)pixel(canvas,x,y,White);
        char label[20];snprintf(label,sizeof(label),"PAIR: %06lu",(unsigned long)code);
        centered(canvas,270,label);centered(canvas,290,"ENTER ON PHONE");
    }

static void calendar_box(canvas_t *canvas,int left,int right,const char *label) {
    const int top=181,bottom=218,scale=3;
    for(int y=top;y<=bottom;++y)for(int x=left;x<=right;++x)
        pixel(canvas,x,y,(x==left||x==right||y==top||y==bottom)?Black:White);
    sansText(canvas,(left+right+1-sansWidth(label,scale,3))/2,
             (top+bottom+1-7*scale)/2,label,scale,3);
}
static void calendar(canvas_t *canvas,const watch_face_t *f) {
        static const char* const days[]={"SUN","MON","TUE","WED","THU","FRI","SAT"};
        const char* day=f->valid&&f->weekday<7?days[f->weekday]:"---";
        char date[3]="--";
        if(f->valid&&f->day_of_month>=1&&f->day_of_month<=31)
            snprintf(date,sizeof(date),"%02u",(unsigned)f->day_of_month);
        // Two independent apertures just inside the three o'clock baton.
        calendar_box(canvas,245,309,day);calendar_box(canvas,315,357,date);
    }

static void draw(canvas_t *canvas,const watch_face_t *f) {
        clear(canvas);
        const float tau=6.28318530718f;
        for(int i=0;i<60;++i)
            baton(canvas,i*tau/60,i%5?178:(i==15?166:140),189,i%5?4:16,Black);
        dialHeading(canvas);
        calendar(canvas,f); // Physical-style windows sit beneath the moving hands.
        if(f->valid) {
            baton(canvas,((f->hour%12)+f->minute/60.f)*tau/12,-43,124,21,Black);
            baton(canvas,(f->minute+f->second/60.f)*tau/60,-29,176,14,Black);
            circle(canvas,200,200,10,Black);
            if(f->show_seconds) {
                float a=f->second*tau/60;
                baton(canvas,a,-60,130,4,Red);
                circle(canvas,200+130*sinf(a),200-130*cosf(a),15,Red);
                circle(canvas,200,200,7,Red);
                circle(canvas,200,200,2,White);
                circle(canvas,200,200,1,Black);
            }
        } else centered(canvas,251,"SET TIME VIA BLE");
        if(f->notification_id) {
            // Compact notification card inside the lower dial; hands remain central.
            for(int y=260;y<335;++y)for(int x=76;x<324;++x)pixel(canvas,x,y,White);
            circle(canvas,91,277,4,Red);
            text(canvas,105,272,"NOTIFICATION",1);
            const size_t length=strlen(f->message);
            for(size_t row=0;row<4 && row*30<length;++row) {
                char line[31]={};
                size_t count=length-row*30;if(count>30)count=30;
                memcpy(line,f->message+row*30,count);centered(canvas,288+row*12,line);
            }
        }
    }

void watch_render(uint8_t *pixels,const watch_face_t *face,uint32_t pairing_code) {
    canvas_t canvas={.pixels=pixels};draw(&canvas,face);
    if(pairing_code)pairing(&canvas,pairing_code);
}
