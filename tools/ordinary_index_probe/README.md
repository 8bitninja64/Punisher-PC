# Ordinary indexed transport experiment

Rejected for native integration. Draw-local exact deduplication saves payload but
loses completed submission time in every warmed pair. Production is unchanged.

The input is the twelve largest ordinary triangle-list draws from the retained
historical e4c310ce RenderDoc frame. Exported vertex bytes stay private. The
exporter selects 22,665 of 57,786 ordinary vertices (39.22%), with 5,686 exact
unique 128-byte records. Candidate payload including uint32 indices is 818,468
bytes versus 2,901,120 reference bytes. No cross-draw state or memory reuse occurs.

The C++ probe hashes position bytes as lookup hints and compares all 128 bytes
before merging. CPU expansion matches every original record. A D3D11 integer
identity vertex shader and stream output compare the complete expanded GPU
stream for both paths, including position collisions, distinct attributes,
signed-zero/NaN payloads and a changed input. Triangle-list order is unchanged.
Both correctness gates pass on NVIDIA vendor4318/device9373 (RTX3070).

Timing includes fresh deduplication for every draw, WRITE_DISCARD vertex uploads,
candidate index uploads, bindings, Draw/DrawIndexed and a real event-query
completion per twelve-draw sequence. Eight orders are reference/candidate/
candidate/reference repeated twice; each has 256 sequences after sixteen
alternating warmup sequences. No captures or output readbacks occur in timing.

| Warmed order | Path | Completed wall /256 sequences (ms) |
| --- | --- | ---: |
| 0 | Reference |106.1896|
| 1 | Indexed |130.5376|
| 2 | Indexed |135.7979|
| 3 | Reference |109.4842|
| 4 | Reference |111.3474|
| 5 | Indexed |139.6140|
| 6 | Indexed |142.0232|
| 7 | Reference |114.9720|

Median per-sequence wall is 0.4313ms reference versus 0.5379ms indexed, about
24.7% slower. Thread CPU counters are coarse GetThreadTimes values (109.375ms
reference,125ms indexed per warmed block), not additional wall time. Initial
64-sequence results contain a325ms first-use reference outlier; retain them but
do not use that startup row to claim a candidate gain.

This is an offline transport rejection, not a native frame-time result. Integer
identity/stream-output work is different from original shaders and rasterization;
textures, clipping, render state, mixed resident traffic and real completion
cadence are not replayed. No claim is made that all indexed approaches lose.
In particular, preserving original indices upstream would be a different design
and must handle clipping, per-vertex outputs and existing ownership boundaries.
Do not add a downstream hash pass or change buffer policy from payload counts.

## Reproduce

Run from the project root. Inside qrenderdoc1.47, run
`tools/renderdoc_ordinary_reuse.py` with `PUNISHER_REPLAY_CONFIG` naming JSON keys
`capture`, `output`, and optional `vertex_export`. Export requires a new private
directory. Config/receipts and failed compatibility attempts are retained in
`private/test_evidence/ordinary_index_transport_01` through `_03`; successful
data and final warmed executable/source receipts are in `_03` and `_03/warmed`.

```powershell
cmake -S tools/ordinary_index_probe -B build/ordinary_index_probe -G 'Visual Studio 17 2022' -A x64
cmake --build build/ordinary_index_probe --config Release --parallel 2
build/ordinary_index_probe/Release/ordinary_index_probe.exe private/test_evidence/ordinary_index_transport_03/vertices
```

Use a bounded process runner (60 seconds in the retained run). The executable
requires exactly twelve aligned bounded files, checks D3D errors and bounds
every completion wait to ten seconds. It never opens the game or save files.
