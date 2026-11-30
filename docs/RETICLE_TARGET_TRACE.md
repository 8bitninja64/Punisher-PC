# Read-only selected-target diagnostic

The original game exposes selected-target state that can make the next combat
test more reliable than aiming from screenshots alone. The diagnostic now has offline
and bounded live validation. No production change was made.

## Original-code evidence

Read-only Ghidra exports of the original XBE establish:

- `00107F70` reads player+`0x560`. Special handles -999/-998 resolve through
  `0040506C`/`00405070`. Ordinary handles use `000EE6C0`'s full identity checks
  and additionally require object+`0x80` bit `0x80000`.
- `00107D40` checks the selected object is type zero, rejects the actor predicate
  at `0003F520` (actor+`0xAE8` bit 3), requires `0003E800`'s protected bit at
  actor+`0xB04` bit 20, then tests player+`0x564`.
- `00102D10` loads `reticle_innocent.tga` into global `0038E148`. Rendering at
  `00113E65..00113EDB` calls `00107D40` and uses that texture when it succeeds.
- `00107FB0` returns true for non-protected type-zero actors and type-four
  objects. Thus this predicate alone must not be called an enemy classifier:
  it includes non-actor objects. `00106E40` adds object-flag checks, and the tint
  path also depends on player+`0x564`.

The original innocent-target function can clear targeting state through
`00107070` in an exclusion case. The external diagnostic never calls it, writes
state or emulates that side effect; it reports the observed predicates only.

## Implemented and verified

Private `reticle_target_01/target_observer.py` reads the selected handle, selection
flag, resolved object, type, flags, protected/excluded predicates and actor health.
It rechecks ordinary handle/slot identity and player selection after sampling.
Its conservative `nonprotected_actor_selected` requires type zero, the original
non-protected classification, selection flag, and neither exclusion condition.
This is a candidate for deciding when to attempt a diagnostic shot, not proof
of hostility, visibility, bullet intersection or a subsequent hit.

An isolated executable uses three **unchanged generated functions** (`00107F70`,
`00107FB0`, `000EE6C0`) and the current generated runtime header. 252 combinations
match the observer's resolution/classification results exactly, including missing
objects, stale full handles, invalid slot range, both special handles, object
types, targetable/disabled flags, protected bit and selection flag. Predicate
controls cover the innocent flag and exclusion bit; these are operand checks,
not a full execution oracle for all render/clear-target side effects. Guest stack
balance is checked by the native fixture.

The retained historical dump supplies a separate no-target control: handle -1,
selection flag zero, resolved pointer zero. This historical control does not validate positive selection; the subsequent
live test below provides that separate evidence. No earlier session is
retroactively claimed to have captured these fields.

Private evidence includes original exports, `prepare.py`, extracted functions,
`main.c`, `verify.py`, logs, receipts, header/function hashes and preserved-work
hashes under `private/test_evidence/reticle_target_01`. Reproduction:

```powershell
python private/test_evidence/reticle_target_01/prepare.py
cmake -S private/test_evidence/reticle_target_01 -B build/reticle_target_probe -G "Visual Studio 17 2022" -A x64
cmake --build build/reticle_target_probe --config RelWithDebInfo --parallel 1 -- /nr:false
python private/test_evidence/reticle_target_01/verify.py
```

## Bounded live result and sampling correction

`reticle_target_live_01` uses the unchanged b73a7619 executable and normal input,
with read-only sampling. It completed in 255.797 seconds of a 300-second ceiling,
controlled exit zero, no logged faults, immutable fixture unchanged. Native and
all six unfinished-file hashes match the retained baseline. No memory or save
state was patched. No new RenderDoc capture was requested.

The complete 790-sample log contains only 58 unpaused samples. Twelve samples
have selection flag 1, all while unpaused, for handles `00CF00CE`, `00D100D0`,
and `00D200D1`. All three are resolved non-protected type-zero actors with health
20. Paused spot checks missed every positive flag; the earlier working impression
that the predicate always returned false was incorrect. Positive observation
windows are 87.313, 108.360, 131.875..132.485 and 132.703..133.735 seconds in the
observer clock. These are sample bounds, not exact state durations.

No sampled same-identity actor health changed. HUD stays 2276, pending reward 0,
and charge 1.5374999046. Neither a hit, a kill nor a reward failure is established.
The input log records trigger presses, but does not prove guest shot emission.
Observer elapsed and PAD runtime lack a recorded common epoch; do not claim
exact shot/flag alignment from their approximate relative times.

Reproduce the complete analysis with:

```powershell
python private/test_evidence/reticle_target_01/analyze_live.py
```

It writes `reticle_target_live_01/sample_analysis.json`, including source hash,
all target/pause intervals, health transitions and observation limitations.
The live report, raw samples, inputs, frames and preservation receipt remain.

## Original predicate semantics

The writer at `00107B54..00107B74` assigns the selected object, calls `00106530`,
and stores its boolean in player+`0x564` (generated `recomp_0020.c:7868`).
`00106530` (`recomp_0020.c:4756`) resolves the player actor, selects a held weapon,
obtains weapon geometry through `0015F340`, and tests actor intersection, weapon
range and collision traversal. A zero flag does not identify which test failed.

Crucially, collision continuation helper `00106390` resolves the collision record's
handle at +`0x2C`. For type-zero actors it calls `00031200`; a non-minus-one result
returns true at `001064FB` (`recomp_0020.c:4713`) without comparing that actor to
the selected handle. Its caller can immediately return that result. Therefore
flag 1 is not proof of a clear shot to the selected actor. This is original
behavior, not a proposed workaround or a demonstrated native defect.

`0012DE30`, used when choosing between two held weapons, searches 20 entries at
object+`0x4B0` for the supplied pointer and returns index or -1. It is **not an
ammo-count helper**. Do not infer ammunition readiness from this call.
Read-only original exports are retained in `reticle_target_01/update_ghidra`,
`visibility_ghidra` and `path_semantics/ghidra`, with export logs. Decompiled
parameter guesses are checked against instructions/generated call sites.

## Next engineering gate

Stop additional screenshot-only aiming retries. The smallest useful capture is
one shot's emission and actual collision outcome: weapon identity/readiness,
origin/direction, intersected full handle, damage dispatch and reward, correlated
with target state on one recorded clock. First locate supported diagnostic hook
sites in the actual firing path; do not alter original predicates or generated
code. A bounded test succeeds when an emitted shot and its outcome are explained,
even if the shot misses; it fails diagnostically if emission/collision identity
is still unknown. Only after a proven non-protected hit should damage/reward
correctness be judged. Stop after the bounded shot window, rather than retry aim.

The earned-charge-to-Slaughter activation gate already passed in
`combat_charge_live_02`; this test does not revoke it. Existing RenderDoc evidence
in SLAUGHTER_ACTIVATION_GATE.md covers the effect's dependent lookup and source
image. Use a new frame capture only if observed pixels contradict guest state.
Full mission completion and sustained combat remain unverified.
