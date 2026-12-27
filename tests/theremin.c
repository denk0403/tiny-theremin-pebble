#include <assert.h>
#include <stdio.h>
#include <pebble.h>
#include "audio.h"

static Tone pose(Motion *m, int elevation, int roll) {
  double a = elevation * TAU / 360, b = roll * TAU / 360;
  Tone t = {.cents = 1200};
  bool ok = motion_read(m, lround(-1000 * sin(a)), lround(-1000 * cos(a) * sin(b)),
                        lround(-1000 * cos(a) * cos(b)), &t);
  assert(ok);
  return t;
}

static void gestures(void) {
  Motion m = {0};
  assert(!pose(&m, 0, 48).gain && !m.armed);
  assert(!pose(&m, 0, 0).gain && m.armed);
  assert(!pose(&m, 0, 0).gain);
  int previous = 0;
  for (int roll = 0; roll <= 50; ++roll) {
    Tone t = pose(&m, 0, roll);
    assert(t.cents == 1200 && t.gain >= previous);
    previous = t.gain;
  }
  assert(previous > 990);
  for (int tilt = -44; tilt <= 44; ++tilt) {
    Tone t;
    for (int n = 0; n < 30; ++n) t = pose(&m, tilt, -48);
    int expected = 1200 + lround(tilt * 1200.0 / 42);
    if (expected < 0) expected = 0;
    if (expected > 2400) expected = 2400;
    assert(abs(t.cents - expected) < 4 && t.gain > 1000);
    t = pose(&m, tilt, -12);
    assert(abs(t.cents - expected) < 4);
  }
  Tone t = {0};
  assert(!motion_read(&m, 0, 0, 0, &t));
  assert(!motion_read(&m, 2000, 0, -950, &t));
  assert(!pose(&m, 0, 180).gain);
  assert(!pose(&m, 90, 45).gain);
}

static void pitch(void) {
  for (int i = 0; i <= 2400; ++i) {
    double hz = frequency_centi_hz(i) / 100.0;
    double cents = 1200 * log2(hz / 220);
    assert(fabs(cents - i) < 0.8);
  }
  Voice v = {0};
  int16_t samples[BLOCK_SIZE];
  int crossings = 0, previous = 0;
  for (int i = 0; i < 100; ++i) {
    voice_render(&v, (Tone){1200, 1024}, samples);
    for (int j = 0; j < BLOCK_SIZE; ++j) {
      if (previous <= 0 && samples[j] > 0) ++crossings;
      assert(abs(samples[j]) < 32767);
      assert(abs(samples[j] - previous) < 8500);
      previous = samples[j];
    }
  }
  assert(crossings == 440);
  voice_render(&v, (Tone){1200, 0}, samples);
  assert(samples[BLOCK_SIZE - 1] == 0);
}

static AppTimer timer;
static int now, due, opens, closes, writes;
static bool muted, busy;
static uint8_t output[4 * SAMPLE_RATE * 2];
static size_t bytes;

uint16_t time_ms(time_t *s, uint16_t *ms) {
  assert(!s && !ms);
  return now % 1000;
}
AppTimer *app_timer_register(uint32_t ms, void (*cb)(void *), void *data) {
  assert(!timer.callback && !data);
  due = now + ms;
  timer.callback = cb;
  return &timer;
}
void app_timer_cancel(AppTimer *t) { t->callback = NULL; }
bool speaker_is_muted(void) { return muted; }
bool speaker_stream_open(int format, uint8_t volume) {
  assert(format == SpeakerPcmFormat_16kHz_16bit && volume <= 100);
  if (busy) return false;
  ++opens;
  return true;
}
uint32_t speaker_stream_write(const void *data, uint32_t size) {
  // Alternate partial writes, no space, then acceptance of the remainder.
  ++writes;
  if (writes % 12 == 1) size /= 2;
  if (writes % 12 == 2) return 0;
  assert(bytes + size <= sizeof(output));
  memcpy(output + bytes, data, size);
  bytes += size;
  return size;
}
void speaker_stream_close(void) { ++closes; }
void speaker_stop(void) { ++closes; }

static void advance(int ms) {
  int until = now + ms;
  while (timer.callback && due <= until) {
    now = due;
    void (*callback)(void *) = timer.callback;
    timer.callback = NULL;
    callback(NULL);
  }
  now = until;
}

static void streaming(void) {
  Tone a4 = {1200, 1024};
  muted = true;
  audio_update(a4);
  muted = false;
  busy = true;
  audio_update(a4);
  assert(!opens);
  busy = false;
  now = 973;
  for (int i = 0; i < 125; ++i) {
    audio_update(a4);
    advance(20);
  }
  assert(opens == 1 && !closes && bytes >= 2400 * 32 && bytes <= 2500 * 32);
  Voice v = {0};
  int16_t expected[BLOCK_SIZE];
  for (size_t i = 0; i + sizeof(expected) <= bytes; i += sizeof(expected)) {
    voice_render(&v, a4, expected);
    assert(!memcmp(output + i, expected, sizeof(expected)));
  }
  audio_update((Tone){1200, 0});
  advance(200);
  audio_update(a4);
  assert(opens == 1 && !closes);
  advance(800);  // Lost input must end playback.
  assert(closes == 1 && !timer.callback);
  audio_update(a4);
  audio_stop();
  assert(opens == 2 && closes == 2 && !timer.callback);
}

int main(void) {
  voice_init();
  gestures();
  pitch();
  streaming();
  puts("Gesture, tuning, oscillator and stream tests passed.");
}
