# Linux OpenGL renderer — 2026-11-26

Status: **experimental, the Linux default since the parity work (`PUNISHER_RENDERER=software` is the CPU fallback), verified on three scenes against the D3D11 renderer.** Native Linux x86-64, measured under WSL2/WSLg only. No Steam Deck or other SteamOS hardware has run it; nothing here is a Steam Deck claim.

## What it is

`platform/linux/gl_renderer.cpp` (+ `gl_shaders.h`) is an NV2A back end registered through `nv2a_backend.h`, a port of the **synchronous base path** of `src/renderer/d3d11_renderer.cpp`:

- clear/draw/flip, present sync (`nv2a_backend_register_with_present_sync`) and execution submit/finish/zpass callbacks;
- the same ownership model: colour surfaces are validated against a snapshot of guest bytes, become GPU-owned, and every sync reads the dirty rectangle back into guest memory (linear and swizzled surfaces, 16- and 32-bit);
- the same texture model: guest texels and palettes are compared on every draw and re-decoded through `nv2a_backend_decode_texture` on change; render targets sampled as textures are used directly when compatible, otherwise read back first;
- blend, depth/stencil, colour mask, cull, scissor, alpha test, occlusion queries, sampler filter/wrap/border;
- `nv2a.hlsl` translated line for line to GLSL 3.30 (`gl_shaders.h`): the register-combiner machine, texture stages (projective, cube, bump-env, dependent AR/GB, clip-plane discard), fog and the identity-tail shortcut (also honours `PUNISHER_DISABLE_IDENTITY_TAIL`).

GL 3.3 core plus `ARB_clip_control` (core in 4.5) and `ARB_texture_storage`. `glClipControl(GL_UPPER_LEFT, GL_ZERO_TO_ONE)` gives D3D's window origin, raster orientation, front-face sense and depth range, so the vertex shader keeps the HLSL projection and texture row 0 is guest row 0. Depth clamp replaces D3D11 `DepthClipEnable = FALSE`. NV2A already uses GL enum values for blend/compare/stencil, so they pass straight through (validated like the D3D11 path, which stops on unknown values).

The context is EGL, created lazily on the NV2A thread: surfaceless (`EGL_MESA_platform_surfaceless`) when available, else the default display with a pbuffer. Nothing is presented by the back end: present sync writes the front surface to guest memory and the framework's SDL presenter shows it, as on Windows with `RECOMP_D3D_PRESENT=0`.

Not ported (Windows-only optimisations, opt-in there): deferred readback with page protection, texture write tracking, resident vertex programs and fixed-function vertex shaders, program/fixed batching, geometry cache, RenderDoc and GPU timestamps. The executor therefore still transforms every vertex on the CPU.

## Running

```
python3 scripts/play_native_linux.py          # or ./build/linux/punisher_linux (GL is the default)
```

`platform/linux/tools/run_timed.sh <sw|gl> <seconds> <out> [events]` is the evidence runner (small window, timed frame dumps, optional stream recording). Under WSLg, Mesa's default for surfaceless EGL is llvmpipe; the script sets `GALLIUM_DRIVER=d3d12 MESA_D3D12_DEFAULT_ADAPTER_NAME=NVIDIA` when `/dev/dxg` exists, which reaches the RTX 3070 (GL 4.6). Without `PUNISHER_RENDERER=gl` the software executor is unchanged.

## Verification: per-draw replay against D3D11

`tools/backend_replay` records the back-end callback stream once and replays it through either renderer:

- `platform/linux/backend_recorder.cpp` (`PUNISHER_BACKEND_RECORD=<file>`, `_TRIGGER=<file>`, `_FLIPS=<n>`) wraps every callback. It writes guest pages only when the CPU changed them (its own shadow absorbs bytes the renderer reads back) and stores each texture decode keyed by a hash of the bytes decoded, because the framework decoder is tied to the executor.
- `replay.cpp` builds as `gl_backend_replay` (Linux) and `d3d11_backend_replay` (Windows, `tools/backend_replay/CMakeLists.txt`, the real `d3d11_renderer.cpp`). It reserves a 4 GiB guest space, applies the stream, and dumps every colour surface at each present and, with `--per-draw`, after every draw/clear (with `--hash`, as a hash).
- `compare.py` pairs the two outputs record by record.

Results (both renderers on the same RTX 3070; evidence `private/test_evidence/linux_gl_backend_01/`):

| Scene | Stream | Per-draw/present surfaces | Result |
|---|---|---:|---|
| Title screen | 4 frames, 88 draws/clears | 95 | all bit-identical |
| Profiles / New Profile | 4 frames, 1,106 draws/clears | 1,113 | all bit-identical |
| Crackhouse gameplay (checkpoint fixture) | 4 frames, 20,892 draws/clears | 20,899 | 1,180 bit-identical; 20,887 within 2/255 per channel; 12 differ by one pixel off by 9/255 (draw 6859, kept until the next clear) |

All recorded decodes were hit (0 misses) and occlusion results matched the recording. The gameplay differences are float rounding (1–2 levels, at most 14 pixels of 307,200 per surface) and one rasterisation tie on a single edge pixel; no draw is missing, culled differently or mis-blended. The 25 GB full per-draw dumps were deleted after the comparison; the reports (`crackhouse/compare_full_*.json`) and the stream remain.

Live game runs (frame dumps reviewed): title, Profiles/New Profile, War Zone/Restore Save and Crackhouse gameplay (score 2276, ammo 008, as in the Windows reference) render correctly with zero fault lines.

## Frame rate (framework `[GPU] fps` reports, WSLg, same route)

| Scene | Software executor | GL back end |
|---|---:|---:|
| Title / intro | 5.8–11 | 66–92 |
| Menus (War Zone, Profiles) | 3.4–8 | 38–106 |
| Crackhouse gameplay | 0.20–0.39 | 3.9–5.6 |

Logs: `fps/crack_sw`, `fps/crack1`, `fps/gl1`, `fps/prof1`. Gameplay is 10–20× faster but not playable.

**Where gameplay time goes** (`RECOMP_GPU_PROFILE=1`, per 5 s, `fps/crack_prof/gl_profile.txt`): about 850 execution syncs, each a synchronous `glReadPixels` of the dirty rectangles (≈500 MB), take **2.45 s**; all draw work takes 0.75 s (flush 0.27, texture compare 0.29 over 6.5 GB, target validation 0.16). The rest is the CPU executor (vertex transform on the CPU, about 7,000 draws per gameplay frame).

## Limits and next steps

1. **Deferred readback on POSIX (largest win).** The guest waits on GPU semaphores about 50 times per gameplay frame, and the eager path reads back at each one. Windows avoids this with `PUNISHER_DEFERRED_READBACK` (CPU_ACCESS_TRACKING.md): a private view of the contiguous section, page protection on both public aliases, readback on first CPU access, host-I/O exclusions. On POSIX `xbox_QueryContiguousAliases` returns NULL, so this needs a framework patch exposing the section, the SIGSEGV handler in `posix_main.c` forwarding target faults, and the GL context migrating to the faulting thread under the renderer lock. Not attempted here.
2. **Texture write tracking** (same mechanism) removes the 6.5 GB/5 s texture comparison.
3. **Resident vertex programs / fixed function on the GPU**: port the generated HLSL (XboxXBERecomp shader generator) to GLSL so vertex work leaves the CPU, as on Windows.
4. Readback cost is driver-specific: Mesa d3d12 under WSL pays a D3D12 round trip per `glReadPixels`. Native Mesa drivers (radeonsi on a Deck) are unmeasured.
5. The two-stage graphics pipeline (FRAME_RATE_ARCHITECTURE.md) fits this back end unchanged: every GL call already takes its state from a self-contained `DrawState` plus owned vertices, and all GL work happens on one thread, which can become the submit stage. The recorded stream format is itself an API-neutral packet log and can serve as that plan's ordering/ownership oracle.
6. Gamepad input, audio fidelity, FMV beyond Bink, packaging and SteamOS hardware are unchanged from LINUX_PORT_PLAN.md.
