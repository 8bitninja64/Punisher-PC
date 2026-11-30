/* Synthetic transport checks against unmodified xemu DSP DMA and memory. */
#include "dsp_cpu.h"
#include "dsp_dma.h"
#include "dsp_dma_regs.h"
#include "qemu/bswap.h"

static int checks, failures, no_dma;
#define CHECK(c) do { ++checks; if (!(c)) { ++failures; printf("DMA FAIL line %d: %s\n", __LINE__, #c); } } while (0)
typedef struct {
    uint8_t scratch[0x4000], fifo[4][0x100];
    size_t fifo_bytes[4];
    unsigned scratch_reads, scratch_writes, fifo_calls;
} Host;

static uint32_t memory_read(void *opaque, int space, uint32_t address)
{
    return dsp56k_read_memory(opaque, space, address);
}
static void memory_write(void *opaque, int space, uint32_t address, uint32_t value)
{
    dsp56k_write_memory(opaque, space, address, value);
}
static void scratch_rw(void *opaque, uint8_t *buffer, uint32_t address, size_t length, bool write)
{
    Host *host = opaque;
    assert(address <= sizeof(host->scratch) && length <= sizeof(host->scratch) - address);
    if (write) {
        ++host->scratch_writes;
        memcpy(host->scratch + address, buffer, length);
    } else {
        ++host->scratch_reads;
        memcpy(buffer, host->scratch + address, length);
    }
}
static void fifo_rw(void *opaque, uint8_t *buffer, unsigned index, size_t length, bool write)
{
    Host *host = opaque;
    assert(write && index < 4 && length <= sizeof(host->fifo[0]));
    ++host->fifo_calls;
    host->fifo_bytes[index] = length;
    memcpy(host->fifo[index], buffer, length);
}
/* Descriptors use the DSP's linear X/Y/P address encoding, not CPU addresses. */
static void node(dsp_core_t *core, int space, uint32_t address, uint32_t next,
                 uint32_t control, uint32_t count, uint32_t target,
                 uint32_t offset, uint32_t base, uint32_t size)
{
    const uint32_t words[] = { next, control, count, target, offset, base, size - 1 };
    for (unsigned i = 0; i < ARRAY_SIZE(words); ++i)
        dsp56k_write_memory(core, space, address + i, words[i]);
}
static void start(DSPDMAState *dma, uint32_t address)
{
    dsp_dma_write(dma, DMA_NEXT_BLOCK, address);
    if (!no_dma) dsp_dma_write(dma, DMA_CONTROL, DMA_CONTROL_ACTION_START);
}
static void clear(dsp_core_t *core, DSPDMAState *dma, Host *host)
{
    memset(core, 0, sizeof(*core));
    dsp56k_reset_cpu(core);
    memset(dma, 0, sizeof(*dma));
    memset(host, 0, sizeof(*host));
    dma->mem_opaque = core; dma->mem_read = memory_read; dma->mem_write = memory_write;
    dma->rw_opaque = host; dma->scratch_rw = scratch_rw; dma->fifo_rw = fifo_rw;
}

int probe_dma(int disabled)
{
    no_dma = disabled;
    dsp_core_t *core = calloc(1, sizeof(*core));
    DSPDMAState dma;
    Host *host = calloc(1, sizeof(*host));
    assert(core && host);
    const uint32_t linear[] = { 0, 0x1800, 0x2800 };
    const uint32_t samples[] = { 0, 0x7fffff, 0x800000, 0xffffff, 0x123456 };
    /* Both directions, all memory spaces, supported 16- and 24-bit formats.
       Explicit byte expectations are independent of the donor's transfer code. */
    for (int space = 0; space < 3; ++space) {
        const unsigned formats[] = { 1, 2, 6 };
        for (unsigned f = 0; f < ARRAY_SIZE(formats); ++f) {
            unsigned format = formats[f], width = format == 1 ? 2 : 4;
            clear(core, &dma, host);
            memset(host->scratch, 0xcd, sizeof(host->scratch));
            for (unsigned i = 0; i < ARRAY_SIZE(samples); ++i)
                dsp56k_write_memory(core, space, 0x200 + i, samples[i]);
            node(core, space, 0x100, NODE_POINTER_EOL,
                 NODE_CONTROL_DIRECTION | (0xf << 5) | (format << 10),
                 ARRAY_SIZE(samples), linear[space] + 0x200, 12, 0x80, 0x100);
            start(&dma, linear[space] + 0x100);
            CHECK(host->scratch_writes == 1 && host->scratch_reads == 0);
            CHECK(host->scratch[0x8b] == 0xcd && host->scratch[0x8c + width * ARRAY_SIZE(samples)] == 0xcd);
            for (unsigned i = 0; i < ARRAY_SIZE(samples); ++i) {
                uint32_t expected = width == 2 ? samples[i] >> 8 : samples[i];
                for (unsigned b = 0; b < width; ++b)
                    CHECK(host->scratch[0x8c + i * width + b] == (uint8_t)(expected >> (8 * b)));
            }
            CHECK(dma.eol && dsp_dma_read(&dma, DMA_NEXT_BLOCK) == NODE_POINTER_EOL);
            CHECK(dsp_dma_read(&dma, DMA_CONTROL) & DMA_CONTROL_RUNNING);
            CHECK(dsp_dma_read(&dma, DMA_CONTROL) & DMA_CONTROL_RUNNING);
            CHECK(dsp_dma_read(&dma, DMA_CONTROL) == DMA_CONTROL_STOPPED);
            /* Supply input independently, including discarded high-byte poison. */
            for (unsigned i = 0; i < ARRAY_SIZE(samples); ++i) {
                uint32_t input = width == 2 ? samples[i] >> 8 : samples[i] | 0xab000000;
                for (unsigned b = 0; b < width; ++b)
                    host->scratch[0x8c + i * width + b] = (uint8_t)(input >> (8 * b));
                dsp56k_write_memory(core, space, 0x200 + i, 0x555555);
            }
            node(core, space, 0x100, NODE_POINTER_EOL, (0xf << 5) | (format << 10),
                 ARRAY_SIZE(samples), linear[space] + 0x200, 12, 0x80, 0x100);
            start(&dma, linear[space] + 0x100);
            CHECK(host->scratch_reads == 1);
            for (unsigned i = 0; i < ARRAY_SIZE(samples); ++i)
                CHECK(dsp56k_read_memory(core, space, 0x200 + i) ==
                      (width == 2 ? samples[i] & 0xffff00 : samples[i]));
        }
    }
    /* Ring wrap in both directions, including descriptor offset writeback. */
    clear(core, &dma, host);
    for (unsigned i = 0; i < 3; ++i) dsp56k_write_memory(core, DSP_SPACE_X, 0x200 + i, samples[i + 1]);
    node(core, DSP_SPACE_X, 0x100, NODE_POINTER_EOL, 2 | 16 | (0xe << 5) | (2 << 10), 3, 0x200, 12, 0x80, 16);
    start(&dma, 0x100);
    CHECK(host->scratch_writes == 2);
    CHECK(ldl_le_p(host->scratch + 0x8c) == samples[1]);
    CHECK(ldl_le_p(host->scratch + 0x80) == samples[2]);
    CHECK(ldl_le_p(host->scratch + 0x84) == samples[3]);
    CHECK(dsp56k_read_memory(core, DSP_SPACE_X, 0x104) == 8);
    stl_le_p(host->scratch + 0x8c, 0xabcdef); stl_le_p(host->scratch + 0x80, 0x123456);
    node(core, DSP_SPACE_X, 0x100, NODE_POINTER_EOL, 16 | (0xe << 5) | (6 << 10), 2, 0x220, 12, 0x80, 16);
    start(&dma, 0x100);
    CHECK(host->scratch_reads == 2);
    CHECK(dsp56k_read_memory(core, DSP_SPACE_X, 0x220) == 0xabcdef);
    CHECK(dsp56k_read_memory(core, DSP_SPACE_X, 0x221) == 0x123456);
    CHECK(dsp56k_read_memory(core, DSP_SPACE_X, 0x104) == 4);

    /* Planar stereo -> interleaved signed 16-bit bytes, each of four FIFOs. */
    const uint32_t planar[] = { 0x100000, 0x200000, 0x300000, 0x800000, 0xf00000, 0xff0000 };
    const uint8_t interleaved[] = { 0, 0x10, 0, 0x80, 0, 0x20, 0, 0xf0, 0, 0x30, 0, 0xff };
    for (unsigned fifo = 0; fifo < 4; ++fifo) {
        clear(core, &dma, host);
        for (unsigned i = 0; i < ARRAY_SIZE(planar); ++i) dsp56k_write_memory(core, DSP_SPACE_Y, 0x200 + i, planar[i]);
        node(core, DSP_SPACE_X, 0x100, NODE_POINTER_EOL, 1 | 2 | (fifo << 5) | (1 << 10),
             (3 << 4) | 1, 0x1a00, 0, 0, 1);
        start(&dma, 0x100);
        CHECK(host->fifo_calls == 1 && host->fifo_bytes[fifo] == sizeof(interleaved));
        CHECK(memcmp(host->fifo[fifo], interleaved, sizeof(interleaved)) == 0);
    }
    /* A frozen chain must not transfer until unfreeze. Descriptors cross spaces. */
    clear(core, &dma, host);
    dsp56k_write_memory(core, DSP_SPACE_X, 0x200, 0xabc123);
    dsp56k_write_memory(core, DSP_SPACE_Y, 0x200, 0xdef456);
    node(core, DSP_SPACE_X, 0x100, 0x1900, 2 | (0xf << 5) | (2 << 10), 1, 0x200, 0, 0x80, 8);
    node(core, DSP_SPACE_Y, 0x100, NODE_POINTER_EOL, 2 | (0xf << 5) | (2 << 10), 1, 0x1a00, 4, 0x80, 8);
    dsp_dma_write(&dma, DMA_CONFIGURATION, 0x17);
    dsp_dma_write(&dma, DMA_START_BLOCK, 0x100);
    CHECK(dsp_dma_read(&dma, DMA_CONFIGURATION) == 0x17);
    CHECK(dsp_dma_read(&dma, DMA_START_BLOCK) == 0x100);
    dsp_dma_write(&dma, DMA_CONTROL, DMA_CONTROL_ACTION_FREEZE);
    start(&dma, 0x100);
    CHECK(host->scratch_writes == 0 && !dma.eol);
    if (!no_dma) dsp_dma_write(&dma, DMA_CONTROL, DMA_CONTROL_ACTION_UNFREEZE);
    CHECK(host->scratch_writes == 2 && dma.eol);
    CHECK(ldl_le_p(host->scratch + 0x80) == 0xabc123 && ldl_le_p(host->scratch + 0x84) == 0xdef456);
    dsp_dma_write(&dma, DMA_CONTROL, DMA_CONTROL_ACTION_STOP);
    CHECK(!(dsp_dma_read(&dma, DMA_CONTROL) & DMA_CONTROL_RUNNING));

    /* DMA into decoded program memory must invalidate its instruction cache. */
    clear(core, &dma, host);
    dsp56k_write_memory(core, DSP_SPACE_P, 0, 0);
    dsp56k_execute_instruction(core);
    CHECK(core->pram_opcache[0] != NULL);
    stl_le_p(host->scratch, 0xff0c0007); /* JMP 7 plus discarded high byte */
    node(core, DSP_SPACE_X, 0x100, NODE_POINTER_EOL, (0xf << 5) | (6 << 10), 1, 0x2800, 0, 0, 4);
    start(&dma, 0x100);
    CHECK(core->pram_opcache[0] == NULL);
    core->pc = 0; dsp56k_execute_instruction(core);
    CHECK(core->pc == 7);
    printf("DSP DMA: %d checks, %d failures%s\n", checks, failures, no_dma ? " (intentional no-DMA control)" : "");
    free(host); free(core);
    return failures ? 1 : 0;
}
