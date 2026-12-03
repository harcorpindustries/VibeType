/* Key sounds: well-formed, distinct per profile, varied per press, and a
 * mix of many keys never clips. */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "vibetype/keys.h"
#include "vibetype/keysound.h"
#include "vt_test.h"

#define RATE 48000u
#define CAP (RATE / 4u)

static float g_buf[CAP], g_buf2[CAP];

/* How deep a sound is: the share of its energy below about 700 Hz. */
static double low_share(const float *s, size_t n) {
  double lo = 0.0, all = 0.0, y = 0.0, a = exp(-2.0 * 3.14159265 * 700.0 / RATE);
  size_t i;
  for (i = 0; i < n; i++) {
    y = (1.0 - a) * s[i] + a * y;
    lo += y * y;
    all += (double)s[i] * s[i];
  }
  return all > 0.0 ? lo / all : 0.0;
}
static double rms(const float *s, size_t n) {
  double e = 0.0;
  size_t i;
  for (i = 0; i < n; i++) e += (double)s[i] * s[i];
  return n ? sqrt(e / (double)n) : 0.0;
}
static float peak(const float *s, size_t n) {
  float p = 0.0f;
  size_t i;
  for (i = 0; i < n; i++) {
    if (!(s[i] == s[i])) return 99.0f; /* NaN */
    if (fabsf(s[i]) > p) p = fabsf(s[i]);
  }
  return p;
}

int main(void) {
  int pr;
  double deep[VT_SOUND_PROFILE_COUNT];
  for (pr = 0; pr < VT_SOUND_PROFILE_COUNT; pr++) {
    size_t n = vt_keysound_render(pr, 0, 0, 7, RATE, g_buf, CAP), n2;
    float p = peak(g_buf, n);
    VT_CHECK(n > RATE / 100u && n < CAP); /* 10 ms .. 0.25 s */
    VT_CHECK(p > 0.3f && p < 0.6f);
    VT_CHECK(fabsf(g_buf[n - 1]) < 1e-3f); /* ends in silence */
    deep[pr] = low_share(g_buf, n);
    /* every press differs */
    n2 = vt_keysound_render(pr, 0, 0, 8, RATE, g_buf2, CAP);
    VT_CHECK(n2 != n || memcmp(g_buf, g_buf2, n * sizeof(float)) != 0);
    /* the same seed is the same sound */
    n2 = vt_keysound_render(pr, 0, 0, 7, RATE, g_buf2, CAP);
    VT_CHECK(n2 == n && memcmp(g_buf, g_buf2, n * sizeof(float)) == 0);
    /* release: quieter */
    {
      double press = rms(g_buf, n);
      size_t nr = vt_keysound_render(pr, 1, 0, 7, RATE, g_buf2, CAP);
      VT_CHECK(nr > 0 && peak(g_buf2, nr) < 0.45f);
      VT_CHECK(rms(g_buf2, nr) < press);
    }
    /* long keys: deeper */
    {
      size_t nb = vt_keysound_render(pr, 0, 1, 7, RATE, g_buf2, CAP);
      VT_CHECK(nb > 0 && peak(g_buf2, nb) < 0.6f);
      VT_CHECK(low_share(g_buf2, nb) > deep[pr]);
    }
    VT_CHECK_EQ_INT(vt_sound_profile_from_name(vt_sound_profile_name(pr)), pr);
  }
  printf("low share: clicky %.3f, tactile %.3f, linear %.3f, thocky %.3f\n", deep[0], deep[1],
         deep[2], deep[3]);
  VT_CHECK(deep[VT_SOUND_THOCKY] > deep[VT_SOUND_CLICKY] * 1.5);
  VT_CHECK(deep[VT_SOUND_THOCKY] > deep[VT_SOUND_TACTILE]);
  VT_CHECK(vt_keysound_key_x(VT_KEY_Q) < 0.25f && vt_keysound_key_x(VT_KEY_P) > 0.65f);
  VT_CHECK_EQ_INT(vt_sound_profile_from_name("banjo"), -1);
  VT_CHECK(vt_keysound_is_big(VT_KEY_SPACE) && !vt_keysound_is_big(VT_KEY_A));
  VT_CHECK_EQ_INT((int)vt_keysound_render(0, 0, 0, 1, RATE, g_buf, 0), 0);

  /* Mixer: 24 keys at once at full volume (more than there are voices)
   * stay below full scale; all sound ends; nothing plays at volume 0. */
  {
    vt_mixer m;
    float *out = (float *)malloc(sizeof(float) * RATE * 2u);
    float p = 0.0f;
    int k, playing;
    uint32_t f;
    VT_CHECK(out != NULL);
    VT_CHECK_EQ_INT(vt_mixer_init(&m, RATE, VT_SOUND_THOCKY), 0);
    for (k = 0; k < 24; k++) vt_mixer_trigger(&m, (uint8_t)(VT_KEY_A + k), 0, 1.0f, 0);
    playing = vt_mixer_render(&m, out, RATE / 20u, 2); /* the first 50 ms */
    VT_CHECK(playing > 0 && playing <= VT_MIXER_VOICES);
    for (f = 0; f < RATE / 20u * 2u; f++)
      if (fabsf(out[f]) > p) p = fabsf(out[f]);
    printf("24 keys at once: peak %.3f\n", (double)p);
    VT_CHECK(p > 0.4f && p < 0.96f);
    VT_CHECK(out[0] == out[0]); /* not NaN */
    playing = vt_mixer_render(&m, out, RATE / 2u, 2);
    VT_CHECK_EQ_INT(playing, 0);
    VT_CHECK(peak(out + RATE / 2u, RATE / 2u) == 0.0f); /* silent after */

    vt_mixer_trigger(&m, VT_KEY_A, 0, 0.0f, 0);
    vt_mixer_render(&m, out, 4800, 2);
    VT_CHECK(peak(out, 9600) == 0.0f);

    /* a delayed start: silent first, then sound */
    vt_mixer_trigger(&m, VT_KEY_A, 0, 0.5f, 2000);
    vt_mixer_render(&m, out, 6000, 1);
    VT_CHECK(peak(out, 2000) == 0.0f);
    VT_CHECK(peak(out + 2000, 4000) > 0.01f);
    /* quieter at lower volume (perceived: squared) */
    {
      float loud, soft;
      vt_mixer_render(&m, out, RATE, 1);
      vt_mixer_trigger(&m, VT_KEY_B, 0, 1.0f, 0);
      vt_mixer_render(&m, out, 4800, 1);
      loud = peak(out, 4800);
      vt_mixer_render(&m, out, RATE, 1);
      vt_mixer_trigger(&m, VT_KEY_B, 0, 0.5f, 0);
      vt_mixer_render(&m, out, 4800, 1);
      soft = peak(out, 4800);
      VT_CHECK(soft < loud * 0.4f && soft > 0.0f);
    }
    /* stereo: a left-hand key is louder on the left, a right-hand one on
     * the right */
    {
      double el = 0.0, er = 0.0;
      vt_mixer_render(&m, out, RATE, 2);
      vt_mixer_trigger(&m, VT_KEY_Q, 0, 1.0f, 0);
      vt_mixer_render(&m, out, 9600, 2);
      for (f = 0; f < 9600; f++) {
        el += (double)out[2 * f] * out[2 * f];
        er += (double)out[2 * f + 1] * out[2 * f + 1];
      }
      VT_CHECK(el > er * 1.3);
      el = er = 0.0;
      vt_mixer_render(&m, out, RATE, 2);
      vt_mixer_trigger(&m, VT_KEY_P, 0, 1.0f, 0);
      vt_mixer_render(&m, out, 9600, 2);
      for (f = 0; f < 9600; f++) {
        el += (double)out[2 * f] * out[2 * f];
        er += (double)out[2 * f + 1] * out[2 * f + 1];
      }
      VT_CHECK(er > el * 1.3);
    }
    vt_mixer_free(&m);
    free(out);
  }
  VT_TEST_MAIN_END();
}
