/* Synthetic programs for an isolated, unmodified xemu DSP C interpreter. */
#include "dsp_cpu.h"
#include <stdlib.h>
#include <string.h>

static int failures, checks, no_execute;
static unsigned reads, writes;
static uint32_t peripheral_address, peripheral_value;
int probe_dma(int disabled);
int probe_transport(int no_bootstrap);
#define CHECK(c) do { ++checks; if (!(c)) { ++failures; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static uint32_t read_peripheral(dsp_core_t *core, uint32_t address)
{
    (void)core; ++reads; peripheral_address = address; return 0x123456;
}
static void write_peripheral(dsp_core_t *core, uint32_t address, uint32_t value)
{
    (void)core; ++writes; peripheral_address = address; peripheral_value = value;
}
static void reset(dsp_core_t *core)
{
    memset(core, 0, sizeof(*core));
    core->read_peripheral = read_peripheral;
    core->write_peripheral = write_peripheral;
    dsp56k_reset_cpu(core);
}
static void step(dsp_core_t *core)
{
    if (!no_execute) dsp56k_execute_instruction(core);
}
static void program(dsp_core_t *core, unsigned address, uint32_t instruction)
{
    dsp56k_write_memory(core, DSP_SPACE_P, address, instruction);
}

int main(int argc, char **argv)
{
    no_execute = argc > 1 && strcmp(argv[1], "--no-execute") == 0;
    dsp_core_t *core = calloc(1, sizeof(*core));
    if (!core) return 2;
    reset(core);
    CHECK(core->pc == 0 && core->registers[DSP_REG_SP] == 0);
    CHECK(core->registers[DSP_REG_OMR] == 2);
    for (int i = 0; i < 8; ++i) CHECK(core->registers[DSP_REG_M0 + i] == 0xffff);

    /* Memory spaces are distinct; peripheral callbacks retain address/value. */
    dsp56k_write_memory(core, DSP_SPACE_X, 7, 0xabcdef);
    dsp56k_write_memory(core, DSP_SPACE_Y, 7, 0x123456);
    program(core, 7, 0x654321);
    CHECK(dsp56k_read_memory(core, DSP_SPACE_X, 7) == 0xabcdef);
    CHECK(dsp56k_read_memory(core, DSP_SPACE_Y, 7) == 0x123456);
    CHECK(dsp56k_read_memory(core, DSP_SPACE_P, 7) == 0x654321);
    dsp56k_write_memory(core, DSP_SPACE_X, DSP_MIXBUFFER_BASE + 3, 0xfedcba);
    CHECK(dsp56k_read_memory(core, DSP_SPACE_X, 0xc03) == 0xfedcba);
    CHECK(dsp56k_read_memory(core, DSP_SPACE_X, 0xffffc5) == 0x123456);
    CHECK(reads == 1 && peripheral_address == 0xffffc5);
    dsp56k_write_memory(core, DSP_SPACE_X, 0xffffd6, 0x55aa);
    CHECK(writes == 1 && peripheral_address == 0xffffd6 && peripheral_value == 0x55aa);

    /* Hand-encoded NOP, ADD #1,A; full accumulator expectation is 1 << 24. */
    reset(core); program(core, 0, 0); program(core, 1, 0x014180);
    step(core); CHECK(core->pc == 1);
    step(core); CHECK(core->pc == 2);
    CHECK(core->registers[DSP_REG_A1] == 1);
    CHECK(core->registers[DSP_REG_A0] == 0 && core->registers[DSP_REG_A2] == 0);

    /* REP #3 followed by ADD #2,A must add six and restore the old LC. */
    reset(core); core->registers[DSP_REG_LC] = 19;
    program(core, 0, 0x0603a0); program(core, 1, 0x014280);
    for (int i = 0; i < 4; ++i) step(core);
    CHECK(core->pc == 2 && core->registers[DSP_REG_A1] == 6);
    CHECK(core->registers[DSP_REG_LC] == 19);

    /* JSR 4; ADD #1,A; at 4: ADD #2,A; RTS. */
    reset(core); program(core, 0, 0x0d0004); program(core, 1, 0x014180);
    program(core, 4, 0x014280); program(core, 5, 0x00000c);
    step(core); CHECK(core->pc == 4 && core->registers[DSP_REG_SP] == 1);
    step(core); step(core); CHECK(core->pc == 1 && core->registers[DSP_REG_SP] == 0);
    step(core); CHECK(core->pc == 2 && core->registers[DSP_REG_A1] == 3);

    /* Modifying program memory must invalidate a previously decoded NOP. */
    reset(core); program(core, 0, 0); step(core);
    CHECK(core->pram_opcache[0] != NULL);
    program(core, 0, 0x0c0007); CHECK(core->pram_opcache[0] == NULL);
    core->pc = 0; step(core); CHECK(core->pc == 7);
    printf("DSP interpreter: %d checks, %d failures%s\n", checks, failures,
           no_execute ? " (intentional no-execution control)" : "");
    free(core);
    int dma_failed = probe_dma(argc > 1 && strcmp(argv[1], "--no-dma") == 0);
    int transport_failed = probe_transport(argc > 1 && strcmp(argv[1], "--no-bootstrap") == 0);
    return failures || dma_failed || transport_failed ? 1 : 0;
}
