# Bounded GPU timestamp capture

Opt-in diagnostic controls: `PUNISHER_GPU_TIMESTAMPS` (new CSV path) and
`PUNISHER_GPU_TIMESTAMP_TRIGGER` (existing file starts at next guest flip).
`benchmark_checkpoint.py --gpu-timestamps` supplies both and labels the run
as diagnostic. The next flip closes one disjoint-query interval. The collector
preallocates 1,024 pairs, issues End before/after each ordinary/resident draw,
and polls only at later guest boundaries using DONOTFLUSH. It never Flushes,
sleeps, spins, changes a guest fence, or makes guest memory visible early.
Normal launch creates no queries and performs no timing/file checks in draws.

`src/renderer/gpu_timestamps.h` caps pending collection at 64 boundaries.
Reports explicitly distinguish complete, empty, overflow, pending, invalid_clock
and invalid_order. Device/query/output errors stop through existing renderer
error handling. Existing output is refused. A stalled worker still needs the
existing outer watchdog; neither the diagnostic nor benchmark deadline rescues
an operation that never returns. If the process exits before collection, the
harness rejects the missing report.

[Microsoft's timestamp documentation](https://learn.microsoft.com/en-us/windows/win32/api/d3d11/ne-d3d11-d3d11_query)
requires timestamps inside a disjoint interval and a valid frequency. The
collector rejects disjoint/zero-frequency results and reversed timestamps.
The summarizer also rejects incomplete rows, overlap/order errors, nonfinite
CPU times and durations inconsistent with raw GPU ticks.

## Measurement interpretation

- GPU draw intervals: timestamp difference immediately around each draw command.
- GPU envelope: first start to last end. It includes gaps between commands.
- Envelope minus draw intervals: other GPU commands, CPU submission starvation
  and scheduling gaps can all contribute; it is not a classified idle counter.
- CPU draw-call wall: QPC around the corresponding API call, excluding timestamp
  issue calls. Driver upload/Map and state preparation are outside this scope.

Do not add CPU wall to GPU duration, call envelope GPU utilization, or attribute
all remaining time to the driver. Clears implemented as draws are included;
separate resource copies/clears are outside the per-draw sum. Timestamp commands
can perturb GPU scheduling. This is one instrumented frame, not quiet timing,
a calibrated queue-latency measurement or sustained gameplay acceptance.

## Offline verification

Real D3D11 collector: four complete intervals; two-interval overflow with two
skipped operations; both existing-output attempts rejected without changing bytes.
Five pure clock/order validity cases and disabled mode pass. Actual renderer:
ordinary two-draw capture and bounded 63-draw resident clip capture complete with
pixel controls. The first full resident fixture overflowed at 1,024 + 231 draws;
retained as an overflow test, not complete evidence. The bounded fixture runs
only the existing 16 clipping scenarios; normal renderer CTests keep all tests.

Six affected CTests pass in 26.29 seconds (ordinary, compact resident, alias,
completion, reference completion, protection leases). Seven harness tests and
two summary tests with ten invalid variants pass. Launcher preflight passes.
The initial fixture build's unavailable Sleep call was corrected before execution;
its log remains. No full-suite or campaign result is claimed.

Prior native 2d291147 executable, PDB and receipt are retained under
private/test_evidence/gpu_timestamps_01/before. Diagnostic native is
13515c00cbe9b8f55d8e84c1ba197108b5e271f363d095b6467b72250d5f2b56,
with 52 unchanged framework patches. Test/build evidence is gpu_timestamps_01.

## Current bounded live result

Evidence: private/test_evidence/gpu_timestamps_live_01, executable 13515c00 above.
One run, 120 completed intervals, exit zero, unchanged fixture, no logged faults.
Command: `python scripts/benchmark_checkpoint.py --name gpu_timestamps_live_01 --frames 120 --max-measure-ms 10000 --gpu-timestamps --unpaused --compact-inputs --protection-leases --gp-jit private/test_evidence/gp_jit_dll_01/punisher_gp_jit.dll --hrtf-reference`.

| Scope | Measured value | Interpretation |
| --- | ---: | --- |
| GPU intervals, 294 draws | 2.745920 ms | One instrumented frame, disjoint false, no skipped draws |
| First GPU start to last end | 21.170176 ms | Includes intervals and intervening gaps |
| Intervening gaps | 18.424256 ms | Other GPU commands, submission starvation and scheduling remain unclassified |
| CPU Draw/DrawIndexed calls | 0.023400 ms | Excludes uploads, state, CPU transforms and timestamp issue calls |
| Graphics thread CPU / window wall | 3156.25 / 3425.5546 ms | 92.1% of one core across 120 intervals |
| Game thread CPU | 2000 ms | Concurrent; do not add to graphics time to explain frame wall |
| Mean / p95 frame wall | 28.546288 / 34.019695 ms | Diagnostic only; not an accepted FPS improvement |

110 ordinary draws account for 0.921152 ms GPU; 184 resident indexed draws
account for 1.824768 ms. Queries became readable at the first subsequent poll.
This is readiness observation, not CPU/GPU clock calibration or queue latency.
The adjacent scene00002.bmp shows the expected Crackhouse checkpoint (2276/008);
scene_review.json records that review separately from the untouched harness report.
It is not an exact-frame visual equivalence oracle.

Prioritize host preparation, submission and dependencies over shader execution
optimization. This does not identify all envelope gaps as CPU work, prove a
particular Map stall, or authorize weakening completion. The prior dual-thread/PFB
result belongs to 2d291147; historical RenderDoc API wall belongs to e4c310ce.
Their measurements are not additive with this frame.

Rechecked pinned xemu pfb.c: NV_PFB_WBC reads zero without GPU completion. The
title KickOff calls 00323100 before publishing PUT. This supports a hypothesis
that host PFB servicing is over-coupled to previous work, but the native worker
also owns GET publication and flip holds. The existing parameter-cadence fixture
already fails that publication boundary. No cadence change is justified by the
xemu implementation alone; a distinct publication/ownership proof is required.

2026-11-29: rows end with `info0..info3` labels: viewport (w<<16|h), scissor (w<<16|h), combiner control word (or 0x80000000|textured without combiners) and stage program. `private/test_evidence/levels_01/gputs.py` groups a capture by them (docs/PS_SPEC.md).
