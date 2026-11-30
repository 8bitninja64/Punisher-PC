# Current native RenderDoc frame audit — 2026-11-18

Used installed official RenderDoc 1.47 to capture one current unpaused Crackhouse
frame and inspect it offline. No confirmed rendering defect or performance fix
was established; production source/binary behavior was not changed in this task.

## Identity and bounded run

Checkpoint a70672a; native executable remains
`e4c310ce1c32470c2115c27605d176741dea193107a89180ca010e6afe0cec67`.
The PFB recorder was disabled. The historical renderdoc_checkpoint_01 capture
predates the current compact renderer and is not evidence of its present cost.

One new game launch used the existing isolated-save harness, 30 post-trigger
intervals, compact inputs, deferred readbacks, texture tracking/protection leases,
scalar HRTF reference and the existing GP JIT. The optional RenderDoc hook captures
one guest-flip interval using the explicit D3D11 device, not a swap-chain heuristic
(src/renderer/renderdoc_capture.h:36). The run exits 0 with no strict fault lines,
unchanged fixture and exactly one completed capture. Scene was reviewed separately
in scene_review.json; original report.json is preserved.

Command:

```
python scripts/benchmark_checkpoint.py --name renderdoc_current_01 --frames 30 --unpaused --renderdoc D:/Game_Projects/Recomps/_Tools/RenderDoc_1.47_64/RenderDoc_1.47_64/renderdoc.dll --hrtf-reference --gp-dsp --gp-jit private/test_evidence/gp_jit_dll_01/punisher_gp_jit.dll --compact-inputs --deferred-readback --texture-write-tracking --protection-leases
```

Private capture: private/test_evidence/renderdoc_current_01/frame_capture.rdc,
70,085,697 bytes, SHA-256
`5810392bcb3a5d0da7caffd21b7541bd49687e65127bf5579ce9a7f3633e5ed2`.
No additional playthrough was used. Two read-only state audits reused this RDC;
the second adds geometry shader/post-transform metadata and four texture previews.

## Findings

| Area | Observed evidence | Conclusion / limit |
| --- | --- | --- |
| GPU command stream | 294 draws; 141,387 VS invocations; 5,946,939 PS invocations; 459,036 input vertices, 153,012 input primitives | Actual scene work is submitted. Counters describe offline replay, not guest/CPU time. |
| Replay GPU duration | Sum of event durations 4.294656 ms; slowest draw event 2276, 39,282 indices, 0.128 ms | Does not explain the full live frame critical path. No FPS or paired speedup claim; replay changes execution conditions. |
| Selected scene input | Eight expensive scene draws use a bound vertex buffer with 48-byte stride and VS ResourceId::161 | Current compact transport is present in the captured D3D11 workload. |
| Shaders / geometry | VS, geometry shader ResourceId::45, PS ResourceId::37 exported; nonzero post-VS and post-GS counts for all nine selected draws | No empty post-transform stream among selected draws. Counts vary through the geometry stage; this alone is not evidence of lost models. Full model/clip correctness remains unproven. |
| Textures | All nine selected draws use texture mode [1,0,0,0], with bound t0. Four actual t0 textures exported; the first two visibly contain surface/grime and brick imagery | No missing active texture binding in this selection. Flags [1,1,0,0] do not mean t1 must be sampled: mode 0 returns before sampling (nv2a.hlsl:69). Do not “fix” null t1 solely from a validity flag. |
| Raster/depth/blend | Selected scene draws: 640x480 viewport, depth test/write on, blend off, RGB write mask. Final draw 9164: 60 indices, 160-byte vertex stride, depth write off, blend on | Consistent scene versus overlay state. Not an exhaustive validation of all draws or D3D enum mappings. |
| Visible result | Character, room surfaces, lighting effects and HUD appear in both live screenshot and replay | No demonstrated missing-model/texture issue in this view. Darkness alone is insufficient evidence of wrong lighting; matched Xbox output is needed. |
| Captured messages | RenderDoc GetDebugMessages returns an empty list; harness reports no strict faults | Absence of captured messages is not equivalent to a complete D3D debug-layer validation. |

Selected events: 464, 610, 936, 1082, 1768, 1878, 2276, 2386, 9164.
The eight slowest draws plus the last draw were chosen to bound expensive replay
state selection. This is not full draw-by-draw correctness coverage.

The final target is ResourceId::57, 640x480 B8G8R8A8_UNORM. PNG exported by the
read-only audit matches replay.pixels RGB exactly. The nearby live screenshot
scene00000.bmp differs in 53,268 / 307,200 pixels (17.34%). They are adjacent
unpaused observations, not guaranteed same-frame images; no exact live/replay
match or explanation of every difference is established. Do not use this pair
as a visual regression oracle. The comparison and its limitation are retained
in renderdoc_visual_audit_02/review.json.

## Evidence and reproduction

- renderdoc_current_replay_01/replay.json: all actions/counters, selected bindings,
  raw pixel constants and final target bytes. Current State buffer is 656 bytes;
  the old replay helper's 592-byte bridge_state convenience decoder does not apply.
  This audit used raw uint4 constants at unchanged indices 1, 32 and 35 instead.
- renderdoc_visual_audit_02/audit.json: nine D3D11 pipeline states, shader signatures,
  resources and post-transform mesh metadata; 158 texture descriptions, four
  shader disassemblies, four texture previews, target previews and final.png.
- renderdoc_visual_audit_02/compact_summary.json: selected draw/texture/depth/blend
  facts and screenshot comparison. audit.json serialization has bounded depth;
  deeper reflected type objects are represented as strings, not fully expanded.
- Exact audit tool copy and tool/capture hashes are retained with the report.

```
python scripts/replay_d3d11_capture.py --qrenderdoc D:/Game_Projects/Recomps/_Tools/RenderDoc_1.47_64/RenderDoc_1.47_64/qrenderdoc.exe --capture private/test_evidence/renderdoc_current_01/frame_capture.rdc --name NEW_REPLAY
python scripts/audit_renderdoc_frame.py --qrenderdoc D:/Game_Projects/Recomps/_Tools/RenderDoc_1.47_64/RenderDoc_1.47_64/qrenderdoc.exe --capture private/test_evidence/renderdoc_current_01/frame_capture.rdc --replay private/test_evidence/NEW_REPLAY/replay.json --name NEW_AUDIT
```

The wrapper rejects capture/replay hash mismatches, restricts input captures to
private/, refuses existing output directories, selects at most 12 events and
bounds the child to 60 seconds. RenderDoc runs hidden using its bundled Python;
no capture-resource replacement or production mutation occurs. The actual complete
audit and raw/PNG comparison validate this path; no runtime CTest rerun was needed
because runtime code did not change.

## Next useful RenderDoc work

Keep this RDC as the current baseline. For a concrete visual discrepancy, first
identify its pixel/region and draw event in this frame; use pixel history and the
bound texture/VS/GS/PS chain to isolate whether it is texture decoding, transform,
clipping, depth/blend or shader behavior. Use shader substitution offline only
with a specific hypothesis and pixel comparison. For Xbox lighting fidelity, a
matched camera/state reference is the missing evidence. Do not change gamma,
lighting, clipping or binding rules merely to make this dark room look brighter.

GPU replay complements the PFB timeline but cannot separate Windows runnable time,
driver CPU time or live completion stalls. The earlier PFB service-cadence question
therefore remains open; this audit does not justify weakening completion semantics.

All six originally unfinished file hashes still match. Project logical size is
95.61 GB / 89.04 GiB, below 100 GB. Captures stay private; no asset extraction,
full asset copy or original-save modification was performed.
