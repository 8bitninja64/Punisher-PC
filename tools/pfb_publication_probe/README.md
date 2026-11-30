# PFB publication prerequisites

Windows fixtures of the actual pushbuffer walker, privately extracted unchanged
guest helpers, and service ordering over synthetic registers. The fixtures do
not run the game or execute the GPU. Separate opt-in native trial helpers retain
their build/run receipts and preserve the normal executable during experiments.

## Integrated result

Normal development build `9070dff1` now includes the measured service through
receipt-gated launcher selection (`--serial-pfb` disables it). Production code
is in `src/pfb_service`; the SDK patch is recorded in the57-patch stack.
Worker/gate bytes and scanner/entry-hook source match the measured candidate.
Shutdown is registered during native graphics initialization and delivered once
by the existing diagnostic bridge after the last measured row, avoiding a hard
runtime dependency in renderer-only fixtures.

Qualification:95/95 native CTests163.87s,9/9 current-source fixtures0.40s,
4 receipt/report tests,15 launcher tests,18 harness tests;900 active-input
frames clean with24 commands delivered, unchanged fixture and reviewed scenes.
The active mean32.34959ms/p9538.447925ms is qualification with capture overhead,
not a matched gain or60FPS acceptance. Preserved-normal comparison also passed
(31.919799->28.896807ms mean;41.372705->33.064260ms p95), but this single noisy
pair is weaker than the repeated same-executable results below.

Evidence: `private/test_evidence/pfb_service_integration_01/qualification.json`.
Normal3cfd rollback remains loose. Measured e9ca exe/PDB are losslessly archived
under `storage_pfb_service_qualified_candidate_01` with verified recovery hashes.
Historical sections below document the steps leading to this integration.

```powershell
cmake -S tools/pfb_publication_probe -B build/pfb_publication_probe -A x64
cmake --build build/pfb_publication_probe --config Release --parallel 1
ctest --test-dir build/pfb_publication_probe -C Release --output-on-failure
```

Preparation guards the source replacement and title patch constants. Generated
title code stays in the ignored build directory. The receipt records source
hashes; the copied walker retains its upstream license. The two upstream tests
compile the SDK's existing walker regression suite against each variant.

## Findings (2026-11-19)

The original four tests pass. The reference intentionally demonstrates reset loss; its
passing test does not mean the reference preserves that reset.

* A maximum 2,047-word packet holds published GET at its header for at most
  8,192 bytes of packet progress. Actual title helper `sub_00322A70` returns the
  expected ring-normalized distances around the 0x2000/0x2400 thresholds.
  `sub_00322C90` first admits software patching at 0x2400, then rechecks at
  0x2000. Its patch headers begin 16 and 24 bytes past the fence address.
* A future patch written during an earlier packet is consumed by the actual
  walker. A negative schedule delays the write until after that location has
  been consumed: no wakeup occurs, despite a valid earlier distance observation
  and packet-local GET publication. The distance bound alone therefore **does
  not prove safe early acknowledgment**. This schedule is synthetic; whether
  the real guest handshake admits it remains an open question.
* Another negative case demonstrates why a multi-packet stale GET is unsafe.
* A real peer thread resets GET while the final submit callback is held. The
  reference overwrites all 64 resets. A final-publication compare/exchange
  prototype preserves all 64 and resumes correctly at the replacement ring.
  The reference's per-header publication is still a separate check/store;
  this prototype is not a complete concurrent-publication solution.

Source anchors: SDK `src/kernel/nv2a_pb_scan.c` (`nv2a_pb_scan`, `pb_consume`,
`nv2a_pb_resync`); private `recomp_0107.c` (`sub_00322A70`, `sub_00322C90`,
`sub_00322C20`, `sub_00323100`). The latter GET reader resolves off-ring CALL
positions using the fence list, so a simple ring-distance model is insufficient.
Retained original KickOff disassembly calls the PFB flush before publishing PUT.
Retained xemu PFB source returns the flush bit clear independently of GPU
completion; that alone does not establish a safe host-thread implementation.

## Decision and next gate

### Event-driven native candidate

`worker.h` waits on a request event, polls for at most 100 microseconds per wake,
then returns to sleep. The original graphics owner remains the fallback if the
guest store is delayed or permission is closed. Startup, request signaling,
permission changes and shutdown are protected against handle lifetime races;
API failures terminate the experiment explicitly. Shutdown closes permission,
signals stop and joins before releasing the register pointer.

The seven core fixtures pass, including 16 worker lifecycles and deterministic
expiration notifications. The exact candidate scanner also passes the upstream
walker suite with servicing enabled and disabled (9/9 tests, 0.44s), including
balanced permission transitions. Native wiring opens only during the DMA walk,
closes before final submission/publication, and uses compare/exchange GET
publication while enabled. Backend completion, resource coherence and original
command reads are unchanged. No title-generated source is edited.

`prepare_native.py` records original/candidate sources and patches;
`build_native.py` restores exact normal sources/exe/PDB/receipt in `finally`.
The first preparation rejected an ambiguous submit anchor before any source
mutation; a narrower anchor fixed it. Candidate `da5fac7b` completed one120-frame
run cleanly with unchanged save fixture and reviewed live scenes00003/00004
(2276/008). Its mean30.9693ms/p9542.6635ms are qualification data, not a matched
gain. The benchmark's direct ExitProcess bypassed the atexit worker report, so
that run does **not** establish acknowledgment counts or joined native teardown.

Revised candidate `e9ca8cde` adds explicit worker shutdown/report **after** frame
measurement output. Its separate120-frame admission passed with106494 cumulative
clears and7636 expirations, joined shutdown, unchanged save fixture and reviewed
live scene00003. Counts include loading. `run_native.py` requires that joined
report with positive clears; admission is tied to the exact executable hash.

Four quiet600-frame runs passed the same-executable option-off/on gate in both
orders. No concurrent builds, profiling or RenderDoc. All runs exited cleanly,
preserved the fixture and had live gameplay scenes visually reviewed.

| Order | Control mean / p95 (ms) | Enabled mean / p95 (ms) | Reduction mean / p95 |
| --- | --- | --- | --- |
| Off then on | 30.175077 / 35.296925 | 29.081822 / 32.085405 | 3.62% / 9.10% |
| On then off | 30.009292 / 35.257865 | 28.809110 / 31.905610 | 4.00% / 9.51% |

Process CPU, including the helper, fell41625->33046.875ms and
42796.875->33390.625ms. CPU totals overlap wall time and one another; do not add
their reductions to frame time. Enabled averages correspond to34.39/34.71FPS,
not sustained60FPS or combat validation. Evidence: `acceptance.json` and
`pair_01.json`/`pair_02.json` in `pfb_service_native_03`.

Production qualification subsequently passed, as recorded above. Retain the
disable/reference mode; sustained combat,60FPS and campaign acceptance remain open.

Evidence: `pfb_service_native_02`, `pfb_service_live_01`,
`pfb_service_native_03`. Completed run partitions/cache were archived with full
reconstruction verification. Historical batch/program candidate binaries were
losslessly archived under `storage_pfb_service_binaries_01`; receipts remain.
Superseded da5 exe/PDB and historical register-span exe are now archived in
`storage_pfb_service_superseded_01` and `storage_pfb_service_reference_01`, each
with a full reconstructed hash/length verified before retiring the loose file.

### Host service gate prototype

`service_gate.h` supplies an experimental owner-controlled permission gate.
The acknowledgment holds a shared SRW lock through an atomic clear of only
PFB bit16. The owner changes permission exclusively, so a close waits for an
already admitted acknowledgment and denies later requests. The helper never
reads the non-atomic flip structure or writes GET, semaphore or completion
state. Permission starts closed.

`service.c` forces 64 admitted-ack/close interleavings using real host threads,
updates unrelated register bits concurrently, and checks that a request posted
after close remains pending. It runs the actual flip-hold implementation through
stall, unreleased poll and vblank release, with only the owner updating gate
permission. All six fixture tests pass (0.16s). Evidence:
`private/test_evidence/pfb_service_gate_01`.

This gate is **not yet connected to the native runtime** and does not contain a
worker scheduling policy. Native wiring must start closed, open only for a
valid owner-approved DMA segment, and close before final GET publication and
flip polling. Service teardown must join before register storage is released.
Do not open from the helper or let it evaluate flip state. An event-driven wake
from the existing guest flush-entry hook is a candidate; that hook precedes the
request store, so a bounded pending-store protocol is necessary. An always-busy
poller is not justified by these correctness tests. Measure complete native
mean/p95 and process CPU, including the service thread, before promotion.

### Actual guest handshake follow-up

`handshake.c` adds a fifth test using four unmodified, privately extracted
functions: the complete fence wait, GET reader, fence-list lookup and distance
helper. Eight deterministic scenarios cover a future event, a late patch,
packet-local lag, both sides of the exact 0x2000 recheck threshold, deliberately
excessive stale GET, and two off-ring paths (current-cursor fallback and actual
short fence-list lookup). Final 5/5 CTests pass in 0.10 seconds.

The late-patch result refines the earlier negative test: **the real guest
recheck restores NOPs and avoids sleeping when progress is too close or past the
patch**. Missing that wakeup is not by itself a deadlock. Excessively stale GET
can still select the event-wait branch incorrectly. Off-ring resolution also
selects restoration in the two tested configurations.

Flush, progress, completion-latch consistency and kernel event availability are
controlled synthetic boundaries. The fixture records a missing event before
simulating a kernel return; it does not manufacture a claim of actual GPU/kernel
completion. Access-count and CTest time bounds fail runaway execution. It does
not cover the long fence-list path, optional guest callback, all counter wraps,
or concurrent host flip state. Full original generated source hashes remain in
the receipt; generated function bodies stay ignored. Evidence:
`private/test_evidence/pfb_handshake_01`.

No production integration and no FPS claim. Tests measure correctness of forced
interleavings, not gameplay incidence or timing benefit. RenderDoc cannot answer
this CPU publication-order question; retained GPU captures remain historical.

Before separating PFB service from rendering, model the complete guest
patch/flush/recheck/sleep handshake, including off-ring CALL fence resolution,
flip hold ownership, and publication at every boundary. Preserve real backend
completion, alias coherence and fresh resource reads. A candidate must first
pass those adversarial checks, then bounded native admission and quiet matched
mean/p95 comparisons. Do not retry rejected micro-optimizations unchanged.

An initial upstream-wrapper build failed with duplicate register-span stub
LNK2005; the upstream test already defines that stub. Removing only the extra
generated stub fixed the fixture build. Final evidence is retained under
`private/test_evidence/pfb_publication_01`.
