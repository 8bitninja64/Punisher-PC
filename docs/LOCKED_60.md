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

## Next steps, in order

1. **Fix the worker's lost wake-up.**
   - Find the DPC that sets the event at 0x0032E23C and what it reads.
   - Make the worker publish fence and report memory before it raises the matching
     interrupt, or re-raise the interrupt after publishing.
   - Verify that Funeral Home and Chop Shop load with the worker over 3+ runs.
2. **Gate the worker on speed** with a pre-declared four-mission AB/BA, plus the image
   checks from RENDER_WORKER.md (light-shaft room, boss flash).
3. **Count unhandled methods in bulk** inside `register_span` (about 2%, exact), and give
   NOPs a fast path.
4. **GPU-side fixed-function preparation**, so the GPU does fetch and skinning (up to about
   19% of the decode thread). This is a renderer and framework change with exactness tests,
   like the raw program path.
5. **Pacing:** once the tail fits in 16.7 ms, add a 60 Hz present cap, so frames above 60
   do not alternate with misses.

None of these is done yet. There is no frame-rate gain in this entry.
