/* Execute private effect code on the actual xemu interpreter, with bounded calls. */
#include "dsp_cpu.h"
#include "dsp.h"
#include "qemu/bswap.h"
typedef struct EffectReference {
    DSPState *dsp;
    uint32_t program_end, state_address;
    uint32_t scratch_reads, scratch_writes;
    uint32_t (*read_peripheral)(dsp_core_t *, uint32_t);
    void (*write_peripheral)(dsp_core_t *, uint32_t, uint32_t);
    uint8_t scratch[0x80000];
} EffectReference;
static uint32_t strict_read(dsp_core_t *core, uint32_t address)
{
    EffectReference *reference = ((DSPState *)core->opaque)->dma.rw_opaque;
    if (address != 0xffffb3 && address != 0xffffc5 && (address < 0xffffd4 || address > 0xffffd7)) {
        fprintf(stderr, "Unsupported effect peripheral read %x\n", address); abort();
    }
    return reference->read_peripheral(core, address);
}
static void strict_write(dsp_core_t *core, uint32_t address, uint32_t value)
{
    EffectReference *reference = ((DSPState *)core->opaque)->dma.rw_opaque;
    if (address != 0xffffc4 && address != 0xffffc5 && (address < 0xffffd4 || address > 0xffffd7)) {
        fprintf(stderr, "Unsupported effect peripheral write %x\n", address); abort();
    }
    reference->write_peripheral(core, address, value);
}
void probe_dsp_trace(const char *text)
{
    static unsigned count;
    if (++count <= 6000) fprintf(stderr, "%s\n", text);
}
static void scratch_rw(void *opaque, uint8_t *buffer, uint32_t address, size_t length, bool write)
{
    EffectReference *reference = opaque;
    assert(address <= sizeof(reference->scratch) && length <= sizeof(reference->scratch) - address);
    if (write) { ++reference->scratch_writes; memcpy(reference->scratch + address, buffer, length); }
    else { ++reference->scratch_reads; memcpy(buffer, reference->scratch + address, length); }
}
static void unsupported_fifo(void *opaque, uint8_t *buffer, unsigned index, size_t length, bool write)
{
    (void)opaque; (void)buffer; (void)length; (void)write;
    fprintf(stderr, "Unexpected effect FIFO access %u\n", index); abort();
}
void *effect_reference_create(const uint8_t *code, size_t code_bytes,
                              const uint8_t *state, size_t state_bytes, uint32_t flags)
{
    EffectReference *reference = calloc(1, sizeof(*reference));
    assert(reference && code_bytes >= 8 && code_bytes / 4 < 0x800);
    reference->dsp = dsp_init(reference, scratch_rw, unsupported_fifo, true);
    dsp_core_t *core = reference->dsp->backend;
    reference->read_peripheral = core->read_peripheral; reference->write_peripheral = core->write_peripheral;
    core->read_peripheral = strict_read; core->write_peripheral = strict_write;
    /* Start the fixture's unallocated working RAM at zero, not donor debug poison. */
    memset(core->xram, 0, sizeof(core->xram)); memset(core->yram, 0, sizeof(core->yram));
    reference->program_end = (uint32_t)(0x400 + code_bytes / 4);
    uint32_t address = ldl_le_p(code + 4);
    reference->state_address = address;
    assert(address < DSP_XRAM_SIZE && state_bytes / 4 <= DSP_XRAM_SIZE - address);
    for (size_t i = 0; i < code_bytes / 4; ++i)
        dsp56k_write_memory(core, DSP_SPACE_P, 0x400 + (uint32_t)i, ldl_le_p(code + i * 4));
    /* Effect images fall through into the next graph effect. The fixture's
       appended RTS terminates that chain without altering any image byte. */
    dsp56k_write_memory(core, DSP_SPACE_P, reference->program_end, 0x00000c);
    for (size_t i = 0; i < state_bytes / 4; ++i)
        /* Host coefficient words can be sign extended. DSP DMA format 2/6
           transfers only their low 24 bits, as the real donor transport does. */
        dsp56k_write_memory(core, DSP_SPACE_X, address + (uint32_t)i, ldl_le_p(state + i * 4) & 0xffffff);
    dsp56k_write_memory(core, DSP_SPACE_X, address + 4, flags);
    dsp56k_write_memory(core, DSP_SPACE_P, 0, 0x0d0400); /* fixture caller: JSR $400 */
    return reference;
}
int effect_reference_frame(void *handle, const int32_t *input, int32_t *output, uint32_t *instructions)
{
    EffectReference *reference = handle;
    dsp_core_t *core = reference->dsp->backend;
    for (unsigned i = 0; i < DSP_MIXBUFFER_SIZE; ++i)
        dsp56k_write_memory(core, DSP_SPACE_X, DSP_MIXBUFFER_BASE + i, input[i] & 0xffffff);
    core->pc = 0;
    for (*instructions = 0; *instructions < 100000; ++*instructions) {
        if (core->pc == 1 && core->registers[DSP_REG_SP] == 0) break;
        if (core->pc != 0 && (core->pc < 0x400 || core->pc > reference->program_end)) {
            fprintf(stderr, "Effect left fixture program region: %x SP=%x R5=%x\n", core->pc,
                    core->registers[DSP_REG_SP], core->registers[DSP_REG_R5]); return 1;
        }
        dsp56k_execute_instruction(core);
    }
    if (*instructions == 100000) { fprintf(stderr, "Effect instruction budget exceeded\n"); return 1; }
    for (unsigned i = 0; i < DSP_MIXBUFFER_SIZE; ++i) {
        uint32_t v = dsp56k_read_memory(core, DSP_SPACE_X, DSP_MIXBUFFER_BASE + i);
        output[i] = (v & 0x800000) ? (int32_t)(v | 0xff000000) : (int32_t)v;
    }
    return 0;
}
void effect_reference_destroy(void *handle)
{
    EffectReference *reference = handle;
    dsp_destroy(reference->dsp); free(reference);
}
uint32_t effect_reference_state_word(void *handle, uint32_t offset)
{
    EffectReference *reference = handle;
    return dsp_read_memory(reference->dsp, 'X', reference->state_address + offset);
}
void effect_reference_transfers(void *handle, uint32_t *reads, uint32_t *writes)
{
    EffectReference *reference = handle;
    *reads = reference->scratch_reads; *writes = reference->scratch_writes;
}
