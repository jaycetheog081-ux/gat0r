// language: C, file: tweaks.h, target: iOS 11, clang
#ifndef GTR_TWEAKS_H
#define GTR_TWEAKS_H

#include <stdbool.h>
#include <stddef.h>

/* Tweak injection state.
 *   0 = no injector found on this rootfs
 *   1 = injector present and loaded
 *   2 = injector present but disabled (renamed *.off)            */
int  gtr_tweak_state(void);
const char *gtr_tweak_injector(void);

/* Enable/disable injection by moving the injector dylibs aside and back.
 * Works on whichever of Substitute / Cydia Substrate this rootfs carries.
 * Returns false with a message when there is no injector to move. */
bool gtr_tweaks_apply(bool enable, char *msg, size_t cap);

/* Relaunch SpringBoard so the change takes effect. */
void gtr_tweaks_respring(void);

/* Safe mode = injection disabled + marker file, then respring. */
bool gtr_safe_mode_enter(char *msg, size_t cap);
bool gtr_safe_mode_exit(char *msg, size_t cap);
bool gtr_safe_mode_active(void);

#endif
