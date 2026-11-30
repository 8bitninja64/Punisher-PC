# Title reachability audit for inline candidates

The offline decoder/transform discrepancies are real fixture failures, but no
Punisher rendering defect has yet been attributed to them. Keep the candidates
offline and deprioritize this branch until a title capture shows relevant input.
Do not spend another playthrough merely to populate an unsupported hypothesis.

Read-only Ghidra audit of the original default.xbe project scanned 868,576 existing
instructions and yielded 13 immediate/displacement candidates whose low method
bits match 0x1818. Source inspection gives:

| Value | Hits | Observed use |
| --- | ---: | --- |
| 0043F818 | 5 | Data address passed to routines, not a confirmed packet word |
| 0037B818 | 1 | Object/table pointer store after constructor-like call; not a confirmed packet word |
| 00D9B818 | 1 | Base address used in an array-processing loop |
| 00005818 | 4 | LEA object-member displacements |
| 003ED818 | 2 | Atomic compare-exchange lock address |

Generated counterparts: recomp_0010.c:3510, recomp_0026.c:11031,
recomp_0033.c:15169, recomp_0090.c:1725, plus the Ghidra instruction addresses in
private/test_evidence/inline_title_01/ghidra_candidates.json. These are private
analysis references; no title code was added to public sources. The generated
files were read, not edited. The raw byte-pattern scan is deliberately retained
as candidate-only evidence: constants and repeated data generate false positives.

The retained recorded_registers.json fixture contains five draws and zero inline
words. It explicitly lacks complete initial state/per-draw resources, and is not
a whole-frame or campaign coverage oracle. Dynamic/computed packet headers and
unanalysed code remain possible. Do not claim that INLINE_ARRAY is unused globally.

Executed Ghidra with -process default.xbe -readOnly -noanalysis -max-cpu 1 and
-postScript AuditInlineHeaders.java; exit 0. The project/XBE were not modified.
The summarizer records hashes and limits without turning an empty observation
into a global reachability claim. No new game run, tool installation, production
patch or benchmark promotion. Evidence: private/test_evidence/inline_title_01.

Next priority: a bounded quiet current-build measurement against the provisional
frame-budget gate, followed by the documented bounded functional scenario if it
passes. Recent diagnostic 35 FPS is not quiet acceptance. Do not reopen rejected
upload/grouping changes without a new measured mechanism.
