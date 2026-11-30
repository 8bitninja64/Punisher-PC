/* GP device boundary. Callers serialize all operations, including bus callbacks. */
#pragma once
#include <stddef.h>
#include <stdint.h>
typedef struct PunisherGp PunisherGp;
typedef struct PunisherGpBus {
    void *opaque;
    int (*physical)(void *, uint32_t, void *, size_t, int write);
    uint32_t (*register_read)(void *, uint32_t);
    void (*register_write)(void *, uint32_t, uint32_t);
} PunisherGpBus;
PunisherGp *punisher_gp_create(PunisherGpBus bus);
void punisher_gp_destroy(PunisherGp *gp);
int punisher_gp_read(PunisherGp *gp, uint32_t offset, uint32_t *value);
int punisher_gp_write(PunisherGp *gp, uint32_t offset, uint32_t value);
/* Returns 1 on completed DSP frame, 0 while reset is held, -1 on bus/budget fault.
   Mix words are signed 24-bit values in 32-bit containers, 32 bins x 32 samples. */
int punisher_gp_frame(PunisherGp *gp, const int32_t input[1024], int32_t output[1024], uint32_t cycle_budget);
unsigned punisher_gp_fault(const PunisherGp *gp);
uint32_t punisher_gp_cycles(const PunisherGp *gp);

/* Versioned C boundary for an independently built backend. All allocations
   and destruction remain in the providing module; callbacks use Windows x64 C. */
typedef struct PunisherGpApi {
    uint32_t version,size;
    const char *name;
    PunisherGp *(*create)(PunisherGpBus);
    void (*destroy)(PunisherGp *);
    int (*read)(PunisherGp *,uint32_t,uint32_t *);
    int (*write)(PunisherGp *,uint32_t,uint32_t);
    int (*frame)(PunisherGp *,const int32_t *,int32_t *,uint32_t);
    unsigned (*fault)(const PunisherGp *);
    uint32_t (*cycles)(const PunisherGp *);
} PunisherGpApi;
const PunisherGpApi *punisher_gp_get_api(void);
