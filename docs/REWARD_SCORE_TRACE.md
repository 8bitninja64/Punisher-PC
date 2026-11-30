# Reward conversion and score observation

The unchanged score in the earned-charge test is not enough to diagnose a combat
defect. Original code maintains pending rewards separately from the HUD total.
No production fix is justified by this investigation, and no additional game
session was run.

## Conversion hypothesis tested

Read-only Ghidra exports from the original XBE identify `0001D820` as a float
wrapper around `0024AB1A` (ceil), using `0024EF3E` to change/restore the x87
control word and `0024EDDD` to round. The original control constant at `0038AA48`
is `0x1B3F`. Reward sites then call `0024D190` for integer conversion.

An isolated executable extracts those five generated functions unchanged, with
source/function hashes, the actual generated runtime header, and the original
constant. It passes 276 cases: 23 finite positive/negative inputs, four rounding
modes and three precision settings. Checks cover ceiling/integer results, guest
stack, floating-point stack/control, and preserved registers. Unexpected
exceptional helper paths terminate with error; they are not success stubs.
NaN/infinity, exception handling, and all runtime call sites are outside scope.
This rejects the narrow hypothesis that ordinary finite reward conversions are
being lost by this generated chain. It does not prove combat or HUD correctness.

Private evidence: `private/test_evidence/reward_conversion_01`, including
`prepare.py`, unchanged extracted functions, `main.c`, receipts, Ghidra exports,
build logs and `result.log`. Build commands:

```powershell
python private/test_evidence/reward_conversion_01/prepare.py
cmake -S private/test_evidence/reward_conversion_01 -B build/reward_conversion_probe -G "Visual Studio 17 2022" -A x64
cmake --build build/reward_conversion_probe --config RelWithDebInfo --parallel 1 -- /nr:false
build/reward_conversion_probe/RelWithDebInfo/reward_conversion.exe
```

## Separate pending reward from displayed score

Original `00105D50` clamps a negative player+`0x14F8` to zero, multiplies it by
player+`0x14F0`, adds that result to the current record's +`0x15C`, then resets
pending reward, multiplier and counter. Mode 3 skips banking. The generated
counterpart is `private/generated/xboxrecomp/recomp_0020.c:3548`; the original instruction range is `00105D50..00105DA6`.

Original HUD instructions `000A0B4D..000A0BAC` sum +`0x15C` across records of
stride `0x160`, from `[player+0x137C]+0x808` through `[player+0x38]`, inclusive.
Mode 2 uses only the current record. Pending reward is rendered separately after
`000A0BFD`. Generated code: `recomp_0011.c` around lines 25003..25110. These are
inspection references, not edits to generated code.

In the retained **historical** `effect_header_write_03` dump, both player globals
resolve to `0xC7DA10`. Records `0x3DAD90..0x3DB1B0` contain scores
`[0, 0, 2276, 0]`, reproducing HUD 2276 exactly. Current-record score and pending
reward are both zero. Thus neither individual field is a valid HUD-total oracle.
This dump is not evidence of score state during the current-build firing test.

The private `score_observer.py` reads this state without writing it. It validates
pointers, bounds the record span, and rechecks pointer/mode identity after sampling.
`verify_observer.py` passes the historical total, a mode-2 control and malformed
span rejection. External reads remain asynchronous, not an atomic snapshot.

## Current-build bounded observation

`reward_score_live_01` completed on unchanged native b73a7619 in 174.422 seconds
(210-second ceiling), controlled exit zero, no logged faults, immutable fixture
unchanged. Its 810 read-only samples reproduce HUD total 2276 from the same
section-record layout, so the historical score interpretation now has a live
current-build control. Pending reward stays zero and charge stays 1.5374999046.
The observed guest timer advances 17,176 ms across the paused/unpaused sequence.

This is **not a combat pass**. The previous successful timed aiming sequence did
not reproduce the hit: scene 00020 shows the target right of the reticle before
the final shot sequence. The later unpaused window adds no reward. Scene 00031
shows ordinary enemies and reloaded ammo 8. Actual PAD execution, frames, inputs,
manifest, raw samples and summary are retained. No Slaughter setup or memory
writes were used, and no RenderDoc capture was warranted by matching HUD state.
Fixed wall-time joystick replay is insufficient as a repeatable hit oracle.

To improve the next observation, read-only original-XBE exports identify object
lookup `000EE6C0`: slot = low 16 bits of handle, slot < 2048, pointer table at
`0045E290`, non-null object and exact full-handle match at object+0x10.
`00030EA0` additionally requires type zero at +0xC (with two special handles).
The previously inspected reward/death predicate reads the actor value at +0xD4.
Do not infer that every type-zero actor is an enemy, visible, or still alive.

Private `combat_actor_01/actor_observer.py` inventories type-zero actors without
writing memory. It bounds reads, preserves the guest alias address, validates
slot/handle identity and rechecks identity after reading. On the historical dump
it finds 51 matching actors; reused-slot and removal controls are rejected.
This validates observation mechanics, not current damage/death behavior. Reads
are asynchronous; a transition must not be joined across different full handles.

The prior session's partition scaffolds were preserved through full reconstructed
hash verification under `storage_score_gate_20261118` before retirement. Ordinary
saves, previous unique evidence, native binary and unfinished work remain intact.

## Next bounded gameplay question

Use visual feedback to align the target on the unchanged current build, observing
pending reward, multiplier/counter, per-section scores, HUD sum, charge and mode.
Allow an unpaused interval for reward banking. Require actual PAD execution and
matching frames. A confirmed kill needs visual/death-state evidence; charge alone
still does not establish it. If pending reward increases while HUD total remains
fixed, trace the banking trigger before changing reward arithmetic or rendering.
Do not repeat Slaughter-only testing or add another RenderDoc capture unless the
score state and displayed digits actually disagree. Include identity-checked actor
health transitions to distinguish misses from damage/reward failures; do not
repeat the fixed-duration aiming sequence without checking its resulting view.
