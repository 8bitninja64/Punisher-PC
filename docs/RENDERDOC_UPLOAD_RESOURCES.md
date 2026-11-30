# RenderDoc upload resource audit

Read-only analysis of retained frame_capture.rdc from renderdoc_current_01,
SHA-256 5810392bcb3a5d0da7caffd21b7541bd49687e65127bf5579ce9a7f3633e5ed2.
This frame belongs to historical native e4c310ce..., not current 2d291147... .
No new game capture, resource replacement or GPU counter collection was performed.
Output: private/test_evidence/renderdoc_upload_audit_01/audit.json.

RenderDoc's serialized CPU API metadata is present for every Map here. These
microsecond durations were recorded during capture; they are not replay GPU
execution or current native frame timings. Do not add them to current PFB scopes.

| Resource | Native role inferred from exact allocation sizes | Maps | CPU Map total | p95 / max |
| --- | --- | ---: | ---: | ---: |
| 40, 8 MiB vertex | Ordinary transformed vertices | 105 | 4.762 ms | 256 / 306 us |
| 41, 16 MiB vertex | Resident program inputs | 189 | 1.598 ms | 3 / 363 us |
| 42, 256 KiB index | Resident indices | 189 | 0.252 ms | 4 / 8 us |
| 39, 656-byte constant | Shared pixel/viewport constants | 294 | 0.030 ms | 1 / 1 us |
| 43, 3072-byte constant | Program constants | 189 | 0.005 ms | 0 / 2 us |
| 44, 32-byte constant | Program geometry state | 189 | 0 ms recorded | 0 / 0 us |

All 1,155 Maps use WRITE_DISCARD (enum 4), no NO_OVERWRITE in this capture.
Ordinary vertices account for 71.64% of captured Map duration, consistent with
the earlier upload phase profile's resource ranking. Unmap durations round to
zero at recorded resolution; that is not proof of no work. Thirty Flush calls
sum to 4.281 ms CPU API duration (p95 225 us, max 258 us), separate from Maps.
Replay GPU events previously summed to 4.294656 ms under replay conditions.

The serialized Unmap extents cover complete discarded resources (including
880,803,840 bytes for ordinary and 3,170,893,824 for resident inputs). These are
**not native copied bytes**: renderer upload_vertices copies count*stride bytes.
Do not interpret capture serialization as actual per-frame upload traffic.

## Implication and bounded next step

A concrete remaining hypothesis is driver resource renaming/pressure under the
real mixed ordinary/resident/index/constant stream. It is not established merely
by buffer sizes. The prior ordinary-only upload fixture did not reproduce the
real expensive Map pattern, so its losing size/unbind variants remain rejected.

Extract the retained API sequence and draw sizes into a small synthetic mixed
submission fixture, preserving completion boundaries. First require it to reproduce
the ordinary-resource Map tail relative to resident/index traffic in repeated
orders. If it cannot, do not use it to justify optimization. Only a reproducing
fixture warrants one mechanism-specific allocation/batching candidate, with exact
pixels, ownership, completion and total cost checked. No production default changes
are justified by this audit alone. This targets the large measured cost instead
of another fixed-function queue or generic memcpy optimization.

Reproduce with scripts/audit_renderdoc_uploads.py, --qrenderdoc pointing to the
retained portable 1.47 executable, --capture to the original private RDC, and a
fresh --name. The tool uses a hidden bounded process, closes replay resources,
checks report success and records identities. No tool installation is needed.
