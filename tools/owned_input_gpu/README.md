# Captured owned-input GPU experiment — rejected for integration

Standalone D3D11 vertex-program experiment. No runtime patches or root CMake
changes. Reuses the CPU prototype's split-source gathering, full-byte comparison,
immutable versions and remapped indices. Executes actual captured vertex programs
and constants, with a point geometry shader writing all seven float4 outputs.
This is not a frame replay: pixel/texture state, guest barriers, renderer draw
coalescing and original method/index preparation are excluded.

## Reproduction

Prepare a fresh private directory, then build separately:

```powershell
python tools/owned_input_gpu/prepare.py private/test_evidence/input_footprint_native_01/inputs.bin private/test_evidence/UNIQUE_GPU_RUN
cmake -S tools/owned_input_gpu -B build/owned_input_gpu -G "Visual Studio 17 2022" -A x64 -DWORKLOAD_DIR=ABSOLUTE_PRIVATE_RUN_PATH
cmake --build build/owned_input_gpu --config RelWithDebInfo --parallel 1 -- /nr:false
build/owned_input_gpu/RelWithDebInfo/owned_input_gpu.exe PRIVATE_WORKLOAD_BIN PRIVATE_PROGRAMS_BIN
```

Default baseline uses the native renderer's 16MiB allocation size and DISCARD
uploads. On the tested adapter this fails output equivalence, so default timing
is rejected. Do not silently substitute the diagnostic result for this baseline.
`PUNISHER_GPU_SMALL_VERTEX_BUFFER=1` selects a 1MiB baseline control (large enough
for every admitted draw). `PUNISHER_GPU_QUALIFY_ONLY=1` skips timing after controls.
`PUNISHER_GPU_DUMP=PRIVATE_PREFIX` retains both complete output arrays (~45MB).

For a focused RenderDoc capture, use the existing PUNISHER_RENDERDOC_DLL,
PUNISHER_RENDERDOC_OUTPUT and PUNISHER_RENDERDOC_TRIGGER variables (trigger file
must exist), plus PUNISHER_GPU_CAPTURE_MODE=0 or1. Load before device creation;
capture only eligible draw239. Capture mode now skips performance timing.
Commercial inputs/programs/captures must stay private.

## Results and limitations

Evidence: private/test_evidence/owned_input_gpu_01. Final report hashes source,
workload, executable/PDB and unchanged native executable; all six unfinished
file hashes match their prior receipt. No new native CTest or gameplay claim.

- CPU reconstruction passes 477 callbacks, 5,529,504 decoded bytes, 75,449 owned
  versions and 39,749 hits. Every lookup gathers and compares current bytes.
- Uninstrumented 16MiB baseline/candidate comparison fails first at point106745,
  draw239, before the program transition at draw332. Initial failures retained.
- Two focused RenderDoc captures total ~6MB. Both captured runs pass. Replay
  confirms corresponding baseline vertex data and candidate raw slots/indices.
  At the first uninstrumented failure, baseline t0.xy is the next vertex's
  position.xy, rather than its UV. This implicates baseline input delivery;
  it does not establish a native renderer defect or prove a driver root cause.
- The uninstrumented 1MiB control passes all 5,632,032 output components under
  the existing abs1e-4 + rel2e-5 tolerance, queued source mutation, borrowed-source
  mutation and completion-before-reset checks. A deliberately stale source is
  detected. The final qualification-only build repeats this pass.
- Four alternating cold pairs (eight sequences per row) with the 1MiB control:
  mean completed wall time 25.144ms reference vs27.9998ms candidate per477-callback
  sequence; candidate loses4/4. Artificial warm replay:25.1514 vs26.2410ms,
  candidate wins2/4. Cold payload falls5,529,504 ->1,810,776 bytes per sequence;
  that reduction does not yield an observed throughput benefit.

These are CPU submission-plus-completion wall intervals, not GPU timestamps or
frame times. Submission is nested inside total; thread CPU is separate and its
short Windows measurements are quantized. Timing includes ownership/gathering,
uploads, indices/constants, shader selection, draw calls and true EVENT completion.
Readback/comparison is outside timing. RenderDoc-instrumented timing rows from
earlier diagnostic revisions are retained but excluded from performance conclusions.

Close this candidate: no production integration and no FPS prediction. Retain the
16MiB discrepancy as a bounded fixture limitation; do not start another gameplay
route or weaken equivalence to make the prototype qualify. Reopen only with a
specific mechanism addressing measured complete-path costs, not fewer bytes alone.
