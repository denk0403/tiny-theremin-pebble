#include <pebble.h>
#include "audio.h"

static Window *s_window;
static Layer *s_canvas;
static char s_time[6];
static Motion s_motion;
static Tone s_tone, s_display;
static bool s_active, s_muted;
static uint16_t s_phase;

enum { PERSIST_DARK_MODE = 1 };
typedef struct {
  GColor background, text, trace, ticks, grid, note;
} Palette;

static const Palette DARK = {
  .background = GColorBlack, .text = GColorWhite,
  .trace = GColorFromHEX(0x55FFAA), .ticks = GColorFromHEX(0x00AAAA),
  .grid = GColorFromHEX(0x005555), .note = GColorFromHEX(0xFFAA55)
};
static const Palette LIGHT = {
  .background = GColorWhite, .text = GColorBlack,
  .trace = GColorFromHEX(0x005555), .ticks = GColorFromHEX(0x00AAAA),
  .grid = GColorFromHEX(0xAAAAAA), .note = GColorFromHEX(0xAA5500)
};
static const Palette *s_palette;

static void apply_theme(bool dark) {
  s_palette = dark ? &DARK : &LIGHT;
  window_set_background_color(s_window, s_palette->background);
  if (s_canvas) layer_mark_dirty(s_canvas);
}

static void receive_settings(DictionaryIterator *inbox, void *context) {
  Tuple *value = dict_find(inbox, MESSAGE_KEY_DarkMode);
  if (!value || (value->type != TUPLE_INT && value->type != TUPLE_UINT)) return;
  bool dark = value->value->uint8 != 0;
  if (dark == (s_palette == &DARK)) return;
  apply_theme(dark);
  if (persist_write_bool(PERSIST_DARK_MODE, dark) < 0) {
    APP_LOG(APP_LOG_LEVEL_WARNING, "Could not save display theme");
  }
}

static void label(GContext *ctx, int width, int y, int height, const char *str,
                  const char *font, GColor color) {
  graphics_context_set_text_color(ctx, color);
  graphics_draw_text(ctx, str, fonts_get_system_font(font), GRect(0, y, width, height),
                     GTextOverflowModeTrailingEllipsis, GTextAlignmentCenter, NULL);
}

static void scope(GContext *ctx, int cx, int cy, int hz, int gain) {
  graphics_context_set_stroke_color(ctx, s_palette->grid);
  for (int x = -88; x <= 88; x += 8) {
    for (int y = -32; y <= 32; y += 8) {
      graphics_draw_pixel(ctx, GPoint(cx + x, cy + y));
    }
  }
  // Draw a short time window with two dimmer phosphor trails.
  int height = gain ? 8 + 24 * gain / 1024 : 5;
  for (int trail = 2; trail >= 0; --trail) {
    GColor color = trail == 2 ? s_palette->grid :
                   (trail || !gain ? s_palette->ticks : s_palette->trace);
    graphics_context_set_stroke_color(ctx, color);
    graphics_context_set_stroke_width(ctx, trail ? 1 : 3);
    GPoint last = GPointZero;
    for (int x = -88; x <= 88; x += 2) {
      uint16_t a = s_phase + x * hz * 2 + trail * 3600;
      int wave = sin_lookup(a) + sin_lookup((uint16_t)(a * 2)) / 5;
      int y = wave * height * (4 - trail) / (4 * TRIG_MAX_RATIO);
      GPoint point = GPoint(cx + x, cy - y);
      if (x != -88) graphics_draw_line(ctx, last, point);
      last = point;
    }
  }
  graphics_context_set_stroke_width(ctx, 1);
}

static void tuner(GContext *ctx, int cx, int cy, int cents) {
  for (int i = -10; i <= 10; i++) {
    int h = i % 5 == 0 ? 6 : 3;
    int x = cx + i * 8;
    graphics_context_set_stroke_color(ctx, i == 0 ? s_palette->text : s_palette->ticks);
    graphics_draw_line(ctx, GPoint(x, cy - h), GPoint(x, cy + h));
  }
  int x = cx + cents * 8 / 5;
  graphics_context_set_fill_color(ctx, abs(cents) <= 5 ? s_palette->trace : s_palette->note);
  graphics_fill_rect(ctx, GRect(x - 2, cy - 9, 5, 19), 2, GCornersAll);
}

static void draw(Layer *layer, GContext *ctx) {
  static const char *names[] = {"A", "A#", "B", "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#"};
  GSize size = layer_get_bounds(layer).size;
  int cx = size.w / 2, cy = size.h / 2;
  int semitone = (s_display.cents + 50) / 100;
  int hz = (frequency_centi_hz(s_display.cents) + 50) / 100;
  char note[16], frequency[16];
  snprintf(note, sizeof(note), "%s%d", names[semitone % 12], 3 + (semitone + 9) / 12);
  snprintf(frequency, sizeof(frequency), "%d Hz", hz);

  graphics_context_set_antialiased(ctx, false);
  for (int sign = -1; sign <= 1; sign += 2) {
    graphics_context_set_stroke_color(ctx, s_palette->ticks);
    graphics_draw_line(ctx, GPoint(cx + sign * 62, 25), GPoint(cx + sign * 86, 25));
    graphics_context_set_fill_color(ctx, s_palette->trace);
    graphics_fill_circle(ctx, GPoint(cx + sign * 86, 25), 2);
  }
  label(ctx, size.w, 4, 40, s_time, FONT_KEY_LECO_32_BOLD_NUMBERS, s_palette->text);
  scope(ctx, cx, cy - 32, hz, s_muted ? 0 : s_display.gain);
  label(ctx, size.w, cy + 2, 53, note, FONT_KEY_BITHAM_42_BOLD, s_palette->note);
  label(ctx, size.w, cy + 50, 28, s_muted ? "MUTED" : frequency,
        FONT_KEY_GOTHIC_24_BOLD, s_palette->text);
  tuner(ctx, cx, size.h - 19, s_display.cents - semitone * 100);
}

static void tick(struct tm *now, TimeUnits units) {
  bool format24 = clock_is_24h_style();
  strftime(s_time, sizeof(s_time), format24 ? "%H:%M" : "%I:%M", now);
  if (!format24 && s_time[0] == '0') memmove(s_time, s_time + 1, sizeof(s_time) - 1);
  if (s_canvas) layer_mark_dirty(s_canvas);
}

static void acceleration(AccelData *data, uint32_t count) {
  static uint8_t frame, missed;
  if (!s_active) return;
  for (uint32_t i = 0; i < count; i++) {
    AccelData a = data[i];
    if (!a.did_vibrate && motion_read(&s_motion, a.x, a.y, a.z, &s_tone)) {
      missed = 0;
    } else if (missed < 6) {
      ++missed;
    } else {
      s_tone.gain = 0;
    }
  }
  audio_update(s_tone);
  if (++frame < 3) return;
  frame = 0;
  bool muted = speaker_is_muted();
  if (!s_tone.gain && !s_display.gain && muted == s_muted &&
      abs(s_tone.cents - s_display.cents) < 5) return;
  s_display = s_tone;
  s_muted = muted;
  if (s_display.gain && !muted) s_phase -= 4100;
  else s_phase = 0;
  layer_mark_dirty(s_canvas);
}

static void focus(bool active) {
  if (active == s_active || !s_canvas) return;
  s_active = active;
  if (active) {
    s_motion = (Motion){0};
    s_tone = s_display = (Tone){.cents = 1200};
    s_muted = speaker_is_muted();
    layer_mark_dirty(s_canvas);
    accel_data_service_subscribe(1, acceleration);
    accel_service_set_sampling_rate(ACCEL_SAMPLING_50HZ);
  } else {
    accel_data_service_unsubscribe();
    audio_stop();
  }
}

static void load(Window *window) {
  Layer *root = window_get_root_layer(window);
  s_canvas = layer_create(layer_get_bounds(root));
  if (!s_canvas) return;
  layer_set_update_proc(s_canvas, draw);
  layer_add_child(root, s_canvas);
  time_t now = time(NULL);
  tick(localtime(&now), MINUTE_UNIT);
  tick_timer_service_subscribe(MINUTE_UNIT, tick);
  app_focus_service_subscribe(focus);
  focus(true);
}

static void unload(Window *window) {
  if (!s_canvas) return;
  focus(false);
  app_focus_service_unsubscribe();
  tick_timer_service_unsubscribe();
  layer_destroy(s_canvas);
  s_canvas = NULL;
}

int main(void) {
  voice_init();
  s_window = window_create();
  if (!s_window) return 1;
  apply_theme(!persist_exists(PERSIST_DARK_MODE) || persist_read_bool(PERSIST_DARK_MODE));
  app_message_register_inbox_received(receive_settings);
  if (app_message_open(APP_MESSAGE_INBOX_SIZE_MINIMUM,
                       APP_MESSAGE_OUTBOX_SIZE_MINIMUM) != APP_MSG_OK) {
    APP_LOG(APP_LOG_LEVEL_WARNING, "Cannot receive display settings");
  }
  window_set_window_handlers(s_window, (WindowHandlers){.load = load, .unload = unload});
  window_stack_push(s_window, true);
  app_event_loop();
  app_message_deregister_callbacks();
  window_destroy(s_window);
}
