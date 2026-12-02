#include "vibetype/keysound.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "vibetype/keys.h"

#define VT_PI 3.14159265358979323846

/* A key sound is four parts, each a few numbers:
 *   click   - a burst of band-passed noise as the switch actuates
 *   bottom  - the keycap hitting the board: a low tone with a falling pitch
 *   body    - the case ringing: three short tones (modes)
 *   clack   - low-passed noise of plastic meeting plastic
 * The release is the same recipe, quieter and higher. */
typedef struct prof {
  float click_amp, click_ms, click_hz;
  float bottom_delay_ms, bottom_hz, bottom_ms, bottom_amp;
  float body_hz[3], body_ms[3], body_amp[3];
  float clack_amp, clack_hz, clack_ms;
  float rel_amp, rel_pitch, rel_click;
} prof;

static const prof k_prof[VT_SOUND_PROFILE_COUNT] = {
    /* clicky */
    {1.00f, 0.50f, 5200.0f, 7.0f, 320.0f, 18.0f, 0.45f, {2600.0f, 3900.0f, 5800.0f},
     {10.0f, 7.0f, 5.0f}, {0.35f, 0.25f, 0.15f}, 0.50f, 6000.0f, 4.0f, 0.45f, 1.25f, 0.60f},
    /* tactile */
    {0.35f, 0.40f, 3600.0f, 4.0f, 260.0f, 22.0f, 0.60f, {1900.0f, 3100.0f, 4600.0f},
     {12.0f, 8.0f, 5.0f}, {0.30f, 0.20f, 0.10f}, 0.55f, 4000.0f, 5.0f, 0.35f, 1.30f, 0.0f},
    /* linear */
    {0.10f, 0.35f, 3000.0f, 1.5f, 230.0f, 20.0f, 0.70f, {1700.0f, 2700.0f, 4200.0f},
     {10.0f, 7.0f, 4.0f}, {0.25f, 0.15f, 0.08f}, 0.60f, 3500.0f, 5.0f, 0.30f, 1.30f, 0.0f},
    /* thocky */
    {0.00f, 0.30f, 2500.0f, 1.0f, 150.0f, 38.0f, 1.00f, {700.0f, 1250.0f, 2100.0f},
     {22.0f, 14.0f, 8.0f}, {0.35f, 0.20f, 0.10f}, 0.45f, 1600.0f, 7.0f, 0.25f, 1.20f, 0.0f},
};

static const char *const k_names[VT_SOUND_PROFILE_COUNT] = {"clicky", "tactile", "linear",
                                                            "thocky"};

int vt_sound_profile_from_name(const char *name) {
  int i;
  for (i = 0; name && i < VT_SOUND_PROFILE_COUNT; i++)
    if (!strcmp(name, k_names[i])) return i;
  return -1;
}

const char *vt_sound_profile_name(int profile) {
  return profile >= 0 && profile < VT_SOUND_PROFILE_COUNT ? k_names[profile] : "tactile";
}

int vt_keysound_is_big(uint8_t key) {
  switch (key) {
    case VT_KEY_SPACE:
    case VT_KEY_ENTER:
    case VT_KEY_BACKSPACE:
    case VT_KEY_LSHIFT:
    case VT_KEY_RSHIFT:
    case VT_KEY_TAB:
    case VT_KEY_CAPSLOCK: return 1;
    default: return 0;
  }
}

/* ---- small DSP helpers ------------------------------------------------- */

static uint32_t xs(uint32_t *s) {
  uint32_t x = *s ? *s : 0x9E3779B9u;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  *s = x;
  return x;
}
static float unit(uint32_t *s) { return (float)(xs(s) >> 8) / 16777216.0f; } /* [0,1) */
static float noise(uint32_t *s) { return unit(s) * 2.0f - 1.0f; }
/* 1 +- amount, uniformly */
static float vary(uint32_t *s, float amount) { return 1.0f + amount * noise(s); }

typedef struct biquad {
  float b0, b1, b2, a1, a2, z1, z2;
} biquad;

/* RBJ cookbook filters. */
static void bq_set(biquad *f, int band, float hz, float q, float rate) {
  double w = 2.0 * VT_PI * (double)hz / (double)rate, c = cos(w), al = sin(w) / (2.0 * q);
  double a0 = 1.0 + al;
  if (band) {
    f->b0 = (float)(al / a0);
    f->b1 = 0.0f;
    f->b2 = (float)(-al / a0);
  } else {
    f->b0 = (float)((1.0 - c) / 2.0 / a0);
    f->b1 = (float)((1.0 - c) / a0);
    f->b2 = f->b0;
  }
  f->a1 = (float)(-2.0 * c / a0);
  f->a2 = (float)((1.0 - al) / a0);
  f->z1 = f->z2 = 0.0f;
}
static float bq(biquad *f, float x) {
  float y = f->b0 * x + f->z1;
  f->z1 = f->b1 * x - f->a1 * y + f->z2;
  f->z2 = f->b2 * x - f->a2 * y;
  return y;
}

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

/* ---- one key sound ------------------------------------------------------- */

size_t vt_keysound_render(int profile, int release, int big, uint32_t seed, uint32_t rate,
                          float *out, size_t cap) {
  prof p;
  uint32_t rng = seed * 2654435761u + 0x51EDu;
  biquad click_f, clack_f, rattle_f;
  float r = (float)rate, ph_bottom = 0.0f, ph_body[3] = {0.0f, 0.0f, 0.0f};
  float pitch, amp, td, longest, peak = 0.0f, rattle_t[3];
  size_t n, i;
  int k;
  if (!out || cap == 0 || rate < 8000) return 0;
  if (profile < 0 || profile >= VT_SOUND_PROFILE_COUNT) profile = VT_SOUND_TACTILE;
  p = k_prof[profile];
  (void)xs(&rng);

  if (release) {
    /* the keycap springing back up: lighter, higher, sooner */
    p.click_amp = p.rel_click;
    p.bottom_delay_ms = 0.5f;
    p.bottom_hz *= p.rel_pitch;
    p.bottom_amp *= p.rel_amp;
    p.bottom_ms *= 0.7f;
    p.clack_amp *= p.rel_amp;
    for (k = 0; k < 3; k++) {
      p.body_hz[k] *= p.rel_pitch;
      p.body_amp[k] *= p.rel_amp * 0.6f;
      p.body_ms[k] *= 0.7f;
    }
  }
  if (big) {
    /* long keys: deeper and longer, plus a stabiliser rattle */
    p.bottom_hz *= 0.65f;
    p.bottom_ms *= 1.5f;
    p.bottom_amp *= 1.2f;
    p.clack_hz *= 0.7f;
    for (k = 0; k < 3; k++) {
      p.body_hz[k] *= 0.8f;
      p.body_ms[k] *= 1.4f;
    }
  }
  /* every press a little different */
  pitch = vary(&rng, 0.05f);
  amp = vary(&rng, 0.12f);
  td = clampf(p.bottom_delay_ms * vary(&rng, 0.25f), 0.0f, 20.0f) / 1000.0f;
  p.click_hz *= vary(&rng, 0.08f);
  p.bottom_hz *= pitch;
  for (k = 0; k < 3; k++) {
    p.body_hz[k] *= pitch * vary(&rng, 0.03f);
    p.body_amp[k] *= vary(&rng, 0.2f);
  }
  for (k = 0; k < 3; k++) rattle_t[k] = 0.008f + 0.022f * unit(&rng);

  bq_set(&click_f, 1, clampf(p.click_hz, 200.0f, r * 0.45f), 1.8f, r);
  bq_set(&clack_f, 0, clampf(p.clack_hz, 200.0f, r * 0.45f), 0.7f, r);
  bq_set(&rattle_f, 1, clampf(3200.0f, 200.0f, r * 0.45f), 2.5f, r);
  longest = p.bottom_ms;
  for (k = 0; k < 3; k++)
    if (p.body_ms[k] > longest) longest = p.body_ms[k];
  if (p.clack_ms > longest) longest = p.clack_ms;
  /* about 40 dB down by the end (then the last 2 ms fade out) */
  n = (size_t)((td + 4.5f * longest / 1000.0f + (big ? 0.03f : 0.0f)) * r);
  if (n > cap) n = cap;

  {
    /* one-pole high-pass at 40 Hz: removes any offset */
    float hp_prev_x = 0.0f, hp_prev_y = 0.0f, hp_a = expf(-2.0f * (float)VT_PI * 40.0f / r);
    for (i = 0; i < n; i++) {
      float t = (float)i / r, s = 0.0f, nz = noise(&rng);
      /* click: from the start */
      if (p.click_amp > 0.0f)
        s += p.click_amp * 3.0f * bq(&click_f, nz) * expf(-t / (p.click_ms / 1000.0f));
      if (t >= td) {
        float u = t - td, attack = 1.0f - expf(-u / 0.0003f);
        /* bottom-out: the pitch falls a little as the cap settles */
        float f = p.bottom_hz * (1.0f + 0.25f * expf(-u / 0.002f));
        ph_bottom += 2.0f * (float)VT_PI * f / r;
        s += p.bottom_amp * sinf(ph_bottom) * attack * expf(-u / (p.bottom_ms / 1000.0f));
        for (k = 0; k < 3; k++) {
          ph_body[k] += 2.0f * (float)VT_PI * p.body_hz[k] / r;
          s += p.body_amp[k] * sinf(ph_body[k]) * attack * expf(-u / (p.body_ms[k] / 1000.0f));
        }
        s += p.clack_amp * 2.0f * bq(&clack_f, nz) * expf(-u / (p.clack_ms / 1000.0f));
        if (big) {
          float rt = 0.0f;
          for (k = 0; k < 3; k++)
            if (u >= rattle_t[k]) rt += 0.18f * expf(-(u - rattle_t[k]) / 0.0005f);
          s += rt * 3.0f * bq(&rattle_f, nz);
        }
      }
      {
        float y = hp_a * (hp_prev_y + s - hp_prev_x);
        hp_prev_x = s;
        hp_prev_y = y;
        s = y;
      }
      /* fade the last 2 ms so the end is silent */
      {
        float left = (float)(n - i) / r;
        if (left < 0.002f) s *= left / 0.002f;
      }
      out[i] = s;
      if (fabsf(s) > peak) peak = fabsf(s);
    }
  }
  if (peak > 0.0f) {
    float g = 0.5f * amp / peak * (release ? 0.7f : 1.0f);
    for (i = 0; i < n; i++) out[i] *= g;
  }
  return n;
}

/* ---- mixer -------------------------------------------------------------- */

int vt_mixer_init(vt_mixer *m, uint32_t rate, int profile) {
  size_t per = (size_t)rate / 4u, used = 0; /* up to 0.25 s each */
  int rel, big, v;
  memset(m, 0, sizeof(*m));
  m->rate = rate;
  m->profile = profile;
  m->rng = 0x1234567u;
  m->pool = (float *)malloc(per * 2u * 2u * VT_MIXER_VARIANTS * sizeof(float));
  if (!m->pool) return -1;
  for (rel = 0; rel < 2; rel++)
    for (big = 0; big < 2; big++)
      for (v = 0; v < VT_MIXER_VARIANTS; v++) {
        uint32_t seed = (uint32_t)(v * 7919 + rel * 104729 + big * 1299709 + profile * 31 + 1);
        size_t got = vt_keysound_render(profile, rel, big, seed, rate, m->pool + used, per);
        m->clips[rel][big][v].s = m->pool + used;
        m->clips[rel][big][v].n = (uint32_t)got;
        used += got;
      }
  return 0;
}

void vt_mixer_free(vt_mixer *m) {
  free(m->pool);
  memset(m, 0, sizeof(*m));
}

void vt_mixer_trigger(vt_mixer *m, uint8_t key, int release, float volume, uint32_t delay) {
  vt_mixer_voice *best = NULL;
  int i;
  float v = clampf(volume, 0.0f, 1.0f);
  if (!m->pool || v <= 0.0f) return;
  for (i = 0; i < VT_MIXER_VOICES; i++) {
    vt_mixer_voice *x = &m->voices[i];
    if (!x->clip) {
      best = x;
      break;
    }
    if (!best || x->age > best->age) best = x; /* steal the oldest */
  }
  best->clip = &m->clips[release ? 1 : 0][vt_keysound_is_big(key)]
                        [xs(&m->rng) % VT_MIXER_VARIANTS];
  best->pos = 0.0f;
  best->step = vary(&m->rng, 0.03f); /* a touch of pitch on top of the variant */
  best->gain = v * v * vary(&m->rng, 0.08f); /* loudness feels quadratic */
  best->delay = delay;
  best->age = 0;
}

/* Soft limiter: unchanged below 0.5, then bends smoothly towards 0.95. */
static float limit(float x) {
  float a = fabsf(x);
  if (a <= 0.5f) return x;
  a = 0.5f + 0.45f * tanhf((a - 0.5f) / 0.45f);
  return x < 0.0f ? -a : a;
}

int vt_mixer_render(vt_mixer *m, float *out, uint32_t frames, uint32_t channels) {
  uint32_t f, c;
  int i, playing = 0;
  for (f = 0; f < frames; f++) {
    float s = 0.0f;
    for (i = 0; i < VT_MIXER_VOICES; i++) {
      vt_mixer_voice *x = &m->voices[i];
      uint32_t k;
      float fr;
      if (!x->clip) continue;
      if (x->delay) {
        x->delay--;
        continue;
      }
      k = (uint32_t)x->pos;
      if (k + 1 >= x->clip->n) {
        x->clip = NULL;
        continue;
      }
      fr = x->pos - (float)k;
      s += x->gain * (x->clip->s[k] + (x->clip->s[k + 1] - x->clip->s[k]) * fr);
      x->pos += x->step;
    }
    s = limit(s);
    for (c = 0; c < channels; c++) out[f * channels + c] = s;
  }
  for (i = 0; i < VT_MIXER_VOICES; i++)
    if (m->voices[i].clip) {
      m->voices[i].age++;
      playing++;
    }
  return playing;
}
