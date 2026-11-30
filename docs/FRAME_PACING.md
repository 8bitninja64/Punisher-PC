# Frame pacing — 2026-11-19

2026-11-19: New78e46e4a clock candidate inherits exactly the0237 presenter, renderer and controller package. Quiet mean andp95 improve in both pairs, with substantial reference variation;900-frame active smoke clean. Original0237 launcher and verified backup preserved. New launcher: private/test_evidence/clock_conversion_native_01/play_candidate.py. No new physical scanout measurement or stable60 claim; see STABLE60_2026-11-19.md.

The user confirmed that build237ef36e plays well with their Bluetooth8BitDo,
but reported uneven frame pacing. Mission-completion testing belongs to the
user; engineering work here targets smooth delivery without changing gameplay.

## Preserved working build

The original executable, symbols, dependency package, launcher and experiment
sources remain in `private/test_evidence/controller_sdl_01`. An additional
verified backup is `private/test_evidence/frame_pacing_01/working_237ef36e_backup.zip`;
`backup.json` records archive and reconstructed-file hashes. The executable is
`237ef36eaf54bcceb3b32074936507ac4c831c25cb55d7b2abcef6ba0b5638bd`.
User saves remain in `private/play/raw_candidate_1097/saves`.

## Cause and isolated measurement

Rendering and window presentation were different paths. The D3D11 renderer
finishes guest frames, but the normal window used GDI `StretchDIBits`, followed
by `Sleep(16)`. Work time is added to that relative sleep; the independent
polling loop quantizes delivery and can repeat an older finished frame. The
window's FPS counter counts guest flips, not frames reaching the display.

Relevant source: `external/xboxrecomp/src/video/fb_present.c`, functions
`fb_show`, `fb_thread`, `xbox_FramebufferWindowPresent`; and the already-existing
`external/xboxrecomp/src/video/gpu_present.c`, `gpu_present_frame`.

`tools/presentation_probe` instruments a private copy of the actual window code,
replaying the same600 historical frame intervals from raw_program_candidate_02.
It retains frame ownership/copy locks and records frame identity, ready time,
submission time and return time. Startup and the final held frame are excluded.
This is host wall-time evidence, **not GPU duration or physical scanout timing**.
The replay has no guest workload; native validation is recorded separately.

| Host measurement | GDI | Existing D3D11 + vsync |
|---|---:|---:|
| Ready-to-first-submit p95 |18.054ms|3.778ms|
| Mean added interval error |8.642ms|1.142ms|
| Added interval error p95 |12.472ms|2.995ms|
| Unique submission interval standard deviation |9.175ms|2.770ms|
| Ready-to-first-return p95 |19.945ms|7.615ms|
| Skipped IDs within measured window |0|0|

Do not add these overlapping scopes or interpret a Present call's blocking time
as GPU execution. The source frame intervals themselves vary; improving the
presenter cannot eliminate rendering stalls or promise60FPS.

## Rejected first attempt

Simply enabling the existing D3D presenter improved host cadence in isolation,
but regressed the actual game. On the same237ef36e executable,600-frame runs
changed mean/p95 from26.821/30.323ms to34.849/49.720ms. **Rejected.** The periodic
D3D loop uploaded and presented the same image at display refresh rate:
3,836 calls for600 produced frames in the replay. Do not enable this mode as
the pacing fix. Its private launcher under `frame_pacing_01` is historical only.

## Qualified new-frame-driven presenter

The reviewed `*-new-frame-presentation.patch` adds an auto-reset notification
after publishing the existing owned frame snapshot, under the existing lock.
The window copies the latest complete snapshot and presents only for a new
frame, changed video overlay, or repaint/resize. A16ms message-aware timeout
preserves PVIDEO-only updates. Coalescing notifications never changes guest
flip/fence/completion semantics. Event signaling/wait failures report errors;
allocation failure retains the prior periodic behavior with a warning.

The new replay produced600 frames and made600 presentation calls. Within the
measured window: no skipped IDs; ready-to-first-submit p950.110ms; mean added
interval error0.013ms; unique submission interval standard deviation2.217ms
versus producer2.215ms. These remain **host submission timings, not scanout**.

20 checks exercise actual snapshot ownership, coalesced notifications, PVIDEO
bank consumption, retained video after source mutation, and overlay stop. The
launcher has17 passing regression tests, including receipt-gated activation and
the explicit GDI reference. Graphics renderer/guest execution code is unchanged
from the user-confirmed candidate; only the window presenter changes.

Native qualification compared the corrected candidate with the working control:

|600-frame checkpoint|Mean|p95|
|---|---:|---:|
|Working237ef36e, GDI|26.821ms|30.323ms|
|Candidate0237c49f, notifications + D3D vsync|27.403ms|31.836ms|

The candidate is2.17% slower on mean and4.99% slower on p95, within the declared
5% guard but narrowly on p95. This is a presentation-jitter improvement with a
small observed throughput cost, **not an FPS improvement**. Both runs completed
cleanly with unchanged fixtures; scene00003 images show the intact textured
checkpoint. Further user smoothness feedback is needed. No repeated-comparison
or sustained-performance claim is made.

Candidate executable SHA-256:
`0237c49f3c4bac0cc795c605c6c16b02a3e76377d3b7509a82c3018c7dace449`.
Normal9070 and working237ef36e are preserved unchanged.

The presentation launcher is
`python private/test_evidence/frame_pacing_event_01/play_candidate.py`.
It uses the same user play profile. The normal launcher also exposes the explicit
GDI comparison option; it enables D3D only for a matching new-frame patch
receipt. Thus the old normal executable stays on GDI. The private candidate
launcher separately verifies the compiled presenter source receipt. Existing
D3D initialization failure falls back to GDI and logs the failure.

Reproduce the presenter replay using `tools/presentation_probe/prepare.py`, its
CMake project, and `presentation_probe.exe <frames.csv> <0-or-1> <output.csv>`.
`summarize.py` reports scopes explicitly. Initial/rejected evidence lives under
`private/test_evidence/frame_pacing_01`; the corrected implementation, contracts,
replay, native comparison and acceptance are in `frame_pacing_event_01`.
`prepare_event_launcher.py` reproduces the exact candidate launcher. The
`prepare_event.py` experiment generator expects the pre-patch source; its
original/candidate copies and diffs are retained for provenance. Rebuilds after
integration use the reviewed framework patch stack normally.
