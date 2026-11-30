# Original output reference — 2026-11-18

The supplied xemu 0.8.139 runs the original title and now provides a bounded
audio output reference. No controller input or guest patch was used. The
private BIOS/boot-ROM/HDD copies remain unchanged; the HDD runs in snapshot
mode and the capture gets a separate EEPROM/config. Native movie audio was
reused from the retained 20-second recording, without another game launch.

## Capture method and controls

The pinned xemu monitor feeds SDL directly; QEMU WAV capture would miss this
audio path. The supplied executable lacks SDL's disk audio driver. Instead,
`tools/process_audio_capture` follows Microsoft's process-loopback activation
API, capturing only the target process and children. It cannot select all
system audio or a microphone. Source pattern and MIT notice are retained:
[ApplicationLoopback sample](https://github.com/microsoft/Windows-classic-samples/tree/0b4e48a88ba446f3d87c5f7df12b33a74899a1e1/Samples/ApplicationLoopback).

The synthetic control plays 997 Hz and 1511 Hz in separate processes. Target
amplitude is 3915.615 versus unrelated amplitude 0.002787, with no reported
discontinuity/timestamp errors. Windows changes gain; this recording is not an
internal DSP tap. The recorder uses create-new files and bounded execution.
It reports device positions, but this host returns zero packet positions;
those values cannot establish timing. WAV frames and wall bounds are separate.

Recorder SHA-256: da04c0c05bc0b95779ab2bc44eb9aa60fcf2a8edb8b55bd90721f3b73909b623.
`xemu_output_03` completes with both processes exit 0, 2,734,560 stereo frames,
no discontinuities/timestamp errors and unchanged reference files. Output SHA:
cf45fd70bb89ded936dec7be50afe076b64e40a026e17bbb6342f1b1cbfd828f.

Failures remain retained: `xemu_output_01` cannot initialize the absent disk
driver. `_02` records samples but an unsupported QMP screenshot request causes
the harness to interrupt WAV finalization. That unnecessary command was removed;
`_03` is the accepted capture. No further original-title run was needed.

## Like-for-like output comparison

Comparing the native pre-host WAV directly against xemu's Windows output would
mistake host limiting for a DSP difference. `replay.py` therefore feeds the
retained native WAV through the actual existing `apu_xaudio2.c` backend and
captures that process. All 960,000 source frames are submitted and played,
with zero underruns, capture discontinuities or timestamp errors. Player SHA:
47262a9285983f74655225280d7c31d70638d85dc86337d88b4a09881542ccc0.
Replayed output SHA: 036420bed81782fe92e51067a91c5d1b53dad36138f2296ccda012d302a7577d.

The first 19 seconds anchor at a 13.852-second offset against xemu, with
0.999975 energy-envelope correlation. Every subsequent window stays at that
offset; sample refinement changes the final window by one sample only.

| Replayed native interval | Envelope correlation | Left waveform correlation | Original/native RMS |
| --- | ---: | ---: | ---: |
| 0–5 s | 0.999996 | >0.999 | 1172.70 / 1171.40 |
| 5–10 s | 0.999992 | 0.999961 | 4983.95 / 4982.47 |
| 10–15 s | 0.999864 | 0.999672 | 2843.09 / 2828.84 |
| 15–19 s | 0.999983 | 0.999843 | 3358.56 / 3345.57 |
| 19–20 s | 0.999449 | 0.998341 | 13779.37 / 13783.90 |

Both captured outputs have zero integer rail samples. The loud passage is
present in the original, and replay demonstrates host processing reducing the
native pre-host 3,140 rail samples to zero. This removes the basis for treating
that loud passage alone as an unexplained native glitch. Do not add an arbitrary
volume clamp or replace its U8 decoder. Residual waveform differences remain
(final-window fitted residual RMS about 820); this is not bit-exact fidelity,
nor coverage of positional effects, other voices, missions or EP behavior.
GP/JIT remains opt-in while runtime/performance and broader gameplay are open.

## Reproduction and evidence

`scripts/capture_xemu_output.py` requires a matching synthetic recorder receipt,
verifies the working xemu/disc hashes, and records QMP status/file integrity.
`scripts/compare_output_audio.py --waveform` analyzes retained WAVs offline.
It anchors a sequence before refining short windows: independent short-window
search initially matched the loud ending to an unrelated intro. That coarse
diagnostic is retained; the final report uses one-millisecond anchored windows.
Three numerical tests pass, including known delay/gain, unrelated/silence
controls and stereo sample refinement. No native runtime source changed here.

Evidence under private/test_evidence: process_audio_01, process_audio_verify_01,
xemu_output_01 through _03, native_output_replay_01/final_comparison.json.
Build and failed capture logs are retained. Prior native test results remain
26 affected / prior full 72; this tool-only checkpoint does not claim a new
native game benchmark or full suite.
