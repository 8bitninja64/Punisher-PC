# Current PFB and thread evidence — 2026-11-18

## Identity and scope

Native SHA-256 2d29114750b428f423295d392bcf8ffba1291041984db7005f04e0e892887af7,
PDB 9a2a4294b9efc2d4f94686b1d96b71fa0f4f891d0747b7332a036026dadd9a71,
52 unchanged framework patches, source checkpoint c656e26 plus preserved original
unfinished work. Evidence: private/test_evidence/pfb_deadline_live_01. Symbolizers
verified both binary hashes against the capture manifest.

One run completed 120 unpaused checkpoint intervals in 3,346.497 ms, exiting 0;
no faults, unchanged immutable fixture, both CPU captures and sparse PFB complete.
The expected Crackhouse scene was reviewed (score 2276, ammo 008). Whole process
was 113.860 s including scripted startup. The 10-second diagnostic deadline was
not reached. It is independently verified by actual-recorder synthetic tests.

This is **not quiet performance acceptance**: dual stack sampling and PFB locks
were active. Observed mean 27.887 ms and p95 31.847 ms are diagnostic only, not an
improvement over historical 33.999 ms or proof of sustained combat performance.
The preceding failed run on bcbbee98... showed coarse slowdown before recording;
it remains unexplained. Current pre-capture reports recovered to 36–39 FPS. The
recorded compiler options, GP JIT hash and framework patch hashes match the older
e4c310ce... capture; only recorder/header recorded source hashes differ. This is
not a controlled environmental or build A/B test.

## Diagnosis

The graphics worker is the leading CPU execution/submission bottleneck in this
window. Frame counters report 3,125 ms graphics-thread CPU during 3,346.497 ms wall
(93.4% of one CPU), versus 1,843.75 ms game-thread CPU. Process CPU is 7,125 ms
across multiple concurrent threads: do not add these counters to frame wall time.
Game-thread samples are 168/404 in event waiting and 144/404 in PFB polling
(77.2% together), so their wall-time presence is not gameplay computation.

PFB: 5,476 exact request/ack pairs, no overflow, ambiguity, unmatched ack or
censored request. Entry-to-ack upper bound mean 0.223330 ms, p95 0.5964 ms,
max 1.4085 ms; cumulative paired wall 1,222.9565 ms. Entry precedes the guest
store and acknowledgment is bracketed, so this is not exact hardware latency.

| Exclusive paired-wait scope | Measured wall | Share | Confidence / implication | Remedy and correctness gate |
| --- | ---: | ---: | --- | --- |
| Command and other worker work | 814.567 ms | 66.61% | High attribution, incomplete internal split | Reduce complete submission/transform cost; preserve state, guest writes, GET and command order |
| Completion End/Flush | 92.202 ms | 7.54% | High API wall, not GPU time | Share only truly redundant submission boundaries; prove all fences and visibility dependencies |
| Completion polling | 172.236 ms | 14.08% | High wall, pending-event evidence below | No early completion; GPU execution versus driver scheduling still unresolved |
| Geometry Map | 142.054 ms | 11.62% | High API wall, not GPU duration | Amortize upload ownership/submission if full workload wins; ring/unbinding/size-class retries remain closed |
| Yield/reschedule | 1.897 ms | 0.16% | Small in this capture | No scheduling-policy change justified |
| Flip hold / readback Map | 0 / 0 ms | 0% | Only during paired waits | Not permission to remove readbacks or pacing guards |

There were 3,043 completion queries; 2,931 observed S_FALSE. Their first-to-last
false spans total 214.264 ms across the capture, of which 167.085 ms overlaps PFB
paired waits and is **nested within** the 172.236 ms polling scope. Last-false to
ready observation averages 0.002374 ms, p95 0.0156 ms. Neither span measures actual
GPU execution. No evidence supports large post-completion scheduling delay or
flip pacing as the dominant cause here. Whole-capture phase totals are deliberately
unavailable in the request-scoped recorder.

Each thread has 404 samples, no unwind failures. Graphics first-application sites:
upload_vertices 60, sync 43, fetch_attr 32, lit_color 27, nv2a_pb_exec_method 25,
ffp_vertex 12. These are sampled wall stacks, not additive CPU timings. External
leaf modules include 52 NVIDIA-driver and 10 D3D11 samples; upload overhead includes
driver work, so optimizing memcpy alone is not supported. Sampler suspension was
15.164 ms graphics and 15.591 ms game, separately reported; perturbation beyond
suspension is uncalibrated. Sources: renderer/d3d11_renderer.cpp:780 (uploads),
:809 (flush), :1020 (owned resident queue), :1147 (sync); pinned framework
nv2a_pb_exec.c:567/:2005/:2121 (fetch/lighting/fixed vertex), nv2a_pb_scan.c:349
(ack cadence). No direct production fix is promoted.

## Next engineering decisions

1. **Measure complete owned grouping offline.** Reuse fixed_strip_groups_01 and
   existing CPU/GPU correctness fixtures; a separate probe must include snapshots,
   copying/rebasing, state admission, and the actual renderer queue. Compare CPU,
   existing per-strip GPU and owned consolidated GPU in both orders. Require exact
   pixel/command results, explicit mutation and boundary fallback, and consistently
   lower total cost including drain. Fail for ownership omissions, inconsistent
   benefit or altered completion. This is the best architectural candidate, not
   permission to lower the current GPU threshold or alter unfinished probe files.
2. **If grouping does not win, localize the 60 upload stack samples offline.**
   Reuse current RenderDoc frame and upload fixtures; partition Map, copying and
   Unmap and retain state/alias boundaries. Require measured full-workload benefit
   in both orders before a candidate enters play. Existing ring/unbinding/size
   variants remain rejected absent new mechanism-specific evidence.
3. **Investigate intermittent slowdown only when observable.** Use the retained
   copied renderer split fixture or a deadline-bounded diagnostic, not another
   long mission run. Success is attribution to CPU call/yield versus pending GPU
   work with matched identities; non-reproduction is inconclusive. Actual GPU
   execution/queue delay needs GPU timestamp or privileged ETW evidence. RenderDoc
   replay duration alone cannot supply that distinction.

Continue exact ownership, alias, mutation and completion gates. Stop treating PFB
spin as game computation, nested waits as extra frame cost, idealized consolidation
as a game speedup, or a passing build as mission completion. Short windows still
cannot settle campaign reliability, sustained performance, audio or visual fidelity.
