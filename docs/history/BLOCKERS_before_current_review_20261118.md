# Current blockers — 2026-11-18

Normal-play configuration drift is closed: launcher now defaults to verified original-GP JIT execution used by measured runs, rather than the older bypass. Missing backend is actionable staging/preflight failure, never silent emulation fallback. Full audio fidelity/startup-gap/EP breadth remain unverified; promoting the already-measured backend does not close campaign or platform gates.

Active engine throughput now has a bounded current-build baseline:900 frames/33.752fps while24 ordinary inputs are delivered, graphics CPU92.9% of one core. Average provisional30fps target clears here; p9535.333ms and11% over-budget frames prevent locked30fps acceptance. This does not establish sustained enemy combat, mission completion or every rendering effect. Avoid further checkpoint-average micro-optimization loops.

Sustained performance evidence remains missing: long mission sessions use only30 terminal flip intervals to exit, not continuous combat timing. Existing checkpoint harness smoke inputs finish before its timing window. Neither establishes sustained active-workload speed. A bounded workload with inputs during measurement is the next discriminating gate; do not repeat encounter navigation or accept another synthetic local gain as engine progress.

Owned-input GPU candidate supplies no measured throughput benefit: 1MiB diagnostic control passes correctness but loses all cold comparisons; warm reuse is mixed. Default16MiB comparison remains invalid due baseline input-delivery discrepancy absent under RenderDoc. No production fix is justified by this isolated discrepancy. Stop extending this experiment; graphics-thread preparation remains the engine bottleneck.

Owned-input GPU prototype is currently blocked at output equivalence, not performance acceptance. Baseline/candidate diverge within draw239 before the first captured program transition; shader-switch attribution is unsupported. This is an offline experimental failure, not evidence of a defect in the unchanged native runner. Bound diagnosis to captured vertex inputs/bindings; do not expand into encounter investigations.

Owned input reuse has correctness/prototype evidence but no CPU win:full source gathering plus comparison/versioning costs~0.43ms more per477 captured cold callbacks. Warm unchanged replay is not consistently faster. A GPU store remains unqualified until actual upload/submission/completion savings exceed that cost with exact mutation/queued-version checks. Most observed reuse is380 callbacks apart,so neighboring-draw batching does not capture it.

Missing real resident-layout evidence is now supplied by input_footprint_native_01.35.16% observed guest attribute reads repeat identical decoded values, but intervening writes/lifetime/barriers were not monitored and no raw bytes were captured. Persistent reuse still needs an exact ownership/invalidation mechanism; do not infer it from matching values or reinstall rejected per-draw raw uploads. Driver Map and program preparation remain distinct costs.

Index-table clear elimination does not establish a live gain: quiet paired600-frame test slowed2.89% in mean frame time. Reject and close; no threshold tuning. Large resident callbacks (~1056 output indices on average within measurement) require representative preparation/transport work, not claims from4-vertex fixtures. Current idle checkpoint throughput exceeds the provisional30fps target; sustained combat/general gameplay remain unverified.

The isolated batch decoder improvement did not transfer to the read-order-preserving full-executor candidate. Compact mixed-workload ratios are mostly 0.914-0.951 (reference/candidate), with only one 1.009 result; unchanged-path controls also regress. No production candidate is qualified. Graphics host preparation remains the measured engine bottleneck; real workload reuse/admission evidence is needed before an architectural optimization.

Engine speed priority: no measured production candidate yet. Draw-local float decoding now has positive isolated evidence, but full-executor layout/index/ownership cost and live benefit remain unproved. Do not substitute decoder ratios for FPS or resume rejected upload/grouping experiments. See ENGINE_THROUGHPUT.md.

Hostage disappearance is ambiguous because the existing inventory filters nonzero
object types. New read-only lifecycle capture distinguishes empty slot, reused
handle generation, non-actor and matching actor/health; live validation pending.
Static90%-height aiming has only0.081-degree hostile/hostage separation, so it cannot
establish a clear shot. Next-room RenderDoc geometry is still missing; old-room
meshes and aligned camera angles are insufficient to justify firing or a GPU fix.

Window release and reward banking are now verified. Next encounter is the hostage
room beyond the kitchen: furniture/wall obstructs the attempted shot, target moves,
and static reference aiming is insufficient. DC00DB disappears between637.563 and
637.766 observer wall seconds, before any player shot. Cause is not independently
traced; no rescue/death attribution or new checkpoint pass. Do not reuse old-room
RenderDoc meshes as this room's collision evidence. See latest INTERROGATION_STATE.md.

Window pressure completion is no longer blocked: live_06 reaches states2/3,
visible BROKEN and pending500 through ordinary inputs. Release and onward mission
checkpoint remain unverified. Route reliability still needs attention: route health
guard stopped at1, and entry controller incorrectly required mode12 while valid
held state5 remained stable. Manual corrections stayed in the same bounded process.
No native defect or need for a pressure workaround was established.

Do not infer a window translation bug or assume the health-factor branch ran.
The live_05 evidence lacks control type/stage/parameters; type4 uses a different
stress branch. The new private context reader captures these with identity guards.
Pressure completion and full mission remain unverified. No further blind amplitude
sweep is justified; next bounded run should read the configured branch first.

Active interrogation fields now validated live; completion remains open.
Window help uses up=raise/down=slam. Strong tested downward inputs cause health
loss but sampled stress never enters the .2-.7 band (minimum ratio .889958).
No game defect proved: original pressure code depends on motion and target health.
Next trace the actual window control parameters/stress branch before another
input-strength sweep. Prior invalid-pointer failure did not recur in live_05.

The live_02 pointer failure remains unresolved; live_03 did not reproduce it.
Live_03 reached window corridor safely in one bounded run, but did not enter the
interrogation before the deadline. Field-state validation and mission/checkpoint
completion remain open. Diagnostic file-sharing race now has a tested bounded fix.

Bounded mission_progress_live_02 stopped on an observer invalid-pointer error;
native cleanup exited0 after168.031s with no runtime fault lines.317 samples
validate only inactive interrogation state, not held/interrogation fields. Shortcut
through the first room reached the bat room but health fell3 ->1; no new encounter
or checkpoint pass. Error address/stack was not retained, so cause is unresolved.
A bounded read-transcript recorder with5 passing tests now instruments the next
private driver; no checks bypassed. See INTERROGATION_STATE.md. Native/fixture/
unfinished unchanged. Next capture must localize this observer failure before
claiming live interrogation validation; do not repeat the shortcut as proven safe.

Interrogation acknowledgment now traced to original instructions: actor state
1 ->2 requires more than3 guest seconds strictly inside the meter band; state3
is a separate dialogue-gated transition. Private read-only observer implemented,
eight synthetic tests pass, including guest float boundary rounding and stale
identity rejection. No new gameplay run or native change; live validation remains
required. See INTERROGATION_STATE.md. Next use these fields in the next bounded
progression run, then complete the window interrogation and onward checkpoint.

Mission progression run `mission_progress_live_01` completed a controlled native
exit after 1619.765 seconds, with 7303 read-only samples and no reported faults.
The unchanged b73a7619 executable traversed the first adjoining room, actual bat
room, and window corridor; normal choke interrogation reached BROKEN, contextual
kills and a civilian interaction produced pending reward 850. HUD remains 2276:
850 is not banked score. Final health 3, window special interrogation entered
(camera mode 5), completion unverified. No mission/checkpoint or performance pass.
Fixture and six unfinished-file hashes match. See VERIFIED_ACTOR_DAMAGE.md.

Correction to the immediately preceding milestone: adjoining_room_live_02 reached
the first adjoining/fine-aim room, not the bat room. The bat room lies beyond its
west door. The longer run below establishes that distinction from actual frames.

Adjoining-room entry controller corrected: opening the door does not guarantee
player traversal. Bounded ordinary forward pulses now pass; live_02 reaches the
bat encounter and banked HUD2426 (+150), but rescue/room exit remain incomplete.
Native exit249.781s clean; fixture/unfinished unchanged. Harness now permits an
explicit120-1800s mission session (default240 unchanged); five lifecycle tests
pass. No longer live test yet. See VERIFIED_ACTOR_DAMAGE.md.


navigation_route_live_02 verifies the forward-first doorway route: ordinary X
KICK DOOR, source crosses x21 to19.12743, adjoining room visible, health3. Native
exit167.062s controlled/no faults; fixture/unfinished hashes unchanged. Controller
review timeout retained: crossing preceded timeout, late decision did not execute.
No mission/checkpoint pass. See VERIFIED_ACTOR_DAMAGE.md; reuse this entry route.


Bounded navigation_gap_live_01: right-first approach blocked before z-63 gap.
Six right and eight forward pulses stop at x27.72872/z-66.77461; health 3.
276 samples, 150.297 s clean controlled exit, fixture/unfinished hashes unchanged.
No portal/checkpoint pass. Next use proven forward strip before lateral approach.
See VERIFIED_ACTOR_DAMAGE.md. Native unchanged; no new CTest/performance claim.


Slaughter prerequisite follow-up: original-XBE caller registers and four helper
predicates traced with read-only Ghidra. Camera mode 1 and additional actor/weapon
checks precede the charge gate; 00193B80 returns its scalar in XMM0, despite the
inferred integer decompiler signature. Existing bounded effect/ordinary activation
evidence revalidated; no new gameplay run or native change. See
SLAUGHTER_ACTIVATION_GATE.md. Next mission navigation/checkpoint gate remains open.


Banked-score gate passes: pending 100 becomes section score 100 and HUD 2376.
Mission navigation/checkpoints and sustained gameplay remain open. The firing
gap did not establish capsule clearance; source stops near wall x 21.41. Inspect
a full-height route candidate before another bounded crossing; do not repeat
hit/banking-only boots or claim a navigation defect from this obstruction.


Lethal-hit/pending-reward control is now supported by same-target damage, prior
health 8, actor removal, pending 100 and matching HUD +100. Exact zero-health
sample was not retained. Banked-score/mission/checkpoint progression and sustained
combat remain open; do not replace those gates with another hit-only test.


Positive actor collision/damage is now verified on the current native build.
Next missing gate is bounded kill/reward/charge attribution and mission progress.
Avoid treating queued RT as firing: one capture-overlapped pulse produced no
firing-path increment. Use acknowledged simulation/input controls. No native
weapon or damage defect was established by the earlier targeting failures.


An actual model surface is identified near CF00CE head, but its total projected
part is only 13x14 pixels and the slats expose less. Existing +/-0.6-degree aiming
is insufficient to justify another unchanged upper-reference retry. Need broader
exposure or independently validated fine control, then actual collision/damage.


Current positive-hit gate remains unpassed: eligible CF00CE upper reference is
visually occluded by a separate wood-slat panel. Query eligibility and old wall
clearance do not prove exposure. No shot attempted. Replace single-draw sightline
selection with current-frame foreground coverage before another input test.


D300D2 must not be used for this shot test: original query callback explicitly
rejects its live object+80 bit1000. The prior diagnostic omitted this check; no
rendering/damage defect is established. Positive-hit gate now requires original
query eligibility plus visible exposure and actual collision/damage. Eligible
upper-reference candidates exist offline; skeletal-hit and live exposure remain
unverified. Stop further movement/aim-only retries against D300D2.


Movement direction is now proven; remaining exposure test needs a slightly larger
measured strafe. Eight pulses reached -0.711365 Z; center clearance alone was
insufficient (1/81 margin rays blocked). No actor hit/damage claim. Revised bounded
movement budget follows measured pulse response, keeping position, exposure and
alignment gates. Current native has no demonstrated movement/damage defect here.


Clear-sightline candidate identified offline: camera shift -1.0 world Z avoids
the captured wall draw toward D300D2. It is not a whole-scene visibility or guest
collision proof. Need bounded ordinary movement with measured direction/position,
fresh mesh/geometry and visible exposure before a positive-hit test. No renderer
or damage change justified by this scene analysis.


Diagnostic aiming now converges in this fixture; visible exposure remains the
positive-hit blocker. RenderDoc identifies the actual wall draw at the aligned
reticle, with depth writes and later depth-rejected geometry. No evidence supports
changing renderer depth or damage rules. Need an exposed sightline or measured
repositioning before a traced actor hit. Mission/release gates remain open.


Exposure/positive-hit gate remains open. D300D2 inspection stopped without firing:
fixed-gain corrections overshot, and retained frame does not establish this actor's
exposure. Do not repeat the same pulse sequence. Need settled camera observations
and bounded feedback before further correction, plus visible exposure before fire.
Do not infer an input translation defect from finite-pulse gain variation.


Positive actor-hit control remains open because the geometrically aligned target
is behind an intervening world impact. Full-input aiming works; angular proximity
is insufficient for target eligibility. No basis for changing damage or collision
semantics. Establish an exposed target and verify actual collision/damage; do not
repeat aim-only shots at these same centers. See AIM_GEOMETRY_TRACE.md.


Live aim calibration rejected the first 100-ms 40% horizontal pulse: measured
rotation -0.01154985 degrees, below the predeclared 0.05-degree minimum. No vertical
pulse, corrections, shot or tracer attachment. aim_live_01 ended cleanly in
94.015 s / 160 s ceiling, exit 0, no faults, fixture unchanged. Original stick
normalization traced with Ghidra; unchanged generated helper passes 80 offline
value/ABI cases. 40% raw becomes 0.166605622 after the 30% deadzone; full input
becomes 1.0. Downstream camera response remains unresolved. No production bug or
speedup claimed. Next one bounded full-magnitude calibration with unchanged
rejection/alignment gates. See AIM_GEOMETRY_TRACE.md.


Positive actor-hit gate still open. Camera basis is not a universal weapon-ray
oracle: original direction logic includes camera collision queries, skeletal
intersection and aim-assist branches. Historical measured nearby actors are left
and below camera forward. A validated read-only geometry reader supplies current
measurements for the next test, but no live calibration or hit has occurred in
this milestone. See AIM_GEOMETRY_TRACE.md; do not infer a damage bug from misses.

Actual collision identity is now captured for the single-trigger control:
FFFFFFFF (no object), world/material reference present. No damage-dispatch event;
no sampled health/reward change is expected from this non-actor result. This does
not establish a general damage bug or resolve broader combat. Missing gate is a
proven positive actor collision and its damage/reward outcome. Establish aim from
measured positions/direction before another bounded attempt. See SHOT_PATH_TRACE.md.

External collision-call tracer implemented independently of the native build.
Five synthetic debugger cases pass: two-thread TLS/entry capture, timeout detach,
unrelated fault/breakpoint forwarding and bounded event cap. Current PDB and
compiled linker-thunk calls validate the reviewed collision-to-damage path.
No title attachment this milestone; native and unfinished work unchanged.
Next one bounded shot trace at 00162830/000F0BE0 with exact EXE/PDB hashes,
then correlate collision identity with damage/reward. See tools/call_watch/README.md
and SHOT_PATH_TRACE.md. No FPS or gameplay-acceptance claim.

Single-trigger control now proves firing-accounting activity and ammo use;
it does not identify the collision surface/actor. No damage/reward occurred in
115 samples, and original hit-accounting predicates prevent using a counter as
a universal hit oracle. Trace collision record at 00162830 and dispatch arguments
at 000F0BE0 before diagnosing a combat bug or retrying aim. Current native and
Slaughter earned-activation result unchanged. See SHOT_PATH_TRACE.md.

Combat reward/mission gate remains unverified. The bounded reticle_target_live_01
run resolves three non-protected actors and includes 12 positive selection flags,
but no observed damage/reward. 732 of 790 samples are paused; paused snapshots
missed every positive flag. No permanent targeting failure is established.
Original 00106390 can accept an intersected actor other than the selected handle.
Missing evidence is actual shot emission and collision identity/result, aligned
with target state on a shared clock. Preserve original targeting/damage rules;
see RETICLE_TARGET_TRACE.md. Ordinary earned-charge Slaughter activation already
passed in combat_charge_live_02; do not confuse this remaining combat gate with
an activation failure.

Current-build actor damage observation: full handle 0x00D000CF changes health
5 -> 2.5 -> 1.25; no hostile kill or reward increase. 879 samples, clean controlled
272.359-second exit, no faults, fixture/native/unfinished work unchanged. Original
XBE contains matching protected-actor halving/counter branch; historical actor
flags support it, but live branch predicates were not captured. Do not mistake
this hands-up target for an enemy-combat gate. Read-only detail observer now adds
raw classification flags/counter for the next targeted test. No production fix.
See ACTOR_DAMAGE_GATE.md; mission completion remains unverified.

Current-build score observer passes its HUD control, but timed combat replay does
not reproduce a hit: 810 samples retain score 2276, pending reward 0 and charge
1.5375. Target is visibly off reticle before final shots. Clean controlled exit
174.422 s, no faults, fixture/native/unfinished work unchanged. Do not infer a
score bug or repeat blind timed aiming. Original actor handle lookup now traced;
read-only observer validates 51 historical actors and rejects reused/removed slots.
Next visual-feedback aiming plus identity-checked damage/reward observation.
See REWARD_SCORE_TRACE.md; no production change or additional Slaughter test.

Reward/score observation clarified offline; no new playthrough or native change.
Original HUD sums per-section banked scores, while player+0x14F8 is pending reward.
Historical dump components [0,0,2276,0] reproduce HUD 2276; individual fields do not.
Unchanged generated ceil/integer helper chain passes 276 finite-input/ABI cases.
Read-only score observer passes retained-dump and negative controls. No arithmetic
fix justified. Next capture pending/banked reward with the proven aiming sequence
before inferring a combat failure from unchanged HUD. See REWARD_SCORE_TRACE.md.

Ordinary earned-charge/Slaughter activation gate now passes on native b73a7619.
Read-only observation recorded charge 1.5375 -> 2.0375 during ordinary firing;
normal Y activated the effect, drained charge to zero and exited. No gameplay
state writes. HUD score stayed 2276: no confirmed kill is claimed. Corrected
harness completed in 232.266 s, controlled exit, no faults, fixture unchanged.
696 samples and effect frame retained in combat_charge_live_02. All six unfinished
files match. Existing RenderDoc evidence reused; no native change or FPS claim.
See COMBAT_CHARGE_GATE.md. Next confirmed combat/interaction and mission coverage;
do not repeat activation-only boots or weaken original thresholds.

Ordinary combat/charge gate interrupted by a reproduced capture-trigger sharing
violation, not an identified native crash. Fine aim/rotation/firing work, but no
kill or charge increase; final aiming sequence was never delivered. Exact build
and honest interruption report retained. Harness now retries only Windows 32/33
within two seconds and preserves reports on orchestration failures. Four focused
Windows/lifecycle tests pass; no game rerun for this fix. Native b73a7619 unchanged.
See COMBAT_CHARGE_GATE.md. Next bounded normal combat with corrected harness and
observed aim direction; no input-only or diagnostic-charge acceptance.
New untracked PC gore-patch archive is preserved and inventoried, not applied.

Slaughter refusal traced to original charge gate: checkpoint has 1.5375, needs >=2.
Current-build ordinary Y control remains inactive. A clearly labeled isolated
four-byte charge setup to the normal maximum 20 enables original Y activation;
effect drains and returns to normal rendering. This is diagnostic, not earned
charge/combat acceptance. RenderDoc captures/replays 308 draws and confirms scene
source plus dependent lookup bindings. Controlled exit 116.969 s, no faults,
immutable fixture unchanged. Native b73a7619 unchanged; six unfinished paths match.
Corrected offline replay decoding for current 656-byte constants: 0 -> 9 decoded
states, identical output pixels. See SLAUGHTER_ACTIVATION_GATE.md. Next bounded
ordinary combat/charge and interaction coverage; no further effect workaround.

Read-only original-XBE Ghidra audit and current-build timer measurement pass.
The title uses elapsed seconds, original 1/120..0.25-second bounds, and a separate
scale divisor. Two unpaused windows advance guest timers within 0.2% of host time;
two paused windows hold gameplay timers constant. 450 samples, 45-second capture,
137.484-second controlled session, no faults, immutable fixture unchanged.
Native b73a7619 unchanged; existing 95/95 CTests apply. No pacing fix or FPS claim.
See TITLE_FRAME_TIMING.md. Next trace Slaughter activation prerequisites and reuse
retained effect fixtures; do not repeat cadence captures or the failed combat route.
All six unfinished paths remain byte-identical.

Integrated a reproduced shared-TSC initialization race fix through patch 53.
The old counter returns 1,000,000 guest seconds then zero in a forced concurrent
first-use test; Windows once initialization prevents the partial-origin read.
Rate remains 733333333 Hz, matching original-XBE wrappers verified with Ghidra.
Four bracketed real-clock intervals per implementation pass; this is not a speedup.
Full native build, launcher preflight and 95/95 CTests pass (137.08 seconds).
New native b73a7619...; no game run on it yet. No causal claim about combat or TLS.
See GUEST_CLOCK_INITIALIZATION.md. Next audit title frame-delta consumers before
inferring normal simulation speed. All six unfinished paths remain unchanged.

Bounded current-build combat/effect attempt did not pass: no scored kill or
Slaughter activation verified. Game Over and subsequent checkpoint return are
visually verified, but the late RenderDoc request hit the unchanged watchdog
(exit 3); no .rdc or controlled exit completed. Do not label the run successful.
Exact failed exe/PDB/receipt preserved. See CURRENT_COMBAT_ATTEMPT.md.
Next inspect simulation clock/cadence contracts before repeating combat routes.
No native change; six unfinished paths preserved; size 97.0276 decimal GB.

Current-build normal-menu section reload passes: unpaused ammo 8 -> 6, confirmed
Restart Section restores 8, and post-reload firing yields 7. Score stays 2276.
Controlled exit zero after 176.485 seconds; no logged faults or fixture changes.
This is one bounded functional scenario, not death/reload, the historical TLS
crash fix, sustained combat or mission completion. See CURRENT_RELOAD_GATE.md.
Next bounded combat/effect validation; do not repeat quiet timing or reload loops.
Native 13515c00 and unfinished work remain unchanged; size 96.7391 decimal GB.

Current native 13515c00 passes the short quiet checkpoint gate: 600 intervals,
mean 27.846 ms, p95 32.591 ms, 35.911 FPS; 23 intervals exceed 33.333 ms, max
42.192 ms. No profiler/RenderDoc/GPU timestamps, faults or fixture changes.
Scene verified. This is not a historical speedup, sustained combat result or
campaign completion. See QUIET_CURRENT_GATE.md. Move to bounded functional
integration; do not keep optimizing idle fixtures after this gate passes.
All unfinished paths are preserved. Project size 96.5986 decimal GB.

Read-only Ghidra audit scanned 868,576 instructions; its 13 low-bit matches
are not confirmed inline packet construction. Retained five-draw fixture has
zero inline words. This is limited evidence, not proof of global absence.
Keep inline candidates offline and deprioritize this branch until title usage
is demonstrated; no native fix is justified by synthetic correctness alone.
See INLINE_TITLE_AUDIT.md. Next bounded gate is quiet current-build frame timing,
then functional integration if the documented budget passes. No game run here;
native 13515c00 and all six unfinished files remain unchanged.

Expanded inline controls expose two independent fidelity issues. Width-only
fix fails 56/64 mixed layouts; component alignment plus element-span checks pass
all 64. Correct layout still fails all four fixed-transform output comparisons;
removing the unconditional inline transform bypass passes all four exactly.
Both are isolated candidates, not production fixes or game-speed claims. Pinned
xemu layout/draw source supports investigation but is not a hardware oracle.
Next inspect title inline packet state before changing its transform behavior,
and cover malformed element bounds/restoration. See tools/inline_layout_probe/
README.md and private/test_evidence/inline_layout_02. Native and unfinished work
remain byte-identical; no game run.

Offline inline-layout defect reproduced: signed-short and packed-normal formats
are assigned too many bytes, dropping all three synthetic primitives. A separate
candidate passes exact decoder-boundary comparisons (nine attributes per case),
with the float control unchanged. No production change or title-use claim.
The initial output fixture exposed the separate inline transform exception and
was not a valid equivalence oracle; failures are retained. Next resolve mixed
format alignment and transform semantics before integration. See
tools/inline_layout_probe/README.md and inline_layout_01/report.json.
Native 13515c00 and all six unfinished paths remain unchanged.

Current bounded GPU capture: native 13515c00..., 294 draws, 2.745920 ms GPU
draw intervals inside a 21.170176-ms envelope. The 18.424256-ms gaps remain
unclassified. Graphics CPU is 3156.25 ms over 3425.5546 ms wall (92.1% of one
core). Prioritize host preparation/submission/dependencies over shader tuning.
No quiet FPS gain or completion-policy change accepted. Six affected CTests,
seven harness controls and offline timestamp/pixel/error controls pass.
See GPU_TIMESTAMP_CAPTURE.md. Campaign and sustained combat remain unverified.
Earlier entries below are historical, including their then-current next steps.

Isolated DSP v1.0.0 is rejected for startup: eight exact trace replays pass,
but worst-frame wall regresses 1.72--1.80x despite lower medians. Buffered compiler
counters attribute 98.712 ms inside a 99.204-ms candidate frame to compilation.
This is not proof of the historical live underrun's cause. Established DLL/native
and all six unfinished paths remain unchanged. See GP_JIT_V1_EVALUATION.md.
Next causal measurement: bounded live GPU timestamps, validated offline first;
RenderDoc replay duration cannot substitute for current GPU execution timing.

Allocator pressure coverage: three complete exhaustion/reclamation cycles pass
348,371 checks; disabling reclamation fails the same oracle. Five related CTests
pass. High-water is not occupancy: current capture reports peak live 45,584 KiB,
while the synthetic test returns to zero live bytes at high-water 65,408 KiB.
No allocator fix or capacity expansion is justified; mission lifetimes remain
unverified. See CONTIGUOUS_PRESSURE.md. Next independent investigation: retained
cold-JIT audio startup evidence, without adding latency or hiding underruns.
Native 2d291147 and all six unfinished paths are preserved.

Mixed-upload model does not reproduce the costly Map tail (final p95 66�83 us
versus captured 256 us); no upload-policy candidate is justified. Actual copied
renderer controls pass; failed/limited/stale attempts are explicitly retained.
See MIXED_UPLOAD_REPRODUCER.md. Stop this synthetic performance branch and address
bounded real keyboard/window input coverage, which scripted pad tests do not prove.
The available Windows UI API rejects timed holds; this gate remains untested,
not satisfied by repeated taps. Continue independent correctness work.
Native 2d291147... and all six unfinished paths remain unchanged; no game run here.

Retained RenderDoc resource audit adds CPU API evidence without a game run:
ordinary 8-MiB vertex-buffer Maps account for 4.762 of 6.647 ms recorded Map wall
in the historical e4c310ce frame; resident inputs 1.598 ms, indices 0.252 ms.
All use DISCARD. This is captured CPU API metadata, not current GPU/frame time.
Next reproduce the mixed-stream Map pattern offline before proposing a distinct
allocation/batching candidate. See RENDERDOC_UPLOAD_RESOURCES.md.

Owned grouping experiment rejected: actual executor preparation plus owned input/
state copying, rebased indices and real renderer submission is slower than CPU in
three of four orders, despite reducing 1,126 strips to four submissions. Pixel
and ownership controls pass in the narrow untextured fixture. No production or
unfinished probe files changed, no new game run, no threshold/FPS promotion.
See OWNED_GROUPING.md. Next localize upload/driver costs from retained evidence;
do not repeat this queue design or the idealized consolidation timing.

Current live diagnostic now succeeds: native 2d291147..., 120 intervals, 5,476
exact PFB pairs, both thread captures complete. Graphics CPU is 3,125 ms over
3,346.497 ms wall; 77.2% of game samples are event wait/PFB poll. Paired PFB wall
is 66.61% command/other work, 21.62% completion End/Flush+poll, 11.62% geometry
Map; flip holds are zero. Not quiet FPS or sustained gameplay acceptance.
See CURRENT_PFB_PROFILE.md for evidence, nested timing limits and ranked actions.
Next: complete owned grouping experiment offline, preserving the unfinished probe
and current correctness gates. No production performance policy is promoted.

Implemented opt-in diagnostic wall deadline (PUNISHER_BENCH_MAX_MS / harness
--max-measure-ms). At the next completed flip it flushes real CPU/PFB and frame
buffers; partial completion exits 97, logs BENCH PARTIAL, and is reported only
as partial_metrics. Normal gameplay and completion/fence checks are unchanged.
Five actual-recorder deadline tests, seven harness tests, launcher check and six
affected native renderer/alias/completion/protection tests pass (26.01 s).
New native SHA: 2d29114750b428f423295d392bcf8ffba1291041984db7005f04e0e892887af7.
No live run on this build yet; this is evidence-retention work, not an FPS gain.
Evidence: private/test_evidence/frame_deadline_01. Initial synthetic disabled
fixture timeout was fixed by reducing its sleep-loop count, not raising limits.

Latest live attempt: one 600-interval sparse PFB capture on bcbbee98... reached
the expected scene but hit the unchanged 160-second watchdog before completion.
No frame/PFB trace was finalized; no speedup or live sparse-recorder acceptance.
Coarse rendering was already slow before recording. Next fix diagnostic partial
retention with an offline-tested wall deadline before any rerun. See
PFB_SPARSE_LIVE.md; all failed-run evidence and exact build are preserved.

Full unchanged native CTest suite: 94/94 passed in 218.59 seconds; reference
completion passed again in 3.19 seconds. Launcher check and 192/2,049-query
diagnostic scope/completeness checks pass. No production behavior changed.

Completion isolation update: the unchanged three native completion tests now pass
(reference 4.36 s), without a production fix or relaxed gate. The new copied
split fixture also completes all 2,048 reference iterations. Earlier timeouts
are intermittent and remain unexplained, not fixed. Bare D3D11 and split-scope
results, instrumentation limits, and denied WPR recording are documented in
COMPLETION_ISOLATION.md. Historical failure notes below remain evidence.

Completion timeout follow-up: the bounded offline phase trace attributes 20.031 s
of 20.047 s to polling, 11.6 ms to End/Flush; 19.943 s of pending-event observation
is nested in polling. It ends after 233 real queries with partial code 97, not a
reference-test pass. GPU queue/scheduling versus actual execution remains unknown;
these are not live game timings. See PFB_SPARSE_AND_CADENCE.md.

New acceptance blocker: renderer_completion_reference repeatedly exceeds its
unchanged 30-second limit. The preserved old recorder with the same renderer and
fixture also times out, so a sparse-recorder-specific cause is not supported.
A bounded copied fixture completes 233 real queries in 20.06 seconds; the
128-to-233 interval adds 9.04 s wall but only 0.30 s thread CPU. No test limit or
completion rule was weakened. Resolve this wait/pacing behavior before accepting
performance changes; see PFB_SPARSE_AND_CADENCE.md.

The prior PFB recorder overflow mechanism is fixed and offline-validated with
request-scoped phase snapshots. A new full live capture remains unperformed.
Actual-walker parameter-cadence candidate is rejected because acknowledgment can
precede publication of consumed GET; a 64-header threshold does not solve long
packets. The historical capture/audit notes below remain evidence, not an active
instruction to repeat playthroughs or install more tools.

Current RenderDoc audit (RENDERDOC_CURRENT_FRAME.md) establishes a valid current
D3D11 command frame, not visual equivalence or a PFB fix. The selected active
textures and geometry are present; no concrete rendering defect was established.
Matched Xbox scene/camera evidence is still required to judge lighting fidelity.
The nearby live screenshot is not an exact replay match and must not become a
pixel-regression oracle. Reuse the current RDC before further capture runs.

Latest PFB evidence is a rejected full capture with a retained 2.261-second
prefix on diagnostic e4c310ce... (52 patches). It attributes 66% of handshake wall
time to command/other worker work, with no configured flip holds and only 0.25%
in worker yielding. Actual GPU execution and OS runnable/blocking time are still
unmeasured; phase wall time must not be called either. No production fix accepted.
Before another capture, validate a sparse recorder against offline idle-loop stress:
rapid Sleep(0) transitions filled the current cap. Next candidate is acknowledgment
service cadence at existing safe boundaries, subject to ownership/GET/flip/fence
controls and a measured paired benefit. See PFB_LATENCY.md. The older diagnostic
summary below is historical and does not describe the current executable.

Latest diagnostic: optional dual-thread capture on native 7aadd6a4... completes
600 unpaused intervals cleanly; original 4dd55265... is archived. About 79% of
sampled game-thread stacks are event wait or PFB-flush spin. Graphics sync/upload
remain leading call sites. No production optimization is promoted. The bounded
raw-fetch experiment fails consistent total-cost benefit; keep it offline.
Next classify PFB request-to-ack latency versus flip pacing and host completion,
using retained evidence first. This supersedes strip grouping as the immediate
profiling priority; it does not reopen the rejected polling-helper micro-change.
See DUAL_THREAD_RAW_FETCH.md for exact identities, limits and regression results.

This is the current decision list. Historical failures, superseded next steps and
measurements remain in PROGRESS.md, topic documents, private evidence and Git
history. Do not treat an older next-step paragraph as an active instruction.

Storage cleanup brings the project below the user's 100-GB reported-size target.
Historical test partition placeholders have compact recovery records; current
play saves and native/xemu inputs remain intact. See STORAGE.md. The preserved
strip experiment does not justify lowering the GPU gate: its actual per-strip
queue fails to improve consistently, despite faster idealized consolidated draws.

## Historical verified baseline (4dd55265; superseded identities above)

- Working native XboxRecomp runtime and project D3D11 renderer; 50 patches.
  Current exe 4dd55265... passes all 94 native CTests (166.85 s), including
  mode-6 bump mapping on ordinary and compact resident draws. Previous
  executables/symbols and exact source/build evidence are preserved.
- Compact vertex transport is selected by the launcher. Its accepted quiet pair
  with actual GP/JIT audio improves 26.73 to 29.41 fps (+10.05%), with expected
  checkpoint images, no faults and unchanged fixture. This is a short idle
  window, not sustained 30-fps combat or campaign acceptance.
- Actual GP/JIT is explicitly selectable through play_native.py; scalar HRTF is
  retained. The 600-interval movement/fire smoke passes with ammo 008 -> 006.
  The heap-ownership and physical-span defects are fixed with negative controls.
- Original xemu execution now accepts a signature-only copy of the native save
  and loads the same Crackhouse section-2 scene, score 2276/ammo 008. Original
  and native retained images visually match the room/framing. Controller input,
  original keys and FATX preparation are no longer blockers. All existing native
  saves/default keys remain unchanged. See XEMU_SAVE_REFERENCE.md.

## Remaining gates

The packaged mode-6 gap is implemented and passes register/scalar/GPU mutation
checks. All 13 packaged pixel programs also pass 832 controlled CPU/GPU cases.
All nine packaged vertex programs also pass 576 cases in full and packed GPU
layouts. Synthetic inputs remain separate from material/gameplay proof. Subsequent owned grouping failed consistent benefit against CPU; keep the
existing GPU size gate.
All archive payloads validate; two version-7 XEGs remain unclassified and their
reachability is unknown. See RESOURCE_COVERAGE.md and BUMP_MAPPING.md.

1. **Sustained performance.** The accepted compact run averages 33.999 ms/frame,
   p95 38.238 ms. Driver upload/Map, real GPU completion waits and tiny CPU
   fixed-function strips remain measured costs. Optional GPU fixed-function
   drawing passes offline checks but qualifies zero checkpoint batches; do not
   lower the gate into its measured small-batch regressions. No new game timing
   is warranted without an offline candidate and a fresh causal hypothesis.
2. **Functional breadth and stability.** Full Crackhouse/campaign completion,
   mission transitions, broad combat/effect coverage, physical-controller and
   in-game held-keyboard behavior remain incomplete. The offline Windows input
   chain now passes 6,494 checks, including held input and reconnect/merge; real
   window messages/OHCI/title handling are separate gates. Earlier reload, hostage
   rescue, Slaughter and one scored kill have bounded evidence. The old rare
   post-death host TLS fault is unexplained; subsequent reloads passed. Preserve
   crash evidence on a fresh occurrence; do not replay a long route to seek it.
   Genuine SGDT/far-jump and unreached BINKDATA strict stops remain unreached.
3. **Audio breadth/startup.** GP/C/JIT and retained movie output comparisons pass,
   but the movement/fire smoke records one 42.8-ms startup starvation/underrun
   with no later starvation/refused blocks. Full gameplay audio fidelity is not
   established. Cold offline JIT calls take 54–60 ms during silence in both
   retained traces; the underrun run has no paired WAV, so exact causality and
   audibility remain open. Do not add latency or hide counters on this evidence.
   Original EP reset=0 at initial listener entry only; later relevance is unknown.
   See AUDIO_GP_RUNTIME.md.
4. **Memory capacity.** Observed contiguous-pool high-water is 64,300 of 65,408 KiB.
   Broader allocation lifetimes/physical overlap and later missions need evidence;
   do not silently expand or alias memory to hide exhaustion.
5. **Uncensor and release.** No restoration has behavioral proof. Table/PC leads
   are not verified Xbox changes. Keep retail behavior until narrow, reversible,
   hash-gated changes pass comparison. Campaign, asset import/packaging, licensing
   and native Linux/SteamOS testing remain release gates. No publication authorized.

## Closed approaches — require new evidence to reopen

- SDK wholesale migration: ABI/globals and recorded-command probes are preserved,
  but synthetic D3D12 submission is slower than the current path and full state,
  lifetime/completion equivalence is absent. No rewrite justified.
- GPU vertex readback round trips; upload rings/size classes/unbinding; GPU
  constant/immutable-geometry caches; HRTF SIMD; vblank polling optimization;
  decoder micro-optimization; cross-strip prepared matrices: no consistent game
  or complete-workload benefit. Keep successful correctness probes, not defaults.
- Same-draw texture reuse, image-copy readback shortcuts and widened protection
  exclusions found no current opportunity. Preserve exact alias/access semantics.
- Unused-constant masking: 176 raw-verified retained records, 83 full changes,
  zero unused-only changes. Replay stopped at its bound; no full-frame claim or
  further run. Historical vertex samples were too sparse to justify integration.

After synchronization attribution, assess fixed-function strip grouping from
recorded state only if it remains the strongest complete-workload opportunity.
Physical-device/window-focus tests remain separate gates. Do not repeat the captured checkpoint, retime closed variants,
or restart broad tool research. RELEASE_PLAN.md's bounded-evidence policy applies.
