# Fixed-function GPU feasibility probe

This isolated tool implements the current executor's fixed-function transform
and lighting contract in HLSL. It does not register a production drawing path.
The CPU oracle includes the actual `nv2a_pb_exec.c` in its test translation unit,
calls its static `ffp_vertex`, and reuses the existing hand-checked backend and
lighting fixtures. No title data or rewritten CPU reference is involved.

```powershell
cmake -S tools/fixed_function_probe -B build/fixed_function -G "Visual Studio 17 2022" -A x64
cmake --build build/fixed_function --config RelWithDebInfo --parallel 2 -- /nr:false
build/fixed_function/RelWithDebInfo/fixed_function_probe.exe tools/fixed_function_probe/fixed_function.hlsl
build/fixed_function/RelWithDebInfo/fixed_function_probe.exe tools/fixed_function_probe/fixed_function.hlsl --flip
```

The oracle snapshots actual method registers, composite matrix, viewport/AA,
decoded attributes, current weights and presence flags. Its 2,688 cases cover
all seven skin modes, normal/vertex-color/weight absence, current weights,
color-material settings, all light-kind values and slots, range/attenuation,
negative/zero/small homogeneous w, missing position and state changes between
cases. A second invocation exercises the optional normal-flip convention.

The shader preserves the current CPU contract, including implicit position w=1
for unskinned lighting, weighted normal w=0, material alpha and local/spot
treatment. This proves no additional original-hardware fidelity for that
existing contract. Input attribute decoding remains on the CPU.

## Numerical result

Evidence: private/test_evidence/fixed_function_gpu_01.

| Adapter / mode | Cases | Valid / rejected | Failed comparisons | Different quantized color bytes |
|---|---:|---:|---:|---:|
| Intel UHD / ordinary | 2,688 | 2,268 / 420 | 0 | 0 |
| RTX 3070 Laptop / ordinary | 2,688 | 2,268 / 420 | 0 | 0 |
| RTX 3070 Laptop / normal flip | 2,688 | 2,268 / 420 | 0 | 0 |

Maximum absolute float difference is 1.90734863281e-6; maximum scaled difference
on NVIDIA is 2.38418579102e-7. The comparison requires finite output and
`abs(cpu-gpu) <= 2e-5 * max(1,abs(cpu))`; validity and color-byte quantization
match exactly. This is numerical agreement, not bit-identical float output.
No nonfinite-input behavior has been qualified.

A private shader mutation adds one pixel to x and correctly fails all 2,268
valid cases (exit 1). The reference shader has no failures. Exact executables,
PDBs, fixture extracts and relevant sources/hashes are archived. The initial
default-device run selected Intel; the final probe uses the renderer's existing
largest-dedicated-memory hardware selection and selects NVIDIA.

Retained failures: the first build exposed a static name collision between the
test backend and executor; an initial rename targeted the wrong fixture name,
then the actual `s_backend` collision was isolated. The first shader compile
rejected the reserved identifier `matrix`; the loop variable is now `slot`.
No production source was changed to make this probe compile or pass.

## Remaining integration gates

- This test's 8,448-byte case record deliberately duplicates state for independent
  cases. Production must share state per draw; this is not a transport proposal.
- The CPU aborts an entire batch if any vertex transform fails. A vertex shader
  dropping only the affected triangle is a behavior change. Preserve that
  rejection contract or separately verify a correction before integration.
- Validate real drawing through the existing near/eye-plane clipping and depth
  path, including partial triangles and ordinary/resident interleaving. Apply AA
  exactly once: these fixed-function outputs already include it.
- Preserve borrowed-input ownership, per-draw state mutations, texture-coordinate
  fallback, color defaults and unsupported fog/state fallback.
- Measure actual resident submission for small and large batches, including
  state upload cost, before spending another bounded title comparison. The
  compute dispatch and readback here serve validation only; they are not a
  production round-trip design or speed claim.

The accepted native executable remains 7df2b33a... with 47 patches and 87 passing
native regressions. This tool has not changed normal play.

## Prepared-position and archived-output drawing extension

The corpus now includes a second half using `preflight.h`: CPU weighted position
and exact projection w are passed to the GPU; normal/lighting/projection xyz
remain in HLSL. `--dump PREFIX` exclusively creates inputs/CPU/GPU binary files.
`test_fixed_render inputs.bin cpu.bin gpu.bin` propagates the prepared results
through the production resident clipper and depth path. It does not yet execute
a live fixed-function vertex shader. Coverage uses enlarged synthetic triangles;
depth checks use mixed CPU/resident draws and a CPU control.

Final evidence: private/test_evidence/fixed_function_preflight_02/report.json.
Both normal modes pass 5,376 cases (4,424 valid, 952 rejected), exact prepared w
and color bytes. Threshold fixtures increase maximum absolute depth error to
0.25 at 4,000,000; w there is below the clipper floor. Scaled error stays
2.38418579102e-7. Each draw test passes 735 triangles, 557 nonempty, 161 rejected
batches (7 mixed validity), 14 eye and 7 near crossings, and 630 depth cases.
A depth+1 mutation fails with 710,628 differing depth pixels. Initial expanded
corpus _01 and all exact binaries/inputs/sources remain archived. No game run.

## Live handoff

`test_fixed_render inputs.bin cpu.bin --live` now exercises the production
fixed-function vertex shader directly. `test_fixed_submission` drives the actual
executor and renderer without title data; `--broken` is its required wrong-position
control and `--bench` measures submission plus completion. Tests explicitly use
a zero cutoff for small correctness cases; the optional game consumer uses
256 decoded vertices and 768 indices. See docs/RESIDENT_FIXED_FUNCTION.md.
