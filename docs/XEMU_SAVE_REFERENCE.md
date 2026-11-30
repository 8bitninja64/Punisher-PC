# Isolated original-execution save reference

## Verified controller-input workflow

The original XInputGetState at 0x330A06 returns at 0x330A76 to the title caller
0x1896BA. Original instructions show that caller passes a local at return-time
ESP+0x34; execution places it in high virtual stack memory. The first probe
incorrectly restricted it to low physical RAM and stopped without any write.
That failed attempt and all original media hashes are preserved.

scripts/probe_xemu_controller.py validates the original routine and caller,
requires EAX=0, and changes only the 14 packet/button bytes in that exact local.
Eight axis bytes remain identical. Every write is read back; a breakpoint at the
original caller verifies return, ESP+12 and unchanged status. Hardware breakpoints
are removed before detaching. The generic RSP transport still rejects writes.
Snapshot disk and copied EEPROM isolate persistence; the supervisor verifies
source-media hashes and closes its child by a fixed deadline.

xemu_controller_02 passes 1,200 polls and advances from PRESS START to Profiles.
The imported PUNISHER entry is listed. drive_xemu_controller.py attaches to the
same verified child for another bounded input window. Its first attach waited
for an unsolicited stop packet and was terminated alone; QMP proved attach had
already paused the guest. Querying the stop reason fixes it. select_02 passes
another 1,200 polls and selects the profile. The original UI reports **UNABLE
TO LOAD PROFILE**. The observed images and input transcripts are retained;
the supervisor exits 0 at 312.344 s with all reference hashes unchanged.
This proves load rejection, but signature causality needs the copy test below.

During an active input window, an atomically replaced private press.json may
request `{ "id": 1, "button": "a", "hold_polls": 6 }`. IDs are monotonic,
buttons are allowlisted, and each request lasts at most 30 polls. release.trigger
releases buttons and detaches after a verified return; stop.trigger tells the
supervisor to quit. Instrumented execution is never a performance measurement.

## Explicit signature-only copy preparation

The preparer accepts --signature-reference pointing to a completed, read-only
original-key capture. It verifies capture/key hashes and matching firmware,
requires the exact 29,952-byte native profile to validate with its zero key,
then re-signs only its copied trailing 20 bytes. All 29,932 payload bytes and
other imported files remain identical. Source/native defaults are unchanged.

xemu_checkpoint_signed_01 passes the four FATX synthetic checks and a reopened
five-file inventory. Copied profile SHA-256 f56c5a287fcdc6b5afec13bcd9d232ce7642f66cd9f99742627a153be034b296;
disk 2f4e80acee3fb77948090fd05c75ed8a36f3a5276a1a2b90bc36b1696d5df0e1.
Nineteen RSP/controller/migration tests pass, including damaged source signatures,
payload mutations, invalid shapes, repeat migration and write-readback failures.
Original acceptance is now verified. xemu_signed_load_01 stopped on the probe's
single-step return guard at poll 1770 before loading; no actual return registers
were saved for that failure, so an interrupt cause is not proven. Source media
remained unchanged. The caller-breakpoint replacement records all return values.

xemu_signed_load_02 verifies 3,648 calls/returns and accepts the profile into
Apartment. War Zone offers Crackhouse resume; the original loads the section-2
room with score 2276 and ammo 008. No movement/camera/fire input is sent. Button
release and detach succeed; supervisor exits 0 at 236.125 s, all source-media
hashes unchanged. This establishes signature-only migration for this fixture.

crackhouse_reference.jpg and profile_accepted.jpg retain the observed result.
Visual comparison with compact_candidate_unpaused_01/scene00003.bmp matches
ceiling fixture/beams, window/doorway, wall openings, floor damage, camera and
Frank placement, score and ammo. Window scaling/JPEG and differing animation
timing prevent exact pixel comparison. This does not establish full mission,
campaign, all effects, or console-hardware equivalence. Reuse these references
instead of another run of the same scene.

```powershell
build/fatx_env/Scripts/python.exe scripts/prepare_xemu_checkpoint.py --name UNIQUE_SIGNED_COPY --signature-reference private/test_evidence/xemu_title_keys_02
python scripts/probe_xemu_controller.py --xemu D:/Game_Projects/Recomps/_Tools/xemu-0.8.139-windows-x86_64/xemu.exe --prepared private/test_evidence/UNIQUE_SIGNED_COPY --name UNIQUE_RUN --button start --polls 6000 --seconds 420
```

## Earlier preparation and findings

After adc801d, XboxDev FATX was built on Windows from
[c83ba2340bd2805d1832bf2071e51ebe6b99e723](https://github.com/XboxDev/fatx/tree/c83ba2340bd2805d1832bf2071e51ebe6b99e723).
Its GPL-2.0-or-later source/license remain in external/fatx. It is a separate
reference preparation tool, not linked into the native game. The source-built
pyfatx 0.0.9.dev0 binding SHA-256 is
288ca406974723132eb6ef906a479a053c83326f20d0accb846b120931f3cac4.
Installation log: private/test_evidence/fatx_install.log; local environment:
build/fatx_env. No global Python package changes.

```powershell
python -m venv build/fatx_env
build/fatx_env/Scripts/python.exe -m pip install ./external/fatx/pyfatx
build/fatx_env/Scripts/python.exe scripts/prepare_xemu_checkpoint.py --name UNIQUE_PREPARATION
python scripts/run_xemu_checkpoint.py --prepared private/test_evidence/UNIQUE_PREPARATION --name UNIQUE_RUN --xemu D:/Game_Projects/Recomps/_Tools/xemu-0.8.139-windows-x86_64/xemu.exe --seconds 480
```

The preparer exclusively creates new sparse 8-GiB raw images under private test
evidence. It formats retail FATX partitions with the actual library, then copies
only the immutable fixture's UDATA tree. It never formats an existing disk or
modifies a save signature. A separate synthetic disk passes four checks covering
nested directories, a 196,625-byte cross-cluster binary, an empty file, close /
reopen, and a distinguishable one-byte mutation. All five real save files match
the source manifest after reopening the imported image. Source fixture unchanged.

Preparation xemu_checkpoint_01 passes. Disk SHA-256:
6d1a09d2b71cfa866a076e126af63395b00798792f751017ffe6b06c69eba854.
Existing firmware/HDD files are untouched. The runner validates prepared disk,
disc and xemu identities, copies the EEPROM again, and uses snapshot writes.
Its supervisor stops on a private stop.trigger or the bounded deadline.

## Actual original-execution result

xemu_checkpoint_load_01 boots the unmodified title and reaches PRESS START.
The UI confirms port one is bound to Keyboard and Start is mapped to Return.
Automated short key taps do not reliably advance the title screen. The session
is stopped rather than repeating boots or claiming save rejection/acceptance.
No save has been selected; no checkpoint comparison or original gameplay result
is available. press_start.png and observation.json retain the observation.

The supervisor's QMP connection is blocked by the execution sandbox with
WinError 10013, so it terminates its own child (exit 1 at 310.843 s). This is a
supervisor shutdown, not a title crash. All four source-media hashes remain
unchanged, including the prepared raw disk. Future local debugger/QMP runs need
the environment's approved network-capable execution context. Do not diagnose
save compatibility from this input-limited attempt.

## Independent signature finding

The native PUNISHER file is 29,952 bytes. Its trailing 20 bytes exactly equal
SHA-1 HMAC of the preceding 29,932 bytes using a zero-filled key. The runtime
explicitly initializes XboxSignatureKey (ordinal 325) to sixteen zero bytes.
This is a verified native format fact, not proof that the original rejected it.

[Cxbx SetupPerTitleKeys](https://github.com/Cxbx-Reloaded/Cxbx-Reloaded/blob/585c49a50af1255ab155099e06f24505f9c5a800/src/core/kernel/init/CxbxKrnl.cpp)
derives per-title signature keys from the XBE certificate using the certificate
key. Original execution and focused title disassembly must establish the exact
contract before changing native key setup or introducing any save migration.
No signatures, key exports, save payloads or title instructions have been changed.

## Original key export captured

scripts/capture_xemu_title_keys.py uses a hardware breakpoint at the original
XBE entry (0x1CAF64), validates its bytes against the unchanged XBE, and reads
the resolved kernel data exports 325/354/353. It changes no guest memory, copies
the EEPROM, runs the disc/HDD with snapshot writes and closes xemu via QMP.
All key bytes remain private; only hashes and addresses enter reports.

The headless variant xemu_title_keys_01 times out before entry after 90 seconds,
then needs supervised termination when QMP also times out. No exports captured;
source hashes unchanged. The established normal display path succeeds as
xemu_title_keys_02 in 13.828 seconds, exit 0, verified entry and unchanged sources.
The signature key is nonzero, SHA-256
b8dcb6d1387264e262c924118d6cf7ce66ed4e6d5f96c801d7b7f3e697e8a6b2.
The existing native save verifies with the zero key and fails verification with
this original key. This is an offline signature mismatch; no save-load verdict
was obtained through the title UI.

Focused Ghidra exports under private/analysis/save_signature_01 confirm the
HMAC path reads the 16-byte ordinal-325 export at thunk 0x338758. The title caller
at 0x188595 supplies flags zero. Flags one has an additional signing path and
must not be treated as equivalent. The first Ghidra launch was sandbox-blocked
while writing Java preferences; approved read-only execution succeeds, discarding
project changes. Inferred decompiler parameters are imperfect; original x86
instructions and caller setup supply the evidence. No generated code edits.

Native save-key defaults remain unchanged to preserve existing progress. Future
interoperability work needs an explicit verified migration/copy workflow, not a
silent global key change. Input automation remains a separate unresolved gate.
