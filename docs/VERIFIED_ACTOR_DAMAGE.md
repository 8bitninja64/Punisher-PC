# Verified actor collision and damage on the current native build

The current native build delivers ordinary firearm damage to an eligible actor.
This closes the positive-hit diagnostic gate. It does not prove a kill, reward,
hostility classification, full mission, sustained performance or console fidelity.

## Exposure route

Retained current wall draw 548 and wood-slat draw 4780 were queried together,
conservatively treating the slat quads as solid. At +1.0 world Z, seven of 81
perturbed rays remained blocked; +1.2 cleared all 81 for several torso-height
references. This is not a complete navigation/collision model. Ordinary right
movement and visible review independently validated the opening in two sessions.
Target CF00CE passes original query eligibility; the reference is 0.65 configured
height. Protected/self exclusions and identity checks remain unchanged.

right_exposure_live_01: fourteen 50-ms movement pulses, +1.203209 Z; seven aiming
corrections / 520 ms, final yaw -0.134823 and pitch +0.192734 degrees. Scene00011
shows the actor torso in the reticle region. Native exits zero after 145.234 s,
controlled, no logged faults, original fixture unchanged. Capture SHA-256:
ac85e38f0c6b1cb3ff4866cab6da238fa9e0f90630a8ea3c5281552a9fe35a7b.
No offline replay of this new capture is claimed here.

## Input-delivery confound and diagnostic fix

That first session requests RT once, but its firing counter stays 0 and the
15-second collision/damage trace records zero entries. Its historical raw
`fired:true` means input requested, not verified firing; verification.json records
this explicitly without rewriting the original result. In run.log, RenderDoc
starts at line 6231, B is requested at 6232, RT at 6241, START at 6243 and capture
completes at 6245. The short RT interval overlaps capture work. This is a plausible
input-delivery confound, not proof of a native weapon/damage defect or uniquely
proven capture causality. Runtime usb_gamepad.c:534/545 schedules/expires scripted
pulses using host GetTickCount; the PAD log does not prove title consumption.

The revised diagnostic waits for capture completion if one was requested, then
requires unpaused simulation progress before fire. scripts/guest_progress.py is
the reusable read-only helper: at least four frame increments and 100 unscaled
milliseconds within five wall seconds. It never retries inputs or writes game
state. The function matches the live-tested private helper; paused/frozen negative
controls and advancing/pause-then-resume controls pass. The revised driver records
fire_requested separately from fire_observed, requiring the original firing-path
counter to increase. Readiness is checked again after tracer attachment.

## Capture-free positive control

input_delivery_live_01 uses unchanged native SHA-256
b73a7619c050865eccc68c2d95484a418ce634e20548b01b1a6ae5ecec8a325e.
No RenderDoc DLL or capture is enabled. Thirteen 50-ms right pulses reach
+1.222740 Z; seven aiming corrections total 524 ms. Explicit scene00012 review
establishes visible torso exposure. The two progress acknowledgments observe
five frames / 123 ms and five frames / 154 ms, respectively, while unpaused.

Exactly one 200-ms RT command is issued. The collision helper 00162830 reports
handle 00CF00CE in collision+2C. The damage helper 000F0BE0 is entered with that
handle and float damage 12. Actor health changes 20 -> 8. The player's indexed
firing and conditional-hit counters both change 0 -> 1. All 41 retained shot-state
samples and the complete trace are available. Two additional world-impact
entries are not counted as two more player shots; the tracer observes global
calls and the player's firing counter increments only once.

Score remains 2276, charge 1.5374999, and the target survives. Native exits zero
in 143.500 s under 180 s, with controlled 30-flip completion, no faults and immutable
fixture unchanged. No production behavior changed; prior 95/95 CTests remain
applicable and were not repeated for these diagnostic changes. Neither run is a
performance benchmark. Removing capture and adding progress checks together is
not a controlled isolation of their individual contributions.

## Next acceptance gate

Use the established exposure route and acknowledged inputs for a bounded combat
follow-through: at most two separately observed player shots, stopping for actor
identity loss, player death, unexpected state or the time bound. Observe actual
actor death/kill attribution and score/charge accounting; do not infer them from
predicted damage or a vanished object. Preserve normal game rules and the fixture.
Do not repeat activation-only Slaughter runs or further tiny aiming sweeps.

Private evidence: exposure_route_01, right_exposure_live_01, input_delivery_01,
input_delivery_live_01. The three archive audits storage_right_exposure_gate,
storage_input_delivery_gate and storage_verified_hit (suffix 20261118) preserve
all 15 completed partition scaffolds via full original/reconstruction hashes.
Actual saves, captures, assets, logs and unfinished user files remain preserved.
Reported project size after retirement: 94.7525 decimal GB.

## Bounded lethal-hit and pending-reward follow-through

two_shot_live_01 repeats the first verified hit (20 -> 8), then correctly
withholds the second shot: the actor moves 0.359530 world units while the camera
position and basis remain identical. Yaw error grows from about -0.474 to -0.956
degrees. Native controlled exit zero, 146.421 seconds, no faults, fixture unchanged.
This is target movement, not demonstrated camera recoil or a native defect.

The next private driver permits at most four reacquisition pulses / 200 ms after
that first hit, using measured per-axis gains. It requires the same eligible actor,
a living source, at most one unit target displacement, current sampled clearance
and the existing angular tolerance. The retained error produces a 30-ms left
proposal offline. This branch is prepared but NOT live-validated: the successful
reacquire_live_01 session needed zero reacquisition pulses. Do not credit the new
branch with a measured improvement it did not deliver.

That run issues and acknowledges exactly two player RT commands. Two original
000F0BE0 entries name CF00CE and contain float damage 12. Read-only samples show
20 health, then 8, then removal before the next sample. No exact zero-health sample
was retained. Independent evidence supports the lethal-hit/reward control:

- Firing and conditional-hit counters both advance 0 -> 2.
- Pending reward 0 -> 100, reward counter 0 -> 1, multiplier remains 1.
- Slaughter charge 1.5374999046 -> 2.0374999046, a gain of 0.5.
- Final scene00023 visibly shows +100 separately from HUD total 2276.
- Both damage entries identify the same actor; removal alone is not acceptance.

The first observed health 8 followed by original damage 12, actor removal and the
matched award/display provide the kill/reward evidence. Broader hostility,
console equivalence and death-animation fidelity are not established here.
Trace records ten global entries, not ten player shots. The unrelated record+0C
change is retained raw and is not assigned an invented kill-counter meaning.

Native b73a7619 exits zero in 141.343 s under 180 s, controlled 30-flip completion,
no faults and immutable fixture unchanged. All 60 shot-state samples, original
call trace and visual frames are retained. No RenderDoc capture, memory setup,
health/charge write or production change is used. Prior 95/95 CTests still describe
the unchanged binary; not repeated for private diagnostic controls.

Pending 100 is not banked score. Existing original 00105D50 banking and HUD traces
explain that separation; do not claim a score bug or automatic banking merely
because a short wall-time accounting window ends. The next priority is ordinary
combat/interaction and mission progression, observing pending-to-banked rewards
and checkpoint transitions as they actually occur. Do not repeat hit-only or
Slaughter-only boots. The private two-shot/reacquisition contracts are bounded
diagnostics, not a general autoplayer or sustained-combat acceptance.

Private evidence: two_shot_01, two_shot_live_01, reacquire_01, reacquire_live_01.

## Banked score and bounded movement verified

progression_live_01 continues ordinary play after the opening lethal-hit control.
626 read-only continuation samples begin paused with HUD 2276 and pending 100.
After unpausing, the current section record gains 100, producing components
[0,0,2276,100], HUD 2376 and pending 0. The first banked sample occurs about 2.459
wall seconds after the first observed unpaused sample. The precise banking caller
was not traced; source-actor health is still 3 at that observation. Do not claim
player damage caused banking, or generalize this single wall interval as a title
banking timeout. The final frame visibly agrees with 2376.

One ordinary Y activation uses the earned 2.0375 charge. Active 1 is observed with
charge 1.7777, then active 0 / charge 0 roughly 2.05 seconds later. This is continuity
through earned combat, banking and normal mode return; not a new effect-fidelity
comparison. No RenderDoc capture or guest-state write occurs.

The bounded continuation executes exactly sixteen 150-ms movement inputs: fifteen
forward and one right. Two rthumb inputs are retained; the first group still
moves slowly in fine aim, while later frames show third-person movement. Source
position advances from [28,3.0100,-68.2671] through [24.5023,3.1361,-68.6864] and
[21.8402,3.0100,-69.0054] to [21.4100,3.0100,-68.3250]. Further forward input stops
at that x coordinate. Source health is 2 at the final paused observation. The
predeclared movement budget is exhausted; no extra movement is issued.

A visible firing gap is not a navigation portal. Offline scans of the two retained
wall/slat draws at x 22 -> 20 across five body heights show lower-body obstruction
near z-69..-68. The earlier camera/torso-ray tests never established capsule
clearance. A full-height candidate appears around z-63.5..-62.5, but other geometry
and guest collision remain unknown. Open samples outside a captured draw's extent
are not door evidence. Next obtain a fresh view of the candidate route before
attempting a crossing; do not keep pushing against this wall or replay opening
combat solely to prove banking again.

Native b73a7619 exits zero after 278.532 s under 300 s, controlled 30-flip completion,
no faults and immutable fixture unchanged. No new checkpoint, room transition,
mission completion, sustained performance or broader fidelity is accepted. The
historical snapshot_navigation.txt remains older-build navigation context only.
Private progression_01/wall_height_scan.json and progression_live_01 retain inputs,
state, frames, trace, contract and verification. Partition scaffolds were archived
with full reconstruction hashes in storage_progression_gate_20261118. Saves,
assets, evidence and unfinished work remain intact; reported size 94.4618 GB.


## Bounded navigation approach - 2026-11-18

navigation_gap_live_01 tests the retained z-63 render-gap candidate without
repeating combat, banking or Slaughter. Native b73a7619 is unchanged.
Command: python scripts/checkpoint_session.py --name navigation_gap_live_01
--reference-manifest private/test_evidence/frame_delta_01/current_session_reference.json
--seconds 270. Private driver: navigation_gap_01/run.py, ordinary input and
read-only process sampling, no gameplay-state writes.

The candidate gap was NOT reached. Six 150-ms right pulses move source from
[28,3.01,-69.5] to [28.00353,3.01,-66.72248], then lateral progress stops.
The paused frame shows nearby interior geometry crowding the camera. Two batches
of four 150-ms forward pulses within the same session attempt a local detour.
The first reaches [27.72872,3.01,-66.77461]; the second has identical positions
across 16 unpaused samples. Health remains 3. The explicit visual decision rejects
crossing. This is an approach obstruction, not proof of a guest collision defect
or capsule clearance through the distant render gap.

Exit 0 after 150.297 seconds, controlled 30 flips, no faults, immutable fixture
and six unfinished hashes unchanged. 276 asynchronous samples, 14 movement pulses,
2.1 seconds requested hold. No GPU timing or FPS claim. verification.json retains
the true final sample: raw navigation_result.json final is a stale pre-handoff
local variable, and must not override navigation_samples.json or latest.json.

Do not repeat right-first. Existing progression_live_01 proves forward travel
near z-69 to x21.41. Next hypothesis: advance along that strip before moving
laterally around the nearby obstruction; require a fresh view before crossing.
No new RenderDoc capture was justified by a rendering discrepancy. Mission and
sustained gameplay acceptance remain open.


## Doorway traversal verified - 2026-11-18

The revised forward-first route succeeds in navigation_route_live_02 on unchanged
native b73a7619. Offline slices of retained RenderDoc draws 548/4780 show the
recess that blocked the right-first approach. Three proposed segments each clear
25 offset/body-height rays against those two meshes. These are render surfaces,
not a swept capsule or complete scene collision model. Private slice image,
segments and route_checks.json are in navigation_route_02. No fresh RDC needed.

Ordinary movement first reaches x24.36479 near z-69.5, then z-63.07067. Scene00008
shows a closed door. Four additional forward pulses reach x21.47300; scene00022
shows the original X KICK DOOR prompt. An A input does not establish a successful
interaction. The subsequent ordinary X input is followed by the kick and passage:
first sampled x below 20.4 is 19.93168, final x19.12743/z-62.97489. Scene00030 shows
the adjoining room. Health stays 3; no gameplay memory writes, shots or Slaughter.
Actual PAD log: nine forward and eleven right 150-ms pulses, one A300 and one X300.
Use source-position feedback, not raw loop counters (the driver's break counters
are one too large); verified_recipe.json retains the supported route.

The native session exits cleanly after 167.062 s within 270 s, controlled 30-flip exit,
no faults, unchanged fixture and six unfinished hashes. There are 342 asynchronous
samples. Controller review deadline expires just before final decision delivery;
raw navigation_result.json retains TimeoutError. The accepted result is the
independently observed X interaction and crossing BEFORE this timeout, not a
successful automatic final-crossing phase. No input from the late decision was
executed. Preserve that failure distinction; future route execution can use the
now-known X prompt instead of waiting through exploratory interaction review.

Command: python scripts/checkpoint_session.py --name navigation_route_live_02
--reference-manifest private/test_evidence/frame_delta_01/current_session_reference.json
--seconds 270. Observer/controller:
private/test_evidence/navigation_route_02/run.py; normal additional inputs are
retained in input.txt and acknowledged PAD log. verification.json reconciles them.

Room crossing is now observed on the current build. Save checkpoint transition,
mission completion, sustained combat and console-equivalent fidelity remain open.
Next reuse this established entry route to investigate the adjoining room and
mission interactions, rather than re-prove opening kills or Slaughter.


## Adjoining-room controller and encounter - 2026-11-18

adjoining_room_live_01 exits cleanly after 108.984 s but its controller fails:
X opens the door (scene00011), while the source remains x21.3162. Requiring the
kick itself to carry the player across the wall was an invalid harness assumption.
The raw error and all evidence remain. No native door defect was established.

The private run_crossing.py separates opening and traversal: after a bounded
four-second kick observation, at most four 150-ms ordinary forward pulses must
produce displacement and cross x20.4. Blocked movement or death still fails.
adjoining_room_live_02 verifies this correction with two forward pulses, reaches
x20.2611 and pauses inside. Native/source/saves are unchanged.

Continuation: four forward150-ms pulses, two left-camera300-ms inputs, then six
forward200-ms pulses reach the bat-room encounter at [16.13618,3.01,-68.11094].
After ordinary A, pending reward becomes150 at observer181.547s, banked HUD2426
at182.375s (from2276), and scene00047 shows the nearby attacker gone and the new
score. These asynchronous observations support a scored close-range interaction;
no original call trace identifies the exact victim/reward caller in this run.
Health falls3->2->1 during attacks. The next A attempt adds no reward. Earned Y
activation is observed in12 samples, with transient health2 then health1 again;
charge drains to0 and normal mode returns. Final position [15.66654,3.01,-69.88519].
No civilian rescue, second kill, room exit, checkpoint or mission completion is
accepted. Avoid interpreting low-health incoming attacks as a native defect.

The corrected session ends on its explicit stop trigger after 249.781 s within 300 s,
exit 0, controlled 30-flip exit, no faults; 717 samples. Native b73a7619, immutable
fixture and all six unfinished hashes match. verification.json for each session
separates native exit from controller success. Existing 95/95 native tests were
not rerun because no native code changed. Both exact session commands are the
standard checkpoint_session.py invocation with their session names, reference
frame_delta_01/current_session_reference.json and --seconds 300.
Drivers: adjoining_room_01/run.py and run_crossing.py. Actual extra inputs remain
in input.txt and the PAD log.

## Stop repeatedly reloading the entry route

The five-minute harness ceiling is now limiting useful mission progress. The
public checkpoint_session.py accepts an explicit 120-1800-second ceiling while
keeping its 240-second default, native watchdog, outer deadline, controlled-stop
trigger, strict errors and build preservation. Five harness tests pass, including
a fake-clock 1800-second session proving outer-timeout cleanup and failed-build
preservation. This is harness validation, not a 30-minute gameplay result.

Next use one explicitly bounded mission session and carry its live process across
review steps instead of repeating short entry-only boots. First create sufficient
storage headroom and arrange bounded frame requests: the existing automatic
capture limit remains 60, so it does not cover an entire long mission session.
No longer game session has been run yet. Sustained performance and mission
acceptance remain open; an enlarged duration is not itself progress through them.


## Longer progression run — 2026-11-18

Evidence: `private/test_evidence/mission_progress_live_01/{report.json,
navigation_samples.json,navigation_result.json,milestone_report.json,input.txt,
run.log,scene*.bmp}`; controller `private/test_evidence/mission_live_control_01/run.py`.
Native SHA b73a7619c050865eccc68c2d95484a418ce634e20548b01b1a6ae5ecec8a325e.
Command: `python scripts/checkpoint_session.py --name mission_progress_live_01
--reference-manifest private/test_evidence/frame_delta_01/current_session_reference.json
--seconds 1800 --capture-interval 10 --capture-limit 180`.
Observer ended at its own bounded deadline; wrapper controlled exit 1619.765 s,
exit 0, no fault lines. 7303 asynchronous samples, not atomic snapshots/timings.
Fixture and six unfinished-file hashes unchanged (milestone_report.json).

- First adjoining/fine-aim room spans approximately x12..21. Previous notes
  calling this the bat room were mistaken. CF00CE and D100D0 are the first pair.
  CF disappearance accompanied pending +100; rough RT aiming earlier did not
  damage it. Do not attribute that disappearance to those shots.
- D100D0: normal choke selected; two analog strength pulses (800 ms at75,
  3000 ms at65) reached BROKEN (scene00080), pending100 ->300. A separate,
  visibly acknowledged held-shield state followed by X quick kill removed it,
  pending300 ->450. Earlier tightly chained A/X actions did not establish success.
- Cross west door at x12/z-63, then move south in actual bat room. Melee tutorial
  pauses simulation: blind queued movement during it was ignored. After dismissal,
  approach D300D2 near x9/z-71; contextual X action removes it, pending450 ->650.
  Approach/interact with D400D3 near x10.57/z-72.12: pending650 ->850 while that
  actor remains health5. This is an interaction reward, not proof of every rescue
  condition. No original damage-helper trace was enabled for these contextual kills.
- Far west door x2/z-72 leads into window corridor. Move north toward marked
  D600D5. Tutorial A dismiss, close approach and A grab produce held-shield UI.
  Move onto white splash and A: window special interrogation entered, final
  source[-2.918,3.01,-63.751], camera mode5, health3 (scene00324/00326).
  Late strength pulses have no acknowledged outcome after the observer ended;
  window interrogation completion is NOT verified. D700D6 must not be assumed
  hostile merely because its health is30; raw actor category/protection differ.

Pending transitions (observer wall seconds): 263.500=100, 585.859=300,
825.969=450, 1168.515=650, 1219.000=850. HUD stays2276. These include pauses,
manual review and captures, and cannot measure sustained gameplay performance.
No new native defect was established. No new RenderDoc capture: prior retained
geometry/effect work was sufficient; this test concerns gameplay progression.

Next: encode acknowledged tutorial/held/interrogation transitions in the private
controller and reuse this route; validate window completion and onward checkpoint.
Do not repeat an entry-only boot or claim mission completion from this partial run.
