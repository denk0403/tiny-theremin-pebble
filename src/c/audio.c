#include <pebble.h>
#include "audio.h"

enum { START_MS = 80, POLL_MS = 8, STALE_MS = 180, REST_MS = 400 };
static Voice s_voice;
static Tone s_target;
static AppTimer *s_timer;
static int16_t s_block[BLOCK_SIZE];
static uint32_t s_pending, s_render_ms, s_input_ms;
static bool s_open;
static int s_rest_ms;

// The seconds and fractional fields of time_ms can roll over separately.
// All deadlines are subsecond, so use only the millisecond counter.
static uint32_t elapsed(uint32_t now, uint32_t then) {
  return (now + 1000 - then) % 1000;
}

void audio_stop(void) {
  if (s_timer) app_timer_cancel(s_timer);
  s_timer = NULL;
  if (s_open) speaker_stop();
  s_open = false;
  s_pending = 0;
  s_voice = (Voice){0};
}

static void pump(void *context) {
  s_timer = NULL;
  uint32_t now = time_ms(NULL, NULL);
  if (elapsed(now, s_render_ms) > STALE_MS || speaker_is_muted()) {
    audio_stop();
    return;
  }
  if (elapsed(now, s_input_ms) > STALE_MS) s_target.gain = 0;

  // Pace writes by elapsed time. Filling the entire firmware buffer would
  // put the audible pitch too far behind the hand.
  while (elapsed(now, s_render_ms) >= BLOCK_MS) {
    if (!s_pending) {
      // Keep the stream running across brief rests to avoid another startup.
      if (s_target.gain) s_rest_ms = 0;
      else s_rest_ms += BLOCK_MS;
      if (s_rest_ms >= REST_MS) {
        speaker_stream_close();
        s_open = false;
        return;
      }
      if (!s_target.gain && !s_voice.gain) memset(s_block, 0, sizeof(s_block));
      else voice_render(&s_voice, s_target, s_block);
      s_pending = sizeof(s_block);
    }
    const uint8_t *next = (const uint8_t *)s_block + sizeof(s_block) - s_pending;
    s_pending -= speaker_stream_write(next, s_pending);
    if (s_pending) break;
    s_render_ms = (s_render_ms + BLOCK_MS) % 1000;
  }
  s_timer = app_timer_register(POLL_MS, pump, NULL);
  if (!s_timer) audio_stop();
}

void audio_update(Tone tone) {
  s_target = tone;
  s_input_ms = time_ms(NULL, NULL);
  if (s_open || !tone.gain || speaker_is_muted()) return;
  // If another sound owns the speaker, retry on the next motion sample.
  // The oscillator now sets the level for each pitch, using full scale at A3.
  if (!speaker_stream_open(SpeakerPcmFormat_16kHz_16bit, 100)) return;
  s_open = true;
  s_rest_ms = 0;
  s_render_ms = s_input_ms;
  // Batch the first writes while the speaker starts to prevent underruns.
  s_timer = app_timer_register(START_MS, pump, NULL);
  if (!s_timer) audio_stop();
}
