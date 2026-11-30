/* The probe includes the real C backend only. JIT selection fails explicitly. */
#include "dsp_internal.h"
#include "ui/xemu-settings.h"
ProbeConfig g_config = { { false } };
const DSPOps jit_dsp_ops = { 0 };
void dsp_jit_init(DSPState *dsp)
{
    (void)dsp;
    fprintf(stderr, "This isolated reference probe does not contain the JIT backend\n");
    abort();
}
