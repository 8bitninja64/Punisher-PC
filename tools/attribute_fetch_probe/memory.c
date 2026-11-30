#include <stddef.h>
/* Same pure getter contract as xbox_memory_layout.c, in a separate TU so
 * both extracted decoders pay the real out-of-line call where they use it. */
ptrdiff_t probe_memory_offset;
ptrdiff_t xbox_GetMemoryOffset(void) { return probe_memory_offset; }
