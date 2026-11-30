# Read-only aim geometry

Original read-only Ghidra traces identify why camera orientation alone is not an
exact weapon-ray oracle. No live test or production change occurred in this step.

`0015F340` chooses origin from held-weapon/player conditions. Player camera mode
zero can use camera position directly; other branches use actor/bone geometry.
It calls `0015EBE0` for orientation. That routine can copy the camera basis for
mode zero, or use camera-forward collision queries, actor intersections, original
aim-assist predicates and weapon orientation before producing its final basis.
The stored weapon vector at +0x64 is not universally camera forward; some branches
negate it. Do not equate an actor in front of the camera with a proven weapon hit.

`00031200` is the original actor-ray intersection routine. Its fallback uses
actor position +0x18 and descriptor `[actor+0x25C]+0x2A4` as height, centering the
volume half that height above actor Y. Other branches use skeleton/model collision
volumes. The fallback center is a measured aiming reference, not proof the actual
animated mesh intersects a ray or that intervening geometry is clear.

## Implemented reader and evidence

Private `aim_geometry_01/geometry_observer.py` resolves the player source actor
through the full handle, verifies its player link, reads camera position/basis,
mode/flags and three explicitly selected non-protected actor candidates. It reads
positions and configured heights, computes the fallback centers and projects
camera-space yaw/pitch error. It validates finite geometry, orthonormal camera
axes, pointers and identity stability. Sampling is asynchronous, not frame atomic.
It never invokes guest functions or writes gameplay memory.

Historical retained dump `effect_header_write_03/write_watch.dmp`:

| Handle | Configured height | Camera-space yaw | Camera-space pitch |
| --- | ---: | ---: | ---: |
| 00CF00CE | 1.8 | -2.069 degrees | -3.759 degrees |
| 00D100D0 | 1.8 | -2.604 degrees | -3.416 degrees |
| 00D200D1 | 1.8 | -3.577 degrees | -4.066 degrees |

This dump has camera mode 1, camera position (29.611576, 4.899779, -69.25),
forward approximately (-1,0,0), right approximately (0,0,1), and player actor
position (28,3.01,-69.5). Negative yaw/pitch means left/below in this measured
camera frame. These are historical measurements, not a current targeting state,
not an exact reconstruction of the latest shot, and not a controller-duration
prescription. The latest live non-object impact remains separately evidenced in
SHOT_PATH_TRACE.md.

Reproduction:

```powershell
python private/test_evidence/aim_geometry_01/verify_geometry.py
```

Passes historical three-candidate geometry, five independently specified analytic
angles, behind-camera classification, nonfinite/degenerate basis rejection and
changed-camera rejection. Original exports, scripts and verification JSON remain
under the private evidence directory. No native oracle for the complete skeletal
intersection or auto-aim algorithm is claimed.

## Bounded next control

Use live measurements, not the historical angles, to calibrate ordinary stick
input. Existing usb_gamepad.c documents `rleft:100:40` as a 100-ms, 40%-magnitude
pulse; this specifies input only, not resulting degrees. Measure before/after
camera orientation for one horizontal and one vertical pulse. Reject unchanged,
inconsistent or unreviewed camera state instead of assuming a sensitivity/sign.
At most four subsequent corrections may aim at one non-protected candidate's
measured fallback center. Fire once only after live angular error is within the
chosen small tolerance; otherwise stop and retain the calibration failure.

Keep the validated bounded collision/damage tracer and original firing/health/
reward readers. The acceptance event is an actual actor collision and its observed
damage result; angular alignment or reticle selection alone is not a hit. Stop
rather than adding arbitrary retries. Use RenderDoc if live geometric state and
visible models conflict; it cannot establish guest collision correctness by itself.

## Live calibration and normalization (2026-11-18)

Live aim calibration rejected the first 100-ms 40% horizontal pulse: measured
rotation -0.01154985 degrees, below the predeclared 0.05-degree minimum. No vertical
pulse, corrections, shot or tracer attachment. aim_live_01 ended cleanly in
94.015 s / 160 s ceiling, exit 0, no faults, fixture unchanged. Original stick
normalization traced with Ghidra; unchanged generated helper passes 80 offline
value/ABI cases. 40% raw becomes 0.166605622 after the 30% deadzone; full input
becomes 1.0. Downstream camera response remains unresolved. No production bug or
speedup claimed. Next one bounded full-magnitude calibration with unchanged
rejection/alignment gates. See AIM_GEOMETRY_TRACE.md.

The current executable remains b73a7619. Actual PAD log records resume at 84141 ms,
fine aim at 84828 ms, and rleft:100:40 at 85516 ms. Camera mode stayed 1, fine-aim
flags 0x2500. Rotation was -0.0115498499 degrees yaw, zero pitch. Observer exit
with Unusable calibration is separate from the clean native exit. Candidate
CF00CE was non-protected, health 20, yaw approximately -2.175 / pitch -3.813 degrees
before the pulse. This is not established alignment or a hit.

Read-only Ghidra traces controller poll 001895D0 and normalizer 001890A0. Port-zero
right-stick signed values are at D459E2/E4. Constants: +1/32768, -1/32768, deadzone
0.30000001192092896, rescale 1.6666667461395264, clamp [-1,1]. Runtime script
percentage uses integer 32767*percent/100; 40% gives 13106. This explains part of
the weak response, not its complete camera behavior or whether guest polling
sampled the pulse. The exported 00121B80 analysis label does not prove it is the
active aim consumer.

Private aim_geometry_01/normalize_probe extracts the unchanged generated function
and records source/header hashes in provenance.json. All 80 cases pass: both
sticks/axes, raw mode, disconnected port, signed endpoints, deadzone boundaries,
stack, preserved registers and FP state. Initial harness compilation omitted
RECOMP_GENERATED_CODE; restoring the original compilation-unit definition fixed
it without changing the function body. No production build change. Prior 95/95
CTests apply to the unchanged native; not rerun for private analysis.

Reproduction:

```powershell
cmake -S private/test_evidence/aim_geometry_01/normalize_probe -B build/stick_normalize_probe -A x64
cmake --build build/stick_normalize_probe --config Release
& build/stick_normalize_probe/Release/stick_normalize.exe
```

Evidence: aim_live_01 geometry.json, aim_result.json, report.json, native input log
and frames; aim_geometry_01 input_ghidra, normalize_ghidra, normalization_constants.json,
normalize_probe/result.txt. These checks do not establish original-console or
complete camera-response equivalence.

Next control: one full-magnitude horizontal pulse bounded to 100 ms, read stable
camera identity/basis and rotation before deciding on vertical calibration. Keep
absolute rotation (0.05,15) degrees and <=0.6-degree alignment on both axes before
firing. A second failed calibration should trigger actual guest-input and camera
consumer sampling, not blind shots. RenderDoc helps if geometry contradicts visible
models; it cannot establish guest input or collision correctness. Existing earned
Slaughter activation/effect evidence remains valid; no new effect pass is claimed.

## Full-input calibration: intervening world hit (2026-11-18)

One bounded follow-up, aim_full_live_01, used the unchanged executable b73a7619.
Only input magnitude changed to 100%; the 0.05..15-degree calibration and <=0.6
alignment gates remained. Original full-input normalization is already verified.
Yaw gain was -0.0148047144 degrees/ms, pitch -0.00527001206 degrees/ms for the
100-ms pulses. These are local finite-pulse estimates, not universal sensitivity:
residual yaw changed during the later pitch pulse, so camera response has temporal
coupling. One 250-ms downward correction achieved yaw -0.306275 and pitch -0.577493
degrees to CF00CE. Pre-fire recheck remained within both gates. One RT200 fired.

The external 15-second trace records one impact-route entry 00162830, guest return
00162D47, collision handle FFFFFFFF, world record 035C0EBE, position
(21.0,4.3877983,-69.4923401). No F0BE0 damage entry; zero debugger repairs; normal
timeout detach. 40 samples show firing count 0 -> 1 and no health/reward change;
HUD 2276, pending zero, charge 1.5374999. Retained frames show ammo 8 -> 7.
Native session exited cleanly at 110.625 seconds under its 160-second ceiling,
no faults, fixture unchanged. No actor-hit acceptance or speedup is claimed.

Pre-fire camera was (28.776045,4.907699,-69.223358); chosen fallback center
(14.556316,3.91,-69.791542). Impact distance is 7.798 units versus center distance
14.266. Impact lies at fraction 0.546607 of the camera-to-center segment and only
0.048881 units from that segment. Other candidate centers also lie beyond the
world impact. These are geometric comparisons, not the exact muzzle trajectory.
scene00005.bmp shows the paused post-shot crosshair on a wall between openings;
scene00004.bmp is the earlier broader view. Combined evidence supports intervening
world occlusion. Exact mesh/triangle identity is not established.

This falsifies the test assumption that nearest angular center is sufficient to
select a hittable actor. Do not keep firing at this center or reinterpret a world
hit as failed actor damage. Next establish an exposed actor/line of sight, using
read-only original target/collision evidence and visible geometry, then retain the
same actual collision/damage acceptance. Camera alignment alone remains insufficient.
RenderDoc is useful for a model/geometry contradiction; this run has none, so no
additional capture or replay was launched merely to repeat an established image.

Private reproduction/evidence:
- aim_geometry_01/run_aim_full.py, full_live_contract.json (driver hash and bounds).
- aim_full_live_01/geometry.json, aim_result.json, trace_identity.json, calls.jsonl,
  shot_samples.jsonl, report.json, summary.json, occlusion_geometry.json, frames.
- python private/test_evidence/aim_geometry_01/analyze_full_collision.py
Trace SHA-256: e0c8b7827d0bf75c1a6f3119a2e4c83b92477e6d5a554575489d872ecc536aa2.
No production source, executable, saves or unfinished work changed.

## Broader inventory and failed fixed-gain exposure check (2026-11-18)

Historical read-only inventory covers 51 type-zero actors, 36 non-protected,
alive, in front and excluding the player. This is not a hostility or visibility
classifier. The original fixed list CF00CE/D100D0/D200D1 omitted D300D2 at
(8.94618,3.25,-71.58519), historical yaw -6.447 / pitch -2.065 degrees. Its more
leftward position justified inspection, not a claim of clear line of sight.
Earlier earned-charge inputs do not establish this actor's identity.

exposure_live_01 used unchanged b73a7619, ordinary input, expanded read-only
geometry, and a predeclared visible-exposure decision before any shot. Original
reticle predicate 00106530 and continuation 00106390 were reviewed again: their
flag is still not a selected-actor hit oracle. RenderDoc DLL 1.47 was loaded for
optional visual investigation. No capture was requested or made.

Two 100-ms full-stick calibrations passed. Four 250-ms corrections then failed
the existing <=0.6-degree alignment tolerance. Final D300D2 errors were +0.71852
yaw/+0.96433 pitch; target position remained constant throughout the samples.
The driver stopped without RT, tracer attachment or exposure-ready handoff.
scene00005.bmp does not establish D300D2 exposure; the visible hands-up figure
must not be casually treated as the intended target. Native controlled exit in
98.407 s under 180-s ceiling, zero faults and unchanged immutable fixture.

Measured finite-pulse response:

| Input | Camera rotation | Effective magnitude deg/ms | Ratio to axis calibration |
| --- | ---: | ---: | ---: |
| left 100 ms | -1.043636 yaw | 0.0104364 | 1 |
| down 100 ms | -0.395578 pitch | 0.00395578 | 1 |
| left 250 ms | -5.867967 yaw | 0.0234719 | 2.249 |
| down 250 ms | -2.783997 pitch | 0.0111360 | 2.815 |
| up 250 ms | +2.600683 pitch | 0.0104027 | 2.630 |
| down 250 ms | -2.239036 pitch | 0.00895614 | 2.264 |

Yaw also changed -0.376164 degrees during the first pitch pulse and -0.440777
during a subsequent pitch correction. Thus fixed 400-ms release waits and constant
calibration extrapolation are not justified. These asynchronous observations do
not distinguish original acceleration/smoothing, guest input sampling, frame
cadence or aim assist, and do not prove a runtime translation defect.

Private exposed_target_01/analyze_response.py reproduces the response report.
motion_gate.py supplies offline-only diagnostic guards: three ordered samples
spanning >=0.2 s, unchanged camera identity/mode/flags/source, <=0.02-degree total
rotation; conservative proposals use the largest observed response, half-error
correction and at most the 100-ms calibrated duration. verify_motion_gate.py
rejects retained residual motion, insufficient duration, changed identity and
invalid response evidence. It tests proposals, not future game convergence.
For the retained pitch overshoots it proposes 59,53,43 ms instead of repeated
250 ms. No further game run was performed to validate these proposals.

Next integrate settled observations into the private diagnostic driver while
keeping a finite correction/time budget and the visible-exposure gate. Establish
an actually exposed actor before a traced positive-hit test. Do not repeat this
fixed-gain sequence, weaken tolerance or alter production camera/collision rules.
Private evidence: exposed_target_01 historical_inventory.json, inventory_summary.json,
motion_gate_verification.json; exposure_live_01 geometry.json, aim_result.json,
response_analysis.json, report.json, frames and preservation.json; driver and
predeclared contract in aim_geometry_01/run_exposure.py and exposure_contract.json.

## Settled feedback and RenderDoc wall evidence (2026-11-18)

Private exposed_target_01/settled_control.py and aim_geometry_01/run_settled_exposure.py
replace fixed-gain extrapolation in the diagnostic only. After each pulse, require
>=3 observations spanning >=0.25 s with <=0.02-degree rotation and <=0.005 position
change, stable camera identity/mode/flags/source, and a two-second settling deadline.
Controller updates observed response, rejects wrong-direction/zero motion, uses
half-error corrections and limits each correction to 30..100 ms. Predeclared new
budget is eight pulses/800 ms total; prior budget was four pulses/1000 ms total.
Alignment <=0.6 degrees, protected-actor exclusion, explicit exposure review and
fresh pre-fire check remain. No production code or guest data writes.

Six offline tests pass: continued-motion tail, translation, changed mode/invalid
basis, direction/feedback/budgets, aligned/invalid observations and retained-data
response adaptation. Reproduce with:
python private/test_evidence/exposed_target_01/test_settled_control.py

settled_exposure_live_01 reaches D300D2 alignment in five corrections (left100,
left91,left49,down100,down51), total 391 ms. Final error -0.258704 yaw/-0.152198
pitch; eight settled windows, 48 read-only samples. This is a measured diagnostic
improvement over exposure_live_01's failed four 250-ms corrections, not an FPS or
universal controller-convergence claim. The visible exposure gate rejects the shot:
scene00011.bmp shows wall near the reticle. Observer raises the expected rejection;
native exits cleanly in 135.890 s / 180 s ceiling, no faults, fixture unchanged.
No firing input or collision tracer runs. Original saves/unfinished work preserved.

One RenderDoc 1.47 capture completed (60,055,951 bytes), SHA-256
0994ff43c64c4e2bb46fc85890127f447f14bf37d9eaf16d063f3f223f2b352d.
Existing tools/renderdoc_replay.py successfully replays D3D11 and exports the
640x480 B8G8R8A8 target ResourceId::46. Replay counters are not host frame times.
Private pixel_history.py uses the installed API's documented PixelHistory call
for (320,240),(320,246),(316,244), with no resource replacements. Full histories
and compact report retained in settled_exposure_replay_01; the offline replay
completed normally. These records include per-fragment diagnostic results and
must not be summed or treated as independent frame durations.

Draw 548 writes center depth 0.9875316024 after depth reset. Five selected draws
were inspected using tools/renderdoc_visual_audit.py (548,658,4962,6874,7680).
Draw 548 has depthEnable=true, depthWrites=true, stencil disabled, opaque blend.
Its target_event_548.png visibly renders the wall and its openings before the
later scene/UI draws. Pixel histories report subsequent depth-test failures,
including event 658; later overlays/blended geometry also contribute, so 548 is
not called the last color writer. Pipeline audit shows 6874 has depth writes off;
per-fragment history values must be interpreted with that actual pipeline state.
Final replay image matches the paused wall view qualitatively. This is not a
pixel-exact original-Xbox comparison or a mapping from GPU draw IDs to guest actors.

The useful conclusion is real visible occlusion at the current aligned view.
Next use the retained wall geometry and read-only actor/player positions to choose
an exposed sightline or bounded repositioning; do not keep aiming/shooting through
this wall, weaken depth tests or assume absent damage is a runtime defect.
Evidence: settled_exposure_live_01 controller_summary.json, exposure_decision.json,
report.json and preservation.json; settled_exposure_replay_01 compact_report.json,
pixel_history.json and history_final.png; settled_exposure_draws_01 audit.json,
shader assemblies and target_event_548.png. Native remains b73a7619; prior 95/95
CTests apply unchanged. No mission, sustained-performance or release pass claimed.

## Measured opening candidate from retained GPU geometry (2026-11-18)

Reused the same 0994ff43 RDC; no new game run. Private wall_mesh_01/extract.py
reads only event 548's indexed input vertices and vertex constants through official
RenderDoc replay. Topology is TriangleList; 12426 indices, 2299 referenced vertices,
1235 nondegenerate triangles and 2907 degenerate connector triangles. Index/vertex
offsets and base vertex are zero in this draw. Attribute-0 contains world-space
float4 positions (w=1); 48-byte stride. Raw proprietary geometry stays private.
The shader computes projection using c96..99 and viewport scale/bias c58..59;
resident_geometry.hlsl:22 maps that screen output to D3D clip coordinates.

The capture's reconstructed camera is (28.7555913,4.88763818,-69.1598387), within
0.00000303 units of the read-only exposure-ready camera. D300D2 fallback center
(8.9461832,4.15,-71.5851898) projects to approximately (316.436,242.942). Its ray
hits this mesh at (21,4.598845,-70.109387), segment fraction 0.3915105, input
triangle 1816. This is an input-mesh triangle index, NOT RenderDoc's post-GS
pixel-history primitive ID or a guest collision identifier.

Independent scalar ray/triangle checks agree with vectorized nearest-hit results.
Analytic controls cover center crossing, reversed winding, parallel ray, outside
triangle and endpoint-before-plane. Pixel-center rays for (320,240),(320,246),
(316,244) predict draw-548 depth within 1.37e-7..1.62e-7 of retained RenderDoc
history. No claim of exact float execution or whole-scene collision equivalence.

A 0.1-unit grid over camera Z offsets [-6,+6] finds the nearest clear ray through
this draw at -0.7 Z. Prefer -1.0 Z for margin: 81 sampled +/-0.1 camera/target-axis
perturbations remain clear. Positive +1.0 Z has 5/81 blocked samples; -1.2 and
+1.2 have 0/81. This is sampled robustness, not continuous clearance proof.
Other draw calls, dynamic objects, skeletal target volumes and original guest
collision geometry are not included. The target's visibility is still unproven.

Reproduce:
python private/test_evidence/wall_mesh_01/analyze.py
python private/test_evidence/wall_mesh_01/verify.py
Replay extraction uses qrenderdoc --python with wall_mesh_01/config.json as
PUNISHER_REPLAY_CONFIG. Provenance hashes, exact mesh and constants, search,
verification and compact next_control.json are retained privately.

Next bounded control: ordinary lleft input (usb_gamepad.c:343 maps this separately
from D-pad left), initially 50 ms, measure source/camera displacement and stop on
wrong direction/no measurable motion. Up to eight such pulses, <=400 ms movement
hold and <=1.5 world-unit source displacement; candidate camera shift approximately
-1.0 Z. Actual measured camera/target positions must be rechecked against the mesh
and then visible exposure reviewed. Reuse settled aiming only after position is
established; at most one traced shot if all exposure/alignment gates pass. No
movement run or shot was performed in this offline milestone.

## Bounded left-strafe measurement (2026-11-18)

strafe_exposure_live_01 executes eight ordinary lleft:50:100 pulses after fine aim,
with read-only settled camera/source/target measurements and retained wall queries.
Each pulse moves world Z negatively by 0.082397..0.099083 units; X/Y remain
unchanged. Total source and camera displacement is -0.71136475 Z. The center ray
first clears the retained draw at movement_6 (seventh pulse, -0.628502 Z).
The eighth pulse remains center-clear, but the fixed -0.9 offset objective is not
met within the original eight-pulse/400-ms ceiling, so the driver stops as specified.
No aiming calibration, shot, tracer attachment or exposure-ready handoff occurred.
Native exits cleanly at 100.078 s, no faults, immutable fixture unchanged.
RenderDoc was available but no new capture was requested. Original b73a7619 remains.

Rechecking the same 81 +/-0.1-axis camera/target perturbations at each measured
pose gives blocked counts 81,81,81,81,79,64,8,1. Thus accepting the final center
ray alone would drop a real sampled margin dependency. Hypothetical additional
Z offsets -0.08,-0.16,-0.24 from the final pose each clear all 81 samples offline;
these are predictions, not additional movement. Other meshes and guest collision
remain outside this one-draw clearance check.

The original per-pulse movement rate was unknown when the 400-ms ceiling was set.
Measured response now supports a new predeclared ceiling of twelve 50-ms pulses
(600 ms), retaining the 1.5-unit displacement stop, wrong-direction/no-motion
rejection and target offset. run_strafe_measured.py adds all-81-clear checks before
and after settled aiming, with visible exposure and fresh alignment still required
before at most one traced shot. It is prepared and syntax-checked but not run.
This is not extension of the completed eight-pulse test or acceptance of a miss.

Private mesh_query.py exposes the verified ray operation and margin sampling;
mesh_query_strafe_01.py preserves the exact earlier helper. Margin checks reproduce
all eight recorded pose counts. Original independent ray/depth verification remains
in wall_mesh_01/verification.json. Evidence: strafe_exposure_live_01 geometry.json,
aim_result.json, report.json, clearance_analysis.json, clearance_gate_verification.json,
frames and preservation.json. Drivers/contracts remain in aim_geometry_01.
No production change or FPS/gameplay-completion claim; prior 95/95 CTests apply
to the unchanged executable and were not rerun for private diagnostic work.
