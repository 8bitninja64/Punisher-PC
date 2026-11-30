# Offline audio coverage and remaining DSP gap

Ten pinned xboxrecomp fixtures are now registered in the native CTest project.
They build against the actual runtime implementation or include it with explicit
test dependencies. No commercial input or physical audio device is required;
the physical-address fixture uses the upstream synthetic conformance XBE.

| Coverage | Fixture |
|---|---|
| ADPCM reserved/header/index/short-block handling | audio_adpcm_decode |
| Higher mix bins reach stereo output; two-bin negative control | audio_mixdown_all, audio_mixdown_two_bins |
| Interrupt latching, acknowledgement and masking | audio_irq |
| Repeated initialization/shutdown and reset state | audio_lifecycle |
| Doorbell address/reset-gate model | audio_dsp_ack |
| Heap/contiguous audio-page aliases and freeing | audio_physical_alias |
| Stereo EEPROM setting | audio_eeprom_setting |
| Voice locks, wide ADPCM blocks, gain ramps, binaural channel routing | audio_apu_vp |
| XAudio2 queue lifetime, errors and pacing with fake COM objects | audio_xaudio2 |

All ten pass in 0.48 seconds. The previously run 52-test native suite remains
unchanged, making 62 registered tests; no new full 62-test run is claimed.
The native game executable remains byte-identical. The new checks have a 30-second
per-test timeout and `audio`/`offline` labels. Reproduce with:

```powershell
ctest --test-dir build/native -C RelWithDebInfo -L audio --output-on-failure
```

Evidence: `private/test_evidence/audio_coverage_{configure,build,tests}.log`.
These tests establish model contracts, not hardware-identical sound. Previous
in-game zero-underrun accounting remains a separate, limited observation.

Inspection of `external/xboxrecomp/src/apu/apu_dsp.c` identifies a concrete gap:
GP effects and EP program execution are bypassed. The current frame function
mixes bins directly to stereo and reports zero DSP cycles. Doorbell-ack tests
therefore verify the existing compatibility model, not execution of the original
audio DSP program. Full reverb/effects fidelity is unimplemented, not merely
unlistened-to.

xemu v0.8.139 at commit `aa54c34cae1c09410d74c69a44210a9867fe2d16` has a C DSP
interpreter alongside its JIT backend. It is a candidate for an isolated reference
probe before any runtime change. The interpreter files carry GPL-2.0-or-later
notices; this is distinct from the current APU files' LGPL notices. No DSP donor
code has been linked into the native game by this test-coverage change.
See [xemu DSP sources](https://github.com/xemu-project/xemu/tree/aa54c34cae1c09410d74c69a44210a9867fe2d16/hw/xbox/mcpx/apu/dsp).
