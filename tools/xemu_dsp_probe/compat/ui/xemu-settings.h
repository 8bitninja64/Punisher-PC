/* Only the interpreter selection setting is read by the compiled dsp.c. */
#pragma once
#include <stdbool.h>
typedef struct { struct { bool use_dsp_jit; } audio; } ProbeConfig;
extern ProbeConfig g_config;
