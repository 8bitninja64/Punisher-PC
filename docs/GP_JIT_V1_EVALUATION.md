# GP JIT v1.0.0 evaluation: rejected for startup

The original v0.1.3 backend remains selected. The isolated v1.0.0 candidate
matches the retained traces but increases cold-frame wall time in every pair.
No native source, runtime setting, queue depth, sample latency or error gate changed.

## Why this experiment

The pinned adapter invokes JIT execution from `punisher_gp_frame`
(`src/audio_gp_transport.c`), including real scratch/FIFO DMA callbacks.
The v0.1.3 [JIT source](https://github.com/xemu-project/dsp56300/blob/bde7c233a447d32d558c48cb4438e1425fe0bbcc/crates/emu/src/jit.rs)
compiles blocks on cache misses in its run loop. Its public C API has no
compile-only/prewarm operation. Extra warmup DSP frames would perform real
peripheral/bus side effects and cannot be discarded as harmless silence.

The official [v1.0.0 release](https://github.com/xemu-project/dsp56300/releases/tag/v1.0.0),
commit aab3649fc452daf03da8b5e36fdc0c308d874101, adds compilation counters,
content-cache reuse and bulk memory APIs. The existing adapter compiles against
its C API. This provided a narrow reason to evaluate it, not to upgrade by default.
The official Windows GNU archive SHA-256 is
6ec091d3e4b6e6e6276b474c852736449d7f538a1f8826a89e3cb6e787bc5ac6,
verified against release metadata before extraction. Download, licenses, exact
commands and generated diagnostic adapter copies are retained privately.
The unchanged xemu donor stays aa54c34cae1c09410d74c69a44210a9867fe2d16.

## Paired results

`scripts/compare_gp_replay_timing.py` runs two existing traces in reference /
candidate then candidate / reference order, in fresh processes with a 30-second
cap per replay. Every recorded read, write, return and output byte must match.
Timing covers the GP call including validated recorded bus IO; CSV writes happen
after the interval. These are CPU wall durations, not live audio scheduling or FPS.

Predeclared gate: candidate worst-frame wall <=90% and total frame wall <=102%
of reference, in both orders on each trace, with exact replay success throughout.

| Trace/order | v0.1.3 median / max | v1.0.0 median / max | Candidate total/reference | Gate |
| --- | ---: | ---: | ---: | --- |
| 0 forward | 109.1 us / 54.598 ms | 89.8 us / 97.289 ms | 0.918 | Fail |
| 0 reverse | 109.0 us / 55.198 ms | 89.5 us / 97.122 ms | 0.973 | Fail |
| 1 forward | 105.6 us / 55.774 ms | 85.7 us / 95.964 ms | 0.977 | Fail |
| 1 reverse | 104.7 us / 52.039 ms | 86.8 us / 93.906 ms | 0.993 | Fail |

All eight exact replays pass. Candidate worst frames regress 1.72--1.80x;
median and total improvements do not satisfy the startup objective. The first
exploratory candidate run also passed exact replay but took 116.937 ms cold;
it is retained separately, not mixed into the paired table.

A separate buffered per-frame compile diagnostic (different DLL hash) replays
trace 0 exactly. Frame 1: 7.818 ms wall, 20 compiles / 7.748 ms reported compile
time. Frame 2: 99.204 ms wall, 287 compiles / 98.712 ms compile time. Compile time
is nested inside frame wall and must not be added to it. No further frame
compilations are recorded in this trace. This identifies cold compilation in
the candidate; it does not directly measure old-backend compile time, prove the
cause of the earlier 42.8-ms live starvation, or establish audible disruption.

## Reproduction and preservation

Evidence directories: `private/test_evidence/gp_jit_v1_01` (download, standalone
build/profile scripts, copied adapters, DLLs, source/library identities) and
`gp_jit_v1_compare_01` (commands, exact outputs, timing CSVs and report).

```powershell
python scripts/compare_gp_replay_timing.py --reference private/test_evidence/gp_jit_dll_01/punisher_gp_jit.dll --candidate private/test_evidence/gp_jit_v1_01/candidate.dll --trace private/test_evidence/gp_trace_fixture_01/trace.bin --trace private/test_evidence/native_movie_pcm_strict_01/gp_trace.bin --name NEW_COMPARISON
```

Exit zero means the bounded measurement completed, not that its promotion gate
passed; inspect `gate_passed`. Existing evidence directories are never overwritten.
No assets, partitions, saves or native executable were copied or changed.
All six unfinished hashes match; native remains 2d291147... .

## Decision

Keep the established backend. Do not rerun this upgrade or pretend speculative
DSP execution is compile-only warmup. A future compile-only facility must preserve
all DSP/memory/DMA state, invalidate correctly on program mutation and demonstrate
benefit before live integration. Bulk APIs are not exercised by the current adapter
and receive no speedup claim here.

The remaining performance attribution gap is live GPU execution versus command
submission/driver wall. Retained RenderDoc replay duration is not that measurement.
Next implement bounded, opt-in timestamp collection and verify it offline before
considering one current-build capture. Preserve exact completion and avoid adding
blocking query waits merely to collect timings.
