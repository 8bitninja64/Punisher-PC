#ifndef PUNISHER_IMAGE_BLIT_H
#define PUNISHER_IMAGE_BLIT_H
#include <stdint.h>
#include <stddef.h>

/* Hash-gated XDK object handles/subchannels observed in title initialization.
 * NV062 surface state and NV09F SRCCOPY semantics; no generated game code. */
typedef struct {
    uint32_t surface_object, blit_object, format, pitches, source, destination;
    uint32_t operation, input, output;
} ProbeImageBlit;
/* 0: not handled, 1: handled, -1: invalid/unsupported submitted copy. */
int probe_image_blit(ProbeImageBlit *, uint32_t subchannel, uint32_t method,
    uint32_t parameter, uint8_t *physical, size_t physical_size, void (*prepare)(uint32_t,uint32_t,uint32_t,uint32_t),
    void (*written)(uint32_t,uint32_t));
#endif
