#ifndef PUNISHER_CPU_CAPTURE_H
#define PUNISHER_CPU_CAPTURE_H
#ifdef __cplusplus
extern "C" {
#endif
/* Diagnostic only: sample the calling thread until finish or the bounded cap.
 * No symbols or output are processed while samples are collected. */
int probe_cpu_capture_start(const char *path,unsigned interval_ms,unsigned limit);
int probe_cpu_capture_start_pair(const char *worker_path,const char *game_path,unsigned long game_id,unsigned interval_ms,unsigned limit);
int probe_cpu_capture_finish(void);
#ifdef __cplusplus
}
#endif
#endif
