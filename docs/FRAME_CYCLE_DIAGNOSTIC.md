# Active frame cycle diagnostic — 2026-11-19

Question: do slow frames use more CPU execution, or show long wall intervals
without corresponding thread activity? Existing per-frame GetThreadTimes counters
are too coarse to settle this. WPR is installed but the unsandboxed token remains
medium integrity with Administrators deny-only; historical recording failed with
0x80070005. Status confirms no recording. No repeated start or tool installation.

Added optional `PUNISHER_BENCH_CYCLES=1` / benchmark `--thread-cycles` recording
of QueryThreadCycleTime deltas for graphics and game threads. Normal play does not
enable it. Default CSV columns remain unchanged. Query failures, regressions and
invalid options fail explicitly. Rows are buffered until the final measured flip.
The harness requires both cycle columns and the complete requested frame count.

The actual recorder fixture passes7 tests, including enabled/disabled schema,
positive cycle accounting, invalid options, partial capture and output errors.
Existing checkpoint harness8 tests pass. No new full native CTest claim.

## One bounded run

Diagnostic executable SHA256:
19c0d0f526bc5a6ea65eb34e1b14d5f6d21d2a135c9631766f3a0ef0b1f96e31.
This is **not** b73. Its build/source/PDB receipts are retained in
private/test_evidence/thread_cycles_build_01. The sandboxed build stalled before
compilation; its identified process tree was stopped before a successful
unsandboxed build. Exact normal b73 executable/PDB/receipt were restored before
launching the diagnostic executable from its separate evidence directory.

engine_thread_cycles_01 completes900 frames and all24 active input commands,
exits0 after137.328s, no recognized faults, immutable fixture unchanged.
Average completed-flip rate33.6355fps. This is diagnostic absolute throughput,
not a candidate/control speedup. The existing18-second verification capture is
included; no RenderDoc or stack sampler ran. Endpoint images show the expected
Crackhouse room, score2276/ammo008; they do not prove individual shots or combat.

| Group | Frames | Median wall ms | Median graphics cycles | Median game cycles |
|---|---:|---:|---:|---:|
| Within33.333ms |800|28.5974|68,522,892|42,593,169.5|
| Above33.333ms |100|35.4279|83,057,914|53,047,353|

Graphics cycles versus frame wall Pearson correlation is0.98137. None of the100
slow frames has graphics cycles at or below the all-frame median69,085,088.
The slowest frame is49.3048ms with113,158,688 graphics cycles. This supports
additional CPU execution on slow frames, rather than primarily wall-only gaps.
It does not identify useful work versus spinning, instruction count, or a
particular renderer operation. CPU clock/core changes can affect cycle counts;
never convert them directly to milliseconds or add the two threads to wall time.
There is no ETW ready/running/blocked split or GPU timestamp in this capture.

Do not change scheduling or flip pacing on this evidence. Keep completion and
alias protections intact. The next performance candidate still needs to reduce
actual host work with representative complete-cost evidence; no such fix is
promoted here. Detailed rows, analysis script and compact report are retained.

```powershell
python scripts/benchmark_checkpoint.py --name UNIQUE_CYCLE_RUN --executable private/test_evidence/thread_cycles_build_01/diagnostic/punisher_probe.exe --frames 900 --active-workload --thread-cycles --compact-inputs --protection-leases --gp-jit private/test_evidence/gp_jit_dll_01/punisher_gp_jit.dll --hrtf-reference
python -m unittest discover -s tests -p test_frame_deadline.py
python -m unittest discover -s tests -p test_checkpoint_benchmark.py
```

Five completed sparse partitions are recoverable from
private/analysis/storage_engine_thread_cycles_01; full reconstruction SHA256
checks preceded exact-file retirement. Original assets/saves and all six
unfinished source hashes are preserved.
