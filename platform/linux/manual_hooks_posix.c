/* Linux counterpart of src/probe_audio_capture.c.
 *
 * The generator excludes these functions so the Windows host can wrap the
 * original generated code (the *_gen bodies) with an opt-in audio capture.
 * That capture is a Windows diagnostic; here each wrapper does exactly what
 * the Windows one does with capture disabled: call the original generated
 * function. The entry hooks observe only, except sub_00323100_enter, which
 * also feeds the PFB service request (functional on both hosts). */
#include "recomp_types.h"
#include <windows.h>

extern void sub_00298BCC_gen(void);
extern void sub_002988E1_gen(void);
extern void sub_0029A1E2_gen(void);
extern void sub_0029A635_gen(void);

void sub_00298BCC(void) { sub_00298BCC_gen(); }
void sub_002988E1(void) { sub_002988E1_gen(); }
void sub_0029A1E2(void) { sub_0029A1E2_gen(); }
void sub_0029A635(void) { sub_0029A635_gen(); }
void sub_0029B351_enter(void) {}
void sub_002971D7_enter(void) {}

extern void probe_pfb_request(void);  /* src/probe_pfb_capture.inc */

#include "patches/shared_hooks.inc"
extern void probe_fixup_throttle(void);  /* src/patches/fixup_throttle.inc, via probe_graphics_core.inc */

/* Same as Windows (src/probe_audio_capture.c): the fixup throttle at XDK D3D's
 * kick sites, then the PFB service request. */
void sub_00323100_enter(void)
{
    extern void punisher_pfb_service_request(void);
    uint32_t ret = MEM32(g_esp);
    if (ret == 0x00322F6Cu || ret == 0x0032301Bu)
        probe_fixup_throttle();
    probe_pfb_request();
    punisher_pfb_service_request();
}
