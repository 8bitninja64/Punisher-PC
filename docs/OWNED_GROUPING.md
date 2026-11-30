# Owned grouping experiment — rejected

The complete short current profile identified a busy graphics worker, with fixed
attribute/lighting work and upload submission among leading sites. The historical
fixed_strip_groups_01 idealized consolidation omitted per-strip preparation and
ownership. This experiment adds a real owned callback adapter, without modifying
any production source or any of the six original unfinished paths.

Evidence: private/test_evidence/owned_groups_01. Measured executable SHA-256
cd951a8cd89981ecd135d3d8bd3a068e8f03e6ab4a37e29d923b59b457672907 is archived as
measured.exe with its PDB. Generation receipts identify copied sources. The native
executable remains 2d291147...; no game run occurred.

## Measured result

One 7.593-second run completed four rotated orders, 100 repetitions each. All
five variants produced identical 64x64 output, 120 visible pixels, digest
38231235d6062025. Each repetition contains four historical groups, 1,126 strips
and 5,989 input vertices. Timings below include submission and final completion/
readback; submission time is nested within total and is not added to it.

| Order | CPU total ms | Ideal GPU total ms | Existing per-strip GPU ms | Owned GPU ms | Owned vs CPU |
| --- | ---: | ---: | ---: | ---: | ---: |
| 0 | 166.336 | 88.127 | 189.190 | 158.528 | 4.69% faster |
| 1 | 151.885 | 84.070 | 177.565 | 154.135 | 1.48% slower |
| 2 | 149.585 | 87.088 | 181.738 | 153.241 | 2.44% slower |
| 3 | 159.825 | 84.569 | 183.944 | 161.050 | 0.77% slower |

Owned grouping is consistently faster than the already-rejected per-strip GPU
queue, but fails consistent benefit against CPU in three of four orders. Reject
it for integration. The ideal GPU result still excludes upstream per-strip work
and is not a speedup available to the game. No threshold change or FPS claim.

## What is actually owned and checked

The adapter copies every incoming fixed input record, rebases every index, checks
ranges, snapshots constants/surface/render state, and compares admission state.
It then invokes the real renderer, including that renderer's own copying/upload
and actual GPU completion. The actual executor still prepares each original strip.
Only untextured fixed batches without combiners/occlusion queries are admitted.
State/capacity boundaries flush first. This is deliberately a narrow controlled
fixture, not a guest alias or concurrent-write coherence implementation.

Ownership controls pass for overwritten borrowed inputs/constants, index rebasing,
constant changes, query fallback and disable/drain. A follow-up qualification
(without another timed benchmark) explicitly confirms 1,126 owned strips become
four renderer submissions and counts 2,366,556 ownership bytes per repetition.
That byte count is logical copied payload/snapshots, not total memory-bus traffic.
The initial log's final counters are zero because its last timed variant disables
and resets the adapter; they are not evidence that variant 4 did no work.

The follow-up executable adds explicit group-count qualification and a callback
identity boundary: SHA-256 is recorded separately in qualification.json. Its
pixel qualification and ownership controls pass. Do not attribute the archived
binary's timing to this later diagnostic binary. Generation imports unfinished
probe sources only through hashed generated copies under ignored build/.

## Decision and next priority

Do not add another deferred fixed queue to the runtime. The existing renderer
already coalesces compatible resident draws; moving those calls behind another
copying layer does not consistently beat CPU. A useful future architectural
candidate would need to avoid upstream preparation, with exact state/guest-memory
ownership evidence, rather than repeat this adapter or lower its GPU gate.

Return to the larger upload/driver cost using retained current RenderDoc and
profiling evidence. First identify which resource categories and API operations
consume the sampled upload time; do not reopen rejected ring, unbinding or size
classes without a distinct mechanism and full-workload evidence. Performance is
only one remaining gate: sustained combat, mission transitions and full campaign
fidelity still need explicit validation. No broad playthrough was substituted
for this bounded test.
