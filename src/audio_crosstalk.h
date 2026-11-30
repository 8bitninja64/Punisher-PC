#ifndef PUNISHER_AUDIO_CROSSTALK_H
#define PUNISHER_AUDIO_CROSSTALK_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Candidate native DSP effect; currently exercised offline, not runtime-linked.
   Samples are signed 24-bit integers. Callers supply the image's buffer routing. */
typedef struct PunisherCrosstalk {
    int32_t delay[2][2][11];
    int32_t lowpass[2][2];
    unsigned position[2];
} PunisherCrosstalk;
void punisher_crosstalk_process(PunisherCrosstalk *state,
                               const int32_t *inputs[4], int32_t *outputs[4],
                               unsigned samples, int cross);
#ifdef __cplusplus
}
#endif
#endif
