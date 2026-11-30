# Bounded recorded-command replay

Baseline ea2340a. The portable decoder in `src/runtime/recorded_commands.h` is an
offline integration component; the working GPU pusher remains unchanged.

The cursor retains partial packets at PUT, incrementing/non-incrementing methods,
subchannels, one-level CALL/RETURN state and the next unconsumed address. Every
invocation has a word budget. Invalid addresses, headers, nested calls and orphan
returns stop explicitly. No resynchronization pretends that a queue completed.
An emitter that cannot process a method must return false before side effects;
the same parameter remains pending for resumption. Reads are performed just before
dispatch, so a software callback can patch a later jump without a stale predecode.

The collector owns indices, inline words and observed register values at END.
It preserves 32-bit indices and DRAW_ARRAYS starts. Unsupported subchannels,
nonzero software methods, mixed array/inline input and state changes after vertex
emission stop explicitly. Unknown initial registers remain unknown. Captured
registers are transport evidence, not a complete interpretation of NV2A state.
Resource bytes are not yet owned per draw, and the collector does not render.

## Existing capture result

The ignored historical `private/test_evidence/pb_loop_ram.bin` is the 64-MiB
physical snapshot from the original recorded-buffer loop investigation. It is not
a new capture or a current-runtime benchmark. Replaying the first submission,
0x986DB4 to 0x986DB8, consumes 387 words, 287 method parameters and two jumps. It
produces five primitive-6 strips with four indices each, covering indices 0..19.
Only 45 registers are observed: the initial graphics state is incomplete.

Replaying the second submission from 0x987500 stops at parameter 0x987504, the
software fixup method 13. This is expected. The physical snapshot lacks the
low-memory fixup record, so replay does not invent the callback result. The SDK's
current RunCommands would skip the ARRAY_ELEMENT16 operations used by these draws.

```powershell
cmake --build build/native --config RelWithDebInfo --target test_recorded_commands replay_recorded_commands --parallel 2 -- /nr:false
ctest --test-dir build/native -C RelWithDebInfo -R '^recorded_commands$' --output-on-failure
build/native/RelWithDebInfo/replay_recorded_commands.exe private/test_evidence/pb_loop_ram.bin 0x986db4 0x986db8 10000
build/native/RelWithDebInfo/replay_recorded_commands.exe private/test_evidence/pb_loop_ram.bin 0x987500 0x98750c 10000
```

The second command intentionally exits 2 with `blocked`, not success.

## Original fixup execution

`scripts/prepare_sdk_fixup.py` uses the SDK's supported analysis exclusions and
function boundaries to generate the original function at 0x321950 in isolation.
The input is hash/pin checked. No generated function body is extracted or edited.
Generation yields one function, 56 instructions, no overlapping decodes and no
unsupported instructions. A first attempt to link the full generated partition
pulled unrelated dependencies; `sdk_fixup_build.log` retains that failure. The
isolated build passes without stubbing those dependencies.

```powershell
python scripts/prepare_sdk_fixup.py
cmake -S tools/xbe_sdk_probe -B build/sdk_clang
cmake --build build/sdk_clang --config Release --target sdk_fixup_probe --parallel 2 -- /nr:false
ctest --test-dir build/sdk_clang -C Release --output-on-failure
```

The probe executes the unedited statically translated function on synthetic
records. It verifies linked records, return-jump writes, an unaligned seven-byte
copy with surrounding sentinels, completion flags, stack/callee-saved registers,
and an ordered decoder callback which patches a stale jump through the original
function. This proves more than the earlier callback wrapper mock, but does not
prove the alternative SDK's complete interrupt dispatch or title integration.

Remaining graphics gate: capture complete starting state and resource generations,
then connect decoded arrays and fixups to a renderer with reference comparisons.
Do not enable an SDK path that silently skips these commands.

## Delivery and vertex ownership (after 73449f0)

`test_recorded_delivery` links the actual patched production pusher. It compares
method triples at partial PUT boundaries over 128 deterministic streams, repeated
calls, old/new jumps, a 70,001-method yielded queue and callback mutation. The
historical first submission also matches all 287 deliveries. This comparison
excludes malformed-stream recovery and host DMA register publication.

```powershell
cmake --build build/native --config RelWithDebInfo --target test_recorded_delivery --parallel 2 -- /nr:false
ctest --test-dir build/native -C RelWithDebInfo -R '^recorded_delivery$' --output-on-failure
build/native/RelWithDebInfo/test_recorded_delivery.exe private/test_evidence/pb_loop_ram.bin 0x986db4 0x986db8
```

The raw-register JSON confirms that this historic submission contains matrices,
not vertex descriptors or complete graphics state. Do not invent those inputs.

`wide-vertex-indices.patch` adds SDK `Assemble32`, retaining the existing 16-bit API.
The probe executes the actual assembler for indices above 65535, sparse gathering,
converted layouts, ten primitive types and signed base offsets. All ten types
agree with the 16-bit API for shared representable inputs. Recorded DRAW_ARRAYS
starting at 70000 reaches the assembler intact. Impossible wide arithmetic ranges
are rejected; valid, readable guest stream/descriptor memory remains a caller
precondition, as for the original assembler.

`SdkOwnedGeometry` copies the assembled vertex/index bytes before queuing. Its
views rebind pointers after owner copies/moves; tests mutate guest buffers and
reuse assembler temporaries to verify retained geometry. This owns geometry only,
not shader constants, render state, palettes or textures. The current D3D11 path
is unchanged. The SDK's existing D3D12 upload code accepts 32-bit indices, but the
backend Draw API and recorded-command dispatch still need integration.

```powershell
python scripts/prepare_shader_sdk.py
cmake --build build/sdk_clang --config Release --target sdk_vertex_probe sdk_abi_probe sdk_fixup_probe sdk_d3d_bindings --parallel 2 -- /nr:false
ctest --test-dir build/sdk_clang -C Release --output-on-failure
```

SDK 3/3 pass; actual D3D8 source still compiles. No SDK raster output or performance
gain is claimed by these geometry tests. Preserve the initial missing-include
build and CRLF patch-application failure logs; fixes were limited to those causes.

## Actual SDK raster fixture (after 1e38a6f)

Enable the optional actual D3D12 backend target (fetches pinned ImGui source):

```powershell
python scripts/prepare_shader_sdk.py
cmake -S tools/xbe_sdk_probe -B build/sdk_clang -DPUNISHER_SDK_GPU_PROBE=ON
cmake --build build/sdk_clang --config Release --target sdk_gpu_probe --parallel 2 -- /nr:false
ctest --test-dir build/sdk_clang -C Release --output-on-failure
```

`sdk_gpu_probe` uses a hidden window, fixed synthetic guest memory and real SDK
D3D12/shader/texture code. The direct Draw32 extension passes decoded arrays above
65535 through the same draw pipeline as the original API. It verifies all 4096
pixels of ordinary/wide triangle coverage and changes source vertices/indices
before GPU completion to verify upload ownership. ThreadedBackend deliberately
returns unsupported for Draw32; its asynchronous capture is not yet integrated.

The first queued texture-mutation test fails under the original frame-only cache.
`zzz-exact-texture-validation.patch` adds PUNISHER_SDK_EXACT_TEXTURES. The fixture
enables it: every guest texture and P8 palette is compared exactly per draw, with
changed texture bytes owned through upload. Tests cover hinted/unhinted changes,
a four-byte edit outside all 64 signature samples in a 256-KiB texture, and palette
edits. The reference negative control still fails as expected:

```powershell
build/sdk_clang/Release/sdk_gpu_probe.exe --reference-textures
```

That command intentionally exits 1 at the mutation check. Exact mode, GPU LESS /
EQUAL depth and the three prior SDK probes all pass (4/4, 2.29 seconds). The actual
adapter is NVIDIA GeForce RTX 3070 Laptop GPU. This is not a full-frame Punisher
comparison, full resource/target synchronization proof, or performance result.
