# Direct owned vertex destination feasibility

Current graphics work decodes guest attributes into producer scratch, then copies
them into renderer-owned batches. This isolated experiment compares that staging
with decoding directly into the final owned 52-byte vertex records. Both use the
same four-state batching, consecutive equal-state reuse, indices and GPU work.
It reuses the retained477-draw workload and actual fetch_attr decoder; it neither
caches guest memory nor changes production code or guest read order.

Before any ABI prototype, require exact decoded bytes, unchanged GPU comparisons,
source mutation ownership and a detecting negative control, lower complete wall
time in all four alternating-order pairs, and at least5% lower CPU-only cycles
in every pair. The CPU-only test excludes GPU submission/completion; its cycles
and wall time are not additive to the GPU-inclusive totals. Complete runs include
uploads and completion but omit real pixel/resource/fence boundaries and the
future reserve/commit API cost. Passing only justifies an actual-source prototype.
Failing prevents integration without a native run or batch-limit tuning. A
completion-dominated or unstable result does not prove decoding itself slower.

```
cmake -S tools/direct_submit_probe -B build/direct_submit_probe -G "Visual Studio 17 2022" -A x64
cmake --build build/direct_submit_probe --config RelWithDebInfo --parallel 1
```

Run the executable with workload.bin and programs.bin from the private retained
owned_input_gpu_01 fixture, using PUNISHER_GPU_SMALL_VERTEX_BUFFER=1. That matches
the qualified historical reference buffer; the older16MiB stream-output failure
is still unresolved. Do not interpret this as a representative full-game replay.

## Results

`direct_submit_01`:115,198 exact decoded vertices and5,632,032 GPU components pass,
including owned guest mutation and detecting negative control. Complete wall
regresses0.59–1.26% in all four pairs; CPU-only cycles improve7.06–22.21%.
No production change. A phase-instrumented follow-up (`direct_submit_phases_01`)
was justified by near-flat complete timings: submission improves in all orders,
but completion changes from232–256ms per20passes to17–18ms later in the same run.
Two complete pairs fail and two pass. These are nested wall phases, not measured
GPU duration, and do not separate device work from host scheduling. GetThreadTimes
also has coarse short-window quantization; cycle counts do not solve the wait
attribution. The original gate remains unmet; do not promote the CPU-only gains.
Before more optimization trials using this fixture, add one bounded timestamp/
event-poll diagnostic to distinguish real GPU duration from delayed host wakeup.
Retained native performance comparisons are separate and are not invalidated by
this fixture result. Presentation rewrite also remains deprioritized by existing
native attribution; no new native capture or playthrough occurred.

## Completion timing diagnostic

Use `--timing` for32 bounded replays with paired GPU timestamps around each of31
consolidated draws, a disjoint clock check, event-poll API time and yield time.
Every replay must still complete its GPU event and match the original outputs.
Alternating eight-sample blocks use normal affinity and the fixture's pinned CPU.
Set `PUNISHER_PROBE_POLL_BACKOFF=1` for an experimental high-resolution wait after
16 false polls (100us requested; actual waits are measured). `alternate` selects
ABBA polling modes within each block. This option affects only this diagnostic;
it is neither a production setting nor a qualified normal benchmark default.

Initial `direct_submit_timing_01` has exactly1004 polls on all32 replays, with
long final GetData calls and roughly0.75ms GPU draw intervals. The separate
backoff run avoids those stalls, but the same-executable alternating confirmation
`direct_submit_poll_abba_01` no longer reproduces them in reference mode either:
reference median poll0.743/0.760ms versus backoff1.142/1.148ms (unpinned/pinned).
Backoff is therefore NOT a generally beneficial fix. The variation occurs in
GetData wall time, not explicit yields or GPU draw duration; the specific driver/
OS cause remains unproven. GPU timestamp envelopes exclude queued time before
the first timestamp and cannot independently locate absolute completion on the
CPU clock. Do not call every difference pure scheduling overhead.

The historic8a66 native PFB capture has max1.937ms request-to-ack and0.739ms
last-false-to-ready observation, unlike the offline long stalls. One current3cfd
dual-thread/PFB/GPU capture is recorded separately as program_batch_profile_01.
No production polling delay is justified by the offline results alone.
