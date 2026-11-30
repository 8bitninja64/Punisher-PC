# Persistent shader bytecode cache (PUNISHER_SHADER_CACHE) — 2026-11-27

## Finding

The renderer compiles its HLSL with `D3DCompile` while it holds the renderer lock.
`PUNISHER_LOCK_AUDIT=1` (a diagnostic that logs lock holds of 50 ms or more, with
the callback that took the lock) found these holds in every run (la_probe_1..4):
- first clear: about 4.5-5 s (main vertex and pixel shaders);
- first fixed-function draw: about 3.4 s;
- two vertex programs first seen at the level load: about 0.2 s each.

While the lock is held, nothing else can use the renderer, including the release
publisher. The publisher diagnostics (`publisher_max_gpu_ms`,
`publisher_max_lock_ms` in `[D3D11 ASYNC DIAG]`) show:
- the GPU finished within 16 ms;
- the publisher then waited 250-282 ms for the lock whenever a release was pending
  during one of those compiles (rd_probe_2/3).

That is the intermittent load-time release delay. It failed the decode_hot_paths_01
active gate, and it is also about 8-9 s of extra startup plus a hitch the first time
each vertex program appears.

## Change

`src/renderer/shader_cache.h`, used at all four compile sites:
- The key is a SHA-256 over:
  - a format tag;
  - the loaded d3dcompiler_47.dll (path, size, write time);
  - entry point, profile, flags, macros and source.
- Files are `<key>.dxbc`, holding the bytecode followed by its SHA-256. A file
  whose digest does not match is rejected and recompiled.
- Writes go to a temporary file first and are then renamed into place.
- `PUNISHER_SHADER_CACHE_VERIFY=1` always compiles and stops (exit 92) if the cached
  bytes differ.
- Unset, every start compiles (the reference).

Launcher: `profile/shader_cache` inside the play profile, gated by the
`shader_cache_capability` receipt check; `--no-shader-cache` is the rollback.
Benchmark `--normal-engine` uses private/test_evidence/bench_shader_cache;
`--no-shader-cache` is the reference.

## Evidence (private/test_evidence/shader_cache_01)

- Cold, warm and verify runs (sc_cold, sc_warm, sc_verify):
  - cold: 8 misses written, 6.9 s compile time;
  - warm: 8 hits, 0 ms compile time; the 3.4 s and 0.2 s lock holds are gone;
  - verify: all 8 compiled shaders are byte-identical to the cache.
- A 1.6 s first-clear hold remains with the cache warm. That is driver work on
  shader creation, not HLSL compilation.
- ctest 107/107; launcher tests 28/28 (2 new); benchmark tests 21/21.
- f1_menu_check, runtime_check_default and widescreen_check pass through the
  launcher with the cache on. The f1 run filled the play profile's cache, and the
  next launch got 4 hits.
- Pre-declared release-delay gate (decode_hot_paths_02/gate.json,
  shader_cache_gate): see the result below.
  **PASS:**
  - all six active runs, in both arms, had max_delay_ms=16;
  - every run reported 8 hits and 0 misses.

  The intermittent 250-282 ms delay (two of six runs before, and 2 of 5 in
  rd_probe) did not appear. The cache is now the launcher default.

## Rejected: parallel startup compiles (2026-11-30)

Idea: compile vs_main, ps_main, resident_geometry and the fixed-function shader at once,
on their own threads, when the cache is cold. Gate declared first
(private/test_evidence/parallel_shaders_01/gate.json): six cold runs, A B B A A B,
`tools/cold_start/cold_start.py`.
- The declared metric (time to the fixed program) never occurred: in 40 s from a cold
  start the title draws nothing fixed-function before gameplay.
- On the startup marker the median went from 6.3 s to 5.1 s (ratio 0.81), which also misses
  the declared 20%.
- It saves about 1.2 s once per install, because warm starts compile nothing.

FAILED, so reverted; the diff is kept as parallel_shaders.diff. Kept: two log markers,
`[SHADER CACHE] startup shaders ready` and `[D3D11 FIXED] program ready`, plus the
cold-start tool.
