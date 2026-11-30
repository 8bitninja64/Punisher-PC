# Raw snapshots inside programmable batches

Isolated experiment, no production registration. The new hypothesis is to remove
CPU attribute expansion and its second ownership copy while retaining four-state
GPU batching. Unlike the rejected owned-input atlas, this path does no hashing,
version lookup or cross-draw cache. Each submission immediately owns 24 source
bytes per unique vertex plus a four-byte constant-record index. The shader decodes
position/color/UV. Both arms batch the same constants and preserve equal-record
reuse; the control expands inputs through the actual extracted `fetch_attr`.

The generator copies the existing program batch fixture with exact anchor checks;
it does not modify that fixture, the runtime, or generated title code. Input data
comes from the retained 477-callback split-stream corpus, with actual programs and
constants. A 1 MiB buffer is explicit on both arms because the historical isolated
16 MiB stream-output discrepancy is unresolved. This is not a native frame replay.

Qualification checks every output component under the existing abs1e-4 + rel2e-5
bound, source reconstruction, borrowed input/constant mutation, freshly changed
input, wrong-state and stale-input negative controls. Timing includes CPU decode
or raw gathering, ownership, constant/index copies, uploads, draw submission and
real event completion. Output readback/comparison is outside both timing windows.
Thread CPU and cycles are separate from total wall; they are not GPU durations.

Predeclared feasibility gate: qualification passes and all four alternating-order
pairs have lower complete wall time than the decoded **batched** control. A pass
only justifies an actual-renderer boundary prototype. The fixture omits guest
attribute eligibility checks, pixel/texture boundaries and guest completion
frequency; it cannot justify integration or an FPS claim. A failure closes this
mechanism without a title run or unchanged repeat.

```powershell
cmake -S tools/raw_program_batch -B build/raw_program_batch -G 'Visual Studio 17 2022' -A x64
cmake --build build/raw_program_batch --config RelWithDebInfo --parallel 1 -- /nr:false
```

Run with unrelated PUNISHER_/RECOMP_ variables cleared and only
`PUNISHER_GPU_SMALL_VERTEX_BUFFER=1`. Pass the existing private
`owned_input_gpu_01/workload.bin` and `programs.bin`; retain stdout/stderr and exact
source/binary hashes in a fresh private evidence directory. Bound execution to
120 seconds and do not run a game, GPU fixture, capture or build concurrently.

## Result and diagnostic follow-up

`raw_program_batch_01` stopped before timing because raw records changed logical
batch capacity under the 1 MiB fixture limit. Version02 fixes both arms to the
same vertex capacity and produces 31 draws per sequence. All 5,632,032 output
components and mutation controls pass. The complete-wall gate fails (2/4 pairs
improve); CPU cycles fall in all four pairs, but that is not acceptance. No native
trial or integration follows this result.

The separate `raw_program_batch_diagnostic_01` explains why further math tuning
would be premature. Timestamped raw draws take 0.496–0.509 ms versus decoded
0.737–0.754 ms, excluding CPU submission. Those four diagnostic passes do not
reproduce the long wait. A query-free phase diagnostic then reproduces it on both
arms: eight sequences spend 94.14 ms (decoded) /112.25 ms (raw) in completion in
the first pair, versus 4.63–8.23 ms later. Raw submission is consistently lower
(11.41–13.29 ms versus24.48–30.88 ms per eight sequences). These are separate runs,
not additive timing scopes or a revised performance gate. GPU timestamp intervals
do not measure queue-start latency or host scheduling delays.

Both diagnostics preserve the original first-logical-CPU affinity. The next
unanswered question is whether that fixture affinity and completion polling cause
the intermittent wait, or whether driver/GPU queue latency does. Do not integrate,
retry the unchanged timing, or label it a GPU decode regression. Use a bounded
scheduling control with the same output/completion contract before making another
architecture decision. Production remains unchanged.

`--diagnostic` emits four CPU/GPU phase observations with timestamp queries;
`--wall-diagnostic` emits eight-sequence AB/BA phase observations without GPU
queries. Neither diagnostic mode is a performance acceptance run. Query errors,
disjoint clocks, missing completion, or mismatched outputs fail explicitly.

## Affinity control and actual-renderer prototype

`raw_batch_affinity_01` executes 256 sequences in unpinned/pinned/pinned/unpinned
blocks. Every output comparison passes. Fourteen waits exceed 5 ms in the first
unpinned block; none do in the other blocks, including the final unpinned block.
Pinning is therefore not the sole cause. This reproduces the type of intermittent
completion behavior already documented in `tools/direct_submit_probe`; it does
not establish whether a particular delay is driver, GPU queue or host scheduling.
Do not repeat the unchanged offline timing or infer a production polling fix.

The original performance gate remains failed. The decision to build a copied
renderer is a **correctness/applicability investigation**, not a declaration that
the synthetic performance gate passed. Removing host expansion still has a
specific mechanism and measured submission evidence, but only an end-to-end
native comparison can establish a game benefit after the producer is qualified.

`prepare_renderer.py` adds an isolated raw pointer to a copied program-batch ABI,
owns 24-byte inputs immediately, adds the constant index, and uses a distinct
shader-cache key and 28-byte layout. Mixed raw/decoded inputs must flush. All
normal `draw` validation, target/texture mutation, alias handling and completion
remain in the copied renderer. The fixture includes raw, decoded and mixed
submission, borrowed source/constant destruction, invalid indices/counts,
texture mutation through physical/tiled aliases and host I/O, implicit CPU
readback, constant capacity/reuse, program/geometry/target changes, completion
tickets and a deliberately wrong state index. Existing renderer/alias tests also
run. Mixed-layout assertions require zero merges and eight flushes for eight
alternating draws; they do not skip these boundaries.

```powershell
cmake -S tools/raw_program_batch/renderer -B build/raw_program_renderer -G 'Visual Studio 17 2022' -A x64
cmake --build build/raw_program_renderer --config RelWithDebInfo --parallel 1 -- /nr:false
ctest --test-dir build/raw_program_renderer -C RelWithDebInfo --output-on-failure
```

No native game/runtime API is changed. The real executor still requires a guarded
raw snapshot path with exact eligibility, bounds, read order, index mapping and
fallback tests. Renderer qualification alone does not establish that producer or
its performance. No new game capture was used.

## Actual executor snapshot producer

`prepare_executor.py` copies the current executor and enables the experiment only
with `PUNISHER_RAW_PROGRAM=1`, compact consumer capability, mask7, physical arrays,
and the exact float3/D3DCOLOR/float2 formats with nonzero strides. Other layouts,
inline/current attributes and masks retain the original path. The existing index
hash map and triangle expansion remain unchanged. Each newly encountered vertex
copies position, color and UV in the original attribute order, with independent
64-bit bounds checks. Missing/out-of-range attributes encode the original defaults
(including alpha one). No guest bytes are cached across submissions.

```powershell
cmake -S tools/raw_program_batch/executor -B build/raw_program_executor -G 'Visual Studio 17 2022' -A x64
cmake --build build/raw_program_executor --config RelWithDebInfo --parallel 1 -- /nr:false
ctest --test-dir build/raw_program_executor -C RelWithDebInfo --output-on-failure
```

`raw_program_executor_01` final3/3 pass11.73s. The reference and candidate corpus
digests match; each runs16,009 callbacks, candidate210 raw handoffs. Coverage
includes changing bytes, unsupported formats, inline/current fallback, full21844
vertex strips/fans, hash collisions, overlapping unaligned streams and rejected
raw handoff followed by observable software rendering.65,753 guarded comparisons
cover physical/alias boundaries, overflow and special float bit patterns. The
guard test decodes snapshots back to floats for exact comparison; it does not
establish additional GPU behavior for those special values.

Producer and renderer remain separate isolated fixtures. Their copied ABI agrees,
but native connection, admission, visual validation and complete mean/p95 benefit
remain unverified. The failed original synthetic speed gate is not relabeled as a
pass. No normal runtime source or launcher change is made here.

## Completed native comparison (2026-11-19)

2026-11-19 handoff: Raw-program native candidate10972fe4 completed quiet same-executable600-frame AB/BA comparisons: mean29.294631->26.886665ms and29.460580->26.537572ms; p9533.766745->30.339325ms and35.375320->31.100735ms. Both gates pass, clean exits and unchanged fixtures; four gameplay scenes reviewed. This is short-checkpoint evidence (~37-38FPS), not sustained60FPS. Full candidate suite, comparison to normal9070 and active-input qualification remain pending; normal binary not promoted. See docs/HANDOFF_2026-11-19.md.
