# DSP conditional-execution correction — 2026-11-18

The live C/JIT mismatch reported at f90a367 is resolved. It was a missing
instruction form in the pinned C interpreter, not a discrepancy in the JIT.
Original game code and the pinned donor checkout remain unchanged.

## Localization

Bounded offline snapshots compare 8,192 words of X/Y and bootstrapped P memory
after each of the first 512 frames. In gp_state_diff_02, C/JIT memory matches
through frame 367. Frame 368 changes only X:01cd: C produces 001ec0, JIT 001e10.
The following frame's DMA read then differs by 176 bytes. The earlier probe
gp_state_diff_01 read untouched program-memory poison and correctly triggered
a donor assertion; the refined probe excludes that uninitialized P tail.
Assertions were never disabled.

The isolated C watchpoint identifies a conditional CLR instruction on the path
that updates the delay offset. The C decoder misreads the IFcc encoding as a
parallel register move, executes CLR unconditionally and corrupts its flags.
That drops a positive offset which should have survived the condition test.

The [DSP56300 Family Manual, Rev. 5](https://www.nxp.com/docs/en/reference-manual/DSP56300FM.pdf),
pages 13-74/75, specifies conditional ALU execution: a false condition preserves
the destination and CCR; IFcc also preserves CCR when executed, while IFcc.U
retains the operation's condition flags. The encoding distinguishes these
forms from ordinary parallel register moves. The correction checks that form
before register-move decoding and reuses the donor condition/ALU operations.

## Verification and integration

tests/test_dsp_conditional.c checks all 16 conditions, 256 incoming CCR values,
both update forms, and four synthetic ALU operations: 32,768 cases. The
unchanged C donor fails all 32,768; the corrected C passes all. No title
instructions or data are in this fixture. The unchanged donor remains a
negative control in CTest.

dsp_ifcc_01 compiles the original/corrected fixtures and corrected replay
independently with Clang. Corrected C matches all physical bus accesses,
MMIO results and 6,204,416 output words across gp_clipping_trace_01 and
native_movie_pcm_strict_01. Zero-input controls fail at frames 453 and 732
respectively. Cycle accounting still differs and is reported separately.

scripts/prepare_dsp_ifcc.py checks the pinned clean donor, validates the exact
replacement site and produces two build-directory source files plus a hash
receipt. CMake builds this corrected C core and preserves the original donor
as a separate fixture library. The JIT DLL is unchanged. Native build receipts
now include the generator, generated correction, source include files and
correction receipt. The single-frame watchpoint also passes the complete trace
after correction, producing the expected 001e10 offset.

Native exe: 1e82bbbba2ab70e3ecea67b8db55aad81694d94e69f9121e9ba671bfc3ffe4b4.
Build: dsp_ifcc_native_build_01/build.log. Audio/DSP regressions: 22/22 in
0.84 seconds. Native MSVC C/JIT replay: gp_strict_replay_fixed_01, all positive
and zero-input checks accepted. The preceding full suite was 72/72 at f90a367;
the expanded suite has 74 cases, of which the 22 affected audio cases were run.
No new title launch/FPS/mission acceptance is attributed to this correction.

## Next gate

GP/JIT default promotion still needs output acceptance beyond the captured
prefix and startup state. The final-second transient in the 20-second strict
recording is not yet matched to original output. The strict-image fixed scene
measured 23.44 fps; further performance work needs attribution, and the
contiguous pool's 64,300-KiB high-water mark needs attention. These are separate
from the now-resolved conditional-instruction defect.
