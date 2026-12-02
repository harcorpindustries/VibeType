/* Mechanical keyboard sounds, made from scratch (no recordings): a click,
 * the keycap bottoming out, the case ringing and a softer release, with a
 * little variation on every press. Pure computation: the service plays the
 * mixer's output through the sound card. */
#ifndef VIBETYPE_KEYSOUND_H
#define VIBETYPE_KEYSOUND_H

#include <stddef.h>
#include <stdint.h>

typedef enum vt_sound_profile {
  VT_SOUND_CLICKY,  /* blue switches: a sharp click on the way down */
  VT_SOUND_TACTILE, /* brown: a soft bump, a clear bottom-out */
  VT_SOUND_LINEAR,  /* red: smooth, a muted clack */
  VT_SOUND_THOCKY,  /* deep and muffled */
  VT_SOUND_PROFILE_COUNT
} vt_sound_profile;

/* "clicky", "tactile", ... (or -1) and back. */
int vt_sound_profile_from_name(const char *name);
const char *vt_sound_profile_name(int profile);

/* Renders one key sound (mono, peak about 0.5) into out. release: the key
 * coming up; big: a long key (space, enter, shift, ...), deeper with a
 * stabiliser rattle. seed varies pitch, timing and loudness. Returns the
 * number of samples written (at most cap; about 0.1 s is enough). */
size_t vt_keysound_render(int profile, int release, int big, uint32_t seed, uint32_t rate,
                          float *out, size_t cap);

/* Whether a key is a long one (sounds "big"). */
int vt_keysound_is_big(uint8_t key);
/* Where a key sits across a US keyboard: 0 (left) .. 1 (right). */
float vt_keysound_key_x(uint8_t key);

/* ---- mixer ------------------------------------------------------------- */

#define VT_MIXER_VOICES 16
#define VT_MIXER_VARIANTS 10

typedef struct vt_sound_clip {
  const float *s;
  uint32_t n;
} vt_sound_clip;

typedef struct vt_mixer_voice {
  const vt_sound_clip *clip; /* NULL = free */
  float pos, step, gl, gr;   /* gains per side: where the key sits */
  uint32_t delay; /* frames before it starts */
  uint32_t age;
} vt_mixer_voice;

typedef struct vt_mixer {
  uint32_t rate;
  int profile;
  float *pool;
  /* [press/release][normal/big][variant] */
  vt_sound_clip clips[2][2][VT_MIXER_VARIANTS];
  vt_mixer_voice voices[VT_MIXER_VOICES];
  uint32_t rng;
  /* a small room: early reflections off the desk and walls */
  float room[4096];
  uint32_t ridx, tl[3], tr[3];
  float lpl, lpr;
} vt_mixer;

/* Renders the profile's sounds at rate. Returns 0 or -1 (out of memory). */
int vt_mixer_init(vt_mixer *m, uint32_t rate, int profile);
void vt_mixer_free(vt_mixer *m);
/* Starts a key sound after delay frames. volume 0..1 (perceived loudness).
 * Each key keeps a voice of its own (pitch, and place left to right). */
void vt_mixer_trigger(vt_mixer *m, uint8_t key, int release, float volume, uint32_t delay);
/* Writes the playing sounds to out (frames x channels, interleaved; stereo
 * when channels >= 2), with a soft limiter so many keys at once never
 * clip. Returns the number of voices still playing. */
int vt_mixer_render(vt_mixer *m, float *out, uint32_t frames, uint32_t channels);

#endif
