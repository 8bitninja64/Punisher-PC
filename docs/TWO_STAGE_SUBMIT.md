# Two-stage graphics pipeline (decode/prepare + submit/complete) — 2026-11-26

Implements the plan in FRAME_RATE_ARCHITECTURE.md. Opt-in candidate only; the
normal executable and launcher are unchanged.

## What changed

- `tools/two_stage_submit/prepare_renderer.py` transforms the playable candidate
  renderer (clock_conversion_native_01/renderer.candidate, itself the raw-program
  source set) with exact single-match anchors. No framework (external/) change was
  needed: the backend contract already lets the renderer own copies, and the new
  thread is internal to the renderer, so there is no new patch in patches/xboxrecomp.
- `src/renderer/draw_packet.h`: API-neutral prepared draw (decoded NV2A state,
  viewport/scissor, shader-constant block, owned screen-space vertices or packed
  resident inputs/indices, program constant block or state table, occlusion flag).
  No graphics-API type; a GL/Vulkan submit stage on Linux supplies its own
  bindings next to it (LINUX_PORT_PLAN.md).
- `flush()` is split. The prepare half (NV2A thread, or a fault/host-I/O observer
  under the renderer lock) does target/texture guest validation, texture decode,
  shader constants, dirty-rectangle bookkeeping and `submitted_work`, then moves
  the owned vectors into a packet (swap, no copy). The submit half
  (`execute_draw`) is the former D3D11 code in the same order: state objects,
  bindings, constant/vertex/index uploads, draw, occlusion begin/end.
- Resource updates also become packets: target uploads, texture uploads (decoded
  texels owned by the packet), readback copies, depth clears. Packets hold
  ComPtr references, so a target recreated on the prepare side cannot free a
  resource that a queued packet still uses.
- Device-level creation stays on the prepare side (the device is free-threaded);
  state-object caches, upload cursors, constant snapshots, geometry cache/trace
  and GPU timestamps begin/end are submit-owned.

## Barriers

`barrier(reason)` waits until every enqueued packet has executed; only then may
the caller use the immediate context directly, followed by the existing
synchronous completion. Placed at: readback Map (all CPU visibility, including
fault-handler readback, prepare_copy, host-I/O release, target resize/alias),
zpass results, `sync()` (semaphore release and present sync), the offline
completion-probe API, diagnostic captures (RenderDoc/GPU timestamps/dependent
dump; only when enabled), shutdown. Every other point overlaps.

## Modes (same executable)

| Setting | Behaviour |
|---|---|
| `PUNISHER_SUBMIT_THREAD` unset/0 | inline: each packet executes immediately on the calling thread — the legacy order |
| `PUNISHER_SUBMIT_THREAD=1` | submit thread "D3D11 submit"; queue bound `PUNISHER_SUBMIT_QUEUE_DEPTH` (default 128) |
| `PUNISHER_SUBMIT_QUEUE_DEPTH=1` | threaded but waits for each packet (serial reference) |

`[D3D11 SUBMIT]` lines report ops, draws, max in flight, backpressure and per-reason
barrier counts/waits (at shutdown, and every 5 s with RECOMP_GPU_PROFILE).
Test-only controls: `PUNISHER_SUBMIT_TEST_DELAY_MS` (hold each packet),
`PUNISHER_SUBMIT_TEST_NO_BARRIER` and `PUNISHER_SUBMIT_TEST_LATE_TEXTURE`
(negative controls that must make tests fail).

## Why the expected gain is small

Baseline profile of the playable build (two_stage_baseline_profile_01, normal engine,
600 unpaused frames): about 262 flushes and about 28 semaphore syncs per frame. Every
sync is a real GPU-idle wait and stays a barrier, so only about ten flushes overlap
between barriers. Flush CPU was about 2.6 ms/frame and sync about 4.5 ms/frame of a
23–27 ms frame. The overlap ceiling is therefore the flush share, not the sync share.
Asynchronous semaphore publication would be the larger lever, but DECISIONS.md
already rejected connecting the offline event queue to guest semaphores; it is not
retried here.

## Evidence

See "Results" below and private/test_evidence/two_stage_submit_02
(manifest.json, gate.json, correctness.json, pairs_c.json, comparison_c.json) and
private/test_evidence/two_stage_replay_01/replay.json.

## Results (candidate 4a2e8f72, private/test_evidence/two_stage_submit_02)

Correctness — all pass:
- Renderer/alias suites (tools/two_stage_submit/tests, 28 runs): boundary decoded/raw/mixed,
  wrong-index negative, existing alias, resident and plain renderer, each in inline,
  depth-1, threaded and threaded with a 2 ms per-packet hold (callback and guest
  mutations land before the packet executes). The suite's existing post-callback
  mutation checks ("queued data must be owned") pass in every mode.
- Negative controls: barrier waits disabled → 30+ pixel failures; texels read from guest
  memory at submit time → 2 pixel failures (the same flag inline passes). The suite
  therefore detects both missing barriers and late guest reads.
- Corpus replay (tools/two_stage_submit/replay, using the Linux session's
  tools/backend_replay/replay.cpp and its recorded streams in linux_gl_backend_01):
  title (22 draws) and crackhouse (20,880 draws, 112 syncs, 16 zpass) presents are
  byte-identical across the base renderer (twice), inline, depth-1, threaded and threaded
  with a 1 ms hold; per-draw surface hashes (20,892 surfaces) are identical for base,
  inline and threaded. The recording covers the plain draw/clear path only; resident
  program/fixed draws are covered by the suites above. replay_01/replay.json.
- In-game paused captures were not usable as a pixel gate: two inline runs already
  differ (the paused scene animates). Recorded in correctness.json, not counted.

Performance — pre-declared gate (gate.json) FAILS:

| Run | Mode | Mean ms | p95 ms |
|---|---|---:|---:|
| c1 | inline (reference) | 21.943 | 26.068 |
| c2 | threaded | 22.244 | 26.987 |
| c3 | threaded | 20.690 | 24.293 |
| c4 | inline (reference) | 22.792 | 27.364 |

Pair c1→c2: candidate 1.37% slower mean, 3.52% slower p95. Pair c4→c3: 9.22% faster mean,
11.22% faster p95. All four clean, measurement complete, fixture unchanged; quiet check
found no other game/compiler/replay process before each run. The effect is inside
run-to-run variation; no speedup is claimed. (Earlier attempts live_1 and live_b1-b4 hit
the 160 s watchdog before controller initialisation, in both modes, while another session
was running a full build/native compile and other game runs on the same machine; kept
as evidence, not counted.)

Diagnostic profile, threaded (two_stage_thread_profile_01; not a timing comparison):
prepare-side flush time fell from 575 ms to 92 ms per 5 s window against the
baseline profile, but sync rose from 981 ms to 1132 ms: 81,600 of 116,935 sync barriers
had to wait for the submit thread (2.5 s cumulative), max 40 packets in flight. The D3D
work moved off the decode thread, and most of it is then waited for at the next
semaphore barrier (~28 per frame). This matches the plan's prediction that the
semaphore barriers bound the overlap.

Status: opt-in candidate only, not the default. Launcher:
private/test_evidence/two_stage_submit_02/play_candidate.py (threaded by default,
`--inline-submit` rollback in the same executable; env-kill colour and overlay as in
the uncensor candidates, `--retail-bw`/`--retail-tables`). Because the build compiled the
working-tree uncensor hooks, which default to uncensored when unset, the launcher sets
PUNISHER_ASSET_OVERLAY=0 explicitly for `--retail-tables`, and the benchmark runner pins
both hooks to retail.

Next lever: barrier frequency, not submission. Options are coalescing semaphore
releases the title cannot yet observe, or moving fixed-function vertex preparation onto
the GPU so decode shrinks. Async semaphore publication was rejected before
(DECISIONS.md). A new hypothesis is needed before it is retried.
