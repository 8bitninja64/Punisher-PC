# Geometry upload ring (PUNISHER_VERTEX_UPLOAD_RING) - default since 2026-11-29

## Why

Profiles of the three slowest missions (private/test_evidence/wp_*, levels harness
with wall-stack captures) showed the walk thread waiting, not computing:
- The Chop Shop: about 24% of the walk in `Renderer::barrier`, behind
  occlusion-query results (GET_REPORT) and the present sync;
- Grey's Funeral Home: renderer syncs and readbacks;
- the game thread spinning in `sub_00322C20`, which polls an NV2A register until
  the walk catches up.

A capture of the D3D11 submit thread instead (diagnostic
`PUNISHER_CPU_CAPTURE_SUBMIT=1`, sbp_01, The Chop Shop) found where the walk's
barrier waits go:
- about 60% of the submit thread is in `upload_vertices`;
- about 48% is the display driver blocked inside `Map`.

Every geometry upload mapped its buffer with `WRITE_DISCARD`. The renderer profile
(`RECOMP_GPU_PROFILE=1`, gpr_01) counted about 81,000 discards per 5 s, with 2.8 s
of every 5 s spent in `Map`. The driver throttles that many renames.

## What it does

The append ring already existed (opt-in since 2026-11-18; docs/GRAPHICS_BENCHMARK.md):
- ordinary vertices, program inputs and program indices append with
  `WRITE_NO_OVERWRITE` beyond everything written to that buffer;
- `WRITE_DISCARD` is used only when a buffer wraps.

It was closed then after a synthetic offline workload showed no gain, "with no
additional game run". With the ring on in The Chop Shop, `Map` time fell from about
2,840 ms to about 33 ms per 5 s (ring_01).

Launcher: default when the build receipt records the current renderer source
(capability `upload_ring`). `--no-upload-ring` is the rollback.

## Evidence (private/test_evidence/ring_ab_01)

**AB/BA** across four missions, gate declared first in `gate.json`:
- levels harness, launcher defaults, 900 measured frames per run;
- order ref, new, new, ref per mission;
- gate: median of the per-mission mean ratios at most 0.97, at least 3 of 4
  missions faster, all runs valid.

| Mission | ref (ms) | ring (ms) | ring/ref | p95 ratio |
|---|---|---|---|---|
| The Chop Shop | 25.24, 23.74 | 21.84, 22.85 | 0.912 | 0.946 |
| Lucky's Bar | 17.26, 17.29 | 17.15, 17.38 | 0.999 | 0.978 |
| Grey's Funeral Home | 21.93, 21.68 | 20.46, 20.21 | 0.933 | 0.980 |
| Grand Nixon Island | 16.35, 18.44 | 15.77, 17.38 | 0.953 | 0.978 |

The median ratio is 0.943, with 4 of 4 missions faster and the median p95 ratio
0.978. **Passed.**

**Images.** Shots of The Chop Shop, Grey's Funeral Home and The Igor Baltiysky after
the intro, ring vs reference (`levels_01/vs_sheet_14.png`, `vs_sheet_8.png`), match
apart from animation timing.

**Default checks** with the ring on:
- ctest 107/107;
- f1_menu_check, runtime_check_default, widescreen_check: pass;
- launcher tests 35/35.

## Also in this build (opt-in, not defaults)

- **`PUNISHER_ASYNC_REPORT=1`.** GET_REPORT and CLEAR_REPORT_VALUE are queued on
  the submit thread, which owns the occlusion queries.
  - The submit thread writes the 16-byte report once the report's queries complete,
    and the title polls the done word, as on the console.
  - A semaphore release or fence event queued after a report is published only
    after that report is written, and every waiting drain waits for the reports.
  - It removed the walk's GET_REPORT barriers in The Chop Shop (zpass barriers 0),
    but the time moved to the present sync (arp_01). One run is 24.18 ms against
    24.70, so it is not a measured gain.
  - Runs clean in 6 Chop Shop runs.
- **`PUNISHER_CPU_CAPTURE_SUBMIT=1`** (diagnostic): the second wall-stack capture
  samples the submit thread instead of the game thread.

## Swizzled target tracking (PUNISHER_TRACK_SWIZZLED) - default since 2026-11-29

After the ring, The Chop Shop's walk still waited at every present sync. That sync
reads back, with a GPU wait, every dirty render target that is not page-tracked.
Swizzled render-to-texture targets (effect buffers such as the light-shaft target)
were tracked only with the render worker. `PUNISHER_TRACK_SWIZZLED=1` tracks them
without it, so they are read back only if the CPU touches them:
- one Chop Shop run: readbacks about 14,600 -> 613, waited syncs about 25,000 ->
  9,900, 20.0 ms against about 22.3 ms.

**Images** (tracking on vs off, start of mission):
- Crackhouse, The Chop Shop, Grey's Funeral Home, The Igor Baltiysky:
  `levels_01/sw_sheet.png`;
- the boss's red damage flash renders the same (`levels_01/swb_hit_cmp.png`);
- the checkpoint light-shaft room, where the render worker once ghosted:
  `lightshaft_01/ls_grid.png`, same shafts, no ghost bands.

**AB/BA** (private/test_evidence/swz_ab_01, gate declared first, same rule as the ring):

| Mission | ref (ms) | tracked (ms) | ratio | p95 ratio |
|---|---|---|---|---|
| The Chop Shop | 23.30, 21.77 | 19.23, 19.74 | 0.865 | 0.914 |
| Lucky's Bar | 17.25, 17.28 | 15.28, 15.41 | 0.889 | 0.900 |
| Grey's Funeral Home | 20.21, 20.16 | 18.60, 18.40 | 0.917 | 0.940 |
| Grand Nixon Island | 18.31, 17.36 | 17.06, 16.73 | 0.947 | 0.980 |

The median ratio is 0.903, with 4 of 4 missions faster and the median p95 ratio
0.927. **Passed.**

f1_menu_check, runtime_check_default and widescreen_check pass with the launcher
defaults. Launcher: same receipt check as the ring; `--eager-swizzled-readback` is the
rollback.


## Present lag (PUNISHER_PRESENT_LAG=1) - opt-in experiment, not adopted (2026-11-29)

After the ring and swizzled tracking, The Chop Shop's walk thread still spent about 24%
of its time in the present sync's full GPU wait (`poll_completions(true)`), about 20%
with the game's vsync switch off (pf3_01, pfv_01). The option makes a present sync with
no unprotected dirty target queue a completion ticket and wait only for the previous
present's ticket; releases still publish in ticket order through the publisher.

- **Alone: no gain.** Chop Shop 21.83 ms against 21.26, Funeral Home 18.73 against 18.17
  (lg1). The present wait leaves the walk (pfl_01), but the game thread then waits in the
  game's own per-frame fence (`BlockOnFence`, the guest vsync switch), so frame time is unchanged.
- **With `PUNISHER_GUEST_VSYNC=0`: stalls.** Twice in the levels harness and once in a
  stepped run (vld_01), the game froze when the Chop Shop intro was skipped into the
  level load. The renderer hit no GPU timeout, so the game is waiting on something else;
  not yet diagnosed (no debugger in this environment).

For reference, guest vsync off alone in Chop Shop: 18.04 and 18.49 ms (vo1, vo2) against
about 21 ms with the default; it already passed its own AB/BA (docs/GUEST_VSYNC.md) and
waits only for a user playtest of the freeze route.

### Present-lag stall diagnosed (2026-11-29, later)

With the game's vsync switch off (now the default), the stall is reproducible at the
Chop Shop intro-to-level transition (`levels_01/stall_test.sh`). `PUNISHER_SAMPLE=1`
stacks during it: every thread idle; the game thread in XDK `D3D_BlockOnTime`
(sub_00322C90, from sub_0017DCB0) waiting with no timeout on the device event at
device+0x1DCC; no release pending in the renderer. BlockOnTime clears that event by a
plain store, queues software method 5 and, when the GPU is close, cancels it by
overwriting it with NOPs and spins instead. Bisection (temporary variants, reverted):
- waiting for all GPU work at the present (no stall) vs only the previous present's
  ticket, with or without the submit barrier (stall 3/3 each);
- a full sync whenever a deferred event signal is pending at the present: still stalls;
- `PUNISHER_ASYNC_FENCE` off (method 5 signalled synchronously): no stall 2/2, but much
  slower: Chop Shop 25.92 / 24.48 ms against 20.33 / 19.48 ms for the default (lr/ln runs).
So the lost wakeup is the deferred method-5 signal arriving relative to BlockOnTime's
manual event clear while the GPU lags a frame. Present lag stays opt-in and unusable with
the default; not pursued further.
