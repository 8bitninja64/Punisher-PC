# Render worker (PUNISHER_RENDER_WORKER) and early releases (PUNISHER_EARLY_RELEASE) — 2026-11-28

Both are opt-in experiments; **neither is a default**. The render worker now renders
correctly in the tested scenes, but it is no faster once correct. Early releases alone
are slower. Summary:

| Configuration | Active, 900 frames | Images |
|---|---|---|
| reference (guarded vsync off) | 15.1-16.6 ms (AB/BA medians) | clean |
| worker as first committed (6315758) | -9.8% (render_worker_01 AB/BA) | WRONG: ghosting in the light-shaft room |
| worker + early release, all gates (this commit) | 15.05 / 15.17 ms (two runs) | clean (rwshot_ts, rwshot_c1) |
| early release alone | +7.6%, AB/BA FAIL (early_release_01) | clean |

The first worker's speed came partly from the game *skipping work*: with its fences
late, it reused stale effect results (the ghosting). Correct output costs that gain
back.

## Why

The 2026-11-28 profile (private/test_evidence/track_swizzled_01/fr_profile_01):
- the pushbuffer walk thread was the frame-rate limit, 95% busy;
- about 27% of its time was renderer callbacks (draw packing, texture and target
  lookups, syncs) that decide nothing the walk needs.

## What it does

- `src/renderer/render_worker.h`: a single-producer ring of 1024 reusable slots. Every
  executor renderer call is deep-copied (surface, state, combiner, textures, vertices,
  program words and constants, inputs, indices) and run in order on a worker thread
  under the renderer lock.
- Calls whose answer the walk needs wait for the worker: sync, zpass (without the hook
  below), image-copy prepare and write, release drains, and the first draw of each
  program (learning whether the renderer accepts it).
- Later accept/reject results are predicted exactly: draw_program's and draw_fixed's
  own input checks, plus a per-program status. A wrong prediction stops the game.
- Releases and fence events are queued; the worker runs their synchronous fallbacks
  itself.
- Framework patch `backend-deferred-present-report` (61z), inert unless registered:
  - the flip present (present sync plus window hand-off) and GET_REPORT /
    CLEAR_REPORT_VALUE can be handed to the back end, so they keep the worker's
    order without stopping the walk.
- CPU accesses the renderer services (protection faults, host access, host I/O) first
  drain the worker.
- A program or fixed draw is queued only if every texture it samples is page-guarded
  at that moment; otherwise it is processed synchronously.

## Results (private/test_evidence/render_worker_01)

- Speed, pre-declared AB/BA (gate.json), active workload, 900 frames, guarded vsync
  off in both arms, executable 5dd40d68: **PASS**.
  - Median mean 16.57 -> 14.94 ms (-9.8%, about 60 -> 67 fps); p95 21.35 -> 19.18 ms
    (-10.2%).
  - Every pair favours the worker; release delays 16-32 ms.
- **Images: FAIL.**
  - In the AB/BA build, every new-arm scene in the lit room shows blocky
    copies of the scene and ghosted HUD elements; the reference arm is clean.
  - The default rule requires matching images, so it is not a default.

## Diagnosis so far (rwshot_* shots from the checkpoint save, shot.sh)

| Variant | Image |
|---|---|
| no worker | clean |
| worker, every call synchronous (`PUNISHER_RENDER_WORKER_SYNC=1`) | clean (the copies are correct) |
| worker, only plain draws asynchronous (`PUNISHER_RENDER_WORKER_SYNC_KINDS=0xFFFE`) | clean |
| only program draws asynchronous (0xFFFB) | font-atlas glyphs in the scene |
| only fixed draws asynchronous (0xFFF7) | wrong coat colour |
| only releases asynchronous (0xFDFF) | clean |
| present/report hooks off (`PUNISHER_RENDER_WORKER_DEFER=0`) | still wrong |
| + drain before CPU access, + guarded-textures-only gate | HUD fixed; blocky ghost bands remain |

`PUNISHER_RENDER_WORKER_VERIFY=1` hashes, for every 8th queued draw, the guest bytes
it can read at enqueue and again at execution: each texture, its palette and the
destination target (when 256 KB or less). Over about 5.3 million items there were
**0 mismatches**, yet the image was still wrong. So the inputs do not change between
enqueue and execution. The divergence comes from renderer behaviour that depends on
when program and fixed draws run relative to the walk.

Ruled out:
- XDK frees resources on the time semaphore, not GET (`sub_00322C90`'s wait loop);
- no argument pointer is kept past a call;
- completion polling uses thread-safe D3D11 fences.

Open leads:
- the untracked 256x256 swizzled render target (0x83410000, the light-shaft buffer)
  and the `host_validated` / snapshot upload in `target()`;
- the idle publication now running on the worker.

## Also found: the end-of-frame wait

`sub_00194970` (end of every frame) waits for each resource in a list at 0xD9C6B8 /
0xD9C6BC:
- mostly dynamic vertex buffers, on their last-use fence;
- a few with internal references, which need a full GPU drain.

So each frame pays the pipeline tail (walk backlog, renderer, GPU and fence
publication). Another way to shorten that tail: publish releases once the renderer
has consumed the earlier work rather than at GPU completion. That is sound only if
the GPU never reads guest memory directly. The idea is sketched, not built.

## Root cause (2026-11-28, later)

Further shots (render_worker_01, rwshot_*):
- with the drain before CPU access and the guarded-textures-only gate, program-only
  and fixed-only async are clean (y2, y3), and so are program and fixed together (z1);
- everything async except releases and fence events is clean (z3);
- everything async except present and reports is ghosted (z2);
- a submit that waits (end of walk, GET reaches PUT) is still ghosted (s1).

So asynchronous releases produce the ghosting, but only together with asynchronous
draws, i.e. when the worker is far behind the walk. The inputs never change (verify
mode). What changes is when the game learns that its fences have passed: the worker's
lag now adds to GPU latency. The game reacts to a still-busy effect buffer by reusing
the previous frame's result, which shows as the ghost bands. That is game behaviour
under GPU lag the console never has, not corrupt data.

Fix: `PUNISHER_EARLY_RELEASE=1`. A semaphore release or method-5 fence event is
published as soon as the renderer has consumed everything before it, instead of after
GPU completion. This is sound because the GPU never reads guest memory:
- vertex data is copied at decode;
- textures are compared and uploaded from copies when the renderer processes a draw;
- render targets are page-protected, and CPU access still waits for the GPU (readback).

An unprotected dirty target keeps the synchronous path; earlier pending releases are
published first; the same CPU-ownership boundary applies. With it, worker shots
(rwshot_er_w) and early-release-only shots (rwshot_er_only) match the reference.

Diagnostics removed after use: the per-site lock counter and the walk-thread fault
log. They showed that the only other renderer entries are the game thread's faults
and host I/O, plus the walk thread's own faults in the image blit `memmove`.

## Making the worker correct (2026-11-28, later still)

Each ingredient was needed (shots in render_worker_01 and vsync_off_stress_01):
1. **Early release** (`PUNISHER_EARLY_RELEASE=1`, required with the worker): fences
   reach the game once their work is consumed, not after the worker lag plus GPU.
2. **Texture gate**: a draw is queued only if every texture it samples is
   page-guarded now (a later write must fault). Without it: wrong texture strips (rwshot_sub).
3. **Destination gate**: and only if its colour target is protected now
   (`blocked_pages`, maintained in protect_target). Without it, CPU-owned targets
   pick up later CPU writes (ghosting, rwshot_lf).
4. **Re-protect after image copies**: a blit's note_write re-validates and
   re-protects the targets it wrote; otherwise every later draw into the back buffers
   waited (424k synchronous draws, 48 fps).
5. **Swizzled targets tracked** with the worker (render-to-texture); otherwise
   every light-shaft pass waited.
6. Fault handler drains before and after a fault; after queuing, the walk re-checks
   the gate and waits if a page lost its protection in between.
7. Gate results are cached against `protection_generation`; the worker spins briefly
   before sleeping (a wake was a system call per item); frame timing runs on the
   walk thread as without the worker.

Remaining walk-thread cost of the worker is the deep copy (about 19% of the walk
thread before the last fixes). Avoiding it would need the executor to write into the
ring slot directly. That is a framework change, worth doing only if the decode work
behind the worker becomes the limit.

## Retest with draw merging (2026-11-29, private/test_evidence/rw_*)

Draw merging cut renderer calls about tenfold, so the worker was tried again on three
slow missions (`PUNISHER_RENDER_WORKER=1 PUNISHER_EARLY_RELEASE=1`, levels harness):
- Grand Nixon Island: 14.88 ms mean (67 fps), against 16.5-21 ms in default runs.
- Grey's Funeral Home and The Chop Shop: **the game hung while loading the mission**.
  The game thread stayed in one kernel wait, with no flips, until the harness killed it.

So the worker also has a deadlock during level loading. It stays opt-in and not a
candidate for a default until that is found.

## Deadlock fixed; default (2026-12-01)

The loading deadlock was the worker waiting on itself. `Renderer::sample` ->
`nv2a_backend_decode_texture` flushed the executor, and the flush's merged fixed draw went
back through `worker_call`. Framework patch 76z adds `nv2a_backend_decode_texture_detached`
(decode only, no flush), which the renderer uses on the worker thread. Gates and results are
in docs/LOCKED_60.md. The worker is the default on Windows and Linux; rollback
`--no-render-worker`.

