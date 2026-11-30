# Frame rate: the architectural change (plan) — 2026-11-26

2026-11-27 (later): 60 fps reached in the checkpoint. The submit-thread split from this plan now pays off, because async releases removed the barriers that bounded it (docs/SUBMIT_THREAD.md).

2026-11-27 update: the sync share is reconciled, and asynchronous semaphore releases are the default (docs/ASYNC_SEMAPHORE.md): about 50 -> 53 fps. The next serialising point is the method-5 fence interrupt drain.

## 2026-11-27 profile of the single build (toward 60 fps)

Quiet baseline: about 49-50 fps (mean about 20.1 ms, p95 about 23.5 ms). The graphics thread uses about 89% of a core (2125 of 2388 ms over 120 frames, private/test_evidence/prof60_01). Of its 284 stack samples:
- Renderer::sync about 21%: the GPU completion spin plus driver work, about 0.96 execution syncs per frame;
- flush, upload_vertices and the driver about 30%;
- the CPU geometry front end about 21%;
- other pushbuffer methods about 22%.

GPU draw time is only about 2.6 ms. The renderer's [D3D11 TIME] counters report far less sync time than the stacks do, which still needs reconciling. Next step, handed to the frame-rate session: asynchronous GPU completion for guest semaphore releases, so the CPU stops draining the GPU every frame, made default only after correctness checks and AB/BA.


Status: **implemented as an opt-in candidate (2026-11-26, docs/TWO_STAGE_SUBMIT.md). Correctness gates pass; the AB/BA performance gate fails (pairs +1.4% and -9.2% mean). Not the default.** Original plan text follows. Current playable builds run about 30–37 FPS (mean frame about 27 ms). 60 FPS needs 16.7 ms.

## Why the small tweaks are done

Evidence from docs/STABLE60_2026-11-19.md, CURRENT_PFB_PROFILE.md and private/test_evidence/stable60_profile_live_01:

- **The graphics worker thread is the bottleneck.** It uses 3,125–3,250 ms of CPU per roughly 3.3–3.5 s of wall time, about 93% of one core. The game thread is mostly waiting: 276 of 412 samples are in `KeWaitForSingleObject`, and PFB polling takes another large share.
- **That one thread does everything in series:** pushbuffer scan/decode, vertex fetch, fixed-function and programmable preparation, D3D11 upload/draw, and synchronous completion. The top samples are `Renderer::sync` (real GPU completion plus nested flush) 70, `upload_vertices` 31, the clock in the vblank-ack loop 25, `try_fixed_backend` 25, `try_program_backend` 21 and `fetch_attr` 20, out of 363 wall stacks.
- **The GPU itself is not the limit.** One instrumented frame had 262 draws totalling 2.6 ms of GPU draw time inside a 21.9 ms envelope.
- **Local tweaks are exhausted.** Clock conversion, paced presentation, compact inputs, raw-program batches and register spans each gave between about 0.5% and 7%, inside run-to-run noise. Earlier sessions recorded rejected or unrepeatable experiments; do not repeat them (BLOCKERS.md, DECISIONS.md).

## The change: a two-stage graphics pipeline

Split the graphics worker into:

1. **Decode/prepare (the existing NV2A thread).** It keeps the pushbuffer walk, the guest-visible state machine, semaphores, fences and every write the title can observe. It produces immutable, self-contained draw packets: decoded state, owned copies of vertex/index data and texture references with their content keys.
2. **Submit/complete (new host thread).** It owns the D3D11 immediate context: uploads, draws, flips and GPU completion queries.

The prepare stage stops waiting for D3D completion except where the title can observe the result:
- semaphore releases the title waits on;
- CPU reads of render targets, copies and `prepare_copy`;
- surface/texture aliasing (the existing ownership/write-fault tracking decides).

Those points become explicit barriers: drain the submit queue, then the existing synchronous completion. Everything else overlaps. While the GPU and driver finish batch N, the CPU decodes N+1.

**Expected effect:** at most the sum of the overlap-able parts, roughly the sync and upload share, about 25–30% of the worker's time. That is not 60 FPS alone. It is the prerequisite for the next step, moving vertex preparation into GPU shaders for the fixed path (the raw-program path already does this for programmable draws), because only then does decode stop being serial with submission.

## Correctness gates (before any default change)

- **Ordering:** every guest-observable effect keeps program order. Replay the retained pushbuffer/vertex corpora (tools/raw_program_batch, scripts/replay_d3d11_capture.py). Output must be pixel-identical to the current single-thread path, with barrier counts reported.
- **Ownership:** packets own their data. No guest pointer may be read after the prepare stage releases it. Test this with deliberate guest overwrites after enqueue, using the existing mutation controls.
- **Barriers:** forced-barrier mode (queue depth 1) must reproduce today's timing and output exactly; that is the regression reference.
- **Performance:** quiet, same-executable 600-frame AB/BA runs on the checkpoint fixture, with mean and p95 gates declared before running (the STABLE60 procedure). Only then is a candidate launcher built. The normal 9070 build stays the rollback.

## Start here

- **Code:** src/renderer/d3d11_renderer.cpp (`Renderer::sync` about :1283, `upload_vertices` about :802); external/xboxrecomp/src/kernel/nv2a_pb_exec.c (backend calls) and nv2a_backend.h (the callback contract: pointers are valid only during the callback, which is exactly what packets must copy).
- **Framework changes** go through a new patch in patches/xboxrecomp, never direct edits under external/.
- **Linux:** the same split is the natural place for a GL/Vulkan submit stage (see LINUX_PORT_PLAN.md), so design the packet format API-neutral.
