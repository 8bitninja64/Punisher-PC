# PFB acknowledgment latency — 2026-11-18

No production scheduling or completion fix is accepted. One bounded diagnostic
run retained a useful **2.2611584-second prefix**, but overflowed its event cap.
The full 600-interval capture failed (exit 95); it is not a benchmark or sustained
performance result. Do not turn this prefix into an FPS claim.

## Identity and preservation

Starting checkpoint: ff0b4cb. Diagnostic executable SHA-256:
`e4c310ce1c32470c2115c27605d176741dea193107a89180ca010e6afe0cec67`.
PDB: `92bf5c1e61a44257406b9b565c1a2204f5cf018c923c539a46e11aebfaf1da24`.
52 reviewed framework patches. Exact executable, symbols, receipt, source snapshot
and patches: `private/test_evidence/pfb_latency_01/measured_build`.
The preceding 7aadd6a4 build is preserved under `pfb_latency_01/before`.
Its 600-interval dual-stack capture is historical, not this executable's timing.
The older 29.41-FPS comparison is also not a measurement of this executable.

All six originally unfinished paths match the starting SHA-256 manifest, including
CMakeLists.txt and tools/fixed_function_probe. No asset or original save was changed.
The benchmark used its isolated save copy; the fixture hash check passed. The
expected unpaused Crackhouse image (2276 / 008) was reviewed and recorded separately
in `pfb_unpaused_01/scene_review.json`; report.json remains unaltered.
Logical inventory: 90.18 GB / 83.98 GiB, below 100 GB.

## Observation, not a scheduling change

The supported generated entry hook is `src/probe_audio_capture.c:180`. Regeneration
changed only private/generated/xboxrecomp/recomp_0107.c; the guest store/poll
instructions were not edited. Entry is before the request store, so the reported
entry-to-ack duration is an **upper bound** on store-to-clear latency. A thread
preemption before the store cannot be excluded.

The optional observer brackets the actual InterlockedAnd in
external/xboxrecomp/src/kernel/xbox_memory_layout.c:1436. No mask, flip guard,
GET publication, fence, texture coherence, timeout or error handling was weakened.
The hook is installed only when PUNISHER_PFB_CAPTURE is set. The bounded recorder
is src/probe_pfb_capture.inc:12; measurement start/finish is in
src/renderer/frame_benchmark.h:49. Events stay in memory until finish.

Exclusive worker phases cover geometry Map (d3d11_renderer.cpp:790), readback Map
(:416), End/Flush (:1158), completion polling (:1159), flip-held and Sleep(0).
Completion events record first/last S_FALSE observations and the ready observation.
These are CPU-clock observations of event readiness, **not GPU timestamp durations**.
A pending event can include submission/queue delay, not just GPU execution. QPC
observations also have a small call-to-timestamp uncertainty.

The request is on the command publication path: retained
private/analysis/ghidra_sdk_abi/evidence/CDevice_KickOff.txt:54 calls sub_00323100
before publishing PUT (:57). NV_PFB_WBC_FLUSH is defined in
external/xboxrecomp/src/nv2a/nv2a_regs.h:729. The worker acknowledges every 256
headers (external/xboxrecomp/src/kernel/nv2a_pb_scan.c:348), not every parameter
or after every potentially expensive renderer call. The outer worker also
acknowledges, with the existing flip-held guard. This creates host coupling to
previous command processing; it does not establish that every delay is required
by the guest, or that early clearing is safe.

## Retained prefix results

Evidence: `private/test_evidence/pfb_unpaused_01/pfb_prefix_summary.json` and
`pfb.csv`. 3,657 entries and acknowledgments pair without ambiguous, unmatched or
censored requests. Summed entry-to-ack wall time is 824.8475 ms within 2261.1584 ms
of capture; mean 0.225553 ms, median 0.1681 ms, p95 0.5822 ms, maximum 1.4086 ms.
This sum describes serial game-thread handshake intervals, not GPU busy time.
Atomic pre/post brackets sum to 0.3973 ms; maximum bracket is 0.0369 ms.

| Rank / category | Exclusive wall time inside paired waits | Confidence / interpretation | Likely next remedy | Risk / validation |
| --- | ---: | --- | --- | --- |
| 1. Command processing and other worker work | 544.3023 ms (65.99%) | High phase attribution in this prefix; CPU execution versus OS descheduling unresolved | Test narrower **existing safe-boundary** acknowledgment cadence after auditing dependencies | Earlier acknowledgment must not violate command ownership, flip holds or GET ordering; offline ordering fixture, then quiet paired acceptance |
| 2. Completion End/Flush and polling | 66.1295 + 115.2635 = 181.3930 ms (21.99%) | High wall attribution; pending event is real, GPU execution duration unknown | Investigate safe completion-query reuse/grouping only where guest visibility permits | Preserve actual completion and resource ownership; queued/mutation/error controls and measured completed-work benefit |
| 3. Geometry Map | 97.1188 ms (11.77%) | High call-wall attribution; blocking versus driver CPU unresolved | Investigate upload lifetime/sharing only after measuring reuse | Existing DISCARD/NO_OVERWRITE and owned-source requirements remain; include ownership costs |
| 4. Worker Sleep(0) interval | 2.0334 ms (0.25%) | High for this instrumented interval; other OS preemption is not measured | Do not tune yielding based on this trace | ETW context switches required before claiming scheduler-ready delays |
| Flip-held / readback Map | 0 / 0 ms | No overlap observed in this prefix | No pacing change supported | Preserve pacing guards and readback dependencies |

The phase rows are an exclusive partition of 824.8475 ms. Do not add the following
nested values to them:

- 2,064 completion queries; 2,003 observed pending. First-to-last false-poll spans
  sum to 141.0041 ms across the whole prefix; 111.2975 ms overlaps PFB waits.
  That overlap is only 13.49% of the PFB entry-to-ack sum and is already inside
  the completion-poll row. It does not measure total frame GPU duration.
- Last-false-to-ready observation gaps total 5.3643 ms across the prefix, p95
  0.0155 ms, maximum 0.9204 ms. They mix possible GPU completion after the last
  false result with polling/OS scheduling delay; the maximum is not proof of
  an avoidable scheduler stall.
- Flip pacing was unset and there were no phase-4 events. The default-off code
  is external/xboxrecomp/src/kernel/nv2a_pb_exec.c:4539. This excludes configured
  flip holds in this prefix, not every possible display/driver pacing effect.

## Capture failure and process lesson

Command (one run only):

```
python scripts/benchmark_checkpoint.py --name pfb_unpaused_01 --frames 600 --unpaused --pfb-latency --hrtf-reference --gp-dsp --gp-jit private/test_evidence/gp_jit_dll_01/punisher_gp_jit.dll --compact-inputs --deferred-readback --texture-write-tracking --protection-leases
```

The 1,048,576-event / 16-MiB cap was reached after 2.26 seconds. Of retained events,
472,494 are yield entries and 515,767 are phase-0 entries: rapid idle-loop phase
changes dominate the recorder. Overflow was not ignored: complete=0, exit 95,
measurement_complete=false, no frames.csv / FPS result. The game reached the
600-interval finish path, but that does not make the diagnostic complete.
Its run duration was 127.266 seconds; no second playthrough was performed.

The default analyzer rejects incomplete captures. Explicit `--allow-prefix`
retains complete_capture=false and prefix_only=true. This prevents a useful
partial observation from being silently promoted to an accepted benchmark.

Recorder locking, timestamp calls and idle-loop perturbation are uncalibrated.
The percentages describe this observed prefix only. Neither sustained dominance
nor a baseline-to-diagnostic speedup is established. The initial cap should have
been sized using an offline idle-worker stress fixture; do that before another
capture. Suppress/coalesce transitions outside pending requests while preserving
phase-at-entry and all request/ack/completion events, rather than just allocate
an unbounded trace. No larger capture is justified merely to obtain FPS.

## Three bounded next actions

1. **Validate a sparse recorder offline.** Stress at least 30 seconds of synthetic
   idle-worker/request interleaving. Require exact pairing, phase partition equality,
   retained completion brackets, disabled behavior and explicit overflow failure;
   remain below a fixed cap. Fail if transitions can lose a pending interval or
   alter acknowledgment. Compare its trace to the full-event reference fixture.
2. **Audit and prototype acknowledgment cadence at existing legal boundaries.**
   Use an offline synthetic command stream with long parameter runs, completion,
   flip holds, concurrent request writes and PUT/GET publication. Compare 256 versus
   64 headers and a bounded parameter-boundary alternative. Require identical
   command order/results, preserved completion/flip guards, and lower p95 handshake
   latency without meaningful worker-throughput regression. This proves only an
   offline opportunity. Reject an implementation that requires early fence success
   or skipping mutations; do not promote it from this trace alone.
3. **One short acceptance measurement only after those controls pass.** Use the
   same isolated checkpoint and paired/reversed quiet control/candidate windows,
   with a predeclared criterion: p95 latency reduction and lower frame mean/p95 in
   both orders beyond the observed repeatability band, unchanged fixture/scene and
   no correctness failures. If phase-0 scheduling remains the decision blocker,
   collect bounded context-switch/ready-thread ETW alongside the sparse timeline;
   if GPU execution is the blocker, use timestamp/disjoint queries. Fail acceptance
   for inconclusive/no gain. Mission completion and sustained combat stay separate.

Continue ownership, alias, completion and provenance gates. Stop treating PFB spin
samples as gameplay computation, treating sync wall time as GPU execution, or
optimizing Sleep(0)/flip pacing merely because a request is waiting. A targeted
service-cadence change is plausible; it is not yet a measured production win.

## Verification

Two PFB controls pass (native recording/overflow plus exclusive/nested accounting),
two existing dual-stack controls pass, six checkpoint harness controls pass, and
four patch-stack preservation controls pass. Patch reapplication is clean and
`python scripts/play_native.py --check` passes.
Three audio/graphics hook-linkage CTests and nine renderer/compact/bump/alias/
completion/protection CTests pass; the latter took 39.97 seconds. This is not a
new full 94-test run. Supported generation changed only recomp_0107.c.

Build logs retain an initial wrong test target (test_d3d11_renderer) and the
successful corrected target (test_renderer). Patch-application setup failures
(line endings/order) and their successful correction are retained too. The patch
applier preserved unrecognized state rather than overwriting it. All failures
and the rejected capture remain under pfb_latency_01 / pfb_unpaused_01.
