# Register-packet batching candidate

Integrated as reviewed framework patch54; the launcher enables it only for a
matching build receipt, with --scalar-registers fallback. Unfinished root CMake
work is preserved. This removes repeated general method dispatch for
contiguous model-view/inverse-model-view register writes (0x0480..0x067C).

The retained current b73 sustained log ends with about68.64 million NO_OPERATION
words and6.08 million writes to each of the displayed matrix registers. These
are cumulative process counts, not measured-window counts or packet lengths.
The label `unhandled` includes registers that the transform path actually reads;
it does not establish missing rendering behavior. NO_OPERATION is deliberately
excluded: nonzero parameters can invoke title callbacks/fixups and flip pacing.

`prepare.py` copies the actual executor and walker into the build tree, recording
hashes and the upstream license. The candidate executes the first word normally
(including initialization and queued-software-work drain), then stores the
remaining plain registers and preserves existing diagnostic accounting. Traced
or verbose execution declines the shortcut. Other state, non-incrementing
packets, other subchannels, geometry, constants, fences and software methods
retain their original path. No predecode extends across a callback.

The experimental DMA walker clips spans at packet end, PUT, RAM and the supported
register range. Single-word spans retain ordinary dispatch after the fixture
showed no benefit there. The separate segment-walk path is not changed.

## Evidence

`private/test_evidence/register_span_02` retains the qualified executor run:
8,256 spans compare all8,192 register bytes and the total unhandled-count delta,
plus rejected-range/null/count/subchannel controls and the original fixed backend
fixture. CHECK failures return nonzero. The initial `_01` run preceded that
exit-status correction and is not the final qualification.

Eight ABBA orders per size,100,000 spans per row, same binary/compiler:

| Words/span | Reference ms | Candidate ms |
| --- | ---: | ---: |
|1|1.3261|1.4886|
|4|5.4832|2.0201|
|12|15.8574|3.3615|
|16|20.6747|4.0066|
|32|40.4263|6.3492|
|64|80.0330|12.0245|
|128|164.2017|21.9815|

These are medians of isolated register-dispatch **CPU wall** measurements.
They omit packet decoding, renderer, GPU work and guest execution; no native
FPS improvement is established. Packet sizes in the active game remain unknown.

The generated actual walker passes its existing fixtures and512 additional
cases covering every split of a32-word packet, range crossings, other subchannels
and non-incrementing packets. Method order, values and DMA_GET observations are
checked. Its executor is a recording mock; this is not yet an integrated
walker-plus-real-executor benchmark. The existing callback-patches-later-command
tests stay enabled. Both survey modes pass.

```powershell
cmake -S tools/register_span_probe -B build/register_span_probe -G 'Visual Studio 17 2022' -A x64 -DPython3_EXECUTABLE=python
cmake --build build/register_span_probe --config Release --parallel 2 -- /nr:false
ctest --test-dir build/register_span_probe -C Release --output-on-failure
```

Next gate: establish actual eligible packet volume before a bounded native A/B.
Retain full correctness checks and require repeatable frame-tail benefit for
normal-play integration. Do not infer an engine speedup from this table or
collapse software-method callbacks merely because their last logged value is0.

## Combined DMA walker and executor

`register_span_integrated` now links both actual generated components to the
existing fixed-function backend fixture. It reserves sparse virtual address
space and commits only128KiB for low guest memory and the high physical window;
it creates no asset copies or disk images. The reference/candidate switch is
inside the same executable and only selects the packet shortcut.

11,680 cases cover every word boundary in streams with1..128-word spans, both
plain streams and streams containing software callbacks, inverse-matrix writes,
lit transformed draws, clear and semaphore release. Both paths compare all
register bytes, total diagnostic-count deltas, every draw's complete vertices,
surface/render state and final backend state. Callback count/order, partial GET
publication and the actual semaphore word are asserted. A software callback
patches a later packet; the final register must contain that changed value.
Suppressing the patch produces the expected unchanged value in a negative
control. Existing callback/jump walker tests remain separate and enabled.

Four isolated CTests pass. Evidence and exact identities:
`private/test_evidence/register_span_integrated_01`. The prior `_02` evidence
still describes the separate register-only timing, not this combined fixture.

For1,000 complete synthetic streams, each with16 primary matrix spans, eight
ABBA orders yield these wall-time medians:

| Primary words/span | Plain reference/candidate ms | Mixed reference/candidate ms |
| --- | ---: | ---: |
|1|0.3376 /0.3499|12.5706 /9.4631|
|16|3.8505 /0.8247|16.1556 /10.1241|
|128|29.4395 /3.5784|42.3300 /12.9995|

Mixed streams also contain16-word inverse matrices, explaining the improvement
even when the primary span has one word. Plain single-word traffic still has
small eligibility-check overhead; do not hide this control. Timing includes
decoding, CPU transforms, lighting and the recording backend. It excludes actual
D3D uploads/GPU work, guest concurrency and a measured game packet distribution.
Software rasterizer queued triangles are not exercised. This result qualifies
continued investigation, not native integration or a game-speed prediction.

## Isolated native build and volume audit

`prepare_native.py NEW_PRIVATE_EVIDENCE_DIRECTORY` generates a CMake source
override and separate native output directory. It does not edit root CMake or
the dependency. The generated native walker defaults batching off; only
`PUNISHER_REGISTER_SPANS=1` enables it. An independent
`PUNISHER_REGISTER_SPAN_AUDIT=1` reports cumulative eligible declared packet
counts. It counts a split packet once, does not claim delivered-word or
measured-frame attribution, and does not enable batching.

Build evidence: `private/test_evidence/register_span_native_01`. Its executable
SHA256 is6cce4b2850dc1190e489b7c6c0009bd17a3c90b5cff25ef584e14d64c8af76c5.
The existing95 native CTests pass in137.54 seconds; new candidate behavior is
covered separately by the four isolated tests. Normalb73 executable/PDB and
unfinished sources remain preserved. CMAKE_PROJECT_INCLUDE was removed after
the build; normal configuration/output paths are restored. No default runtime
change or framework patch is integrated.

The benchmark harness requires an explicit experimental executable with a
matching receipt for `--register-spans` or `--register-span-audit`. Audit output
must match the requested mode, contain plausible monotonic counters and be
present; malformed/missing output fails acceptance. Ten harness tests pass.

One native audit (`register_span_volume_01`) with batching disabled completes120
frames and exits0 after113.907 seconds, without recognized faults or fixture
changes. The pre-measurement scene00004 was reviewed as the expected room2276/008.
The last report contains8,273,293 eligible packets/117,904,080 declared words.
The final report-to-report delta is1,484,411 packets/20,836,932 words (14.037
words/packet). These reports precede the measured120-frame window. Earlier
startup reports averaged16 words/packet; do not generalize that to the scene.
Eligibility is established, not performance benefit. The run is diagnostic,
not a quiet control or a speedup comparison.

Next: same-executable quiet control/candidate comparison with audit disabled,
then reverse-order confirmation if the initial result is positive. Require
repeatable mean and tail benefit before sustained active validation or default
integration. The user's selected target is60 FPS, not the earlier provisional30;
this limited dispatch optimization cannot by itself be assumed to deliver it.

## Quiet native comparison â€” confirmed, not promoted

Four600-frame runs use the identical6cce4b28 executable, unchanged fixture and
source hashes. Auditing, cycle recording, RenderDoc and stack profiling are off.
Settings differ only in output paths and the register-span switch. Each run
exits0 without recognized faults; all four scene00004 images show the expected
live room2276/ammo008. Different actor poses are not pixel equivalence evidence.

| Order | Control mean /p95 ms | Candidate mean /p95 ms | Mean reduction | p95 reduction |
| --- | ---: | ---: | ---: | ---: |
|Control then candidate|28.0151 /32.6393|27.1566 /31.7988|3.06%|2.57%|
|Candidate then control|28.4669 /33.0471|26.9750 /31.6738|5.24%|4.16%|

The predeclared forward and reverse gates both require lower mean and p95;
both pass. Graphics-thread CPU totals also decline, from15156.25 to15046.875ms
in the first pair and15484.375 to15015.625ms in the reverse pair. These are
concurrent CPU totals over600 frames, not additional frame wall cost or GPU
duration. The first pair's wall improvement exceeds its CPU reduction, so do
not attribute every saved wall millisecond to eliminated instructions.

Evidence: `private/test_evidence/register_span_native_01/{pair_01,pair_02,
comparison_report,quiet_review}.json`, predeclared gate files and bounded runner;
individual sessions are `register_span_{control,candidate}_{01,02}`. Full frame
windows are retained without removing outliers. Disposable partition contents
are recoverable from matching `private/analysis/storage_register_span_*`
inventories; completed cache copies retain hash-verified recovery objects.

This establishes a repeatable **quiet checkpoint** benefit, not a sustained
active result, a full gameplay pass or60 FPS. Normalb73/build settings/unfinished
work remain unchanged. Next is same-binary sustained active control/candidate
validation before production integration; no more quiet retiming is needed.

## Sustained active gate — 2026-11-19

The same-binary control completes4800 frames/139.771s:mean29.119ms,
p9534.159ms,34.342 FPS,all168inputs and a late gameplay image. The candidate
ends4800 frames after84.173s, before the full inputs/120s minimum. Texture
check traffic is zero in its final2400frames. Its57.025 FPS is **not a gain**.
Both exit0 with unchanged fixture and no recognized faults.

One diagnostic-only repeat samples player health read-only at about1Hz:
3, then2, then1, then the observer's pointer validation fails. Reviewed
scene00005 shows the lying player/camera transition; scene01065 explicitly
shows GAME OVER. Death is proven in this repeat, inferred for the original
collapse. This does not establish why candidate dies sooner than control.
No RenderDoc capture needed for this identified game-state transition.

The temporary diagnostic assumed BMPs exceeded1MB; actual24-bit640x480 files
are921654 bytes. Its trigger was manually removed after extra captures.
1059 images were ZIP-compressed with individual reconstruction SHA256 checks
before retiring exact originals; seven remain loose. All timing is excluded.
The executed runner is preserved as diagnose_active_executed.py; corrected
diagnose_active.py uses the existing complete_capture(), not yet rerun.

Evidence: register_span_native_01/{active_failure_review,diagnostic_review}.json,
register_span_active_{control,candidate,diagnostic}_01. Promotion draft remains
unapplied. Normalb73 and six unfinished hashes are unchanged. Quiet benefit
remains valid, but sustained integration gate has not passed. Next: comparable
surviving active workload with liveness checks, without encounter automation.
For a genuinely faster runner, fixed4800 frames also cannot guarantee120s
above40 FPS; future acceptance needs duration-aware completion.

## Integrated qualification — 2026-11-19

The v2 scalar control also collapses its workload:4800frames/54.223s, failed
input/duration gate, no candidate launched. Its88.523FPS is invalid as engine
performance. The old sustained promotion gate remains unqualified, not passed.
The engineering decision was explicitly revised: accept repeatable quiet3-5%
benefit plus actual command equivalence, full native regressions and a scene
smoke for this limited change; retain sustained gameplay as release acceptance.

Patch54 reproduces the measured helper/walker. prepare.py now wraps the actual
production API and selects its walker in fixtures; it does not test a separate
implementation after integration. prepare_native.py rejects further experimental
overrides on integrated sources. Four fixture tests pass; native95/95 passes
in136.46s. Harness13/13 and launcher9/9 pass. Nativea4f46363 smoke completes185
intervals over5s, audit enabled, exit0, no faults, unchanged fixture and reviewed
Crackhouse scene2276/008. No speedup is inferred from that instrumented smoke.

Normal launcher enables batching only if its executable receipt contains the
exact patch hash; --scalar-registers omits it. Benchmark --register-spans accepts
the qualified integrated receipt as well as preserved experimental builds.
B73 exe/PDB/receipt remain recoverable at index_epoch_native_reference.
Evidence:register_span_integration_01 and register_span_integrated_smoke_01.
No additional combat-survival retiming is required to retain this optimization.
Full mission/campaign fidelity and the60FPS target remain unachieved.
