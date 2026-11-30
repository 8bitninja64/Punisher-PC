# HRTF filter comparison

This fixture uses the actual pinned xboxrecomp scalar filter as its reference
and `src/audio_hrtf.h` as the candidate. It requires no title data or sound
device. On Windows x64:

```
cmake -S tools/audio_hrtf_probe -B build/audio_hrtf_probe -G "Visual Studio 17 2022" -A x64
cmake --build build/audio_hrtf_probe --config RelWithDebInfo --parallel 2 -- /nr:false
build/audio_hrtf_probe/RelWithDebInfo/audio_hrtf_probe.exe
build/audio_hrtf_probe/RelWithDebInfo/audio_hrtf_probe.exe --broken
build/audio_hrtf_probe/RelWithDebInfo/audio_hrtf_probe.exe --time
```

Normal execution must return 0. The broken-coefficient control must return 1.
The main native build also registers these two cases in CTest's audio label.
Verification covers all 73 ring positions, both in-place and separate output,
169 delays from -42 to +42, random filter targets/history/input, parameter
decay into subnormals, silence, impulses, changing delays/targets and history
clearing. Every output float and all 1,092 filter-state bytes are compared.

Timing alternates reference/candidate three times for each of four cases.
It reports CPU wall time for 20,000 filter calls and a retained output checksum;
it is not game FPS. Do not run it concurrently with a game benchmark or build.

The candidate retains scalar tap accumulation order, smoothing arithmetic and
all tiny values. It uses four independent SSE products and avoids repeated
modulo operations. When one smoothing step leaves every parameter bit unchanged,
that recurrence is fixed for the rest of the call; the next call checks again.
The APU lock excludes concurrent target changes during a call. No FTZ/DAZ or
rounding-mode changes are made. Runtime patch 43 retains the original filter
as the default. `PUNISHER_HRTF_OPTIMIZED=1` selects the candidate;
`PUNISHER_HRTF_REFERENCE=1` overrides it. The benchmark exposes `--hrtf-reference`.
Offline acceptance is complete. The curve failure was traced to a separate
heap lookup defect and fixed. The corrected same-executable game pair completes
cleanly but shows no speed benefit (25.14 vs scalar 25.99 fps), so the candidate
stays opt-in. See docs/AUDIO_HRTF_PERFORMANCE.md; do not repeat without new evidence.
