# PC renderer reference — 2026-11-17

The supplied PC installation is a useful binary reference, not a source-code
checkout. It remains unmodified and was not launched. No PC game code or assets
are copied into the Xbox port. All disassembly/decompilation stays under ignored
`private/analysis/pc_renderer_reference/`.

## Identified components

`pun.exe` is the PE32 game executable, SHA-256
`de995c66c7388532942264aa2d9455ac5d10e254d0713aeacd3ea0690098878a`.
It imports Direct3DCreate8 through IAT `005F5294`, with jump thunk `005A3150`.
The separate `punisher.exe` is not the D3D renderer. The folder has no discovered
C/C++ source, symbols or map files. `tools/inspect_pc_reference.py` inventories
the five relevant binaries, imports, identifying strings and IAT candidates.
The inventory recognizes both direct calls and jump thunks; byte patterns alone
are not treated as verified code references.

Installed `d3d8.dll` identifies the d3d8-wrapper project in its embedded PDB path;
its INI sets FPSLimit=60. `dinput8.dll` identifies Ultimate ASI Loader, and
`scripts/ThePunisher.WidescreenFix.asi` identifies WidescreenFixesPack. These are
third-party modifications, so PC behavior must not automatically be attributed
to the original release. SHA-256 checks after analysis confirm all five binaries
are unchanged (`integrity.json`).

Public source comparison: [d3d8-wrapper device forwarding](https://github.com/ThirteenAG/d3d8-wrapper/blob/c2509f26d22c0813bb6eced277defe67628acd90/source/IDirect3DDevice8.cpp)
and [frame/window control](https://github.com/ThirteenAG/d3d8-wrapper/blob/c2509f26d22c0813bb6eced277defe67628acd90/source/dllmain.cpp)
show a D3D8 proxy forwarding resource/draw operations, not a replacement game
renderer. This is project-family identification, not an exact installed-build
match. The current [Punisher FusionFix initialization](https://github.com/ThirteenAG/WidescreenFixesPack/blob/71466f237ffdd2b55c944aad25ca8e09f62af37c/source/ThePunisher.FusionFix/Misc.ixx)
covers frame limit, resolution, HUD, camera and other patches; it is newer than
the installed WidescreenFix and is not assumed binary-equivalent.

## Verified renderer evidence

Ghidra 12.1.4 completed analysis in 122 seconds. The initial resource analyzer
reported an invalid embedded PNG; executable analysis and exports succeeded.
`ExportPcRendererEvidence.java` checks the executable SHA-256 before using its
seed addresses. Debug labels locate render passes; references to the verified
device global `00913C48` locate candidate COM calls. Slot offsets and argument
pushes were checked against the public
[D3D8 interfaces](https://github.com/ThirteenAG/d3d8-wrapper/blob/c2509f26d22c0813bb6eced277defe67628acd90/source/dxsdk/d3d8.h)
and [constants](https://github.com/ThirteenAG/d3d8-wrapper/blob/c2509f26d22c0813bb6eced277defe67628acd90/source/dxsdk/d3d8types.h).
Unreliable inferred decompiler parameters were checked in assembly.

| PC address | Observed behavior | Implication for the Xbox port |
|---|---|---|
| `00511C80` | Creates the D3D8 device with hardware vertex-processing flag `0x40`; obtains back/depth buffers | Confirms GPU vertex processing is the intended PC path; does not establish Xbox shader equivalence |
| `0049F940`, `0050F400`, `0052FDF0` | Construct managed vertex/index buffers from mesh/resource data; INDEX16 format `101` | Persistent host geometry is worth testing instead of uploading unchanged batches repeatedly |
| `0051ADC0` | Sorted-strip submission binds existing vertex/index buffers, then issues DrawIndexedPrimitive | Separate mesh lifetime from per-draw state/constants |
| `00519940` | Creates 288,000-byte and 36,000-byte dynamic/write-only vertex buffers (`0x208`, default pool) | Dynamic geometry has a separate allocation policy |
| `00519AA0` | Selects 32/36-byte layouts, appends with NOOVERWRITE `0x1000`, resets offsets on wrap | Compact formats and append regions are real PC techniques; our earlier ring experiment alone gave no benefit |
| `0051D210`, `0051D100`, `0051D180` | Two 240,000-byte dynamic buffers, 24-byte vertices, buffer rotation, append/Unlock/DrawPrimitive | Multiple dynamic streams exist; the observed zero-offset lock uses flags zero, not DISCARD |
| `00519670` | Suppresses redundant texture bindings using per-stage handles | State identity is separate from content validity; cannot justify skipping Xbox alias mutation checks |

Render labels also identify shadows, opaque/alpha objects, decals, sorted/alpha
strips and two HUD phases. These establish useful comparison points, not proof
that PC/Xbox render order or shaders are interchangeable. No game behavior,
interrogation, censorship or gameplay patch is inferred from these observations.

## Applied experiment

`PUNISHER_GEOMETRY_CACHE` adds a bounded cache of immutable D3D11 vertex/index
buffers for already-owned resident submissions. A sampled key only locates a
candidate. Every vertex and index byte, sizes and stride must match. First
sightings retain dynamic upload; the second identical sighting admits a buffer.
The initial cache retained at most 256 entries and 32 MiB of snapshots, with up to 32 MiB
of associated buffers; the driver may retain evicted in-flight resources until
completion. Changed data, failed allocation and oversized entries fall back to
the existing upload path. Constants, textures, state and completion retain their
existing behavior. This is project-authored code, not a transplanted PC routine.

Targeted resident GPU regressions pass 7/7, including unsampled vertex/index
mutations, caller mutation, queued eviction, packed layouts, clipping and depth.
`pc_geometry_cache_probe_01` runs both orders on the existing 512-draw resident
workload: 14.1977 -> 11.4412 ms and 15.4651 -> 11.57665 ms. All 16,384 output
bytes match. Candidate has 7,167 hits/one miss, one 101,376-byte immutable upload,
112,128 dynamic upload bytes instead of 726,673,920, and 726,561,792 exact
comparison bytes. This deliberately repetitive workload establishes a synthetic
benefit; game hit rate and performance still require the bounded checkpoint gate.

## Reproduction

Run from the repository root:

```powershell
python tools/inspect_pc_reference.py
```

The ignored Ghidra project is `private/analysis/pc_renderer_reference/PCReference`.
Import `The Punisher/pun.exe` with `analyzeHeadless.bat -analysisTimeoutPerFile 180
-max-cpu 1`, then run `ExportPcRendererEvidence.java` with a fresh private output
directory. Later exports use `-process pun.exe -noanalysis -readOnly`. The private
`buffer_seeds.csv`, `lock_seeds.csv` and `dynamic_seeds.csv` feed the existing
`ExportAbiEvidence.java`. Logs preserve actual commands/results. Never export
commercial decompilation to tracked paths.

```powershell
python scripts/benchmark_submission.py --name NEW_NAME --compare geometry-cache --rounds 2
```

Full native suite passes 38/38 in 74.64 s; benchmark Python checks pass 4/4.
`pc_geometry_cache_profile_01` completes 180 intervals, exit 0, unchanged fixture
and no strict faults. Fresh `scene00019.bmp` was viewed: expected paused
Crackhouse, score 2276/ammo 008. Diagnostic 19.574 fps does not establish a game
gain; do not promote the option or spend a quiet pair on this implementation.
The final sampled cumulative counters show 139,376 hits, 155,135 misses, 127,558
sample-key collisions, 27,383 evictions and 1,538,186,744 bytes of immutable buffer
creation. A collision here means different exact bytes shared the sampled key,
not a correctness failure. The 16-byte sampling windows may miss live attributes
in a 256-byte vertex. Check that hypothesis offline before any further game run.

## Submission trace and bounded revision

Added a diagnostic-only 4,096-submission CSV of sizes, legacy/wider candidate keys
and separate SHA-256 input/index signatures. Trigger it at the existing scene
capture with `benchmark_checkpoint.py --capture-geometry --protection-leases`.
It saves no vertex/index payload and never uses hashes to validate live contents.
The Windows [BCryptHash API](https://learn.microsoft.com/en-us/windows/win32/api/bcrypt/nf-bcrypt-bcrypthash)
is used only while capture is active. The synthetic trace independently matches
Python-generated input/index hashes for all 4,096 rows. Four Python policy tests
cover collisions, admission and byte/entry pressure; benchmark checks pass 4/4.

`pc_geometry_trace_01` completes cleanly with 180 intervals, unchanged fixture,
no faults and all 4,096 records. Fresh scene00009 was viewed: expected paused
Crackhouse. Its 21.189 fps is a diagnostic measurement, not a timing baseline.
Run `analyze_geometry_trace.py --corpus pc_geometry_trace_01 --name NEW_NAME` to
replay 27 key/capacity combinations without another game launch. Hash identities
are an offline estimate, not a live equality guarantee or FPS prediction.

The trace contains 877 distinct geometry signatures/111,890,672 bytes. Original
32-MiB/256-entry policy models 247,661,712 upload bytes; wider first/middle/last
vertex sampling with 64 MiB/512 entries models 174,169,792 (-29.67%). Widening
alone at 32 MiB barely changes traffic, so capacity also matters. A private
two-tier exploration did not beat the simpler policy at comparable memory.

Implemented that bounded revision, preserving full byte comparisons. Both entry
and byte-pressure GPU eviction tests pass; full native suite 38/38 in 74.87 s.
`pc_geometry_revision_probe_01` remains pixel-identical in both orders, 14.5445 ->
11.4899 and 14.6984 -> 11.9493 ms. However, `pc_geometry_revision_profile_01`
still measures only 19.372 fps: 180 intervals, exit 0, unchanged fixture, no faults,
fresh expected scene00019 viewed. Cumulative collisions fall substantially, but
immutable buffer creation still reaches ~1.50 GB over the run. No game speedup
is established. Close this optimization experiment, retain it disabled and do
not spend a quiet pair or more capacity-tuning boots on it.

The remaining readback sample is ~19.2 ms Map +32.4 ms transfer across 98 maps
(about 0.53 ms per presented frame). Direct GPU presentation therefore has a
small measured ceiling here and is not the next rewrite. Split the much larger
flush/submission CPU scope into state, constants, input upload and draw stages.
