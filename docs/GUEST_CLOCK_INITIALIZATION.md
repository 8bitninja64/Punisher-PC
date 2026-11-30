# Guest clock initialization fix

The runtime's shared RDTSC origin could be observed before initialization. The
first thread wrote a nonzero frequency and then obtained the origin; another
thread skipped initialization upon seeing that frequency and subtracted zero.
This could produce a large timestamp followed by a backward jump. The fix uses
InitOnceExecuteOnce to publish the frequency/origin pair together. The existing
733,333,333-Hz rate, split arithmetic and clock source are unchanged. No frame
pacing, GPU completion, alias handling or guest instruction was modified.

## Title evidence and scope

Read-only Ghidra exports from the original XBE confirm sub_001CA170 executes
RDTSC and writes EDX:EAX to the caller's output, while sub_001CA181 returns
0x2BB5C755 (733,333,333 Hz). Generated counterparts in recomp_0040.c agree.
The lifter already routes RDTSC through xbox_ReadTimeStampCounter. This rules out
a simple CPU-frequency mismatch in that wrapper, not every simulation timing bug.
Kernel performance-counter imports are a separate paired host QPC/frequency API;
no evidence here shows the title mixing their units with its RDTSC wrapper.

## Reproduced defect and validation

A deterministic two-thread fixture calls the actual extracted runtime function
and blocks first initialization after the frequency write. Constant mocked host
QPC means every correct guest return must be zero. Old implementation returns
733333333000000 on the second thread (1,000,000 guest seconds), followed by zero.
The once-initialized candidate blocks that observation and all results are zero.
Frequency initialization executes once. The old-code control must exit exactly 1;
setup/timeout failures are not accepted as proof. Fixed control exits zero.

Real host-clock controls bracket guest reads independently with host QPC. Four
intervals per implementation pass their bracket-derived bounds. Thus baseline and
candidate agree on the intended steady-state rate; the benefit is safe concurrent
first use. No game-speed improvement is claimed. The test was reproduced after
integration using the reviewed patch source. Exact commands: tools/clock_probe/README.md.

Integration uses framework patch 53 (tsc-initialization-once). The first attempt
failed during scratch reconstruction due to CRLF patch context, before runtime
mutation. Normalizing that new patch to LF allowed the standard preservation-aware
workflow to apply it. Failure logs are retained. Prior native 13515c00 executable,
symbols and receipt remain in combat_effect_current_01/failed_build.

New native SHA-256:
b73a7619c050865eccc68c2d95484a418ce634e20548b01b1a6ae5ecec8a325e.
PDB: a0a782178db91c1b6551557963ead711e6fb14d12fcee27b516693c6afa98bc9.
Full build and launcher preflight pass. Native regression results are recorded
with the final evidence receipt. No game run on this new executable is claimed.

This is not proof that the race caused the previous combat result, a live startup
failure, or the old post-death TLS fault. Normal title simulation speed still
requires tracing how frame deltas reach gameplay, including pause/clamping and
slow-frame behavior. Next inspect those callers in retained disassembly; avoid
another long combat route solely to infer clock correctness from difficulty.

Evidence: private/test_evidence/clock_origin_01 (Ghidra exports, extracts/license,
patch receipt, deterministic and real-clock controls, native build and test logs).
Original assets/saves and the six unfinished paths are preserved.

Final verification: 95/95 native CTests pass in 137.08 seconds. All six unfinished
file hashes match. Logical size is 97.1845 decimal GB; no new game/partition fixture
was created. See clock_origin_01/final_report.json.
