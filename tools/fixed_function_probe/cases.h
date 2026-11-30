#pragma once
#include <stdint.h>
/* Serialized test input only: production transport would share state per draw.
 * Offsets are explicit and asserted in main.cpp against the HLSL reader. */
typedef struct {
    uint32_t registers[2048];
    float composite[16],offset[4],inputs[8][4],current_weights[4];
    uint32_t flags[4];
    float aa[4];
} FixedCase;
typedef struct { float values[32];uint32_t valid[4]; } FixedResult;
#ifdef __cplusplus
extern "C" {
#endif
unsigned fixed_case_count(void);
int fixed_cases(FixedCase *cases,FixedResult *reference,int flip);
#ifdef __cplusplus
}
#endif
