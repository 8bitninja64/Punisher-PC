# Process-specific audio capture

Bounded Windows process-loopback recorder. The only capture mode includes the
named process and its children. It does not capture the microphone or unrelated
processes. Requires Windows build 20348 or later. Output is 48 kHz stereo S16 PCM;
Windows/SDL gain and conversion can affect it, so this is an output reference,
not a bit-exact internal DSP tap.

Activation follows Microsoft's MIT ApplicationLoopback sample, reviewed at
commit `0b4e48a88ba446f3d87c5f7df12b33a74899a1e1`:
https://github.com/microsoft/Windows-classic-samples/tree/0b4e48a88ba446f3d87c5f7df12b33a74899a1e1/Samples/ApplicationLoopback

The project adapter removes WIL/Media Foundation dependencies, handles explicit
silence, checks writes, refuses existing files, reports packet discontinuities,
and bounds activation/capture. It exposes no system-wide recording option.

```
cmake -S tools/process_audio_capture -B build/process_audio_capture -G "Visual Studio 17 2022" -A x64
cmake --build build/process_audio_capture --config Release --parallel 2 -- /nr:false
build/process_audio_capture/Release/process_audio_capture.exe PID 10 OUTPUT.wav
```

Wait for `READY` before starting a paused target. A nonzero exit or missing WAV
frames invalidates the capture; discontinuities/timestamp errors require review.

`verify.py RECORDER NEW_EVIDENCE_DIR` plays quiet 997/1511 Hz tones in separate
children, records only the first, and checks target presence/unrelated rejection.
`replay.py INPUT.wav NEW_EVIDENCE_DIR` sends a retained native output through
the actual existing `apu_xaudio2.c` backend, recording only that helper. No
title launch is involved. Replay is capped at 30 seconds, accounts for every
submitted/played sample and reports underruns. The native backend's existing
source provenance and licenses apply; it is linked directly, not copied.

Verified results and capture limitations: docs/AUDIO_REFERENCE_OUTPUT.md.
