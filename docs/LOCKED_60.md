# Toward a locked 60 fps (2026-12-01)

Goal (user, 2026-12-01): a locked 60 fps, which means every frame within 16.7 ms and paced
evenly, not just a high average.

## Where it stands: active play, launcher defaults, game module build, RTX 3070 Laptop

The figures come from the 16 runs of `private/test_evidence/module_ab_01`: 900 frames per
run, 4 runs per mission.

| Mission | Mean | p95 | p99 | Frames over 16.7 ms |
|---|---|---|---|---|
| The Chop Shop | 13.7 ms | 18.5 | 24 | 12% |
| Lucky's Bar | 15.2-15.6 | 20-21 | 27 | 25-31% |
| Grand Nixon Island | 16.1-16.4 | 23-24 | 28-29 | 40-47% |
| Grey's Funeral Home | 17.8-18.5 | 23.5-24 | 30-31 | 54-68% |

The heavy missions need roughly 25% less work for the median frame, and about 40% less for
the tail.

## What limits it: Funeral Home profile (`private/test_evidence/fp1_04`)

The capture sampled both threads at 8 ms (`PUNISHER_CPU_CAPTURE` and
`PUNISHER_GAME_CPU_CAPTURE` through the levels harness). It was summarized with the new
`tools/cpu_profile/summarize_modules.py`, which also symbolizes `punisher_game.dll`.

- **The decode thread (GPU command walk) is saturated, about 100% busy. It is the limit.**
  - Method dispatch: about 30% (`nv2a_pb_exec_method`, `pb_consume`, `exec_word`,
    `nv2a_pb_scan`).
  - Fixed-function GPU path, 29% in `try_fixed_backend`:
    - 8.2% is renderer packing (`fixed_callback`);
    - the rest is CPU preparation before the GPU sees the batch: index dedupe (6.7%),
      attribute fetch (7.1%), skinning (3.1%) and value checks (1.8%).
  - CPU fallback for refused fixed batches (`ffp_vertex`): 8.4%, of which CPU lighting is
    3.2%.
  - Programmable path: 8.8%.
  - `note_unhandled`: 2.3%. About 16 M commands per second take the "unhandled" path: NOPs
    (0x0100, 73 M per run) and the model-view matrix registers 0x0480-0x04BF, which
    `nv2a_pb_exec_register_span` already stores directly but still counts one by one.
- **The game thread is only about 57% busy.**
  - 26.8% is spent in `sub_00322C90`, the game's wait for the GPU command stream.
  - 16% is kernel waits.
  - 10% is the 4x4 matrix multiply `sub_002921A6`. `PUNISHER_NATIVE_MATMUL` already exists
    but is opt-in: it failed its gate at -1.3% when the game thread was not the limit.

So the work has to come off the decode thread: either move it to the idle game-side
capacity, or make the GPU do it.

## The biggest lever: the render worker, and its loading deadlock

`PUNISHER_RENDER_WORKER=1` (docs/RENDER_WORKER.md) moves renderer calls off the decode thread.
On 2026-11-29 it ran Grand Nixon Island at 14.9 ms against 16.5-21 ms without it. It was
judged "no faster" on 2026-11-28, before PS_SPEC removed the GPU bottleneck. But **it
deadlocks while loading Funeral Home and Chop Shop**, so it never became a default.

Localized on 2026-12-01 (`rwh*` runs; reproduced with and without `PUNISHER_EARLY_RELEASE`):
- The process is not frozen: the loading screen keeps flipping at about 115 fps, with
  `KeInsertQueueDpc` calls and KickOffs continuing. It only makes 2 occlusion queries, so
  gameplay never starts.
- A new diagnostic, `PUNISHER_THREAD_DUMP_SECS=N` (src/module/module_host.c), prints every
  guest thread's esp and the code addresses on its stack every N seconds. It works because
  every guest thread binds its register table there in a game-module build.
- With it, the main thread is blocked: per-thread CPU time barely moves over 15 s, so it
  is not spinning. Its newest stack entry is `0x0032E24C`, next to `0x0032E23C`, a Direct3D
  event the title creates ("event 0x0032E23C built by the title: host event created").
- The only busy thread is a host-side thread with an empty guest stack, most likely the
  interrupt/DPC thread.
- Reading: a lost wake-up. The main thread waits on a D3D event that the GPU interrupt
  path sets. With the worker, the interrupt is still queued, but the event is never set.
  Likely cause: the worker's deferred fence publication lets the interrupt routine read the
  fence before its new value is visible, so it does not set the event, and nothing raises
  the interrupt again.
- Not yet confirmed: which routine sets 0x0032E23C, and the exact write/interrupt order in
  `src/renderer/render_worker.h` and framework patch 61z.

## Fixed: the worker's loading deadlock (2026-12-01, commit 76ea0f5)

The lost-wake-up reading above was wrong. Host stacks (`PUNISHER_THREAD_DUMP_HOST=1`, new in
module_host.c: Toolhelp + RtlVirtualUnwind) showed the real cause: **the worker waited on
itself**. On the worker thread, `Renderer::sample` calls `nv2a_backend_decode_texture`, which
flushed the executor first; the flush merged pending draws and issued `w_fixed`, which went
through `worker_call` and waited for the worker to drain its queue. That also raced the decode
thread on executor state. Bisection agreed: making only Fixed (0x8) calls synchronous through
`PUNISHER_RENDER_WORKER_SYNC_KINDS` loaded the level.

Fix: framework patch 76z `decode-texture-detached` adds
`nv2a_backend_decode_texture_detached`, which decodes into a local `Texture` without the
flush. The renderer uses it whenever it is on the worker thread. The worker has already
received every draw before the texture use, so no flush is needed there.

Gates (pre-declared, `private/test_evidence/worker_ab_0N/gate.json`):
- `worker_ab_01`, four missions, AB/BA, 2 pairs each: **failed** on its no-regression
  rule. Grand Nixon came out at 1.026, from a single worker run that started slowly
  (19.5 ms mean, p95 32 ms). The other missions came out at Lucky's Bar 0.882, Funeral Home
  0.867 and Chop Shop 1.009.
- `worker_ab_02`, Grand Nixon only, 8 runs: **passed**. The mean ratio was 0.825, the median
  0.81 and the p95 ratio 0.838 (about 63 -> 76 fps).

Default on both platforms since 76ea0f5. Rollback: `--no-render-worker`. The launcher turns
it on only if the build receipt lists the 76z patch. Checks:
- Windows ctest 107/107, plus runtime_check_default, f1_menu_check, pad_menu_check and
  widescreen_check (`worker_default_01`); the light-shaft shots match.
- Linux (fresh clone): ctest 37/38, where the known lavapipe flake passes alone. A 200 s
  gameplay run with the worker had 0 faults (3.4M worker items).

Where it stands now (worker default, `worker_ab_0N` new arms), as mean frame time:

| Mission | Mean |
|---|---|
| Chop Shop | about 13.5 ms |
| Lucky's Bar | about 13.6 ms |
| Funeral Home | about 15.3 ms |
| Grand Nixon | 12.5-14 ms, with one 19.5 ms outlier |

p95 is still 17-20 ms in every mission, so the frame time is not locked yet.

## Where it stands after the vertex cache (fvc_ab_02 new arms)

| Mission | Mean | p95 |
|---|---|---|
| Chop Shop | 12.4 ms | 16.4 ms |
| Lucky's Bar | 12.9 ms | 17.1 ms |
| Funeral Home | 13.7 ms | 17.4 ms |
| Grand Nixon | 13.0 ms | 17.6 ms |

The means are all under 16.7 ms now; p95 is still about 16.4-17.6 ms.

## Batched command runs (79z pb-runs, gate pbr_ab_01)

A packet-shape count over The Chop Shop (`private/test_evidence/pbr_01/packet_shape_chop_shop.txt`) showed most command words
come in a few kinds of long run: index pairs (153M words), the matrix registers 0x0480-0x06BF (about 250M, of which the
composite matrix at 0x0680, 54M, was outside `register_span`), vertex-program uploads (55M), zero NOP padding (51M, in runs of
about 144), array formats (38M) and constants (27M). Each word went through all of `nv2a_pb_exec_method`'s checks.

`nv2a_pb_exec_run` (`PUNISHER_PB_RUNS=1`) takes a whole run: the first word takes the full path (initialisation, merge and
transform-queue flushes, draw-merge bookkeeping), and the rest get only the register store and the method's own action, which
is exactly what the full path gives them once nothing is pending. Zero NOPs are batched only after a zero NOP that reached the
software-method handler. Trace and verbose modes keep the word-by-word path. `PUNISHER_PB_RUNS_VERIFY=1` runs every batch both
ways from the same state and stops on any difference: 0 in missions 1, 2, 4 and 8 (110M runs, 1.3G words).

Gate pbr_ab_01 (declared before running, 32 runs) PASSED:

| Mission | Mean before | Mean after | Ratio | p95 before | p95 after |
|---|---|---|---|---|---|
| Chop Shop | 11.68 ms | 11.29 ms | 0.966 | 15.6 ms | 14.5 ms |
| Lucky's Bar | 12.97 | 12.08 | 0.932 | 17.1 | 15.4 |
| Funeral Home | 13.92 | 12.99 | 0.933 | 17.6 | 16.2 |
| Grand Nixon | 13.09 | 11.41 | 0.872 | 18.0 | 15.3 |

Median 0.932, p95 median 0.908, every run 900 frames and 0 faults. Default on both platforms; `--word-dispatch` is the rollback.
`nv2a_pb_exec_method`'s self time on the decode thread fell from 12.9% to 4.6%. **Every mission's p95 is now under 16.7 ms.**

## Locked 60: the frame limiter (default, cap_01)

With every mission's p95 under 16.7 ms, a frame limiter makes the rate even. `PUNISHER_FRAME_CAP=<fps>`
(src/patches/shared_hooks.inc, shared by both hosts) waits on the game thread at the top of the end-of-frame
function (sub_00194970, once per game frame) until a deadline one period after the previous one. Most of the wait
is a high-resolution timer sleep; the last 0.7 ms is spun. A late frame moves the next deadline to now + period, so
frames never burst to catch up. The engine's variable timestep sees an even 16.67 ms, and a late frame simply has a
longer step: there is no drop to 30 as a vsync wait would give. The launcher passes `--fps-cap 60` by default
(`--fps-cap 0` runs uncapped, any other value sets that rate). The F1 menu's Graphics page changes it live
(60 / 120 / uncapped) and saves it to the profile's `settings.ini`, which both launchers use when `--fps-cap` is not
given (docs/F1_MENU.md).

Pacing in active play (cap_01, harness without the mid-measurement screenshot, 900 frames, one run each):

| Mission | Uncapped mean / SD | Capped mean / SD | Capped within 1 ms of 16.67 | Capped over 17.7 ms | Capped max |
|---|---|---|---|---|---|
| Chop Shop | 10.58 / 1.45 ms | 16.67 / 0.55 ms | 99.1% | 0.4% | 28.5 ms |
| Lucky's Bar | 11.88 / 1.50 | 16.67 / 0.52 | 99.4% | 0.3% | 26.9 |
| Funeral Home | 12.44 / 1.62 | 16.68 / 0.29 | 98.7% | 0.9% | 21.5 |
| Grand Nixon | 10.93 / 1.91 | 16.67 / 0.40 | 98.8% | 0.6% | 22.8 |

Notes:
- The levels harness takes a screenshot 8 s into the measurement; the frame dump writes a BMP on every flip while
  its trigger exists, which made ~15 frames run 22-35 ms. That is the harness, not the game
  (`cap_01/levels_noshot.sh` leaves it out).
- `levels_01/play_env.json` is generated with `--fps-cap 0`, so speed gates still measure throughput.
- On a fixed-refresh display that is not a multiple of 60 Hz (this laptop's panel is about 232 Hz), each frame is
  shown for 3 or 4 refreshes; a 60/120/240 Hz mode or G-Sync/FreeSync shows it evenly.

Loading is not slowed (load_01, missions 1/4/8, 3 runs each way, alternating order): the frame benchmark starts
at the Start Mission press and the load ends where the intro starts flipping steadily. Capped medians 0.97 / 1.00 /
0.97 s, uncapped 1.01 / 0.98 / 0.99 s. A mission loads in about a second of ~100 ms blocking flips, which the limiter
never waits on.

### Hitches (80z report-buffered)

`tools/cpu_profile/hitch_frames.py RUN DECODE.json GAME.json` lines the 2 ms stack samples of both threads
(`PUNISHER_CPU_CAPTURE_MS=2 PUNISHER_CPU_CAPTURE_LIMIT=16384`) up with each slow frame's flip window and ranks what
is over-represented. The top cause was `fprintf` inside the executor's periodic report: every 10 s, about 150
unbuffered stderr writes on the walk thread took 3.5-6.9 ms. Framework patch 80z buffers stderr for the report
(0.08-0.13 ms now; `PUNISHER_REPORT_UNBUFFERED=1` restores line-by-line output) and reads the vblank-ack clock once
per ack pass instead of once per register. Capped, 8 runs over missions 1/2/4/8 (cap_01/confirm_pacing.out):

| Mission | Worst frame | Over 17.7 ms | Within 1 ms of 16.67 |
|---|---|---|---|
| Chop Shop | 18.9 / 20.5 ms | 0.3 / 0.4% | 99.2% |
| Lucky's Bar | 17.6 / 19.7 | 0.0 / 0.6% | 100 / 99.2% |
| Funeral Home | 17.8 / 18.6 | 0.1 / 0.3% | 99.8 / 99.3% |
| Grand Nixon | 17.1 / 18.1 | 0.0 / 0.1% | 100 / 99.8% |

The worst frames were 21-28 ms before. What remains is one or two frames a run within about 2-4 ms of the
period, with no single cause in either thread's samples.

## Next steps, in order

1. ~~Fix the worker's deadlock~~ and ~~gate it~~ (done, above).
2. ~~A static-pushbuffer decode cache~~: built as the fixed vertex cache (docs/VERTEX_CACHE.md).
   Exact (verify mode: 0 mismatches over 2.6M hits), but gate fvc_ab_01 FAILED (median 0.986;
   Funeral Home 0.939, Lucky's Bar 0.967, Chop Shop and Grand Nixon flat).
   Then the shared form and a program vertex cache (78z): hits hand their cached vertices to
   the render worker by reference. Gate fvc_ab_02 PASSED (median 0.927, every mission faster,
   p95 0.927); now the default.
3. ~~Method dispatch~~: batched command runs (79z, above). Gate pbr_ab_01 PASSED; now the default.
   Left: the per-header walk loop (`nv2a_pb_scan`, about 5%) and the ack pass's clock reads
   (`xbox_VblankAckHeld` per register entry, about 3%; a once-per-pass version is drafted).
4. **GPU-side skinning** (about 7% of the decode thread on cache hits). The CPU still needs
   w for the exact rejection check, so this needs a new idea, not just moving the code.
5. **Fewer worker sync waits.** Grand Nixon has about 280k `unstable` waits per run.
6. **Count unhandled methods in bulk** inside `register_span` (about 2%, exact).
7. ~~Pacing~~: the 60 fps frame limiter is the default (above). What is left is the rare hitch (0.3-0.9% of frames over 17.7 ms).
