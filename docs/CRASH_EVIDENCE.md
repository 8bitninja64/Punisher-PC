# Local crash evidence

The later hardware watch proves the damaging writer and allocator defect;
see HEAP_NAME_CORRUPTION.md for the exact store, fix and synthetic control.
This supersedes the unresolved-writer statements in the earlier evidence below.

## Scalar failure and damaged resource headers — after 8293615

`gp_span_reference_unpaused_01` uses scalar HRTF, actual GP/JIT, strict image
separation and the subpage-span fix. The expected saved room is visible in
scene00002.bmp. The run exits 0xC0000005 at 123.515 seconds before completing
measurement. The immutable fixture is unchanged. Its full dump is
3,400,177,099 bytes; exact failed exe/PDB/receipt are retained in failed_build/.
HRTF optimization is therefore not a necessary trigger. No candidate run or
new FPS result is accepted. The span fix remains independently verified but
does not resolve this crash.

Read-only Memory64 inspection with the exact PDB and original Ghidra caller
identifies this chain (guest addresses): EBP 81BA8DD0, object+454 -> descriptor
00517BE8 (drgboat_rat02.vfx), descriptor+28 -> header 81AEB028, header+14 ->
000A9FE5. That last value points inside code instead of a curve array. Entry
index 3 interprets code bytes as count 3EEBE97C and pointer 9A083589; the
translated lookup then faults at host 9A093589. The neighboring rat01 header
81AE5028 is also damaged. Both have repeating 24-bit values. This shape is
not proof of the writer's identity.

Original rat01 asset float data survives nearby. A private bounded decoder
checks all 599 nycrack2 VPP entries and their zlib lengths/checksums; the float
pattern matches rat01 data, while neither damaging pattern appears in the
decoded archive. An earlier exploratory extraction incorrectly advanced by
decoded rather than stored length and is retained as invalid evidence only.
No original asset was changed. Current tracked renderer targets 8308C000 and
831B8000 do not overlap either header; this snapshot cannot rule out earlier
GPU/image writes. Physical low RAM contains different data at the same number.

`tools/write_watch` uses four hardware write breakpoints: descriptor pointer,
contiguous header, tiled alias and renderer private alias. It does not patch
instructions, uses a bounded timeout, forwards unrelated exceptions, clears
its registers and detaches. A private spec pins executable/PDB hashes and
reviewed offsets. Six synthetic child cases pass before title use, including
all three aliases written from new threads and safe timeout/exception behavior.
The diagnostic harness clones the immutable benchmark save, retains the exact
build and stops its own target after evidence. Performance is not measured.
The first title watch misses publication and ends in the same curve fault.
Rearming is then independently tested, and the original asset corrects the
expected-header-word assumption. The third watch captures the damaging GP
store. See HEAP_NAME_CORRUPTION.md for all three outcomes and the search fix.

## Curve lookup failure and benchmark dump coverage — 2026-11-18

The HRTF candidate gate `hrtf_candidate_unpaused_01` reaches the saved room,
then exits 0xC0000005 before measurement. Guest 00020B80 receives base FFFFFF00
and count 44156405; its first curve read faults at host 10000FF00. Original
Ghidra disassembly confirms the curve lookup and caller 00021120 loading the
pointer/count from guest object data. Translation at the read agrees with the
original. There is no evidence yet identifying where the invalid data arose,
or proving the HRTF candidate caused it. Do not replace the lookup with a stub.

The benchmark previously did not enable the launcher's dump path. This failure
therefore has registers and exact archived executable/PDB, but no guest memory
dump. It is distinct from the historical TLS fault below. Private read-only
Ghidra evidence is analysis/curve_crash_01; failed build is under the candidate
evidence directory. No repeated title run was made to seek either fault.

Benchmark now sets a unique dump path and `PUNISHER_CRASH_FULL=1`; the actual
writer adds MiniDumpWithFullMemory. On nonzero exit it uses the launcher's
existing exact-build preservation helper. Normal play retains its smaller dump
default. A full-dump fixture verifies a real committed memory marker in the
Memory64 stream, besides exception/context/thread information. A synthetic
child fault through the actual benchmark also verifies dump and build archive.
Both native crash cases and six Python benchmark cases pass. Logs are under
private/test_evidence/hrtf_native_build_01. Full dumps stay private.

## Historical TLS failure

The historical `region_control` failure occurred at 2537.234 seconds, after a
death/reload. Its log reports access violation at native `sub_002921A6+0x2616`,
fault address 0x58. The original native inspection identified a TLS-array load,
but there is no register snapshot or minidump from that failure. Later reloads
did not reproduce it. Current code/symbol offsets cannot identify the old native
instruction reliably after rebuilding. Its root cause remains unknown.

The existing dump writer is now isolated in `src/probe_crash.c` and called before
the host diagnostic reads guest TLS or walks guest memory. Supported host-template
preparation makes only this ordering change. No game function or exception result
is replaced. The game is not restarted repeatedly to seek the rare failure.

`play_native.py` gives each session a unique private `.dmp` path beside its log.
After a nonzero, non-interrupted child exit it preserves the launch-matching
executable, available PDB and build receipt in a sibling `.build` directory.
The manifest records hashes and whether the PDB matches the receipt's hash.
An unknown/missing/mismatched PDB is not labeled verified; an executable changed
since launch is rejected as evidence of that failed build. Existing archives
are not overwritten. A normal exit does not copy a build.

Dump writing remains best effort in the faulting process. Microsoft recommends
an external writer when possible and requires serialization of concurrent
DbgHelp calls. Normal play disables stack sampling; enabling diagnostic sampling
still has an existing concurrency limitation. This change does not claim to
solve loader deadlocks, stack exhaustion or all corrupted-process failure modes.
See [MiniDumpWriteDump](https://learn.microsoft.com/en-us/windows/win32/api/minidumpapiset/nf-minidumpapiset-minidumpwritedump).

## Verified coverage

- The actual writer handles an isolated guard-page write fault. Reading the dump
  confirms exception code, write address, thread ID, instruction/stack pointers,
  integer registers, thread information and module list.
- A separate synthetic child takes a real unhandled access violation through
  the actual launcher. It returns 0xC0000005 and leaves a dump, hashed build/symbol
  archive, unchanged fixture and released session lock.
- Missing/changed symbols, later rebuilds and existing-archive preservation have
  explicit tests. No game files are used by these crash fixtures.
- Full native 52/52 passes in 107.68 seconds. Focused dump retest and all seven
  launcher tests pass after adding the unhandled-child integration mode.

Logs: `private/test_evidence/crash_archive_*` and `crash_fixture_*`.
The caught-fault dump is `build/native/crash_dump_test.dmp`; temporary synthetic
launcher files are removed by their test. Future real failures stay under
`private/play/logs`. No new game session was needed for this milestone.
