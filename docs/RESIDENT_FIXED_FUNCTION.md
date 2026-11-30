# Optional resident fixed-function drawing

Patch 48 adds a separate fixed-function callback to the existing executor.
`PUNISHER_RESIDENT_FIXED=1` selects the D3D11 consumer; normal play does not yet
select it. The benchmark exposes `--resident-fixed` and preserves the CPU control
in the same executable. No runtime replacement or commercial assets are added.

The CPU resolves attributes and weights, applies weighted position transforms,
and preserves the exact projection w. Any missing position or singular projection
rejects the whole batch before submission, as the current CPU executor does.
The shader performs normal transforms, lighting and remaining projection work.
Nine float4 input lanes carry position, weights, normal/exact-w, color, four
texture coordinates and presence flags. Shared state is 68 float4s (1,088 bytes),
padded into the existing 3,072-byte resident constant buffer. It is copied with
all vertices and indices before the borrowed callback inputs expire.

The existing renderer queue, texture binding, combiners, near/eye clipper, depth,
semaphore completion and readback machinery are reused. Fixed-function outputs
already contain AA scaling, so the geometry shader applies unit scale. Secondary
color remains zero as in the CPU oracle. Fog, nonfinite data, unsupported modes
and topology, diagnostic capture, and a refused callback retain CPU execution.

## Qualification

The earlier numerical/preflight evidence is retained in
`private/test_evidence/fixed_function_preflight_02`. The live shader extension in
`tools/fixed_function_probe/render.cpp --live` passes both normal modes: 735
triangles, 557 visible, 14 eye/7 near crossings, zero coverage/channel errors,
and 543 visible CPU/resident depth comparisons with zero differing pixels.
This directly executes the new vertex shader and poisons borrowed inputs before
flushing. It supersedes archived-output propagation for this integration gate.

The complete synthetic executor-to-renderer comparison covers all seven skin
modes, changing lights/materials, current and absent attributes, texture-coordinate
fallback, linear/swizzled textures, triangles/strips/fans, CPU quad fallback,
nonfinite inputs/state, missing/singular positions, fog and consumer refusal.
The pre-cutoff corpus passes 3,808 pairs with 2,991 visible CPU results, 2,466
accepted GPU submissions and 1,342 fallback/rejection cases; no coverage/channel
errors. A wrong-position consumer control fails 2,102 pairs. Final cutoff tests
also check both sides of the index/vertex threshold.

The first complete submission test exposed a real initialization omission: the
fixed-only switch did not allocate the shared resident buffers. A captured stack
identified the missing constant buffer; resource creation now accepts either
resident capability. Failed linkage/build/crash logs are retained in
`private/test_evidence/fixed_handoff_01`.

## Size policy and performance scope

Small batches with changing state regress substantially: each new fixed state
requires a draw/constant upload, while the CPU can merge already-lit colors.
The renderer therefore requests at least **256 decoded vertices and 768 input
indices**, with lighting, at least one light, and a normal array. An index-only
pass rejects insufficient reuse before decoding attributes or packing constants.
Tests can explicitly request a zero cutoff to exercise small correctness cases.

The preliminary visible synthetic matrix has 108 rows: three alternating pairs,
three skin modes (0/1/6), three sizes and fixed/changing state. Every workload
draws 120 pixels and paired output hashes agree. The qualifying 256-vertex rows
are 1.86â€“2.48x faster including completion/readback. These are submission timings,
not title FPS. An earlier timing fixture was off-screen; its logs remain, and it
does not qualify the performance decision. Final measured binaries and source
snapshots are archived before the final regression/timing run.

No new game comparison or launcher promotion is established by this document
yet. Native candidate SHA-256 is
`972bdec767e6da926672168c86036c4a2c06f39f4d36429e68752752aca24ad1`;
PDB `df79de321c699df528f9cd108c4757e4370567dc3863ed86ffc9de9ea62cf6ad`.
The prior accepted executable and receipt remain in the evidence `before` folder.

## Final offline gate

The final build passes all 89 native regressions in 142.94 seconds. Its final
corpus has 2,151 accepted GPU / 1,657 fallback-or-rejected cases among the same
3,808 pairs, with zero errors and three cutoff boundary pairs also checked.
The wrong-position control fails 1,834 pairs. Patch-stack tests 4/4 (3.199 s),
checkpoint tests 6/6 (0.818 s). The archived final timing binary produces 108
visible, hash-matched rows; qualifying large cases improve 1.90-2.65x.
All archived/source hashes were verified against the measured files.

## Game gate: no qualifying work

`fixed_candidate_unpaused_01` completes 600 intervals in 130.766 s, exit 0,
no faults and unchanged fixture. Its expected unpaused Crackhouse scene was
viewed (score 0002276/ammo 008). It reports 29.878918 fps, mean 33.468414 ms,
p95 39.91655 ms and 18,312.5 ms GPU-worker CPU, but no fixed-function GPU draws
qualify. This is not evidence of improvement; no redundant reference run was
performed and the launcher remains unchanged.

The six retained FTRACE logs have no fixed-function batches at or above 768
indices; their dominant strips contain 3–6 indices. Their exact histograms and
hashes are in `fixed_handoff_01/retained_strip_sizes.json`. They are historical,
and several overlap the same frame, so do not aggregate them as independent
samples. The next experiment is CPU preparation reused across small strips,
with explicit register-write invalidation. The GPU cutoff remains intact.
