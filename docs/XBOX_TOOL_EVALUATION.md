# Xbox tool evaluation â€” 2026-11-17

## PFB-specific follow-up — 2026-11-18

Reviewed the existing pins and relevant source against the current blocker rather
than installing replacements. xemu's pinned PFB read reports flush-not-pending
independently of GPU execution; XboxXBERecomp's HLE KickOff is not interchangeable
with Punisher's still-executing guest submission. BLACK/SCDA configure that HLE
ownership boundary and symbol inputs. Reused the actual xboxrecomp walker for
bounded cadence controls, which reject parameter acknowledgments behind public
GET. Sparse native recording now passes offline equivalence/stress. RenderDoc and
existing Ghidra/symbol evidence are reused; no new extraction or emulator boot.
Detailed sources, links, measurements and the unresolved completion-reference
regression gate: PFB_SPARSE_AND_CADENCE.md.

## Follow-up: working title reference

The user's xemu-0.8.139-windows-x86_64 setup now has Complex 4627, MCPX and HDD.
An isolated copy boots this title; THQ intro and PRESS START BUTTON were observed.
Hardware breakpoints capture original listener/effect data with exact XBE code
checks. All 426 private XISO files match the original disc manifest, with XBE
media patching disabled. Original firmware, EEPROM and HDD hashes remain unchanged.
This supersedes the missing-compatible-firmware/HDD blocker below. Use
scripts/capture_xemu_audio.py and the evidence under xemu_audio_capture_02;
see AUDIO_BINDINGS.md for the native/reference discrepancy. No gameplay or audio
fidelity claim. The [official CLI](https://xemu.app/docs/cli/) documents isolated
config/disc selection and snapshot mode used here.

Evaluated the user's requested tools against checkpoint `2e4789e`, preserving
the playable native runtime, original ISO, PC installation and save fixture.
No game launch or manual playthrough was used for this evaluation.

| Tool | Actual test and result | Integration decision |
|---|---|---|
| XboxXBERecomp | Upstream HEAD is still our `cc9edda3a821a4204dc28783f429b88a27ade4f9`. Five local patches reproduce. Reviewed graphics audit still has no unresolved ABI/required CreateDevice globals, but recorded fixups and pushed array draws remain incomplete upstream. Corrected one logical argument order; actual SDK bridge, vertex, GPU and generated fixup fixtures pass 4/4 in 2.29 s. | Retain shader reuse and isolated probes. Earlier exact-output D3D12 comparisons did not justify replacing the working backend. |
| xboxrecomp | Upstream HEAD remains our `343b6d8901723b37ce568b2418c5df4e1fe1d223`; all 34 reviewed runtime patches reproduce. Current native checkpoint already passes 42/42 tests and has a verified 17.34 -> 21.23 fps protection-lease pair. | Keep the existing runtime. No new upstream revision or measured reason to rewrite it. Native runtime was unchanged in this evaluation; the 42-test result is the preceding checkpoint's result. |
| Ghidra XBE Loader | Official Ghidra 12.1.4 package imports the original XBE directly. All 36 section byte arrays, zero tails, addresses, lengths and R/W/X flags match; entry is 0x1CAF64 and all 152 kernel labels match our independent parser. The symbol analyzer finishes in 5.435 s. Whole-program analysis reaches the 180-s limit and remains incomplete. | Installed alongside existing Ghidra. Use direct import plus focused exports; retain existing PE analysis projects. Loader success is not decompiler correctness. |
| XbSymbolDatabase | Built current source and scanned the unchanged XBE: 407 records / 351 unique addresses. Overlaps 92/123 existing nonzero function bindings and 6/13 data bindings, with 253 additional candidate addresses. Cross-check initially found 15 argument-map agreements, one conflict and four absent entries; after callee/caller review and correction, 16 agree and four remain absent. | Added a repeatable read-only audit. Candidates remain private and never automatically become HLE hooks. |
| extract-xiso | Official Win64 binary lists 426 files / 2,927,486,953 bytes. Independent extraction matches every existing file's size and SHA-256; no extra or missing files. Original 7.8-GB ISO SHA-256 still matches. | Keep as an independent integrity check and future private XISO preparation tool. Existing extraction stays the runtime input. |
| xemu 0.8.139 | Official portable binary reports commit `aa54c34cae1c09410d74c69a44210a9867fe2d16`. Loopback GDB validates paused-reset registers/memory. Follow-up with user-provided MCPX and retail 3944 BIOS verifies the mapped ROM bytes and unchanged source hashes. No instructions executed or game loaded. | Keep as a separate reference/debugger. Actual game boot still needs a compatible modified/debug BIOS and HDD; this does not block native development. |

## Concrete ABI correction

`D3D_MakeRequestedSpace` at 0x322E00 takes logical arguments
`MinimumSpace, RequestedSpace`. The minimum lives on the stack and the requested
size in EAX. Our earlier review described these locations correctly but ordered
the logical slots incorrectly, following the SDK template's example. The symbol
database exposed this discrepancy. Existing callee/caller disassembly independently
shows the minimum comparison and requested cursor increment; callers load EAX and
push half that amount.

Changed the reviewed map to `["stack", "eax"]` and regenerated through the supported
SDK tool. A noncommutative wrapper check and reverse-call delivery now enforce the
order, alongside stack cleanup and preserved registers. The SDK's current
ScratchPush implementation ignores these values, and the playable native runtime
does not use this HLE replacement, so this is a correctness fix, not an FPS gain.

## Important validation limits

The XbSymbolDatabase upstream CTest reports success **while its validator prints
six signature-overlap/duplicate errors**. Its CMake test deliberately permits this
condition. We recorded the raw output and do not call the database fully validated.
All signature matches need disassembly/caller or execution evidence before adoption.
Four reviewed maps are absent from its scan: the two Bink calls, SetRenderTargetFast
and InternalRelease. Their existing manual evidence is retained.

The Ghidra package bundles older XbSymbolDatabase v3.1.160; the separate audit uses
the current source pin. Both emit 407 records, but equal counts do not prove equal
symbol/ABI metadata. The standalone current scan drives the argument cross-check.
Ghidra warnings about inferred control flow and its analysis timeout are retained.

extract-xiso parses options before image arguments. The first invocation placed
`-d` too late: it completed extraction to the default new directory, then rejected
`-d` as another input image. Only that newly created directory was verified and
moved into `private/analysis/extract_xiso_01`; all 426 files then passed comparison.
Use the corrected order below. Never rewrite the original ISO. Creation/rewrite
modes apply XBE media patches by default; any future private conversion must use
`-m` and independently verify the resulting XBE.

The initial unconfigured xemu version probe hit an SDL preference-path assertion.
The isolated portable config plus captured subprocess invocation works. All xemu
instances created by these probes have exited. The reset-only test does not step
the all-FF placeholder ROM or claim original Xbox execution.

## User-supplied firmware follow-up

Read-only inspection of `D:/Roms/Xbox/Xbox_Bios` found `mcpx-1.0.bin` (512 bytes)
and `xbox-3944.bin` (1,048,576 bytes). MCPX MD5
`d49c52a4102f6df7bcf8d0617ac475ed` matches the official xemu requirement. BIOS SHA-1
`67054fc88bda94e33e86f1b19be60efec0724fb6` matches retail 3944 in
[MAME's Xbox ROM definitions](https://github.com/mamedev/mame/blob/master/src/mame/microsoft/xbox.cpp).
[xemu requirements](https://xemu.app/docs/required-files/) specify that an
unmodified retail BIOS cannot boot games. No replacement firmware was downloaded.

`xemu_firmware_reset_01` passes in 4.172 s: all 512 MCPX bytes at 0xFFFFFE00 and
the BIOS prefix at 0xFF000000 match the files; registers stay stable and both
original SHA-256 hashes remain unchanged. The isolated process is stopped at
reset throughout and exits afterward. Firmware loading/debugger reads are
verified; Xbox instruction execution, HDD and title boot are not.

SHA-256: MCPX `e99e3a772bf5f5d262786aee895664eb96136196e37732fe66e14ae062f20335`;
BIOS `2bda1753b6e535af95fa9d7f7c6b1ce746f4de3f470856814e63a72d94bcb3b8`.
The read-only probe accepts `--bootrom` and `--bios` paths. RSP controls pass 5/5.

## Reproduce

Dependencies are pinned in `dependencies.json`; optional binaries are under
`D:/Game_Projects/Recomps/_Tools`. Build the current database with:

```powershell
cmake -S external/XbSymbolDatabase -B build/xbsymbol -G "Visual Studio 17 2022" -A x64
cmake --build build/xbsymbol --config Release --parallel 2 -- /nr:false
ctest --test-dir build/xbsymbol -C Release -V
```

Use the installed Ghidra `support/analyzeHeadless.bat` with a **new private project**,
`-import private/extracted/default.xbe -max-cpu 2 -analysisTimeoutPerFile 180`,
`-scriptPath tools/ghidra -postScript AuditXbeImport.java <private-output.json>`.
Absolute paths are recommended. Check the log for timeout separately from import.
For a fast section/import audit only, add `-noanalysis`; standalone symbol scanning
does not require Ghidra's broad analysis to complete.

```powershell
# All options precede the original image; the destination must be fresh/private.
& "D:/Game_Projects/Recomps/_Tools/extract-xiso-20260911/artifacts/extract-xiso.exe" -q -x -d private/analysis/NEW_EXTRACT "Punisher, The (USA).iso"
python scripts/audit_reference_tools.py --scanner build/xbsymbol/projects/cli/Release/XbSymbolDatabaseCLI.exe --name NEW_AUDIT --ghidra-import private/analysis/xbe_loader_01/import.json --extracted private/analysis/NEW_EXTRACT
python scripts/probe_xemu_reference.py --xemu "D:/Game_Projects/Recomps/_Tools/xemu-0.8.139/xemu.exe" --name NEW_XEMU_PROBE
python -m unittest discover -s tests -p test_reference_tools.py
python -m unittest discover -s tests -p test_xemu_rsp.py
```

Audit/parser controls pass 4/4; RSP checksum/fragmentation/read-only/disconnect
controls pass 5/5. Native SDK reproduction remains in SDK_BINDINGS.md.

Private evidence: `reference_tool_audit_01/report.json` and `abi_before.json`,
`xbsymbol_build.log`, `xbsymbol_tests.log`, `reference_tools_sdk_tests.log`,
`extract_xiso_comparison.json`, `xemu_rsp_verified_01/report.json`, and
`private/analysis/xbe_loader_01/{ghidra.log,import.json}`.

## Provenance and sources

The supplied XboxDev/XbSymbolDatabase URL returns 404; the loader itself links the
maintained [Cxbx-Reloaded database](https://github.com/Cxbx-Reloaded/XbSymbolDatabase/tree/20eced544726f5558c5a408458f38a086cc4e543).
Its library code is MIT, while signature files explicitly carry ODbL-1.0. Keep it
external as an analysis tool; do not describe the entire signature dataset as MIT.
The loader analyzer carries Apache-2.0 notices and bundled database licenses;
extract-xiso has its upstream modified BSD-style license. xemu's package includes
its component licenses. No source/database payload was copied into the runtime.

- [XboxXBERecomp pin](https://github.com/TGP482/XboxXBERecomp/tree/cc9edda3a821a4204dc28783f429b88a27ade4f9)
- [xboxrecomp pin](https://github.com/sp00nznet/xboxrecomp/tree/343b6d8901723b37ce568b2418c5df4e1fe1d223)
- [Ghidra loader release](https://github.com/XboxDev/ghidra-xbe/releases/tag/build-202610161023), source `b5171ca6aa1b9cf5267f81bc33356e785013fffe`
- [extract-xiso release](https://github.com/XboxDev/extract-xiso/releases/tag/build-202609111233), source `3f5b62cfe68f000b0e3c8a30104973f3a297948e`
- [xemu release](https://github.com/xemu-project/xemu/releases/tag/v0.8.139), [guest debugging](https://xemu.app/docs/dev/debug/guest/), [required files](https://xemu.app/docs/required-files/), [CLI](https://xemu.app/docs/cli/)

Official release downloads, with locally measured archive SHA-256 (not separate
publisher-signature verification):

| Archive | SHA-256 |
|---|---|
| ghidra_12.1.4_PUBLIC_20261016_ghidra-xbe.zip | 339b2f67563bbb8b5217740319b7f3eae9e9bbacf1f3a8aa29151f7ecb7d5152 |
| extract-xiso-Win64_Release.zip | fc891dfa72f08e3838a2f8b7ec34a8e4d61678da1cc8fee879677f00bf114ce3 |
| xemu-0.8.139-windows-x86_64.zip | fbb14dd7ea08120ca9ec99c955758786645af16a5058250553b3b7d7592e8701 |

Subsequent D3D11 capture/replay identified costly identity combiner tails;
see RENDERER_UPLOAD_DIAGNOSTICS.md. These tool results do not justify another
renderer migration, speculative signature substitution or repeated playthroughs.
