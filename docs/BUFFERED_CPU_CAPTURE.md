# Bounded GPU-worker stack capture

The previous 5-Hz sampler produced too few rendering-worker samples to choose
the next optimization confidently. The optional buffered capture observes the
thread that calls the renderer's benchmark flip callback. It starts only at the
measurement trigger and stops before benchmark CSV output and controlled exit.
Ordinary play and benchmarks without `--sample-buffered` allocate no sampler
storage and create no sampling thread.

The helper preallocates sample storage and pins the existing PE module inventory
before collection. It briefly suspends the selected thread, reads its context,
unwinds using the pinned static PE tables and resumes it before CPU-time queries
or output. It avoids loader/dynamic-function-table lookup while suspended. An
unknown JIT address terminates the stack explicitly; no guessed JIT unwinding.
The maximum is 32 frames per sample and 4,096 attempts at a requested 8-ms
interval. Windows scheduling determines the actual interval. All samples remain
in memory until collection ends. Evidence output refuses to overwrite a file.

These are wall-time samples, including waits. They are not CPU utilization
percentages or a quiet FPS comparison. Suspension time and helper CPU time are
reported separately; they do not account for every possible perturbation.

## Commands

```powershell
python -m unittest discover -s tests -p test_cpu_capture.py -v
python scripts/benchmark_checkpoint.py --name UNIQUE --frames 600 --resident --compact-inputs --protection-leases --unpaused --gp-jit private/test_evidence/gp_jit_dll_01/punisher_gp_jit.dll --hrtf-reference --sample-buffered
python scripts/summarize_cpu_capture.py --capture private/test_evidence/UNIQUE/cpu_capture.json --manifest private/test_evidence/UNIQUE/report.json --output private/test_evidence/UNIQUE/cpu_summary.json
```

Do not run builds, tests or another game concurrently with the title capture.
Review the report's measurement image separately. The offline summary verifies
the exact executable and PDB hashes both before and after LLVM symbolization;
retain those binaries before a rebuild. External modules remain module+offset,
without downloading debug symbols. First-application-frame counts identify
which project call sites lead into those modules, not time executing that code.

## Control evidence

`cpu_capture_probe_01/controls.log` passes the fixture's two known hot functions,
no output while collection is active, capped attempts, disabled mode, bad output
path, overwrite refusal, resumed execution, wrong-build rejection and malformed
clock rejection. The complete Python control test passes in 2.179 seconds.
The six existing checkpoint harness tests pass in 0.710 seconds.

The accepted compact performance executable/PDB/receipt are preserved under
`cpu_capture_probe_01/before`. Its SHA-256 is
`9d22c4252a3724103c0f0dd5ecfea46572e7f7a5b0abc07ae750bf5476c87078`.
The diagnostic build SHA-256 is
`cbfb94f390061d5205aa34bf406ba76aa995c6f2c991b8787b258c9bfe99cbf7`;
PDB `15dc9c0f87b39977b2e034e510ea04a5b072d1dafb56afc3deb96db74e9aba17`.
There are still 46 framework patches. No renderer optimization is added here.
The full native suite passes 85/85 in 136.84 seconds with sampling disabled.

The final Python controls also resolve a relocated exact executable/PDB archive
and require the same function counts. `--executable ARCHIVED_EXE` keeps the
original manifest's captured module identity while reading symbols from that
verified copy. A separate count reports stacks reaching the 32-frame limit.

## Compact-path diagnostic result

`compact_buffered_profile_01` completes 600 intervals, exit 0 after 130.328 s,
no faults and unchanged fixture. The reviewed fresh scene00003 shows the
expected unpaused Crackhouse room, score 0002276 and ammo 008. This is one
stationary diagnostic window, not a playthrough or new quiet FPS result.
The exact measured binary/PDB/receipt are retained in its `measured_build`.

The capture contains 2,368 samples over 19,833.0525 ms, median interval 8.4895 ms,
zero failed attempts, one truncated unwind and no depth-limit stacks. The sample
cap was not reached. The suspend/context/unwind/resume sections total 129.6992 ms
(0.654% of the window); helper CPU totals 62.5 ms. Other perturbations are not
measured. Worker CPU delta is 18,140.625 ms. Archive-based symbolization agrees.

| First project frame | Samples | Interpretation |
|---|---:|---|
| Renderer::upload_vertices | 309 | 238 stack frames at D3D11 Map call site |
| Renderer::sync | 285 | 284 stack frames at completion Flush/GetData loop |
| fetch_attr | 195 | Direct execution, repeated decoding/bounds/defaults |
| nv2a_pb_exec_method | 149 | Includes external callees |
| kernel_clock_ms | 126 | Closed polling experiment remains closed |
| lit_color | 114 | Direct fixed-function lighting execution |
| try_program_backend | 92 | Resident input assembly |
| Renderer::sample | 90 | Texture lookup/validation and external callees |
| nv2a_skin_transform | 79 | Existing SIMD math, no prepared-matrix integration |

Counts are wall-time stacks, not proportional instruction or CPU utilization
measurements. There is no claim that all time below a project frame executes
inside it. Next test attribute decoding offline with exact format, bounds,
default-value and bit-pattern controls. Do not retime closed upload-ring or
polling variants based only on their remaining presence in this profile.
