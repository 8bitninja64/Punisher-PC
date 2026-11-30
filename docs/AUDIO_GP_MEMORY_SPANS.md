# GP physical transfer boundaries — 2026-11-18

The existing GP bus adapter resolves the first byte of each 4 KiB page and then
copies the remainder of that page. The APU resolver is finer grained: adjacent
heap blocks can select different physical backings inside a page, and image
bounds can also lie inside a page. A bulk copy can therefore read the wrong
backing or overwrite memory that per-byte resolution would leave untouched.

## Reproduction and correction

`tests/test_audio_gp_memory.c` uses the actual allocator, actual APU resolver
and the GP copy helper used by the runtime. Only a synthetic XBE is loaded.
RAM and contiguous-window bytes have distinct sentinels. Expected destinations
come from resolving each physical byte independently; both the selected and
unselected backing are checked after writes.

The unchanged page-only algorithm fails 8,293 of 16,895 heap-boundary checks.
The first heap-span correction passes, but expanded image-edge cases expose
195 failures. The final correction passes all 17,226 checks. Both directions,
multiple boundaries with identical start/end backings, unaligned transfers,
ordinary page crossings, multiple pages, free/rearm and rejected ranges are
covered. The old algorithm remains a separately compiled failing control.

Patch 44 adds a bounded span resolver. Heap classification and the next block
boundary are sampled under the same existing shared lock. Unknown gaps use
one byte conservatively; ordinary blocks need one lookup per span. Image
edges and physical page boundaries also shorten copies. Single-byte resolver
selection order is unchanged; the fix makes bulk copies honor it. This does
not unify overlapping physical allocations or make concurrent free/use valid.

The runtime retains one bus-trace transaction per request, unchanged data
format and address validation. `src/audio_gp_memory.h` is shared with the
regression fixture. No guest/game or DSP instruction is modified. An initial
patch-generation text anchor failed before writing the patch; corrected anchor
and normal reviewed stack application succeeded. No unrecorded donor edit.

## Evidence and limits

Private evidence: gp_subpage_01/before.log, image_control.log, final_direct.log,
focused/final CTest logs, complete build log and source receipt. The preceding
6ae8fa9c executable/PDB/receipt is preserved in before/.

Native exe: 82df6ea8cab7f55b15deecd99bc3ec9041c2a5e213e15fe7edd0c2f92f605892.
PDB: ede00d8d135ca1dd3fb2fa864e353dfb44f7f67411245fc13bc52e22891059a1.
The focused positive/negative pair and all 79 native tests pass. The following
same-build scalar saved-scene gate faults before measurement completion; see
CRASH_EVIDENCE.md for the retained full dump and damaged effects-header chain.

This proves a real adapter defect, not the origin of the earlier invalid
curve pointer/count. The earlier candidate failure has no full dump; the new
scalar dump identifies damaged headers. A later hardware watch identifies the
GP writer and a separate heap lookup defect; patch 45 resolves that cause with
a failing synthetic control and passing saved scene (HEAP_NAME_CORRUPTION.md).
The span fix alone does not resolve that failure. GP/JIT and
the HRTF candidate remain opt-in pending runtime/performance acceptance.
