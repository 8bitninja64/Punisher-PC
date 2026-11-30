# Overlapping instruction entries and truncated bodies

The generated strict-stop audit found four remaining sites: SGDT and a far jump
in a real descriptor-switch helper, a reported HLT in XNET, and SALC in an
unreached heuristic BINKDATA entry. The latter entry also supplies the sole
unresolved branch target. Keep strict diagnostics; a count of unsupported
mnemonics is not evidence that each is an executed instruction.

Read-only Ghidra 12.1.4 exports from the verified direct XBE import show that
0x002D6A22 is the F4 displacement of `MOV [EBP-0xC],AL` at 0x002D6A20. A second
candidate entry decodes that byte as HLT. The original builder bounded the real
routine at that candidate, stopping after the MOV at 0x002D6A23. The generated C
then returned without its real epilogue. Ghidra follows the routine through
`RET 4` at 0x002D6AC9, ending at 0x002D6ACC.

Runtime/framework patch 38 changes only function discovery. When a walked
instruction crosses the next candidate, the builder tries the next boundary.
It retains both entry candidates: overlapping x86 instruction streams can be
valid. It does not rewrite generated C, discard arbitrary call targets, or add
a silent HLT implementation.

Full isolated rediscovery changes the bounds of two parent routines:

| Parent | Old exclusive end | Corrected end | Independent evidence |
|---|---|---|---|
| 0x002D6A08 | 0x002D6A23 | 0x002D6ACC | Ghidra: MOV operand at false entry; RET 4 |
| 0x00332B39 | 0x00332B84 | 0x00332C07 | Ghidra: CMP operand contains entry 0x00332B7E; RET 8 |

The latter routine's 0x00332B63/0x00332B6D aliases acquire the complete tail;
three redundant tail aliases disappear. Function count changes 11,151 -> 11,148.
Supported func_id/ABI/recompiler stages translate 11,150 entries with no reported
failures and one unchanged unresolved stub. A function-by-function C comparison
finds exactly four changed bodies, the three removed aliases and no new bodies.
Seven generated files change, including declarations/dispatch; all replacements
and the previous validated executable/PDB/receipt are preserved privately.

## Validation

- All 157 upstream/project disassembler tests pass. The previous implementation
  fails exactly the two new overlap cases; aligned boundaries and ordinary
  terminal instructions retain their expected behavior.
- `python scripts/test_function_boundaries.py` compiles both synthetic generated
  bodies. The old six-byte boundary fails the stack/frame assertions; the
  corrected twelve-byte body passes. No generated statements are edited.
- An additional private probe compiles the exact old and corrected game routine,
  injecting only the lookup-failure and kernel-call test dependencies. Old:
  ESP=0xFE4, one raise, no lookup/lower. Corrected: ESP=0x1008, EAX=0x2726,
  original frame/callee-saved registers, one raise/lookup/lower. This is isolated
  error-path coverage, not live networking or a fix for the old TLS crash.
- Full native rebuild passes all 47 tests in 90.14 seconds. All 38 recorded
  framework patches reproduce. The rebuilt executable SHA-256 is
  `03ef20022f0dbfa247467c281612df44eee6125fee47110980f918ca858f97b4`.
- One quiet automatic checkpoint run (`function_boundaries_unpaused_01`) exits
  zero after 300 measured intervals: 33.4768 fps, mean 29.8714 ms, p95 33.2118 ms.
  The fresh completed scene was viewed: expected unpaused room, score 2276,
  ammunition 008, rendered character/HUD. No strict faults; fixture unchanged.
  This is integration coverage and absolute throughput, not an FPS gain claim.

Evidence: `private/analysis/translation_stops_01` (six Ghidra exports and receipt),
`private/analysis/boundary_fix_01` (isolated pipeline, comparisons, backups,
promotion receipt and network_error_probe.json), and
`private/test_evidence/function_boundaries_*` (tests/build logs).
The prior validated native build is `private/test_evidence/lighting_reuse_validated_build`.

Pinned pytest 8.4.2 was installed into the authorized `_Tools/python-test-tools`
directory, leaving global Python unchanged. The upstream suite is run with that
directory and `external/xboxrecomp` on `sys.path`; install provenance is recorded
in `private/test_evidence/pytest_install.log`.

The real descriptor-switch SGDT/far-jump path still needs a guest GDT model if it
is reached. The BINKDATA entry has no direct callers in the current database and
has not been observed at runtime. Neither is replaced with success behavior.
