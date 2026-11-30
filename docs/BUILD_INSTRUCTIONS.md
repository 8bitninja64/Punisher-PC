# Reproduction on Windows

## One command from the ISO

```powershell
python scripts/setup_from_iso.py --iso 'PATH\Punisher, The (USA).iso'
python scripts/play_native.py
```

`setup_from_iso.py` checks the host tools, reads `default.xbe` straight from the ISO and refuses any other disc, clones only the three pinned build dependencies, extracts and byte-verifies the disc, applies the patch stack, generates the recompiled C, builds and records `punisher_probe`, and builds the uncensor overlay. It also builds the GP-JIT audio DLL and stages SDL2 for controllers: the dsp56300 0.1.3 release and the official SDL2 2.32.10 are downloaded and hash-checked by `scripts/fetch_pinned.py` (copies under `--tools DIR` are used first). The JIT DLL needs MSYS2's mingw64 gcc (`--tools DIR/msys64` or `C:\msys64`); without it setup prints the install command and the game plays with `--gp-dsp`. Linux needs no tools folder at all. Every step skips work whose verified result already exists, and the run writes `private/setup_receipt.json`.

## Game inputs: the Xbox ISO only

The only game file a build or a player needs is the user's own `Punisher, The (USA).iso` (XBE SHA-256 890b2343…). The PC installation, the gore patch zip, xemu captures and the developer checkpoint fixture are research or test aids, never inputs.
- **Uncensor overlay:** `python tools/uncensor_candidate/make_overlay.py --out private/uncensor_assets/overlay` reads `data/tables.vpp` straight from the ISO, applies the audited blood recipe and checks pinned hashes (`e6ed4a06…`). `tests/test_overlay_iso_only.py` audits every file opened and passes with the ISO as the only input.
- **First launch:** `scripts/play_native.py` starts an empty profile when the fixture is absent (or with `--fresh`). A 150 s boot from an empty save directory built its own cache copies and profile files and reached the title screen and attract gameplay with no fault lines (evidence `private/test_evidence/uncensor_gore_tables_01/fresh_boot`).
- **Other dependencies:** the remaining inputs are pinned open-source dependencies (dependencies.json; the dsp56300 0.1.3 release for the GP-JIT audio DLL), not game data.


For the already-built local checkpoint, `python scripts/play_native.py --check`
validates the XBE, executable receipt and immutable checkpoint fixture without
launching or creating play saves. `python scripts/play_native.py` uses the measured
D3D11/resident/compact/deferred/protection settings, enables keyboard fallback and starts
an interactive session without scripted inputs or a watchdog. It seeds
`private/play/saves` once from the verified fixture, preserves later progress,
prevents concurrent launchers from sharing those saves, and records logs under
`private/play/logs`. `--scale 2` enlarges the window; the measured profile uses 1.
Launcher preflight and keyboard profile/load/fire/pause/close checks pass. The
underlying native build has the bounded gameplay evidence in PROGRESS.md.

Normal play now defaults to the receipt-verified GP-JIT backend, matching the
actual original-audio mode used by the accepted engine benchmarks. Stage the
already-built backend once (no download or native rebuild):

```powershell
python scripts/stage_gp_backend.py private/test_evidence/gp_jit_dll_01/punisher_gp_jit.dll
python scripts/play_native.py --check
python scripts/play_native.py
```

Staging copies the DLL and unchanged receipt to `build/native/audio`, verifies
both, and refuses to overwrite a different installation. On a fresh checkout,
use `scripts/build_gp_jit.py --name UNIQUE_BUILD` with the documented pinned local
sources/package, then stage its output. A missing/damaged default fails before
save seeding or launch. `--gp-jit PATH` selects an explicit verified backend;
`--gp-dsp` selects the slower C interpreter; `--legacy-audio` explicitly selects
the older bypass for diagnostics. No silent fallback. Inherited instrumentation,
scripted input and HRTF overrides are still removed; scalar HRTF remains default.
Full gameplay audio fidelity and the historical startup-underrun question remain
open. See AUDIO_GP_RUNTIME.md for validation, limitations and licensing.

Compact resident input transport is now selected by the play launcher after a
same-executable 600-interval comparison improves 26.73 -> 29.41 fps. The benchmark
keeps full inputs as its reference; add `--compact-inputs` for the candidate.
See COMPACT_VERTEX_HANDOFF.md for exactness checks, measured CPU cost and limits.

Run from the project root in PowerShell. See dependencies.json for exact clones/commits; checkout those before running. All game-derived output stays ignored. Python requires Capstone 5.0.7. Do not stage external/ or private/.

The native build now also requires the pinned `external/xemu-reference` checkout
with `hw/xbox/mcpx/apu/dsp` present. See `tools/xemu_dsp_probe/README.md` for sparse
checkout commands and `docs/AUDIO_GP_RUNTIME.md` for its GPL provenance. CMake
checks the pin and rejects modified donor DSP sources. Actual GP execution is
opt-in; the normal launcher keeps the established audio mode.

After a successful native build, record its actual inputs before launching:

```powershell
python scripts/record_native_build.py --build-log private/test_evidence/YOUR_BUILD.log --runtime-change 'Describe the completed change'
```

```powershell
Push-Location external/xboxrecomp
python -m tools.xiso unpack '../../Punisher, The (USA).iso' -o ../../private/extracted
Pop-Location
python scripts/verify_extraction.py
python scripts/apply_framework_patches.py
python scripts/prepare_shader_sdk.py
python scripts/analyze_xboxrecomp.py --generate
python scripts/prepare_native_probe.py
cmake -S . -B build/native -G 'Visual Studio 17 2022' -A x64
cmake --build build/native --config RelWithDebInfo --parallel 2 -- /nr:false
python scripts/run_native_probe.py
python -m unittest discover -s tests -v
python scripts/test_translator_flags.py
ctest --test-dir build/native -C RelWithDebInfo --output-on-failure
```

Extraction command is for a fresh private/extracted directory: do not overwrite intentional local work. Native startup, menus and bounded Crackhouse gameplay are verified; full mission/campaign acceptance remains open. Read the log and inspect the actual scene, not just the OS exit code. Probe runs are bounded and write private saves/evidence. Strict diagnostics stop on unknown calls and unsupported instructions; the upstream kernel still has incomplete implementations.

Alternative tools:

```powershell
cmake -S tools/xbe_sdk_probe -B build/sdk_clang -G 'Visual Studio 17 2022' -A x64 -T ClangCL
cmake --build build/sdk_clang --config Release --parallel 2 -- /nr:false
New-Item -ItemType Directory -Force private/analysis/xbe_sdk
build/sdk_clang/Release/xbe_symbols.exe private/extracted/default.xbe external/XboxXBERecomp/xdk --library Punisher.dll --out private/analysis/xbe_sdk/game.toml
python scripts/probe_xbe_sdk.py
python scripts/compile_sdk_probe.py
```

CMake fetches upstream Zydis v4.1.1 and toml++ v3.4.0 on first configure. The script compiles raw game partitions only, not a functional alternative runtime. Scanner-produced game.toml has unresolved ABI placeholders and cannot be used for gameplay. Initial local comparison also used build/sdk_probe (MSVC); its recompiler failed on GNU attributes, then ClangCL succeeded.

Archive/uncensor inspection, once only per new output directory:

```powershell
python tools/vpp_inspect.py private/extracted/data/tables.vpp --out private/analysis/tables
python scripts/find_uncensor_leads.py
```

No Linux build has been attempted. No commercial binary is downloaded by these steps.

The native renderer now links the pinned XboxXBERecomp MIT shader generator for an
optional resident-vertex experiment. Before configuring/building the native target,
apply both reviewed patch stacks:

```powershell
python scripts/apply_framework_patches.py
python scripts/prepare_shader_sdk.py
```

The second script checks the SDK commit and applies the MSVC 64x64 multiplication
portability patch. Its license is retained in `third_party/XboxXBERecomp-LICENSE`.
`PUNISHER_RESIDENT_PROGRAMS=1` enables the experimental path; it is off by default.
Use `python scripts/benchmark_checkpoint.py --name NEW_NAME --resident` for a bounded,
isolated-save comparison. Read `docs/GRAPHICS_BENCHMARK.md` for coverage and limitations.

The host now enables DMA GPU execution, guest-created kernel events and paced vblank. Capture presented frames in a bounded run:

```powershell
$env:RECOMP_FB_DUMP='private/test_evidence/capture'
$env:RECOMP_FB_DUMP_FLIPS='1'
python scripts/run_native_probe.py --name capture --watchdog 15 --seconds 20
```

Frame files are private BMP images; legal splash, Apartment menu, profile reload and Crackhouse briefing are verified; gameplay remains a separate gate. Discovery incorporates config/observed_functions.json.

The probe now enables APU and USB/OHCI initialization too. A live test controller accepts lines such as `start:400`, `a:400`, `left:250` appended to the path in RECOMP_PAD_LIVE. Set that environment variable before launch. The runtime reads these as pad reports through the original USB driver; no menu functions are replaced. Use a longer bounded run for profile/menu exploration, e.g. `--watchdog 180 --seconds 190`. PUNISHER_SAMPLE=1 adds optional all-thread native stack samples.

To reproduce first-level loading with the existing private PUNISHER profile, set RECOMP_PAD_SCRIPT to `40000:start:500,48000:a:500,55000:a:500,65000:a:500,80000:a:500,95000:a:500,120000:a:500`, then run with `--watchdog 180 --seconds 190`. Timings are milliseconds from the first USB pad report, and can require adjustment on different machines. The recorded-buffer D3D stall is fixed; PUNISHER_SAMPLE=1 samples any later wait. The GPU queue now reports `[PB YIELD]` when a bounded scan preserves pending work for the next poll; `[PB STOP]` denotes malformed-command limits.

For private vertex diagnosis, set RECOMP_FRAME_TRACE to a trigger-file path and RECOMP_VSH_SNAPSHOT to an output prefix. Creating the trigger captures a frame and up to 192 vertex snapshots. `build/native/RelWithDebInfo/replay_vsh.exe <snapshot.bin>` replays one. RECOMP_VSH_DECODED=0 selects the field interpreter for comparison. Snapshot files contain game data and must stay under private/.
