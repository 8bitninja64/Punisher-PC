# Renderer-owned indexed fixed states

Production integration is qualified on native b1dc2253. The preceding native77dae4ef GPU path lost16.57%
mean frame time. Its RenderDoc capture showed692 fixed draws, median24indices;
actual normal matrices changed between adjacent draws. Ignoring them is invalid.

The production renderer owns a table of up to60 exact68-float4 states per batch.
Each owned vertex carries its state index in flags.y, unused by the original
shader. The shared shader uses an indexed compile variant to read that record. Inputs,
indices and states are copied before returning; borrowed memory is never retained.
Full draw() texture/target/state validation runs for every strip. Capacity,
program/scale/legacy changes, ordinary draws and existing completion/alias paths
still flush. State uploads use a separate65280-byte dynamic constant buffer with
WRITE_DISCARD; no fence, mutation or error checks are bypassed.

```powershell
cmake -S tools/indexed_fixed_state -B build/indexed_fixed_state -A x64 -DPython3_EXECUTABLE=python
cmake --build build/indexed_fixed_state --config Release --parallel 1
ctest --test-dir build/indexed_fixed_state -C Release --output-on-failure
```

Initial7/7 tests passed51.45s. Final targeted alias/wrong-index controls passed
2/2 in15.41s. The sequence compares all seven skinning modes at1,2,59,60,61,125
states: CPU coverage matches, CPU color differs by at most1LSB, and old GPU versus
indexed GPU pixels match exactly.125states require3 GPU submissions. The wrong
state-index control must fail with an output mismatch. Textured alias testing
changes constants between queued draws, then tests texture mutation, target reads
and native-I/O mutation through physical/tiled mappings.

Final performance fixture uses six-vertex strips and three point lights, informed
by the retained native average5.92vertices/callback and sampled controls0x2a.
Geometry and state changes are synthetic, not an actual gameplay replay. Both
GPU paths use the shared-state construction candidate. Each timed sample includes
100 sequences,125 changing states each, uploads, submission and completion.

| Strips per state | Indexed versus CPU across four orders |
|---|---|
|1|Loses3/4; not beneficial|
|4|17.0–36.6% lower total wall|
|16|22.5–33.5% lower total wall|

These are not GPU durations or native FPS gains. Small/untextured synthetic
coverage limits applicability. Evidence:private/test_evidence/indexed_fixed_state_01.

Historical prototype (requires the pre-integration source checkpoint afcc2e4):
`prepare_native.py private/test_evidence/NEW_NAME` generates an opt-in native
candidate and private runner without changing production. Build it with the
existing tools/vertex_lease_probe/build_observation.py restoration wrapper.
PUNISHER_FIXED_BATCH_TRIAL=1 plus fixed rendering selects indexed states;
PUNISHER_FIXED_STATE_CACHE_TEST verifies prepared states, and
PUNISHER_FIXED_TRIAL_AUDIT emits periodic batch/state counters. These diagnostics
must be disabled for matched quiet timing. Native candidatea4bc3e41 is isolated
in indexed_fixed_native_01; normal a4f46363 remains unchanged. Do not promote
without native scene validation and repeated same-executable mean/p95 benefit.


Native qualification completed on a4bc3e41: exact-state120-frame smoke is clean,
scene reviewed. Periodic cumulative counters establish actual indexed submissions
and owned-state reuse, not exact measurement-window counts. Four quiet600-frame
runs improve mean34.4949->32.0518ms and34.6927->31.9712ms(7.08%/7.84%); p95 improves
7.05%/9.90%. Graphics CPU saves2.969/3.073ms/frame, separately from wall time.
All four scenes reviewed, exits clean, fixtures unchanged. See
indexed_fixed_native_01/comparison_summary.json. Full native tests and production
integration remain; no sustained/combat/campaign or60FPS completion claim.


## Production qualification (2026-11-19)

The CMake commands above now use `prepare_integrated.py`, which copies the actual
production renderer and patched executor. Fixture-only fault injection is added
only to the generated test copy. The six current CTests pass (61.92s), including
42 indexed sequences, exact shared-state reconstruction, the original regression,
wrong-position/wrong-state controls and textured alias/CPU/native-I/O ordering.
The non-3D register guard restores the cache mode so shared-state tests actually
exercise the cache. Preserved unfinished fixed_function_probe inputs remain part
of this working-tree fixture; their six hashes are recorded in the integration
report, and this change does not stage or alter them.

An initial HLSL refactor using a zero base addition in the legacy variant changed
legacy colors substantially. The sequence test caught it. Keeping literal legacy
index expressions with a preprocessor macro restores exact GPU pixel equality;
no tolerance was relaxed. The failed form and diagnostic output are retained in
private/test_evidence/indexed_fixed_integration_01. A driver/compiler cause has
not been established.

The integrated executable is b1dc2253ff3cdd8f1085bc7b06893f161db8a29f50c4dadf5ba7c41fa1609193.
Full native CTest:95/95 (166.30s); launcher:11/11; benchmark harness:14/14.
Framework patch55 is verified by apply_framework_patches.py. The normal launcher
qualifies the exact patch, renderer and shader receipt before selecting indexed
states; `--cpu-fixed` retains the reference. The benchmark uses explicit
`--indexed-fixed`; diagnostics remain off unless explicitly requested.
The 900-frame active smoke completes all24 inputs, exit0, unchanged fixture,
no logged faults and reviewed live images. Its27.845FPS is not a quiet speedup
measurement. The matched active CPU reference completes cleanly at38.1848ms mean/p9547.2291ms, versus indexed35.9132/46.6662ms. Both images show live gameplay. This single-order regression screen passes; repeated quiet AB/BA remains the performance basis. Normal launcher selection is now qualified.60FPS/sustained/campaign acceptance remains open.
