/* Both actual xemu backends are linked; this probe selects one at build time. */
#include "ui/xemu-settings.h"
#ifndef PROBE_USE_JIT
#define PROBE_USE_JIT 1
#endif
ProbeConfig g_config={{PROBE_USE_JIT!=0}};
