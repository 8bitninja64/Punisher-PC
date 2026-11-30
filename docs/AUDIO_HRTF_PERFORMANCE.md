# HRTF performance — 2026-11-18

Follow-up after 8293615: scalar HRTF reproduces the curve failure. A hardware
watch identifies a GP write misrouted by empty heap records; the exact store
and offline reproduction establish that separate cause. Patch 45 fixes it.
The corrected executable 40594b7bdf07052e838d7806a10d4dd01dba2332d9d6ef40b426f03202ad96d3
passes 80/80 native tests and the scalar 600-interval scene at 25.9896 fps,
with no faults. The same-executable optimized-HRTF comparison also completes
600 intervals cleanly at 25.1408 fps, mean 39.7760 ms and p95 48.5043 ms.
Scalar mean/p95 are 38.4769/44.7171 ms. Total process CPU is 53,578.125 versus
52,796.875 ms (+1.48%); FPS is -3.27%. Both fresh captures show the expected
room but different idle poses; no inter-run pixel identity is claimed. Logs
confirm the intended scalar/SIMD dispatch, same JIT and unchanged fixture.
Evidence: heap_name_reference_unpaused_01, heap_name_hrtf_unpaused_01 and
heap_name_hrtf_pair.json. This pair shows no game-level benefit; leave the
candidate opt-in and move on without another pair. It is not a statistical
claim that the filter necessarily slows every workload.
See HEAP_NAME_CORRUPTION.md. Earlier unresolved-cause statements below are
historical; bounded execution is now accepted, a game speedup is not.

After checkpoint 73f131a, a single fixed-scene diagnostic run localizes a
substantial audio cost to HRTF filtering. No level was replayed manually.

## Attribution

`strict_profile_01` uses exe
1e82bbbba2ab70e3ecea67b8db55aad81694d94e69f9121e9ba671bfc3ffe4b4 and
the unchanged GP JIT. It completes 300 intervals, exit 0, unchanged fixture,
no faults. Its fresh screenshot shows the expected unpaused Crackhouse room,
score 0002276 and ammo 008; the separate visual acceptance records its hash.
Its 21.99-fps timing includes sampling and diagnostics and is not a quiet
throughput comparison.

The last two complete thread snapshots span roughly ten seconds. They show
9,265.625 ms GPU-worker CPU, 8,968.75 ms APU CPU, and 6,562.5 ms game CPU.
Both APU stacks land inside `hrtf_filter_process`, through `voice_process`
and `mcpx_apu_frame_thread`. This establishes a useful optimization target;
it does not by itself prove why the earlier different build was faster.
`scripts/summarize_checkpoint_profile.py` reproduces the retained summary.

## Offline result

The existing filter performs signed modulo for every convolution tap and
smooths all parameters on every sample, including after they have reached a
floating-point fixed point. A synthetic decaying-coefficient case is over
twenty times slower than ordinary values in the original filter. Do not infer
that the live filter necessarily has those same subnormal coefficients.

The candidate in `src/audio_hrtf.h` preserves tap order and arithmetic. It
uses four independent SSE products, circular-index increments, and skips the
remaining smoothing steps within a call only after observing bit-identical
input/output parameters. It preserves subnormals and does not alter MXCSR.
The filter remains active for all voices selected by the existing VP.

The differential fixture passes 28,770 cases: 1,841,280 output floats plus
all 1,092 state bytes per case. A changed-coefficient control fails. Ring
positions, delay limits, in-place output, evolving targets and subnormal decay
are covered. The updated native fixture also changes targets and clears history
during the long-running decay case. See tools/audio_hrtf_probe/README.md.

Median times for 20,000 calls in hrtf_probe_01/timing_03.jsonl:

| Case | Scalar ms | Candidate ms | Ratio |
| --- | ---: | ---: | ---: |
| Integer delay | 64.9543 | 42.7548 | 1.52x |
| Fractional delay | 100.3281 | 38.4457 | 2.61x |
| Settled parameters | 94.1445 | 38.0270 | 2.48x |
| Decaying coefficients | 2237.3760 | 479.4636 | 4.67x |

The initial ring-only prototype and its timings remain in the same evidence
directory. Its decay improvement was small, motivating exact SIMD products and
fixed-point reuse rather than clamping quiet audio to zero. The first isolated
build failed for a missing SDK include directory; build_02.log resolves that.

## Native integration

Reviewed patch 43 changes only the VP filter dispatch behind the project build
definition. The candidate requires `PUNISHER_HRTF_OPTIMIZED=1`;
`PUNISHER_HRTF_REFERENCE=1` overrides it. Scalar remains the default.
HRTF enablement, voice selection and GP opt-in policy are unchanged.

The first integration build (8279f896a84393b2587d2b495e5ba239a26c34648d56419c296bd1d0361041a6)
defaulted to the candidate and retained a same-executable scalar switch.
The scalar control completes 300 intervals at 22.6244 fps, with the expected
inspected scene, exit 0, unchanged fixture and no faults. The candidate reaches
the expected room but crashes before measurement starts. No candidate FPS is
accepted. The fault is an invalid pointer/count in guest curve lookup 00020B80;
causality is unknown. It is distinct from the historical TLS failure. Ghidra
confirms the original lookup/caller and provides no basis for a success stub.
The failed build, matching symbols and receipt are preserved. No repeated run
was made to seek the failure. See CRASH_EVIDENCE.md.

Current opt-in build: hrtf_native_build_01/build_optin.log, exe
6ae8fa9cdd85e290af977d5326f74743734dd539a04b751a5a15afe4a2a95497.
All 26 affected audio/DSP/crash tests pass (1.55 seconds), plus six benchmark
Python tests (0.667 seconds). The latter include a real synthetic child fault
and full-memory dump/build preservation. Full expanded 77-case native suite
has not been rerun; the preceding full 72-case suite passed.

Evidence: strict_profile_01, hrtf_probe_01, hrtf_native_build_01,
hrtf_reference_unpaused_01, hrtf_candidate_unpaused_01 under private/test_evidence.
Offline numerical/performance acceptance does not establish game performance
or explain the new fault. Leave the candidate opt-in until that gate passes.
