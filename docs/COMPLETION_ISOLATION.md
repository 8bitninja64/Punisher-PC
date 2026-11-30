# Completion wait isolation — 2026-11-18

This is an offline diagnostic, not a game performance improvement. Production
renderer and executable bcbbee98... are unchanged. Evidence is retained in
private/test_evidence/completion_isolation_01.

## Findings

The bare D3D11 probe completed 192 queries in 0.406 seconds (two reversed orders,
16 queries per variant). Event-only steady groups averaged 0.045–0.066 ms polling;
the first group averaged 0.244 ms with a 2.909 ms maximum. Back-to-back timestamp
queries reported zero GPU duration and changed polling behavior substantially.
They do not measure the historical renderer workload or establish a useful fix.

The copied renderer fixture then completed all 2,048 reference iterations, with
2,049 instrumented waits including setup. Exclusive poll wall totaled 189.264 ms:
98.018 ms inside GetData, 65.569 ms around SwitchToThread, with the remainder in
loop/clock overhead. These are CPU wall scopes, not GPU durations. Instrumentation
perturbs polling and no performance comparison is claimed. Process wall was
4.560 seconds, including initialization; measured loop wall was 273.486 ms.

Crucially, the unchanged native completion tests subsequently passed: normal
4.04 s, reference 4.36 s, queued 4.22 s. This falsifies a persistent deterministic
reference-test failure in this environment, without resolving its earlier cause.
The earlier 20-second pending-event traces remain valid observations. No source
fix, timeout extension, or early acknowledgment caused this recovery. Treat it
as intermittent until reproduced and attributed, rather than claiming it fixed.

A bounded 64 MiB-buffer WPR GPU/scheduling profile validates, but Windows denies
recording with 0x80070005. WPR status confirms no active recording. No ETL exists.
Administrator tracing privileges would be needed for that measurement; no tool
installation or privilege change was attempted. RenderDoc's retained frame cannot
answer this CPU scheduling question, so no new frame capture was taken.

## Next decision

Do not change polling policy based on these measurements. Retain the isolated
split fixture to attribute GetData versus yielding if the slow condition returns.
Use a bounded sparse PFB live capture only for the outstanding game-thread/worker
handshake question, with storage preflight and current executable identity. Keep
GPU execution separate from pending-event wall time. Gameplay, sustained combat,
and mission completion remain unverified.

## Verification

Full unchanged native CTest suite: 94/94 passed in 218.59 seconds; reference
completion passed again in 3.19 seconds. Launcher check and 192/2,049-query
diagnostic scope/completeness checks pass. No production behavior changed.

Full CTest log: private/test_evidence/completion_isolation_01/ctest_full.log.
All six unfinished files match their original hashes; native executable SHA-256
remains bcbbee98ac25abe24d5b14a4e04d9482391195003cc994994b1045a8cd250e97.
