# Draw merging (RECOMP_DRAW_MERGE) - default since 2026-11-28

## Why

The D3D split measurement (docs/D3D_SPLIT.md) showed that about 57% of the
pushbuffer walk's time is draw execution. It was extended with per-draw statistics
(RECOMP_PB_SPLIT_STATS, framework patch pb-split-stats). Active play, per 5 s:

- **Static blocks are tiny draws.** Pre-recorded static pushbuffers issue about 4,700
  draws per frame, about 6 indices each. Ring draws are about 80 indices each.
- **Most draws are exact repeats.** About 85% of all draw time is draws that repeat an
  earlier draw exactly: same layout, index list and vertex bytes.
- **The cost is per-draw overhead.** 10.9 M of 12.8 M static-block draws, and 2.5 M
  ring draws, follow the previous draw with no state change between them. Only index
  pushes, BEGIN_END and unchanged vertex array registers come between. Those draws took
  about 13.5 s of about 29 s of draw time in the run, at about 1 us each, almost all
  per-draw setup: surface, render state, textures, executor flush and renderer
  callback.

The earlier geometry cache (2026-11-17, closed) keyed on sampled vertex bytes and lost
to full-byte validation. Merging needs no validation: nothing changed between the
draws by construction.

## What it does

Framework patch `*-draw-merge.patch` (nv2a_pb_exec.c), with `RECOMP_DRAW_MERGE=1`:

- **What can join a batch.**
  - The draw must be a triangle list, strip or fan.
  - It must run on the fixed-function or vertex-program path.
  - It must not use inline arrays or immediate vertices.
  - It must have the same vertex array registers as the pending batch.
  - Such a draw is converted to its triangle list with `batch_triangles`, the same
    conversion the resident paths use, and appended to a pending batch.
  - Merging is off in decode-verify mode.
- **When the batch is drawn.** It is flushed and drawn as one triangle-list draw:
  - before any method that is not merge-safe (merge-safe: BEGIN_END, 0x1800/0x1808
    indices, 0x1810 DRAW_ARRAYS, 0x1720-0x179F array offsets and formats);
  - before every fast transform-constant word;
  - at every executor flush, including the end of each walk (submit) and
    `nv2a_pb_exec_finish`;
  - when its limits fill: 21,843 triangle indices, 65,536 original indices, 4,096 draws.
- **Drawing state.** The pending batch keeps its own copy of the vertex array
  registers. The current draw's prim, indices and registers are saved and restored
  around the flush.
- **A single pending draw runs unchanged**, as its original primitive.
- **A merged batch the resident GPU paths refuse is replayed draw by draw.** This covers
  a non-finite value, a failed position fetch or prepare, or a fall-through to the CPU
  transform. So every draw takes the path it would have taken alone.
- **Verify mode.** `RECOMP_DRAW_MERGE_VERIFY=1` (benchmark `--draw-merge-verify`)
  hashes, when a batch starts, the register file (without the merge-safe methods), the
  composite matrix, all 192 vertex-shader constants and the transform mode. It stops
  (`[STOP]`, exit 95) if any differ when the batch is drawn.
- **Statistics** every 5 s: `[DRAW MERGE] merged_batches= merged_draws= single= replays=`.

**Launcher.**
- Default when the build receipt records the patch (capability `draw_merge`).
- `--no-draw-merge` is the rollback.
- Benchmark: `--draw-merge`.

## Evidence (private/test_evidence/draw_merge_01)

**Verify run.** Full active workload with `--draw-merge-verify`, 900 frames: 1.65 M
merged batches (about 10 draws each), no state change, exit 0, no faults. Replays were
3.4% of merged batches.

**AB/BA**, pre-declared in `gate.json`:
- setup: active, 900 frames, launcher defaults, game vsync on;
- gate: mean at least 5% lower, p95 not higher, every pair, all runs valid.

| arm | means (ms) | median mean | median p95 |
|---|---|---|---|
| ref | 18.89, 17.97, 18.64 | 18.64 | 22.98 |
| merge | 16.02, 16.70, 16.47 | 16.47 | 20.74 |

Change: -11.6% mean (about 53.7 to 60.7 fps), -9.8% p95. Passed.

**Confirmation AB/BA**, pre-declared in `confirm/gate.json`: the same gate with
guarded vsync off in both arms.

| arm | means (ms) | median mean | median p95 |
|---|---|---|---|
| ref | 16.49, 17.88, 17.43 | 17.43 | 22.58 |
| merge | 13.86, 14.40, 14.33 | 14.33 | 18.39 |

Change: -17.8% mean (about 57 to 70 fps), -18.6% p95. Passed.

**Images.**
- Paused checkpoint: merge vs reference differs by 63,732 pixels. Two reference runs
  also differ, by 79,882 pixels; the scene is animated (menu highlight, background).
  The images match by eye (`pause_cmp.png`).
- Active-workload light-shaft room and garage route: match by eye (`active_grid.png`,
  `garage_grid.png`).

**Default checks with merging on:**
- ctest 107/107;
- f1_menu_check, runtime_check_default, widescreen_check: pass;
- launcher tests 34/34.
