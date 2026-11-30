# Dual-thread profiling and raw GPU fetch — 2026-11-18

User-authorized follow-up to the independent Punisher/TenchuZ review. Baseline
checkpoint 213c8ff, native 4dd55265... / 50 patches. The existing CMake and
fixed_function_probe work is archived with hashes in dual_raw_01/unfinished and
is not part of this change. No production rendering optimization is promoted.

## Diagnostic mechanism

The existing pinned-PE buffered sampler now optionally observes both the graphics
worker (the flip callback caller) and the game thread whose handle was saved at
renderer initialization. Each has preallocated storage, a separate helper and a
4096-attempt bound at requested 8-ms intervals. Both use QPC; both stop before
output. No symbolizer/loader lookup or output occurs while a target is suspended.
Default play does not enable either sampler. Existing single-thread behavior and
JSON schema remain supported. These are wall stacks including waits, not CPU
utilization or GPU-duration measurements. GetThreadTimes supplies separate CPU
counters. The offline summary aligns 100-ms bins but cannot distinguish scheduler
ready time from blocked time. Never add CPU totals from different threads or
nested wall scopes to frame duration.

Commands:

```powershell
python -m unittest discover -s tests -p test_cpu_capture.py -v
python -m unittest discover -s tests -p test_checkpoint_benchmark.py -v
python scripts/benchmark_checkpoint.py --name dual_threads_unpaused_01 --frames 600 --compact-inputs --protection-leases --unpaused --gp-jit private/test_evidence/gp_jit_dll_01/punisher_gp_jit.dll --hrtf-reference --sample-both
python scripts/summarize_dual_cpu.py private/test_evidence/dual_threads_unpaused_01
```

Diagnostic native SHA-256:
7aadd6a46489632985edbb5fc04a1f9209600148aa6db45af6238b55af3df877.
The prior executable/PDB/receipt are retained under dual_raw_01/before.
The rebuild regenerated removed compiler intermediates; no runtime patch changed.

## Current dual-thread result

One unpaused idle capture completed 600 intervals, exit 0 in 127.469 seconds,
unchanged fixture and zero fault lines. scene00004.bmp was visually reviewed:
expected Crackhouse room, score 0002276/ammo 008, no pause menu. The raw manifest's
scene_verified=false is preserved; scene_review.json records the separate review.

| Metric | Diagnostic result |
|---|---:|
| Measurement wall | 17,072.9391 ms |
| Mean / p95 flip interval | 28.4549 / 33.9063 ms |
| Diagnostic throughput | 35.1433 fps |
| Graphics-worker CPU | 15,531.25 ms (25.8854 ms/interval) |
| Game-thread CPU | 9,703.125 ms (16.1719 ms/interval) |
| Process CPU | 37,203.125 ms |
| Graphics/game samples | 2,042 / 2,043 |
| Failed samples / truncated unwinds | 0 / 0 for both |
| Graphics/game total suspension | 78.0103 / 76.1835 ms |
| Helper CPU | 109.375 ms each |

This is not a same-executable quiet comparison to historical 9d22c425's 29.41 fps,
not a gain from the sampler, and not sustained combat or simulation acceptance.
Other perturbation is unmeasured. No production optimization was introduced.

First-project-frame observations:

- Graphics: sync 275, upload_vertices 258, nv2a_pb_exec_method 135, fetch_attr 130,
  lit_color 105, kernel_clock_ms 96, try_program_backend 89, skin transform 58.
  204 stacks reach upload_vertices' Map call site (renderer line 790).
- Game: KeWaitForSingleObject 844 (41.3% of samples), sub_00323100 773 (37.8%),
  sub_002921A6 82. The first two are disjoint sampled-stack categories, not CPU
  milliseconds. The event-wait caller is sub_00322C90 through the original driver.
- Read-only generated-code inspection identifies every sub_00323100 top sample
  at its PFB-flush polling loop (recomp_0107.c:16136/16138). It sets/tests NV2A
  register offset 0x100410 bit 16; this is not a candidate gameplay algorithm.
  Retained Ghidra CDevice_KickOff evidence independently identifies its caller.
- Nearest graphics snapshots within 5 ms of those 773 game-spin samples include
  sync 201 and upload_vertices 95. This is temporal overlap, not a causal latency
  measurement or proof that a particular GPU wait caused a particular spin.

Source anchors: src/renderer/d3d11_renderer.cpp:790,1147;
external/xboxrecomp/src/kernel/xbox_memory_layout.c:1389,1406,1450;
private/generated/xboxrecomp/recomp_0107.c:16119. Generated code remains private
and unchanged. The worker acknowledges PFB between commands and explicitly
withholds it while flip-held. Existing DMA_GET and semaphore dependencies remain
untouched. The former vblank helper micro-optimization stays rejected.

Conclusion: graphics-worker CPU/submission/completion remains the primary lead;
much of game-thread CPU is guest polling. The next discriminating measurement is
request-to-ack latency classified by flip-held, command execution and host GPU
completion, rather than another decoder tweak or general native gameplay rewrite.
No GPU-duration or scheduler-ready/block split was collected, so the exclusive
GPU-versus-driver-versus-scheduling split remains unknown. Do not publish earlier
completion or advance GET speculatively. Use the retained pair before any new run.

Evidence: dual_threads_unpaused_01/{report.json,dual_summary.json,attribution.json,
scene_review.json,cpu_capture.json,game_cpu_capture.json,frames.csv}; exact native
build and sampler sources under dual_raw_01/measured_build.

## Raw-fetch experiment: no consistent benefit

The standalone tools/raw_fetch_probe compares the actual extracted CPU attribute
decoder against ByteAddressBuffer GPU fetching for a deliberately narrow synthetic
layout: float3 position, D3DCOLOR, float2 UV. CPU output is three float4s (48 bytes);
raw snapshot is 24 bytes. Both paths own their inputs before return. A raw default
buffer is updated per draw; this is not TenchuZ's persistent dirty-page mirror.

All 64 pixel comparisons pass within one UNORM byte per component. Both paths
produce visible output. Borrowed input is overwritten before upload; two disjoint
outstanding draws exercise reuse of the same GPU upload resource. A deliberately
stale borrowed-pointer control fails, and three invalid count controls reject.

Each timing row executes 512 real draws, after eight warmup draws and completion.
Four rounds alternate order for each size. Total wall includes ownership,
CPU decoding (reference), upload, drawing and actual event completion. submit_ms
is nested inside total_ms. Verification readback is outside timing on both paths.
No timestamp-only GPU duration or game FPS is claimed.

| Vertices/draw | CPU median total ms | Raw median total ms | Evidence |
|---|---:|---:|---|
| 6 | 0.4563 | 3.0044 | Raw slower in 3/4 rounds; first CPU row is a retained 113.8344-ms outlier |
| 24 | 0.54065 | 3.3938 | Raw slower in all four rounds |
| 384 | 5.1392 | 5.32405 | Two small wins, two losses; no consistent gain |

Command: python scripts/benchmark_raw_fetch.py --name raw_fetch_owned_01.
The runner enforces a 120-second timeout and preserves exact measured source,
reference extraction/license/receipt, executable/PDB, every row and output log.
Adapter vendor 4318/device 9373. No build or game ran during these timings.

The lower upload byte count does not establish lower completed-work cost. Reject
integration of this per-draw raw-fetch design. This does not disprove a persistent
mirror or grouped raw fetch; neither is implemented or measured here. No retry
with a different order is justified to seek a preferred result.

Limits: synthetic inputs/shader, no captured raw title layout, shader-body replay,
index reuse, fixed-function projection preflight, texture/alias tracking or actual
guest state changes. Any next raw-fetch prototype needs measured reuse/grouping
opportunity and complete ownership costs before a larger implementation.

## Checks

Two sampler controls pass, covering existing behavior, distinct threads/hot
functions, shared clocks, resumed execution, bounded sampling, output preservation
and rejected identities. Six checkpoint harness tests pass. Nine relevant native
renderer/compact/bump/alias/completion/protection tests pass in 55.99 s; the main
renderer fixture was relinked with the diagnostic sampler. This is not a new claim
that every one of the 94 native tests was rebuilt/run.

Initial compile failures and the sandboxed native build stall are recorded in
private/test_evidence/dual_raw_01. The stalled build was interrupted and its tree
verified stopped before an elevated retry. No failure was hidden by a fallback.

Final read-only logical storage inventory is 78.72 GiB / 84.52 GB, below the
100-GB limit. Initial unfinished files match every recorded SHA-256. Original
native executable rechecks as 4dd55265..., diagnostic as 7aadd6a4.... Launcher
--check passes. No assets, saves or generated game code were edited.
