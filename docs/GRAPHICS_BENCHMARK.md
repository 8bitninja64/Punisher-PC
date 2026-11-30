# Checkpoint benchmark and graphics feasibility

## Reproduce the checkpoint measurement

Build the native probe after running `python scripts/prepare_native_probe.py`.
Initialize a fixture once with `python scripts/benchmark_checkpoint.py --init-fixture`.
This copies the current host save/cache files, excludes runtime partition images,
and records their hashes. It refuses to overwrite an existing fixture.

Run `python scripts/benchmark_checkpoint.py --name UNIQUE_RUN_NAME`.
Every run gets a fresh save directory. Do not run other builds, tests or games
during performance measurements. The script loads and pauses the saved section-2
checkpoint using bounded input timings, requests a fresh complete BMP at 90 seconds,
then measures 180 completed guest-flip intervals after 95 seconds. These are minimum
times: the harness now waits for the final PAD delivery event, two seconds of
settling before capture, then five seconds after capture before measurement. The
controller clock starts at the first USB poll, not process launch. It exits after
measurement, or fails after a bounded timeout. No combat or manual navigation is needed.

Review `private/test_evidence/UNIQUE_RUN_NAME/report.json` and the named
`measurement_scene_capture`. `scene_verified` deliberately remains false: successful
timing alone cannot prove that timed input selected the expected scene. Keep a separate
review record with the image hash. The input sequence can become invalid as startup
timing changes. Paused checkpoint images are not guaranteed pixel-identical because
simulation runs before the pause. This is a repeatable scene workload, not deterministic
graphics replay, nor an unpaused gameplay-speed test.

`--unpaused` sends B (the menu's Back to Game action) at 92 seconds, requests the
fresh scene at 105 seconds and starts measurement after 110 seconds. It retains isolated saves and the same
bounded exit. This is an idle simulation/rendering window, without navigation or
combat; verify that the fresh image actually shows the unpaused checkpoint.
Completed flips do not prove simulation speed, mission coverage or audio fidelity.
`--disable-identity-tail` selects the original combiner interpreter for a controlled
same-executable comparison. `--renderdoc DLL` is diagnostic capture only and
must not be compared with quiet throughput; see RENDERER_UPLOAD_DIAGNOSTICS.md.

`--smoke-inputs` implies unpaused mode and adds short movement/look commands and
two trigger presses before capture. It is a functional check with a changed scene,
not a timing comparison. `--audio-host` enables existing XAudio2 queue/clock
diagnostics; they do not prove audible fidelity. The first input smoke was rejected
because its screenshot preceded firing: final script time 101 s corresponded to
process time ~108 s. The corrected gate captures after delivery and confirms ammo
008 -> 006. A synthetic delayed-clock regression covers that scheduling error.

The report identifies executable, source files, XBE, fixture and environment. Metrics
include median/p95 frame interval, throughput, main/GPU-worker/process CPU time and
texture-validation/readback byte counts. GPU-worker CPU time is not GPU execution time.
Byte counts describe instrumented renderer operations, not total memory-bus traffic.
CSV rows accumulate in memory and are written after measurement. `--profile` enables
additional diagnostics and must be compared separately from quiet runs.
`--sample-fast` implies `--profile` and samples the busiest thread every 200 ms,
refreshing thread CPU rankings roughly every ten seconds. It remains diagnostic;
neither its timing nor its sample counts are a quiet throughput result.
`--sample-buffered` instead captures the actual rendering worker only during the
measurement window, keeping raw stacks in memory until collection ends. It marks
the report diagnostic without enabling the detailed per-draw profiling timers.
Resolve stacks offline against the exact executable/PDB with
`scripts/summarize_cpu_capture.py`; see BUFFERED_CPU_CAPTURE.md for controls and
limits. Wait stacks count toward wall time, not CPU utilization.

## First evidence, 2026-11-17

Both `checkpoint_bench_01` and `checkpoint_bench_02` complete 180 intervals, exit 0,
preserve fixture hashes and report no strict faults. Images show the paused section-2
entry with score 2276 and eight pistol rounds.

| Run | Median ms | p95 ms | Mean throughput |
| --- | ---: | ---: | ---: |
| 01 | 78.007 | 83.721 | 12.693 fps |
| 02 | 78.753 | 86.073 | 12.568 fps |

Run 01 used an earlier capture selector that could accept startup images; its last
capture was manually inspected. Run 02 requires a complete BMP modified after its
trigger. Both preceded addition of per-source hashes; executable and tracked diff
hashes are present. These are initial repeatability observations, not a speedup claim.
Run 02 validates about 43.34 GB of texture bytes and reads back 3.66 GB over 180 frames.
Full texture comparisons remain enabled for correctness.

Validation: `python -m unittest discover -s tests -p test_checkpoint_benchmark.py`
passes three tests for stale/partial captures, timing aggregation/rejection and fixture
change detection. `ctest --test-dir build/native -C RelWithDebInfo --output-on-failure`
passes all 21 native tests (20.30 seconds). Build evidence: `benchmark_build.log`.

## Alternative runtime decision

`python scripts/audit_xbe_graphics.py` produces a hashed static audit under
`private/analysis/xbe_sdk/graphics_audit.json`. Local SDK revision is
`cc9edda3a821a4204dc28783f429b88a27ade4f9`.

| Area | Evidence | Consequence |
| --- | --- | --- |
| Device creation | Five required D3D data bindings missing; CreateDevice ABI unresolved | Cannot honestly attempt a functional HLE graphics boot yet |
| ABI configuration | 20 unresolved ABI arrays; 121 zero symbol candidates | Missing candidates are not all proven reachable; do not guess arguments or replace them with success stubs |
| Recorded buffers | RunPushBuffer explicitly does not apply fixups | Migration would need this behavior implemented and verified |
| Pushed array draws | RunCommands logs that array draws are not run | Existing title command execution cannot simply be replaced |
| Command control flow | Walk/RunCommands stop on non-method headers | Must audit nested control flow against our recorded-buffer fixtures |
| Shader generation | Standalone NV2A program and fixed-function HLSL generation | Narrow reuse is feasible to investigate without runtime migration |

The two pushbuffer limitations also exist in the
[SDK revision used by Tenchu RFD](https://github.com/TGP482/XboxXBERecomp/blob/0fd00442660573dc342b41c11c6574318f0e8698/runtime/xdk/d3d8.cpp#L1434).
This is a source assessment of these revisions, not a claim about all future versions.
The audit stops at concrete prerequisites rather than spending time resolving optional
API candidates or attempting a boot with knowingly incomplete bindings.

## Isolated shader prototype

Configure with `cmake -S tools/xbe_shader_probe -B build/xbe_shader_probe -G "Visual Studio 17 2022" -T ClangCL -A x64`,
then build with `cmake --build build/xbe_shader_probe --config Release --parallel 2 -- /nr:false`.
Run the executable from a private evidence directory: it writes generated HLSL there.
It links the unmodified MIT-licensed SDK shader generator; nothing is imported into
the game's default renderer. Existing SDK LICENSE retains TGP482 attribution.

Clang 19.1.5 builds the standalone generator. D3DCompile accepts three synthetic cases:
MOV oPos,v0, ordinary fixed-function transform and pretransformed vertices, producing
3208/3540/3344-byte shaders. Evidence: `private/test_evidence/xbe_shader_probe/compile.log`.
This proves build/compiler compatibility only, not GPU execution or numerical fidelity.

Next: capture vertex-program inputs, constants, microcode and CPU-reference outputs at
the transform boundary; replay those offline against GPU stream-output results. Preserve
context-writing programs and unsupported states on the CPU until explicitly verified.
The current backend receives already transformed vertices, so shader substitution at
its draw callback alone cannot remove CPU transformation. Fixed-function skinning must
retain our verified multi-matrix behavior; the synthetic fixed shader is not a replacement.

## Captured vertex replay, 2026-11-17

One bounded run, `vertex_corpus_01`, loads the isolated checkpoint and collects 32
vertices from four distinct programs. Its screenshot confirms the paused section-2
view. Command: `python scripts/benchmark_checkpoint.py --name vertex_corpus_01 --capture-vertices --frames 30`.
Capture runs are diagnostics, not timing baselines. No combat or manual playthrough
was performed. The capture uses reviewed patch 26, `zzzzzzzzzzzzz-vertex-corpus.patch`.

Each private 5648-byte little-endian record contains magic/version `VSC2`, start slot,
context flag, instruction count, all 136 program slots, 192 constants, 16 decoded
float4 input attributes and eight float4 CPU outputs. It samples at most eight vertices
per program hash and 32 hashes after a file trigger. Context-writing programs are
excluded; captured constants therefore remain equal to their pre-execution values.
No state, index ordering or game logic is changed. These are decoded attribute records,
not original byte-format vertex buffers or complete draw/frame captures. Fixed-function
skinning, textures, indices, clipping and raster output are outside this corpus.

Build `tools/xbe_shader_probe` as above, then run:

```
python scripts/replay_vertex_corpus.py --name vertex_verified_hardware --fields
python scripts/replay_vertex_corpus.py --name vertex_verified_warp --warp
```

Use new output names for subsequent runs; existing evidence is never overwritten.
The runner validates record sizes, bounds and terminators, hashes the executable,
records, adapter source and patch, clears inherited diagnostic settings, and imposes
a 120-second timeout. It launches only the offline comparison tool, not the game.
`--batch` adds synthetic repeated-input timings. Private generated HLSL stays with
the evidence. The external shader SDK remains unchanged and separately licensed MIT.

The comparison adapter retains upstream instruction generation and replaces its IO
wrapper/epilogue to expose raw NV2A outputs through a compute UAV. This avoids mixing
instruction comparison with the SDK's viewport conversion, fog factor and raster policy.
An explicit compatibility adjustment initializes unwritten secondary-color alpha to one,
matching our interpreter. The unadjusted experiment failed 24/32 vertices on that
component (`vertex_gpu_01.log`); that failure is retained.

Both CPU interpreters reproduce all 32 captured outputs bit-for-bit. Hardware (Intel,
vendor 32902/device 39876) passes all 1024 output components at absolute tolerance
0.0001 plus relative tolerance 0.00002. Maximum XY error is 0.0000610352 pixels;
maximum raw-depth error is 2 depth units, other-output error 0.00000190735. WARP is
bit-identical on all outputs. Reports: `vertex_verified_hardware/report.json` and
`vertex_verified_warp/report.json`. Passing this tolerance does not prove depth-test,
clipping or whole-frame equivalence; strict depth comparisons still need validation.

## Performance decision from the replay

`vertex_gpu_resident/batch.csv` measures four captured programs with 64, 256, 1024 and
4096 identical-input lanes, twenty repetitions, validated lane outputs. Every tested
GPU roundtrip is slower than the CPU. At 4096 vertices, CPU totals are 11.66–20.74 ms;
GPU upload/dispatch/readback totals are 57.68–64.83 ms. That path is rejected for the game.
GPU timestamp queries with inputs/results remaining resident measure 0.691–0.853 ms
for those same twenty dispatches. This last number excludes upload, host submission,
readback and drawing; it is an architecture experiment, not a claimed frame-rate gain.

The separate `tools/vertex_cpu_probe` builds the same captured CPU workload with MSVC
and ClangCL. Two ordered/reverse-ordered runs of 2,097,152 vertices give MSVC
168.1/180.2 ns per vertex versus Clang 192.2/184.7 ns, all outputs exact. A compiler
switch is not promoted. The production rendering path remains unchanged.

Next integration boundary: add an optional raw-program batch callback before
`raster_batch_program` performs CPU transforms. Preserve decoded attribute defaults,
indices, constants, program, surface/combiner state and ordering. The renderer must
consume resident results directly and retain CPU fallback for context-writing programs,
unsupported states and fixed-function skinning. Validate clipping, fog packing, viewport,
near-plane behavior and depth equality with complete draw fixtures before enabling it.
Do not insert GPU-to-CPU vertex readback into the current per-batch path.

Validation: 22 native tests pass, including capture trigger gating, context exclusion,
per-program bound and exact stored outputs. Four benchmark/record-validation Python
tests and four patch-stack tests pass. Evidence: `vertex_final_all_tests.log`,
`vertex_capture_contract.log`, and the hashed offline reports. Full graphics replay
and a production performance improvement remain outstanding.

## GPU-resident drawing and clipping/depth validation

The native D3D11 renderer now has an opt-in programmable vertex path:
`PUNISHER_RESIDENT_PROGRAMS=1`, or benchmark `--resident`. It exports a terminated,
side-effect-free program and constants, fetches only referenced attributes, preserves
triangle/strip/fan index ordering, and reuses immutable vertex indices. The shader
generator runs in the host; the vertex shader transforms attributes directly on GPU.
There is no transformed-vertex readback. A project geometry shader performs the same
positive-W and title near-plane polygon clipping before projecting into the existing
pixel shader. Fully-inside vertices bypass unnecessary divide/reconstruction. The far
plane stays disabled, matching the existing rasterizer state.

Compatible resident draws share owned input/index/constant storage and GPU submissions.
State/texture changes, capacity limits, ordinary CPU-transformed draws, explicit submit,
semaphore completion and flip boundaries preserve ordering. Guest texture edits flush
queued users before replacement. Render-target readback and full texture-byte validation
remain; resident draws conservatively dirty the entire clip rectangle. No completion
or fence is manufactured or skipped.

CPU fallback remains for fixed-function skinning, fog-enabled draws, context-writing
programs, relative constant addressing, out-of-range constants/active outputs, unsupported
primitives/opcodes, excessive batch sizes, compilation rejection and vertex-capture mode.
Relative constants are deliberately rejected because the SDK clamps out-of-range indices
while the CPU reference maps them to c[0]. Inactive output fields are ignored correctly;
a regression test covers the otherwise misleading output-address value 255.

The pinned MIT generator is now linked into the native renderer. A separate reviewed
MSVC portability patch changes only its integer multiply/hash implementation. Apply it
with `python scripts/prepare_shader_sdk.py`; the license is retained under `third_party/`.
There are 29 reviewed XboxRecomp patches and one XboxXBERecomp patch. CMake now tracks
both HLSL inputs as configure dependencies, preventing stale embedded shader source.

### Evidence and observed performance

All measurements below are 180 completed flip intervals in the visually reviewed,
paused section-2 checkpoint, not unpaused gameplay or campaign acceptance.

| Evidence directory | Variant | Median / p95 ms | Mean fps |
| --- | --- | --- | ---: |
| resident_checkpoint_01 | expanded-input resident prototype | 86.698 / 92.390 | 11.518 |
| resident_indexed_01 | indexed resident inputs | 69.582 / 74.194 | 14.342 |
| resident_pair_reference | CPU reference | 80.130 / 87.816 | 12.370 |
| resident_pair_gpu | resident indexed, same executable as paired reference | 69.712 / 74.181 | 14.321 |
| resident_queued_01 | owned queue, conservative guard excluded two programs | 67.685 / 72.530 | 14.706 |
| resident_queued_02 | final queue, corrected inactive-output guard | 66.495 / 69.679 | 15.015 |

Every run completes, exits 0, preserves fixture hashes and has no strict faults.
The expanded-input version is retained as failed performance evidence. The paired
comparison shows about 16% higher throughput on the same executable. The final candidate
is about 21% above the measured CPU reference, but is a later build and not a second
same-executable pair. This remains well below the provisional 30-fps goal. No manual
combat or mission playthrough was performed.

The first two resident measurements preceded rebuilding the fully-inside geometry
fast path after the HLSL dependency fix. The paired runs include that fix. Final rejection
guards were then tested; correcting the inactive-output guard restored all four observed
programs in the final queued run. Executable hashes and source manifests identify each
variant; never treat their results as one unchanged build.

The game renderer chooses the adapter with greatest dedicated video memory (RTX 3070
Laptop GPU here). Offline comparisons previously used the first adapter (Intel). The
offline tool now follows the game selection policy and shader compiler precision flags.
`resident_adapter_replay` verifies 32 captured vertices/four programs on NVIDIA vendor
4318/device 9373: CPU exact, GPU passes the declared tolerance, maximum XY error
0.00012207 pixels, raw-depth error two units, other-output error 0.00000190735.
Earlier Intel-only timing experiments are not direct estimates of this adapter's speed.

### Correctness gates and remaining work

`renderer_resident` compares CPU-clipped and resident-rendered triangles in 16 scenarios:
inside, near/eye crossings, wholly clipped geometry, positive/negative zero W, nonzero
near offset, near disabled, viewport edges, clipped color gradients, tiny/varying W,
disabled far clipping, non-finite positions and AA scaling. Coverage matches exactly;
color components differ by at most one byte. Seven depth comparison modes at less/equal/
greater depths verify that ordinary draws observe depth written by resident draws.
Indexed and non-indexed submissions are exercised.

Ownership/ordering tests mutate input memory after return, combine differently colored
draws, and edit guest texture bytes between queued draws. Handoff tests verify current
attributes, index reuse, strip winding/fans, rejected-callback fallback, context-write
and fog exclusion, and registration reset. All 24 native tests pass in 20.00 seconds
(`resident_complete_tests.log`); the eight existing Python benchmark/patch checks pass.

Screenshots confirm scene identity and visually consistent geometry, not pixel-exact
whole-frame equivalence: independently timed loads can differ in animation/UI phase.
Depth equality across real mixed CPU/GPU passes, textured complete-draw fixtures,
Slaughter rendering, unpaused timing and broader gameplay still need validation. The
resident path remains off by default. Next: replay complete draws with texture/target
state, profile the remaining full texture checks and synchronization costs, and extend
the performance work without another manual mission retry.

## Texture/wait attribution and offline mutation fixtures

Continued from fb6a04b. RECOMP_GPU_PROFILE now separates exact texture comparison,
decode, resource creation/upload, snapshot copy, target comparison/upload,
readback command submission, staging Map wall time, CPU copyback/snapshot work,
and occlusion query wait. Counts distinguish changed textures, reused stages,
readback causes (completion, incompatible sampled target, target recreation), and
present versus execution synchronization. Times are nested CPU wall scopes, not
GPU timestamps: Map includes driver overhead and waiting; upload includes its
snapshot sub-scope. Profiling remains separate from quiet performance runs.

Two conservative opt-in candidates are available together through
`python scripts/benchmark_checkpoint.py --name NAME --resident --resource-batching`:

- PUNISHER_TEXTURE_STAGE_REUSE reuses an identical descriptor's view only within
  one draw. It never caches validation across draws or frames. Any stage naming
  a known render target disables reuse for the whole draw, since sampling it can
  copy GPU data into guest texture/palette aliases.
- PUNISHER_BATCH_READBACK submits copies for all dirty targets before mapping
  them at the same synchronization boundary. Copyback keeps the existing target
  order and owns resources until completion. It does not skip a required CPU
  completion, delay it to a later frame, or reduce the copied rectangle.

The synthetic renderer fixture now covers a one-byte edit at offset 100 in a
256-KiB texture (missed by both researched sparse signatures), two writes between
queued draws without Present, reuse of the same allocation, independent palette
edits, multiple dirty targets including overlapping guest ranges, and a clean
synchronization after a CPU edit. These use project-authored pixels and the real
D3D11 renderer with a deliberately simple test decoder; they are not Xbox texture
format or whole-game acceptance. The existing dependent-stage tests exercise
identical descriptor reuse. The differential runner compares bounded, full,
full-snapshot and both-optimizations modes using complete guest-memory digests.

`resource_profile_01` completes 180 intervals, exits 0, preserves the fixture and
has no strict faults. The fresh measurement capture shows the expected paused
section-2 scene (score 2276, eight pistol rounds). Three five-second report windows
ending during measurement record approximately 780-784 ms texture comparison,
738-763 ms Map, 336-339 ms CPU copyback/snapshot, and 198-203 ms target comparison
per 69-70 presents. No texture uploads/changes or stage reuse occur in these
windows. They imply about 11 ms each for texture checks and Map, 5 ms copyback,
and 3 ms target checks per present; the first window may straddle the trigger.
Map is not pure GPU execution time. Raw windows are in the private timings.json.
The complete native suite ran during profiling startup, before measurement;
this run is diagnostic evidence, not a quiet FPS comparison.

Write-coverage audit: generated MEM32 stores are raw volatile pointer writes;
RAM uses page-file-backed CreateFileMapping/MapViewOfFileEx alias views
(xbox_memory_layout.c), not exclusively resource-lock callbacks. Tracking locks
alone cannot establish clean texture bytes. No sampled hash, per-frame shortcut,
memory protection change or altered completion semantics is introduced.

Quiet same-executable comparison: resource_pair_reference measures median 70.012 ms,
p95 76.486 ms, 14.198 fps; resource_pair_batched measures median 69.819 ms,
p95 75.635 ms, 14.258 fps. Both complete 180 frames, exit 0, preserve fixture hashes,
and show no strict faults. Their fresh captures show the expected paused scene.
The 0.43% throughput difference is not an established gain beyond variation;
texture-check bytes remain ~43.34 GB and readback ~3.91 GB per run. Do not promote
these options by default or claim playable performance from this pair.

After the pair, the disabled stage-reuse path was corrected to avoid even scanning
stage target identities when the option is off; a four-stage mutation assertion was
added. This final cleanup is covered by offline tests, not another gameplay run.
The pair's executable hashes match each other; they precede that cleanup.

Validation: all 24 native tests passed (24.79 s) before the final guard/test addition;
the final targeted renderer suite and optimized resident check are recorded in
resource_final_renderer_tests.log and resource_optimized_resident.log. Four benchmark
evidence checks and four patch-stack checks pass. Dependency patches/pins unchanged.
Next: attribute execution completion more precisely (semaphore releases versus image
copies), establish alias-aware writer/reader coverage, and extend owned draw capture.
Keep mandatory completion/readback and exact per-draw comparisons until those proofs
exist. No manual gameplay or campaign retry was used.

## Alias-aware observed writes and image-copy readback ranges

Continued from a8f473f. The pinned runtime's actual backing matters: low RAM and
its mirrors are separate from the 64-MiB contiguous section at 0x80000000.
The 0xF0000000 tiled view aliases that contiguous section. Do not canonicalize
all guest addresses modulo RAM size. resource_alias.h recognizes only complete
ranges in those two windows; unknown, empty, overflowing and cross-window
ranges cannot prove disjointness and take conservative handling.

The image-copy executor now supplies checked source/destination bounding byte
ranges before copying and reports the destination write after the copy. Bounding
ranges include row padding conservatively. The renderer records observed write
generations and invalidates matching target ownership through either known alias.
These notifications cover image-copy writes only, not arbitrary generated or
host stores; exact per-draw texture comparisons remain mandatory.

PUNISHER_RANGE_COPY / benchmark --range-copy is opt-in. At an image-copy boundary,
queued raster work is flushed and overlapping or unknown targets are read back
in the existing order. Both source and destination are considered, preserving
untouched pixels around partial destination writes. Proven-disjoint dirty targets
remain GPU-owned until a later required boundary. Clean targets retain reference
CPU validation behavior. Full semaphore and present completion are unchanged.
Unsupported inputs/disabled option take the original full-finish path.

The new resource_alias fixture creates actual file-mapping views at the runtime's
contiguous/tiled spacing. It verifies real alias visibility, boundary/overflow
rejection, source visibility, partial destination preservation, write invalidation
through an alias, deferred unrelated dirty targets, and subsequent full completion.
Reference and ranged paths compare complete 64-MiB final-memory digests. Image-blit
tests assert the exact stride-inclusive ranges and notification order, including
no notifications for empty or rejected copies. All 25 native tests pass in 28.41 s
(alias_complete_tests.log); four benchmark evidence and four patch-stack tests pass.
No dependency edits or memory protections were introduced.

Experiment gate: run one diagnostic checkpoint to count image-copy boundaries and
skipped dirty targets. If there is no measured readback opportunity, retain this
as an experimental correctness foundation and do not spend another pair of game
runs timing it. Further work must target a different demonstrated source of cost.

alias_copy_profile_01 completes 180 intervals and exits 0 with unchanged fixture
hashes and no strict faults. Its reviewed fresh scene00019.bmp shows the expected
paused section-2 checkpoint, score 2276 and eight rounds. Reported windows contain
320 image-copy boundaries/writes across startup/loading, zero read targets and
zero skipped dirty targets. All three windows ending during measurement contain
zero image-copy boundaries. This path does not address the measured steady-state
readback cost, so the experiment stops here: no quiet timing pair or repeat run.
The diagnostic 14.08 fps is not evidence of a performance improvement.

Next gate is broader CPU read/write coverage, not another image-copy tweak.
Separating GPU completion from CPU visibility requires accounting for direct
pointer accesses through both contiguous aliases, renderer copyback writes,
resource reuse, concurrent writers and handling access on the correct renderer
thread. Low-RAM mirrors must remain a distinct backing domain. Until that
coverage is established, do not suppress full semaphore readback or trust the
observed image-write generation as a global cleanliness certificate. The current
implementation deliberately leaves exact texture checks and those completions
unchanged. Private copy_summary.json records the negative experiment result.

## Deferred renderer integration and measured result (2026-11-17)

Integrated opt-in PUNISHER_DEFERRED_READBACK from checkpoint 7976bcc. A verified
contiguous/tiled alias catalog plus private mapping permits CPU fault-triggered
readback. Both views are revoked before CPU validation/GPU writes; one renderer
mutex serializes immediate-context calls and fault handling. Actual GPU completion
still precedes semaphore release. Nonaligned, unknown, overlapping, host-I/O and
protection-operation ranges remain eager. Delayed faults after target retirement
retry only previously owned pages that are currently RW. Page-watch debugging
disables deferred mode. Exact texture checking is unchanged. The runtime stack
now has 32 reviewed patches, including MmSet/QueryAddressProtect retirement.

A same-executable quiet 180-interval pair measured 14.0055 -> 15.8182 fps (+12.94%),
mean frame time 71.4005 -> 63.2183 ms, p95 81.9618 -> 72.0178 ms. Readback bytes
fell 3,908,111,244 -> 221,184,000 (-94.34%); texture checks stayed about 43.35 GB.
Both runs exited 0, no strict faults, unchanged fixture; fresh scene00009 captures
were reviewed and show the same intended paused Crackhouse section-2 camera/menu.
Evidence: deferred_quiet_reference_01, deferred_quiet_candidate_01 and
private/test_evidence/deferred_quiet_pair_review.json. The measured executable
precedes the final delayed-fault and Mm protection safety additions; no timing
claim is made for those additions. No manual playthroughs.

The full 26 native tests passed before the final audit additions; targeted alias
and renderer equivalence checks validate those additions. Eight Python patch-stack
and benchmark evidence tests pass. Real Windows pipe I/O, pre-creation exclusions,
concurrent aliased readers/writers, partial clears, resize, overlap, delayed and
unrelated faults are exercised offline. See CPU_ACCESS_TRACKING.md for design.

This is useful progress, not playable performance or full visual equivalence.
Keep the option experimental pending unpaused/fidelity coverage. Next work is an
offline check of redundant completion waits and remaining exact texture comparison
cost; do not repeat range-copy/stage-reuse experiments without new evidence.

## Completion reuse after c2585ca

Added a submitted/completed work serial to the deferred renderer. Only a successful
GPU event advances completion; new draws, target/sample uploads, depth clears and
copies invalidate reuse. Polling follows an explicit Flush with DONOTFLUSH flags.
PUNISHER_COMPLETION_REFERENCE retains repeat-event behavior for offline comparison.
Cumulative wait/reuse/time counters and texture traffic by backing domain support
one diagnostic opportunity check, rather than repeated timing pairs.

The offline production-renderer fixture submits 128 changing GPU colors with 16
completion callbacks per color. It checks pixels through alternating CPU aliases.
Reference: 2,048 real waits, 122.996 ms event time, 131.852 ms loop wall time.
Reuse: 128 real waits, 1,920 reused completions, 5.857 ms event time, 15.800 ms loop.
These are synthetic measurements, not game FPS. Both cases are now bounded native
regressions. All 28 native tests pass in 34.60 s; eight Python patch-stack/benchmark
evidence tests pass. Evidence: deferred_completion_offline_01.log and
private/test_evidence/deferred_completion_full_tests.log. A diagnostic checkpoint
will decide whether actual repeated waits justify further work.

Diagnostic opportunity check completed: deferred_completion_profile_01 exited 0,
180 intervals, no strict faults and unchanged fixture. Reviewed scene00019.bmp
shows the expected paused checkpoint. Final counter window: 2,200 new event waits,
80 reused completions (3.51%). This is too small to justify another timing pair;
retain the tested cheap reuse and move on. Diagnostic FPS 15.5157 is not a paired
speedup claim. All measured texture-check bytes belong to contiguous storage;
43,335,394,560 bytes were compared during the measurement. The next experiment is
alias-complete texture write tracking with target/host-I/O exclusions and offline
mutation checks, not broader unsound snapshot reuse.

Texture-watch diagnostic texture_watch_profile_01 completed 180 intervals, exit 0,
unchanged fixture, no strict faults, and reviewed expected scene00019.bmp. It
skipped ZERO comparison bytes and observed zero write faults; full comparison
traffic remained 43,350,140,160 bytes. The current conservative coverage admits no
useful real texture reuse. Do not claim a gain or spend a quiet timing pair on it.
Keep this experimental fixture/foundation only; exclusion attribution would be
needed before revisiting it. Final full native suite: 28/28 in 37.94 s, evidence
texture_watch_full_tests.log; benchmark Python evidence checks: 4/4.

Next inspection shifts to non-resident draw work. Existing GPU TRANSFORM counters
attribute about 468 ms per five-second reporting window to fixed-function CPU
transforms (roughly six ms/frame), so a bounded offline skinning microbenchmark is
justified before considering a larger GPU fixed-function replacement. Draw-request
counts are not equivalent to GPU submissions or transformed vertex counts.

Follow-up exclusion/lease diagnostics after ea2340a also find zero texture reuse.
texture_coverage_profile_01 / texture_io_lease_profile_01 complete 180 intervals
each with unchanged fixtures and no strict faults; fresh expected scene00019
captures reviewed. Both compare 43,340,463,360 bytes. Balanced synchronous I/O
reduces host exclusions but remaining exclusions still cover every sample. Close
this experiment with no quiet pair; diagnostic 16.92/16.57 fps is not a gain claim.

## Synthetic backend submission comparison

After f41c514, `scripts/benchmark_submission.py --name NAME --rounds 1` runs an
identical shared workload on the working D3D11 renderer and actual SDK D3D12
backend with exact texture validation. `--sdk-first` reverses the initial order.
It verifies adapter identity and expected scene pixels, compares every output
byte, records source/executable hashes, and refuses timing conclusions on a
pixel mismatch. Each of 12 measured frames (two warmups) submits 5120 triangles,
320 state groups and 32 eager target-readback boundaries. Texture size is 64 KiB;
target size is 64x64. Vertex inputs are pretransformed. This excludes gameplay,
presentation, recorded-state translation and production deferred readback.

The two orders produce identical digest 80B212A2EBFA2925 on RTX 3070 Laptop GPU:
D3D11 15.55 / 18.46 ms median, SDK exact 30.19 / 29.64 ms. No migration speedup
is established; preserve the SDK correctness probes and move back to native costs.
Evidence: sdk_submission_probe_01 and sdk_submission_reverse_01. No game boot.

`--compare upload-ring` selects the same native executable with and without
PUNISHER_VERTEX_UPLOAD_RING. The append/discard implementation follows
[Microsoft's dynamic-buffer guidance](https://learn.microsoft.com/en-us/windows/win32/direct3d11/how-to--use-dynamic-resources):
only unused vertex/index ranges receive NO_OVERWRITE, and wrap uses DISCARD.
No frame-boundary assumption or constant-buffer change is used.

vertex_upload_ring_probe_01: identical 16,384 output bytes, same 27,535,872 upload
bytes, 4494 -> 4 discards, 0 -> 4490 appends. Median 15.04065 -> 16.0108 ms gives
no useful improvement. Actual GPU wrap/ownership and five-way memory equivalence
pass; full native suite 31/31 in 47.76 s. The option remains disabled. Experiment
closed without another timing pair or game launch.

`--compare completion-queue` runs test_resource_alias with its verified physical
and tiled mappings. Both variants defer readback until the end of each synthetic
frame. Reference waits at all 32 completion boundaries; candidate queues 32 real
GPU events and waits for the final ticket. Its bounded 64-slot queue never
overwrites an unfinished query. This is an offline API, not guest semaphores.

queued_completion_probe_01 / queued_completion_reverse_01: forward 18.4179 ->
16.3979 ms, reverse 17.38135 -> 17.967 ms. All pixels match and all 448 tickets
complete. The result is inconsistent; close this experiment without live
integration or a game run. The full native suite passes 32/32 in 50.27 s.

`--compare constant-cache` checks exact reuse of the three owned shader-constant
buffers. constant_cache_probe_01 (two alternating pairs): 16.34465 -> 16.8445 ms
and 16.2331 -> 16.53165 ms. Output is identical; maps decrease 4494 -> 28 but no
speedup results. PUNISHER_CONSTANT_UPLOAD_CACHE remains disabled. No game run.

`--compare packed-inputs` selects indexed programmable submission rather than the
pretransformed case. Per frame: 512 state-separated draws, 384 unique input
vertices/768 indices each, three read attributes, 32 eager completions and the
same exact 64-KiB texture. A small repeated triangle exercises the actual vertex,
geometry and pixel stages. This is synthetic submission/transport, not gameplay.

packed_inputs_probe_01 (two alternating pairs) produces identical output digest
F7DE804B9B83A925: 13.7756 -> 10.0677 and 15.3857 -> 10.33965 ms. Across the full
workload vertex/index upload traffic decreases 726,673,920 -> 154,151,424 bytes.
The runtime's existing four captured programs conservatively use 3/4/10/3 lanes;
their required strides are 48/64/160/48 instead of 256. The corpus command
`python scripts/replay_vertex_corpus.py --name NAME --packed` verifies the packed
numerical path offline against captured expected outputs. All 32 records pass.

For bounded integration, `benchmark_checkpoint.py --packed-inputs` implies
resident programs. Keep the option experimental until integration is reviewed;
exact texture checks and live semaphore completion are unchanged.
