#include "sound.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "miniaudio.h"
#include "vibetype/keys.h"
#include "vibetype/keyset.h"
#include "vibetype/keysound.h"

#define RATE 48000u
#define QUEUE 64u

typedef struct trig {
  uint8_t key, release;
  float volume;
  uint32_t delay;
} trig;

struct vt_sound {
  ma_device dev;
  int open;
  int on, profile, release;
  float volume;
  vt_mixer mix;
  vt_keyset held;
  /* key events from the input thread to the audio thread */
  ma_spinlock lock;
  trig q[QUEUE];
  unsigned head, tail;
};

static void push(vt_sound *s, uint8_t key, int release, uint32_t delay) {
  ma_spinlock_lock(&s->lock);
  if (s->tail - s->head < QUEUE) {
    trig *t = &s->q[s->tail % QUEUE];
    t->key = key;
    t->release = (uint8_t)(release != 0);
    t->volume = s->volume;
    t->delay = delay;
    s->tail++;
  }
  ma_spinlock_unlock(&s->lock);
}

/* Audio thread: start what was queued, then mix. */
static void on_audio(ma_device *dev, void *out, const void *in, ma_uint32 frames) {
  vt_sound *s = (vt_sound *)dev->pUserData;
  trig local[QUEUE];
  unsigned n = 0, i;
  (void)in;
  ma_spinlock_lock(&s->lock);
  while (s->head != s->tail && n < QUEUE) local[n++] = s->q[s->head++ % QUEUE];
  ma_spinlock_unlock(&s->lock);
  for (i = 0; i < n; i++)
    vt_mixer_trigger(&s->mix, local[i].key, local[i].release, local[i].volume, local[i].delay);
  vt_mixer_render(&s->mix, (float *)out, frames, dev->playback.channels);
}

vt_sound *vt_sound_create(void) {
  vt_sound *s = (vt_sound *)calloc(1, sizeof(*s));
  if (s) s->profile = -1;
  return s;
}

static void close_device(vt_sound *s) {
  if (s->open) {
    ma_device_uninit(&s->dev);
    s->open = 0;
  }
}

int vt_sound_configure(vt_sound *s, int on, unsigned volume, int profile, int release, char *err,
                       size_t errlen) {
  if (!s) return -1;
  if (volume > 100) volume = 100;
  if (profile < 0 || profile >= VT_SOUND_PROFILE_COUNT) profile = VT_SOUND_TACTILE;
  s->volume = (float)volume / 100.0f;
  s->release = release;
  s->on = on;
  if (!on) {
    close_device(s);
    vt_mixer_free(&s->mix);
    s->profile = -1;
    return 0;
  }
  if (s->open && s->profile == profile) return 0;
  /* a new profile: stop playing, render its sounds, start again */
  close_device(s);
  vt_mixer_free(&s->mix);
  s->profile = -1;
  if (vt_mixer_init(&s->mix, RATE, profile) != 0) {
    (void)snprintf(err, errlen, "out of memory");
    return -1;
  }
  {
    ma_device_config cfg = ma_device_config_init(ma_device_type_playback);
    ma_result r;
    cfg.playback.format = ma_format_f32;
    cfg.playback.channels = 2;
    cfg.sampleRate = RATE;
    cfg.dataCallback = on_audio;
    cfg.pUserData = s;
    cfg.performanceProfile = ma_performance_profile_low_latency;
    s->head = s->tail = 0;
    r = ma_device_init(NULL, &cfg, &s->dev);
    if (r != MA_SUCCESS) {
      (void)snprintf(err, errlen, "no sound output (%s)", ma_result_description(r));
      vt_mixer_free(&s->mix);
      return -1;
    }
    s->open = 1;
    r = ma_device_start(&s->dev);
    if (r != MA_SUCCESS) {
      (void)snprintf(err, errlen, "cannot start sound output (%s)", ma_result_description(r));
      close_device(s);
      vt_mixer_free(&s->mix);
      return -1;
    }
  }
  s->profile = profile;
  return 0;
}

void vt_sound_key(vt_sound *s, uint8_t key, int down) {
  if (!s || !s->open) return;
  if (down) {
    if (vt_keyset_has(&s->held, key)) return; /* auto-repeat */
    vt_keyset_add(&s->held, key);
    push(s, key, 0, 0);
  } else {
    if (!vt_keyset_has(&s->held, key)) return;
    vt_keyset_remove(&s->held, key);
    if (s->release) push(s, key, 1, 0);
  }
}

void vt_sound_test(vt_sound *s) {
  /* "hello" and a space, at a brisk typing pace */
  static const uint8_t keys[] = {VT_KEY_H, VT_KEY_E, VT_KEY_L, VT_KEY_L, VT_KEY_O, VT_KEY_SPACE};
  unsigned i;
  if (!s || !s->open) return;
  for (i = 0; i < sizeof(keys); i++) {
    uint32_t at = (uint32_t)i * (RATE / 9u);
    push(s, keys[i], 0, at);
    if (s->release) push(s, keys[i], 1, at + RATE / 14u);
  }
}

int vt_sound_active(const vt_sound *s) { return s && s->open; }

void vt_sound_destroy(vt_sound *s) {
  if (!s) return;
  close_device(s);
  vt_mixer_free(&s->mix);
  free(s);
}
