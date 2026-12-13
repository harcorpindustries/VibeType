/* Renders each key sound profile typing a sentence (and a few chords) to
 * WAV files, to listen to the sounds without installing anything:
 *   keysound_demo OUTDIR  ->  OUTDIR/keysound-clicky.wav, ... */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "vibetype/keys.h"
#include "vibetype/keysound.h"

#define RATE 48000u
#define BLOCK 240u

typedef struct ev {
  double t;
  uint8_t key, up;
} ev;

static int by_time(const void *a, const void *b) {
  double d = ((const ev *)a)->t - ((const ev *)b)->t;
  return d < 0.0 ? -1 : d > 0.0 ? 1 : 0;
}

static uint8_t key_of(char c) {
  if (c >= 'a' && c <= 'z') return (uint8_t)(VT_KEY_A + (c - 'a'));
  if (c == ' ') return VT_KEY_SPACE;
  if (c == '.') return VT_KEY_PERIOD;
  if (c == ',') return VT_KEY_COMMA;
  if (c == '\n') return VT_KEY_ENTER;
  return 0;
}

static void put16(FILE *f, unsigned v) {
  (void)fputc((int)(v & 0xFF), f);
  (void)fputc((int)((v >> 8) & 0xFF), f);
}
static void put32(FILE *f, unsigned long v) {
  put16(f, (unsigned)(v & 0xFFFF));
  put16(f, (unsigned)((v >> 16) & 0xFFFF));
}

int main(int argc, char **argv) {
  static const char text[] =
      "the quick brown fox jumps over the lazy dog.\nhello, world. typing on vibetype\n";
  /* chords: keys together, as VibeType users press them */
  static const char *const chords[] = {"the", "and", "you"};
  const char *dir = argc > 1 ? argv[1] : ".";
  ev evs[512];
  int n = 0, pr;
  unsigned rng = 12345u;
  double t = 0.3;
  size_t i;
  for (i = 0; text[i] && n + 2 < 400; i++) {
    uint8_t k = key_of(text[i]);
    double hold;
    rng = rng * 1103515245u + 12345u;
    t += 0.09 + 0.08 * (double)((rng >> 16) % 1000u) / 1000.0; /* about 75 wpm */
    rng = rng * 1103515245u + 12345u;
    hold = 0.06 + 0.05 * (double)((rng >> 16) % 1000u) / 1000.0;
    if (!k) continue;
    evs[n].t = t;
    evs[n].key = k;
    evs[n++].up = 0;
    evs[n].t = t + hold;
    evs[n].key = k;
    evs[n++].up = 1;
  }
  t += 0.6;
  for (i = 0; i < sizeof(chords) / sizeof(chords[0]); i++) {
    size_t j;
    for (j = 0; chords[i][j]; j++) {
      evs[n].t = t + 0.012 * (double)j;
      evs[n].key = key_of(chords[i][j]);
      evs[n++].up = 0;
      evs[n].t = t + 0.12 + 0.01 * (double)j;
      evs[n].key = key_of(chords[i][j]);
      evs[n++].up = 1;
    }
    t += 0.5;
  }
  qsort(evs, (size_t)n, sizeof(ev), by_time);

  for (pr = 0; pr < VT_SOUND_PROFILE_COUNT; pr++) {
    vt_mixer m;
    char path[1024];
    FILE *f;
    uint32_t frames = (uint32_t)((t + 0.5) * RATE), done = 0;
    int e = 0;
    float buf[BLOCK * 2];
    if (vt_mixer_init(&m, RATE, pr) != 0) return 1;
    (void)snprintf(path, sizeof(path), "%s/keysound-%s.wav", dir, vt_sound_profile_name(pr));
    f = fopen(path, "wb");
    if (!f) {
      (void)fprintf(stderr, "cannot write %s\n", path);
      return 1;
    }
    (void)fwrite("RIFF", 1, 4, f);
    put32(f, 36ul + (unsigned long)frames * 4ul);
    (void)fwrite("WAVEfmt ", 1, 8, f);
    put32(f, 16);
    put16(f, 1);
    put16(f, 2);
    put32(f, RATE);
    put32(f, (unsigned long)RATE * 4u);
    put16(f, 4);
    put16(f, 16);
    (void)fwrite("data", 1, 4, f);
    put32(f, (unsigned long)frames * 4ul);
    while (done < frames) {
      uint32_t len = frames - done < BLOCK ? frames - done : BLOCK, k;
      /* start what falls in this block, at its exact frame */
      while (e < n && evs[e].t * RATE < (double)(done + len)) {
        double at = evs[e].t * RATE - (double)done;
        vt_mixer_trigger(&m, evs[e].key, evs[e].up, 0.8f, at > 0.0 ? (uint32_t)at : 0u);
        e++;
      }
      vt_mixer_render(&m, buf, len, 2);
      for (k = 0; k < len * 2u; k++) {
        float s = buf[k] * 32767.0f;
        int v = (int)(s < -32768.0f ? -32768.0f : s > 32767.0f ? 32767.0f : s);
        put16(f, (unsigned)(v & 0xFFFF));
      }
      done += len;
    }
    (void)fclose(f);
    vt_mixer_free(&m);
    printf("wrote %s\n", path);
  }
  return 0;
}
