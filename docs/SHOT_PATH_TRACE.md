# Shot-path and firing-accounting diagnostic

Original-XBE read-only Ghidra exports and generated call sites identify:

- `00162990` prepares a weapon collision query, calls `0015BA70` or the
  alternate `001621E0` path, then routes the result through `00162830`.
- `00162830` resolves the collision record handle (register EBX + `0x2C`)
  and calls `0015C6A0` at `0016295C` when the object route applies. World/material
  paths can return without an actor-damage call. Reaching this function is not
  itself actor damage.
- `0015C6A0` derives damage parameters and passes the resolved full handle to
  `000F0BE0` at `0015C9F3`. `000F0BE0` resolves identity, applies gates/scaling,
  dispatches by object type and calls actor damage `0003C9F0` at `000F0F05`.
  Other callers exist: this is a traced weapon path, not an exhaustive weapon
  or damage inventory. No current live call-path coverage is claimed.

## Persistent fields avoid missing brief events

In `00162990`, under its original player/source and mode predicates,
`00162A71..00162A80` increments `[player+0x38] + weapon_index*12 + 4` and records
that index at player+`0x15EC`. This is a **firing-path accounting counter**;
the increment occurs before later collision/weapon checks. It is stronger than
input delivery but not universal proof of a projectile or successful shot.

The neighboring counter at record+`index*12+8` is updated in actor-damage paths
(`0003D145`, `0003D16E`), but also directly in `00162990` when actor+`0x85C` is
4, 17 or 8. Therefore call it **conditional hit accounting**, not a universal
collision/hit receipt. Damage accounting also checks actor+`0x778`, Slaughter
state, damage type and index. Never weaken these original conditions.

Generated references: `recomp_0028.c:10735` firing accounting;
`recomp_0028.c:10773` alternate counter increment;
`recomp_0003.c:11240` damage-path accounting;
`recomp_0027.c:21190` impact-to-dispatch call.
Private generated files are inspected only, never patched.

## Reader and offline checks

`private/test_evidence/shot_path_01/shot_observer.py` reads the entire 0x160-byte
current record plus last weapon index, and rechecks player/record/index identity.
It exposes raw record words for later interpretation. The indexed pair must fit
before the separately used +0x14C field; this is a diagnostic bounds check, not
an inferred complete weapon count. Index -1 has no indexed pair. Samples remain
asynchronous and are not frame-atomic.

`verify_observer.py` checks the retained historical dump: player C7DA10,
record 3DB1B0, last index 0, first three raw words [3,0,0]. It checks exact record
byte roundtrip, rejects a changed record and out-of-record index, and accepts -1
without dereferencing an indexed pair. This validates the reader, not live shot
semantics or equivalence of original and recompiled weapon behavior.

The private `run_control.py` uses the unchanged executable, normal input and
read-only process access. It records input-request bounds and sample bounds on
one `perf_counter_ns` clock. Those bounds do not replace the native PAD log's
actual input-execution evidence. It allows one trigger press and a 12-second
observation window after checkpoint pause, with no aiming retries or memory edits.

Original exports, caller inventory, scripts and hashes are retained under
`private/test_evidence/shot_path_01`. No RenderDoc capture is needed to inspect
these guest counters; existing effect pipeline evidence remains applicable.

## Bounded current-build control

`shot_control_live_01` completed on native b73a7619 in 104.390 seconds of a
140-second ceiling: controlled exit zero, no logged faults, immutable fixture
unchanged. All six unfinished-file hashes and the executable match the baseline.
No production code or game memory was changed.

The native PAD log confirms one RT press at runtime 85704 ms. Across 115 samples,
weapon index 0's firing-path counter changes 0 -> 1; its conditional hit counter
stays zero. Screenshots 00005 and 00011 independently show ammo 008 -> 007.
There are no sampled same-identity health changes, pending rewards or charge
changes; HUD stays 2276 and charge 1.5374999046. The raw record also changes at
+0x158; that field is retained without assigning unverified semantics.

This passes the single-input/firing-accounting control, not hostile combat or
collision correctness. The actual collision surface/handle is still unknown.
It rules out treating this particular trigger press as wholly ignored, but it
does not prove a clear aim line, a collision bug, or successful damage dispatch.
The prior earned-charge Slaughter result remains separate and valid.

Evidence: manifest/report, input_request.json, actual PAD log, shot_samples.jsonl,
summary.json, frames and preservation.json. The observer logs monotonic request
and sampling bounds; native input runtime has a separate epoch and is not claimed
to be exactly aligned. Reproduction uses the retained private run_control.py and
checkpoint_session.py with the frame_delta_01/current_session_reference.json
manifest, a new output name, and a newly isolated fixture.

## Next diagnostic

Observe the actual collision record at `00162830` (EBX, +0x2C handle) and damage
dispatch `000F0BE0` (first stack argument full target handle, second damage bits).
Correlate with firing-accounting delta, actor identity/health and reward. First
validate a bounded diagnostic hook/breakpoint mechanism on a synthetic fixture;
do not add another blind aiming run. An unchanged counter then distinguishes a
rejected firing attempt, a counter increment with world collision explains a miss,
and an actor collision reaching damage dispatch supports testing damage rules.
The counter alone cannot choose among those outcomes. No runtime fix is justified
yet. Use RenderDoc if a concrete guest-state-versus-image discrepancy emerges.

## External tracing mechanism validated

`tools/call_watch` now supplies the bounded two-entry hardware-breakpoint trace.
It captures guest ESP/EBX through each stopped thread's TLS, ten stack words and
sixteen collision-record words, with read-valid flags and QPC timestamps. It
restores debug registers on detach; faults, coverage gaps and event limits remain
explicit. See its README for build, limits, provenance requirements and API sources.
No title attachment has occurred yet.

The five synthetic cases in `call_watch_fixture_05` pass: four exact entry records
across two threads, clean timeout detach followed by execution, unrelated access
violation and breakpoint forwarding, and 32-event cap with successful remaining
execution. Initial output sharing denial and reserved-Dr7-bit audit mistakes were
caught and corrected before title use. The tool is not part of the production
native executable or root CMake target.

Current-build PDB analysis gives native RVAs E2F370 for `00162830` and 839550 for
`000F0BE0`; guest-register offsets are TLS-relative, not module RVAs. Native
prologues use GS:[58]. Capstone inspection follows incremental-linker jump thunks
and verifies compiled calls `00162990 -> 00162830 -> 0015C6A0 -> 000F0BE0`.
This confirms viable breakpoint locations in this build, not live path coverage.
Evidence: `call_watch_01/symbols.json`, `inspect_calls.py`, `native_call_sites.json`.
Next use the fixture-tested tracer for one shot with the current executable/PDB
hashes checked, rather than inferring collisions from accounting counters.

## Current-build single-shot collision capture

`shot_collision_live_01` completes on unchanged b73a7619 in 110.281 seconds of
its 150-second ceiling: controlled exit zero, no logged faults, immutable fixture
unchanged. Exact EXE and PDB hashes were checked before attachment. All unfinished
files remain unchanged. The original shot counter advances 0 -> 1 across 116
samples; conditional hit accounting stays zero, with no sampled actor-health,
pending-reward, charge or HUD-score change.

The 18-second external trace captures one entry at `00162830`, on native thread
3640. Guest return address is `00162D47`, matching the reviewed shot-collision
caller. Guest ESP `0165DD14`, EBX/collision record `0165DD4C`; all captured memory
reads succeed. Record+`0x2C` is `FFFFFFFF`, +`0x30` is zero, +`0x34` is `037F569A`.
The first three record floats are approximately (11.868076, 5.266072, -68.836777).

Original `00162830` resolves that handle to no object, then checks +`0x34` before
its world/material handling. Thus this capture identifies a **non-object impact
route**, not a hostile-actor hit. It explains the absence of actor damage/reward
for this shot. No entry at damage dispatcher `000F0BE0` was captured. The tracer
finishes by its time bound, with one hit, zero register repairs and no failure;
the game's subsequent controlled exit verifies successful detach. Periodic audit
still does not establish mathematically complete coverage between audits.

Do not generalize this result to every prior miss, identify the exact wall/mesh
without further evidence, or call damage arithmetic defective. No production fix
is justified. RenderDoc would not explain why a guest collision record contains
no actor; existing rendering evidence is reused.

Reproduce report analysis with:

```powershell
python private/test_evidence/shot_path_01/analyze_collision.py
```

The private run_collision.py retains the single-trigger protocol, starts the
fixture-tested tracer after checkpoint pause, and waits for its completed detach
before signaling controlled exit. Evidence includes calls.jsonl, trace_identity,
input request/native PAD log, samples, frames, summary and preservation hashes.
The prior shot_control_live_01 partition scaffolds were retired only after full
original/reconstructed SHA-256 agreement in storage_call_gate_20261118; actual
saves and unique evidence remain.

Next establish a positive actor-hit control using measured player/actor positions
and weapon/camera direction, then retain collision identity and damage arguments.
Do not repeat aim guesses or interpret a positive reticle flag as shot intersection.
If a proven actor collision reaches dispatch without expected damage, compare the
specific original branch/inputs before changing runtime behavior. Earned Slaughter
activation remains passed; confirmed hostile combat and mission completion remain
open.
