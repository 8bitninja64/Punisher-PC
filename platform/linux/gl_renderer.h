/* OpenGL NV2A back end for the native Linux build (experimental).
 * punisher_gl_renderer_init registers it when PUNISHER_RENDERER=gl and the
 * pushbuffer executor is enabled (RECOMP_PB_EXEC); it returns 1 if registered.
 * Call before the title starts submitting GPU work. */
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
int punisher_gl_renderer_init(void);
void punisher_gl_renderer_shutdown(void);
#ifdef __cplusplus
}
#endif
