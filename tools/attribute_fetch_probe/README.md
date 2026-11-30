# Rejected attribute-decoder experiment

The bounded compact-path profile at checkpoint 016d71c captured 195 direct
samples in `fetch_attr`. This isolated probe extracts that exact public runtime
function and tests deferring its pure memory-base getter and unrolling the float
component loop. The candidate is not applied to the runtime.

Build and run with:

```powershell
cmake -S tools/attribute_fetch_probe -B build/attribute_fetch -G "Visual Studio 17 2022" -A x64
cmake --build build/attribute_fetch --config RelWithDebInfo --parallel 2 -- /nr:false
build/attribute_fetch/RelWithDebInfo/attribute_fetch_probe.exe
```

The getter is in a separate compilation unit, preserving its out-of-line cost.
Windows reserved memory with inaccessible pages beyond valid ranges detects
widened reads at actual guest boundaries. Checks cover all format/size nibbles,
both memory windows, strides, absent attributes, extreme indices, inline input,
NaNs, infinities, signed zero and random float bits. A changed-output negative
control verifies the comparison. Existing decoding semantics are the reference;
this does not establish original-hardware format fidelity.

`private/test_evidence/attribute_fetch_01` passes **1,710,081 checks**, zero
failures. Sixty timing rows use 4,194,304 calls each, three alternating pairs per
workload, with identical success counts and output digests. Median speed ratios
(reference/candidate): float1 0.765, float2 0.905, float3 0.985, float4 1.055,
color 0.875, ubyte4 0.906, short3 0.886, packed normal 0.847, absent 1.136 and
inline float3 1.135. Seven of ten regress. Reject the candidate; no title run,
production patch or game-speed claim. Exact binary/PDB/generated functions,
candidate patch, licenses and source hashes are archived with the evidence.

The initial build failed because extraction selected a forward declaration of
the span helper. The extractor now requires a function body; failed logs are
retained. No production decoder was changed to make the test pass.
