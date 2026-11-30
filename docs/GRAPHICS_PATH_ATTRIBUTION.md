# Current graphics path attribution

Reuses engine_profile_current_01 on native b73a7619. Each of417 graphics-worker
wall-stack samples belongs to exactly one category, using the ordered predicates
recorded in private/test_evidence/engine_path_partition_01/report.json. No game
launch, new sampler, runtime patch or performance comparison was performed.

| Calling path | Samples | Share |
|---|---:|---:|
|resident preparation and submission|96|23.02%|
|command parsing and dispatch|63|15.11%|
|fixed vertex transform and lighting|61|14.63%|
|ordinary backend handoff|59|14.15%|
|completion and readback|52|12.47%|
|outside selected graphics paths|39|9.35%|
|clipping and triangle conversion|24|5.76%|
|window presentation|15|3.60%|
|other batch processing|8|1.92%|

These are disjoint **wall-stack categories**, not CPU milliseconds, GPU duration
or Amdahl speedup estimates. The selected calling path owns nested driver work,
waits and callbacks. In particular, command parsing/dispatch is a residual
category: it includes state handling, clears and diagnostics. It is not63 samples
of parser arithmetic. Inline source lines and external runtime PCs must not be
interpreted as exact source-level memcpy attribution.

The profile's unchanged GPU evidence is2.658ms of draw intervals within a22.944ms
envelope for one298-draw frame. Those values cannot be added to these sample
shares or PFB wall scopes. Frame totals separately show3078.125ms graphics CPU
within3474.1655ms frame wall. The three measurements answer different questions.

## Engineering decision

Do not lead with clipping arithmetic or direct window presentation: their entire
observed paths account for24 and15 samples respectively, and already include
other work. Existing source also already reuses repeated transformed indices
inside eligible batches (nv2a_pb_exec.c:raster_batch_program). Adding another
per-triangle cache or downstream indexing pass is not justified.

The larger paths span resident preparation/submission, fixed transforms/lighting,
ordinary backend handoff and real completion. Rejected scalar decoder, lighting,
raw-input ownership, buffer-policy and downstream indexing experiments must stay
closed. Further architectural work needs to eliminate an existing preparation or
ownership stage, with complete costs and guest visibility preserved, rather than
add another cache based on apparent byte savings. No new production candidate is
established by this audit; it rules out the proposed clipping-first direction.
