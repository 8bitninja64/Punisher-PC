/* Only optional diagnostic tracing is disabled. DSP execution stays upstream. */
#pragma once
#define TRACE_DSP56K_EXECUTE_INSTRUCTION_DISASM 0
#define trace_dsp56k_execute_instruction(gp, pc) ((void)0)
#ifdef PROBE_DSP_TRACE
void probe_dsp_trace(const char *text);
#define trace_event_get_state(event) 1
#define trace_dsp56k_execute_instruction_disasm(text) probe_dsp_trace(text)
#else
#define trace_event_get_state(event) 0
#define trace_dsp56k_execute_instruction_disasm(text) ((void)0)
#endif
#define trace_dsp_read_peripheral(address, value) ((void)0)
#define trace_dsp_write_peripheral(address, value) ((void)0)
