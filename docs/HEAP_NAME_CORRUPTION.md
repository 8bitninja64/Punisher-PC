# Effects corruption from heap ownership lookup — 2026-11-18

The recorded curve crash is caused by a GP audio transfer selecting the wrong
physical backing after heap blocks are merged. This is supported by a captured
damaging store, its native symbols, allocator state at that store, and an
independent synthetic reproduction using the real runtime allocator/resolver.

## Captured writer

`effect_header_write_03` observes descriptor 00517BE8 publish header 81AEB028.
Its valid first word is 41BAAB18, matching offset 0x28 in the original decoded
rat02 asset. The pointer starts inside that asset, not at its file header.
The watch then catches APU thread 1292 changing that word to 00FD7355 through
host address 81AFB028. Native symbols resolve the stack to
`punisher_gp_physical_copy` and `physical` in the GP runtime. The operation is
a 64-byte write to physical 01AEB020; the dump stops after its initial store,
with some following header fields still intact.

Both the named-RAM bit and contiguous-allocation bit are set for this page.
The correct live named heap block is record 85, base 01AA12C0, size 60000.
There are 227 records. Empty records 112–115 have zero addresses after merging.
The old binary search starts at record 113 and treats its zero as an ordered
address. It skips the correct block and eventually selects free record 111,
base 01B83330, size 3E0. That record starts *after* the requested address, but
the old final check tested only its end. It therefore reports an unnamed/free
block and routes GP output into the separate contiguous allocation containing
the effects resource. The later curve lookup consumes those overwritten bytes.

Private evidence: effect_header_write_03/watch.log, write_watch.dmp
(3,398,664,765 bytes), mapping_at_write.json, writer_symbols.txt and exact
diagnostic_build/. The immutable save fixture remains unchanged. The harness
stopped its own target after the capture at 157.218 seconds; this was not a
game crash or performance measurement.

## Correction and independent reproduction

Patch 45 changes only the heap ownership search. Binary search now compares
nonempty records, skipping empty records within each search interval. A final
lower and upper bound check confirms containment. Allocation placement,
coalescing, GP instructions, audio data and game code stay unchanged. Merely
keeping old addresses in empty records would be insufficient: later splitting
can reuse a record past other empty records' old addresses.

`test_heap_name_churn` uses a synthetic XBE and the actual allocator/APU/GP copy
helper. Five allocations plus a merge reproduce the wrong backing directly.
Four hundred deterministic allocation/free/name cycles then cover splitting,
alignment, newly named blocks, unnamed neighbors and untouched alternate
storage. Its oracle is explicit allocation ownership and naming, not a second
call to the faulty resolver. The original runtime fails 31,730 of 147,520
checks; the correction passes all 147,520. Both logs and the failing test
executable/PDB are retained under heap_name_churn_01.

Corrected native executable:
40594b7bdf07052e838d7806a10d4dd01dba2332d9d6ef40b426f03202ad96d3.
PDB: 5e920cdcc6d713203b30fd18135e82222a9e5932c713ae0d7b6dd0a2686589cb.
Four patch-stack tests pass (3.276 s). Full native regression passes 80/80
(109.53 s). `heap_name_reference_unpaused_01` completes 600 intervals at
25.9896 fps (mean 38.4769 ms, p95 44.7171 ms), exit 0 at 133.750 seconds,
no faults and unchanged fixture. Fresh scene00003.bmp shows the expected
Crackhouse room, score 0002276 and ammo 008. This accepts the bounded runtime
gate, not full-mission stability or an allocator performance comparison against
the failed earlier build. Same-executable HRTF evaluation is next.

## Diagnostic attempts and limits

The first title watch missed publication and ended in the same curve fault.
Its retained context had cleared main-thread debug registers. Periodic auditing
then confirmed one cleared context live and recovered it; the clearing
operation itself is not identified. Seven synthetic cases verify alias/new-
thread coverage, rearming, timeout detach and unrelated exception forwarding.
The second title watch caught publication but no overwrite before its 150-second
bound. Its observation also disproved the initial expected-word assumption
(6 from the file header). The third used the original asset's actual runtime
word and a 180-second bound, and captured the damaging GP store. These failed
and inconclusive attempts are retained; no performance values are accepted
from debugger runs. No more title watch is needed for this defect.

The fix does not unify the runtime's separate physical backings, establish
allocation lifetime across concurrent frees, implement EP, verify the full
campaign, or resolve the older post-death TLS failure. GP/JIT and optimized
HRTF remain opt-in until their separate runtime/performance gates are reviewed.
