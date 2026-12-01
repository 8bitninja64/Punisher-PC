#ifndef PUNISHER_FRAME_CAP_H
#define PUNISHER_FRAME_CAP_H
#ifdef __cplusplus
extern "C" {
#endif
/* The game thread's frame limiter (src/patches/shared_hooks.inc,
 * PUNISHER_FRAME_CAP at start). Any thread may call this; the game thread
 * takes the new limit at its next frame. 0 = uncapped. */
void punisher_frame_cap_set(int fps);
#ifdef __cplusplus
}
#endif
#endif
