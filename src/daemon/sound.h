/* Key sounds: plays the mechanical sounds from keysound.h through the
 * sound card. The device is only open while sounds are on. */
#ifndef VT_SOUND_H
#define VT_SOUND_H

#include <stddef.h>
#include <stdint.h>

typedef struct vt_sound vt_sound;

vt_sound *vt_sound_create(void);
void vt_sound_destroy(vt_sound *s);
/* Applies the settings: opens or closes the sound device and renders the
 * profile's sounds when it changes. volume 0..100. Returns 0, or -1 with a
 * reason in err (sounds then stay off). */
int vt_sound_configure(vt_sound *s, int on, unsigned volume, int profile, int release, char *err,
                       size_t errlen);
/* A physical key went down or up (auto-repeat is ignored). Input thread. */
void vt_sound_key(vt_sound *s, uint8_t key, int down);
/* Plays a short burst of typing (to try a profile). */
void vt_sound_test(vt_sound *s);
/* 1 while the device is open and playing. */
int vt_sound_active(const vt_sound *s);

#endif
