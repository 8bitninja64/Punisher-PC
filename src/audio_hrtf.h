/* HRTF convolution with the donor's arithmetic order and filter state.
 * Derived from xboxrecomp's xemu-adapted apu_state.h, LGPL-2.0-or-later.
 * Copyright (c) 2012 espes; 2018-2019 Jannik Vogel;
 * 2019-2025 Matt Borgerson. See external/xboxrecomp/src/apu/apu_state.h
 * and third_party for retained donor notices and license text.
 * The pinned xboxrecomp apu_state.h supplies HrtfFilter and parameter smoothing.
 * Products use SSE's per-lane float operations; accumulation retains tap order.
 * No floating-point mode, coefficient, or output threshold is changed. */
#pragma once
#include "apu_state.h"
#include <xmmintrin.h>

static inline __m128 punisher_hrtf_reverse4(const float *buf, int idx)
{
    if (idx >= 3) {
        __m128 values = _mm_loadu_ps(buf + idx - 3);
        return _mm_shuffle_ps(values, values, _MM_SHUFFLE(0,1,2,3));
    }
    return _mm_set_ps(buf[(idx + HRTF_BUFLEN - 3) % HRTF_BUFLEN],
                      buf[(idx + HRTF_BUFLEN - 2) % HRTF_BUFLEN],
                      buf[(idx + HRTF_BUFLEN - 1) % HRTF_BUFLEN], buf[idx]);
}

static inline void punisher_hrtf_process(HrtfFilter *f, float in[][2], float out[][2])
{
    float previous[2][HRTF_NUM_TAPS], old_delay = f->itd_cur;
    for (int ch = 0; ch < 2; ++ch)
        memcpy(previous[ch], f->ch[ch].hrir_coeff_cur, sizeof previous[ch]);
    hrtf_filter_step_parameters(f);
    int settled = !memcmp(&old_delay, &f->itd_cur, sizeof old_delay)
               && !memcmp(previous[0], f->ch[0].hrir_coeff_cur, sizeof previous[0])
               && !memcmp(previous[1], f->ch[1].hrir_coeff_cur, sizeof previous[1]);
    for (int n = 0; n < HRTF_SAMPLES_PER_FRAME; ++n) {
        /* Identical input/output bits prove this deterministic recurrence is
         * fixed for this call. A new target is checked again on the next call. */
        if (n && !settled) hrtf_filter_step_parameters(f);
        for (int ch = 0; ch < 2; ++ch) {
            float *buf = f->ch[ch].buf;
            float *coeff = f->ch[ch].hrir_coeff_cur;
            buf[f->buf_pos] = in[n][ch];
            float d = f->itd_cur * (ch == 0 ? +1.0f : -1.0f);
            if (d < 0.0f) d = 0.0f;
            int di = (int)d;
            float dfrac = d - di;
            int idx = f->buf_pos - di;
            if (idx < 0) idx += HRTF_BUFLEN;
            float acc = 0.0f;
            int k = 0;
            if (dfrac > 0.0f) {
                __m128 fraction = _mm_set1_ps(dfrac), rest = _mm_set1_ps(1 - dfrac);
                for (; k + 4 <= HRTF_NUM_TAPS; k += 4) {
                    int next = idx ? idx - 1 : HRTF_BUFLEN - 1;
                    __m128 samples = _mm_add_ps(_mm_mul_ps(punisher_hrtf_reverse4(buf, idx), rest),
                                               _mm_mul_ps(punisher_hrtf_reverse4(buf, next), fraction));
                    float products[4];
                    _mm_storeu_ps(products, _mm_mul_ps(_mm_loadu_ps(coeff + k), samples));
                    acc += products[0]; acc += products[1]; acc += products[2]; acc += products[3];
                    idx = idx >= 4 ? idx - 4 : idx + HRTF_BUFLEN - 4;
                }
                for (; k < HRTF_NUM_TAPS; ++k) {
                    int next = idx ? idx - 1 : HRTF_BUFLEN - 1;
                    float s = buf[idx] * (1 - dfrac) + buf[next] * dfrac;
                    acc += coeff[k] * s;
                    idx = next;
                }
            } else {
                for (; k + 4 <= HRTF_NUM_TAPS; k += 4) {
                    float products[4];
                    _mm_storeu_ps(products, _mm_mul_ps(_mm_loadu_ps(coeff + k), punisher_hrtf_reverse4(buf, idx)));
                    acc += products[0]; acc += products[1]; acc += products[2]; acc += products[3];
                    idx = idx >= 4 ? idx - 4 : idx + HRTF_BUFLEN - 4;
                }
                for (; k < HRTF_NUM_TAPS; ++k) {
                    acc += coeff[k] * buf[idx];
                    idx = idx ? idx - 1 : HRTF_BUFLEN - 1;
                }
            }
            out[n][ch] = acc;
        }
        f->buf_pos = f->buf_pos + 1 == HRTF_BUFLEN ? 0 : f->buf_pos + 1;
    }
}
