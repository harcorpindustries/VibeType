#include "vibetype/keysound.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "vibetype/keys.h"

#define VT_PI 3.14159265358979323846

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

/* A key press, as it happens in a real keyboard, over about 5 ms:
 *   scrape  - the stem sliding down its housing (friction noise)
 *   click   - blue switches: the click jacket snapping partway down, a
 *             crisp tick of high noise
 *   bump    - brown switches: a faint tick at the tactile bump
 *   hit     - the stem bottoming out: a very short broadband tap that
 *             rings the keycap and stem (short, damped resonances) and the
 *             plate and case (lower, longer ones), a burst of noise for the
 *             plastic clack, and a desk thump
 * The release is the stem springing back and hitting the top of its
 * housing: brighter, lighter, less case. Long keys add a stabiliser
 * rattle and a lower case. Each resonance is a two-pole resonator, so the
 * tap gives the inharmonic ring of real plastic and metal. */
typedef struct mode {
  float hz, ms, amp;
} mode;

typedef struct prof {
  float travel_ms;           /* contact to bottom-out */
  float scrape, scrape_hz;   /* friction noise level and band */
  float click, click_at;     /* click level (0: none) and when (fraction of travel) */
  float bump;                /* tactile bump tick */
  float bright;              /* tap low-pass (Hz): harder plastic, brighter */
  mode cap[6];               /* keycap and stem: short, damped */
  mode body[6];              /* plate and case */
  float thump;               /* desk thump (about 90 Hz) */
  float clack, clack_hz, clack_ms; /* the noisy plastic "clack" of the hit */
  float up, up_bright;       /* release level and brightness */
} prof;

/* Plastic and metal in a keyboard are heavily damped: short resonances and
 * a burst of noise, not long pure tones (those sound electronic). */
static const prof k_prof[VT_SOUND_PROFILE_COUNT] = {
    /* clicky: blue switches, ABS caps, steel plate */
    {3.6f, 0.02f, 3000.0f, 0.9f, 0.55f, 0.0f, 6000.0f,
     {{1300, 3, .35f}, {1900, 2.5f, .30f}, {2600, 2, .25f}, {3400, 1.5f, .20f}, {4300, 1.2f, .15f},
      {5200, 1, .10f}},
     {{330, 12, .40f}, {560, 10, .35f}, {820, 8, .30f}, {1150, 6, .25f}, {1500, 5, .20f},
      {1950, 4, .15f}},
     0.12f, 0.50f, 3200.0f, 3.0f, 0.50f, 1.15f},
    /* tactile: brown switches, PBT caps */
    {3.8f, 0.03f, 2400.0f, 0.0f, 0.0f, 0.5f, 4800.0f,
     {{1100, 3.5f, .35f}, {1600, 3, .30f}, {2200, 2.5f, .25f}, {2900, 2, .20f}, {3600, 1.5f, .12f},
      {4400, 1.2f, .08f}},
     {{260, 16, .45f}, {440, 13, .40f}, {660, 10, .30f}, {920, 8, .25f}, {1250, 6, .20f},
      {1650, 5, .12f}},
     0.18f, 0.40f, 2600.0f, 3.5f, 0.45f, 1.10f},
    /* linear: red switches, ABS caps, plate mount */
    {3.4f, 0.015f, 2800.0f, 0.0f, 0.0f, 0.0f, 5500.0f,
     {{1250, 3, .40f}, {1800, 2.5f, .35f}, {2450, 2, .30f}, {3200, 1.6f, .22f}, {4000, 1.3f, .15f},
      {4900, 1, .10f}},
     {{300, 14, .40f}, {500, 11, .40f}, {750, 9, .30f}, {1050, 7, .25f}, {1400, 5.5f, .20f},
      {1850, 4.5f, .12f}},
     0.15f, 0.55f, 3000.0f, 3.0f, 0.50f, 1.15f},
    /* thocky: lubed linears, thick PBT caps, gasket mount with foam */
    {3.4f, 0.01f, 2000.0f, 0.0f, 0.0f, 0.0f, 3500.0f,
     {{900, 8, .40f}, {1350, 7, .35f}, {1800, 6, .30f}, {2400, 5, .20f}, {3000, 4, .12f},
      {3700, 3, .08f}},
     {{170, 40, .50f}, {290, 32, .45f}, {430, 26, .35f}, {620, 20, .25f}, {860, 15, .18f},
      {1150, 12, .12f}},
     0.30f, 0.0f, 2000.0f, 3.0f, 0.35f, 1.10f},
};

static const mode k_wire[3] = {{2300, 3, 1.0f}, {3400, 2.5f, .8f}, {4700, 2, .6f}};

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

/* Where a key sits across a US keyboard, 0 (left) .. 1 (right). */
float vt_keysound_key_x(uint8_t key) {
  static const char top[] = "qwertyuiop", mid[] = "asdfghjkl", low[] = "zxcvbnm";
  float x = 7.5f;
  if (key >= VT_KEY_A && key < VT_KEY_A + 26) {
    char c = (char)('a' + (key - VT_KEY_A));
    const char *p;
    if ((p = strchr(top, c)) != NULL) x = 2.0f + (float)(p - top);
    else if ((p = strchr(mid, c)) != NULL) x = 2.25f + (float)(p - mid);
    else if ((p = strchr(low, c)) != NULL) x = 2.75f + (float)(p - low);
  } else if (key >= VT_KEY_1 && key <= VT_KEY_1 + 9) {
    x = 1.5f + (float)(key - VT_KEY_1);
  } else {
    switch (key) {
      case VT_KEY_GRAVE: x = 0.5f; break;
      case VT_KEY_ESCAPE: x = 0.5f; break;
      case VT_KEY_MINUS: x = 11.5f; break;
      case VT_KEY_EQUAL: x = 12.5f; break;
      case VT_KEY_BACKSPACE: x = 14.0f; break;
      case VT_KEY_TAB: x = 0.75f; break;
      case VT_KEY_LBRACKET: x = 12.0f; break;
      case VT_KEY_RBRACKET: x = 13.0f; break;
      case VT_KEY_BACKSLASH: x = 14.25f; break;
      case VT_KEY_CAPSLOCK: x = 0.9f; break;
      case VT_KEY_SEMICOLON: x = 11.25f; break;
      case VT_KEY_QUOTE: x = 12.25f; break;
      case VT_KEY_ENTER: x = 14.0f; break;
      case VT_KEY_LSHIFT: x = 1.1f; break;
      case VT_KEY_COMMA: x = 9.75f; break;
      case VT_KEY_PERIOD: x = 10.75f; break;
      case VT_KEY_SLASH: x = 11.75f; break;
      case VT_KEY_RSHIFT: x = 13.6f; break;
      case VT_KEY_LCTRL: x = 0.6f; break;
      case VT_KEY_LMETA: x = 1.9f; break;
      case VT_KEY_LALT: x = 3.1f; break;
      case VT_KEY_SPACE: x = 7.0f; break;
      case VT_KEY_RALT: x = 11.3f; break;
      case VT_KEY_RMETA: x = 12.6f; break;
      case VT_KEY_MENU: x = 13.4f; break;
      case VT_KEY_RCTRL: x = 14.4f; break;
      default:
        if (key >= VT_KEY_INSERT && key <= VT_KEY_UP) x = 15.0f; /* navigation */
        break;
    }
  }
  return clampf(x / 15.0f, 0.0f, 1.0f);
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

/* Two-pole resonator: rings at hz, falling 1/e every ms milliseconds. */
typedef struct reso {
  float a1, a2, g, y1, y2;
} reso;

static void reso_set(reso *o, float hz, float ms, float amp, float rate) {
  float w = 2.0f * (float)VT_PI * clampf(hz, 20.0f, rate * 0.45f) / rate;
  float r = expf(-1000.0f / (clampf(ms, 0.2f, 500.0f) * rate));
  o->a1 = -2.0f * r * cosf(w);
  o->a2 = r * r;
  o->g = amp * (1.0f - r) * 4.0f;
  o->y1 = o->y2 = 0.0f;
}
static float reso_run(reso *o, float x) {
  float y = o->g * x - o->a1 * o->y1 - o->a2 * o->y2;
  o->y2 = o->y1;
  o->y1 = y;
  return y;
}

typedef struct biquad {
  float b0, b1, b2, a1, a2, z1, z2;
} biquad;

/* RBJ band-pass. */
static void bq_band(biquad *f, float hz, float q, float rate) {
  double w = 2.0 * VT_PI * (double)clampf(hz, 50.0f, rate * 0.45f) / (double)rate;
  double c = cos(w), al = sin(w) / (2.0 * q), a0 = 1.0 + al;
  f->b0 = (float)(al / a0);
  f->b1 = 0.0f;
  f->b2 = (float)(-al / a0);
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

/* ---- one key sound ------------------------------------------------------- */

size_t vt_keysound_render(int profile, int release, int big, uint32_t seed, uint32_t rate,
                          float *out, size_t cap) {
  prof p;
  uint32_t rng = seed * 2654435761u + 0x51EDu;
  reso cap_r[6], body_r[6], wire_r[3];
  biquad scrape_f, clack_f;
  float r = (float)rate, travel, hit_lp = 0.0f, hit_a, detune, level, longest = 0.0f, peak = 0.0f;
  float click_t, bump_t, rattle_t[2], thump, body_gain, cap_gain, scrape, clack;
  float hp_x = 0.0f, hp_y = 0.0f, hp_a, ck_x = 0.0f, ck_y = 0.0f, ck_a;
  size_t n, i;
  int k;
  if (!out || cap == 0 || rate < 8000) return 0;
  if (profile < 0 || profile >= VT_SOUND_PROFILE_COUNT) profile = VT_SOUND_TACTILE;
  p = k_prof[profile];
  (void)xs(&rng);

  /* this press: a little different every time */
  detune = vary(&rng, 0.025f);
  level = vary(&rng, 0.10f);
  travel = p.travel_ms * vary(&rng, 0.12f) / 1000.0f;
  scrape = p.scrape;
  thump = p.thump;
  body_gain = 1.0f;
  cap_gain = 1.0f;
  hit_a = expf(-2.0f * (float)VT_PI * p.bright / r); /* one-pole low-pass on the tap */
  click_t = p.click_at * travel;
  bump_t = 0.35f * travel;
  clack = p.clack; /* varied below (only where there is a clack) */
  if (release) {
    /* springing back: the top of the housing, brighter and lighter */
    travel *= 0.8f;
    hit_a = expf(-2.0f * (float)VT_PI * p.bright * p.up_bright / r);
    body_gain = 0.5f;
    thump = 0.0f;
    scrape *= 0.6f;
    p.bump = 0.0f;
    clack *= 0.7f;
    if (p.click > 0.0f) { /* blue switches click on the way up too, softer */
      p.click *= 0.6f;
      click_t = 0.3f * travel;
    }
  }
  if (big) {
    /* long keys: a lower, longer case and the stabiliser wire */
    for (k = 0; k < 6; k++) {
      p.body[k].hz *= 0.72f;
      p.body[k].ms *= 1.4f;
    }
    scrape *= 1.5f;
    thump *= 1.5f;
  }
  for (k = 0; k < 6; k++) {
    reso_set(&cap_r[k], p.cap[k].hz * detune * vary(&rng, 0.03f), p.cap[k].ms,
             p.cap[k].amp * vary(&rng, 0.2f), r);
    reso_set(&body_r[k], p.body[k].hz * detune * vary(&rng, 0.03f), p.body[k].ms,
             p.body[k].amp * vary(&rng, 0.2f), r);
    if (p.body[k].ms > longest) longest = p.body[k].ms;
    if (p.cap[k].ms > longest) longest = p.cap[k].ms;
  }
  for (k = 0; k < 3; k++)
    reso_set(&wire_r[k], k_wire[k].hz * vary(&rng, 0.06f), k_wire[k].ms, k_wire[k].amp, r);
  bq_band(&clack_f, p.clack_hz * (release ? p.up_bright : 1.0f), 0.9f, r);
  ck_a = expf(-2.0f * (float)VT_PI * 2500.0f / r); /* the click: noise above ~2.5 kHz */
  rattle_t[0] = travel + (3.0f + 3.0f * unit(&rng)) / 1000.0f;
  rattle_t[1] = travel + (8.0f + 6.0f * unit(&rng)) / 1000.0f;
  bq_band(&scrape_f, p.scrape_hz * vary(&rng, 0.1f), 1.2f, r);
  hp_a = expf(-2.0f * (float)VT_PI * 30.0f / r);
  if (clack > 0.0f) {
    clack *= vary(&rng, 0.15f);
    bq_band(&clack_f, p.clack_hz * vary(&rng, 0.12f) * (release ? p.up_bright : 1.0f), 0.9f, r);
  }

  /* about 40 dB down by the end (the last 2 ms fade out) */
  n = (size_t)((travel + 4.5f * longest / 1000.0f + (big ? 0.02f : 0.0f)) * r);
  if (n > cap) n = cap;
  for (i = 0; i < n; i++) {
    float t = (float)i / r, s = 0.0f, nz = noise(&rng), tap = 0.0f;
    /* scrape: grows as the stem travels, stops at the bottom */
    if (t < travel) s += scrape * (t / travel) * bq(&scrape_f, nz) * 4.0f;
    else (void)bq(&scrape_f, 0.0f);
    /* the click: a crisp tick of high noise, gone within a millisecond */
    {
      float hp = ck_a * (ck_y + nz - ck_x);
      ck_x = nz;
      ck_y = hp;
      if (p.click > 0.0f && t >= click_t)
        s += p.click * 1.6f * hp * expf(-(t - click_t) / 0.0006f);
    }
    /* the hit: 0.25 ms of noise, low-passed to the plastic's brightness */
    if (t >= travel) tap = nz * expf(-(t - travel) / 0.00025f);
    if (p.bump > 0.0f && t >= bump_t && t < bump_t + 0.0002f) tap += p.bump * nz;
    hit_lp = (1.0f - hit_a) * tap + hit_a * hit_lp;
    for (k = 0; k < 6; k++) {
      s += cap_gain * reso_run(&cap_r[k], hit_lp);
      s += body_gain * reso_run(&body_r[k], hit_lp);
    }
    if (t >= travel) {
      float u = t - travel;
      if (thump > 0.0f)
        s += thump * sinf(2.0f * (float)VT_PI * 90.0f * u) * (1.0f - expf(-u / 0.0005f)) *
             expf(-u / 0.006f);
      if (clack > 0.0f) /* plastic on plastic: band-passed noise, quickly gone */
        s += clack * 3.0f * bq(&clack_f, nz) * (1.0f - expf(-u / 0.0002f)) *
             expf(-u / (p.clack_ms / 1000.0f));
    }
    if (big) { /* the stabiliser wire rattles twice */
      float w = 0.0f, e = 0.0f;
      if ((t >= rattle_t[0] && t < rattle_t[0] + 0.0002f) ||
          (t >= rattle_t[1] && t < rattle_t[1] + 0.0002f))
        e = 0.25f * nz;
      for (k = 0; k < 3; k++) w += reso_run(&wire_r[k], e);
      s += w;
    }
    {
      float y = hp_a * (hp_y + s - hp_x); /* 30 Hz high-pass: no offset */
      hp_x = s;
      hp_y = y;
      s = y;
    }
    {
      float left = (float)(n - i) / r;
      if (left < 0.002f) s *= left / 0.002f;
    }
    out[i] = s;
    if (fabsf(s) > peak) peak = fabsf(s);
  }
  if (peak > 0.0f) {
    float g = 0.5f * level / peak * (release ? p.up : 1.0f);
    for (i = 0; i < n; i++) out[i] *= g;
  }
  return n;
}

/* ---- mixer -------------------------------------------------------------- */

int vt_mixer_init(vt_mixer *m, uint32_t rate, int profile) {
  /* reflections: a few milliseconds apart, different on each side */
  static const float ms_l[3] = {5.1f, 11.3f, 19.7f}, ms_r[3] = {6.7f, 13.9f, 23.3f};
  size_t per = (size_t)rate / 4u, used = 0; /* up to 0.25 s each */
  int rel, big, v;
  memset(m, 0, sizeof(*m));
  m->rate = rate;
  m->profile = profile;
  m->rng = 0x1234567u;
  for (v = 0; v < 3; v++) {
    m->tl[v] = (uint32_t)(ms_l[v] * (float)rate / 1000.0f);
    m->tr[v] = (uint32_t)(ms_r[v] * (float)rate / 1000.0f);
    if (m->tl[v] >= 4096u) m->tl[v] = 4095u;
    if (m->tr[v] >= 4096u) m->tr[v] = 4095u;
  }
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

static uint32_t key_hash(uint8_t key) {
  uint32_t h = (uint32_t)key * 2654435761u;
  h ^= h >> 15;
  h *= 2246822519u;
  h ^= h >> 13;
  return h;
}

void vt_mixer_trigger(vt_mixer *m, uint8_t key, int release, float volume, uint32_t delay) {
  vt_mixer_voice *best = NULL;
  int i;
  uint32_t kh = key_hash(key);
  float v = clampf(volume, 0.0f, 1.0f), g, pan, th;
  if (!m->pool || v <= 0.0f) return;
  for (i = 0; i < VT_MIXER_VOICES; i++) {
    vt_mixer_voice *x = &m->voices[i];
    if (!x->clip) {
      best = x;
      break;
    }
    if (!best || x->age > best->age) best = x; /* steal the oldest */
  }
  /* A key's own voice: it uses three of the takes, at its own pitch;
   * every press still varies a little. */
  best->clip = &m->clips[release ? 1 : 0][vt_keysound_is_big(key)]
                        [(kh + xs(&m->rng) % 3u) % VT_MIXER_VARIANTS];
  best->pos = 0.0f;
  best->step = (1.0f + 0.035f * ((float)(kh >> 8 & 0xFFFFu) / 32767.5f - 1.0f)) *
               vary(&m->rng, 0.01f);
  g = v * v * vary(&m->rng, 0.08f); /* loudness feels quadratic */
  /* equal-power pan: keys spread gently from left to right */
  pan = (vt_keysound_key_x(key) - 0.5f) * 0.6f;
  th = (pan + 1.0f) * (float)VT_PI * 0.25f;
  best->gl = g * cosf(th) * 1.41421356f;
  best->gr = g * sinf(th) * 1.41421356f;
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
  static const float gain[3] = {0.16f, 0.10f, 0.06f};
  uint32_t f, c;
  int i, playing = 0;
  for (f = 0; f < frames; f++) {
    float l = 0.0f, r = 0.0f, wl = 0.0f, wr = 0.0f;
    for (i = 0; i < VT_MIXER_VOICES; i++) {
      vt_mixer_voice *x = &m->voices[i];
      uint32_t k;
      float fr, s;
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
      s = x->clip->s[k] + (x->clip->s[k + 1] - x->clip->s[k]) * fr;
      l += x->gl * s;
      r += x->gr * s;
      x->pos += x->step;
    }
    /* the room: reflections of what was played, duller than the source */
    m->room[m->ridx & 4095u] = 0.5f * (l + r);
    for (i = 0; i < 3; i++) {
      wl += gain[i] * m->room[(m->ridx - m->tl[i]) & 4095u];
      wr += gain[i] * m->room[(m->ridx - m->tr[i]) & 4095u];
    }
    m->ridx++;
    m->lpl += 0.45f * (wl - m->lpl);
    m->lpr += 0.45f * (wr - m->lpr);
    /* once the echo has died away, make it exactly silent */
    if (fabsf(m->lpl) < 1e-7f) m->lpl = 0.0f;
    if (fabsf(m->lpr) < 1e-7f) m->lpr = 0.0f;
    l = limit(l + m->lpl);
    r = limit(r + m->lpr);
    if (channels >= 2) {
      out[(size_t)f * channels] = l;
      out[f * channels + 1] = r;
      for (c = 2; c < channels; c++) out[f * channels + c] = 0.0f;
    } else if (channels == 1) {
      out[f] = 0.5f * (l + r);
    }
  }
  for (i = 0; i < VT_MIXER_VOICES; i++)
    if (m->voices[i].clip) {
      m->voices[i].age++;
      playing++;
    }
  return playing;
}
