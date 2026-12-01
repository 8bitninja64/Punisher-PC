# Fixed vertex cache (2026-12-01)

`PUNISHER_FIXED_VERTEX_CACHE=1`, framework patch `*-fixed-vertex-cache.patch` (77z).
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

**Decision:** not a default. The patch stays in the build and the cache stays opt-in
(`PUNISHER_FIXED_VERTEX_CACHE=1`); with the variable unset, the code path is unchanged. Its
entries (proven-equal fetched vertices) are the base for the next step: keeping cached
geometry resident on the GPU, so a hit also skips the renderer's per-draw copy and upload.

Two early verify runs (fvv2, fvv41) never left the Funeral Home loading screen. This was **not
a game fault**: a stopped gate's `ab_levels.sh` had survived TaskStop and was running at the
same time, pressing keys and killing the game with `taskkill //IM`. With every process
killed, the clean verify run `fvv5` verified 2.60M hits with 0 mismatches and loaded
normally.

Opt-in only: set `PUNISHER_FIXED_VERTEX_CACHE=1` in the environment. The launchers do not set it.
