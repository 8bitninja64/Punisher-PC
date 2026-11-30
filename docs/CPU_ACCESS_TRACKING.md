# CPU access tracking across aliases

Checkpoint base: 55b7905. The prototype lives in tools/access_probe and builds as
`test_alias_access`; it is deliberately NOT linked into punisher_probe.

## What works offline

Two CPU-visible mapped views share a section with one private renderer-service
view. At an externally quiescent epoch boundary both consumer views become
PAGE_NOACCESS. The first data access requests current bytes from a dedicated
owner thread. That worker alone owns the D3D11 immediate context and performs
staging CopyResource/Map/copyback through the private view. Only after completion
are consumer views exposed read-only. A first CPU write preserves current bytes,
marks the region written, and makes both aliases writable. Concurrent faulting
consumers are serialized; a stale read fault never downgrades a writable epoch.
The region is 64 KiB, dedicated and page-aligned; this is region-level tracking,
not independent dirty bits for every page or arbitrary suballocation.

Every synthetic GPU version performs a real D3D11 event-query completion wait,
including the deferred mode. Only CPU visibility is deferred; no semaphore is
falsely declared complete. The test uses the largest dedicated-memory hardware
adapter, NVIDIA RTX 3070 Laptop GPU here. A full CPU-provided texture update models
a new GPU version; this is a transfer workload, not rasterized gameplay.

Validation covers read-first and write-first access through both views, preserving
neighbor bytes, repeated reads, 32 epochs of eight concurrent readers/writers,
owner-thread service, actual staging readback, failed service staying inaccessible,
unrelated faults, execute/guard rejection, and cleanup. A negative control adds
an omitted alias: it reads stale bytes and writes without notifying the tracker,
proving that an incomplete alias catalog cannot authorize deferral.

## Bounded result

One initial CPU-copy fixture established fault behavior; it was then replaced by
a real D3D11 transfer fixture. In the GPU access-rate sweep (200 epochs per case):

| CPU-read fraction | Eager readbacks | Deferred readbacks |
| --- | ---: | ---: |
| 0% | 200 | 0 |
| 1% | 200 | 2 |
| 10% | 200 | 20 |
| 100% | 200 | 200 |

The first GPU sweep recorded eager/deferred wall times of 23.707/15.443 ms at 10%
access. These short synthetic timings are exploratory, not a stable speedup ratio
or game FPS estimate. The exact readback counts are the useful result: no readback
work is avoided at 100% access. Future promotion requires a demonstrated low CPU
access rate for real targets, not another blind checkpoint timing pair.

All 26 native tests pass in 28.39 s after the final failure checks. Evidence:
private/test_evidence/alias_cpu_access_01.log (initial CPU-copy fixture),
alias_cpu_access_gpu_01.log (GPU sweep), cpu_access_complete_tests.log and
cpu_access_complete_details.log (final suite and detailed output). No game run,
manual playthrough, production dependency edit or game memory protection change.

## Live integration gates

1. **Alias catalog and private renderer view.** The existing contiguous section
   handle is private inside xbox_memory_layout.c. Its public GetMappingHandle
   exposes the separate low-RAM section, so using that API would track the wrong
   backing. A reviewed runtime API must enumerate actual consumer aliases and
   supply a separate trusted view of contiguous storage, with lifetime handling.
   Low RAM remains a separate backing domain; unknown aliases force eager mode.
2. **Consumer quiescence during rearm.** arm/disarm/destruction require ALL
   consumers to be stopped externally. A handler lock is insufficient: after RW
   protection is granted, stores bypass the handler. Sequential protection of two
   aliases is not an atomic ownership transition. The running GPU poll loop is
   not a stop-all-guest-threads boundary. Do not suspend arbitrary threads while
   they could hold locks needed by the renderer service.
3. **Owner-thread request servicing.** The live GPU thread must service requests
   even while guest threads wait on fences; calling an immediate context from a
   faulting CPU thread or waiting for the same worker from that worker is invalid.
   Existing readback/upload/snapshot paths dereference guest pointers directly;
   these need controlled private-view access before any target is protected.
   The probe has an independent worker; it does not prove the live lock graph.
4. **Real ownership and lifetime.** Shared pages, partial GPU writes, overlapping
   resources, CPU-written reuploads, frees/address reuse and region destruction
   need explicit transitions. The probe fully replaces each GPU version and joins
   consumers before rearm; it does not establish those game lifecycle cases.
5. **Measure once coverage is complete.** First keep eager readbacks and compare
   access events against exact snapshots. Only then enable deferred visibility
   behind a switch and compare full output/callback ordering offline. Benchmark
   once that demonstrates avoided work. Fall back eagerly for uncertain regions.

The standalone prototype is not a generic process memory instrumentation library.
It owns its dedicated test mappings and assumes their initial protection is RW.
Do not install it on arbitrary game pages or use partial coverage to skip texture
checks. This is the concrete next integration contract, not a request to rerun
image-copy or stage-reuse experiments already shown unhelpful.

## Primary API references

[VirtualProtect](https://learn.microsoft.com/en-us/windows/win32/api/memoryapi/nf-memoryapi-virtualprotect)
documents page-granular protection and mapped-view constraints.
[EXCEPTION_RECORD](https://learn.microsoft.com/en-us/windows/win32/api/winnt/ns-winnt-exception_record)
describes access-violation operation/address information.
[AddVectoredExceptionHandler](https://learn.microsoft.com/en-us/windows/win32/api/errhandlingapi/nf-errhandlingapi-addvectoredexceptionhandler)
documents handler registration/order and removal obligations.
The implementation handles only its registered data ranges and propagates other
exceptions. PAGE_GUARD is not used because it is a one-shot alarm, not persistent
read/write ownership tracking.

## Integrated deferred readback (2026-11-17, after 7976bcc)

The opt-in PUNISHER_DEFERRED_READBACK path is now in the production renderer.
Runtime patch 30 exposes the actual contiguous section and its two public views;
low RAM is a separate backing and is never treated as another contiguous alias.
The renderer owns a third, private view. Only complete page-aligned linear targets
within the verified catalog qualify. Unknown, shared/overlapping and nonaligned
resources stay eager. Resize materializes and retires the old resource first.

This supersedes the previous live-integration requirements for a fixed context
owner thread and externally stopped consumers. Every renderer entry and access
handler now holds one recursive mutex. D3D11 immediate contexts may migrate
between threads when access is serialized (Microsoft multithreading introduction:
https://learn.microsoft.com/en-us/windows/win32/direct3d11/overviews-direct3d-11-render-multi-thread-intro).
Rearm revokes BOTH public views before comparing CPU bytes through the private
view or issuing GPU writes. Earlier stores are included in that comparison;
later accesses fault and wait for the same renderer lock. It does not suspend
arbitrary threads or wait on a worker that may itself be blocked on guest work.
GPU event completion still precedes semaphore release. First CPU access performs
real readback before exposing either alias. Exact texture comparisons remain.

Runtime patch 31 retires ranges passed to native ReadFile/WriteFile or guest
VirtualProtect before the host operation: kernel copies need not raise user-mode
faults. Exclusions persist across both aliases and future resource creation;
temporary unprotection would permit unsafe rearming during I/O. These exclusions
are conservative and may reduce the available optimization.

The full 26-test native suite passes (31.39 s). The extended resource_alias test
also passes after adding actual Windows pipe WriteFile/ReadFile through excluded
aliases (8.53 s). It compares complete 64-MiB memory digests for eager, ranged and
deferred modes, checks concurrent readers, CPU writes during 32 rearm epochs,
partial-clear preservation, resize, overlap and pre-creation host exclusions.
Four patch-stack and four benchmark-evidence Python tests pass. Evidence remains
under private/test_evidence/deferred_integrated_full_tests.log.

One bounded diagnostic game run completed 180 intervals, exit 0, unchanged save
fixture and no strict faults. Reviewed scene00018.bmp shows the intended paused
Crackhouse section-2 view, score 2276 and eight rounds. Readback bytes were
223,641,600 versus approximately 3.91 GB previously; texture checks remain
43,344,241,920 bytes. The diagnostic measured 15.77 fps, which is not a quiet
paired performance result. Promotion remains gated on broader correctness and
unpaused behavior; this does not establish playable performance.

Final audit additions: patch 32 covers MmSetAddressProtect and
MmQueryAddressProtect; the latter must not expose instrumentation's NOACCESS to
the guest. NtQueryVirtualMemory and MmQueryAllocationSize bridges use guest
metadata rather than host region protection. RECOMP_WATCH disables deferred mode
to avoid conflicting page ownership. Previously protected-page history permits
already-dispatched faults to retry after retirement only when VirtualQuery confirms
committed RW memory. Unrelated faults still propagate. Explicit renderer shutdown
requires joined consumers; normal runtime mapping teardown precedes static cleanup.

Quiet paired evidence: 14.0055 -> 15.8182 fps (+12.94%), 94.34% fewer readback
bytes. This confirms real avoided work; texture checks remain approximately
43.35 GB / 180 frames. See GRAPHICS_BENCHMARK.md for the measured-build caveat.

## Completion reuse after c2585ca

Added a submitted/completed work serial to the deferred renderer. Only a successful
GPU event advances completion; new draws, target/sample uploads, depth clears and
copies invalidate reuse. Polling follows an explicit Flush with DONOTFLUSH flags.
PUNISHER_COMPLETION_REFERENCE retains repeat-event behavior for offline comparison.
Cumulative wait/reuse/time counters and texture traffic by backing domain support
one diagnostic opportunity check, rather than repeated timing pairs.

The offline production-renderer fixture submits 128 changing GPU colors with 16
completion callbacks per color. It checks pixels through alternating CPU aliases.
Reference: 2,048 real waits, 122.996 ms event time, 131.852 ms loop wall time.
Reuse: 128 real waits, 1,920 reused completions, 5.857 ms event time, 15.800 ms loop.
These are synthetic measurements, not game FPS. Both cases are now bounded native
regressions. All 28 native tests pass in 34.60 s; eight Python patch-stack/benchmark
evidence tests pass. Evidence: deferred_completion_offline_01.log and
private/test_evidence/deferred_completion_full_tests.log. A diagnostic checkpoint
will decide whether actual repeated waits justify further work.

Diagnostic opportunity check completed: deferred_completion_profile_01 exited 0,
180 intervals, no strict faults and unchanged fixture. Reviewed scene00019.bmp
shows the expected paused checkpoint. Final counter window: 2,200 new event waits,
80 reused completions (3.51%). This is too small to justify another timing pair;
retain the tested cheap reuse and move on. Diagnostic FPS 15.5157 is not a paired
speedup claim. All measured texture-check bytes belong to contiguous storage;
43,335,394,560 bytes were compared during the measurement. The next experiment is
alias-complete texture write tracking with target/host-I/O exclusions and offline
mutation checks, not broader unsound snapshot reuse.

## Alias-complete texture write tracking (after ab242de)

Added a separate opt-in PUNISHER_TEXTURE_WRITE_TRACKING path (benchmark flag
--texture-write-tracking also enables deferred readback). Texture and palette
pages are readonly in BOTH verified contiguous aliases before their initial exact
comparison. Read access remains normal. A CPU write fault opens both views under
the renderer lock and invalidates cached validation globally. The next sample
rearms both views before comparing again. A cached texture can skip byte comparison
only while all required pages remain guarded and its validation epoch matches.
This deliberately starts with coarse invalidation; it never infers cleanliness
from only a descriptor or observed image-copy operation.

Render-target pages and all host-I/O/protection exclusions are permanently removed
from texture tracking. Creating/resizing a target retires overlapping readonly
pages before GPU ownership, and private GPU copyback cannot silently modify a
tracked texture page. Existing guest/debugger protection is preserved. Shutdown
restores readonly pages while mappings are still valid. Unknown aliases and missing
catalogs fall back to exact comparisons.

The real-renderer resource_alias fixture now compares eager, ranged, deferred and
texture-tracked complete 64-MiB memory digests. It checks immutable reuse, a texture
crossing two pages, stores through both aliases, neighboring stores on shared pages,
concurrent neighboring writes during rearm, palette edits, queued mutations, host
retirement and reuse as a render target. The initial mutation fixture passes with
digest 61C8C2D774399FE9. Full validation and one diagnostic opportunity measurement
are required before claiming game benefit; the option remains experimental.

Texture-watch diagnostic texture_watch_profile_01 completed 180 intervals, exit 0,
unchanged fixture, no strict faults, and reviewed expected scene00019.bmp. It
skipped ZERO comparison bytes and observed zero write faults; full comparison
traffic remained 43,350,140,160 bytes. The current conservative coverage admits no
useful real texture reuse. Do not claim a gain or spend a quiet timing pair on it.
Keep this experimental fixture/foundation only; exclusion attribution would be
needed before revisiting it. Final full native suite: 28/28 in 37.94 s, evidence
texture_watch_full_tests.log; benchmark Python evidence checks: 4/4.

Next inspection shifts to non-resident draw work. Existing GPU TRANSFORM counters
attribute about 468 ms per five-second reporting window to fixed-function CPU
transforms (roughly six ms/frame), so a bounded offline skinning microbenchmark is
justified before considering a larger GPU fixed-function replacement. Draw-request
counts are not equivalent to GPU submissions or transformed vertex counts.

## Balanced I/O and closed opportunity (after ea2340a)

The optional texture tracker now distinguishes target, host, unknown-alias and
protection exclusions. Synchronous NtReadFile/NtWriteFile buffers use page-counted
leases across both aliases: begin releases protections and materializes overlapping
targets; end permits a later rearm and exact comparison. Active overlapping leases
prevent rearming, including those begun before lazy device creation. Pending I/O
and guest protection accesses retain permanent exclusions. Without the experimental
texture observer, runtime begin falls back to the original permanent retirement.

Offline blocking-pipe/overlap/pending tests and the 29-test native suite pass.
Diagnostic texture_io_lease_profile_01 completes cleanly, but still skips zero
bytes and compares 43,340,463,360 bytes. Host-excluded pages fall from 8162 to 7096;
all sampled textures remain excluded. No timing pair is justified. Keep this
experimental and stop extending exclusions work without a different workload.

## Synchronous protection lifetime (after 6f1001f)

New code inspection identifies a specific lifetime error in the previous
conservative policy: MmQueryAddressProtect, MmSetAddressProtect and
NtProtectVirtualMemory permanently exclude pages even after their native
synchronous calls return. The file-I/O lease experiment did not change these
call sites. The new disabled option PUNISHER_PROTECTION_LEASES brackets the actual
query/protection call with the existing page-counted host-access lease. The
default and missing-observer paths retain permanent retirement.

Begin opens only internally watched aliases and materializes/retires overlapping
targets. During the call the active lease prevents concurrent texture rearming.
End preserves the native result and LastError; it does not alter the requested
protection. Future sampling can rearm only if both aliases are actually RW, then
must compare all bytes. Requested READONLY/NOACCESS remain intact and cause
conservative exclusion. Pending native I/O is unchanged and stays excluded.

The real API fixture checks queries of internally watched pages, successful and
failed protection changes, old-protection/error results, concurrent query/RW
changes while sampling, and explicit READONLY/NOACCESS preservation. Five modes
agree over all 64 MiB. Full native suite passes 36/36 in 67.48 s; patch-stack and
benchmark Python checks pass 8/8. The guest allocation-size and virtual-memory
query bridges already answer from guest metadata; they do not read internal
watch region sizes. The alternate unused direct kernel query routines are not
claimed as a complete platform-wide protection virtualization layer.

The bounded diagnostic protection_lease_profile_01 completes 180 intervals,
exit 0, unchanged fixture and no strict faults. Fresh scene00019.bmp reviewed:
expected paused Crackhouse, score 2276/ammo 008. Measured comparisons fall to
481,989,248 bytes from prior ~43.3 GB, with 223,641,600 readback bytes. The tracker
now has actual game coverage; diagnostic 20.2991 fps still needs a quiet pair.
Use `benchmark_checkpoint.py --resident --protection-leases --profile`; this
implies texture tracking and deferred readback. Do not claim a speedup from
coverage counters alone.

Quiet same-executable pair protection_pair_reference_01 / protection_pair_candidate_01
confirms 17.3425 -> 21.2325 fps (+22.43%). Mean interval 57.6617 -> 47.0976 ms;
exact comparisons 43,331,616,000 -> 482,062,976 bytes (-98.89%). Both complete
180 intervals without strict faults or fixture changes. Fresh measurement captures
were viewed and show the expected paused checkpoint; no pixel-equality claim.
This is a useful measured gain, still below 30 fps and not unpaused acceptance.
