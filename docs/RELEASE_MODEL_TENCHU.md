# Release and build model, following Tenchu Z (plan, 2026-11-30)

User request (2026-11-30): "examine how Tenchu Z does its builds and replicate as much as
possible". Standing rule: both builds as easy as possible to recompile.

## How Tenchu Z does it (TenchuZ_Recomp, read at 4b9f443)

| Piece | Tenchu Z | Punisher today |
|---|---|---|
| What players download | `TenchuZ-windows-x64.zip` (about 4 MB) / `TenchuZ-linux-x64.tar.xz`: runtime only, no game code or data | nothing: players clone and run `setup_from_iso.py` |
| Player prerequisites | none on Windows (embedded Python and Zig are bundled); Linux: `python3` only (Zig bundled), glibc 2.35+, Vulkan 1.3 | Git, CMake, Python 3.12 + capstone, Visual Studio 2022 (Windows); compilers and dev packages (Linux) |
| Game code | a separate module, `tenchu_game.dll` / `.so`, translated from the player's disc on first start; the executable contains none (`runtime/guest/module_abi.h`, modeled on Blitz 2003) | linked statically into `punisher_probe.exe` / `punisher_linux` |
| First start | the runtime asks for the ISO (file chooser), confirms, runs `tools/make_module.ps1` / `.sh`: translate (`recompile.py`) and compile (`compile_module.py`, bundled Zig), with progress and a `build.log` | n/a |
| Disc | read in place, path remembered in `TenchuZ.ini` | extracted to `private/extracted` |
| User data | `%APPDATA%\TenchuZRecomp`, `~/.local/share/TenchuZRecomp`; portable mode with `portable.txt` | `private/play` in the checkout |
| Developer build | one command: `tools/build.ps1 -Iso ...`, `tools/build_linux.sh ...`; `-SkipRecomp` builds the runtime without a disc | `setup_from_iso.py` (one command) |
| Linux dependencies | `tools/install_linux_deps.sh` (Ubuntu), `setup_linux_deps.sh` builds pinned vkd3d/SDL3/DXVK/FFmpeg | `setup_dxvk_deps.sh` + install hints (done) |
| Release packaging | `tools/package.ps1 -Zip`, `tools/package_linux.sh`: refuse anything derived from the game; Linux built in an Ubuntu 22.04 container (`build_linux_release.sh`) for glibc 2.35, with a trimmed Zig | none |
| CI | GitHub Actions: build runtime without a disc, package, regression checks, standalone setup check; tags publish releases | none (and no remote: publishing needs the user's explicit OK) |
| Updates | F1 > Update: checks GitHub, verifies SHA-256, installs, recompiles the module if needed | none |

## Why it fits here

Measured on the Linux objects (2026-11-30), the boundary between generated code and runtime is
small:
- **Generated code needs 84 symbols from outside.** These are:
  - the CPU register globals (`g_eax` ... `g_xmm7`, x87 and MMX state, `g_xbox_mem_offset`);
  - about 12 runtime functions: `recomp_lookup_kernel`, `recomp_lookup_manual`,
    `recomp_unimpl`, `recomp_guest_longjmp`, `recomp_setjmp_slot`, `recomp_debug_service`,
    the indirect-call logs, and `xbox_PortIn/Out`, `Cpuid`, `ReadTimeStampCounter`,
    `CpuSetInterruptFlag`;
  - 10 hand-written overrides and entry hooks (`sub_002921A6`, `sub_00194970_enter`, ...);
  - libm.
- **The runtime needs 11 symbols from generated code:** `recomp_dispatch_init`, `recomp_lookup`,
  `xbe_entry_point`, and a few generated bodies that hooks call (`sub_*_gen`, `sub_00321950`,
  `sub_000B8D70`).
- **The generated code is portable C.** gcc already builds it on Linux, so Zig (clang) can
  compile it on both platforms.

The hard part is the registers. They are thread-local globals (`RECOMP_TLS`), and 21 runtime
files use them. In a DLL they have to live in the module, which is fastest for game code. The
runtime then reaches them through a per-thread pointer that the module hands out. This needs a
framework patch to the recomp_types template and to the runtime headers.

## Phases

A. **Game module.** Build the generated code (and the generated dispatch) as
   `punisher_game.dll` / `.so` with a small versioned ABI (`src/module_abi.h`):
   - the runtime passes a table of the functions above;
   - the module returns dispatch, lookup, entry and the wrapped bodies;
   - the registers move into one module-owned thread-local block.

   Both platforms, same ABI. Gate (pre-declared, as usual): bit-identical behaviour (decode
   verify, a mission run with 0 faults, ctest) and an AB/BA frame-time check against the
   static build. The static build stays as the rollback until it passes.
B. **First-start pipeline.** The runtime finds no module, asks for the ISO (Windows file
   dialog; Linux zenity/kdialog or the path as an argument), and runs `tools/make_module`:
   - reads `default.xbe` from the ISO in place;
   - runs the pinned generator with the project's patches and capstone;
   - compiles with the bundled Zig, with progress and a log.

   Disc data is read from the ISO in place where the kernel allows; extraction otherwise.
C. **Packaging.**
   - `tools/package.ps1` / `package_linux.sh`: runtime, GP-JIT, SDL2, overlay recipe
     (built from the disc on first start), licenses, embedded Python with capstone (Windows),
     trimmed Zig.
   - The scripts refuse any game-derived file. Linux is built in an Ubuntu 22.04 container.
   - User data goes in `%APPDATA%` / XDG, with portable mode.
D. **CI workflow file** (written, not pushed: there is no remote, and publishing needs the
   user's OK), version stamping, and later the F1 > Update.

Each phase is committed only when verified on both platforms.

## Progress

**Phase D, CI, 2026-11-30: green on GitHub.** `.github/workflows/build.yml`, after Tenchu Z's.
- **Windows (windows-2022, about 10 min):**
  - `scripts/build_runtime.py` builds the disc-free runtime: pinned dependencies, patch
    stacks, the host in `--runtime-only` mode, the module-mode runtime and its receipt, SDL2,
    and GP-JIT with the runner's MSYS2 gcc;
  - then ctest runs serially, then the launcher tests, then `package_release.py`.
- **Linux (ubuntu-24.04, about 17 min uncached):** `build_runtime.py --sources-only`, the
  Ubuntu 22.04 container build (the SDL2, vkd3d and DXVK builds are cached), then
  `package_release_linux.py`.
- **Releases:** a `v*` tag publishes both packages as a GitHub release. `PUNISHER_VERSION`
  (the tag, else `dev`) is stamped into each package's PACKAGED.json.
- **First run:** the job was green, but 2 of 107 tests had failed unnoticed, because a
  multi-line pwsh step only fails on its last command. The failures were irq_progress
  (50 ms latency bounds) and alias_cpu_access (30 s timeout), under `-j 4` beside the
  software-rendered renderer tests. Now every command's exit code is checked and ctest runs
  serially. Second run: 107/107, 45 launcher tests OK, both packages built.
- **Disc-free builds:** the Windows CMake also builds the runtime alone when there is no
  generated code. `prepare_native_probe.py --runtime-only` needs no XBE: the module carries
  the XBE's hash, and the runtime checks it. A fresh clone with no disc and no tools passed
  all 107 tests locally.

**Phase C, release packages, 2026-11-30: built and tested on both platforms.** The packages
hold no game code or data; the first start builds the game from the player's disc.

- **Windows:** `scripts/package_release.py` makes `dist/Punisher-windows-x64.zip` (149 MB).
  - Contents:
    - HEAD's project files (`git archive`);
    - the patched generator;
    - `punisher_probe.exe` with its receipt and symbols, SDL2 and the GP-JIT DLL;
    - Python 3.12.10 embeddable with capstone 5.0.7, whose `._pth` is removed so that
      script folders resolve;
    - Zig 0.17.0 and `Punisher.cmd`.
  - Test (`private/test_evidence/package_01`): unzipped to a fresh folder,
    `Punisher.cmd --iso` with the bundled Python only. It extracted and verified the disc,
    translated it, compiled with Zig and built the overlay in 642 s. Then it started the game:
    module loaded, colour on, GP-JIT, D3D11 on the GPU, SDL controllers, overlay; 0 faults.
- **Linux:** `platform/linux/tools/build_linux_release.sh` builds the runtime in an Ubuntu
  22.04 container (podman), from HEAD plus the pinned `external/` trees, so no `private/`
  data is involved. It builds SDL2 2.32.10, vkd3d-shader and DXVK from pinned sources, then
  the runtime (RUNPATH `$ORIGIN/lib`) and the GP-JIT `.so`.
  `scripts/package_release_linux.py` makes `dist/Punisher-linux-x64.tar.xz` (77 MB). It
  includes the container's libraries only: DXVK, vkd3d-shader, SDL2, libepoxy and libcrypto.
  The runtime needs glibc 2.35, and the script enforces that ceiling.
  - Test: unpacked to a fresh folder, `Punisher.sh --iso` with the system python3. The full
    build took 484 s, then the game ran on the bundled DXVK (llvmpipe in WSL) with GP-JIT,
    colour and the overlay; 0 faults.
  - Oldest supported Python: in a bare `ubuntu:22.04` container with only `python3`
    (3.10.12) installed, the package's first-start build ran end to end in 571 s.
- **Guards:**
  - both package scripts refuse disc images, XBEs (by name and by the XBEH header), game
    archives, generated code, `private/` and any game module;
  - the generator's conformance fixtures (test XBEs) are left out.
- **Not done:**
  - the CI workflow and version stamping (phase D);
  - a trimmed Zig, as Tenchu Z ships;
  - user data in `%APPDATA%`/XDG: everything stays in the unpacked folder for now, which is
    like Tenchu Z's portable mode;
  - an in-game updater;
  - a test on a real Steam Deck.

**Phase B, first-start compile, 2026-11-30: works on both platforms.**
- `tools/module_split/compile_module.py` compiles the translated code with Zig 0.17.0's clang,
  in parallel, and links `punisher_game.dll` / `.so`. No Visual Studio, CMake or system
  compiler is involved; this is Tenchu Z's first-start compiler.
  - On Windows the Zig DLL uses the UCRT, native TLS and unwind tables, so guest
    `setjmp`/`longjmp` across the boundary works, and it plays with the MSVC runtime.
  - Single runs: Chop Shop 12.2 ms and Funeral Home 17.1 ms, 900 frames each, 0 faults.
  - On Linux the first run hit an OHCI register access that clang folds into an AND
    instruction. Framework patch `posix-mmio-alu` gives the POSIX MMIO decoder the
    ALU/TEST/group-1 forms the Windows decoder has. Since then: 0 faults, same scene and
    score.
- `scripts/make_module.py --iso` goes from the disc to the module in one step: disc check,
  pinned generator and patches, extract and verify, translate, Zig compile, the module's own
  receipt, and the uncensor overlay.
- Zig comes from `--tools` (default `../_Tools`), else `scripts/fetch_pinned.py` downloads
  the official 0.17.0 release and checks its SHA-256.
- First start (`scripts/first_start.py`, used by both launchers): with no module or no
  extracted disc, the launcher builds them once.
  - The disc is found from `--iso`, then the remembered path (`private/disc.json`), then the
    ISO in the project folder, then a file chooser (Windows dialog; Linux zenity/kdialog).
  - `--check` only reports and never builds.
  - Launchers accept a module that matches the build receipt, or one `make_module.py` built,
    which must match its own receipt and the supported XBE.
- Still needs a developer setup to run: Python with capstone, git for the pinned generator,
  and the runtime built from source. Removing those for players is phase C (the packaged
  runtime with embedded Python and a trimmed Zig).

**Default since 2026-11-30.** The game module is the default build on Windows and Linux:
`PUNISHER_GAME_MODULE` is ON, setup configures it explicitly, and the build receipts record
`punisher_game.dll` / `.so`. Both launchers refuse a module that differs from the one
recorded. Tests and probes link the framework without a module: `RECOMP_REGS_IN_MODULE`
goes only to the framework libraries and the runtime (`cmake/RegsInModule.cmake`), and the
others get the register file from `src/module/regs_local.c`.

Checks on the default:
- Windows ctest 107/107;
- runtime_check_default, f1_menu_check, pad_menu_check and widescreen_check pass;
- a cold start loads the module;
- Linux module build ctest 37/38: the known lavapipe load flake, which passes alone 7/7.

Rollback: `-DPUNISHER_GAME_MODULE=OFF` (one executable).

**Phase A on Linux, 2026-11-30: works, opt-in.** Set `-DPUNISHER_GAME_MODULE=ON` in the
Linux build.
- **What builds:** `punisher_game.so`, the translated code plus `src/module/module_main.c` and
  the generated `module_glue.c`, and a runtime with no game code (`punisher_linux`, 16 MB
  instead of 100 MB). The runtime holds only the hand-written hooks and small forwarders
  (`src/module/module_host.c` and the generated `runtime_glue.c`).
- **Framework patch `module-registers`:**
  - the guest registers move to `recomp_regs_defs.inc`;
  - the runtime-side declarations become per-thread accessors under
    `RECOMP_REGS_IN_MODULE` (`recomp_module_regs.h`);
  - without that define nothing changes.
- **Binding:**
  - the module names the 9 host functions it needs, and the runtime binds them by name or
    stops;
  - runtime calls into translated code resolve by guest address, or by name for `_gen`
    bodies;
  - the module carries the SHA-256 of the XBE it came from.
- **Checks:**
  - 200 s scripted Linux session through the module into Crackhouse gameplay
    (`private/test_evidence/module_split_01`): 0 faults, GP-JIT audio, 2.4 M draws, the same
    scene and score as the single-executable run;
  - single-executable builds unchanged: Windows ctest 107/107, Linux 38/38.
- **Tools:**
  - `tools/module_split/boundary.py` lists the actual crossing symbols from the objects;
  - `gen_module_glue.py` and `gen_runtime_glue.py` write the glue.

**Phase A on Windows, 2026-11-30: works, opt-in, gate passed.** Build with
`cmake -S . -B build/native-module -DPUNISHER_GAME_MODULE=ON`.
- **What builds:** `punisher_game.dll` (`cmake/game_module`) and a runtime
  `punisher_probe.exe` of 3.7 MB, against 39 MB for the single executable. The user allowed
  editing the protected top-level `CMakeLists.txt`; their own 4 uncommitted lines are kept
  out of every commit.
- **Pre-declared AB/BA** (`private/test_evidence/module_ab_01`): levels harness, launcher
  defaults, 900 frames, missions 1, 2, 4 and 8, order new, ref, ref, new.

  | Mission | module/ref mean | p95 |
  |---|---|---|
  | The Chop Shop | 1.001 | 0.998 |
  | Lucky's Bar | 1.025 | 1.034 |
  | Grey's Funeral Home | 1.041 | 1.018 |
  | Grand Nixon Island | 0.978 | 0.972 |

  Gate: median of mean ratios at most 1.02, each at most 1.05, median p95 at most 1.03, all
  runs valid. Result: 1.013, 1.041 and 1.008, all 16 runs with 900 frames and 0 faults.
  **Passed:** the module costs no measurable frame time.

**Next:**
- Make the module the default build on both platforms, and give the launchers, setup and the
  build receipts module awareness. The single executable stays as the rollback.
- Phase B: first-start compile of the module with a bundled compiler (Zig/clang) and Python.
  This needs a check that MSVC- and clang-built pieces mix: the runtime is MSVC, and guest
  `setjmp`/`longjmp` crosses the module boundary.
