/* Real xemu wrapper/backend/peripheral path, driven with synthetic host memory. */
#include "dsp.h"
#include "dsp_cpu.h"
#include "dsp_dma_regs.h"
#include "qemu/bswap.h"

static int checks, failures;
#define CHECK(c) do { ++checks; if (!(c)) { ++failures; printf("Transport FAIL line %d: %s\n", __LINE__, #c); } } while (0)
typedef struct { uint8_t bytes[0x3000]; unsigned reads, writes; size_t last_length; } Scratch;
static void scratch_rw(void *opaque, uint8_t *buffer, uint32_t address, size_t length, bool write)
{
    Scratch *s = opaque;
    assert(address <= sizeof(s->bytes) && length <= sizeof(s->bytes) - address);
    s->last_length = length;
    if (write) { ++s->writes; memcpy(s->bytes + address, buffer, length); }
    else { ++s->reads; memcpy(buffer, s->bytes + address, length); }
}
static void unexpected_fifo(void *opaque, uint8_t *buffer, unsigned index, size_t length, bool write)
{
    (void)opaque; (void)buffer; (void)index; (void)length; (void)write;
    fprintf(stderr, "Unexpected FIFO access in wrapper fixture\n"); abort();
}
int probe_transport(int no_bootstrap)
{
    Scratch scratch = { 0 };
    DSPState *dsp = dsp_init(&scratch, scratch_rw, unexpected_fifo, true);
    assert(dsp);
    CHECK(dsp->is_gp && dsp->save_cycles == 0);
    dsp_sync_to_vm(dsp);
    CHECK(dsp->core.pc == 0 && dsp->core.registers[DSP_REG_OMR] == 2);
    /* Bootstrap reads exactly 0x800 little-endian dwords, retaining low 24 bits. */
    for (unsigned i = 0; i < 0x800; ++i) dsp_write_memory(dsp, 'P', i, 0x555555);
    dsp_write_memory(dsp, 'P', 0, 0); dsp_step(dsp); /* populate opcache first */
    for (unsigned i = 0; i < 0x800; ++i) stl_le_p(scratch.bytes + i * 4, 0xab000000 | i);
    stl_le_p(scratch.bytes, 0xff0c0007); /* JMP 7 instead of the decoded NOP */
    dsp_write_memory(dsp, 'P', 0x800, 0xabcdef);
    if (!no_bootstrap) dsp_bootstrap(dsp);
    CHECK(scratch.reads == 1 && scratch.last_length == 0x2000);
    CHECK(dsp_read_memory(dsp, 'P', 0) == 0x0c0007);
    int all_words = 1;
    for (unsigned i = 1; i < 0x800; ++i) all_words &= dsp_read_memory(dsp, 'P', i) == i;
    CHECK(all_words);
    CHECK(dsp_read_memory(dsp, 'P', 0x800) == 0xabcdef);
    dsp_reset(dsp); dsp_step(dsp); dsp_sync_to_vm(dsp);
    CHECK(dsp->core.pc == 7); /* reset retains program memory; bootstrap invalidates cache */

    /* Peripheral DMA path must reach the real transfer and completion registers. */
    const uint32_t descriptor[] = { NODE_POINTER_EOL, (0xf << 5) | (6 << 10), 1, 0x1807, 0, 0x2100, 3 };
    for (unsigned i = 0; i < ARRAY_SIZE(descriptor); ++i) dsp_write_memory(dsp, 'X', 0x100 + i, descriptor[i]);
    stl_le_p(scratch.bytes + 0x2100, 0xff123456);
    dsp_write_memory(dsp, 'X', 0xffffd7, 0x17);
    dsp_write_memory(dsp, 'X', 0xffffd5, 0x100);
    dsp_write_memory(dsp, 'X', 0xffffd4, 0x100);
    CHECK(dsp_read_memory(dsp, 'X', 0xffffd7) == 0x17);
    CHECK(dsp_read_memory(dsp, 'X', 0xffffd5) == 0x100);
    dsp_write_memory(dsp, 'X', 0xffffd6, DMA_CONTROL_ACTION_START);
    CHECK(dsp_read_memory(dsp, 'Y', 7) == 0x123456);
    CHECK(dsp_read_memory(dsp, 'X', 0xffffd4) == NODE_POINTER_EOL);
    CHECK(dsp_read_memory(dsp, 'X', 0xffffc5) & 0x80);
    dsp_write_memory(dsp, 'X', 0xffffc5, 0x80);
    CHECK(!(dsp_read_memory(dsp, 'X', 0xffffc5) & 0x80));
    dsp_start_frame(dsp);
    CHECK(dsp_read_memory(dsp, 'X', 0xffffc5) & 2);
    dsp_write_memory(dsp, 'X', 0xffffc5, 2);
    CHECK(!(dsp_read_memory(dsp, 'X', 0xffffc5) & 2));
    dsp_write_memory(dsp, 'X', 0xffffc4, 1);
    CHECK(dsp_get_halt_requested(dsp));
    dsp_set_halt_requested(dsp, false);
    CHECK(!dsp_get_halt_requested(dsp));

    /* Exact instruction boundary/residual cycle accounting in the C backend. */
    dsp_reset(dsp); dsp_set_cycle_count(dsp, 0);
    for (unsigned i = 0; i < 4; ++i) dsp_write_memory(dsp, 'P', i, 0);
    dsp_run(dsp, 5); dsp_sync_to_vm(dsp);
    CHECK(dsp->core.pc == 3 && dsp_get_cycle_count(dsp) == 6 && dsp->save_cycles == -1);
    dsp_run(dsp, 1); dsp_sync_to_vm(dsp);
    CHECK(dsp->core.pc == 3 && dsp_get_cycle_count(dsp) == 6 && dsp->save_cycles == 0);
    dsp_run(dsp, 2); dsp_sync_to_vm(dsp);
    CHECK(dsp->core.pc == 4 && dsp_get_cycle_count(dsp) == 8);

    /* VM synchronization restores execution state and invalidates cached opcodes. */
    dsp->core.pc = 0; dsp->core.pram[0] = 0x0c0009;
    dsp->core.registers[DSP_REG_A1] = 0x654321;
    dsp->core.xram[5] = 0x112233; dsp->core.yram[5] = 0x445566;
    dsp->core.stack[0][1] = 0x123; dsp->core.stack[1][1] = 0x456;
    dsp->core.cycle_count = 777;
    dsp_sync_from_vm(dsp); dsp_step(dsp); dsp_sync_to_vm(dsp);
    CHECK(dsp->core.pc == 9 && dsp->core.registers[DSP_REG_A1] == 0x654321);
    CHECK(dsp_read_memory(dsp, 'X', 5) == 0x112233 && dsp_read_memory(dsp, 'Y', 5) == 0x445566);
    CHECK(dsp->core.stack[0][1] == 0x123 && dsp->core.stack[1][1] == 0x456);
    CHECK(dsp_get_cycle_count(dsp) == 777);
    dsp_reset(dsp); dsp_sync_to_vm(dsp);
    CHECK(dsp->core.pc == 0 && dsp->core.registers[DSP_REG_A1] == 0 && dsp->save_cycles == 0);
    CHECK(dsp_read_memory(dsp, 'X', 5) == 0x112233); /* reset is not RAM clearing */
    dsp_destroy(dsp);
    printf("DSP transport: %d checks, %d failures%s\n", checks, failures,
           no_bootstrap ? " (intentional no-bootstrap control)" : "");
    return failures ? 1 : 0;
}
