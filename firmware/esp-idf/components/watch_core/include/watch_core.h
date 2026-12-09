#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>
#ifdef __cplusplus
extern "C" {
#endif
#define WATCH_WIDTH 400
#define WATCH_HEIGHT 400
#define WATCH_FRAME_BYTES 80000
#define WATCH_MIN_EPOCH UINT32_C(946684800)
#define WATCH_MAX_EPOCH UINT32_C(4102444799)
typedef struct {
    uint8_t hour, minute, second, weekday, day_of_month;
    bool valid, show_seconds;
    uint32_t notification_id;
    char message[121];
} watch_face_t;
typedef struct { uint32_t id; size_t length; char text[121]; } watch_notification_t;
typedef struct {
    uint32_t automatic_ms, state_change_ms, last_started;
    bool started, button_pending;
} watch_refresh_t;
uint32_t watch_le32(const uint8_t *p);
int16_t watch_le16(const uint8_t *p);
void watch_put32(uint8_t *p,uint32_t value);
bool watch_valid_offset(int16_t offset);
bool watch_valid_packet(const uint8_t *p,size_t length);
bool watch_notification_append(watch_notification_t *n,const uint8_t *p,size_t length);
void watch_capture_local_time(watch_face_t *face,time_t utc,int16_t offset);
bool watch_inside_dial(int x,int y);
void watch_render(uint8_t *pixels,const watch_face_t *face,uint32_t pairing_code);
bool watch_refresh_ready(const watch_refresh_t *r,uint32_t now,bool busy,bool changed);
void watch_refresh_request(watch_refresh_t *r);
void watch_refresh_submitted(watch_refresh_t *r,uint32_t now);
// UTC calendar encoding for PCF85063; portable so validity checks can be host-tested.
bool watch_rtc_decode(const uint8_t registers[7],uint32_t *epoch);
bool watch_rtc_encode(uint32_t epoch,uint8_t registers[7]);
#ifdef __cplusplus
}
#endif
