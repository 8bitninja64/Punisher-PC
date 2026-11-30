# Exact-order RGB lighting experiment — not integrated

The current b73 graphics-worker profile has23 direct lit_color samples out of417;
9 fall at the per-light RGB arithmetic loop. These are sampled wall stacks, not
exclusive CPU milliseconds. State-object binding is not a leading sampled cost.

This standalone experiment vectorizes the three independent RGB lanes while
retaining each lane's multiply/add order, light iteration order, attenuation,
material selection and final clamp. No FMA, approximate reciprocals, cached guest
data, altered skinning or relaxed comparisons. Full executor and owning backend
fixture are compiled for both variants; the SDK and production runner are untouched.
Generated executor copies and upstream license remain in the ignored build tree.

```powershell
cmake -S tools/lighting_simd_probe -B build/lighting_simd -G "Visual Studio 17 2022" -A x64
cmake --build build/lighting_simd --config RelWithDebInfo --parallel 1 -- /nr:false
```

Run both lighting_reference.exe and lighting_candidate.exe with --dump PRIVATE_BIN,
and repeat with --flip-normals. Require both clean exits and byte-identical dumps
before timing. --bench runs the actual executor's existing lighting transport
fixture, not just a math function. Keep generated title state/evidence private.

Evidence: private/test_evidence/lighting_simd_01. Expanded mutation corpus covers
all eight light slots and light kinds, seven skin modes, current/absent arrays,
material settings, local range/attenuation, zero normals and normal-flip option.
Both modes pass3584 cases and2752512 compared bytes each; original hand-calculated
lighting checks also pass. Final artifact/source/workload hashes are retained.
This finite corpus does not prove all possible nonfinite floating-point behavior.

One same-core ABBA set, three rounds per process,500000 batches per mode/round:

| CPU fixture | Reference median wall ms | Candidate median wall ms |
|---|---:|---:|
| Unskinned |326.158|321.099|
| Four-matrix skinning |372.694|373.665|

Unskinned difference is small relative to observed run spread; skinned work is
slightly slower. Thread CPU is recorded separately in logs, not added to wall.
No consistent complete-path benefit: close without native integration or another
quiet game boot. No native CTests were rerun; nativeb73 and six unfinished hashes
match. Do not infer game FPS from these synthetic timings.
