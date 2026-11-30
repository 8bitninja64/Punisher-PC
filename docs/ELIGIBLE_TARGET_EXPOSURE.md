# Eligible-target exposure: current-frame occluder

The bounded test passes eligibility and settled aiming, but does not establish a
visible target. No shot is fired. RenderDoc identifies a foreground wood-slat
panel omitted from the previous single-draw sightline model. This is a diagnostic
coverage correction, not evidence of a native damage or rendering defect.

## Bounded live result

`eligible_upper_live_01` uses unchanged native SHA-256
b73a7619c050865eccc68c2d95484a418ce634e20548b01b1a6ae5ecec8a325e.
The target is type-zero CF00CE, query-rejection bit 0x1000 clear, health 20,
nonprotected; reference is foot plus 0.85 configured height, not a proven bone.
Two 100-ms calibration inputs and one 45-ms correction reach yaw -0.298712 and
pitch -0.363264 degrees. No movement input. The historical draw 548 mesh clears
all 81 perturbed rays, but scene00006 does not identify an actor at the reference.
Explicit exposure review rejects firing; no RT or collision tracer runs.
Observer exit1 records this deliberate rejection, not a native failure.

The native exits zero after 116.109 seconds under its 180-second ceiling, with
controlled 30-flip completion, no logged faults and unchanged immutable fixture.
Existing 95/95 CTests describe this unchanged executable; not rerun for analysis.
Slaughter's ordinary earned-charge activation/drain gate remains separately
passed (COMBAT_CHARGE_GATE.md). This run does not repeat or expand that gate.

## Current RenderDoc evidence

Capture SHA-256:
be68befdc6f206fec0b530ee609f929252c8ce433155cc874740dea18c83b005.
Replay completes with 264 draws. Offline GPU counters are not live frame time.
The current draw 548 contains 16452 indices/1686 nondegenerate triangles, versus
12426/1235 in the historical mesh. Even its current geometry does not intersect
the reference ray. Passing this one draw cannot establish whole-scene exposure.

Constants C96..99 reconstruct the live camera within 1.958e-6 world units. The
upper reference projects to (315.801,246.285), depth 0.993311309. Full-frame pixel
history covers (315,246) and reticle (320,240), with 49/50 records and 20/21 depth
failures. Event 4780 writes depth 0.987729967/0.987726152, in front of the reference.
Its depth writes are enabled. Its texture preview is a broken wood-slat panel;
shader alpha is 1 at both inspected pixels. Subsequent event 4816 and effect 6870
have depth writes disabled: their per-fragment history values must not be counted
as additional stored-depth writes.

Extracting event 4780 yields 30 indices, four nondegenerate triangles and world
position float4 vertices with w=1. The reference ray intersects x 20.858488 at
[20.858488,4.687776,-69.539617], fraction 0.557145 between camera and reference.
Independent pixel-center ray projection reproduces observed depth within
1.315e-7 at both pixels. These are alpha-textured cards; the entire quad is not
proven opaque or equivalent to guest collision geometry. No claim that the
selected actor is absent, broken, hostile, or hittable elsewhere follows.

The initial pixel-history pass accidentally remained scoped to matrix-inspection
event 548. It is retained as pixel_history_first_pass.json and superseded by the
full-frame pass after explicitly selecting the final capture event. Do not use
that partial history to infer missing draws.

## Reproduction and next gate

Private evidence: eligible_upper_live_01, eligible_upper_replay_01,
eligible_upper_draws_01, eligible_upper_mesh_01, eligible_occluder_mesh_01.
The final directory's analyze.py verifies camera, ray/depth and alpha/depth-write
checks from retained exports; it runs without the game or another replay.
Existing tools/renderdoc_visual_audit.py supplies selected pipeline states;
private extract.py uses the already reviewed GetBufferData world-mesh reader.

Do not repeat this upper-reference shot or lower visibility/eligibility gates.
Before another bounded input test, inspect current-frame coverage of all relevant
foreground draws and choose an exposed eligible reference or a justified movement
route. Alpha masks matter; a single wall draw is insufficient. Accept a positive
hit only with actual collision/damage evidence. Mission completion, sustained
combat, console fidelity, Linux/SteamOS and uncensor verification remain open.

## Full-frame depth and actual model coverage (next milestone)

Added tools/renderdoc_depth_probe.py, a read-only qrenderdoc script using the
reviewed resident C58/C59 viewport and C96..99 projection. Config supplies the
capture, matrix_event, depth_event, world reference points and optional control
pixels. It rejects invalid event order, nonfinite points, more than 256 points
and unreviewed constant-buffer allocation. The renderer allocates 192 vectors
(src/renderer/d3d11_renderer.cpp:778); a first overly strict 100-vector check
rejected that buffer and was corrected before integration. No renderer changed.

On the retained be68befd capture, 63 references across CF00CE/D100D0/D200D1
were sampled. Both control depths exactly match full pixel history. At event 5762,
61 references have closer stored depth. At final event 8120,62 do. The difference
is pixel (315,232): depth changes from 0.994425654 to 0.993277431. A bounded 50-event
timeline identifies draw 6386 as the writer. Thus selecting a late world draw was
still insufficient; final-frame sampling is required. A closer depth can also
be an actor surface in front of its interior reference, so these counts are NOT
a classification of 62 occluded actors or 62 invalid hit points.

Selected pipeline inspection confirms draw 6386 writes depth; 6408 does not.
Post-vertex extraction contains 348 triangle-list vertices. Unprojecting through
the verified frame transform gives world bounds:
[14.517531,4.550199,-69.900577] to [14.663579,4.762393,-69.698826].
They surround the observed CF00CE head region, not D100D0's position. Pixel 315,232
reconstructs near [14.621130,4.756936,-69.793759]. This provides a model-surface
candidate with much stronger support than an arbitrary configured-height point;
exact actor ownership is inferred from spatial agreement, not a captured guest
draw label.

The entire model part spans screen x308.731..321.630 and y232.132..245.702
(about 13x14 pixels); exposure through the slats is smaller. The existing 0.6-degree
aiming tolerance exceeds half that width in this fine-aim projection. Do not run
another unchanged upper-reference test. Next seek broader exposure with justified
ordinary movement, or explicitly validate a more precise controller before using
a small surface. Actual collision/damage acceptance remains required.

Evidence: private/test_evidence/exposure_depth_01 (63-point probes, final-frame
controls, 50-event timeline, verification.json) and exposed_model_draw_01
(pipeline, texture, post-vertex positions and bounds). No new game session,
state writes, gameplay acceptance, production change or performance claim.
