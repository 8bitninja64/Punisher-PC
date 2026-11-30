# Sustained engine workload — 2026-11-19

The unchanged b73a7619 native runner completed 4,800 measured guest-flip
intervals over 142.787 seconds. This extends the prior 26.665-second active
window; it is not an optimization comparison or campaign acceptance.

| Measurement | Result |
| --- | ---: |
| Mean completed-flip rate | 33.616 FPS |
| Mean / median interval | 29.747 / 28.986 ms |
| p95 / p99 | 35.798 / 42.250 ms |
| Maximum interval | 83.834 ms |
| Intervals above 33.333 ms | 545 / 4,800 (11.35%) |
| Graphics thread CPU | 132.969 s (93.12% of one core) |
| Game thread CPU | 81.875 s |
| Whole-process CPU | 314.734 s across concurrent threads |

CPU times overlap each other and measured wall time. Do not add them to infer
frame cost. No GPU duration, stack capture, cycle diagnostic or RenderDoc
instrumentation ran during this measurement.

Consecutive blocks starting at 0, 30, 60, 90 and 120 seconds average 33.285,
33.729, 33.645, 33.984 and 33.382 FPS. The final block lasts 22.767 seconds.
Frames belong to the block containing their start, so boundary frames can make
a block's summed duration slightly exceed or undershoot 30 seconds. There is
no progressive throughput decline in this window; longer sessions and other
scenes remain unverified. The result supports sustained average speed above
30 FPS in this workload, **not locked 30 FPS**.

## Workload and limits

Seven repetitions of the existing 24-command sequence deliver 168 ordinary
scripted commands across approximately112 seconds. The25% stick commands
were below the original30% deadzone, so this is not sustained movement/camera
coverage. Trigger pulses and all recorded timing remain real. Every step appears
in the fired-input log. The pre-measurement scene00004 and post-sequence
scene00009 were inspected: live Crackhouse room, score 2276, ammunition changes
from 008 to 002. No menu/death-screen substitution is visible in these checks.
This does not prove every shot, sustained enemy combat or mission completion.

One verification image request after the input sequence adds screenshot
overhead. All frames remain included. The process exits 0 after 253.266 seconds,
with no recognized fault lines and an unchanged immutable save fixture.
Normal executable and all six protected unfinished source files retain their
baseline hashes. No production code, build flags or runtime behavior changed.

Evidence: `private/test_evidence/engine_sustained_01/{report,analysis}.json`,
`frames.csv`, images, input log, exact executed harness and analysis script.
The manifest has the older generic active scenario label; the recorded
168-command request and final `sustained_workload=true` distinguish this run.
The subsequent harness label change is retained separately. `scene_verified`
in the automated report remains false; visual review above is a separate check.

## Reproduce

The current harness uses version2(40% sticks), so this command no longer
reproduces the historical25% workload. Retain old commands/timings as recorded.

```powershell
python scripts/benchmark_checkpoint.py --name UNIQUE_SUSTAINED_RUN --frames 4800 --sustained-workload --compact-inputs --protection-leases --gp-jit private/test_evidence/gp_jit_dll_01/punisher_gp_jit.dll --hrtf-reference
python -m unittest discover -s tests -p test_checkpoint_benchmark.py
```

The new mode requires at least 4,800 frames, all delivered commands, a fresh
verification image and at least 120 seconds of measured intervals. A 300-second
runtime watchdog and 305-second outer deadline remain bounded. Short active
and quiet modes retain their prior 160/165-second limits. Nine harness tests
pass; this is not a new native CTest run.

## Decision

Do not repeat this checkpoint to keep proving average speed. Host graphics CPU
pressure and roughly 11% over-budget intervals persist across the longer run.
Retain this as the active integration workload for a distinct architectural
candidate; require repeatable whole-run and tail benefit before promotion.
Do not reopen rejected compiler, decoder, downstream indexing or fixed-strip
GPU experiments. No observed rendering discrepancy warrants another RenderDoc
capture here. Broader gameplay/release acceptance stays open, without making
individual encounters the performance-development unit.

## Duration-aware completion

The original4800-frame gate ends before120s above40 FPS. An opt-in
`--min-measure-ms 120000` now requires both at least the requested frame
count and120 seconds, retaining every interval. It requires a binary receipt
whose frame_benchmark.h hash matches the current source; old builds fail before
save copies. Current normalb73 and experimental6cce were not rebuilt.

The recorder reserves100000 rows before measurement, exits partial/nonzero if
that ceiling arrives first, and retains deadline/watchdog failure behavior.
The harness requires runtime acknowledgment, actual logged/CSV count equality
and measured duration. Fixed-count mode is unchanged. The eleven real-recorder
and twelve harness tests pass; evidence benchmark_duration_01.

This is measurement infrastructure, not a speedup or a gameplay acceptance
gate by itself. The register-span diagnostic reaches GAME OVER; duration alone
cannot make that workload comparable. Keep liveness/scene checks and ordinary
inputs before promoting any candidate.
