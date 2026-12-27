# Tiny Theremin

A one-handed instrument for Pebble Time 2 (Emery). The watch measures its tilt, synthesizes a continuous tone and plays it through its own speaker. It works offline without a phone.

![Tiny Theremin responding to simulated wrist movement on Emery](preview_emery.gif)

## Phone settings and tutorial

Open **Tiny Theremin → Settings** in the Pebble phone app. Under **Watch display**, choose **Dark** (the default) or **Light** and tap **Save**. The watch remembers the choice offline. Pebble SDK 4.44 does not expose the system dark mode setting to watchapps, so the instrument uses its own preference.

**How to play** illustrates the starting position, wrist roll, pitch bends and tuning. The guide follows the phone webview’s color scheme and starts with still images when the phone requests reduced motion. Choose **Show stills** or **Animate** to switch views.

The build embeds `config.html` in the phone’s PebbleKit JS bundle. Tapping the gear triggers `showConfiguration`, which opens the tutorial offline. Saving sends the theme through AppMessage. The phone resends it at launch in case the watch was disconnected.

## Playing

1. Open Tiny Theremin and hold your forearm level, palm down, with the display facing the ceiling. This arms the instrument in silence. Repeat after a notification covers the app.
2. Roll your wrist toward you until you hear A4. Roll farther for more volume. Either direction works. The first 9° are quiet and the loudest range is around 48–60°.
3. Keep the roll steady. With your elbow in place, raise the watch's three-button edge to glide higher, or lower it to glide deeper. On a left wrist this usually means lifting or lowering your hand. Moving your whole arm straight up without changing its angle leaves pitch unchanged.
4. Make small up-and-down tilts for vibrato. Roll back to face-up to fade out. Back exits.

The pitch spans A3 to A5 (220–880 Hz) across ±42° of tilt. Each semitone takes about 3.5°. The pitch stays continuous between notes. The clock follows the system's 12/24-hour preference. The note is the nearest semitone, and the frequency is rounded to whole hertz. The bottom scale runs from 50 cents flat to 50 cents sharp. Within 5 cents of center, the marker changes from orange to mint in dark mode or deep teal in light mode. The animated trace shows pitch and relative volume. A dim wave previews the pitch in silence.

If you see **MUTED**, check Sounds & Haptics and Quiet Time on the watch. If the sound fades out at the extremes, bring your arm closer to level. Turning the watch over or letting your arm hang silences it.

## Pitch balance

At a steady wrist roll, the app gives low notes more signal and adds harmonics below A4 to help them carry through the watch speaker. The extra harmonics fade out as you glide up to A4. The volume curve follows the same wrist motion at every pitch.

At the same roll, the digital RMS level of A3 is about 7.6 dB above A5. This is a starting point for the Time 2 speaker. Actual loudness depends on the watch and listening conditions.

## Implementation

- The [accelerometer](https://developer.repebble.com/guides/events-and-services/accelerometer/) runs at 50 Hz. Elevation uses the X axis and length of the YZ projection. Roll uses the Y and Z axes. The app filters the two angles separately and ignores vibration and readings far from 1 g. A sudden acceleration can still cause a pitch wobble.
- A fixed-point oscillator blends two waveforms. Each 10 ms block ramps pitch, gain and waveform mix, preserving phase through bends. The [speaker](https://developer.repebble.com/guides/events-and-services/speaker/) receives signed 16-bit mono PCM at 16 kHz. The stream opens at 100, with gain applied in the samples. An 80 ms startup batch reduces underruns. Brief rests keep the stream open for 400 ms.
- The screen has no controls. It redraws at most once every three accelerometer samples during play, plus a minute tick for the clock. Losing focus stops playback and releases the accelerometer.

## Build and test

Built with Pebble SDK 4.44 and pebble-tool 5.5.1. The watch needs firmware with the streaming Speaker API. No npm dependencies are required.

```sh
pebble build
pebble install --emulator emery
pebble emu-accel gravity-z --emulator emery
awk 'BEGIN {for (i=0; i<200; i++) print "0,-743,-669"}' > /tmp/theremin-a4.csv
pebble emu-accel custom /tmp/theremin-a4.csv --emulator emery
pebble emu-accel gravity-z --emulator emery
```

Install the built package from `build/tiny-theremin-pebble.pbw` or run `pebble install --cloudpebble` with a paired developer connection.

After building, run `node tests/tutorial.js` to check the packaged settings handler, repeated opens, theme changes, cancellation, startup sync, the animation toggle and the reduced-motion preference.

Run the host tests with a C11 compiler. They cover the gestures, tuning accuracy, pitch balance, peak levels, oscillator continuity, partial stream writes, clock rollover and loss of sensor input.

```sh
cc -std=c11 -Wall -Wextra -Wno-unused-parameter -Itests/stubs -Isrc/c \
  tests/theremin.c src/c/instrument.c src/c/audio.c -lm -o /tmp/theremin-test
/tmp/theremin-test
```

Gesture thresholds and audio timing were tested in the Emery emulator. Physical speaker latency, volume and wrist comfort still need hardware testing.
