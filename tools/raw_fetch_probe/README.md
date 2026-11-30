# Bounded raw-input GPU fetch experiment

Isolated synthetic float3 position, D3DCOLOR, float2 UV records (24 bytes) versus
three expanded float4 records (48 bytes). No production renderer registration,
runtime patch, guest memory mirror, changed completion, or texture policy.

The reference is extracted from the actual XboxRecomp fetch_attr implementation
with a source/extract receipt and MIT license. Both paths own inputs before return;
the candidate snapshots raw bytes. Real D3D11 draws consume the data. Qualification
revokes borrowed input before upload, compares every target byte within one UNORM
unit, and requires a deliberately stale borrowed-input variant to fail. Invalid
count/layout bounds fail explicitly. All formats outside this fixed fixture are
unsupported; it is not a general guest decoder or original-hardware oracle.

Build with cmake -S tools/raw_fetch_probe -B build/raw_fetch_probe, then
cmake --build build/raw_fetch_probe --config RelWithDebInfo --parallel 2.
Run python scripts/benchmark_raw_fetch.py --name UNIQUE while no game/build/test
is running. The runner uses a 120-second process bound, archives exact sources,
extracted reference, binary and PDB, and refuses to overwrite evidence.

Four alternating orders at 6/24/384 vertices include CPU decoding or raw snapshot,
upload, submission and actual bounded GPU event completion. submit_ms is nested
inside total_ms, not additive; neither is a GPU timestamp duration. Readback for
verification is outside the timing, equally on both paths. GPU resources remain
resident through drawing. This fixture does not include production shader bodies,
index deduplication, fixed-function projection preflight, descriptor variability,
alias tracking, textures or cross-draw grouping. An improvement qualifies further
offline work only, never a game-FPS claim or direct production integration.
