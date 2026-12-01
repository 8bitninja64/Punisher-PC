# Vertex cache (2026-12-01)

`PUNISHER_FIXED_VERTEX_CACHE=1`, framework patches `*-fixed-vertex-cache.patch` (77z) and
`*-vertex-cache-shared.patch` (78z). **Default on both platforms since gate fvc_ab_02**;
rollback `--no-vertex-cache`.
Part of the locked-60 work (docs/LOCKED_60.md).

## Why

- The decode thread (pushbuffer walk) is the frame-rate limit.
- Split stats (`RECOMP_PB_SPLIT_STATS=1`, Funeral Home, 2026-12-01) show the pre-recorded
  static blocks issuing about 5x as many draws as the ring. About 90% of those draws are
  *identical*: same attribute layout, same index list and same vertex bytes as an earlier
  draw. The game replays the same meshes with new matrices.
- Each fixed-function batch still did all of its content work again, on the decode thread:
  - de-duplicating indices;
  - fetching and converting up to 8 attributes per vertex;
  - finite checks;
  - expanding strips and fans into a triangle list.

## What it does

`try_fixed_backend` (nv2a_pb_exec.c) keys each batch on the primitive, the index count, the
16 attribute descriptors and the index list. A candidate entry is used only when all of these
are equal (memcmp):
- the attribute descriptors;
- the index list;
- the immediate weight attribute, when attribute 1 has no array;
- **every guest byte range the fetch reads**. Each attribute reader's range covers the
  lowest to the highest index; overlapping ranges are merged. They are compared against
  copies taken when the entry was built.

A hit skips de-duplication, fetch, the content checks and triangle expansion. The
matrix-dependent work still runs on every batch, in the same order with the same checks:
skinning or the plain position, the projection w, and the w/finite rejection.

Other details:
- The entry's own input array is passed to the renderer, which copies it. The worker's
  `w_fixed` does this, as the direct path does.
- An entry that misses on content 3 times in a row is a dynamic buffer. It rests for 64
  lookups instead of being copied on every draw.
- Budget: 256 MB (`PUNISHER_FIXED_VERTEX_CACHE_MB`). Over budget, the cache is cleared and
  counted as `flushes`. Funeral Home uses about 60-66 MB.
- Only for decode fast mode level 2 (the default) and non-inline batches.
- A report every 5 s: `[FIXED VERTEX CACHE] hits misses builds stale flushes verified bytes`.

**Verify mode:** `PUNISHER_FIXED_VERTEX_CACHE_VERIFY=1` runs the full path on every hit.
It stops (`decode fast-path mismatch`) on any difference in:
- the outcome (draw, reject, CPU route);
- the vertex count;
- the 144-byte inputs of every vertex;
- the triangle list.

## Results

Verify runs, Funeral Home:
- `fvv1` (old harness environment, no worker): 2.46M hits verified, 0 mismatches, 94% hit
  rate, 66 MB.
- `fvv3`, with the worker: 1.33M hits verified before the thread-dump diagnostic crashed
  (a dump bug, fixed: it read a garbage esp).
- `fvv42`, with the worker: 2.56M hits verified, 0 mismatches.

Gate `private/test_evidence/fvc_ab_01` (pre-declared, gate.json): **FAILED**.
Missions 1, 2, 4 and 8, 4 runs per arm in AB/BA order, render worker on:

| Mission | Ref mean | New mean | Mean ratio | p95 ratio |
|---|---|---|---|---|
| 1 Chop Shop | 12.78 ms | 12.86 ms | 1.007 | 0.980 |
| 2 Lucky's Bar | 13.49 ms | 13.04 ms | 0.967 | 0.964 |
| 4 Funeral Home | 15.26 ms | 14.33 ms | 0.939 | 0.913 |
| 8 Grand Nixon | 13.29 ms | 13.36 ms | 1.006 | 0.987 |

The median mean ratio is 0.986, above the declared 0.97 (no mission above 1.02, median p95
ratio 0.972; all 32 runs 900 frames, 0 faults). The gain is real where the static blocks
dominate: in Funeral Home and Lucky's Bar every new run is faster than every ref run. The Chop Shop and
Grand Nixon do not move, so the decode prep the cache removes is not their limit.

**Decision then:** not a default. The patch stayed in the build and the cache stays opt-in
(`PUNISHER_FIXED_VERTEX_CACHE=1`); with the variable unset, the code path is unchanged. Its
entries (proven-equal fetched vertices) are the base for the next step: keeping cached
geometry resident on the GPU, so a hit also skips the renderer's per-draw copy and upload.

Two early verify runs (fvv2, fvv41) never left the Funeral Home loading screen. This was **not
a game fault**: a stopped gate's `ab_levels.sh` had survived TaskStop and was running at the
same time, pressing keys and killing the game with `taskkill //IM`. With every process
killed, the clean verify run `fvv5` verified 2.60M hits with 0 mismatches and loaded
normally.

## Shared form and program vertex cache (patch 78z `vertex-cache-shared`)

A profile with the fixed cache on (Funeral Home, decode thread) showed what a hit still cost:
skinning 7.3%, `w_fixed` 5.4% (a 144-byte copy of every vertex for the render worker) and
the proof memcmp about 3.4%. The Chop Shop did not move with the fixed cache because its
programmable path costs as much as the fixed one (16.4% vs 15.5% inclusive; `w_program` 8.6%).

**Shared form.** A cache entry's inputs and triangle list now live in one reference-counted
block that is never written after it is built (`FvcShared`; `nv2a_fixed_retain` /
`nv2a_fixed_release`). On a fixed hit:
- the executor writes only the matrix-dependent values: position and w, 20 bytes a vertex;
- `w_fixed` copies those 20 bytes, keeps the entry's lanes and triangles by reference and
  holds a reference until the worker has drawn;
- the renderer assembles the lanes while packing (`queue_indexed_fixed`).

`PUNISHER_FIXED_SHARED=0` copies every lane again.

**Program vertex cache.** Programmable inputs are raw attributes with no per-draw
preparation, so a proven hit reuses the whole input array and triangle list. `w_program`
keeps them by reference. The proof is the same as the fixed cache's: the layout, the index
list, the immediate values the used lanes read, and memcmp of every guest byte range read
(for the raw 24-byte form, attributes 0-2). Other details:
- the program cache shares the memory budget;
- an entry is built on a key's second sighting, so one-off draws cost no copy;
- it has 16384 slots and reports every 5 s as `[PROGRAM VERTEX CACHE]`.

**Verify mode** (`PUNISHER_FIXED_VERTEX_CACHE_VERIFY=1`) runs the full path on every hit:
- the executor compares the shared form's lanes, position and w, and the program entries'
  inputs and triangles;
- the renderer assembles the shared form and compares it with the full path's inputs, and
  stops on any difference.

`fvv6` ran it in the four gate missions with 0 mismatches:

| Mission | Fixed hits verified | Program hits verified |
|---|---|---|
| Chop Shop | 2.59M | 1.21M |
| Lucky's Bar | 2.01M | 1.57M |
| Funeral Home | 2.52M | 0.65M |
| Grand Nixon | 1.83M | 2.00M |

Quick looks (2 pairs each):
- Funeral Home, shared form vs copy: 13.97 vs 14.23 ms (p95 17.35 vs 18.12).
- Chop Shop, cache vs launcher defaults: 11.99 vs 13.10 ms.

Gate `private/test_evidence/fvc_ab_02` (pre-declared, same criteria as fvc_ab_01): **PASSED**.
Every mission is faster, with all 32 runs 900 frames and 0 faults:

| Mission | Ref mean | New mean | Mean ratio | Ref p95 | New p95 | p95 ratio |
|---|---|---|---|---|---|---|
| 1 Chop Shop | 13.40 ms | 12.42 ms | 0.927 | 17.71 | 16.38 | 0.925 |
| 2 Lucky's Bar | 13.59 ms | 12.90 ms | 0.949 | 18.02 | 17.10 | 0.949 |
| 4 Funeral Home | 15.35 ms | 13.67 ms | 0.891 | 20.16 | 17.38 | 0.862 |
| 8 Grand Nixon | 14.03 ms | 13.00 ms | 0.927 | 18.90 | 17.55 | 0.929 |

The median mean ratio is 0.927 and the median p95 ratio 0.927. The other default
requirements:
- verify runs in all four missions: `fvv6`, 0 mismatches;
- light-shaft shots: cache-on and cache-off pairs differ no more than two shots from the same
  arm (an animated scene);
- Windows ctest: 107/107;
- launcher rollback `--no-vertex-cache` (parity test passes).
- Linux (fresh clone at a323643, patch applied fresh): a 200 s gameplay run in verify mode
  with 0 faults; 1.01M fixed and 0.40M program hits verified, scene correct.

Rollback: `--no-vertex-cache` (both launchers). `PUNISHER_FIXED_SHARED=0` keeps the cache but copies every lane.
