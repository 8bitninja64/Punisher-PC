/* Integer crosstalk candidate, checked against the title's DSP program in xemu.
   The pinned SDK identifies the recurrence; full accumulator precision until
   each DSP memory write is essential, particularly when output bins are nonzero. */
#include "audio_crosstalk.h"
#include <assert.h>

static int32_t store_sample(int64_t accumulator)
{
    const int64_t scale = INT64_C(8388608);
    /* DSP memory writes truncate toward negative infinity, then saturate. */
    int64_t sample = accumulator >= 0 ? accumulator / scale : -((-accumulator + scale - 1) / scale);
    if (sample > 8388607) return 8388607;
    if (sample < -8388608) return -8388608;
    return (int32_t)sample;
}

void punisher_crosstalk_process(PunisherCrosstalk *state,
                               const int32_t *inputs[4], int32_t *outputs[4],
                               unsigned samples, int cross)
{
    const int64_t pole = 0x7645a1, feed = 0xf88313 - 0x1000000;
    const int64_t scale = INT64_C(8388608);
    for (unsigned pair = 0; pair < 2; ++pair) {
        unsigned at = state->position[pair];
        assert(at < 11);
        for (unsigned i = 0; i < samples; ++i) {
            int32_t left_input = inputs[pair * 2][i], right_input = inputs[pair * 2 + 1][i];
            int64_t left_filter = pole * state->lowpass[pair][0] + feed * state->delay[pair][0][at];
            int64_t right_filter = pole * state->lowpass[pair][1] + feed * state->delay[pair][1][at];
            state->lowpass[pair][0] = store_sample(left_filter);
            state->lowpass[pair][1] = store_sample(right_filter);
            int64_t left = right_filter + scale * left_input;
            int64_t right = left_filter + scale * right_input;
            state->delay[pair][0][at] = store_sample(left);
            state->delay[pair][1][at] = store_sample(right);
            outputs[pair * 2][i] = store_sample((cross ? left : scale * left_input) + scale * outputs[pair * 2][i]);
            outputs[pair * 2 + 1][i] = store_sample((cross ? right : scale * right_input) + scale * outputs[pair * 2 + 1][i]);
            if (++at == 11) at = 0;
        }
        state->position[pair] = at;
    }
}
