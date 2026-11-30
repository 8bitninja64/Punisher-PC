# Read-only native thread CPU census

`census.py` enumerates one process's threads, records CPU counters and cycles,
and retains opened handles until collection ends. It never suspends threads,
changes affinity, writes target memory, or changes rendering/game behavior.
Identity includes creation time, so reused numeric IDs are not merged. Thread
creation/exit between snapshots can be missed; endpoint gaps, API failures,
capacity and process-minus-thread CPU residual are explicit.

Run `python tools/thread_census/test_census.py UNUSED_OUTPUT_DIRECTORY` for a
real busy/idle/exiting-worker fixture and missing-endpoint/identity controls.
`prepare_runner.py PRIVATE_OUTPUT_DIRECTORY` produces a private copy of the
existing checkpoint harness with an external observer. Native files remain
unchanged. The copied runner marks the capture as diagnostic before launch.
The observer waits for the measurement trigger and start marker, samples every
100ms, and has a15-second sampling deadline. Use120 frames, not a long run.

The capture starts after externally observing the log marker and ends after
process exit. It is not aligned exactly with internal completed-flip boundaries.
Snapshot begin/end timestamps and process CPU brackets are retained. The helper
CPU total includes the benchmark Python process during observation and has
coarse quantization; a zero fixture reading does not prove zero overhead.

Thread start addresses identify entry ownership, **not hot instructions or
blocking causes**. Own code can be resolved offline with the existing LLVM
symbolizer after checking exact executable/PDB hashes. A driver module label
does not identify a particular driver operation or GPU duration. Modules are
inventoried after loading; dynamic changes can leave addresses unresolved.

The counter contract follows Microsoft's [GetThreadTimes documentation](https://learn.microsoft.com/en-us/windows/win32/api/processthreadsapi/nf-processthreadsapi-getthreadtimes).
Optional entry-address lookup dynamically loads [NtQueryInformationThread](https://learn.microsoft.com/en-us/windows/win32/api/winternl/nf-winternl-ntqueryinformationthread);
failure remains unknown rather than becoming a fabricated address.

## Verified current-build result

Fixture `thread_census_fixture_01` matches2015.625ms process/thread CPU exactly,
distinguishes busy/idle/exited workers, and passes missing-endpoint and reused-ID
controls. Maximum collection1.919ms. Native `thread_census_live_01` uses unchanged
3cfd26d7, completes120 flips cleanly with unchanged save fixture, and has a
reviewed live textured scene00004 (2276/008). No native speedup is claimed.

External window3799.9833ms: process/thread CPU both8593.75ms, no API errors or
missing endpoint identities. Helper process CPU62.5ms; maximum collection4.3071ms.
The internal frame window is3577.909ms, so do not subtract/merge the two windows.

| Thread entry owner | CPU ms in external window |
|---|---:|
| Graphics worker `nv2a_ack_thread` |3328.125|
| Initial process thread / game host |2437.500|
| Audio worker `mcpx_apu_frame_thread` |1156.250|
| NVIDIA `nvwgf2umx.dll` worker |1125.000|
| Presentation `fb_thread` |328.125|
| USB `ohci_thread` |171.875|
| `kernel_timer_thread` |31.250|
| XAudio worker |15.625|

Threads overlap. Their CPU times are not extra frame wall. This accounts for
the earlier two-thread residual; it does **not** prove audio/driver contention
caused the rejected decoder's tail regression. No audio bypass, HRTF retry,
driver-thread suppression, fence relaxation or pacing change follows.

Evidence and exact symbolized entries are retained under
`private/test_evidence/thread_census_native_01`. The broader unresolved engine
question remains submission ownership: original PFB publication is distinct
from GPU completion in xemu, but this host walker also has concurrent GET edits
and guest-resource lifetimes. Audit those existing boundaries with retained
Ghidra/xemu evidence and the actual walker fixtures before changing any ack.
