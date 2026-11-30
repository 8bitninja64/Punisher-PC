# Mixed upload reproducer — not qualified

The retained RenderDoc frame supplies exact draw order/counts and input strides:
105 ordinary draws, 189 resident draws (173 stride-48, 15 stride-160, one stride-64),
26 EVENT End/Flush pairs and four other Flush calls. Metadata export completed
in 5.610 seconds without a new game capture. No original vertices or shaders are
exported. Evidence: private/test_evidence/mixed_upload_01/sequence.json.

GetData polling is not serialized. Event waits are reconstructed from the audited
native sync contract, not claimed to be observed polls. Resident input counts
remain unknown. The initial attempt to recover them by replaying every indexed
draw exceeded its 25-second cap; the failure is retained, and the final exporter
uses metadata only. Synthetic input cases use three vertices or index-count
vertices, explicitly labelled assumptions. Neither is an exact frame replay.

## Implementation and validation

A generated copy of the actual renderer and test fixture executes the extracted
draw sequence with synthetic geometry/shaders and the original dynamic buffers.
It retains exact draw counts and stride classes, does real EVENT End/Flush/GetData
completion, issues standalone Flush calls, and reads back final synthetic output.
Map wall is measured into an in-memory vector by resource category. Production
sources, renderer policy, current native executable and unfinished files are
unchanged. Copied renderer access visibility is changed only for diagnostic hooks.

Final mixed_upload_runs_04 completes four ordered runs, each three warm frames
plus 24 measured frames. Every run has 2,520 ordinary, 4,536 resident-input and
4,536 index Maps, and identical synthetic output digest efedbaa9a9839d4a. There is
only one visible pixel: this exercises submission, not original raster/shader load.
The copied original renderer fixture also passes its 1,960 combiner mutation cases
and final readback digest 9702A22A67CAFBC8 with zero failures.

The predeclared reproduction gate required ordinary mean Map >=20 us, p95 >=100 us,
and greater total Map cost than resident inputs in both orders/input assumptions.

| Run | Input assumption | Ordinary mean Map | Ordinary p95 | Resident p95 | Reproduced? |
| --- | --- | ---: | ---: | ---: | --- |
| 0 | 3 inputs | 11.80 us | 69.6 us | 1.3 us | No |
| 1 | index-count inputs | 13.96 us | 83.1 us | 1.6 us | No |
| 2 | index-count inputs | 13.79 us | 80.4 us | 1.6 us | No |
| 3 | 3 inputs | 10.99 us | 66.0 us | 1.2 us | No |

Retained captured ordinary Map p95 was 256 us (historical e4c310ce build with
RenderDoc active). The synthetic model does not reproduce it. No allocation,
unbinding, ring or batching candidate was tested or promoted. This is not proof
that those mechanisms cannot help the game; it means this model cannot justify
such a change. GPU workload, texture/target state, instrumentation and driver
conditions differ. CPU API wall, GPU duration and full frame time remain distinct.

## Failed/limited attempts retained

- Initial build lacked the original fixture's nv2a_rc_eval dependency; corrected.
- mixed_upload_runs_01 failed initialization because the copied entry omitted
  PUNISHER_RENDERER=d3d11; no timing result was used.
- runs_02 substituted eager staging readbacks for event boundaries and omitted
  standalone Flush calls. Retained as an earlier limited model, not final evidence.
- A correction initially failed because renderer members were private. The shell
  continued into runs_03 using the old executable. Its exact binary hash exposes
  that; report.json explicitly marks it invalid for the final model. The generator
  now exposes members only in the copied fixture, and the runner refuses a binary
  older than its generated inputs/workload header. Build commands must stop on
  a nonzero LASTEXITCODE before running any experiment.

## Decision

Stop this synthetic performance branch. Current diagnostics establish a busy
worker and waiting game thread, but no measured production optimization is ready.
Do not run another checkpoint merely to retime rejected policies. Next address
bounded functional input coverage: actual held keyboard/window/OHCI delivery has
not been established by offline input tests or scripted pad commands. Use one
isolated, bounded integration case with an explicit observable assertion and
preserve saves; no full mission or sustained-performance claim follows from it.

Input gate feasibility: the available Windows computer-use API explicitly rejects
timed key holds. No integration launch was made, and repeated taps are not a
substitute. This gate stays open while independent correctness work continues.
