# Compact resident vertex handoff — 2026-11-18

The retained `strict_profile_01` has GPU-worker samples in the resident queue's
full-input copy and index append. The executor already fetches only attributes
referenced by a program, but zeroes and exports a 256-byte record per unique
vertex. The optional renderer packing path subsequently gathers the used lanes.
This experiment removes the intermediate expansion at the producer boundary.
It does not retry upload rings, buffer sizing or immutable geometry caching.

Patch 46 adds an explicit compact-capable consumer registration. Ordinary
registration and backend replacement revoke that capability. For sparse
programs the executor writes ascending live float4 lanes directly into borrowed
compact records. It preserves index reuse, topology, current attributes, format
decoding, constants and scalar fallback. Constant-only programs get a zero dummy
lane without reading guest memory. Programs using all 16 lanes retain full
records after the first timing probe showed no benefit from changing them.

The renderer enables this capability only with `PUNISHER_COMPACT_INPUTS=1`,
validates the declared mask against the compiled program layout before reading
inputs or changing queued state, and owns every submitted byte before return.
Existing full-record callbacks remain accepted. The normal default is unchanged.
`benchmark_checkpoint.py --compact-inputs` selects this mode and resident draws.
The registration marker and cumulative `[D3D11 INPUT]` counters distinguish
requested capability from actual compact handoffs and input-byte reduction.

## Offline verification

`test_compact_inputs` compares 7,688 pairs through the actual executor. Coverage
includes all individual attributes, dense/sparse/constant-only masks, 128 format
and current-value mutations, strips/fans/triangles, inline and immediate inputs,
maximum batches, cache collisions, repeated registration, rejected callbacks,
and context/fog fallback. Expanded records, indices, programs, constants,
surface/state and textures match byte for byte. A changed-lane negative control
is detected. Final result: 15,378 callback deliveries, zero failures.

The first test run failed only its fallback observation: its all-current
vertices formed a degenerate triangle. The corrected fixture supplies an
in-front nondegenerate triangle and explicitly drains CPU work; the failed log
is retained. No production change was made to bypass that assertion.

GPU tests pass the existing clipping, mixed-path depth, borrowed-input mutation,
queued texture replacement, sparse layout and queue-boundary cases through
temporary compact buffers. Bad masks and conflicting full/compact pointers are
rejected. Initial six targeted tests pass in 32.85 s. The final native suite
passes 84/84 in 136.17 s, patch-stack tests 4/4 in 3.108 s, and checkpoint Python
tests 6/6 in 0.723 s. Eight launcher tests pass in 0.218 s after promotion;
default and GP-JIT preflights both pass without launching the title.

`scripts/benchmark_compact_inputs.py --name UNIQUE` runs alternating full and
compact-capable registrations in one executable, with a real owning CPU copy.
It pins executable/source hashes and requires identical expanded-input/index
digests. There is no graphics driver, GPU or game in these timings.

Final `compact_transport_02` medians, milliseconds:

| Live lanes | Unique vertices | Batches | Full | Compact capability | Ratio |
|---|---:|---:|---:|---:|---:|
| 3 | 4 | 200,000 | 115.3500 | 105.2186 | 1.096 |
| 3 | 16 | 200,000 | 290.4136 | 240.7458 | 1.206 |
| 3 | 512 | 10,000 | 346.6342 | 271.6620 | 1.276 |
| 8 | 4 | 200,000 | 127.2508 | 119.9736 | 1.061 |
| 8 | 16 | 200,000 | 338.1573 | 308.5872 | 1.096 |
| 8 | 512 | 10,000 | 428.5862 | 387.0033 | 1.107 |
| 16 | 4 | 200,000 | 156.4331 | 157.3608 | 0.994 |
| 16 | 16 | 200,000 | 452.5039 | 458.0110 | 0.988 |
| 16 | 512 | 10,000 | 600.2017 | 597.3985 | 1.005 |

The dense rows exercise the same full-record transport under either capability;
their small timing differences do not establish an improvement. These synthetic
results qualify one bounded game comparison, not a game FPS claim.

Evidence is under `private/test_evidence/compact_inputs_01`,
`compact_transport_01` (initial large-batch experiment) and
`compact_transport_02` (final layout policy and size matrix).

Native candidate SHA-256:
`9d22c4252a3724103c0f0dd5ecfea46572e7f7a5b0abc07ae750bf5476c87078`.
PDB: `92c43a87686ce9582043adf4a4e49bf5abe593c6a6edd040ce92cce2d64d9b7a`.
Both paths are available in that executable; it has 46 reproducible runtime
patches.

## Bounded game comparison

`compact_reference_unpaused_01` and `compact_candidate_unpaused_01` each complete
600 intervals, exit 0, no faults, unchanged fixture. Their source hashes and
executable are identical; environment settings differ only in compact capability
and the required per-run save/output paths. Both use actual GP-JIT audio, scalar
HRTF, ordinary polling and protection leases. No profiling or audio diagnostics.
Both fresh scene00003 captures were viewed: expected unpaused room, score
0002276/ammo 008, no menu. Cross-run pixel equality is not assumed.

| Metric | Full records | Compact capability |
|---|---:|---:|
| Mean ms | 37.415109 | 33.998961 |
| Median ms | 36.82755 | 33.53985 |
| p95 ms | 42.422485 | 38.23825 |
| FPS | 26.727170 | 29.412664 |
| GPU-worker CPU ms | 20,578.125 | 18,703.125 |
| Total process CPU ms | 50,500.000 | 44,968.750 |

This pair improves throughput **10.05%**, reduces GPU-worker CPU **9.11%**, and
total process CPU **10.95%**. The capability marker is present and the candidate
reports 1,604,678 compact handoffs. Its last cumulative report carries
7,708,172,608 input bytes versus 38,880,480,256 full-layout bytes. Those cumulative
counters include startup, not precisely the timed window.

The play launcher now selects compact inputs. The executable and benchmark keep
the original full-record control available without that setting. No native
rebuild was needed for launcher selection. This remains a stationary unpaused
gate, below steady 30-fps acceptance; it does not establish a full mission,
campaign, broader audio fidelity or uncensored behavior. Do not repeat this
pair without new evidence. Private `compact_inputs_pair.json` records the
comparison and the corrected run-specific trigger-path summary check.
