# Owned input versions: CPU cost gate

This isolated prototype tests a potential prerequisite for a GPU input store.
It is not registered in the native runtime. Every lookup gathers a fresh 24-byte
position/color/UV snapshot and compares all bytes against an owned version.
Addresses only locate candidates. Changed bytes allocate a new immutable slot;
old indices remain valid. Capacity failure is explicit; there is no eviction or
automatic reset. A future GPU caller must prove completion before resetting.
No guest write tracker, alias rule, fence or completion behavior was changed.

## Actual workload and reconstruction

The retained resident capture has 512 callbacks. 477 use mask7, float3 position
and float2 UV in a stride20 stream plus packed color in stride4; they contain
115,198 unique-per-draw vertex records and 75,449 distinct physical address pairs.
Of 39,749 repeated pairs, only 1,388 repeat in adjacent callbacks. The other
38,361 recur 380 accepted resident callbacks later. This is not a frame-boundary
measurement, but it rules out describing most reuse as neighboring-draw sharing.

`prepare.py` reconstructs this dominant layout from decoded values. Position/UV
bits are copied; packed colors are inverse-quantized. The C fixture uses the
actual extracted runtime decoder to require bit-exact agreement with all captured
outputs before timing. Reconstructing a 64-MiB physical address space also checks
all overlapping source bytes for conflicts. This proves a consistent fixture,
not that guest memory remains immutable in the running game.

Reference timing includes split-stream reads through the actual decoder, expanded
output and an owning copy/index sink. Candidate timing includes split-stream
gathering, address lookup, full byte comparison, immutable versions and index
remapping. Both use the same captured sequence. Method dispatch, original index
deduplication, graphics state and GPU costs are excluded. Source addresses are
prepared from captured indices outside timing. Noneligible callbacks are excluded;
no optimization or fallback claim is made for them.

## Reproduction

```powershell
python tools/owned_input_probe/prepare.py private/test_evidence/input_footprint_native_01/inputs.bin private/test_evidence/UNIQUE_OWNED_INPUT_RUN
cmake -S tools/owned_input_probe -B build/owned_input -G "Visual Studio 17 2022" -A x64 -DWORKLOAD_DIR=ABSOLUTE_PRIVATE_RUN_PATH
cmake --build build/owned_input --config RelWithDebInfo --parallel 1 -- /nr:false
build/owned_input/RelWithDebInfo/owned_input_probe.exe private/test_evidence/UNIQUE_OWNED_INPUT_RUN/workload.bin
```

Stop on a failed command. Retain stdout as final_run.log and run
`python tools/owned_input_probe/report.py PRIVATE_RUN_PATH`. No root CMake change.
The native runner is not launched by these tools.

## Measured result

`private/test_evidence/owned_input_01` retains generated decoder/license, workload,
all revisions, binaries/PDBs and logs. Qualification passes 477 draws and5,529,504
captured output bytes, plus every remapped input index. Controls pass changed
bytes, borrowed mutation, old version retention, bounded allocation/hash table,
and explicit reset. Those are CPU ownership controls, not GPU completion tests.

Final timing uses one allowed logical CPU (mask1),128 sequence passes per row,
four alternating-order pairs, with allocation warmup outside timing. Cold mode
resets the candidate table before each pass and includes that reset. Warm mode
artificially repeats unchanged data with the store retained.

| Sequence mode | Reference wall/pass | Candidate wall/pass | Reference cycles/pass | Candidate cycles/pass |
| --- | ---: | ---: | ---: | ---: |
| Cold captured sequence |1.88046 ms|2.30804 ms|4,764,710|5,901,156|
| Artificial unchanged replay |1.88357 ms|1.91089 ms|4,738,670|4,839,270|

Cold candidate loses every pair. Warm pairs split two wins/two losses. CPU time
accounting broadly agrees, but its coarse quantization must not be interpreted
as exact sub-millisecond timing or added to wall time. No GPU duration is present.
Reference owns5,529,504 decoded bytes per pass; cold candidate creates1,810,776
new raw bytes, warm candidate zero. These are CPU payload counts, not measured
PCIe/driver traffic or a frame-speed prediction.

**Not integrated.** No consistent CPU gain is established. A GPU experiment must
beat the added cold CPU cost (about0.43ms per477 captured callbacks here), include
real uploads, submission and completion, and verify changed versions while older
draws remain outstanding. The 35.16% attribute-repeat headline alone is not a
reason to implement a production cache.

Earlier packed-input results omit split-source gathering and are retained under
packed_input_initial; split_short has highly variable short unpinned timings.
Neither supersedes final_run.log. Do not pick the best earlier ratio.
