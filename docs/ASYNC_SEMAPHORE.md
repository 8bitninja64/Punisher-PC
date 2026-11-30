# Asynchronous guest semaphore releases — 2026-11-27

Default (with the stage-2 deferred fence, below) in the normal build and launcher (`scripts/play_native.py`); `--sync-semaphore`
is the rollback in the same executable.

## Why

Reconciling the 60 fps profile (prof60_01/prof60_02): the renderer's `[D3D11 TIME]`,
`[D3D11 DETAIL]` and `[D3D11 COMPLETION]` lines are per-5-second windows, not per-run
totals. In gameplay one window holds about 240 presents, about 7,300 execution syncs
(about 30 per frame) and about 990 ms of GPU completion wait (`wait_ms` delta). That is
about 4 ms per frame, about 21% of the graphics thread, matching the stack profile's
Renderer::sync share. The counters and the stacks agree; the "0.07 ms" reading came
from dividing a window total by the wrong count.

Every XDK semaphore release (BACK_END_WRITE_SEMAPHORE_RELEASE, 0x1D70) called the
back end's finish: End a D3D11 event query, Flush, spin on GetData until the GPU idles,
then write the value. The GPU sat idle while the CPU spun, and the CPU sat idle while
the GPU drained, about 30 times a frame.

## What changed

- Framework patch `...-async-semaphore-release.patch` (53z): an optional semaphore
  publisher and an idle hook. A publisher that returns nonzero takes (va, value) and
  must write it later, in order, after real GPU completion; zero keeps the
  synchronous finish-then-write path. The device poller calls the idle hook once per
  pass on the executor thread.
- Renderer (`src/renderer/d3d11_renderer.cpp`): `take_release` issues a completion
  ticket through the existing bounded event queue (`enqueue_completion`, 64 real
  D3D11 event queries; no timer ever grants completion) and queues the release. A
  release is written to guest memory only when its ticket's query reports done, oldest
  first. If any dirty render target is unprotected (CPU-visible without a fault), the
  ticket is refused, every earlier release is published, and the caller takes the
  old synchronous path.
- Ordering points that drain (wait, then publish everything queued):
  - every software method, before it runs (`src/probe_graphics.c`). Method 5
    signals the guest's fence event, and the waiter re-reads the semaphore;
  - `sync()` (execution finish, present sync, image-copy finish);
  - shutdown.
  Non-blocking publication runs at each release, each scan-boundary submit and each
  device-poller pass.
- CPU visibility is unchanged: protected targets still read back on first CPU
  access, unprotected targets force the synchronous path, and `host_validated` is
  cleared at take and at publication (the CPU-ownership boundary moved to
  publication).
- Gating: `PUNISHER_ASYNC_SEMAPHORE=1` (requires deferred readback); the launcher
  sets it when the receipt records patch 53z and the current renderer and
  probe_graphics sources. `benchmark_checkpoint.py --normal-engine` mirrors the
  launcher, with `--sync-semaphore` as the reference.

## Evidence (private/test_evidence/async_semaphore_01)

- Native suite: 98/98, including the new `renderer_async_releases`:
  - 300 releases, published in order and never ahead of their ticket;
  - idle-only publication;
  - the unprotected-target fallback publishes earlier values first;
  - shutdown drains;
  - inert without the option.
- `probe_graphics` checks the drain precedes the method-5 signal. Launcher,
  benchmark and patch-stack tests: 45/45.
- Replay (replay.json, tools/async_semaphore/replay): title, crackhouse and profiles
  streams. Presents are byte-identical across the HEAD renderer and the working
  renderer, with the option unset, deferred, and async set. The crackhouse per-draw
  hash run is identical too. The replay calls finish() for releases, so this proves
  the synchronous path unchanged; the async ordering is covered by the test above and
  the game runs.
- f1_menu_check (async_f1_menu_01) and runtime_check_default (async_runtime_default_01)
  pass with async active (log line `[D3D11 ASYNC SEMAPHORE] enabled`).
- Quiet same-executable AB/BA, 600 frames, `--normal-engine`.
  - Setup: executable 6c1c4439; gate declared in gate.json before running; order
    ref/new/new/ref/ref/new.

| Run | Arm | Mean ms | p95 ms | FPS |
|---|---|---:|---:|---:|
| async_ab_1 | sync (ref) | 19.901 | 23.179 | 50.25 |
| async_ab_2 | async | 18.718 | 22.934 | 53.43 |
| async_ab_3 | async | 18.932 | 22.470 | 52.82 |
| async_ab_4 | sync (ref) | 19.875 | 23.162 | 50.31 |
| async_ab_5 | sync (ref) | 20.157 | 23.393 | 49.61 |
| async_ab_6 | async | 18.986 | 22.655 | 52.67 |

  Result: median mean 19.901 → 18.932 ms (−4.87%); median p95 23.180 → 22.655 ms
  (−2.26%). Every pair favours async. All four gates PASS (async_ab_result.json).

## Remaining waits

Release statistics from async_ab_3: about 41% of releases are followed by a software
method that must drain, and every such drain waits (about 0.05 ms each). The remaining
completion wait is about 157 ms per 5 s, down from about 990 ms. Releases never queue
more than 3 deep (max publish delay 32 ms, at loading). So the method-5 fence interrupt
is now the serialising point. On the console, that interrupt fires only when the GPU
reaches it.

This is still about 53 fps, not 60.

## Stage 2: deferred fence signal (default since 2026-11-27, PUNISHER_ASYNC_FENCE)

Software-method histogram (PUNISHER_SWMETHOD_STATS, swmethod_stats_01): over a run,
about 18.6M calls had param 0, about 11k param 1, about 4.9k method 5 and about 5.5k
method 13 (8 and 9 appeared a few times). Param 0 is a plain NOP that the framework
hands to the handler; it is not a trap on the console. Stage 1 drained before every
call, NOPs included, and that is where the remaining waits came from.

Under PUNISHER_ASYNC_FENCE:
- method 5 (fence interrupt): the event is validated at trap time as before, then
  its signal is queued in the same FIFO behind a new completion ticket. So earlier
  semaphore values are written before it and later ones after it, as when the GPU
  reaches the trap. If the ticket is refused (unprotected dirty target), it drains
  and signals now;
- method 13 (pushbuffer fixup, a guest-visible memory change): still drains;
- NOP and the unimplemented methods (1, 8, 9): no effect in this runtime, so they are
  not ordering points. They do a throttled non-blocking poll (at most once per
  millisecond).

The poll was added after a diagnostic run (async_fence_smoke_02/diag_01). During level
loading one long pushbuffer scan starved the device-poller's idle hook, and a release
waited 3.7–4.4 s to be published. With the poll, the maximum delay is back to 16–32 ms,
the same as stage 1. `[D3D11 ASYNC DIAG]` reports which path published the slowest
entry.

Tests: ctest 98/98.
- renderer_async_releases: 40 release / fence / release triples; each fence must
  see the earlier value written and the later one not.
- probe_graphics: deferred method 5 neither drains nor signals immediately; in fence
  mode NOPs poll and do not drain; in reference mode they drain.
- Launcher/benchmark/patch-stack: 45/45.
- Replay (async_fence_01/replay.json): presents byte-identical to the stage-1 HEAD
  renderer.
- f1_menu_check and runtime_check_default pass with the fence active.

Quiet AB/BA (async_fence_01/gate.json declared first; same exe c2571147; ref = stage-1
default):

| Run | Arm | Mean ms | p95 ms | FPS | Max release delay |
|---|---|---:|---:|---:|---:|
| fence_ab_1 | ref | 18.689 | 21.813 | 53.51 | 31 |
| fence_ab_2 | fence | 18.372 | 21.372 | 54.43 | 32 |
| fence_ab_3 | fence | 18.446 | 21.591 | 54.21 | 16 |
| fence_ab_4 | ref | 18.698 | 21.677 | 53.48 | 32 |
| fence_ab_5 | ref | 19.164 | 22.435 | 52.18 | 16 |
| fence_ab_6 | fence | 18.379 | 21.954 | 54.41 | 16 |

Result: median mean −1.71%, median p95 −1.02%. Every pair favours the fence; it
signalled every deferred event with 0 failures; all five gates PASS. Launcher rollback:
`--sync-fence` (async releases stay on) or `--sync-semaphore` (both off).

Active gameplay sanity check (900 frames with --active-workload; single runs, not a gate):

| Run | Mean ms | p95 ms | FPS |
|---|---:|---:|---:|
| sync reference (sync_active_ref_01) | 24.90 | 31.05 | 40.2 |
| async + fence (async_fence_active_01) | 23.69 | 29.67 | 42.2 |

The async + fence run was clean: 6,222 fence signals delivered and no faults.

Total since the start of this work in the paused checkpoint scene: about 50.2 → 54.4
fps. The completion waits are now nearly gone (stage 2: 85 method drains in a run,
0.3 ms of wait), so what remains is graphics-thread CPU work. Per the profile, that is
flush/upload/driver about 30%, the CPU geometry front end about 21%, and other
pushbuffer methods about 22%.
