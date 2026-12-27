// Host equivalents of the Pebble integer trig functions and speaker API.
#pragma once
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define TRIG_MAX_ANGLE 65536
#define TRIG_MAX_RATIO 65535
#define TAU 6.283185307179586
static inline int sin_lookup(int a) {
  return lround(sin(a * TAU / TRIG_MAX_ANGLE) * TRIG_MAX_RATIO);
}
static inline int atan2_lookup(int y, int x) {
  return lround(atan2(y, x) * TRIG_MAX_ANGLE / TAU);
}

typedef struct { void (*callback)(void *); } AppTimer;
enum { SpeakerPcmFormat_16kHz_16bit };
uint16_t time_ms(time_t *seconds, uint16_t *milliseconds);
AppTimer *app_timer_register(uint32_t ms, void (*callback)(void *), void *data);
void app_timer_cancel(AppTimer *timer);
bool speaker_is_muted(void);
bool speaker_stream_open(int format, uint8_t volume);
uint32_t speaker_stream_write(const void *data, uint32_t size);
void speaker_stream_close(void);
void speaker_stop(void);
