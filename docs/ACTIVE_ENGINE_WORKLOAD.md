# Active engine workload — 2026-11-18

The unchanged native b73a7619 runner completed900 measured flip intervals while
receiving an ordinary scripted input sequence. This is the first retained current
benchmark here that deliberately places these inputs inside its measurement
window. It is not a candidate/control comparison or sustained-combat acceptance.

## Result

| Quantity | Measured result |
|---|---:|
| Completed intervals |900|
| Measured wall duration |26.665s|
| Mean / median frame time |29.628 /28.755ms|
| p95 / maximum frame time |35.333 /64.438ms|
| Mean completed-flip rate |33.752fps|
| Frames above33.333ms |99/900 (11%)|
| Graphics-worker CPU |24.781s,92.9% of one core over the window|
| Game-thread CPU |15.344s|
| Process CPU |59.563s across all threads|

Thread CPU overlaps wall time and other threads; none of these quantities should
be added together. No GPU timestamp durations were recorded in this run.
Consecutive180-frame block means are28.225,30.262,30.097,29.917,29.636ms;
all block averages exceed33fps. This supports the provisional30fps *average*
engine target in this workload, not locked30fps, broad campaign performance or
accurate simulation in every state. Existing title clock evidence is separate.

## Scope and verification

All24 live commands fired after measurement started. The fixed sequence takes
about16 seconds including queue releases; the rest of the window settles normally.
Commands include eight trigger pulses and attempted forward/back and camera
input. The25% stick commands normalize to zero under the original30% deadzone;
this historical run does not demonstrate movement or camera exercise. No game-state patch or encounter solver.

The pre-measurement scene00004 and near-end scene00009 were viewed: expected
Crackhouse room, score2276/ammo008 at both endpoints. These endpoint images do
not prove every shot or distinguish reload behavior. Input delivery is proven by
the runtime's fired-step log; actual sustained enemy combat is not established.
One verification capture request at18 seconds creates a short BMP burst and adds
capture overhead. Keep the entire reported window; do not silently remove slow
frames or label it quiet performance. No RenderDoc or stack sampling ran here.

Process completed cleanly after137.156s, no recognized fault lines, immutable
fixture hashes unchanged. Native executable and all six unfinished-file hashes
match prior receipts. No native rebuild or new native CTest claim.

## Reproduction and harness checks

The command below now selects workload version2(40% sticks); it does not
reproduce the historical25% inputs. Exact old commands remain in report.json.

```powershell
python scripts/benchmark_checkpoint.py --name UNIQUE_ACTIVE_RUN --frames 900 --active-workload --compact-inputs --protection-leases --gp-jit private/test_evidence/gp_jit_dll_01/punisher_gp_jit.dll --hrtf-reference
python -m unittest discover -s tests -p test_checkpoint_benchmark.py
```

Eight harness tests pass, including24-command/16-second bounds and rejection of
scheduled-but-unfired or missing inputs. The new mode waits for the runtime's
measurement-start acknowledgment, records requests/delivery and requires a fresh
verification image. At least900 frames are required; pre-measurement smoke mode
cannot be combined. Existing quiet mode retains its old log-reading behavior.
The executed script is retained separately from that final non-active-mode refinement.

Evidence: private/test_evidence/engine_active_workload_01, including report,
review, frames.csv, input log, images, manifest and executed_benchmark.py.
Partition scaffolding is recoverable from storage_engine_active_workload_01;
full reconstruction hashes were checked before exact retirement. Six completed
runs' duplicate caches are recoverable via storage_active_workload_headroom.

## Engineering implication

Do not spend more boots proving this checkpoint's average speed or chase another
small arithmetic microbenchmark. Host graphics CPU still saturates one core;
tail latency remains visible. The next engineering task should address a concrete
remaining runtime/fidelity defect or a measured whole-path graphics change.
Broader gameplay acceptance remains open, but individual hostage scenarios are
not the unit of engine development.

## Version2 live input validation

Version1's25% stick values(raw8191) normalize to zero under the original game's
30% deadzone. The retained ControllerPoll Ghidra trace selects processed mode0
for both sticks. The unchanged generated normalizer passes96 value/ABI cases;
40%(raw13106) becomes0.166605622. This is a harness error, not a game-input fix.

Version2 uses40% and records its version/strength alongside the exact commands.
One bounded b73 run(engine_active_v2_validation_01) delivers all24commands,
completes900frames and exits0 with unchanged fixture/no faults. Of109 read-only
observations,107are valid:maximum player displacement0.588406m, maximum camera
basis-vector difference0.248950, health3 throughout valid samples. Two reads
at27.172/27.438seconds fail near exit and are retained as invalid. The late
scene00009 shows live gameplay/ammo001. This qualifies short input activity,
not sustained survival, campaign play or an optimization gain. No RenderDoc
needed because the existing original-code trace resolves this input question.

Evidence:workload_stick_01/{provenance,live_gate,live_observations,live_result,review}.json.
Twelve harness tests pass. Next use the same v2 workload on both sides of the
register-span sustained comparison; do not compare its FPS with v1 as a gain.
