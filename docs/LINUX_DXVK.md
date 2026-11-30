# One renderer on both platforms: D3D11 on Linux through DXVK-native

Goal (user, 2026-11-30): the Windows and Linux builds are identical. Linux used a separate
OpenGL back end, a port of the D3D11 *base* path, at about 5 fps. Linux now builds and runs
the same `src/renderer` sources as Windows, the way the Tenchu Z recomp's Linux build does:
- **DXVK-native** turns Direct3D 11/DXGI into Vulkan;
- **vkd3d-shader** provides `D3DCompile`.

## Dependencies

`platform/linux/tools/setup_dxvk_deps.sh` installs into `build/linux-deps`, pinned and
checksummed, the same versions as Tenchu Z:
- **vkd3d 1.19**, with `platform/linux/patches/vkd3d-clipdistance.patch`, which is from
  the Tenchu Z recomp;
- **DXVK v3.1.1** (b1a1c99), built with the **SDL2** window integration (this build's
  window is SDL2).

Sources and build trees go to `~/punisher-deps`. It takes about 3 minutes.

## How the shared source builds on Linux

- **Compat folder.** `platform/linux/d3d11_compat/` is force-included into the
  renderer's sources and their tests.
  - `d3d11_linux.h`: DXVK's `windows.h` supplies the types, COM and D3D/DXGI. The other
    Win32 calls (events, waits, `VirtualProtect`/`VirtualQuery`, file mapping, timers,
    threads) are the framework's POSIX Win32 layer, the implementation the rest of the
    Linux build uses. The base types have the same widths in both. A few diagnostics
    are unavailable on Linux: thread cycle and CPU times, RenderDoc loading.
  - `wrl/client.h`: a `ComPtr`, including the `&comptr` proxy, and an `IID_PPV_ARGS`
    that accepts it.
  - `bcrypt.h`: SHA-256 on OpenSSL for the shader cache.
  - `fault_record.h`: the access-fault record shared by the renderer's vectored handlers
    and the host's SIGSEGV handler. `posix_main.c` offers every fault to the registered
    handlers first (`REG_ERR` bit 1 = write).
- **`platform/linux/d3dcompile_vkd3d.cpp`.** This is `D3DCompile`/`D3DCreateBlob` on
  vkd3d-shader, from Tenchu Z. It adds:
  - FXC's `1.#INF` literal, emitted by the vertex-program translator, rewritten to
    `asfloat(0x7f800000u)`;
  - `PUNISHER_D3DCOMPILE_DUMP=<dir>`, which writes failing sources there.
- **Renderer source changes**, Windows behaviour unchanged:
  - weak no-op fallbacks for the `/alternatename` symbols (GCC);
  - on Linux, `DXVK_WSI_DRIVER=SDL2` and SDL video/Vulkan loader initialisation before
    the DXGI factory;
  - the device line printed as narrow text;
  - the shader cache's compiler identity is the vkd3d-shader version, with a `/` path
    separator, on Linux.
- **`platform/linux/renderer_support_linux.c`.** The shared PFB capture code
  (`src/probe_pfb_capture.inc`), the fault-handler registry, and the CPU sampler reported
  as unavailable. The Linux synchronous stubs in `linux_support.c` are weak, so the
  renderer's own interface wins when it is linked.
- **`platform/linux/CMakeLists.txt`.** `punisher_d3d11_renderer` (option `PUNISHER_DXVK`,
  on when the dependencies exist) is linked into `punisher_linux`.
  `PUNISHER_RENDERER=d3d11` selects it; `gl` stays the default for now. Every Windows
  renderer test that runs `test_renderer` is read from the top-level `CMakeLists.txt` at
  configure time and runs against the Linux build as `dxvk_renderer*`, so the two lists
  cannot drift.

## Evidence (WSL2; lavapipe only, the software Vulkan driver)

- **Renderer tests.** The Windows renderer tests run 20 of 20 passing on Linux
  (`ctest -R dxvk_renderer`). They include:
  - the 1,960 combiner identity/mutation cases;
  - the resident-program, bump, upload-ring and packed/compact input variants;
  - the readback equivalence script.

  The first resident run failed 1,199 checks on vkd3d rejecting `1.#INF`; the rewrite
  fixed that. The readback digest differs from Windows, as expected across GPUs: it
  hashes raw GPU output and is not a pass/fail check.
- **Game, renderer only.** `PUNISHER_RENDERER=d3d11` with the launcher's game settings,
  from the checkpoint saves, reached Crackhouse gameplay at 16:9 with 0 faults
  (`private/test_evidence/linux_dxvk_01`).
- **Game, renderer features on.** The run used the Windows values for resident programs and
  fixed function, raw programs, compact inputs, program and fixed-state batches, the
  fixed index epoch, register spans, GPU fog, the upload ring, specialised pixel shaders
  and the shader cache. It reached gameplay with 0 faults and correct images
  (`linux_dxvk_04`): 1.95M resident draws and 14 pixel-shader variants.
  - The first run with an empty cache stayed on the title screen: four start-up compiles
    took 12.4 s on vkd3d and the scripted presses passed during them (Windows had the
    same before its shader cache).
  - The shader cache then wrote its files beside the folder, through a `\` separator,
    which is fixed.
  - Warm cache: 4 hits, 157 ms.
- **Windows after these changes.** Build clean, ctest 107/107, runtime_check_default and
  pad_menu_check pass, and the same device line.

## Page protection on Linux (2026-11-30)

Deferred readback, texture write tracking, swizzled tracking, protection leases, the
async releases and fences, and the submit thread now work on Linux with the same
renderer code:
- **Framework patch `posix-contiguous-aliases`.** `xbox_QueryContiguousAliases` answers on
  POSIX too. The contiguous section is a memfd mapping and the tiled window a second view
  of it, so the renderer's private view and alias protections mean the same thing.
- **Framework patch `posix-protection-query`.** The POSIX `VirtualProtect` records the
  protections it sets:
  - `VirtualQuery` and the old protection report them, instead of always "read-write";
  - ranges are rounded to whole pages, as Win32 does;
  - an unknown protection value is an error, and unmapping or freeing forgets the records.
- **Framework patch `posix-host-io-observer`.** The POSIX `NtReadFile`/`NtWriteFile`
  bracket the I/O with the host-I/O observers, like the Windows versions. Without it a
  disc read into a guarded page failed with EFAULT, and the game showed "There's a
  problem with the disc you are using".
- **Fence waits.** DXVK-native cannot signal an OS event from a fence ("SetEvent not
  implemented"), so on Linux the completion wait and the release publisher use
  `SetEventOnCompletion(value, nullptr)`, a blocking wait. Windows keeps its events.
- **`tests/test_resource_alias.cpp` on Linux.** A delayed fault goes straight to the
  registered handlers, a SIGSEGV handler is installed as in the game host, and pipes
  are file descriptors.

Evidence:
- `ctest -R dxvk_` passes 32 of 32 on Linux: the 20 renderer tests plus the 12 alias,
  deferred, completion, async-release, submit-thread, texture-tracking and
  protection-lease tests, all mirrored from the Windows list.
- A game run with every Windows renderer setting except the GPU presenter reached
  Crackhouse gameplay with 0 faults (`private/test_evidence/linux_dxvk_06`). It made
  2.38M resident draws and about 10k deferred readbacks.
- Windows unchanged: ctest 107/107, runtime_check_default passes, The Chop Shop
  13.53 ms (74 fps).

GPU presenter: DXVK-native has no cross-device shared resources on Linux
(`openKmtHandle` reports "not available on this platform"). So the Windows design, a
presenter device opening the renderer's frames, cannot be copied. A Linux presenter must
use the renderer's own device: a DXVK swap chain on a Vulkan-capable SDL window, or the
presenter on the same device with D3D11 multithread protection.

## Linux default (2026-11-30)

`scripts/play_native_linux.py` now runs the Windows renderer with the Windows defaults
when the DXVK build is present (`renderer_defaults`):
- the same values as `play_native.py`, with the same rollback flags (`--sync-semaphore`,
  `--single-submit`, `--general-pixel-shader`, ...);
- `--gl` for the OpenGL back end and `--software` for the CPU executor.

`tests/test_launcher_parity.py` runs on Windows. It compares the Windows launcher's
`--check` settings with the Linux launcher's and fails on any difference outside a short
list of platform-only keys: presenter, window, audio DLL, controllers and paths.
`scripts/setup_from_iso.py` builds the DXVK dependencies on Linux
(`setup_dxvk_deps.sh`; it now needs meson, glslang, curl and the Vulkan headers).

Evidence for the switch:
- `platform/linux/tools/levels_linux.sh` is the Linux mission harness. It is like the
  Windows one: unlock_all, War Zone, mission, the "start new mission" prompt (the
  checkpoint saves hold another mission's autosave), intro, then moves and captures.
- Missions 1, 2, 4 and 8 all loaded and rendered correctly with the full renderer
  configuration, with 0 faults (`private/test_evidence/linux_levels_01/sheet.png`):
  The Chop Shop and Lucky's Bar intros, Funeral Home gameplay, and Grand Nixon's The
  Russian.
- A run with the launcher's exact settings reached Crackhouse gameplay once the shader
  cache was warm. The first start compiles the four main shaders in about 10 s on vkd3d
  (one time per install).

## GPU presenter and render scale on Linux (2026-11-30)

DXVK-native cannot share textures between devices on Linux, so the renderer presents
itself (`src/renderer/window_present_linux.inc`):
- **Window.** Framework patch `sdl-gpu-presenter-hook` handles it. With
  `RECOMP_D3D_PRESENT=1` and the hook set, the SDL window is created for Vulkan, no SDL
  renderer is made, and each flip offers the frame to `g_fb_gpu_frame` (the hand-off, as
  on Windows).
- **Each window loop.** It passes either "the renderer's latest frame" or CPU pixels
  (boot screens, movies) to `g_fb_sdl_gpu_present`.
- **Renderer.** It keeps a swap chain on the SDL window on its own device (DXVK's SDL2
  WSI). Each present is a submit-thread task: the frame is drawn letterboxed to the
  display shape (`RECOMP_DISPLAY_ASPECT`, as `gpu_present.c`), the F1 menu is drawn
  over it, then Present. Every pipeline state it touches is restored.
- **Hand-off ring.** Plain textures on Linux; keyed-mutex shared textures stay on Windows.
  `g_fb_gpu_frame` is now registered in the shared host core.
- **F1 menu on this path** (`platform/linux/f1_menu_gpu.cpp`, built against DXVK's
  headers): the same shared menu, drawn with ImGui's DX11 backend as on Windows and the
  SDL2 platform backend. Events come in on the window thread under
  `f1_linux_mutex()`. The Graphics page's render scale is available on this path.
- **Launcher.** `play_native_linux.py` sets `RECOMP_D3D_PRESENT=1` and
  `PUNISHER_GPU_PRESENT=1`, and applies the menu's saved render scale from
  `settings.ini`. `--render-scale`, `--cpu-present` and `--gdi-present` work as on
  Windows. `tests/test_launcher_parity.py` now also requires the presentation settings
  to match.

Evidence:
- **Presenter.** A run with the GPU presenter (`private/test_evidence/linux_gpu_present_01`)
  showed the menus and Crackhouse gameplay at 16:9, and the F1 menu opened and closed by
  pad. 5,036 frames were handed off with none declined, and there were 0 faults.
- **Render scale.** A 2x run dumped a 1280×960 hand-off frame
  (`linux_render_scale_01/frame.bmp`).
- **Tests.** Linux ctest 38/38. Windows ctest 107/107; pad_menu_check, runtime_check_default
  and widescreen_check pass; The Chop Shop 13.29 ms (75 fps). Launcher parity passes.

## Fresh-clone verification (2026-11-30)

- **Fresh setup.** A new WSL clone of 4d90839 ran `scripts/setup_from_iso.py` end to end
  from the ISO alone: extraction, patches, generation, the DXVK dependencies, the build
  and the overlay. Its 116 generated files are identical to the Windows tree, line
  endings aside, and its ctest passes.
- **Regression it caught.** Moving the matmul/unlock hooks into
  `src/patches/shared_hooks.inc` had hidden them from the generator's manual scan, so a
  fresh generation failed to link on both platforms. The existing Windows tree predated
  the move, which is why the Windows build had not shown it. Framework patch
  `manual-scan-includes` fixes this: the scan expands local `.inc` includes, and its
  results equal the pre-move scan. `tests/test_manual_scan_shared.py` guards it.
- **Known flake, Linux only.** Under heavy parallel load (8 renderer tests at once on
  lavapipe), the `--resident` occlusion check `query_samples(...)>1000` (test line 549)
  sometimes reads too few samples:
  - with or without the upload ring: 3 of 32 without it, 4 of 32 with it;
  - never on Windows/NVIDIA (0 of 24 under the same stress);
  - every test passes when run alone.

  It points at DXVK or lavapipe occlusion queries under contention. To be checked on a
  real Linux GPU; until then the renderer is unchanged.

  Narrowed on 2026-11-30, with the counts printed in a local copy of the test, 32 runs at 8
  at a time:
  - a bad run reads exactly 0 for the whole query (1 of 32), never a partial count; good
    runs read 1540;
  - this test runs single-threaded (no submit thread, no deferred readback), and the
    renderer waits on `GetData` until it returns S_OK;
  - so the renderer's thread hand-off is not involved. The query itself comes back empty
    in DXVK on lavapipe.

## Not done yet

1. **Page-protection features: done** (above); not yet run across many missions.
2. **GPU presenter: done** (above).
3. **Defaults: done** (above), except the presenter settings.
4. **Real GPU and frame rate.** WSL here has no hardware Vulkan driver (lavapipe only),
   so no frame-rate claim is made. A native Linux machine or Steam Deck is needed.

## GP-JIT audio on Linux (2026-11-30)

The GP DSP JIT (the same dsp56300 0.1.3 release as Windows, Linux x86-64 archive) builds
with `scripts/build_gp_jit_linux.py --archive .../dsp56300-0.1.3-x86_64-unknown-linux-gnu.tar.gz`
into `build/linux/audio/punisher_gp_jit.so` with a receipt; `setup_from_iso.py --tools DIR`
does this when `DIR/dsp56300-0.1.3/` holds the archive (default `../_Tools`, as on Windows).
The launcher's `--check` then reports `verified-gp-jit`. Two Linux runs (fresh clone, full
launcher settings, about 200 s each through the menus into gameplay) logged
`actual xemu-jit-0.1.3 DSP enabled` with 0 faults (`private/test_evidence/linux_final_01`).
No listening check was possible in WSL.
