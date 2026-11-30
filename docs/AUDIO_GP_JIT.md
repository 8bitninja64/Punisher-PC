# Verified GP JIT path

The same pinned xemu revision uses dsp56300 v0.1.3, now hosted at
[xemu-project/dsp56300](https://github.com/xemu-project/dsp56300/releases/tag/v0.1.3).
Its tag resolves to commit `bde7c233a447d32d558c48cb4438e1425fe0bbcc`. The official
x86_64 Windows GNU archive SHA-256 is
`ff031c6daf89f4c2c78a5943920bf483b044e8ec805feaf1efe32c80f991b09c`.
The archive is verified and extracted under `_Tools/dsp56300-0.1.3`; original
notices and a file-hash receipt are retained there. No Rust installation was needed.

The unchanged xemu `dsp_jit.c` connects its actual DMA/register implementation
to this library. The native game continues to use the existing Windows runtime
and renderer. Only the subordinate audio DSP backend changes when requested.

Offline acceptance (`gp_backends_02`): each backend runs 5,000 impulse frames and
5,000 deterministic noise frames of the original complete six-effect graph.
Every output word (10,240,000 total), complete X/Y memory, 2 MiB scratch and reverb
state compare byte for byte. Code upload and delay-size checks pass. Both backends
pass 53 transport assertions and both omitted-bootstrap controls fail four.
The JIT is 1.56–1.60 times faster than the GCC C interpreter in these fixtures.

The separately built DLL exports one versioned C API. Allocations stay inside
the module; the host supplies physical-memory/register callbacks. Actual MSVC
callers produce the same complete byte traces as GCC. In `gp_jit_boundary_01`,
MSVC C takes 1,218/1,220 ms for the two 5,000-frame cases; the DLL takes 532/549 ms,
about 2.2 times faster. Times include input/output-buffer copies and cold JIT work;
they are not game FPS or audible-equivalence results.

Native adapter tests exercise three repeated create/destroy cycles, concurrent
CPU MMIO with frames and real protected guest-window faults through the loaded
DLL. Both pass. `native_audio_jit_capture_01` completes in 7.391 seconds with
the real JIT selected, synthetic acknowledgement disabled, and the listener,
flag payload and all 264 parameter bytes exactly matching xemu. The startup
listener remains muted. Default play settings remain unchanged.

Reproduce with new private evidence names:

```powershell
python scripts/probe_gp_backends.py --name NEW_BACKENDS --prepared private/test_evidence/title_gp_bootstrap_verified_02 --reference private/test_evidence/xemu_audio_capture_02
python scripts/build_gp_jit.py --name NEW_DLL
cmake --build build/native --config RelWithDebInfo --target probe_title_gp probe_title_gp_dll --parallel 2 -- /nr:false
python scripts/verify_gp_dll.py --name NEW_BOUNDARY --dll private/test_evidence/NEW_DLL/punisher_gp_jit.dll --reference private/test_evidence/NEW_BACKENDS
python scripts/capture_audio_startup.py --name NEW_CAPTURE --gp-jit private/test_evidence/NEW_DLL/punisher_gp_jit.dll
```

`--gp-jit` validates the DLL against its successful build receipt and pinned
release before selecting `PUNISHER_GP_DSP=1` and an absolute `PUNISHER_GP_DLL` path.
The adapter checks the API version/size and callbacks; an incompatible module
stops explicitly. The original C core remains available as the reference.

The dsp56300 library is MIT; its license and dependency notices are retained in
third_party. The xemu wrapper/interpreter and project GP transport still carry
their GPL provenance. A DLL boundary does not erase those obligations. No binary
or proprietary game-derived artifact has been published.

Current native exe: `b6c6d106a20b130aa3bbdc4b8fd40d2d913b7bbac4887a455647ad9a31be7b3e`.
Validated DLL: `ce39ed86ee9dd52a13bb87aac1cb673688be20cb9f052d5d2785a0a7b468c649`.
Previous native executable and symbols remain under
`private/test_evidence/gp_jit_native_build_01/before`.
Full default native regression passes 69/69 in 108.56 seconds; 16 Python tests
pass in 3.22 seconds. `gp_jit_unpaused_01` completes the fixed 300-interval
checkpoint at 27.1028 fps (mean 36.8965 ms, p95 42.5038), exit 0, no faults and
unchanged fixture. Its measurement capture `scene00002.bmp` shows the expected
unpaused room, Frank, score 0002276 and pistol ammo 008. A separate visual
acceptance receipt records that inspection without editing the original report.

The preceding C GP run is 21.5815 fps, and the preceding legacy control 26.4607.
The JIT run uses the new optional-loader executable, so this is not a
same-executable comparison. The exact offline boundary comparisons establish
the optimization independently. Output routing, EP and full audible fidelity
still need acceptance; normal play settings remain unchanged.
