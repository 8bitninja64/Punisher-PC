#pragma once
#ifdef __cplusplus
extern "C" {
#endif
/* Opt-in registration; device creation is deferred to the GPU command thread. */
void probe_renderer_init(void);
/* Shutdown requires callers/guest consumers to have stopped. */
void probe_renderer_shutdown(void);
/* Cumulative diagnostic counters; zero before device creation. */
void probe_renderer_completion_stats(unsigned long long *waits,unsigned long long *reused,double *wait_ms);
void probe_renderer_texture_stats(unsigned long long *skipped_bytes,unsigned long long *write_faults);
void probe_renderer_upload_stats(unsigned long long *discards,unsigned long long *appends,unsigned long long *bytes);
void probe_renderer_constant_stats(unsigned long long *uploads,unsigned long long *reuses,unsigned long long *bytes);
typedef struct ProbeGeometryStats {
    unsigned long long hits,misses,collisions,evictions,creations,compared_bytes,created_bytes,resident_bytes;
} ProbeGeometryStats;
void probe_renderer_geometry_stats(ProbeGeometryStats *out);
/* Offline event-queue probe; not wired to live guest semaphore releases.
 * Zero enqueue result requires ordinary synchronous completion. Nonzero tickets
 * complete strictly in order, after real GPU events. Protected CPU accesses still
 * materialize dirty targets. Explicit wait requires a previously issued ticket. */
unsigned long long probe_renderer_enqueue_completion(void);
unsigned long long probe_renderer_poll_completion(void);
/* PUNISHER_ASYNC_SEMAPHORE: wait for and publish every queued guest semaphore
 * release, in order. Called before guest-observable GPU signals (software
 * methods such as the method-5 fence interrupt). No-op when nothing is queued. */
void probe_renderer_drain_releases(void);
/* Registered by probe_graphics.c as the executor's semaphore publisher and
 * idle hook (patch 53z). Return/act only when PUNISHER_ASYNC_SEMAPHORE is on;
 * otherwise zero/no-op, so the synchronous release path is unchanged. */
int probe_renderer_take_release(unsigned int va,unsigned int value);
/* PUNISHER_ASYNC_FENCE (requires async semaphores): queue a validated guest
 * event signal (software method 5) behind a real GPU completion ticket, in
 * order with the semaphore releases. Zero: the caller must drain and signal
 * now. The signal function is registered once by probe_graphics.c. */
void probe_renderer_set_event_signal(int (*signal)(unsigned int event));
int probe_renderer_defer_event(unsigned int event);
/* Nonzero when PUNISHER_ASYNC_FENCE is active: software methods without a
 * guest-visible effect (NOP 0, unimplemented traps) are not ordering points. */
int probe_renderer_async_fence(void);
/* PUNISHER_GPU_PRESENT: the window's GPU frame hand-off (gpu_present.h,
 * g_fb_gpu_frame). Nonzero with a shared texture handle when the front buffer
 * at fb_va is GPU-owned; zero keeps the CPU copy. */
int probe_renderer_gpu_frame(unsigned int fb_va,unsigned int pitch,unsigned int width,unsigned int height,void **handle);
/* Non-blocking, throttled publication of completed releases from inside a
 * long pushbuffer scan (called on software methods that do not drain). */
void probe_renderer_poll_releases(void);
void probe_renderer_idle(void);
void probe_renderer_wait_completion(unsigned long long ticket);
void probe_renderer_queued_completion_stats(unsigned long long *issued,unsigned long long *done,unsigned long long *waits,double *wait_ms);
/* Physical-window byte ranges, validated by the image-copy executor.
 * Returns zero for the reference path; caller must then perform full finish. */
int probe_renderer_prepare_copy(unsigned source,unsigned source_bytes,unsigned destination,unsigned destination_bytes);
void probe_renderer_note_write(unsigned destination,unsigned bytes);
#ifdef __cplusplus
}
#endif
