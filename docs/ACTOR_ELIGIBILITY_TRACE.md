# Original shot-query eligibility and the failed diagnostic target

The diagnostic selected D300D2 using handle validity, health, protected-state and
camera geometry, but omitted an original shot-query rejection. This was a test
selection error, not evidence that the native renderer or damage system was broken.

## Measured control

strafe_measured_live_01, unchanged native b73a7619, moves ten 50-ms pulses to
-0.9499588 world Z. Three settled aim corrections total 233 ms and reach
-0.350963 yaw/-0.450289 pitch degrees. All 81 retained-wall margin samples clear.
The frame still does not establish an actor at the aligned reference. Exposure
review rejects firing; no RT or collision tracer runs. Native controlled exit
143.750 s under 180-s ceiling, exit zero, no faults, immutable fixture unchanged.

Live read-only flags at object+0x80:

| Handle | Flags | Query-rejected bit 0x1000 |
| --- | --- | --- |
| CF00CE | 20380000 | clear |
| D000CF | 00380000 | clear (separately protected) |
| D100D0 | 20380000 | clear |
| D200D1 | 20380000 | clear |
| D300D2 | 00E81000 | set |

D300D2 also has this bit in the historical retained dump. Its health remains 20;
health and a world position do not establish shot-query eligibility. A new RDC
cd56d65c472e4c7babc8f14a7b0f44956a610f66fcc1c92aff59270499ed0980 was captured
successfully for later rendering inspection; no replay of that new frame is
claimed in this milestone. Existing wall-mesh analysis used the previous capture.

## Original-code evidence

Read-only Ghidra exports under private/test_evidence/actor_eligibility_01:

- 0015E6D0: at 0015E6F2 loads object+80; 0015E6F8 tests AH,10; 0015E6FB branches
  to the zero return at 0015E719 when bit1000 is set. Also rejects types 12,5,3,2,10
  and identity matches against context+10/+48/+14. Null candidate returns one in
  this callback; diagnostic actor selection still requires an actual valid actor.
- 000F1280: releases attached state, calls 000F2200 for bit80000 objects, then
  sets bit1000 at 000F143D. This routine has broader effects than changing a flag.
- 000F1450: clears bit1000 at 000F146F/000F147B and may invoke 000F21B0.
- 000F2200 clears bit100000 and conditionally invokes 001ADDD0; 000F21B0 sets
  bit100000 and conditionally invokes 001ADF60. Those helpers manage referenced
  structures at actor+3CC and other object types. Their analysis labels do not
  establish an exact engine subsystem name.
- 00027D90 excludes bit1000 during its list scan at 00027DC4.

The callback is used by the previously reviewed 00106530 weapon/target collision
queries. The exact broad name of bit1000 (hidden, disabled, dormant, etc.) is not
asserted. Its direct query rejection is sufficient to disqualify D300D2 for this
control. Do not clear this bit, force model visibility or bypass original queries.

## Implemented diagnostic correction and verification

Private eligibility.py mirrors the original callback. observer.py extends the
validated actor inventory with raw flags80, an explicit query-rejection field and
a conservative diagnostic-candidate field. It rechecks handle/table identity and
flags after reading, rejecting a changed observation. Passing this check still
proves neither visibility, hostility nor damage eligibility through every path.

An isolated probe compiles unchanged generated sub_0015E6D0 from recomp_0028.c,
with source/function hashes in provenance.json. All 560 combinations of candidate
presence, 14 object types, four flag values and five context relationships agree
with the Python predicate. Guest stack and preserved registers are checked by the
C harness. Historical D300D2 rejection, protected/self exclusion and a changed-flag
negative control pass. No original-console execution equivalence is inferred.

```powershell
cmake -S private/test_evidence/actor_eligibility_01 -B build/shot_eligibility_probe -A x64
cmake --build build/shot_eligibility_probe --config Release
python private/test_evidence/actor_eligibility_01/verify.py
```

## Next actionable control

Retained mesh queries show upper reference points at 0.85 or 0.95 of configured
actor height on CF00CE/D100D0 clear all 81 +/-0.1 samples from the original camera
position. Their fallback centers remain obstructed at the moved test position.
These fractions are geometric references, not verified head/bone coordinates.

run_eligible_upper.py is prepared to use CF00CE at fraction 0.85 without movement,
with fresh original-query eligibility checks, settled aiming, full sampled wall
clearance, explicit visible exposure and at most one collision-traced shot. It
has not run. Do not repeat D300D2 controls. Actual actor collision, damage/reward,
mission completion and sustained gameplay remain open gates.
