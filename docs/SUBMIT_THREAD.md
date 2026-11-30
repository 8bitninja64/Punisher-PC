# D3D11 submit thread — 2026-11-27 (default)

Default in the normal launcher; `--single-submit` is the rollback in the same
executable. It supersedes the opt-in two-stage candidate (docs/TWO_STAGE_SUBMIT.md).
That candidate failed its AB/BA because about 28 GPU-idle semaphore barriers per frame
bounded the overlap. After async releases, the deferred fence and the GPU hand-off,
a profile (barrier_count_01) showed:
- 1 sync per frame (the present);
- sync time 0.2 ms per 5 s;
- 0 MB of readback and target checks.

So the overlap that limit had blocked became available.

## Design (src/renderer/d3d11_renderer.cpp, PUNISHER_SUBMIT_THREAD=1)

- A "D3D11 submit" thread owns the immediate context and runs move-only tasks in
  submission order. `submit()` enqueues; inline mode (default without the option)
  runs the task at once, which is the original single-thread order.
  `barrier()` waits until every queued task has run.
- `flush()` is split:
  - The decode thread computes the constants, the dirty-rectangle bounds and every
    executor-owned decision. It moves the owned vertex, input, index and state
    vectors into a `DrawPacket`, holding references to every view, sampler, target
    and depth buffer used.
  - `execute_draw()` performs the original D3D11 calls in the original order, using
    submit-side state only: state-object caches, upload cursors, constant
    snapshots, the geometry cache and trace, occlusion queries, GPU timestamps.
- Tasks with owned data:
  - target uploads (and render-scale upscale);
  - readback copies (and downsample);
  - texture uploads;
  - depth clears.
- Barriers before any decode-side context use:
  - readback Map (all CPU visibility, including fault-handler reads);
  - zpass;
  - `sync()` (present/execution);
  - the GPU hand-off copy;
  - capture boundaries;
  - diagnostics;
  - shutdown.
- Completion tickets use a D3D11.4 fence. The submit thread runs `Signal(fence,
  ticket)` plus Flush. Polling is `GetCompletedValue()`, safe from any thread
  without the context, and waits use `SetEventOnCompletion`. So guest semaphore
  releases and fence signals never need a barrier. If the fence is unavailable,
  the renderer stays single-threaded.
- `PUNISHER_SUBMIT_QUEUE_DEPTH` (default 256) bounds the queue with back-pressure.
- `PUNISHER_SUBMIT_TEST_DELAY_US` holds each task (test control).
- `[D3D11 SUBMIT]` reports tasks, barriers, waits, back-pressure and maximum queue.

## Evidence (private/test_evidence/submit_thread_01)

- ctest 104/104. The new renderer_submit_thread_{async,queue,deferred,texture} run
  the deferred suites threaded with a 200 us per-task delay: async release ordering,
  completion queue, deferred readback, texture write tracking. All four also pass
  with a 500 us delay plus protection leases.
- Corpus replay (replay.json): title, crackhouse and profiles presents, plus the
  crackhouse per-draw hashes, are byte-identical across:
  - HEAD;
  - the current renderer inline;
  - threaded;
  - threaded with a 100 us delay.
- In-game:
  - The first measured frame matches the reference visually. 624 of 307,200 pixels
    differ, which fits the paused scene's own animation; earlier sessions found two
    inline runs differ too.
  - Active-workload 900 frames clean (45.6 fps); gameplay frame reviewed.
  - f1_menu_check and runtime_check_default pass with the thread active.
- Quiet AB/BA, gate declared first (gate.json), same exe 9827fdbd, `--normal-engine
  --gpu-present`, with or without `--submit-thread`:

| Run | Arm | Mean ms | p95 ms |
|---|---|---:|---:|
| st_ab_1 | single | 19.729 | 22.815 |
| st_ab_2 | thread | 16.433 | 19.591 |
| st_ab_3 | thread | 16.074 | 19.174 |
| st_ab_4 | single | 19.504 | 22.781 |
| st_ab_5 | single | 19.698 | 23.004 |
| st_ab_6 | thread | 16.760 | 20.539 |

Result: median mean −16.6% (19.70 → 16.43 ms, about 61 fps), median p95 −14.1%. Every
pair favours the thread, and release delays stay ≤31 ms. All gates pass. The reference
arm ran slower than in earlier AB/BAs on this machine (about 17.4 ms); the within-run
comparison is the result.

## Packet recycling and the fence release publisher (default)

Active-gameplay profile with the submit thread (prof_active_01):
- `operator new` and `memmove` were about 7% of graphics samples: every flushed
  draw allocated a packet, and the decode thread's queues regrew from empty.
- The game thread spent about 17% spinning in XDK D3D's kick-fence wait
  (`sub_00322C20`, PGRAPH 0x400B10 against the semaphore), i.e. waiting for
  releases to be published.

Changes:
- Packets are recycled through a pool, and their vectors swap back into the decode
  thread's queues, so storage keeps its capacity. `PUNISHER_PACKET_POOL=0` is the
  A/B reference. Two stale-field bugs (depth view, zero-initialised constants)
  were caught by the renderer suites before any game run.
- With fence tickets, a "Release publisher" thread waits on the fence for the
  oldest pending release and publishes as soon as the GPU completes it, under the
  renderer lock (try-lock, so shutdown can join it). Without it, the first
  packet-pool AB/BA showed multi-second publication delays during loading in both
  arms (4,016 ms and 484 ms in the reference arm, 250 ms in a pooled run). The
  decode thread was busy for seconds without polling. With the publisher, every
  run's maximum delay was 16 ms.

Quiet AB/BA (publisher_01, gate declared first; same exe 93e27203; publisher in both
arms):

| Run | Arm | Mean ms | p95 ms | Max release delay |
|---|---|---:|---:|---:|
| pub_ab_1 | no pool | 15.977 | 19.078 | 16 |
| pub_ab_2 | pool | 14.295 | 17.037 | 16 |
| pub_ab_3 | pool | 14.519 | 16.873 | 16 |
| pub_ab_4 | no pool | 16.099 | 18.606 | 16 |
| pub_ab_5 | no pool | 16.018 | 18.750 | 16 |
| pub_ab_6 | pool | 14.445 | 16.838 | 16 |

Result: median mean −9.8% (16.02 → 14.45 ms, about 69 fps); p95 −10.0%. All five
gates pass.

Other checks:
- ctest 104/104; the deferred suites pass threaded with a 300 us delay while the
  publisher runs.
- Replay byte-identical (packet_pool_01/replay.json).
- f1_menu_check and runtime_check_default pass.
- Active gameplay 900 frames clean: 51.7 fps (19.35 ms), up from 45.6 with the
  submit thread alone, max release delay 16 ms.

The engine's variable timestep (minimum 1/120 s, docs/TITLE_FRAME_TIMING.md) keeps
frames above 60 fps correctly timed.
