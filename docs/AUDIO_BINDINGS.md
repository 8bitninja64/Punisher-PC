# Original audio bindings and passive capture

Focused Ghidra 12.1.4 exports use the already verified private XBE-derived image
in read-only mode. No full-program analysis or asset changes are needed.
Evidence: private/analysis/dsp_bindings_02 through _09; each directory records
the command, input hashes, exit status and private disassembly/decompiler output.
The initial _01 invocation failed to access Ghidra's Java configuration cache;
running the authorized tool with normal cache access succeeded. Decompiled types
alone are not treated as ABI proof: stack pushes, cleanup and callers were checked.

| Entry | Guest arguments after the return address | Cleanup |
|---|---|---|
| 0x00298BCC, XAudioDownloadEffectsImage | path/section name, location pointer, flags, descriptor-out pointer | RET 16 |
| 0x002988E1, IDirectSound_SetEffectData | interface, effect index, byte offset, data pointer, byte count, flags | RET 24 |
| 0x0029A1E2, IDirectSound_SetI3DL2Listener | interface, 48-byte listener pointer, apply flags | RET 12 |
| 0x0029B351, internal effect transfer | effect index, byte offset, data pointer, byte count, flags; this in ECX | RET 20 |

The interface wrappers adjust non-null `this` by -8 before the implementation.
The title directly calls all three. The listener input contains 12 dwords:
room, room-HF, reflections and reverb are signed integers; other fields are floats.
Its implementation copies the input to listener state, marks 12 dirty bits and
commits immediately only if apply bit 0 is clear. The commit path at 0x0029BA6C
converts settings, updates effect flags at byte offset 0x10, writes 0x108 bytes
of parameters at offset 0x118, then commits deferred effect data. This is a reason
not to treat every listener call as an immediate native-state replacement.

The effects manager at 0x0029B351 uses an actual descriptor entry and updates
scratch and GP memory differently for immediate/deferred writes. Descriptor
lookup at 0x0029B1C0 indexes 32-byte entries after an 8-byte header. The image's
location carries two indices; null disables both with -1.

Descriptor construction at 0x0029B04B proves that state pointers target GP MMIO,
not CPU shadow RAM. This image's first two are 0xFE830200 and 0xFE830AA8;
the remaining four are also in the 0xFE83 region. GetEffectData reads there,
but the current runtime does not implement those registers. A successful API
return therefore does not establish valid state. Capture retains descriptor
metadata and observes original transfer payloads before they reach that gap.

`src/probe_audio_capture.c` observes these calls through the recompiler's supported
`--exclude-manual` / `_gen` wrappers and an `_enter` observer on 0x0029B351.
Original generated bodies always run, even
when capture fails or an optional payload pointer cannot be read. Capture is off
by default, selected only by PUNISHER_AUDIO_CAPTURE pointing to an existing private
directory. It accepts at most 96 events, 64 descriptor entries, and 64 KiB per
payload, rejects MMIO/unreadable/guarded memory before any read, catches diagnostic
read faults, and refuses to overwrite output files.

Each record is 13 little-endian dwords: magic 0x50414341, version 1, kind (1=image,
2=effect data, 3=listener, 4=internal transfer), host thread, guest stack, returned
EAX, argument count, then six argument slots. Kind 4 has the sentinel 0xFFFFFFFE
in the result slot because no return has yet occurred. Inputs are captured before
the call; descriptors are captured after successful download/listener calls.
State payloads are copied only for ordinary readable RAM (used by the fixture).
These observations do not establish that the bypassed GP executed commands.

The synthetic capture fixture verifies original-call counts, error return values,
registers, stack cleanup, exact input payloads, post-call state and disabled mode.
The entry observer also preserves guarded-page state and rejects GP addresses.
Upstream entry/manual/wrapper tests: 20 pass. Supported full regeneration changes
only recomp_0086.c, recomp_0087.c and recomp_funcs.h; after normalizing the three
`_gen` names, both source chunks are byte-identical to the preserved originals.
The first 120-second generation budget was too short; the bounded retry completed
in 159.25 seconds. Prior generated sources and native executable/PDB/receipt remain
under private/analysis/audio_capture_generation_01.

The bounded capture driver uses its own empty private save directory and the
validated launch environment. It stops after a successful image download and a
listener record, descriptor metadata and a complete converted reverb transfer
(offset 0x118, length 0x108), or its explicit deadline.
Harness termination is recorded as intentional, never reported as a game crash
or normal gameplay exit. No menu traversal or mission replay is involved.

```powershell
python scripts/capture_audio_startup.py --name NEW_EVIDENCE_NAME
```

The internal converter also consumes existing GP delay-line sizes. Ghidra confirms
0x002A051A and 0x002A005F adjust/use fields beginning at 0xAC; zero GP reads can
therefore corrupt coefficients even when the public listener input is correct.

Native build and 64/64 CTests pass (176.76 s). The entry-hook regeneration changed
only two lines in recomp_0087.c; all 115 byte-identical files retained timestamps.
native_audio_capture_01 completes in 5.735 s, four events, using fresh private
saves and automatic harness termination (exit 1, not a crash or normal game exit).
Executable SHA: 3445d72c11f8b593b3f138a8174d69ef410fe3150210b0a5f30b47ba554f57d3.

The user's working xemu 0.8.139 setup now boots the original title with Complex
4627 and a valid HDD. Hardware-breakpoint capture verifies the actual stopped
instruction bytes against the XBE; no guest-memory writes or software breakpoints.
Original listener, six GP states, flags and converted reverb payload are retained
under private/test_evidence/xemu_audio_capture_02. Capture takes 17.375 s, then
detaches. THQ intro and PRESS START BUTTON screen were visually observed; title
frame retained. Private copies and HDD snapshot mode protect original inputs;
firmware/EEPROM/HDD hashes remain unchanged. QMP cleanly closed the session.

The first debugger run repeatedly trapped at the same hardware-breakpoint PC.
The driver now removes it, single-steps one original instruction, then reinserts
it. The failed harness run remains in xemu_audio_capture_01. QMP screendump is
unsupported in this build; the observed Windows title frame is retained instead.

The native and xemu listener inputs match all 48 bytes. Four of 66 converted
parameter dwords differ: native zeros at offsets 0x1E0/0x1EC/0x1F8/0x204, versus
nonzero xemu coefficients. Flags are 4 native, 7 reference. Evidence:
private/test_evidence/audio_capture_comparison_01.json. The startup listener is
muted; these differences do not establish an audible failure or reverb accuracy.
Next isolate GP-state-dependent conversion and compare corrected output offline.
Integer crosstalk remains offline; no effects restoration is enabled here.

Update 2026-11-18: the opt-in actual GP runtime resolves this discrepancy.
`native_audio_gp_capture_02` matches the original listener, flag payload and all
264 parameter bytes exactly. The old bypass capture remains a failing control.
See [GP integration](AUDIO_GP_RUNTIME.md) for mapping, locking, tests and limits.
