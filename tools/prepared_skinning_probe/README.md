# Prepared matrix layout probe

Offline experiment only; the executor does not use this helper. The existing
runtime already uses SIMD across output rows. This probe moves its repeated
matrix transpose into an explicit preparation step without changing float
multiply/add order, generated weights or signed-zero accumulation.

```powershell
cmake --build build/native --config RelWithDebInfo --target test_prepared_skinning
build/native/RelWithDebInfo/test_prepared_skinning.exe --bench
```

131,073 exact comparisons pass, including all seven modes, finite bit-pattern
mutations, zero weights, normal/position w, refreshed matrix edits and a stale
matrix negative control. The timing matrix uses 524,288 transforms per row,
three alternating pairs, and identical output hashes.

`private/test_evidence/prepared_skinning_01/report.json` records every row and
source/binary hashes. Preparing on every vertex is slower (0.63–0.71x). Reusing
for 16–256 vertices gives 1.33–1.57x isolated math throughput. Three-vertex reuse
ranges from 0.94 to 1.11x. Preparation cost is included; executor invalidation,
attribute fetch, lighting, graphics submission and the game are absent.

No runtime integration or game benchmark is justified from this result alone.
The retained scene's fixed draws average about six submitted indices, with
possible repeated vertices. Actual matrix reuse needs evidence. The measured
initial executable/PDB and exact original sources are preserved in
`prepared_skinning_01/measured_build`; moving the same helper here leaves
production `src/runtime/nv2a_skinning.h` unchanged.

The pinned XboxXBERecomp `FixedVertexHlsl` is also not a direct replacement for
the current fixed path: it fixes input position w to one, uses a single WVP,
has a different material/light contract, and does not implement these weighted
matrix modes. The current CPU path also rejects an entire batch on a near-zero
projected w. Any GPU port needs an explicit adapter and clipping/fallback tests.
The next step is a denser, bounded profile of the accepted compact renderer,
before choosing another runtime change. No additional title launch was used
for this probe.

## Complete small-strip executor experiment: rejected

`cmake -S tools/prepared_skinning_probe -B build/skin_executor -A x64` builds
`skin_executor_probe`. The generator copies the actual public executor into the
build directory and applies only the isolated prepared-layout experiment. It
never modifies the dependency or generated game code. Both register-write entry
points invalidate the affected matrix block before a changed word is stored.
Reference and candidate run in the same executable, through the full CPU
attribute/light/clip/backend route. The synthetic sink owns all emitted vertices.

98,304 exact comparisons cover every word of both four-matrix blocks under six
weighted modes and 128 state samples. Deliberately omitting invalidation is
detected. `--bench` includes matrix updates, preparation and draw submission for
3/4/6-index strips and reuse periods 1/6/16/256, three alternating pairs. All 144
rows have matching paired digests. Median ratios range 0.846-1.166x, with seven
of 24 workloads regressing; six-index/six-strip reuse regresses substantially.
The common probe also carries invalidation instrumentation in its reference,
so these timings are not a pure untouched-executor benchmark. There is no
consistent gain to justify production integration or a title run.

Evidence `private/test_evidence/skin_executor_01` preserves the generated source,
original executor, helper, fixture, binary/PDB, exact-check log and all timings.
This experiment is closed unless fresh evidence changes the hypothesis.
