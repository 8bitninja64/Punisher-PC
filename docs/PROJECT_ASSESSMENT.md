# Initial feasibility assessment — 2026-11-16

## Observed input

| Field | Result |
|---|---|
| ISO | Punisher, The (USA).iso |
| Bytes | 7,825,162,240 |
| SHA-256 | 42545c2d0bf3bffad428105f65c0cb47dc698b28e08f2df1a67903fd01e5d5bc |
| Format | Full-disc layout, XDVDFS game partition base 0x18300000 |
| Extraction | 426 files, 2,927,486,953 bytes; all compared byte-for-byte to ISO extents |
| XBE | default.xbe, 4,222,976 bytes |
| XBE SHA-256 | 890b23438f510c2b716eadc0da98040dcd927059d63a292fbe11a557771b5aa3 |
| Title / ID | The Punisher / 0x54510018 |
| Certificate | Retail, North America + Japan region flags, version 1, disc 0 |
| Dates in XBE | Build 2004-12-07 21:12:59 UTC; certificate 2004-12-10 20:28:39 UTC |
| Layout | 36 sections, base 0x10000, image size 0xDC8620 |
| Entry / thunks | 0x001CAF64 / 0x00338640, 152 imports |
| Libraries | 11 library records, build 5849; includes D3D8LTCG, XACTENLT, DSOUND, XONLINE |
| Init flags | 0x80000005; utility cache allocation requirement 64 KiB |

The filename alone does not prove region, revision, or Redump identity. Certificate metadata and hashes above identify this local input; no external dump-database match was established. Original ISO and PC installation remain untouched.

## Real framework comparison

| Test | XboxRecomp | XboxXBERecomp |
|---|---|---|
| Pin | 343b6d8901723b37ce568b2418c5df4e1fe1d223 | cc9edda3a821a4204dc28783f429b88a27ade4f9 |
| Parser | Pass, 152 imports | Pass, correct title/entry |
| Discovery | 11,150 candidate functions; 1,055,023 decoded instructions | Raw probe: 12,725 candidates, 910,223 analyzed instructions, 330 jump tables, 309 overlapping decodes |
| ABI | 11,150 heuristic records; 1,097 thiscall | XDK scanner: 122/243 functions and 6/12 data; 20 unresolved ABI mappings |
| Generation | 11,152 translated, zero reported failures, 1,930,943 lines; 1 unresolved stub, 6 unsupported mnemonic categories | Scanner config rejected at BinkNextFrame `["?"]`. Separate raw translation without HLE symbol replacements succeeds, 71 files / about 303 MB, 28 unsupported mnemonic categories |
| Compilation | Linked native x64 Windows probe with symbols | All 64 raw game partitions compiled to objects with Clang; no linked game runtime |
| Execution | Real entry and early kernel calls execute; boot exits through HalReturnToFirmware(2) | Not executed |

Generation success does not establish accurate function boundaries, ABI recovery, jump tables, or instruction semantics. Raw alternative translation is deliberately separate from its rejected HLE configuration; no unresolved ABI was guessed or silently defaulted. Unsupported raw decode categories may include data misidentified as code.

**Provisional selection: XboxRecomp for early runtime bring-up**, because it produced a linked executable and reaches guest startup with this input, while the alternative currently needs substantial XDK ABI work. This is a reversible engineering decision, not a claim of superior eventual performance. XboxXBERecomp remains a candidate for API-level D3D12 integration. No framework is yet verified compatible with gameplay.

## Startup diagnosis

Initial native probe resolves 152/152 kernel thunks and executes translated startup, thread, memory, file and utility-drive code. It then launches the dashboard error path and requests firmware routine 2; the host returns exit code 0, which is **not** a gameplay pass. Detailed trace identifies a failed utility-volume cluster check: runtime reports 16 KiB everywhere, while this XBE's init flags select 64 KiB. The guest compares the reported sectors-per-allocation-unit times bytes-per-sector against that requested size, returning 0xC000014F on mismatch. An unsupported virtual-volume dismount request also appears; do not assume it is the root cause.

Private evidence: xbe_parser.log, extraction_manifest.json, disasm.log, abi.log, recomp.log, sdk_symbols.log, sdk_recomp.log, sdk_recomp_raw.log, sdk_object_compile.json, native_rebuild.log, native_startup.log, native_kernel_trace.log.

## Toolchain verified

Python 3.12.10; Capstone 5.0.7; Git 2.56.1.windows.1; GitHub CLI 2.102.0 (not authenticated); CMake 4.4.4; Visual Studio Build Tools 17.14.37710.0; MSVC 19.44.35229; Clang 19.1.5; Windows SDK 10.0.26100.0. Ninja exists in VS tools but was not needed. No Ghidra, xemu or Cxbx execution was performed. No system installs were necessary. MSBuild worker execution stalled in the sandbox; approved host execution completed builds. MSVC cannot compile the alternative's GNU attributes; ClangCL successfully built its tools. Upstream XboxRecomp Debug configuration combines /O2 and /RTC1; RelWithDebInfo works, with /Od for the large generated game units.

## Source research and applicable patterns

Reference checkouts are separately tracked in external/; exact inspected revisions are recorded in dependencies.json. Their reported gameplay is upstream evidence, not independently tested here.

- [XboxRecomp](https://github.com/sp00nznet/xboxrecomp): read getting-started, parser/disassembly/ABI/codegen and host template sources; kernel bridge, volume queries, NV2A, APU and input architecture inspected. Runtime contains LGPL components documented in NOTICE despite MIT top-level license. Preserve component licenses. Explicit private paths avoid shared generated output. All executable sections need attention, not only .text.
- [XboxXBERecomp](https://github.com/TGP482/XboxXBERecomp): reviewed README, CMake glue, XDK 5849 signatures/layout, analysis and codegen sources, kernel files and freestanding generated-code interface. ABI placeholders intentionally reject unsafe configurations. Game-specific overrides are preferable to editing generated code. Current native backend is Windows D3D12/XAudio2/SDL3.
- [BLACK](https://github.com/TGP482/BLACK-XBERecomp), inspected 10b8464fa06ebd6e54e814b250e9e3554a48ef1c: README, CMake, config and hook structure. It overrides substantial SDK graphics/audio/app files; build fetches SDK main when a local SDK is absent, so there is no unique pinned SDK in that path. Reuse separation of game hooks and user-owned assets, not title addresses.
- [SCDA](https://github.com/TGP482/SCDA-XBERecomp), inspected 86686d585292ffd56d436d29734ca1da4570275a: README, config, common/game source, frame-timing fixes. Per-frame effects need individual timing corrections, not merely uncapping FPS. Its SDK fetch is likewise main-dependent; no exact universal SDK revision inferred.
- [DOAXVB](https://github.com/NoRain211/doaxvb-re), inspected edd2a3822152e64c127367f6cfca9a8bf890cc3f: README, building/status and runtime structure. Lifter submodule is 4500b88f25275cfcbc6c413842d9f84e102333e4 in NoRain211/xboxrecomp. Private setup receipts and generated-file hashes are useful; Linux uses SDL3/Vulkan. GPL-3.0-or-later runtime is a reference, not copied into this project.
- [Def Jam](https://github.com/vyanhursky/DefJamFFNY-recomp), inspected a5479de7c62c4cf2801a006b56a3b30398475b37: README, native Linux/Steam Deck build guide, test harness, CMake and dump manifest. Lifter submodule is 8e61aec4f2506aa5faf20f78154d26bf7a0a1fc5 in vyanhursky/xboxrecomp. Vulkan/SDL3 portability and target-compatible Linux library versions matter; scenario tests distinguish startup, fights, visual and save behavior.
- [Burnout 3](https://github.com/sp00nznet/burnout3), inspected 3c85ed7777886f4a8f805cb243b123b1b82cf375: README, boot/architecture, configuration and host source. Pins XboxRecomp afeb69f because newer revisions regressed startup. Its documented early-boot fixes show why runtime version pinning and raw guest stack diagnostics matter. Software NV2A performance is a known limitation, not a desirable final performance baseline.

The latest commit subjects and checked-in resolved-problem narratives were inspected. A systematic review of GitHub resolved issues/history across every project is still pending; shallow snapshots do not constitute that review.

## Runtime follow-up

Local tested patches correct the requested cache allocation unit and a translator sign-flag join defect. Regenerated native code passes those earlier stops, opens legals.vpp and reaches graphics initialization. Matching 5- and 30-second watchdog captures localize the next unresolved wait to the D3D initialization chain. This remains pre-menu bring-up, with no verified rendered frame. See PROGRESS.md and patches/README.md for evidence and reproduction.
