# Bounded resident-input footprint diagnostic

Question: which layouts, draw sizes and repeated guest input values actually
reach the resident-program path? RenderDoc sees post-submission D3D resources;
the older scalar vertex recorder disables this path. Neither alone answers the
guest-address reuse question.

`capture.h` runs only in a temporary instrumented executor. It copies accepted
callbacks' already-decoded input records, original indices, deduplication mapping,
attribute descriptors, program and constants. It never rereads guest vertex
memory. A trigger arms a RAM buffer; after 512 callbacks or before exceeding
16 MiB it writes one file and stops. Errors stop explicitly, and existing output
is never overwritten. This is a bounded callback sequence, not a complete frame.

The normal runtime patch stack does **not** include this hook. The exact b73
native executable/PDB/receipt were restored after the capture. No rendering
optimization was integrated and no diagnostic timing is a performance result.

## Reproduction

Build the independent capture fixture, then verify it:

```powershell
cmake -S tools/input_footprint_probe -B build/input_footprint -G "Visual Studio 17 2022" -A x64
cmake --build build/input_footprint --config RelWithDebInfo --parallel 1 -- /nr:false
python tools/input_footprint_probe/verify.py build/input_footprint/RelWithDebInfo/input_footprint_test.exe
```

Stop on any nonzero exit. `prepare_patch.py OUTPUT` generates, but does not apply,
the explicit diagnostic executor diff and refuses unexpected/already-instrumented
source. Apply it only as a recorded temporary patch after preserving the exact
working executable/PDB/receipt. Build the native target and real compact-input
fixture; run the latter with trace/trigger paths set. Record the build with
`scripts/record_native_build.py`; include the exact capture header SHA256 under
`diagnostic_source_sha256["tools/input_footprint_probe/capture.h"]` in its receipt.

`scripts/benchmark_checkpoint.py --capture-input-footprint` requires that matching
diagnostic receipt, records diagnostic status, and rejects missing/malformed
output. Use the existing checkpoint/compact/protection/GP settings, 120 frames,
and no extra profiler. Preserve the capture, then reverse the temporary patch
and restore the working native artifacts. The public benchmark flag cannot
silently claim a capture from the ordinary executable.

Analyze an existing capture without launching the game:

```powershell
python tools/input_footprint_probe/analyze.py private/test_evidence/input_footprint_native_01/inputs.bin private/test_evidence/input_footprint_01/analysis.json
```

## Results

Evidence: `private/test_evidence/input_footprint_01` and
`private/test_evidence/input_footprint_native_01`. Diagnostic native SHA256:
`96d66098dd0a62743ac58dbdd8fc34cac1440b1238c61e2afd990c31f6946f7c`.
The run completed 120 intervals, exited cleanly and preserved the immutable
fixture. Scene00003 was reviewed: expected room/player/weapon and HUD2276/008.
No sustained-combat or complete visual-fidelity claim follows.

512 callbacks occupy 8,960,804 bytes, including 5,550,368 decoded input bytes.
There are 346,154 guest-attribute observations and 224,433 distinct canonical
physical-address/format keys. 121,721 cross-draw observations (35.16%) match
previous decoded values; zero observed repeated values differ. Current/absent
attributes account for 744 observations; no inline input or invalid source span
was observed. Four programs occur, one in 475 of the 512 callbacks.

The dominant layout has 115,198 vertices each using float3 position and float2 UV
with stride20, plus packed D3DCOLOR with stride4. Do not substitute the old
synthetic three-attribute mixture for this layout. Full draw-size counts are in
analysis.json; 48 callbacks have four unique vertices, but many other callbacks
are substantially larger. Output triangle indices are not unique vertices.

Matching decoded values establish an opportunity to investigate, **not** cache
validity: intervening writes, identical-value writes, format aliases, lifetime,
barriers and other render state were not monitored. No raw bytes were captured.
Next architectural experiment must use this actual layout/size sequence, include
ownership/invalidation costs, and preserve fallback. Do not revive the rejected
per-draw raw upload or downstream copying queue under a new name.

## Verification and format

Fixture controls cover absent trigger, 512-record completion, copied-input
ownership/mutation, refusal to overwrite, four malformed-input cases, and the
16-MiB byte bound (two maximum-sized records). The real instrumented executor
passes 15,378 callback deliveries /45,050,726,688 compared bytes with zero failures
while writing its own 512-record trace. No full native CTest rerun is claimed.

Little-endian file header: five uint32 words (magic0x31545049, version1, records,
file bytes, termination reason1=record bound/2=byte bound). Each record starts
with ten uint32 words (record bytes, primitive, mask, compact, inline, index count,
unique vertex count, stored float4 lanes, instructions, input bytes), then16x4
attribute words (offset/stride/type/size), original indices, slot mapping,
decoded float4 input bytes, instruction words and192 float4 constants. Parser
checks extents, layout and every deduplication mapping before analysis.
