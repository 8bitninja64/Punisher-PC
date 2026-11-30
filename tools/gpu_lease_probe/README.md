# Immutable GPU input reuse experiment

Offline only. Copies the current renderer through `vertex_lease_probe/prepare.py`
and reuses its actual alias-aware page generations and read leases. Reuses the
captured shader/stream-output runner from `owned_input_gpu`; production files and
the native executable are not modified.

Unlike the rejected CPU decoded cache, hits bind an immutable GPU buffer without
copying decoded vertex outputs or uploading vertices again. Unlike the rejected
raw atlas, hits validate protected page generations rather than gathering and
comparing every vertex's bytes. Exact ordered address/index keys remain required.
Fresh programs, constants and index uploads are retained for every submission.
On replacement, older buffers remain owned until explicit GPU completion and
reset. Allocation, including retained versions, is bounded to 64 MiB. Capacity
or lease rejection fails this offline probe; a native implementation would need
the normal uncached fallback, not dropped draws.

Qualification checks cold/warm stream output, queued mutation, refusal of early
reset and a deliberately stale generation negative control. Separate CTests run
the actual alias fixture and the existing native-I/O/blocked-writer lease checks.
The original 16 MiB reference stream-output failure remains unresolved; this
experiment explicitly uses the previously qualified 1 MiB reference buffer for
both correctness and timing, and does not claim to resolve that failure.

Timing is four alternating-order pairs each for cold and warm sequences, four
passes per member. Total wall includes GPU completion; submission wall is nested
within it. Thread CPU overlaps both and is reported separately. A useful warm
feasibility result requires lower total wall in all four pairs with all correctness
checks passing; cold costs must be retained. This is not a native promotion gate.
Historical inputs lack frame IDs, write history, pixel state and guest completion
boundaries; this fixture cannot prove native gains or safe renderer integration.

Build:

```powershell
cmake -S tools/gpu_lease_probe -B build/gpu_lease_probe -G 'Visual Studio 17 2022' -A x64
cmake --build build/gpu_lease_probe --config RelWithDebInfo -j 4
ctest --test-dir build/gpu_lease_probe -C RelWithDebInfo --output-on-failure
$env:PUNISHER_PROTECTION_LEASES='1'
$env:PUNISHER_GPU_SMALL_VERTEX_BUFFER='1'
$env:PUNISHER_GPU_LEASE_WORKLOAD='private/test_evidence/owned_input_gpu_01/workload.bin'
$env:PUNISHER_GPU_LEASE_PROGRAMS='private/test_evidence/owned_input_gpu_01/programs.bin'
build/gpu_lease_probe/RelWithDebInfo/gpu_lease_probe.exe --texture
```

Run from the project root with unrelated `PUNISHER_`/`RECOMP_` options cleared.
No new gameplay run or RenderDoc capture is needed for this feasibility gate.

Result (`private/test_evidence/gpu_lease_01`): reject integration. Both CTests
passed (7.25 s); 5,632,032 stream-output components passed the existing tolerance,
as did queued mutation/reset and stale negative controls. Warm total wall won
three of four pairs, failing the predeclared all-pairs gate. All four cold pairs
lost. Warm vertex uploads fell from22,118,016 to915,072 bytes per four sequences,
but that alone did not establish repeatable complete-cost benefit. No native run
or production behavior change was made. Keep all timing orders, including the
first warm loss; do not rerun the unchanged candidate to select a favorable result.
