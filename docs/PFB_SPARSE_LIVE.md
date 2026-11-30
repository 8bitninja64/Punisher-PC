# Sparse PFB live capture — rejected

One bounded run was made after checkpoint 1de3d22, using current native
bcbbee98ac25abe24d5b14a4e04d9482391195003cc994994b1045a8cd250e97 and its
matching preserved PDB/receipt. No production renderer change was made.

```powershell
python scripts/benchmark_checkpoint.py --name pfb_sparse_live_01 --frames 600 --pfb-latency --unpaused --compact-inputs --protection-leases --hrtf-reference --gp-jit private/test_evidence/gp_jit_dll_01/punisher_gp_jit.dll
```

The expected Crackhouse scene was visually verified (score 2276, ammo 008), and
the immutable fixture hashes stayed unchanged. The last scripted input arrived
at process time 98.875 s. Measurement started, but the existing 160-second runtime
watchdog exited with code 3 at process time 161.406 s before 600 intervals were
completed. No frames.csv or pfb.csv was finalized. This is **not** an accepted
benchmark, a complete PFB trace, a deadlock diagnosis, or gameplay acceptance.
All logs, the failed executable/PDB, receipt and screenshot hashes are retained
under private/test_evidence/pfb_sparse_live_01.

The coarse renderer log already reported 10.70, 11.17 and 11.06 FPS before the
PFB recorder started. During measurement the coarse reports were 8.99, 13.59,
9.79, 8.65 and 8.08 FPS; flips continued from 7,264 to 7,755 across those reports.
These reporting windows are not benchmark intervals. The pre-capture slowdown
rules out active recorder contention as the sole explanation. Environment versus
build, workload, and completion behavior remain unresolved. Do not compare these
numbers to the historical accepted short window as a controlled regression.

## Actionable measurement failure

FrameBenchmark writes all evidence only after the requested number of flips
(src/renderer/frame_benchmark.h). A fixed watchdog plus a frame-count target
silently loses buffered evidence when execution is slower than anticipated.
This run exposes that design problem; simply raising the watchdog repeats it.
The harness correctly rejects exit 3, although its fault_lines list does not
include the WATCHDOG marker. Preserve the failed run as-is.

Before another run, implement and offline-test an opt-in diagnostic wall deadline
that finalizes partial evidence with an explicit non-success status on the worker
thread. Normal gameplay and all completion semantics must remain unchanged.
A partial trace must never count as the requested 600-frame acceptance. Then use
the smallest window needed for handshake attribution, not another long run to
recover the same scene. The pending-event slowdown may be intermittent, so retain
CPU wall versus thread CPU and completion state separately. No performance fix
is justified by this failed capture.

Storage preflight retired only five fully recoverable historical sparse partition
placeholders after full SHA verification; original saves remain untouched. During
this run the project measured 95.876 decimal GB, below 100 GB. A new fixture needs
another storage preflight. See STORAGE.md for recovery instructions.

## Deadline implemented

Implemented opt-in diagnostic wall deadline (PUNISHER_BENCH_MAX_MS / harness
--max-measure-ms). At the next completed flip it flushes real CPU/PFB and frame
buffers; partial completion exits 97, logs BENCH PARTIAL, and is reported only
as partial_metrics. Normal gameplay and completion/fence checks are unchanged.
Five actual-recorder deadline tests, seven harness tests, launcher check and six
affected native renderer/alias/completion/protection tests pass (26.01 s).
New native SHA: 2d29114750b428f423295d392bcf8ffba1291041984db7005f04e0e892887af7.
No live run on this build yet; this is evidence-retention work, not an FPS gain.
Evidence: private/test_evidence/frame_deadline_01. Initial synthetic disabled
fixture timeout was fixed by reducing its sleep-loop count, not raising limits.

Deadline checks occur only at completed flips, so a stuck graphics worker still
requires the original watchdog. A complete PFB file means its retained interval
was flushed, not that the requested benchmark frame count completed.
