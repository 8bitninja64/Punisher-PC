# Native matrix multiply (PUNISHER_NATIVE_MATMUL, opt-in) - 2026-11-28

**What.** The title's 4x4 matrix multiply at 0x002921A6 (stdcall out, a, b; `ret 12`)
is called about 19,000 times per frame in active play. The game-thread profile
(`private/test_evidence/game_prof_02`) puts it at about 7% of the game thread.
`src/probe_audio_capture.c`, the recompiler's manual file, defines it by hand; the
generated body stays available as `sub_002921A6_gen`.

**Exactness.**
- Each element is computed as the generated x87 code does:
  `(p0 + p2) + (p1 + p3)` with `p_k = a[r][k] * b[k][c]`.
- Every operation runs in double, narrowed by the precision-control word as
  `RECOMP_FP_PC` does, and is stored as float.
- All three generated paths compute that from the original inputs: plain, in place on
  b, and a == b == out through a stack copy of b.
- These effects are reproduced: eax, ecx and edx, esp (+16), g_seh_ebp, the pushed
  register slots, the copied stack temporary, and the overwritten argument slot.
- Partially overlapping matrices, or addresses outside plain RAM, use the generated
  code.
- Not reproduced: the stale values left in freed x87 stack slots, which valid x87 code
  never reads.

**Modes:**
- `PUNISHER_NATIVE_MATMUL=1`: native;
- `=2`: verify, which plans natively, runs the generated code, and stops (exit 96) on
  any difference in memory or registers;
- unset or `0`: generated.

Benchmark: `--native-matmul 1|2`.

## Evidence (private/test_evidence/native_matmul_01)

**Verify run.** Full active workload: 17.1 M calls identical, exit 0, no faults.

**AB/BA** (pre-declared, launcher defaults incl. draw merge, game vsync on):

| | median mean | median p95 |
|---|---|---|
| reference | 14.50 ms | 17.80 ms |
| native | 14.32 ms | 17.22 ms |

- Mean -1.3%, p95 -3.3%; every pair favours native.
- It **failed** the declared mean gate (at least 3% lower), so it is not a default.
- The game thread spends about 44% of its time waiting at the end-of-frame fence wait
  (`sub_00194970`), so shortening its compute shows up only partly in frame time.

ctest 107/107 with the manual-file change and its test stub.
