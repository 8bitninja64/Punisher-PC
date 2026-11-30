# Actual GP execution in the native APU

## Default interactive backend — 2026-11-18

The normal launcher now selects the staged verified GP-JIT backend instead of
the legacy audio bypass. This promotes existing original-program execution; it
does not alter DSP arithmetic, add latency, hide underruns or introduce a new
backend. The identical DLL (ce39ed86...) and nativeb73 were used in the clean
900-frame active workload averaging33.752fps. Earlier exact original listener/
parameter comparisons and bus/output controls supply correctness evidence.

Staged-DLL replay now repeats662542 records/3056 frames/3129344 output words
against the retained movie trace: C and JIT outputs pass; deliberately zeroed
input fails both. C cycle counts differ as already documented; JIT matches the
recorded cycle counts. Four staging tests and eight launcher tests pass, including
missing/damaged backend rejection, non-overwrite, save preservation and crash
archives. Default/C/legacy preflight modes pass without a game launch or save copy.

`python scripts/stage_gp_backend.py PATH` installs a verified local DLL/receipt
under build/native/audio. Missing/damaged defaults stop explicitly. `--gp-jit`,
`--gp-dsp` and `--legacy-audio` are mutually exclusive overrides. Native executable,
original assets, saves and unfinished work are unchanged. No new FPS gain is
claimed; full audio fidelity, later EP relevance and the historical startup gap
remain open. No more startup run was performed solely for this promotion.
Evidence: default_gp_play_01 and default_gp_play_replay_01.

The earlier opt-in/default statements below describe historical gates and are
superseded by this launcher decision.

Follow-up: GP_JIT_V1_EVALUATION.md records a rejected isolated upstream upgrade.
Exact output passes, but cold-frame cost worsens; production backend unchanged.

## Cold-start timing audit (after d85a87b)

`replay_gp_trace.exe TRACE --timings NEW_CSV` (or `replay_gp_trace_dll.exe`)
records real frame/MMIO
call durations with QPC. The CSV must not exist. Validated recorded-bus file IO
is inside the timed call; CSV reporting is outside. No native runtime change.

Two retained traces, two fresh-process repeats and alternating C/JIT order give
eight exact bus/output passes. JIT frame medians are 107–112 us versus C
223–241 us, but cold JIT frames take 54.3–59.8 ms (C maxima 0.55–1.24 ms).
These are replay costs, not direct in-game compiler timing or frame rate.
Both slow frames have zero output. Two retained startup WAVs have first nonzero
samples at 23,296 and 14,496; both are silent through 12,000. Neither WAV belongs
to the movement/fire smoke containing the 42.8-ms starvation. Its audibility
and exact cause therefore remain unproven; no queue, latency or gain change.

Retained original `xemu_processors_01` reports GP reset=3, EP reset=0 at listener
entry before parameter transfer. This establishes no EP activity at that point,
not absence later in gameplay. Do not implement an unobserved EP path from it.

Six negative checks reject existing timing files, missing paths and zeroed input
on both backends. Evidence `private/test_evidence/gp_cold_timing_01` retains
exact probe binaries/symbols/source, CSVs, output hashes and PCM analysis.
Native executable remains 32a0ffda...; no further startup run is warranted now.

## Current bounded acceptance after c63e53e

The repaired 45-patch runtime completes gp_heap_fix_input_smoke_01: 600 intervals,
exit 0 at 140.156 s, no faults, fixture unchanged. Both fresh scene00002.bmp
(measurement capture) and scene00003.bmp show the expected Crackhouse room and
ammo 006 after two scripted shots. Movement/look inputs were delivered; the
final images alone do not independently quantify movement distance. No full
mission result. Exe a9d2b8eacdd03c6a46e04a2f4c7767ee6bea216508d365bf963ddd5aa43894c9.

All 132 host-audio windows retain the same single startup starvation (42.8 ms)
and underrun; no later starvation and zero refused audio blocks. Actual GP-JIT
and scalar HRTF were selected. Diagnostic 25.4742 fps is not comparable to quiet
timing. No further playthrough was used to seek a performance result.

`scripts/play_native.py --gp-jit PATH` now exposes the same receipt-verified
backend for interactive play; `--gp-dsp` selects the C interpreter. Defaults stay
unchanged. Eight launcher tests pass, including explicit selection, inherited
diagnostic removal, damaged DLL rejection, save preservation and crash evidence.
Both default and actual-GP `--check` preflights pass without creating saves or
launching. Full mission, broader audio fidelity and the startup gap remain open.

The original integration history follows.

The experimental `PUNISHER_GP_DSP=1` path runs the pinned xemu C DSP core with
the title's original bootstrap and all six effect programs. The existing native
runtime and D3D11 renderer remain in place. No generated game instructions or
original assets are changed. Default launch settings still use the previous
audio bypass pending output/performance acceptance.

The project adapter serializes GP CPU MMIO with the APU thread, resolves scratch
and FIFO physical pages through the existing alias resolver, and runs command
work even when the voice front end is stopped/trapped. Real execution disables
the compatibility doorbell acknowledgement. Bus errors and execution-budget
exhaustion stop explicitly. GP stereo monitoring follows xemu's processed front
pair; EP execution remains absent. This is not full audio-fidelity acceptance.

The first native attempt timed out because the old memory layout left GP as
ordinary RAM: no reset write reached the model. The corrected opt-in mapping
traps 0xFE830000–0xFE83FFFF too. A real guest-window fixture now exercises page
protection and 146 decoded VEH faults, including the same volatile scalar loop
used by translated GetEffectData. Legacy mapping is checked separately. No host
SIMD memcpy is introduced for MMIO.

Validation at this integration gate:

- Synthetic device transport: 53 assertions; omitted bootstrap fails four.
- Adapter: 39 assertions, three lifecycles, 1,503 real DSP frames and concurrent
  CPU reads/writes; compatibility acknowledgement remains disabled.
- Original complete graph: 64 frames, all 1,824 program words and 14 captured
  delay lengths exact; omitted command fails. MSVC and Clang produce identical
  2,216-byte GP state.
- Native startup completes in 7.156 seconds. Listener input, flag payload and
  all 264 converted parameter bytes match the original-title xemu capture.
  Replaying the old native capture fails in four coefficients and one flag word.
- Full native CTest: 69/69 pass, 112.63 seconds. Python benchmark/launcher/patch
  fixtures: 16/16 pass, 3.73 seconds.

The startup listener is muted, so matching it proves state-dependent conversion,
not audible reverb accuracy. Initial failed capture and offline verification-base
failures remain in private evidence. Native exe at this gate:
`f0cf5d5cf4de519bf3644b29f040642063c266c61bf572ced5e8fdc16db35075`.
The pre-integration exe, PDB and receipt are preserved under
`private/test_evidence/audio_gp_native_build_01/before`.

```powershell
python scripts/capture_audio_startup.py --name NEW_CAPTURE --gp-dsp
python scripts/compare_audio_capture.py --native private/test_evidence/NEW_CAPTURE --reference private/test_evidence/xemu_audio_capture_02 --output private/test_evidence/NEW_COMPARISON.json
ctest --test-dir build/native -C RelWithDebInfo -L audio --output-on-failure
```

`cmake/AudioGp.cmake` verifies the donor pin and unchanged DSP source tree, and
keeps donor assertions enabled. The unmodified core is now linked into the native
binary even while execution is opt-in. It carries **GPL-2.0-or-later** obligations;
it is not an MIT host-effect implementation. Device transport semantics derive
from LGPL xemu gp_ep.c, with attribution. Original notices remain in the donor;
license texts are retained as `third_party/xemu-{COPYING,COPYING.LIB,LICENSE}`.
No native binary or proprietary artifact has been published.

Evidence: `native_audio_gp_capture_02`, `audio_gp_capture_comparison_01.json`,
`audio_gp_capture_negative_01.json`, `audio_gp_mmio_tests_01.log`,
`audio_gp_full_ctest_01.log`, and `audio_gp_python_tests_01.log` under
`private/test_evidence`.

The same-binary quiet fixed-checkpoint comparison completed 300 intervals per
mode, with expected scenes and no faults: GP enabled 21.5815 fps versus disabled
26.4607 fps (about 18.4% lower). Means: 46.3359/37.7918 ms; p95:
58.1724/43.8168 ms. Earlier 33.48 fps is historical, not the matched control.
See `gp_dsp_comparison_01.json`. Keep execution opt-in and investigate faster
backends with offline full-graph workloads; do not repeat gameplay for diagnosis.
