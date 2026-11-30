# Draw-local attribute decoder experiment

This standalone probe tests hoisting float-format selection and memory-base setup
out of a batch's per-vertex decoding. It does not modify the native runtime or its
launcher. Non-float, absent and invalid descriptors use the original decoder.

Build/run:

```powershell
cmake -S tools/batch_attribute_probe -B build/batch_attribute -G "Visual Studio 17 2022" -A x64
cmake --build build/batch_attribute --config RelWithDebInfo --parallel 2 -- /nr:false
build/batch_attribute/RelWithDebInfo/batch_attribute_probe.exe
```

Stop if either build command fails. `prepare.py` extracts the currently patched
public xboxrecomp decoder and generates both variants plus the existing guarded
attribute fixture. Receipts hash the source/generated files; the MIT license is
retained. No generated commercial game code is involved. No root CMake edit.

Validation includes the existing scalar corpus and batched repeated/out-of-range
indices, all format/size nibbles, both guest windows, inline input, absent inputs,
bit-exact floats including NaNs/signed zero, sentinel outputs, and inaccessible
memory beyond accepted ranges. 1,711,617 checks pass; all measured success counts
and output digests match. This validates reference equivalence, not Xbox hardware.

Each workload uses batches of 3, 6, 16 and 64 vertices, three alternating-order pairs,
about 4.2 million vertices per row. Keep individual workload results; there is no
measured title-format mix to justify a synthetic overall average.

Evidence: private/test_evidence/batch_attribute_sizes_01 preserves executable, PDB,
generated source, receipt and 240 timing rows. Float1..4 median reference/candidate
ratios at batch3 are 1.635, 2.581, 1.950, 2.223; batch64: 2.274, 3.403, 2.788, 3.177.
Non-float fallback ratios vary and include regressions. Earlier batch64-only
experiment is retained separately at batch_attribute_01 and is a different binary.

**Not integrated.** These are decoder CPU wall measurements, not executor totals,
GPU durations or FPS. Real admission, deduplicated indices, compact interleaved
layout, ownership and total transport cost remain to be tested. Do not change
cross-attribute read order or cache mutable guest bytes without proving equivalent
visibility/alias behavior. Any integration must preserve fallback and exact outputs,
then demonstrate a full-executor and quiet native benefit. The prior scalar-loop
unrolling experiment remains rejected; this tests amortized per-batch preparation.
