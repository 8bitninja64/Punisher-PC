/* Standalone probe host declarations; no QEMU device/runtime implementation. */
#pragma once
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <inttypes.h>
#include <math.h>
#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define g_new0(type, count) ((type *)calloc((count), sizeof(type)))
#define g_new(type, count) ((type *)malloc((count) * sizeof(type)))
#define g_free(ptr) free(ptr)
#ifdef _WIN32
typedef ptrdiff_t ssize_t;
#endif
