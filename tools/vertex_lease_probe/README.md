# Exact write-tracked decoded-input experiment

Isolated copy of the actual renderer and alias fixture. Production source and
the normal executable are unchanged. Page generations advance when protection
is rearmed; an unarmed, excluded, native-I/O-active or guest-protected page cannot
validate a cached input. A read lease holds the existing renderer lock through
snapshot validation and the owned copy, preventing a concurrent alias writer
from modifying the protected source in that interval.

The test confirms that a second thread actually enters the fault handler and
blocks until the read lease is released. It also covers both aliases, unrelated
writes, native I/O, pending-operation retirement, guest protection, GPU ownership,
and the original full alias fixture. This is evidence for the mechanism, not a
proof that a new runtime integration covers every guest-memory writer.

`replay.inc` reconstructs the already retained dominant-layout workload and uses
the actual extracted `fetch_attr` decoder. Every decoded bit must match before
timing. Cache keys contain all source position/color addresses and unique-index
mapping, with exact comparison after hashing. Entries own their decoded values;
hits still copy outputs and indices. This prototype only supports the fixed
three-attribute memory layout verified by the workload exporter. It is not a
general vertex cache and must not be used for inline/current attributes.

```powershell
cmake -S tools/vertex_lease_probe -B build/vertex_lease_probe -A x64 -DPython3_EXECUTABLE=python
cmake --build build/vertex_lease_probe --config Release --parallel 1
ctest --test-dir build/vertex_lease_probe -C Release --output-on-failure
$env:PUNISHER_VERTEX_LEASE_REPLAY=(Resolve-Path private/test_evidence/owned_input_01/workload.bin).Path
$env:PUNISHER_PROTECTION_LEASES='1'
build/vertex_lease_probe/Release/vertex_lease_probe.exe --texture
```

Retain output as `private/test_evidence/vertex_lease_01/replay_final.log`, then run
`python tools/vertex_lease_probe/report.py`. Workload reconstruction and original
capture provenance are documented in `tools/owned_input_probe` and
`tools/input_footprint_probe`. No commercial bytes are embedded in this tool.

Results: 2/2 alias/read-lease tests; all replay equivalence checks pass, including
same-value writes through the tiled alias forcing 331 misses. Four alternating
pairs of 100 repetitions save 27–40% CPU wall time with warm static reuse, but
clearing entries between sequences costs 69–92% more than fresh decoding. Warm
hit count is 45,092/47,700; cold is 14,600/47,700. Collisions are safe misses.
These are wall times, not exclusive CPU execution or GPU duration. Pages are
already guarded, the warm source never changes during timing, and cold timing
includes clearing/reallocation. Neither is a native FPS prediction.

The historical capture has 152 exact repeated keys among 477 eligible callbacks;
132 are 380 callbacks apart and 20 are adjacent. It contains no frame IDs or
write history. Identical observed values do not establish unchanged generations.
The next useful measurement is one bounded native observation of key reuse,
page invalidations and guard failures across frame boundaries. Do not integrate
the cache or repeat microbenchmarks before that resolves its applicability.
RenderDoc cannot observe guest CPU writes and would not answer this question.

## Bounded native observation

`prepare_observation.py OUTPUT` generates explicit renderer/executor diffs and
exact original files without applying them. `build_observation.py OUTPUT` builds
the diagnostic and restores normal sources/executable/PDB/receipt in `finally`.
Do not run it against a different normal baseline without updating its explicit
hash gate. Original source timestamps are refreshed so subsequent builds cannot
silently reuse diagnostic objects. The normal launcher remains unchanged.

The observer checks only accepted dominant-layout resident draws, after the
normal draw callback. It uses exact attribute/index keys and page generations;
it never substitutes cached inputs. A 4096-entry bounded table records separate
miss, generation-change, guard-failure, same-flip and cross-flip counts. Trigger:
`PUNISHER_BENCH_TRIGGER`; output: `PUNISHER_INPUT_OBSERVATION`. It stops after32
flip-index buckets (the first may be partial), caps owned key/version capacity
at16MiB, and refuses output overwrite. The existing alias fixture additionally
tests these counters with actual writes and controlled frame IDs.

Evidence `vertex_observation_live_01`: experimental executable31d05a29 completes
120 benchmark intervals, clean exit, unchanged save fixture and no fault lines.
The reviewed scene00003 shows the live checkpoint and HUD2276/008. Observation:
12,124 callbacks;11,004 eligible;9,358 cross-flip stable (85.04%);640 same-flip
stable;1,006 key misses;zero observed generation changes or guard failures.
Owned keys/versions542,168bytes. This quiet diagnostic is not a timing comparison
or evidence of unchanged inputs during combat. Post-callback snapshots do not
prove that an earlier decode used those generations; an actual cache must hold
its lease across validation/decoding/ownership and check exact output first.

The one-off retained harness adds the observation output path to the normal
checkpoint harness settings; its initial missing-import failure launched no game.
The corrected run reused only the verified untouched fixture copy. All five
temporary partitions were reconstruction-hash verified before archival; cache
files matched existing objects. Build recovery binaries/PDBs are losslessly
archived under `vertex_observation_build_01/recovery_verified.zip` with a mapping
and SHA256 inventory in `recovery.json`. Current production remainsa4f46363.
Use `summarize_observation.py RUN_DIRECTORY` to validate counters and identity.

## Native decoded-cache trial: not accepted

`prepare_cache.py OUTPUT` generates an explicit experimental renderer/executor
pair. The same restoration-aware builder creates the experimental executable.
Default is off; `PUNISHER_VERTEX_CACHE=verify` retains fresh decoding and compares
every cache hit's attributes and unique-index mapping exactly; `=1` copies owned
cached inputs and mapping on hits. Constants, shader programs, winding, textures
and draw state remain fresh. Unsupported layouts and unguardable sources use
the original decoder. Leases span lookup, fresh decode or cached copying, and
cache insertion. Keys include complete attributes and indices; 4096 slots are
bounded to64MiB of retained capacity. This is experimental, not a runtime patch.

Nativee581ec94 verification completes120 intervals with clean exit and unchanged
fixture. The last cumulative periodic report records589,807 exact verified hits,
40,519 misses,zero declines and4,524,936 owned bytes. These counters include startup
and are not measurement-window totals. Final isolated tests4/4 pass12.16s,
including an actual blocked writer while consuming a cache hit and GPU ownership
excluding a previously cached source. All five live end images were reviewed at
the expected checkpoint with HUD2276/008.

Predeclared600-frame same-executable comparisons (`compare_cache.py`):

| Order | Off mean | On mean | Off p95 | On p95 | Gate |
|---|---:|---:|---:|---:|---|
| Off then on |35.303ms|34.116ms|44.311ms|40.969ms|Pass|
| On then off |34.387ms|34.427ms|40.532ms|40.945ms|Fail|

The forward mean reduction3.36% does not repeat. Reverse mean regresses0.12% and
p951.02%. Graphics-thread CPU falls0.52/0.29ms per frame, separately from wall
time; those quantities cannot be added. No GPU duration was measured. The quiet
native speed gate therefore fails: do not integrate or advertise a gain.
Retain this safety/reuse evidence but return to larger graphics-thread costs
instead of tuning this cache on hit rate alone. Productiona4f46363 is unchanged.
`summarize_cache.py` retains the gate result and restoration checks. Evidence is
`private/test_evidence/decoded_cache_build_01/comparison_summary.json`.
