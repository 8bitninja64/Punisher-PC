#pragma once
#ifdef __cplusplus
extern "C" {
#endif
int probe_pfb_start(const char *path,unsigned long game_id);
int probe_pfb_finish(void);
void probe_pfb_set_shutdown(void (*shutdown)(void));
void probe_pfb_request(void);
void probe_pfb_observe(unsigned kind,unsigned value);
unsigned probe_pfb_phase(unsigned phase);
unsigned long long probe_pfb_ticks(void);
void probe_pfb_event(unsigned kind,unsigned long long ticks);
#ifdef __cplusplus
}
struct PfbPhase { unsigned prior; explicit PfbPhase(unsigned p):prior(probe_pfb_phase(p)){} ~PfbPhase(){probe_pfb_phase(prior);} };
#endif
