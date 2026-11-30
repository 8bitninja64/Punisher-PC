# Local framework changes

Base: the XboxRecomp commit in dependencies.json. Apply with `python scripts/apply_framework_patches.py` before generation/build. The script refuses another base and preserves already-applied changes. No generated game code appears in these patches.

- `cache-volume-geometry.patch`: retain cache-volume identity alongside guest handles, report allocation units requested by XBE init bits for exact Partition3–5 volume paths, rescale allocation counts, preserve metadata on duplicate and clear it on close/reuse. Other queries retain upstream behavior. The helper lives in src/runtime/cache_geometry.h and CMake supplies that include directory. This is a guest volume description only; no host volume is dismounted or formatted. Alias paths are not yet covered. Integration evidence: native_cache_geometry.log passes the previously failing mount check.
- `sign-flag-join.patch`: let the existing per-edge condition evaluator handle a flag consumer when an earlier join retained only zero-flag information. Otherwise a JNS after different ADD operands used the unassigned `_flags` fallback and could loop forever. Synthetic test fails before and passes after; 21 existing flag tests and native synthetic execution pass. Always regenerate; never patch generated game C.

Upstream files retain the licenses in external/xboxrecomp/LICENSE and NOTICE. These changes are local only; no upstream contribution or publication has occurred.

`dynamic-semaphore-target.patch` adds an optional resolver for dynamically allocated completion words. The hash-gated project host validates the target before actual GPU release commands write it. It does not manufacture completion or replace guest routines. Configuration occurs before the GPU worker starts.

The GPU patch also exposes a software-method handler. The project handles verified method 5 by signaling its guest event after command consumption, using guest-event-signal.patch. Other methods retain the upstream implementation/unhandled reporting.

interrupt-control.patch lifts CLI/STI and connects POPFD mask restoration to src/runtime/cpu_interrupts.c. GPU, APU and OHCI ISR invocation uses the corresponding nonblocking interrupt guard. Tests cover mask nesting/idempotence and flag round trips. Exact STI shadow timing remains outside the verified scope.

suspended-worker.patch preserves the low-byte CreateSuspended argument of PsCreateSystemThreadEx through the host spawn helpers. It prevents Bink's mission worker from reading its event handles before the creator initializes them. The normal NtResumeThread bridge resumes the real host thread; no wait is bypassed.

pushbuffer-yield.patch retains pending DMA commands when a bounded scan yields. The device poller resumes a nonempty queue without requiring a new PUT and preserves the walker's actual GET. Synthetic self-jump and 70,001-command regressions fail against upstream and pass with the patch. Integration confirms pending work is retained; it exposes a persistent recorded-buffer jump cycle and does not yet restore advancing gameplay frames.

`zzzzzzzzzzz-dependent-texture-input.patch` preserves SET_SHADER_OTHER_STAGE_INPUT (0x1E78) in combiner state for dependent texture reads. The project D3D11 backend implements AR/GB operations; the software stage evaluator remains limited to its existing modes.

`zzzzzzzzzzzz-image-copy-dispatch.patch` exposes a non-3D subchannel hook and completion entry point. The hash-gated project supplies the observed XDK image-copy object bindings and SRCCOPY behavior in src/runtime/image_blit.c. Unregistered clients retain upstream dispatch.

`zzzzzzzzzzzzzz-resident-program-draw.patch` adds an optional, rejectable programmable
batch callback. Context-writing shaders, fog-enabled draws, unsupported primitives,
oversized batches and active vertex capture retain CPU execution. Program/state/input
pointers are borrowed only during the synchronous callback; completion/fence semantics
are unchanged. `zzzzzzzzzzzzzzz-resident-indexed-inputs.patch` preserves triangle-list,
strip and fan ordering while reusing immutable input indices and fetching only referenced
attributes. `zzzzzzzzzzzzzzzz-resident-queue-order.patch` drains preceding software
work without prematurely submitting each resident draw. Scan, semaphore, flip and
explicit completion callbacks still submit/finish the owned queue. These bring the
XboxRecomp stack to 29 patches.

The separate `XboxXBERecomp/msvc-hash-portability.patch`, applied by
`scripts/prepare_shader_sdk.py`, replaces unavailable native-MSVC `unsigned __int128`
multiplication with `_umul128` for the same low-XOR-high hash operation. Clang keeps
the upstream implementation. No shader semantics are changed by that patch. The native
renderer links the pinned generator with a project-owned IO/compatibility adapter;
the upstream MIT notice is retained in `third_party/XboxXBERecomp-LICENSE`.

`zzzzzzzzzzzzzzzzz-contiguous-alias-catalog.patch` exposes the verified contiguous
section handle and both consumer views for a renderer-owned private mapping.
`zzzzzzzzzzzzzzzzzz-contiguous-host-access.patch` notifies an optional observer
before Windows file I/O or guest memory protection changes. The renderer retires
those ranges permanently to eager handling. These bring the runtime stack to 31.

`zzzzzzzzzzzzzzzzzzz-contiguous-protection-access.patch` retires ranges before
MmSetAddressProtect and MmQueryAddressProtect so instrumentation cannot overwrite
guest protection or become a guest-visible protection answer (32 runtime patches).

## SDK eliminated arguments

`XboxXBERecomp/unused-ltcg-arguments.patch` extends the pinned MIT SDK's ABI parser
and argument bridge with `unused` locations for arguments eliminated by LTCG.
Reads trap instead of fabricating a value; reverse calls discard those slots and
stack cleanup counts only real stack arguments. Applied by
`scripts/prepare_shader_sdk.py` through the checked patch-stack mechanism. See
`docs/SDK_BINDINGS.md` and `tests/test_sdk_abi.cpp` for evidence and validation.

`zzzzzzzzzzzzzzzzzzzz-host-io-leases.patch` (33rd runtime patch) brackets native
file reads/writes with begin/completed/pending notifications, preserving native
error results. Without a lease observer it retains permanent host retirement.
Only experimental texture tracking registers the balanced observer; pending I/O
and guest protection exclusions remain permanent. No checkpoint gain established.

`XboxXBERecomp/wide-vertex-indices.patch` adds Assemble32 for recorded array
indices without narrowing; the original 16-bit API remains. Applied with the
same checked SDK workflow. Actual assembler tests cover all ten primitive types,
large/sparse indices and signed offsets; backend dispatch integration remains.

`XboxXBERecomp/zz-wide-backend-draw.patch` routes a direct Draw32 call through the
existing D3D12 pipeline; unimplemented threaded backends return unsupported.
`XboxXBERecomp/zzz-exact-texture-validation.patch` adds opt-in exact per-draw guest
texture/palette snapshots. The GPU fixture demonstrates the original frame-only
cache failure and the fix, including localized large-texture and P8 edits. These
five SDK patches apply through prepare_shader_sdk.py; no game runtime switch.

`zzzzzzzzzzzzzzzzzzzzz-protection-leases.patch` (34th runtime patch) routes
MmQueryAddressProtect, MmSetAddressProtect and NtProtectVirtualMemory through
the project-owned `host_protection.h` helpers. PUNISHER_PROTECTION_LEASES opts
into balanced synchronous access windows. The default keeps permanent retirement.
Windows results, errors and requested protections are preserved; texture rearming
still requires both aliases to be RW and a fresh exact comparison. Pending I/O
remains permanently excluded. Real API, concurrent-query and five-way full-memory
fixtures pass; see CPU_ACCESS_TRACKING.md for scope and integration evidence.

Runtime patches 35 (`flip-only-capture`) and 36 (`cached-program-options`) restrict
configured screenshots to completed flips and cache process-start programmable
capture/near-clip settings. Dynamic capture trigger behavior remains intact.
Their fixtures cover trigger removal, legacy capture and scalar capture fallback.

`zzzzzzzzzzzzzzzzzzzzzzzz-reuse-lit-skin-position.patch` (37th runtime patch) reuses
the same vertex's eye-space position and weights for lighting. It preserves
unskinned lighting's implicit w=1. `PUNISHER_FFP_LIGHTING_REFERENCE` is a compile-time
test control for the original calculations; there is no cross-vertex/draw cache.
Hand-derived colors and full-byte corpus comparisons cover all skin modes and
ordinary/flipped normals. See RENDERER_UPLOAD_DIAGNOSTICS.md for measured scope.

`zzzzzzzzzzzzzzzzzzzzzzzzz-overlapping-function-boundaries.patch` (38th framework
patch) prevents an entry inside another instruction from truncating that original
function body. Both entry candidates remain supported. Synthetic negative controls,
157 disassembler tests, independently checked original routines and 47 native tests
validate the change. See TRANSLATION_BOUNDARIES.md for the supported regeneration
and the two corrected parent routines. No generated C is edited by hand.

`zzzzzzzzzzzzzzzzzzzzzzzzzz-keyboard-button-taps.patch` (39th framework patch)
adds an opt-in Windows minimum for keyboard buttons so a window-pump down/up pair
cannot vanish between polls. The launcher selects 50 ms; upstream default remains
zero. Stick directions, physical controllers and focus-loss clearing retain their
behavior. Deterministic old/fixed controls and the original mapping suites cover
the change. See KEYBOARD_INPUT.md.

Runtime patches 40 (`gp-device-extension`) and 41 (`gp-mmio-mapping`) add guarded
hooks for the project GP core and opt-in GP aperture trapping. The APU lock
serializes CPU memory/register operations with DSP frames. Idle command work
does not depend on the voice front end, and the old synthetic acknowledgement
is disabled when the real core is active. The default remains the legacy audio
path. Source/build/license details and native original-reference comparisons are
in AUDIO_GP_RUNTIME.md. No generated title code or DSP donor files are patched.

Runtime patch 50 (`bump-mapping-state`) records the stage-1/2/3 NV097 matrix
registers in canonical 00/01/10/11 order and supplies unsigned-input 2D mode 6
to the scalar raster path. Stage-zero writes are discarded. The project D3D11
renderer uses the owned combiner state and independently implements the pixel
operation; exact invalid-operation stops remain. See docs/BUMP_MAPPING.md.

Runtime patch 53 (`tsc-initialization-once`) publishes the scaled RDTSC frequency
and origin through Windows once initialization, preventing partial initialization
from being observed across threads. Rate and pacing remain unchanged. A forced
old-code interleaving returns a large timestamp then zero; the fixed control and
independently bracketed real-clock controls pass. See GUEST_CLOCK_INITIALIZATION.md.

`zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-host-path-override.patch` adds an
optional `g_xbox_host_path_override` callback (NULL by default) that sees the host
path a drive/device rule produced and may replace it. Partition images and
unrecognised paths do not reach it. The project uses it only for the opt-in
read-only asset overlay (src/patches/uncensored/asset_overlay.c), which redirects
exactly `\Device\CdRom0\data\tables.vpp`. See docs/UNCENSOR_GORE_TABLES.md.

`zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-ac97-trap-linux-x86-64.patch` arms the AC'97
bus-master write trap on Linux x86-64 too (the POSIX handler already supported it; only
the arming guard said arm64). Without it the Linux build spins in DirectSound's channel
reset. Windows code is unchanged. See docs/LINUX_PORT_PLAN.md.

`zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-fb-overlay-hooks.patch` adds optional
`g_fb_overlay_init/draw/wndproc` callbacks (NULL by default) to the D3D11 presenter and the
window procedure, so a project can draw an overlay before Present and take window messages
first (never WM_CLOSE/WM_DESTROY). Used by the in-game F1 menu; see docs/F1_MENU.md.

`zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-async-semaphore-release.patch` adds an
optional semaphore publisher and a device-poller idle hook. A publisher that returns
nonzero takes a BACK_END_WRITE_SEMAPHORE_RELEASE (address, value) and writes it later, in
order, only after a real GPU completion; zero keeps the synchronous finish-then-write
path. Unregistered clients keep upstream behaviour. Used by the D3D11 renderer under
PUNISHER_ASYNC_SEMAPHORE; see docs/ASYNC_SEMAPHORE.md.

`zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-display-aspect.patch` adds
RECOMP_DISPLAY_ASPECT=W:H (src/video/display_aspect.h): the D3D11 and GDI presenters
letterbox to that shape, the window opens at it, and the SDL presenter uses it as its
logical size. Unset, behaviour is unchanged. Used for the game's anamorphic 16:9 mode;
see docs/WIDESCREEN.md.

`zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-gpu-frame-handoff.patch` adds
`g_fb_gpu_frame`: at a flip, a back end may hand the window a shared keyed-mutex texture
holding the finished frame instead of the CPU copying guest memory. The window draws it
through `gpu_present_shared`. RECOMP_PRESENT_ADAPTER=performance puts the presenter on
the adapter with the most dedicated memory, so it can share with the renderer. Every
fallback keeps the CPU copy; see docs/GPU_PRESENT.md.

`zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-scaled-handoff-frames.patch` lets
the D3D11 window accept a GPU hand-off frame that is an integer multiple of the guest
frame (a back end rendering above the guest resolution). The window resizes its frame
texture; the display aspect still follows the guest frame. See docs/RENDER_SCALE.md.

`zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-decode-hot-paths.patch` adds exact cheaper forms of the executor's per-draw work behind PUNISHER_DECODE_FAST=1: bit-test finite checks, per-batch triangle setup and attribute selection, and epoch-tagged program de-duplication. PUNISHER_DECODE_VERIFY=1 runs both forms and stops on any difference. Unset, the original forms run. See docs/DECODE_FAST.md.

`zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-decode-hot-paths-2.patch` adds the second set of exact forms behind PUNISHER_DECODE_FAST=2: the software depth-buffer clear is applied at the buffer's next use, and per-batch attribute readers replace per-read fetch_attr setup. Verify mode compares every fetch. See docs/DECODE_FAST.md.

`zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-pb-ring-anchor.patch` is diagnostic only and inert unless set: RECOMP_PB_RING_DEVICE=<VA of the XDK D3D device pointer> (0x32E928 here) reads the ring bounds and reports the ring departure word as DMA_GET while the walk is in a jumped-to static pushbuffer (RECOMP_PB_RING_ANCHOR=0 keeps the bounds without it); RECOMP_PB_STATIC_STALL_MS / _EVERY stall the walk at ring departures to reproduce the vsync-off desync. The anchor did not prevent that desync and is not used by the launcher. See docs/BLOCKERS.md.

`zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-runpb-return.patch` fixes the vsync-off desync. With RECOMP_PB_RING_DEVICE set, the walk counts where each static pushbuffer entered by a ring JUMP returns. XDK RunPushBuffer always returns to the ring word after the jump, or after the 5-word fixup record it may place there. A block whose own return jump says otherwise was re-patched for a later run: busy buffers defer the patch to a 64-slot record table that is reused without waiting. RECOMP_PB_RUNPB_RETURN=1 returns to RunPushBuffer's return instead. The launcher sets both with --guest-vsync-off. See docs/BLOCKERS.md and docs/GUEST_VSYNC.md.

`zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-backend-deferred-present-report.patch` lets a back end that runs its work on its own thread take over the flip present (present sync plus window hand-off) and the GET_REPORT / CLEAR_REPORT_VALUE writes, so they keep that thread's order. Inert unless `nv2a_backend_register_deferred_present` / `nv2a_backend_register_report` are called. Only the experimental render worker uses them (docs/RENDER_WORKER.md).

`zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-gpu-fog.patch` lets a back end compute the fog unit itself. `nv2a_backend_set_gpu_fog(1)` stops the resident programmable and fixed-function paths from rejecting fogged draws, and `Nv2aRenderState` carries SET_FOG_ENABLE/MODE/PARAMS (zero unless enabled). Without the call, fogged draws still fall back to the CPU transform as upstream. The D3D11 renderer enables it under PUNISHER_GPU_FOG=1 (launcher default; `--cpu-fog` rolls back). See docs/GPU_FOG.md.

`zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-pb-split-stats.patch` is diagnostic only and inert unless set: RECOMP_PB_SPLIT_STATS=1 (with RECOMP_PB_RING_DEVICE) reports every 5 s the host time, words and draws the walk spends consuming method parameters in the D3D ring versus jumped-to static pushbuffers, departures, distinct blocks, and every 30 s the top methods by time per region. See docs/D3D_SPLIT.md.

`zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-draw-merge.patch` adds RECOMP_DRAW_MERGE=1: consecutive draws with no state change between them (only BEGIN_END, index pushes and unchanged vertex array registers) are converted to their triangle lists and drawn as one batch before the next state change; a merged batch the resident paths refuse is replayed draw by draw. RECOMP_DRAW_MERGE_VERIFY=1 stops if drawing state changed while a batch was pending. The launcher enables it by default (--no-draw-merge rolls back). The pb-split-stats patch also reports per-draw repeat and mergeability statistics ([PB SPLIT DRAW]). See docs/DRAW_MERGE.md.

`zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-apu-env-cache.patch` makes the APU MMIO fault handler read RECOMP_APU_TRACE once instead of calling getenv on every access. The game thread spent about 8% of its time in that getenv; the AB/BA (private/test_evidence/apu_env_01) gives -11.3% active frame time. RECOMP_APU_ENV_CACHE=0 restores the per-access lookup (reference).

`zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-fixed-no-lights.patch` adds two opt-in switches. RECOMP_REJECT_STATS=1 (diagnostic) lists the draws the resident GPU paths refused, grouped by the state their checks read. RECOMP_FIXED_NO_LIGHTS=1 lets lit fixed-function draws with no light enabled (SET_LIGHT_ENABLE_MASK 0, ambient only; the same colour as lit_color) take the resident path. Not a default: the multi-level AB/BA failed its gate. See docs/LEVEL_SURVEY.md.
