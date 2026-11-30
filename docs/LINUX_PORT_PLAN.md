# Native Linux / SteamOS build — 2026-11-26

**Status: native Linux x86-64 boots, reaches menus and Crackhouse gameplay (experimental).** Rendering defaults to the OpenGL back end in docs/LINUX_GL_RENDERER.md (per-draw verified against D3D11); `PUNISHER_RENDERER=software` keeps the CPU executor. Play with `python3 scripts/play_native_linux.py`. A Windows build under Proton does not count as native, and this is not.

## Windows / Linux parity (2026-11-26)

Same source tree, same 116 generated files, same game data path (the user's ISO only). Evidence: `private/test_evidence/linux_parity_01/` unless noted. Linux was measured under WSL2/WSLg on the same laptop (RTX 3070 through Mesa d3d12); no Steam Deck or other SteamOS hardware has run it.

| Feature | Windows | Linux | Evidence / note |
|---|---|---|---|
| Generated code | 116 files, MSVC `/O2` | same 116 files, GCC 15 `-O2 -w` | all 116 generated files regenerated on Linux (Python 3.14, capstone 5.0.7) are content-identical to the Windows checkout; only line endings differ (Windows CRLF). LF-normalised tree `80a11bf9…` on both; the receipt now records `tree_sha256_lf`. The older receipt value `efa2a912…` no longer matches the current Windows tree's raw bytes (`eeeebd6c…`) |
| Uncensored by default, `--retail` | `play_native.py` | `play_native_linux.py`, same env and overlay hash check against `make_overlay.PATCHED_TABLES_VPP` | `launcher/`: colour applied and `tables.vpp` redirected to the overlay |
| In-game F1 menu (Uncensored toggle, U, display, refresh, controls, start hint) | shared `src/ui/f1_menu_ui.cpp`, Win32 + D3D11 glue | same shared UI, SDL2 + SDL_Renderer glue (`platform/linux/f1_menu_sdl.cpp`, framework patch 51z `fb-sdl-overlay-hooks`) | `f1/`: hint, menu open, U clears the checkbox (log `F1 menu: uncensored off`), F1 closes. F11/Alt+Enter fullscreen live in the glue, so `PUNISHER_F1_MENU=0` also drops them on Linux |
| Rendering | D3D11 renderer (GPU) | OpenGL 3.3 back end by default; `PUNISHER_RENDERER=software` / `--software` is the CPU fallback | LINUX_GL_RENDERER.md: per-draw replay against the real D3D11 renderer, title/Profiles bit-exact, gameplay within 2/255 |
| Renderer optimisations | deferred readback, texture write tracking, resident programs/fixed function, batching | not ported (eager readback, CPU vertex work) | **difference**: main reason Linux gameplay is ~5 fps |
| Window/presenter | D3D11 or GDI presenter, F11/Alt+Enter, vsync | framework SDL presenter, F11/Alt+Enter (glue), vsync | different APIs by necessity |
| GP audio DSP | GP-JIT DLL default, xemu C interpreter (`--gp-dsp`) fallback | GP-JIT `.so` from the pinned dsp56300 v0.1.3 x86_64-linux release (`linux_archive_sha256` in dependencies.json) when staged, else the xemu C interpreter | `runs/crack_o2_jit`: `xemu-jit-0.1.3` enabled, audio RMS 313; gameplay 4.0–4.2 fps vs 3.5–3.9 with the C interpreter and 4.8–5.1 without the GP DSP (single runs each, WSLg). Audio fidelity against Windows not compared |
| Keyboard | on in the launcher | on (`RECOMP_KEYBOARD=1`) | F1/U and pad-script Start reach the game |
| Controllers | SDL2 2.32.10 + pinned `gamecontrollerdb.txt`, XInput fallback | system SDL2, launcher sets `SDL_GAMECONTROLLERCONFIG_FILE` to the same pinned database | `controller_test.txt`: 15/15 through the framework reader with an SDL virtual controller; no physical pad, rumble or Deck pad tested |
| Offline uncensor/audio tests | CTest + Python | CTest: env_kill_color, asset_overlay (POSIX mapping), vpp_pack, dsp_conditional, audio_gp_transport, linux_controller | `ctest_linux.txt`: 6/6; Windows rebuild of the touched targets: asset_overlay 11/11, env_kill_color, GP transport 53/53 |
| One-command setup | `setup_from_iso.py` (VS 2022) | same script, Linux branch: gcc/g++/ninja/pkg-config (SDL2, epoxy, OpenSSL), `platform/linux` build, same overlay step and receipt, `punisher_linux.build.json`, GP-JIT step | `fresh_clone/`: a fresh WSL clone of b7d31de ran `setup_from_iso.py` end to end from the ISO alone in 12 min 22 s (pinned deps cloned, extraction byte-verified, both patch stacks, generation, -O2 build, overlay, GP-JIT); its own launcher then played with GL, the GP-JIT, colour and the overlay redirect, 0 fault lines |
| Frame rate (Crackhouse gameplay) | ~30–37 fps (STABLE60 evidence) | 4.8–5.1 fps without GP DSP, 3.5–3.9 with it (WSLg) | **difference**, see LINUX_GL_RENDERER.md |
| FMV | game's own Bink | game's own Bink | same |
| Crash reports | minidumps, DbgHelp | signal handler prints guest registers | different by platform |

## Milestone: native boot to the title screen (WSL2 Ubuntu, WSLg)

- **Build:** `platform/linux/` is a separate CMake project, so the Windows top-level CMakeLists.txt is untouched. It builds the patched framework, all 116 generated files (unmodified), the uncensor hooks and these Linux-only files:
  - `posix_main.c`: a host that checks the XBE hash, reserves the guest address space before SDL starts, sends SIGSEGV/SIGBUS to `xbox_PosixMmioFault`, and runs the kernel boot and the title on the framework's `xbox_HostWindowMain` guest thread;
  - `include/windows.h`: a shim that forwards to the framework's POSIX Win32 layer;
  - POSIX counterparts of `probe_graphics.c` (fault-contained reads via `process_vm_readv`), `cpu_interrupts.c` (recursive mutex), `probe_diagnostics.c` (same strict exit codes) and `probe_audio_capture.c` (pass-through to the original generated functions);
  - `linux_support.c`: SHA-256 via OpenSSL, and the renderer's reference-path answers.
- **Framework patch 49z `ac97-trap-linux-x86-64`:** the AC'97 bus-master trap was armed only on arm64 POSIX. On Linux x86-64 it fell to the Windows VEH stub, and DirectSound's channel reset then spun forever (vblank pending, `headless_ac97_stall.log`). It is a one-line guard fix; Windows code is unchanged.
- **Two ordering bugs found and fixed:** without `xbox_HostWindowMain` the run was headless; and starting SDL/OpenGL before `xbox_MemoryLayoutInit` let their mappings take the contiguous window and device apertures (error 8, then a fault at 0x81000000).
- **Result:** executable `27017e24…`, 150 s from an empty save directory, zero CRASH/STOP/UNRESOLVED/UNIMPL lines. Window captures show the THQ logo, the title screen ("PRESS START BUTTON") and the Punisher logo movie (the game's own Bink decoding; no FMV decoder needed). The game creates its own cache and save files. Game rate is about 7–11 fps (CPU NV2A executor, generated code at -O1). Evidence: `private/test_evidence/linux_native_boot_01/`.
- **Uncensor hooks on Linux:** `PUNISHER_ENV_KILL_COLOR=1` applies, and the asset overlay's new POSIX branch redirects `tables.vpp` (60 s, no faults); a missing overlay directory exits 92.
- **Input works (2026-11-26):** with `RECOMP_KEYBOARD=1` and `SDL_VIDEODRIVER=x11`, Enter pressed through xdotool at the title screen opened Profiles, then the New Profile name-entry screen (captures in `private/test_evidence/linux_input_01`). On POSIX, `xinput_device.c` also reads SDL game controllers (relevant for the Steam Deck's built-in pad), which is untested.
- **Audio is produced:** a 70 s WSLg `RDPSink.monitor` recording has signal from about 5 s (logo/intro movie RMS 2.6k-10.5k, title music about 0.5-1.1k). `linux_audio_70s.wav` is kept privately. Peaks reach 32768 during the movies (possible clipping), and the DSP runs in the framework's stubbed pass-through mode, unlike the Windows GP path. Fidelity is unverified.
- **Not verified:** gamepad input (keyboard_sdl/SDL controllers), audible audio, gameplay past the title, frame rate, and SteamOS hardware.

## Original survey

## Already portable

- **External framework (external/xboxrecomp):** it targets Windows, Linux and macOS (README:14, 34, 178-182; tools/linux/install_deps.sh). Each subsystem has a POSIX branch:
  - platform: win32_compat.c with pthreads (src/platform/CMakeLists.txt:39-56)
  - kernel: OpenSSL crypto (src/kernel/CMakeLists.txt:47-55); the kernel_path.c POSIX branch is at :672
  - APU audio: apu_sdl2.c (src/apu/CMakeLists.txt:38-49)
  - D3D8: OpenGL 3.3 in d3d8_gl.c
  - input: keyboard_sdl.c
  - framebuffer window: fb_present_sdl.c
  - MMIO traps: sigaction/SIGSEGV (apu_mmio_hook.c:125; xbox_memory_layout.c:852, 2073); the host must install the handler
- **Generated game C:** 116 files including only recomp_funcs.h and math.h. MSVC constructs are all guarded in recomp_types.h (`__forceinline`, `__debugbreak`, `__declspec(thread)`, `_Interlocked*`). SSE intrinsics and setjmp work with GCC/Clang on x86-64.
- **Uncensor overlay recipe and tools:** pure Python.

## Blockers, by size

| Size | Item |
|---|---|
| Build system | The `punisher_probe` link line (d3d11/dxgi/dxguid/xinput/winmm/dbghelp, CMakeLists.txt:30); MSVC flags (`/O2 /Ob2` unguarded at :249, Windows defines at :12-22, AudioGp.cmake:35 `/FI`); D3D- or dbghelp-linked tests marked Windows-only; the local SDL-controller patch adds controller_sdl.c only `if(WIN32)` (framework src/input/CMakeLists.txt:39-43) |
| Small new code | A POSIX host `main()` with a sigaction handler forwarding to the framework's MMIO hooks (main.c is WinMain/VEH/DbgHelp); crash report through a signal handler and backtrace (probe_crash.c uses MiniDumpWriteDump); QPC → clock_gettime in audio_gp_runtime.c:74, :122; SDL loading via dlopen/link instead of LoadLibraryExW (controller_sdl.c:69-72; the header includes windows.h/xinput.h); windows.h removed from cpu_interrupts.c, asset_overlay.c (POSIX branch currently refuses) and pfb_service/service_gate.h; probe/diagnostic files stubbed |
| **Large (main blocker)** | The project renderer src/renderer/d3d11_renderer.cpp (1416 lines) and its HLSL/d3dcompiler shader generation, which the NV2A pushbuffer executor reaches through nv2a_backend.h. The framework has no OpenGL/Vulkan backend for that path (only the D3D8 GL path), and the sibling burnout3 project lists the same gap as future work (ROADMAP.md:25). It needs a GL 3.3+ or Vulkan backend with GLSL/SPIR-V shader generation, verified against the D3D11 output |
| Missing feature | FMV: Media Foundation is Windows-only; POSIX needs a decoder (for example FFmpeg) or reports skipped movies explicitly |

## First Linux experiment (WSL2 Ubuntu, GCC 15.2, CMake 4.2, Ninja)

The patched framework (external/xboxrecomp with all 61 local patches) was built standalone from a copy in the WSL home directory. It configures once `libssl-dev` is installed. Everything compiles except 5 files:
- **Four are project coupling, not Linux problems.** Local patches include project headers that only the project CMake puts on the include path: `src/pfb_service/worker.h` from xbox_memory_layout.c:1459, `nv2a_texture_wrap.h` from nv2a_pb_exec.c:35, and `host_protection.h` from kernel_memory.c:13 and kernel_bridge.c:31.
- **One is real.** The local `nv2a_pb_scan.c` includes `<windows.h>`.

The framework's host template (templates/new-game/src/main.c) is WinMain/DbgHelp-only, so the POSIX host main is new project code. The framework's win32_compat.h already stubs MessageBoxA and AddVectoredExceptionHandler on POSIX.

## Proposed order

1. Make CMake configure on Linux with the renderer and probes switched off. Get the generated code and framework compiling and linking with a POSIX host main: boot to the title screen in the framework's software/framebuffer path, if it can draw at all, and record what fails.
2. Port the renderer backend (GL first, since the framework already depends on libepoxy/SDL2). Gate it per draw against D3D11 captures from the existing replay tools.
3. FMV decoder, controllers, packaging for SteamOS, and the overlay's POSIX branch.

This needs a Linux environment (WSL2 with WSLg can do steps 1–2; SteamOS hardware is needed for the final gate).

## Parity status (2026-11-29)

- **Fixed: the Linux build was broken by Windows-only code.** Two game hooks added on
  Windows since 2026-11-28 lived only in `src/probe_audio_capture.c`: native matmul
  `sub_002921A6` and unlock-all `sub_00194970_enter`. Linux failed to link without them.
  They are now one shared file, `src/patches/shared_hooks.inc`, included by both hosts.
- **Fixed: the fixup throttle.** The RunPushBuffer fixup throttle is now shared too, in
  `src/patches/fixup_throttle.inc`. Linux's kick hook calls it like Windows does.
- **Verified from a fresh clone.** A fresh WSL clone of the repository runs
  `setup_from_iso.py` end to end (venv with capstone 5.0.7), builds, and plays the
  controller menu.
- **Same F1 menu with controller** (docs/F1_MENU.md). Graphics shows 1x on Linux.
- **Shared host graphics glue (2026-11-30).** `src/probe_graphics_core.inc` holds the
  software methods, host switch ticks, the idle hook, the image subchannel and init.
  Both `src/probe_graphics.c` and `platform/linux/probe_graphics_posix.c` include it;
  they now differ only in fault containment (SEH against `process_vm_readv`). The Linux
  renderers answer the rest of the renderer interface as a synchronous renderer
  (`platform/linux/linux_support.c`).
- **Same game-side launcher defaults (2026-11-30).** `play_native_linux.py game_defaults`
  sets the same values with the same rollback flags (`tests/test_play_native_linux.py`):
  - widescreen 16:9;
  - guest vsync off with the RunPushBuffer return guard, the ring settings and fixup
    throttle 40;
  - the PFB service;
  - decode fast level 2;
  - draw merge.

  A Linux GL run of the checkpoint fixture with exactly those settings plus
  `PUNISHER_DECODE_VERIFY=1` reached Crackhouse gameplay in a 16:9 window. It ran
  200 s with 0 fault lines and no decode difference (`private/test_evidence/linux_parity_02`).
- **Still different: the renderer and presenter.** Linux uses the OpenGL back end, a port
  of the D3D11 *base* path. It lacks deferred readback, texture write tracking, resident
  programs and fixed function, batching, GPU fog, the submit thread, the upload ring,
  swizzled tracking, specialised pixel shaders, render scale and the GPU presenter.
  That is why Linux gameplay is about 5 fps.

### Plan: one renderer on both platforms

Started 2026-11-30: the renderer builds and runs on Linux through DXVK-native, with its tests passing; status and the remaining steps are in docs/LINUX_DXVK.md.

Do not port each D3D11 optimisation into the GL back end a second time. Instead, compile
the same `src/renderer/d3d11_renderer.cpp` on Linux through **DXVK-native**, as the Tenchu Z
recomp's Linux build does. Its pieces are in place there:
- `tools/setup_linux_deps.sh` pins DXVK b1a1c99 with the SDL WSI;
- `runtime/platform/d3dcompile_vkd3d.cpp` is a `D3DCompile` on vkd3d-shader 1.19;
- `tools/patches/vkd3d-clipdistance.patch` fixes clip distances, which our resident
  geometry shader may need.

Work items, in order:
1. Build the renderer and its CTests on Linux against DXVK-native headers and libraries.
   Use the framework Win32 layer for threads, events and SRW locks, and OpenSSL for the
   shader cache's SHA-256 (BCrypt today).
2. `D3DCompile` through the vkd3d-shader shim, checked by the existing shader and renderer
   CTests and by `tools/backend_replay`, comparing per-draw output against Windows.
3. Page-protection features (deferred readback, texture write tracking, swizzled
   tracking): `mprotect` plus the framework's POSIX fault forwarding, and
   `xbox_QueryContiguousAliases` on POSIX (noted in docs/LINUX_GL_RENDERER.md).
4. The presenter: a DXVK swap chain on the SDL window (`gpu_present.c` counterpart), so
   the GPU frame hand-off and render scale work.
5. Make the Linux launcher defaults equal to Windows for every renderer setting. Keep
   GL as a fallback until a four-mission run on Linux shows parity.


Status (2026-11-30): items 1-5 are done (docs/LINUX_DXVK.md). GP-JIT audio also runs on
Linux (verified-gp-jit; two fresh-clone runs with 0 faults). The framework's mouse-aim layer
(`RECOMP_MKB`, Raw Input, Windows only) is not a launcher feature on either platform and its
key layout was written for another title, so it is not counted as a parity gap. Left: frame
rates on real Linux hardware (WSL has only lavapipe) and the lavapipe occlusion-query flake
under heavy parallel ctest load.
