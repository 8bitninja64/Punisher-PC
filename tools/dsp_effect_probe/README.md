# Title DSP image and native-effect comparison

This separate private executable compiles the pinned XboxXBERecomp image decoder
and host effects, plus the pinned xemu C interpreter. No game runtime changes or
game launch are involved. All decoded title bytes stay in ignored private evidence.

```powershell
python scripts/probe_dsp_effect_image.py --name NEW_EVIDENCE_NAME --compare-crosstalk
```

Pins: XboxXBERecomp `cc9edda3a821a4204dc28783f429b88a27ade4f9` (MIT), xemu
`aa54c34cae1c09410d74c69a44210a9867fe2d16` (interpreter GPL-2.0-or-later).
Both donors remain unchanged, with their original license notices. Host headers
supply logging and bounded state-memory reads; effect math and decoding use the
actual SDK source. The combined executable is a private reference tool, not part
of the native game distribution. See the respective donor LICENSE/source notices.

The private 16,796-byte pun_dspfx.bin contains six effects: recognized reverb and
crosstalk, plus four instances of one program not reproduced by the SDK. Each
decoded dword fits 24 bits, and recognized code hashes match the donor. The
descriptor offsets are from the donor's 5849 layout; no original asset is changed.

For crosstalk, the fixture loads exact decoded bytes and initial state, supplies
32-sample mix-bin blocks, and runs actual DSP instructions. It adds a caller and
an RTS *after* the image: effects normally fall through into the next graph node.
The first bounded attempt lacked this graph terminator; retained disassembly
established the fallthrough before correcting the fixture. Every call is bounded
by 100,000 instructions and rejects unexpected peripheral accesses or code escape.

The project integer candidate in src/audio_crosstalk.c reproduces DSP accumulator
precision, arithmetic truncation and saturation. It currently remains offline-only.
The image's actual routing is tested: inputs 6/7/8/9, outputs 0/1/4/5. Ten cases
cover impulses, deterministic full-range noise, sustained signals, nonempty
output bins, and crosstalk on/off over 32 consecutive frames each. All 40,960
output samples and 16,000 internal-state values match the interpreter exactly.
An automatically run bypass control exits 2 with 50,732 output/state mismatches.

The SDK's float implementation differs by up to 30 sample units with initially
empty output bins. Nonempty output bins reveal a larger clipping-order difference
(up to 2,003,320 units in these synthetic cases): it clamps the crossfed signal
before adding the existing output, while the DSP retains the full accumulator
until the final memory write. This is not an observed in-game audible defect.

Evidence: private/test_evidence/punisher_dsp_crosstalk_integer_02. Source hashes,
private artifact hashes, commands, normal and negative-control results are saved.
Optional --trace retains up to 6,000 private instruction-disassembly lines.

Remaining gates: dynamic flag/routing/state updates, reverb and the four remaining
programs, title call bindings and actual voice-to-effect integration. These results
do not claim hardware parity, complete audio fidelity, game integration or FPS gain.

The reference now uses xemu's actual C wrapper/peripheral/DMA path with a bounded
512-KiB synthetic scratch region. Crosstalk remains exact with the same failing
bypass control (`punisher_dsp_effect_transport_01`). The actual reverb image also
executes: 1,024 frames / 32,768 samples per channel, 6,362,559 instructions,
31,899 scratch reads, 14,386 writes, and 32,000 nonzero output samples. This uses
the image's initial state and zeroed scratch/working memory, not a captured game
listener preset. Evidence: `punisher_dsp_reverb_initial_01`. No comparison with
the SDK's reverb implementation or native integration is claimed yet.

The strict follow-up, `punisher_dsp_reverb_strict_01`, rejects unsupported
peripheral accesses before forwarding known registers to xemu. It reproduces
the same reverb result and the exact crosstalk/state comparison. The interpreter
plus fixture handling takes 126.316 ms for 682.667 ms of synthesized audio in
this one run during a native build. Each output channel is nonzero (8,920 / 8,404 /
7,692 / 6,984 samples). This is a reference-tool cost, not a native FPS prediction.

`--execute-reverb` runs this impulse fixture and saves four-channel signed 24-bit
samples in 32-bit little-endian containers. `--reverb-state PRIVATE_STATE_FILE`
supplies a captured state block of the same size. New runs report wall time for
the interpreter plus fixture memory/output handling; it is not whole-game timing.

`--reverb-listener PRIVATE_48_BYTE_FILE` additionally runs the pinned SDK host
reverb with the matching listener and writes both outputs and error statistics.
Integer listener fields are converted numerically, not reinterpreted as floats.
All histories/scratch start at zero, and converted parameters are applied before
the first frame; this is an explicit synthetic initial condition.

After the original converter was validated against native/xemu captures, an
unmuted synthetic preset was converted by those original functions. Replay
`punisher_dsp_reverb_compare_02` produces 32,610 nonzero reference samples and
compares 131,072 samples: 45,724 differ by over one 24-bit unit; maximum error
13,853.6, RMS 112.274 units. SDK host reverb is therefore not bit-identical in
this fixture. No audible conclusion or broad fidelity tolerance is established.
The 139.988-ms reference/fixture time for 682.667 ms audio is not game FPS.
Crosstalk still matches all 40,960 samples and 16,000 state values exactly, with
the bypass control failing 50,732 comparisons.

The initial synthetic replay exposed sign-extended host coefficients reaching
the interpreter directly. The fixture now masks state words to 24 bits, matching
the actual donor DMA formats 2/6 used to upload them. The assertion failure is
retained in punisher_dsp_reverb_compare_01; no donor source or effect byte was
patched. Full GP/EP transport remains necessary before live effects restoration.
