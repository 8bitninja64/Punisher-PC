# Quiet current-build checkpoint gate

One bounded run on native SHA-256
13515c00cbe9b8f55d8e84c1ba197108b5e271f363d095b6467b72250d5f2b56
completed 600 unpaused Crackhouse section-2 intervals. Exit zero, no logged faults,
immutable save-fixture hashes unchanged. Scene00002.bmp was visually reviewed:
expected entry room, score 0002276 and ammo 008. Separate scene_review.json retains
that judgment; the original harness report remains untouched.

Command:
```
python scripts/benchmark_checkpoint.py --name quiet_current_gate_01 --frames 600 --unpaused --compact-inputs --protection-leases --gp-jit private/test_evidence/gp_jit_dll_01/punisher_gp_jit.dll --hrtf-reference
```

| Measurement | Result |
| --- | ---: |
| Intervals / measured wall | 600 / 16,707.7903 ms |
| Mean / median | 27.846317 / 27.237450 ms |
| p95 / maximum | 32.591135 / 42.192000 ms |
| Throughput | 35.911392 FPS |
| Intervals over 33.333333 ms | 23 / 600 (3.83%) |
| Intervals over 50 ms | 0 |
| Graphics thread CPU | 15,437.5 ms |
| Game thread CPU | 9,781.25 ms |

CPU counters run concurrently and are not added to frame wall. GPU duration was
not measured in this run. Stack sampling, PFB recording, GPU timestamps and
RenderDoc are disabled; report.profile=false. Ordinary runtime logging and frame
counters remain. No instrumentation deadline was set; the existing 160-second
watchdog remained. Total process duration including startup was 127.063 seconds.

This passes a conservative mean-and-p95 interpretation of the provisional
33.3-ms gate for this one fixed checkpoint view. It does not establish every
frame under budget, sustained combat, other fixed scenes, normal simulation
speed, full mission completion or campaign fidelity. No rendering optimization
was integrated, and there is no matched historical A/B comparison: do not report
this as a gain over 29.41 FPS or compare it as a gain against diagnostic runs.

The result justifies moving to bounded functional integration; it does not justify
a broad mission attempt before the other documented gates. The next useful
scenario must test a current gameplay assertion, with an explicit timeout and
preserved failure evidence, rather than repeat idle performance tuning.

Evidence: private/test_evidence/quiet_current_gate_01 (manifest, build receipt,
frames.csv, report, scene review, tail summary, preservation). All six originally
unfinished paths match their starting hashes. No production source changed.

Storage: 96.5986 decimal GB. Completed gpu_timestamps_live_01 partition scaffolding
was archived at private/analysis/storage_quiet_gate_20261118; all five full
reconstructed SHA-256 values matched before exact-path retirement. Its 131,072-byte
extent archive and restore script remain. Ordinary saves/assets were untouched.
The quiet run has its own isolated fixture; no full asset copies were created.
