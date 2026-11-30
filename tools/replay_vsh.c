/* Replay a private GPU vertex snapshot without launching the game. */
#include <stdio.h>
#include <stdint.h>
#include "nv2a_vsh_interp.h"
int main(int argc, char **argv) {
    uint32_t header[4], program[NV2A_VSH_SLOTS][4];
    float constants[NV2A_VSH_CONSTANTS][4], input[NV2A_VSH_INPUTS][4];
    Nv2aVshOutput output;
    if (argc != 2) return 2;
    FILE *f = fopen(argv[1], "rb");
    if (!f) return 3;
    int ok = fread(header, sizeof header, 1, f) &&
        fread(program, sizeof program, 1, f) &&
        fread(constants, sizeof constants, 1, f) &&
        fread(input, sizeof input, 1, f);
    fclose(f);
    if (!ok || header[0] != 0x56534831u || header[3] != 1) return 4;
    for (unsigned i=0; i<NV2A_VSH_SLOTS; ++i) nv2a_vsh_set_instruction(i, program[i]);
    for (unsigned i=0; i<NV2A_VSH_CONSTANTS; ++i) nv2a_vsh_set_constant(i, constants[i]);
    nv2a_vsh_set_start_slot(header[1]); nv2a_vsh_set_cxt_write(header[2]);
    for (unsigned i=0; i<NV2A_VSH_INPUTS; ++i)
        printf("v%u %.9g %.9g %.9g %.9g\n",i,input[i][0],input[i][1],input[i][2],input[i][3]);
    if (!nv2a_vsh_run((const float (*)[4])input, &output)) return 5;
    printf("position %.9g %.9g %.9g %.9g\n",output.pos[0],output.pos[1],output.pos[2],output.pos[3]);
    return 0;
}
