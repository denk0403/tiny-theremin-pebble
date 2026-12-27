#pragma once

#include <stdbool.h>
#include <stdint.h>

enum { SAMPLE_RATE = 16000, BLOCK_MS = 10, BLOCK_SIZE = SAMPLE_RATE * BLOCK_MS / 1000 };

typedef struct {
  int cents;       // 0 = A3, 1200 = A4, 2400 = A5
  int gain;        // 0..1024
} Tone;

typedef struct {
  int elevation, roll;  // hundredths of a degree
  bool initialized, armed;
} Motion;

typedef struct {
  uint32_t phase;
  int step, gain, mix;
} Voice;

// Returns false for a sample too far from 1 g to estimate orientation.
bool motion_read(Motion *motion, int x, int y, int z, Tone *tone);
int frequency_centi_hz(int cents);
void voice_init(void);
void voice_render(Voice *voice, Tone tone, int16_t samples[BLOCK_SIZE]);
