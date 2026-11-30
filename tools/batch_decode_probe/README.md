# Batch-format vertex decoding experiment

## Native result — not integrated

Isolated native82c260c5 builds with a default-off option; the guarded builder
restores exact normal3cfd exe/PDB/receipt and source bytes. One120-frame audit
passes cleanly with unchanged save fixture and reviewed textured checkpoint.
Cumulative512481 batches/114177097 vertices prove admission but include loading.

The first quiet600-frame same-executable comparison fails the declared gate:
mean29.852952 ->28.690156ms improves3.90%, but p9534.51058 ->35.59493ms worsens
3.14%. Both runs exit cleanly, retain the save fixture, and have reviewed live
scene00003 images. No reverse pair or normal-build comparison follows this
failure. No production integration or unchanged retry is authorized by these
results. The native executable remains3cfd.

Retained-frame analysis keeps every row. Candidate100-frame blocks are faster
in five of six, but block3 has mean30.370875/p9540.724015ms versus control
29.831727/34.4472. Across the complete window, graphics CPU falls625ms and game
CPU484.375ms; process CPU falls only46.875ms. The residual outside those two
threads rises12468.75 ->13531.25ms. These are overlapping thread CPU totals,
not extra frame wall or attribution to audio/driver/scheduler. Quiet scene
capture completes at least5s before measurement, so it is not an in-window
capture explanation. Existing evidence cannot identify the tail cause.

Next: bounded all-thread CPU attribution aligned to the benchmark window,
with thread identity/lifecycle and missing-coverage reporting, before another
optimization. Use the current normal build if an external diagnostic suffices.
Do not treat incidental mean gains as60FPS or weaken the frame-tail gate.
Evidence: `private/test_evidence/batch_decode_native_01/{pair_01,tail_review}.json`.

Production remains unchanged. This copied-executor experiment selects the
historical dominant mask-7 float3/D3DCOLOR/float2 layout once per physical batch.
It reads each position, color and UV freshly in the original order, retains
individual 64-bit address/bounds checks and defaults, and preserves the original
4096-slot index mapping. Inline, immediate and unsupported formats use the
generic loop. The specialized whole loop is a separate non-inlined function;
there is no cached guest data or renderer/fence/alias change.

Current exact native profile `program_batch_profile_01` attributes 47/459
graphics wall-stack samples directly to fetch_attr. This is not exclusive CPU
time or a prediction of frame savings. Graphics CPU is 3437.5 ms over a
3812.0377 ms window; game CPU overlaps. Historical input capture admits 477/512
records, not a current native admission rate.

The actual producer corpus compares complete owned inputs, indices, constants,
programs and render state. Additional cases exercise mutation between batches,
invalid addresses, format fallback and inline mask-7 input. The guarded decoder
test uses reserved inaccessible pages around both Xbox windows; 65,753 checks
cover exact ends, extreme indices, NaN/infinity/signed-zero/random bits and an
output-corruption negative control. No widening past a float3 or float2 extent
is permitted. No game assets are committed.

## Measurements and limits

Evidence `private/test_evidence/batch_decode_01` through `05` is CPU-only;
timing includes actual executor/index work and an owning CPU memcpy. The first
two variants placed format-specific work within the shared vertex loop. They
improved eligible cases but showed fallback regressions. Variant03 isolates the
whole specialized loop. Whole-process short comparisons still varied widely,
including unrelated controls in the same executable (04), so those differences
are not sufficient evidence of compiler-layout causation.

Final05 switches a test-only selector between adjacent longer measurements in
one process on one allowed CPU core. It uses the retained title vertex program
and synthetic memory/index sequences. All nine eligible size/order pairs pass:
4 vertices 6.97–20.97% reduction, 16 vertices 14.97–16.60%, 512 vertices
28.47–31.92%. Six fallback workload median reductions range from -3.10% to
+12.02%; individual unrelated controls remain noisy. The declared gate was
all eligible pairs improve and no fallback median regression above5%. This
qualifies only a native experiment. It is not D3D completion, gameplay, or an
FPS gain. Earlier source versions01/02 were not retained separately; logs and
hashes exist, but only03 onward preserve complete generated sources.

## Reproduction and next gate

Configure CMake with source `tools/batch_decode_probe`, build directory
`build/batch_decode_probe`, x64 and Python3.12. Optionally set
`BATCH_DECODE_CAPTURE` to the retained `input_footprint_native_01/inputs.bin`.
Build Release with one worker and run CTest. Then:

```
python tools/batch_decode_probe/measure.py build/batch_decode_probe private/test_evidence/UNUSED_NAME --interleaved
```

The isolated candidate defaults off; `PUNISHER_BATCH_DECODE=1` enables it.
`BATCH_DECODE_FIXTURE` exposes a test-only selector, absent from native builds.
Do not enable it in normal play. The original native gate was: guarded build with admission
audit, one bounded smoke, then quiet same-executable 600-frame control/candidate
comparison. Require clean exit, unchanged fixture, reviewed live scenes and
both mean/p95 improvement in both orders; stop if the first pair fails.
Before integration also compare the accepted candidate against the preserved
normal build to detect code-layout costs hidden by a same-executable toggle.
Retain all alias, texture, completion, failure and full-native regression gates.
