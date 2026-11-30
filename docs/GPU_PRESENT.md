# GPU frame hand-off to the window — 2026-11-27

Default in the normal launcher (with the D3D11 presenter); `--cpu-present` is the
rollback in the same executable, and `--gdi-present` also disables it.

## Why

Target audit (PUNISHER_TARGET_AUDIT, target_audit_01): both 640x480 swap buffers are
protection-tracked. At each flip, the window path read the finished buffer from guest
memory. That read faulted and forced a readback: a Map, a 1.2 MB transfer and a
snapshot update. Then the CPU copied the frame into the window buffer, and the window
thread uploaded it again. On the next frame the buffer was re-protected and
memcmp-validated (1.2 MB). The profile put `Renderer::readback` plus
`xbox_FramebufferWindowPresent` at about 10% of the graphics thread.

## What changed

Framework patch `...-gpu-frame-handoff.patch` (55z):
- `g_fb_gpu_frame` hook. At the flip, before the CPU copy, a back end that still
  holds the finished frame on the GPU copies it into a shared texture. The texture
  is B8G8R8A8, keyed mutex used with key 0 as a plain lock, legacy shared handle.
  The back end returns the handle.
- The window thread draws hand-off frames through `gpu_present_shared`, which uses
  the same letterbox and display-aspect drawing as CPU frames. The F1 overlay is
  unchanged.
- The CPU copy is kept:
  - while a PVIDEO overlay needs compositing;
  - for 16-bit and anti-aliased frames;
  - when RECOMP_FB_VA is pinned;
  - for GDI;
  - permanently after any hand-off failure.
- `RECOMP_PRESENT_ADAPTER=performance` puts the presenter on the hardware adapter
  with the most dedicated memory, the renderer's choice. On this hybrid laptop
  (Intel UHD + RTX 3070) the default adapter cannot open the renderer's shared
  texture (gpu_present_smoke_02).

Renderer (`gpu_frame`, PUNISHER_GPU_PRESENT=1):
- Only a GPU-owned (dirty) 32-bit, non-swizzled target at the flipped address is
  handed off. It is copied into a 3-slot ring, writing the oldest slot.
- The target stays protected and dirty, so a later guest CPU access still faults
  and reads back. No guest-visible memory behaviour changes.
- `[GPU PRESENT] handoff=N declined=N` reports usage.

`benchmark_checkpoint.py --d3d-present` selects the launcher's D3D11 presenter, and
`--gpu-present` adds the hand-off. Earlier timing runs used the GDI presenter, which
is not what the launcher runs.

## Evidence (private/test_evidence/gpu_present_01)

Quiet AB/BA, gate declared first (gate.json), same exe 9938c8a0, 600 frames,
`--normal-engine`:

| Run | Arm | Mean ms | p95 ms |
|---|---|---:|---:|
| gp_ab_1 | D3D11 CPU copy | 18.456 | 21.791 |
| gp_ab_2 | hand-off | 17.462 | 20.235 |
| gp_ab_3 | hand-off | 17.363 | — |
| gp_ab_4 | D3D11 CPU copy | 18.397 | — |
| gp_ab_5 | D3D11 CPU copy | 18.690 | — |
| gp_ab_6 | hand-off | 17.687 | — |

The table repeats each arm's median p95 against its first run. All values are in
gp_ab_result.json.

Result: median mean −5.38% (about 54.2 → 57.3 fps); median p95 −7.14%. Every pair
favours the hand-off; all gates pass.

Other checks:
- Window capture shows the correct frame (window_gpu.bmp).
- ctest 99/99; unittest 49/49.
- f1_menu_check (41,617 hand-offs, 0 declined, menu drawn) and runtime_check_default
  pass with the hand-off, widescreen and async defaults together.
