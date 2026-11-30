# Indexed programmable constants feasibility

Offline experiment; no production renderer/runtime changes. RenderDoc inspection
reuses historical `fixed_append_live_01/frame_capture.rdc` (experimental77dae4ef,
not current8a66). Twelve sampled48-byte input draws expose a consecutive four-draw
run3250/3286/3322/3358. A focused replay confirms matching vertex shader, pixel
resources/samplers, output merger/rasterizer/predication/stream-output state,
pixel constants, geometry constants and geometry shader. Only vertex constant
rows96–99 change. Matching resource IDs does not establish unchanged contents or
absence of guest-visible completion boundaries. This is applicability evidence,
not a whole-frame merge count or measured gain.

`main.cpp` reuses the captured477-draw stream-output workload. It owns decoded
vertices, index lists and full192-row constant records at submission, adds a
4-byte per-vertex record index, and batches up to4 or16 records of the same
program. All GPU outputs retain the existing abs1e-4+rel2e-5 comparison. Borrowed
constant mutation and deliberately wrong record indices are tested. Capacity and
program changes flush; original primitive order is retained in stream output.

Four alternating-order pairs per batch limit include decoding, ownership copies,
uploads, draw calls and completion. The predeclared useful-feasibility gate is
correctness plus lower total wall in every4-record pair.16-record results are
exploratory. This gate only justifies an actual-renderer boundary prototype.
Synthetic groups omit pixel state, texture mutations, guest barriers and native
coalescing, and cannot justify native integration. CPU time overlaps total wall;
neither is GPU execution duration. Explicit1MiB reference buffer follows the
qualified older fixture; the historical16MiB stream-output failure stays open.

```powershell
cmake -S tools/program_batch_probe -B build/program_batch_probe -G 'Visual Studio 17 2022' -A x64
cmake --build build/program_batch_probe --config RelWithDebInfo -j 4
$env:PUNISHER_GPU_SMALL_VERTEX_BUFFER='1'
build/program_batch_probe/RelWithDebInfo/program_batch_probe.exe private/test_evidence/owned_input_gpu_01/workload.bin private/test_evidence/owned_input_gpu_01/programs.bin
```

Run with unrelated `PUNISHER_`/`RECOMP_` settings cleared. Capture/program/constant
data and logs stay private. `inspect_capture.py` runs with the existing qrenderdoc
`--python` API and a private `PUNISHER_REPLAY_CONFIG`; it never replaces resources.

Result `private/test_evidence/program_batch_01`: feasibility gate passes. Four-state
groups produce122 GPU draws per477-input sequence; total time drops from28.915–31.119
ms to10.482–11.697 ms across all four pairs. Sixteen-state groups produce33 draws,
with exploratory totals5.492–7.551 ms versus29.216–30.536 ms. Both limits pass the
GPU output and mutation/negative controls. These synthetic totals deliberately
exclude real renderer boundaries, so they justify only the next copied-renderer
fixture. No native performance claim or integration. Initial C++17 build failed
on upstream `std::popcount`; C++20 build succeeds, with both logs retained.

## Actual renderer boundary fixture

`prepare_renderer.py` copies the current renderer and alias test. The opt-in
four-record path supports mask7, owns all constants/vertices/indices immediately,
and runs the original `draw(s,b,true)` validation on every submission. It retains
program, geometry-state, pixel/resource, capacity, readback and completion
boundaries. Exact consecutive equal constants reuse their last record, preserving
the old batching behavior rather than forcing extra capacity flushes.

```powershell
cmake -S tools/program_batch_probe/renderer -B build/program_batch_renderer -G 'Visual Studio 17 2022' -A x64
cmake --build build/program_batch_renderer --config RelWithDebInfo -j 1
ctest --test-dir build/program_batch_renderer -C RelWithDebInfo --output-on-failure
```

`program_batch_renderer_01`: initial5/5 pass18.82s; stronger program-change
checks3/3 pass11.38s; final equal-constant version5/5 pass27.08s. Final indexed
fixture records11 appends/11 flushes and zero failures; deliberately wrong state
index yields four pixel failures. Tests cover borrowed inputs/constants, invalid
indices/counts, physical/tiled texture mutation, native I/O, implicit CPU target
readback, four-state capacity, identical-constant coalescing, geometry/program
changes, completion tickets, targets/clears, and existing renderer/alias gates.
The initial parallel MSBuild stalled before compilation; its verified process
tree was terminated and the single-worker build succeeded.

## Initial native trial (historical)

`prepare_native.py` and the existing `tools/fixed_index_epoch/build_native.py`
prepare a separate executable and restore normal sources/exe/PDB/receipt in a
finally block. The private runner keeps the standard fixed-state capability
verifier, pointing only its renderer source read at the archived compiled
candidate; shader and patch verification remain unchanged. Explicit experiment
receipt and exact executable hash are required. Wrong renderer/missing patch
negative checks pass.

Initial candidate `b71ffcc2` (before equal-constant reuse) completes one120-frame
smoke, exit0/no faults/unchanged save fixture. Scene00002 and00003 reviewed live,
textured2276/008. That run overlapped offline fixture activity and is **not a
performance comparison**. Shutdown-only counters were not emitted by native
exit; the next recipe adds opt-in periodic counters for admission verification.
The revised equal-constant renderer has not yet been built/run natively.
No production integration. Next build the revised candidate, verify admission,
then run isolated same-executable control/candidate quiet comparisons without
concurrent builds or GPU tests. Both mean and p95 must improve in both orders.

## Revised native result

`program_batch_native_02`, executable `69864f21`: equal-constant reuse and optional
periodic admission logging are included. The120-frame diagnostic passes, scene
00003 is reviewed live2276/008, and cumulative counters confirm admission.
`compare_native.py` retains four600-frame same-executable quiet windows, no audit,
profiling, RenderDoc, concurrent GPU fixture or build activity:

| Order | Control mean/p95 ms | Candidate mean/p95 ms | Mean/p95 reduction |
|---|---|---|---|
| Control then candidate |30.5256 /36.5429 |30.2084 /36.4001 |1.04% /0.39% |
| Candidate then control |32.2469 /39.4936 |30.2896 /37.1561 |6.07% /5.92% |

All runs exit cleanly, preserve the save fixture and show intact reviewed scenes.
Both-order gate passes; effect magnitude varies and does not prove a fixed FPS
gain, sustained gameplay, or60FPS. The next step is production qualification,
including receipt-qualified defaults/reference override, full regressions and
active-input smoke. Current normal8a66 remains unchanged. The builder's optional
`normal_backup` reuses the existing exact three-file rollback after hash checks,
with the resolved backup directory restricted to private/test_evidence.

## Production qualification

2026-11-19: Integrated measured four-record programmable batching in native3cfd26d7 (56 framework patches unchanged). Renderer bytes match measured69864f21 candidate; rebuilt executable differs, no binary-identity claim. Receipt-qualified normal default with --unbatched-programs reference; benchmark --indexed-programs explicit. Full95/95 native tests179.36s with option enabled, actual integrated-source5/5 fixture19.21s, launcher15/harness17 and three launcher configurations pass.900-frame active smoke delivers24 inputs, exit0/no faults/unchanged save fixture; scenes00003/00008 reviewed live textured2276/008. Mean32.9183ms(30.378FPS),p9541.5967ms is qualification only, not matched speedup or steady30/60FPS. Acceptance performance basis remains prior same-source quiet AB/BA1.04/6.07% mean and0.39/5.92%p95 gains. Original six unfinished hashes and8a66 rollback preserved. Evidence program_batch_integration_01/qualification.json. Next address broader submission/ownership costs, not another batch-limit sweep; campaign and60FPS remain open.
