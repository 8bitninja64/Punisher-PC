# Actor damage observation and protected-actor branch

The current build registers aimed damage, but this session does not establish a
hostile kill. The struck actor's observed health halves, matching an original
protected-actor branch. That is evidence against treating these particular hits
as a generic damage or score failure; the precise live branch was not instrumented.

## Current-build evidence

`combat_actor_live_01` used unchanged native b73a7619, ordinary controller inputs
and read-only process observation. It completed in 272.359 seconds under a
300-second ceiling, controlled exit zero, no logged faults and unchanged fixture.
All six unfinished files and the native hash match their retained values.

879 samples track full handles and pointers. Handle `0x00D000CF`, slot 207,
pointer `0x81BFA560`, changes health 5 -> 2.5 at observer elapsed 40.562 seconds,
then 2.5 -> 1.25 at 87.890 seconds. No other actor health changes were observed.
Score stays 2276, pending reward zero, charge 1.5374999046. The observer does not
equate removal, pointer reuse, or a missing sample with death.

Frames 00018, 00023, 00031 and 00039 show the aimed actor and the resulting view.
Its hands-up presentation suggests a civilian. Later aiming toward visibly armed
figures produces no observed damage. Thus no hostile kill, score award, banking,
sustained combat, mission completion or image-equivalence pass is claimed.
No charge, health, enemy, save or other gameplay memory was modified.

## Original behavior traced

Read-only Ghidra exports of original `0003C9F0` contain the matching instructions:

- `0003CDF3..0003CE0B` checks target predicate `0003E800` and source predicate
  `000F1070`, followed by a timer gate.
- `0003E800` tests target+`0xB04` bit `0x100000`; `000F1070` tests source+`0x80`
  bit 3. These raw predicates alone are not a universal hostility classifier.
- `0003CE58` decrements target+`0x288`; subsequent reward dispatch precedes
  `0003CE73..0003CEA0`, which multiplies health by 0.5 and clamps it to at least 1.
- A later branch also examines the counter. Do not infer that the actor can never
  die merely because this immediate calculation has a minimum.

The **historical** `effect_header_write_03` dump contains the same handle/pointer,
health 5, category +`0xD8` = 4, flags +`0xB04` = `0x100001`, counter +`0x288` = 3.
The original constants are 0.5 and 1.0. This supports the protected-actor
interpretation. Current-session flags, counter and exact instruction pointer were
not captured, so this is a supported explanation rather than proof of every live
predicate. No original rule should be bypassed to manufacture a kill.

## Improved next observation

Private `combat_actor_01/actor_detail_observer.py` extends the existing read-only
observer with category, raw flags and counter, rechecking full handle and slot
identity after the additional reads. It leaves the observer used by this run
unchanged. Historical validation finds 51 actors, 13 carrying the protected bit,
and reproduces the struck actor's fields. Existing reused-slot/removal controls
remain applicable to the underlying observer. These tests do not prove current
enemy identities or damage behavior.

Next identify the intended hostile from fresh visual evidence and actor state,
then track its health/death and pending/banked reward. Do not repeat shots at this
hands-up actor as an enemy-combat gate. RenderDoc is not useful for this observed
target-selection issue; reuse the existing rendering captures unless game state
and rendered output disagree.

Private evidence: `combat_actor_live_01` (manifest/report, frames, actual PAD log,
input file, samples, summary and preservation hashes), `combat_actor_01` (observer,
driver, Ghidra exports and historical controls). Previous run partitions were
retired only after full reconstruction hashes matched under
`private/analysis/storage_actor_gate_20261118`; actual saves and unique evidence
remain preserved. No native or production behavior changed.
