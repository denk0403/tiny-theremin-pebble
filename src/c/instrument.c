#include <pebble.h>
#include "instrument.h"

static int clamp(int n, int min, int max) {
  return n < min ? min : n > max ? max : n;
}

static int length_yz(int y, int z) {
  int square = y * y + z * z;
  int lo = 0, hi = 2048;
  while (hi - lo > 1) {
    int mid = (hi + lo) / 2;
    if (mid * mid <= square) lo = mid;
    else hi = mid;
  }
  return lo;
}

// Signed hundredths of a degree for a face-up watch.
static int angle(int opposite, int adjacent) {
  int a = atan2_lookup(abs(opposite), adjacent);
  int value = (a * 36000 + TRIG_MAX_ANGLE / 2) / TRIG_MAX_ANGLE;
  return opposite < 0 ? -value : value;
}

bool motion_read(Motion *m, int x, int y, int z, Tone *tone) {
  if (abs(x) > 1300 || abs(y) > 1300 || abs(z) > 1300) return false;
  int g2 = x * x + y * y + z * z;
  if (g2 < 750 * 750 || g2 > 1250 * 1250) return false;

  // Gravity points down. Lifting the right edge makes X negative.
  // Measure the angles before smoothing so a roll can't bend a held note.
  int radius = length_yz(y, z);
  tone->gain = 0;
  if (radius < 300 || z >= 0) {
    m->initialized = false;
    return true;
  }
  int elevation = angle(-x, radius);
  int roll = angle(y, -z);
  if (m->initialized) {
    m->elevation += (elevation - m->elevation) / 3;
    m->roll += (roll - m->roll) / 3;
  } else {
    m->elevation = elevation;
    m->roll = roll;
    m->initialized = true;
  }
  // 3.5 degrees per semitone, continuous between steps.
  int offset = (abs(m->elevation) * 2 + 3) / 7;
  tone->cents = clamp(1200 + (m->elevation < 0 ? -offset : offset), 0, 2400);

  // Come through the silent position once before the first attack.
  if (!m->armed) {
    if (abs(roll) <= 900 && abs(elevation) <= 4500) {
      m->armed = true;
      m->roll = roll;
    }
    return true;
  }
  roll = abs(m->roll);
  elevation = abs(m->elevation);
  int level = clamp((roll - 900) * 1024 / 3900, 0, 1024);
  // Fade away at steep angles so dropping the arm also stops the sound.
  level = level * clamp(8000 - roll, 0, 2000) / 2000;
  level = level * clamp(7000 - elevation, 0, 2000) / 2000;
  tone->gain = (level * level + 512) / 1024;
  return true;
}

int frequency_centi_hz(int cents) {
  // Equal temperament, with linear interpolation within each semitone.
  static const int hz100[] = {
    22000, 23308, 24694, 26163, 27718, 29366, 31113, 32963, 34923, 36999,
    39200, 41530, 44000, 46616, 49388, 52325, 55437, 58733, 62225, 65926,
    69846, 73999, 78399, 83061, 88000
  };
  int i = cents / 100;
  if (i == 24) return hz100[i];
  return hz100[i] + ((hz100[i + 1] - hz100[i]) * (cents % 100) + 50) / 100;
}

static int16_t s_low[513], s_high[513];

void voice_init(void) {
  // The small speaker struggles with A3. Reinforce its pitch with harmonics
  // at 440–1540 Hz, then blend back to the original waveform by A4.
  // Both tables peak below full scale, so every blend fits in signed PCM.
  for (int i = 0; i <= 512; ++i) {
    uint16_t a = (uint16_t)(i * (TRIG_MAX_ANGLE / 512));
    int fundamental = sin_lookup(a);
    int second = sin_lookup((uint16_t)(2 * a));
    int third = sin_lookup((uint16_t)(3 * a));
    s_low[i] = (32 * fundamental + 5 * second + 8 * third
                + 2 * sin_lookup((uint16_t)(4 * a)) + 4 * sin_lookup((uint16_t)(5 * a))
                + sin_lookup((uint16_t)(6 * a)) + 2 * sin_lookup((uint16_t)(7 * a))) / 64;
    s_high[i] = (25 * fundamental + 5 * second + 2 * third) / 64;
  }
}

static inline int interpolate(const int16_t *wave, int index, int fraction) {
  return wave[index] + ((wave[index + 1] - wave[index]) * fraction >> 8);
}

void voice_render(Voice *v, Tone tone, int16_t samples[BLOCK_SIZE]) {
  // One turn is 2^32. Ramp timbre along with pitch and roll to avoid clicks.
  int step = ((uint64_t)frequency_centi_hz(tone.cents) << 32) / (100 * SAMPLE_RATE);
  // 100% at A3, 85% at A4 (the old stream level), 55% at A5.
  // Keep fractional gain between anchors so slow bends have no volume steps.
  int lower = clamp(tone.cents, 0, 1200);
  int upper = tone.cents - lower;
  int gain = tone.gain * 32 * (8000 - lower - 2 * upper) / 8000;
  int mix = lower * 32768 / 1200;
  if (!v->gain) {
    v->step = step;
    v->mix = mix;
  }
  int ds = (step - v->step) / BLOCK_SIZE;
  int start_gain = v->gain;
  for (int i = 0; i < BLOCK_SIZE; ++i) {
    int index = v->phase >> 23;
    int fraction = (v->phase >> 15) & 255;
    int low = interpolate(s_low, index, fraction);
    int high = interpolate(s_high, index, fraction);
    int blend = v->mix + (mix - v->mix) * (i + 1) / BLOCK_SIZE;
    int sample = low + (((high - low) * blend) >> 15);
    v->gain = start_gain + (gain - start_gain) * (i + 1) / BLOCK_SIZE;
    v->step += ds;
    samples[i] = sample * v->gain >> 15;
    v->phase += v->step;
  }
  v->step = step;
  v->gain = gain;
  v->mix = mix;
}
