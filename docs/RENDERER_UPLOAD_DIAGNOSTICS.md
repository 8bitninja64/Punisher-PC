# Renderer upload diagnosis — 2026-11-17

After `ec87311`, split the renderer's flush wall time into target/state/constants,
bindings, geometry transport, cache/trace, Draw, queries and bounds. Then split
transport into Map/copy/Unmap for ordinary vertices, resident inputs and indices.
These timers run only with RECOMP_GPU_PROFILE; they include driver overhead and
waiting. They do not measure exclusive GPU execution time.

Both bounded diagnostics completed 180 intervals, exit 0, unchanged fixture and
no strict faults. Fresh `scene00019.bmp` was viewed in both runs: expected paused
Crackhouse, score 2276/ammo 008. `flush_phases_profile_01` measures 19.987 fps;
`geometry_phases_profile_01` measures 19.562 fps. These instrumented runs are not
quiet performance comparisons. Their private phase/upload summaries preserve the
last reporting window separately from the 180-interval benchmark interval.

The first profile attributes 14.428 ms/frame to geometry transport, versus
0.402 state, 0.186 constants and 0.182 binding. The second gives this final
97-presentation window:

| Input class | Calls | Bytes | Map ms | Copy ms | Unmap ms |
|---|---:|---:|---:|---:|---:|
| Ordinary vertices | 10,526 | 725,881,344 | 1151.784 | 28.410 | 6.210 |
| Resident inputs | 19,892 | 1,943,469,312 | 235.790 | 73.581 | 3.395 |
| Indices | 19,892 | 157,460,736 | 4.899 | 10.682 | 1.488 |

Ordinary-buffer Map alone is ~11.87 ms/frame, despite carrying fewer bytes than
resident inputs. This explains why resident-geometry cache work had a limited
ceiling. Final-frame readback Map+transfer remains about 0.54 ms/frame. Do not
rewrite texture checking, constant/state binding or presentation based on this
profile; their measured costs are much smaller.

## Bounded offline experiments

No game was launched for these comparisons. All use the same executable per
pair, both run orders and exact equality of all 16,384 output pixel bytes.

| Probe | Forward reference -> candidate ms | Reverse reference -> candidate ms | Decision |
|---|---|---|---|
| `resident_ring_probe_01` | 14.0889 ->12.5114 | 14.20155 ->15.1383 | Inconsistent; ring stays disabled |
| `unbound_upload_probe_01` | 3.64675 ->3.7687 | 3.75435 ->5.12415 | No benefit; binding-order experiment stays disabled |
| `sized_uploads_probe_01` | 3.4061 ->4.11435 | 3.5553 ->4.05535 | Slower in both orders; size experiment stays disabled |

The ring probe is a distinct resident-input workload, justified by the new timing
evidence; the older pretransformed result was not rerun. The ordinary-streaming
workload has 128 draws of 552 vertices (~70 KiB per upload), 32 real completion
boundaries and an exact 64-KiB texture. `--compare upload-order` tests unbinding
before Map and binding before Draw. `--compare upload-size` keeps that binding
order on both sides and tests power-of-two buffers instead of always mapping the
8-MiB ordinary buffer. Optional buffers range from 32 to 65,536 vertices and have
independent append cursors, retaining DISCARD on wrap. No borrowed input survives
the callback. Combined ring/packed/ordinary ownership tests pass.

All options remain off: PUNISHER_VERTEX_UPLOAD_RING, PUNISHER_UNBOUND_UPLOAD and
PUNISHER_SIZED_UPLOADS. The full native suite passes 42/42 in 88.44 s
(`upload_diagnostics_full_tests.log`). No further game timing of these variants is
justified by their current offline evidence.

Next: capture actual D3D11 GPU commands/resources with RenderDoc and inspect GPU
durations offline. The simplified upload workloads do not reproduce the costly
real-game Map behavior, so stop guessing at binding/allocation changes. A GPU
capture measures GPU work; it does not reproduce all host CPU or guest timing.

Portable RenderDoc 1.47 was fetched from the release's official linked build
page, without installing a service or changing Vulkan registration:
[release](https://github.com/baldurk/renderdoc/releases/tag/v1.47),
[portable package](https://renderdoc.org/stable/1.47/RenderDoc_1.47_64.zip).
Archive SHA-256: `b51712e58d40066b34ca30c7869d15f72e4b5c001b2d92232f6783a636d5a3c1`.
Location: `D:/Game_Projects/Recomps/_Tools/RenderDoc_1.47_64/RenderDoc_1.47_64`.
This records local provenance, not a separately verified publisher signature.
Capture integration and replay were not yet implemented at checkpoint 2e4789e.

## Bounded RenderDoc capture integration

Added explicit `PUNISHER_RENDERDOC_DLL`, `PUNISHER_RENDERDOC_OUTPUT` and
`PUNISHER_RENDERDOC_TRIGGER` diagnostics. The normal executable does not load or
require RenderDoc. Manual capture uses the actual D3D11 device between two guest
flip callbacks, including existing completion/readback ordering; no swap chain,
synthetic presentation or skipped synchronization is introduced. Hotkeys/overlay
are disabled. An interrupted capture is discarded, not presented as complete.

The unchanged MIT API header is vendored with provenance. The native module stays
loaded through process exit because hooked entry points/device objects may still
refer to it. Capture errors fail the diagnostic run explicitly.

`renderdoc_offline_01` compares uncaptured/captured synthetic clear and triangle:
all 16,384 bytes match; one 119,547-byte RDC is produced. `renderdoc_offline_replay_01`
replays that file through official qrenderdoc 1.47 embedded Python. Both GPU draws,
copy and actual counters are present; all replayed target bytes match the original
reference hash `305ae6cb38d1c88c62ce4c95522500fe22ebeb26367547d0c228f396ba3f9389`.
Initial replay exposed changed Descriptor fields and unsuitable `_exit` handling;
the final script uses the inspected `resource` field and qrenderdoc's supported
SystemExit path. It closes the controller/file before exiting and checks reports
for errors rather than trusting the GUI process exit code.

Full native build and 42/42 regressions pass in 88.45 s with capture disabled;
checkpoint Python controls pass 4/4. `renderdoc_full_build.log` and
`renderdoc_full_tests.log` retain results. The bounded game capture below completes
that gate.
Replay GPU counters measure captured GPU work, not original CPU Map wall time,
whole-game FPS or unpaused gameplay fidelity.

## Actual frame replay and combiner shortcut

`renderdoc_checkpoint_01` captures one completed flip interval after the saved
Crackhouse fixture loads: exit 0, 30 measured intervals, unchanged fixture and no
strict faults. Fresh scene00008 was visually checked. Diagnostic 20.1159 fps is
not a quiet performance comparison. Its 78,882,952-byte RDC has SHA-256
`87f30b188b36f981de625f8d7bb2d4b435b27f4a2cca41490d55264a0d9abc6f`.

`renderdoc_checkpoint_replay_02` replays 311 draws (108 ordinary, 203 indexed),
9,853,610 pixel-shader invocations and 19.247104 ms of GPU event durations. Final
640x480 replay RGB matches scene00008 exactly. Capture-side Map metadata totals
15,807 us across 1,231 calls, but is distinct from GPU durations and host timing.
The first replay timed out because selecting every draw repeatedly replayed large
prefixes; it is closed. Counters still cover every action; expensive binding and
constant inspection now covers only eight slowest draws plus the last draw.

Slow ordinary draws at events 8548/8482 cost 2.856/2.196 ms with the same shader.
Captured constants show four combiner stages, with stages 1-3 exactly copying R0.
The existing fast path accepts only one stage, so these equivalent programs enter
the general register interpreter. All selected slow draws use these identity tails.

The HLSL shortcut now accepts 1-8 stages only when every active trailing stage
matches all four identity words, the first stage matches an existing supported
simple pattern, and both final words match. That first stage produces a clamped
nonnegative result, so repeated copy/clamp stages cannot change it. Every other
program retains the interpreter. `PUNISHER_DISABLE_IDENTITY_TAIL=1` recompiles the
original path in the same native executable for controlled measurements.

Offline shader substitution into the unchanged capture gives:

| Replay | GPU event duration sum | Final target |
|---|---:|---|
| Original capture, constants inspected | 19.647552 ms | Exact |
| Original HLSL recompiled by replacement API | 20.022272 ms | Exact |
| Identity-tail shortcut via same replacement API | 4.664320 ms | Exact |

Both substituted versions match all 1,228,800 target bytes, SHA-256
`5229429cb862bfdbdd0b6038c71767e7769e702c7b8286e2893eafa5be73c81c`.
This is a 76.7% reduction relative to the recompiled reference, not a game-FPS
claim. Evidence: `renderdoc_shader_state_01`, `renderdoc_identity_reference_01`,
`renderdoc_identity_tail_01`. The native scalar-reference fixture checks five
simple programs, lengths 1-8, out-of-range color inputs, flag variations and every
single-bit mutation of each of four words in all three active tails: 1,960 cases.

Reproduce from the existing private RDC without launching the game:

```powershell
python scripts/replay_d3d11_capture.py --qrenderdoc "D:/Game_Projects/Recomps/_Tools/RenderDoc_1.47_64/RenderDoc_1.47_64/qrenderdoc.exe" --capture private/test_evidence/renderdoc_checkpoint_01/frame_capture.rdc --name NEW_REPLAY --replace-pixel-shader src/renderer/nv2a.hlsl --compare-pixels private/test_evidence/renderdoc_checkpoint_replay_02/replay.pixels
```

Full native regressions pass 42/42 in 92.21 s; the disabled-shortcut scalar fixture
also passes all 1,960 cases. Quiet same-executable/source checkpoint comparison:

| 180 completed intervals | Reference, shortcut disabled | Candidate, enabled |
|---|---:|---:|
| Mean ms | 47.425588 | 33.709836 |
| Median ms | 47.432150 | 33.285050 |
| p95 ms | 49.908935 | 37.863835 |
| FPS | 21.085664 | 29.664933 |
| GPU-worker CPU ms | 6515.625 | 5656.250 |
| Game-thread CPU ms | 3546.875 | 3468.750 |
| Readback bytes | 221,184,000 | 221,184,000 |

Native throughput improves **40.6877%**. Both runs exit 0 without strict faults,
preserve the fixture, and fresh scene00011 images show the expected paused
Crackhouse score 2276/ammo 008. No native image byte equality is assumed because
simulation runs before pause; offline replay supplies the exact-output check.
Evidence: `identity_tail_reference_01`, `identity_tail_candidate_01`, and
`identity_tail_pair_summary.json`. Executable SHA-256:
`5c886334cb8ec7d5e4995764d1ec8c68f916c4a7fdb97dc3163ff6bddaec8e25`.
The shortcut stays enabled by default. This paused result does not establish
stable 30-fps gameplay.

## Unpaused follow-up and capture correction

`identity_tail_unpaused_01` is rejected as unpaused evidence: the selected image
still shows the pause menu. A later malformed sky/black image is a periodic
report dump, which can read a partially drawn surface; it is not sufficient
evidence of a completed-frame rendering failure. Source inspection found that
`s_flip_dumping` tracks the currently active trigger, so legacy report/early-draw
captures were still written when the trigger was absent, despite flip mode being
configured. A new recorded runtime patch suppresses those legacy dumps whenever
`RECOMP_FB_DUMP_FLIPS` is configured. Its synthetic test checks no capture before
the trigger, exact pixels from an active flip, no capture after removal, and
continued legacy report capture when flip mode is unset. Targeted tests 4/4;
full native 43/43 in 91.63 s. The 35-patch stack reproduces. Final replay script
verification (`renderdoc_final_replay_01`) again matches every synthetic output
byte with HLSL substitution; no additional game launch was used for that check.

`identity_tail_unpaused_02` uses the displayed B/Back to Game action at 92 seconds,
captures at 105 seconds, then measures after 110 seconds. Fresh scene00013 was
viewed: expected unpaused Crackhouse, score 2276/ammo 008, no menu overlay. All
300 intervals complete, exit 0, no strict faults, unchanged fixture. Mean
34.318776 ms / **29.138568 fps**, median 33.6802 ms, p95 39.159575 ms. This is
an idle unpaused window, not combat/audio/mission acceptance or proof of steady
30-fps delivery. GPU-worker CPU totals 9343.75 ms (~31.15 ms per interval), which
justifies a fresh bounded profile of remaining host cost after the shader gain.

`identity_tail_unpaused_profile_01` completes 300 diagnostic intervals with exit 0,
unchanged fixture and no faults; fresh scene00003 confirms the unpaused scene.
Only four screenshots exist now (during the requested flip interval), with no
periodic startup/partial-target dumps. Its 27.87 fps includes fast CPU sampling
and detailed timing and is not comparable to quiet runs.

Final renderer report covers 140 presentations: ordinary Map 269.141 ms (~1.92
per frame), resident Map 182.798 ms (~1.31), all geometry transport 637.762 ms
(~4.56), whole flush 794.844 ms (~5.68). The nearby executor report records
728,283 batches / 3220.117 ms and fixed transforms 696.260 ms. This implies roughly
5,200 batches / 23 ms batch processing and 5 ms fixed transforms per frame, but
the report windows are not strictly coextensive and the scopes are nested.
The measured interval includes 53 GPU-thread stack samples, spread over command
decode, vertex fetch/transform, host submission and vblank timing. A single sample
lands in an environment lookup inside try_program_backend; this alone does not
justify claiming it dominates. Evidence and limits are in the run's analysis.json.

The shader change substantially reduces actual Map backpressure. Next isolate
executor/batch CPU work with offline transport fixtures; do not restart failed
buffer-ring, buffer-size or geometry-cache experiments without new evidence.

## Startup-option lookup cost in CPU transport

`test_vertex_cache --transport-bench` measures three rounds of 50,000 fixed and
programmable submissions through the real executor and a validating CPU sink.
It checks every handoff's program, constants, index expansion, attributes and
configuration; checks fixed output positions/counts and records a digest. There
is no host graphics driver, game or GPU cost in these numbers.

The programmable path reads PUNISHER_VERTEX_CAPTURE and RECOMP_CLIP_NEAR_Z for
each batch. These are process-start options; the scalar clip path already caches
its option. Recorded patch 36 reads both once, keeping the scalar capture fallback
and independent live trigger-file behavior. Forward reference/candidate program
medians are 248.5866/25.1932 ms; reverse medians 254.5277/25.8392 ms. Reductions
89.87%/89.85%, with fixed medians ~38-39 ms and digest `6B6C2C86F2DFC0EC` unchanged.
The same original fixture source was used on both sides. The reference executable
is preserved; the earlier candidate executable was rebuilt before its hash was
recorded, so that provenance limit is explicit in executor_transport_pair_summary.

New near-clip-disabled and configured-capture-fallback tests pass; full native
45/45 passes in 90.72 s. This is a CPU transport improvement with a small real
frame-time ceiling, not a 90% game improvement.

`program_options_unpaused_01` completes 300 quiet intervals at **31.946612 fps**:
mean 31.302224 ms, median 31.0288 ms, p95 34.797975 ms. Fresh scene00004 was viewed
and shows the expected unpaused Crackhouse, score 2276/ammo 008. Exit 0, no strict
faults, unchanged fixture. GPU-worker CPU totals 8625 ms / 300 intervals. This is
current absolute throughput, not a same-executable speedup pair against the earlier
unpaused run. It clears the 30-fps average in this short idle window; combat,
audio, mission coverage and steady frame delivery remain unverified.
Executable SHA-256: `a4f2e5ab2fee7a60cdd81e8b30c671dc98b59e41ed9db5e43f4236c258764dd1`.


## Reuse the same lit vertex's skin transform

The remaining fixed-function CPU path fetched/transformed eye-space position in
ffp_vertex and repeated it in lit_color. Patch 37 passes the first position and
weights into lighting. Unskinned lighting still treats position w as one;
projection keeps the actual w. No floating-point reassociation or cross-draw cache.

`test_ffp_lighting` checks independent hand-calculated local/infinite-light colors
for all seven modes. Its 3,584-case corpus mutates matrices, vertex memory, weights,
light kinds/ranges, materials, missing attributes, current-weight inputs and
non-unit position w. `ffp_lighting_equivalence` compares all 2,752,512 output bytes
against compile-time original arithmetic, both with stored and flipped normals.
Initial corpora also matched the preserved unchanged executor; final corpus adds
non-unit w. Full native 47/47 passes in 91.84 s.

The initial 50,000-batch timings were noisy and are not used. Extended measurements
use three rounds of 500,000 batches per mode with both wall and thread CPU time.
Forward skinned wall medians: 410.0219 -> 361.3611 ms (-11.87%); reverse:
404.5290 -> 361.7521 ms (-10.57%). Thread CPU totals fall 11.54% and 10.39%.
Both exact timing executables and fixture are preserved privately with hashes in
ffp_lighting_pair_summary.json. These are synthetic executor transport results,
not a game-FPS improvement or a full-frame CPU percentage.

Quiet `lighting_reuse_unpaused_01` completes 300 intervals: 33.026081 fps, mean
30.279100 ms, median 30.0477 ms, p95 33.935455 ms. Fresh scene00004 was viewed and
shows the expected unpaused checkpoint. Exit 0, no strict faults, unchanged fixture.
This is current absolute throughput; no same-executable game speedup pair was run.
Executable SHA-256: `ad6e15068ad4e0da3c2243700fdc513b7ecb7cb0cf0838d3a3a97914cc9c1f8f`.
