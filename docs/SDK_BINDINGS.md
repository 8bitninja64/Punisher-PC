# Reviewed XboxXBERecomp bindings

2026-11-17 independent-tool follow-up: corrected D3D_MakeRequestedSpace logical
argument order to MinimumSpace (stack), RequestedSpace (EAX). Register/stack
meanings in the earlier evidence were correct, but their list order was reversed.
XbSymbolDatabase flagged the discrepancy and existing caller/callee disassembly
confirms it. Noncommutative wrapper and reverse-call assertions now catch a swap.
All four SDK tests pass (2.29 s). This HLE allocator is not used by the playable
runtime; no performance change is claimed. See XBOX_TOOL_EVALUATION.md.

Baseline: fd9413d, reviewed on 2026-11-17. This work enables focused SDK probes;
it does not switch the playable executable to XboxXBERecomp.

## Evidence and corrections

`config/xbe_sdk_abi_review.json` is tied to the supplied XBE SHA-256 and pinned SDK.
All 20 originally unresolved argument maps now have callee evidence. Direct caller
windows corroborate 19; SetShaderConstantMode has a tail caller at 0x3253D2 which
clears EAX, rather than a direct call. Review the assembly as well as inferred
Ghidra parameters: nonstandard register arguments are not reliably inferred.

The scanner labeled 0x323070 D3DResource_IsBusy. Its body waits on GPU timestamps,
does not calculate a boolean, and its observed callers pass resources before
accessing them. The overlay instead binds D3DResource_BlockUntilNotBusy. Keeping
the original label would substitute a query for a wait.

CreateDevice retains behavior flags in EAX, presentation parameters on the stack,
and the device-output pointer in ECX. The first three public API arguments were
eliminated. SetRenderTargetFast retains stack color and EBX depth, with flags
eliminated. The reviewed SDK patch adds `unused` locations. They consume no stack
slots or registers; reading one traps. Host-to-guest calls discard these values.
This is not a zero-return stub. The current SDK implementations only read surviving
arguments, and their full source compiles against the resulting maps.

Recovered globals include device/object pointer, dirty flags, index data, streams,
texture states, render states and simple-state method encoding. Indexed accesses,
record strides and independent state-query/default-initialization code corroborate
the table bases. Default-state initialization at 0x325500 and the FVF shader object
at 0x32BF80 were recovered from device initialization and confirmed with Ghidra.
The SDK's upstream 5849 layout remains selected; compiling it is not proof that
every optional field has been validated against this title.

## Reproduction

Run from the repository root with the existing ClangCL SDK build:

```powershell
python scripts/prepare_shader_sdk.py
cmake --build build/sdk_clang --config Release --target xbe_recomp --parallel 2 -- /nr:false
python scripts/prepare_sdk_bindings.py --generate
cmake -S tools/xbe_sdk_probe -B build/sdk_clang
cmake --build build/sdk_clang --config Release --target sdk_abi_probe sdk_d3d_bindings --parallel 2 -- /nr:false
ctest --test-dir build/sdk_clang -C Release --output-on-failure
python scripts/audit_xbe_graphics.py --reviewed
```

The original scanner configuration stays unchanged. The private reviewed overlay,
generated code and Ghidra reports stay ignored. The ABI probe exercises the actual
SDK header and generated IMAGE_ABI table: 20 maps, four eliminated-slot traps,
four real HLE wrappers, stack cleanup, preserved registers, reverse-call argument
delivery and argument-count rejection. Its mock CallGuest records delivery only;
it does not execute game instructions. `sdk_d3d_bindings` compiles the actual D3D8
implementation to an object library, not a linked graphics application.

## Remaining integration gates

The reviewed static audit has zero unresolved ABI entries and zero missing required
CreateDevice globals. Default-state/FVF bindings are present. Full runtime execution
and rendering remain unvalidated. Code generation still reports overlapping decodes
and unsupported instructions; those are not waived by a successful bridge test.

The pinned SDK's RunCommands explicitly skips vertex-array draw methods and stops
at non-method headers; RunPushBuffer logs that fixups are not applied. The existing
Punisher port needed recorded-buffer control-flow handling, so a wholesale switch
would abandon proven functionality. Next SDK gate: a bounded recorded-command
adapter/replay with state, vertices, constants and resource ownership, compared to
the working decoder. No full-game boot loop is warranted just to rediscover these
known unsupported cases.

Meanwhile the working renderer uses the SIMD skinning helper after offline exact
comparisons and the native suite. `skinning_probe` is a bounded opportunity test,
not a game-FPS benchmark. `PUNISHER_SCALAR_SKINNING` retains a compile-time scalar
reference and non-SSE2 targets use the scalar path. Windows/MSVC is the validated
compiler; Linux floating-point behavior still needs its own validation.

The next offline gate now includes bounded indexed-command transport and execution
of the original translated fixup on synthetic records. See
RECORDED_COMMAND_REPLAY.md. This still lacks full initial state/resource ownership
and is not a replacement SDK RunCommands implementation or game boot.

The SDK D3D12 backend now links and executes synthetic clear/draw/readback tests,
including direct 32-bit recorded geometry. Its original texture cache fails a
same-frame mutation regression; the new exact-texture option passes. Details and
reproduction are in RECORDED_COMMAND_REPLAY.md. Full RunCommands state/resources,
threaded ownership and title execution remain unvalidated.
