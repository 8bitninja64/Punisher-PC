# Interrogation state acknowledgment — 2026-11-18

The previous longer run reached the window scene but did not prove completion.
Fixed wall-time input pulses and camera mode alone are inadequate acknowledgments.
This follow-up uses the existing Ghidra XBE import read-only; no game boot or
RenderDoc capture was necessary. Runtime/native executable b73a7619 unchanged.

## Original evidence

Private exports: `private/test_evidence/interrogation_state_01/ghidra/`.
The inferred decompiler signatures are not authoritative: HUD param2 is an actor
pointer despite its inferred float type. Original caller00099641 pushes the held
actor and player source actor before00097B70. Update00123FA0 loads its second
argument, resolves its +874 handle, and checks source +85C equals11 hex.

| Field / instruction | Meaning established | Limit |
| --- | --- | --- |
| Source actor +874 | Held actor handle, resolved and type checked | May be absent outside interaction |
| Source actor +85C equals11 hex | Update/HUD interrogation branch | Camera mode5 alone is insufficient |
| Held actor +884 / +498 | Single-precision normalized meter | Sample is asynchronous, not the exact update-time value |
| Descriptor at actor +25C, field +270 | Width of target band | Read per actor, not assumed universal |
| Constant003816CC | Float0.2, strict lower bound | Upper bound is float32(0.2 + width), also strict |
| Player +1410 | Guest time accumulated inside band | Reset outside band and on initial state transition |
| 001240A9–00124135 | State1 and timer strictly greater than3.0 ->state2 | Actor must be alive; update has additional early gates |
| 001244F2–00124531 | Initial positive in-band timer: state0 ->1, timer reset | First entry is not success |
| 00124FBC–00125021 | State2 ->3 after pending dialogue/event/timer conditions | Not mission/checkpoint completion |
| HUD00097BA4 | State>=2 selects broken-result rendering | Pair with identity and actual scene evidence |

Constants read directly from imported XBE:003816CC=0.2,003815D4=3.0,
00381638=0.033333335,00381BE0=3.5. Update relaxes the meter upward each guest
step before later pressure processing; do not assume an old successful analog
pulse is suitable for every interaction. Full pressure controller remains unverified.

## Implementation and verification

Private `interrogation_observer.py` performs read-only player/source/held-handle
resolution, class and pointer checks, descriptor checks, finite/range checks,
and end-of-read identity/mode rechecks. It reports raw state separately from
broken(state2/3) and dialogue-state-reached(state3). No memory writes or input.
Reads are explicitly non-atomic. A state flag alone must not pass mission gates.

`python private/test_evidence/interrogation_state_01/test_observer.py`:8/8 pass.
Tests cover state distinctions, strict lower/upper boundaries, recycled handles,
wrong actor type, nonfinite/zero capacity, mid-read mode changes and inactive state.
Upper boundary test caught Python double versus guest float32 arithmetic; ratio
and band addition now round to single precision. These are synthetic tests,
not evidence that fields have been observed live on the next encounter.

`run_progression.py` is a prepared private successor to the previous observer,
with interrogation samples and atomic latest.json replacement; compile checked,
NOT launched. Original mission_progress_live_01 controller/evidence retained.
The initial Ghidra attempt failed to save host Java configuration under sandbox;
read-only retry with approved execution succeeded. Both logs retained.

## Next bounded test

Use the preserved route and unchanged fixture/native. Before any automatic
pressure correction, compare held handle and observed source/target states with
held-shield, interrogation and broken frames. Stop on identity failure, death,
unsupported state or deadline. Observe state1 ->2 with matching timer and scene,
then state3/dialogue completion. Continue toward next checkpoint in the same
session. Do not repeat an entry-only boot or claim improved gameplay/performance
from these synthetic tests. RenderDoc only if a specific visual defect appears.

Evidence receipt records source export hashes, eight-test scope, unchanged native
and six unfinished files. The original full-mission objective remains incomplete.


## First live observer attempt — 2026-11-18

Command: `python scripts/checkpoint_session.py --name mission_progress_live_02
--reference-manifest private/test_evidence/frame_delta_01/current_session_reference.json
--seconds 1200 --capture-interval 10 --capture-limit 120`.
Read-only observer/entry controller: `interrogation_state_01/run_progression.py`;
actual driver copied to `mission_progress_live_02/observer_driver.py` for provenance.
Report:168.031s controlled exit0, no runtime fault lines, immutable fixture unchanged.
317 valid samples, all source modeFFFFFFFF/held handleFFFFFFFF. This tests only the
inactive path. No live band/state1/2/3 verification occurred.

Ordinary forward movement crosses first room to x12.445/z-62.805; X plus movement
crosses its west door to x9.152/z-62.968. Turning south loses one health; movement
triggers melee tutorial. State-aware helper stops further pulses when paused.
After visible A-continue dismissal, advance toward bat attacker. Last valid sample
elapsed144.922: source[9.04693,3.01,-68.03715], health1; D300D2 near[7.901,3.068,-67.965].
First room enemies still alive. Thus this shortcut is not established safe for
progression, and cannot replace the previously validated encounter route.

Next sample raised `ValueError('Invalid guest pointer')`; the driver caught it,
retained prior samples and requested controlled native exit. Existing exception
report lacks a stack/read address. Geometry and interrogation readers both use
that message. Neither player death nor the responsible reader is proved. Do not
classify this as a native crash or invent a pointer-range fix.

Prepared successor `run_traced_progression.py` records failure stage, traceback
and each actual read of the failing sample. `read_trace.py` bounds retained bytes
to256KiB, never caches/retries reads or masks exceptions. Five tests verify changing
reads, exception propagation, budget-before-read, short reads and replay sequence.
`python private/test_evidence/interrogation_state_01/test_read_trace.py`:5/5 pass.
New driver compile checked, not launched. This changes diagnostics only, preserving
all native safety checks and the previous controller. Next bounded run must capture
the pointer failure with this evidence or validate the live interrogation chain;
it must not count another room entry alone as completion of the intended test.

Milestone receipt verifies unchanged native and six unfinished-file hashes.
Completed session partition scaffolds archived with full reconstruction hashes;
actual saves, captures, prior failed evidence and original assets retained.


## Bounded failure-trace follow-up and sharing fix

mission_progress_live_03 used the same unchanged executable/fixture with a240s
ceiling,10s capture cadence and24 cycles. Read-traced observer plus independent
read-only health/camera watch attached to the same process. Faster ordinary-input
route reached source[-1.038827,3.01,-67.272865] at the window tutorial; all644
observer samples and6857 watch samples retained health3, camera pointer12222272.
Observer stopped by room_stop.trigger; native controlled exit237.516s, exit0,
fixture unchanged, no fault lines. Watch's final ReadProcessMemory error299 was
retained after native termination. No failed_sample.json, no active interrogation
sample. Previous invalid-pointer failure remains unresolved, not disproved.

The first doorway and bat-room traversal were faster than prior manual review,
with no kills/rewards claimed. Bat attacker changed position; the encounter is
not a deterministic replay. Existing RenderDoc geometry remains sufficient here.

A separate actionable failure occurred: control03.py read_text(latest.json) raised
PermissionError13 during atomic publication; a subsequent read of the same live
observer succeeded. No process restart. scripts/observation_io.py now retries only
PermissionError, bounded250ms by default. Atomic publication writes a complete
finite JSON temporary file once, then retries replacement. Persistent denial still
raises, malformed JSON and missing files are not retried, freshness/identity checks
remain in the private controller. No guest memory or renderer behavior changes.

Tests: python scripts/test_observation_io.py ->6/6 in0.003s. Private
interrogation_state_01/verify_sharing.py uses real CreateFileW sharing locks on a
small diagnostic fixture: direct read fails with the same PermissionError13;
read_json recovers after0.047s and publish_json after0.062s. This is a measured
harness-reliability result, not a game-performance measurement.

Prepared run_progression04.py/control04.py use the helper. navigate_window04.py
encodes observed waypoints, tutorial-position/pause acknowledgment, health>=2,
movement budgets and a180s route deadline; stops at window tutorial for visual
review. Compile checked, not yet live validated. The next experiment must validate
actual held/interrogation fields and finish that encounter, retaining failure read
transcripts if the earlier pointer problem returns. No need for another entry-only
boot, runtime rewrite, or capture without a specific rendering question.


## Live active-field validation and window pressure — live_04 / live_05

live_04:107.296s controlled exit0/no fault lines/fixture unchanged. Last approach
x21.894 after6 forward pulses failed x<=21.6; last samples still show forward
movement, health3. This was an inadequate controller budget, not pointer failure.
The route budget is now12, preserving position/progress/identity checks. Private
observe_progression05.py runs independently from enter_room05.py. Route failure
reports and pauses instead of ending observation; test_entry_lifetime.py confirms
retained error/traceback, pause request, no finish trigger and no false room-ready.

live_05 command: checkpoint_session.py --name mission_progress_live_05
--reference-manifest private/test_evidence/frame_delta_01/current_session_reference.json
--seconds 600 --capture-interval 15 --capture-limit 40. Native b73a7619 unchanged.2009 samples,512.469s controlled exit0,
no fault lines, fixture and six unfinished files unchanged. Actual private drivers
copied into the evidence directory. Original pointer error did not recur.

navigate_window05.py reaches window tutorial in40.453s after entry with health3.
Position/pause/health checks and bounded pulses replace manual route repetition.
Scene00008 shows grab tutorial; A dismissal, face[-2.54,+1.37], forward200+150ms,
A grab establishes held D600D5/source mode1. After tutorial dismissal, movement
and A first enter normal selection(mode13), not the window. Return with A to
shield, move closer to splash (right300/forward150), A then enters the window:
source[-2.918,3.01,-63.751], mode17, target2176837568, health30, capacity30,
band(.2,.7), state0, timer0. Active observer fields are now live validated.

Scene00020 (Y help) explicitly distinguishes up=raise and down=slam/threaten.
The prior choke up-input recipe is inapplicable. Tested ordinary inputs:

| Input | Observed result | Scope |
| --- | --- | --- |
| Up800ms75%, down600ms50%, down1500ms65% | No observed meter reduction in sampled endpoints | Not proof of no transient motion |
| Down800ms80% then up800ms80%, read-only motion probe | Player+141C changes .5 ->.93 ->.08 ->.5; health30/ratio1 | Confirms input and motion; probe rows retained |
| Down800ms100% | Health28.2554, ratio .971645 endpoint | Some damage/stress; no break |
| Repeated400ms95% with health floor20 | Health falls to19.7321; ratio minimum .889958 | Stops at guard; no band entry |
| Continuous6000ms88%, health floor15 | Health15.4313; ratio minimum .898860 | Timer remains0; target alive |

All1224 active observer samples have state0 and timer0. Health floor20 was crossed
between polls; this is a bounded stop condition, not an assertion that damage can
be prevented at that exact threshold. No health/invulnerability or meter writes.
Player health3 throughout. Stop requested while paused, target still alive.
No successful interrogation, dialogue, next checkpoint or mission pass claimed.

Evidence includes navigation_samples.json, window_route_result.json,
pressure_probe.json, pressure95.json, pressure88.json, input log and frames.
These wall-time samples include pause/review/capture costs and are not performance
measurements. No new RenderDoc capture was justified by a visual discrepancy.

Next source question: window stress branch in retained InterrogationPressure.txt
uses positive motion, actor health, current control parameters and a squared
health-dependent factor. A low arbitrary health floor may stop ordinary gameplay
before useful stress gain; it is not a correctness requirement. Do not simply
repeat input amplitudes or claim a native bug. Inspect those parameters and the
original branch, retain the fast route, then test a source-informed pressure
sequence with actual state1 ->2 ->3 acknowledgment. Use xemu/GDB only if a
specific native/original divergence remains after this trace.


## Original pressure branch and missing context — 2026-11-18

Evidence: private/test_evidence/window_stress_01. Existing Ghidra project opened
read-only, no analysis/database save, nine constants exported by ExportWindowStress.
Original instruction exports and generated recomp_0021.c:23632 onward agree in
reviewed comparisons, CVTSI2SS, scalar arithmetic and clamps. This is static review
of a branch, not a whole-function differential execution pass. No native fix found.

At00122C38, config byte+8 equal4 selects a different stress calculation using
player+143C and +1418. Only the other branch(00122CE7–00122E19) has this rule:

- Let H=target health, C=capacity, D=signed integer parameter+0, K=float parameter+8,
  P=player+141C and V=player+1420. Original code converts D with CVTSI2SS; do not
  reinterpret D bits as float because of inferred decompiler casts.
- Requires(P>0.1 or D>4H) and V>0. These are not stick-percentage thresholds.
- Clamp B=0.5D to[0,H]. For positive H>=0.25C, use factor(B/H)^2; below0.25C,
  use1. Multiply factor by0.8 unless global0046F670 equals1.
- Meter reduction is proportional to(P - previous P),0.5*(1+V*V/K),that factor,
  and C, with original float32 rounding/order and final[0,C] clamp. Full branch
  eligibility also depends on surrounding state. Static factor alone is not a
  prediction of the outcome of a held-stick input.

For C30, the conditional low-health threshold is7.5, strictly below which the
factor changes to1. The last live test stopped at15.4313. That stop was a chosen
experiment limit, not a game correctness rule. HOWEVER the window's actual config
byte was not captured, so applicability of this branch is still unproved. Do not
claim that lowering health will necessarily complete the window interaction.

Original constants:00381630=.1,003815F4=4,003815C0=.5,00381644=.25,
003816C4=.8,003815C4=1,00381CF0=.016,00381BE0=3.5,00381638=1/30(float32).
Update0012401B–00124068 relaxes meter toward capacity. Capacity30 implies about
3.5 units/guest-second. analyze_recovery.py selects29 consecutive unpaused samples
with the same target, unchanged health, increasing unclamped meter and positive
unscaled guest-time delta. Median3.499847,min2.937779,max4.082934. This supports
consistency of net recovery, not exact timing/equivalence: asynchronous reads can
straddle updates and stress operations can overlap. Full intervals retained.

pressure_context.py extends the live-validated observer read-only with config,
byte+8,stage index,selected parameter pointer/raw56bytes,integer+0,float+8,flags+34,
control mode,player+13FB and +1414..+143C. Original00122074–00122097 establishes
stage lookup; end-of-read identity checks reject changes. Diagnostic index bound64
is explicitly a capture limit, not an asserted guest rule. No memory/input writes.
Five synthetic tests pass; live context NOT validated. observe_progression06.py
and matching existing route/controller copies are compile checked, not launched.

Next bounded measurement: reuse the40s route, capture actual stable configured
kind/stage/parameters before pressure and during a short acknowledged motion.
If type4, analyze its force branch; otherwise calculate the actual health factor
and net meter trend before choosing another sequence. Require observed break and
dialogue transitions for success. If original/generated behavior diverges under
matching inputs, use a focused original-execution comparison; do not install tools
or replay navigation solely for more status data. Full mission remains incomplete.


## Window break and dialogue verified — 2026-11-18

mission_progress_live_06 uses unchanged native b73a7619, isolated fixture and
ordinary controller inputs only.2058 observer samples include364 active samples.
Pressure context is now live validated: config kind1, stage0, control mode4,
parameter+0 integer8, +8 float45, flags+34=8224. Original non-type4 branch applies.
At health30 its factor is0.8*(4/30)^2, about0.01422; below7.5 the factor is0.8.
This explains why the previous floor15 prevented testing the stronger regime.
It is not an isolated per-instruction execution comparison or a native fix.

The route stopped at health1 near the bat-room exit; ordinary manual movement
continued in the same process. Later health2 allowed the prepared entry controller.
It correctly grabbed D600D5 but timed out requiring held mode12. After resuming,
mode5 persisted and scene34 visibly showed QUICK KILL/INTERROGATE with held target.
The four ordinary movement pulses(right300,forward250,right300,forward150) and A
then entered mode17. Preserve window_entry_result.json and window_route_result.json;
this is NOT an automated route pass. Do not repeat mode12-only gating.

pressure06.py sends at most60 down400ms95% pulses with health/deadline/state guards,
stopping on band entry.16 pre-pulse observations imply15 pulses. At stop target
health4.6789317, ratio0.5450624, state1, timer0.556476. A subsequent ordinary
down800ms80% pulse and2s settling reaches state2 without further target health loss.
Resuming for4s then observes state3. Observer times: first state1 at459.922s,
state2 at481.672s, state3 at493.204s. Pauses separate these wall times; do not infer
hold duration by subtraction. Reads are non-atomic: first state1 sample ratio
0.700967 is just outside the band, so it cannot establish an exact threshold breach.

Scene42 visibly shows BROKEN, +500 and the release tutorial. Final pending reward
500, reward counter1, charge4.0374999, banked HUD2276. Target alive4.67893 and final
player health3. No banked500, actual release, rescued civilian or mission checkpoint
claimed. Release tutorial says A Continue, then A shield and A again to release.
A future controller must acknowledge each transition rather than blindly batch A.

Session exits0 after523.25s under the600s bound, controlled30-flip cleanup; no logged
faults. Immutable fixture and all6 unfinished-file hashes match. Receipt and first
state snapshots in milestone_report.json; full samples, input log, pressure trial,
band_followup and screenshots retained. No native edit or new CTest run needed.

Existing Slaughter activation and RenderDoc evidence in SLAUGHTER_ACTIVATION_GATE.md
remain applicable to this executable. The effect test used an isolated diagnostic
charge setup; independent ordinary earned-charge activation also passed previously.
This window reward is ordinary charge acquisition, not a new Slaughter activation.
No new rendering discrepancy warranted another RenderDoc capture here.
Next: release target, proceed north and verify onward checkpoint with the successful
pressure sequence and corrected held-state acknowledgment. Full mission remains open.


## Release, banked reward and next encounter — 2026-11-18

One bounded follow-up session, mission_progress_live_07, on unchanged b73a7619:
`python scripts/checkpoint_session.py --name mission_progress_live_07
--reference-manifest private/test_evidence/frame_delta_01/current_session_reference.json
--seconds 900 --capture-interval 20 --capture-limit 40`.
Private controllers/observer: mission_route_07. Observer own deadline800 seconds.
Actual controlled exit802.516 seconds, no logged faults,3392 samples/554 active.
Immutable fixture and all6 unfinished-file hashes match. No native edit/CTest rerun.

held_gate.py accepts verified modes5 and12 for the same living held target while
unpaused.2 retained-data tests pass, including rejected wrong handle, zero health,
mode1, interrogation state and pause. This resolves live_06's mode12-only timeout.
However route health guard again stopped at1 near the bat-room exit; the same
ordinary-input escape recovered in-process, health later2 then3. The four fixed
window approach pulses entered normal selection13 from a different start position.
A returned to held5; face(-2,-.8), forward300 and A from[-.856,-62.892] entered the
window. Resulting scripted-entry timeout remains retained; no automated-route pass.
Future approach must use live position and held-target checks, not four fixed pulses.

pressure07.py reached band but its single80% follow-up did not sustain it: maximum
observed timer1.928138 seconds, then recovery to full. Target health4.495242 remained.
A bounded up800/down800 at80% reduced ratio1 to.843546 without health loss.
motion07.py then alternated up/down800ms80%,850ms between starts, at most24 pulses,
stopping on changed target, health loss, pause or break.10 pulses reached state2,
ratio.386510; all11 controller samples retain health4.495242. Resume reached state3
and release tutorial, visible scene20. This is a second ordinary break, with a
better supported low-health motion sequence; not a universally validated controller.

release07.py requires paused dialogue state3 and living D600D5. A dismisses tutorial;
A returns to acknowledged held5/12; A releases, acknowledged heldFFFFFFFF while
target remains alive. Release observed at352.172 observer wall seconds. Each stage
is bounded and recorded in release_result.json; no memory writes. Banking appears
at610.829: components[0,0,2276,500],pending0,HUD2776. Player is stationary at
[-1.923943,3.01,-30.72093] at that sample; do NOT attribute banking to crossing the
later movement threshold. Current record4043184 remains unchanged: no new checkpoint.

North route: face+Z from window; ordinary forward toz-49, X/forward crosses into
kitchen nearz-45. Continue north tox~-1/z-34.41; strafeleft250 aligns doorway at
x~-1.94, X/forward500 reachesz-32.09. Forward300 toz-30.72, face+X triggers hostage
fine-aim tutorial (scene38). All this onward traversal retained player health3.

Hostage encounter: DB00DA is non-protected hostile20 health; DC00DB is protected5,
DA00D9 protected30. Initial fine aim projection of hostile90%-height reaches within
.6 degrees, but scene44/52 shows wall/furniture obstruction and hostile/hostage
projected overlap. NO RT command was sent. Old route_query meshes cover two draws
from the earlier room, so were not used as proof of this room's sightline.
North-side movement tox3.135/z-29.319 preserves health3 but does not establish exposure.
Second bounded aim attempt fails alignment budget after hostile moves. DC00DB is last
present at637.563,health5; absent at637.766 before that move. Absence from this filtered
actor inventory is not proof of a specific death cause; rescue is NOT verified.
End near[5.08055,3.01,-27.56073],wall blocks further east movement. Scene57 retains
obstruction. Controlled stop, full health3,HUD2776,charge4.0375. No mission completion.

Next technical task: inspect the hostage-room route/sightline and actual dynamic
head/hostage geometry, not repeated static-target aiming. A targeted RenderDoc frame
of this new room would help identify the obstruction if asset/retained evidence is
insufficient; earlier Slaughter capture does not cover it. No rendering defect has
been proved and no new RenderDoc capture was taken. Keep the successful release and
banking assertions as integration coverage; preserve failed aims and all input logs.


## Retained hostage analysis and lifecycle instrumentation — 2026-11-18

Evidence: private/test_evidence/hostage_review_01/retained_analysis.json; analyzer
mission_route_07/analyze_hostage.py. No new game run, native change or GPU replay.
First aim has60 geometry samples, hostile position unchanged; final hostile and
protected DC00DB90%-height reference points differ by only0.081009 degrees.
This is smaller than the controller's0.6-degree stopping tolerance. Alignment to
that approximation cannot distinguish the two actors. These are descriptor-height
reference points, NOT animated heads or collision volumes. Do not call this a
proved blocked headshot or alter weapon collision to make it hit.
Second attempt has78 geometry samples and maximum0.69981m hostile displacement
from its initial position, then alignment budget failure. Static aim calibration
and a higher pulse budget are not substitutes for current target/exposure evidence.

From the paused tutorial candidate at517.094s to first filtered absence637.766s,
unscaled guest clock249488 ->274666ms advances25.178s; wall interval120.672s.
The initial row alone cannot distinguish manual pause from the exact tutorial
onset. This is an observation window, NOT an identified hostage execution timer.
DC00DB's last retained actor sample has health5. Existing actor_observer.py skips
objects whose type(+0C) is nonzero, so absence could mean table removal, generation
reuse, or type change. No cause can be recovered from the filtered rows alone.

actor_lifecycle.py reads requested slots for DA00D9/DB00DA/DC00DB, retains pointer,
current handle and kind, and reports unallocated/generation_mismatch/non_actor/actor.
Health is read only for a matching type0 actor; even nonpositive health is recorded
as an observation, not a semantic death classification. Slot/header rechecks reject
concurrent changes, pointer bounds and finite health remain enforced.6 synthetic
tests pass, including no health reads on wrong generation/non-actor and races.
observe_progression08.py includes this read-only stage in the existing transcript-
on-error observer; compile checked only. LIVE lifecycle validation remains open.

Smallest next graphics measurement: use the existing checkpoint_session.py optional
RenderDoc DLL from _Tools/RenderDoc_1.47_64 on a bounded session; retain one frame at
the hostage tutorial before dismissal and before spending encounter simulation time.
Pause-state geometry is useful for draw/binding/transform inspection; it is not a
live performance capture. Replay with scripts/replay_d3d11_capture.py and inspect
with scripts/audit_renderdoc_frame.py. Select/export the actual obstructing draw and
its transforms before proposing an approach through it. No capture exists yet for
this room. The older two-draw mesh fixtures belong to another room and cannot answer
this question. Capture must fit the100GB peak budget; completed caches now deduplicated.

Next acceptance requires original ordinary inputs, matching live target identities,
actual visible exposure and preserved hostage state. A RenderDoc geometric ray alone
is not guest collision/shot proof. If a native/original rendering discrepancy is
established, compare matching original execution before changing the renderer.
