# Sparse PFB recording and service-boundary audit — 2026-11-18

Implemented the next PFB diagnostic task after 3e37238. The recorder now retains
phase transitions only while a request is pending and snapshots the current phase
at each new request. Request/ack brackets and completion observations remain intact.
No production acknowledgment cadence, GET publication, flip, alias, shader or GPU
completion behavior changed. No new game launch or FPS acceptance was performed.

## Measured improvement and verification

The exact same deterministic event stream yields 1,502 sparse records versus
21,452 full records: **93.00% fewer records**, with identical paired latency,
atomic brackets, exclusive per-request phase sums and nested pending-query overlap.
150 pairs include the case where a new request arrives before the previous
post-clear callback. Integer tick accumulation avoids rounding differences from
splitting an interval at the extra request snapshot.

The final bounded concurrent stress run lasts 30.016 seconds, executes 979,758
idle iterations and retains 20,950 events / all 1,891 request/ack pairs. No overflow,
ambiguous pair, unmatched acknowledgment or censored request. An earlier stress
run of the same sparse event logic also completed 30 seconds with 93,214,980 idle
iterations; it predates the exclusive-output-open refinement. These are stress
controls, not comparable throughput benchmarks. Some regression work overlapped
the final stress; no quiet performance inference is made.

The allocation cap remains 1,048,576 events. The previous full logger exhausted
that cap after 2.261 seconds of a game capture. This fix removes that demonstrated
idle-event source; a complete 600-interval *game* capture on the new recorder has
not yet been performed. It is not a gameplay speedup.

Source: src/probe_pfb_capture.inc:16 (`pfb_record`), with a pending count rather
than a boolean; snapshots preserve attribution when callbacks overlap. The analyzer
scripts/summarize_pfb.py returns null for whole-capture phase totals when
phase_scope=requests; it never fabricates an unobserved whole-worker timeline.
Output initialization rejects existing paths, final creation is exclusive, and
frame_benchmark.h now gives an explicit diagnostic error on recorder failure.
Overflow still fails the capture; --allow-prefix still cannot mark it complete.

Three PFB controls and two existing CPU-capture controls pass; six checkpoint
harness controls and the launcher --check pass. Native build:
`bcbbee98ac25abe24d5b14a4e04d9482391195003cc994994b1045a8cd250e97`,
PDB `594414e62eb4fa6e4459bcffdc2008b87f9ae4ca971b9b621efd6371a65768b4`,
52 unchanged framework patches. Previous e4c310ce executable/PDB/receipt are
preserved in private/test_evidence/pfb_sparse_01/before. Do not attribute the
previous RenderDoc frame or previous gameplay acceptance to this new binary.

## Actual walker experiment: why lowering a threshold is insufficient

tools/pfb_probe/prepare_walker.py generates offline variants from the actual
patched external/xboxrecomp/src/kernel/nv2a_pb_scan.c, retaining provenance.
The fixture includes the outer-loop acknowledgment opportunity and compares both
orders. Every delivered method/value and its published GET contribute to a digest;
all variants have identical digests and finish at PUT on these fixed streams.
No production walker source was modified.

| Variant | p95 service gap, 1-word packets | p95 service gap, 2047-word packets | Acks with GET behind consumption (short / long) |
| --- | ---: | ---: | ---: |
| Existing 256 headers | 255 words | 65,503 words | 0 / 0 |
| Every 64 headers | 63 words | 65,503 words | 0 / 0 |
| Every 64 parameters | 63 words | 63 words | 1,024 / 4,094 |

These are synthetic delivered-word gaps, **not measured game latency**. The
64-header variant does not solve long parameter runs or a long renderer call.
CPU wall times vary by order; they do not establish consistent throughput benefit.
The parameter variant appears attractive only if one ignores the GET boundary:
public GET still points behind the words already consumed inside the packet.
The native walker explicitly documents a guest fence/wakeup dependency on that
publication (nv2a_pb_scan.c:262). Reject the parameter variant for integration;
do not “fix” its metric by advancing GET without handling concurrent guest edits,
resynchronization and partially consumed packets.

The fixture checks actual parsing/delivery and the publication boundary, but does
not prove concurrent PUT/mutation, flip-hold or real GPU fence safety. Both cadence
variants remain offline; neither is accepted as a game optimization.

## Tool/source investigation tied to this blocker

All existing dependency pins were retained; reviewed_pins.json records them. No
new tool was installed and no full repository refresh/extraction was performed.

| Tool | Relevant source/evidence | Decision |
| --- | --- | --- |
| [xboxrecomp](https://github.com/sp00nznet/xboxrecomp) | Actual walker acknowledgment at nv2a_pb_scan.c:349; inner pb_consume does not publish GET per parameter. Lifter currently treats sfence as a no-op over coherent host memory; generated MEM32 is volatile. | Reuse actual walker in the offline fixture. Before decoupling PFB, audit native store publication and guest GET mutation instead of assuming a cache fence equals GPU completion. |
| [xemu](https://xemu.app/) | Pinned aa54c34c hw/xbox/nv2a/pfb.c: pfb_read(NV_PFB_WBC) returns zero (flush not pending), independently of GPU execution. Exact small source blob retained in evidence. | Useful semantic distinction; not proof that an early acknowledgment is safe in this different host architecture. Existing GDB client can capture code/register/PUT/GET state if ownership remains unresolved. No emulator boot needed to establish what this implementation does. |
| [XboxXBERecomp](https://github.com/TGP482/XboxXBERecomp) | runtime/xdk/d3d8.cpp:492-497 separates KickOffAndWaitForIdle/backend Flush from the no-op CDevice_KickOff HLE hook. | Retain reviewed shader reuse. Do not copy the no-op into a runtime that still executes guest hardware command submission. |
| [Ghidra XBE Loader](https://github.com/XboxDev/ghidra-xbe) | Existing validated XBE import and retained CDevice_KickOff disassembly already show the PFB call before PUT publication. | Reuse focused evidence; no repeated whole-program analysis. |
| [XbSymbolDatabase](https://github.com/Cxbx-Reloaded/XbSymbolDatabase) | D3D8LTCG_OOVPA.c:437 identifies the EDX CDevice_KickOff variant; existing caller/ABI evidence remains required. | Use symbol candidates as corroboration, not authority to replace guest code. User-supplied XboxDev URL returned 404; existing Cxbx-Reloaded source is the actual pin. |
| [extract-xiso](https://github.com/XboxDev/extract-xiso) | Prior independent 426-file/hash validation is retained. | No extraction or asset-integrity blocker here; no new copies. |
| [RenderDoc](https://github.com/baldurk/renderdoc) | Current retained frame has 294 draws and 4.294656 ms replay event sum; no missing resource demonstrated in selected draws. | Reuse that frame. GPU replay cannot measure this CPU-side PFB/GET publication relationship or OS scheduling. No new capture. |

BLACK and SCDA's checked-out source/configuration use XboxXBERecomp HLE KickOff
bindings (BLACK config/game.toml:26,269; SCDA config/scda_v2.toml:25), with SCDA
explicitly retaining XbSymbolDatabase-derived entry points. Their architecture
owns submission at a different layer. DefJam documents symbol research and xemu
hardware-reference use. These project claims/source practices were reviewed; we
did not independently validate their full gameplay. The transferable lesson is
explicit ownership plus reviewed symbol bindings, not copying a success-returning
hook across architectures.

Direct pinned xemu source:
https://github.com/xemu-project/xemu/blob/aa54c34cae1c09410d74c69a44210a9867fe2d16/hw/xbox/nv2a/pfb.c

## Important regression failure — not hidden

The selected native suite finishes **10/11**, with renderer_completion_reference
hitting its existing 30-second timeout (168.83 s total suite). It fails again in
isolation under the same limit. A separately built control uses the preserved
pre-task recorder with the same renderer, shader library and completion fixture;
that control also times out. Neither run reports completed assertion results.
This argues against a new sparse-recorder-specific regression but does not diagnose
the stall or prove an environmental cause. No timeout was raised, assertion removed,
fence forced complete or test marked passing. This is not a fresh 94/94 claim.

The ordinary completion, queued completion, alias/protection, compact rendering,
recorded-delivery and pushbuffer-walker selections pass. The unresolved repeated
completion-reference timeout is a current acceptance blocker.

A copied fixture then adds bounded progress observation without changing the
production fixture: 233 actual queries finish in 20.063 seconds, then the diagnostic
returns its explicit partial code 97. Between query 128 and 233, wall time rises
9.043 s while thread CPU rises only 0.297 s. This is slow progress, not a stationary
deadlock in the observed prefix. The cumulative CPU reading includes setup; only
the difference between those two checkpoints is used.

One follow-up offline phase trace reuses the preserved full recorder (no idle-loop
flood in this fixture) and ends at 233 completed queries / partial code 97:

| Exclusive CPU-wall phase | Duration |
| --- | ---: |
| Completion polling | 20,030.8492 ms |
| End/Flush submission | 11.5805 ms |
| Other work, geometry/readback Map | 4.3576 ms |
| Total captured interval | 20,046.7873 ms |

218 queries were observed pending. First-to-last S_FALSE observation spans sum
to 19,942.5012 ms, with p95 160.9118 ms; these spans are **nested inside** polling,
not additional cost or GPU execution duration. Last-false-to-ready observation
gaps sum to 87.7756 ms (mean 0.4026 ms, maximum 4.0094 ms). Thus the event remains
pending across most of the interval; a late host observation after the last
false result accounts for a much smaller part. GPU execution versus GPU/driver
queue scheduling remains unresolved. This synthetic repeated-query fixture and
its present machine conditions must not be extrapolated to game-frame time or
compared as a speedup with historical captures.

completion_phase_summary.json has complete_capture=true because this bounded
1,661-event trace was fully flushed. It contains **zero game PFB requests** and
does not mean the 2,048-query reference test passed. The phase run exits 97 and
its scope is explicitly recorded in completion_phase.json. The copied diagnostic
source, generation hashes and build failures/correction are retained.

Next correlate pending event latency with GPU-context scheduling/timestamp evidence,
keeping the original reference test intact. This is a more specific blocker than
changing a header cadence or extending the timeout. Once understood, use the sparse
recorder for the smallest necessary live capture. No cadence/gameplay optimization
is promoted meanwhile.

## Reproduce and preserve

See tools/pfb_probe/README.md. Evidence is private/test_evidence/pfb_sparse_01:
full/sparse deterministic traces, stress traces, final_source_hashes.json,
final_sources/manifest.json, cadence_final.json (both orders/executable hashes),
walker source receipt, build logs, failed regression logs and old-recorder control.
The initial cadence results are retained; the final fixture explicitly fails if
its bounded wait array would overflow. Native receipt is next to the executable.
All six original unfinished file hashes match. No assets or saves changed and no
new game/partition fixture was created. Logical inventory before the small final
control artifacts: 95.71 GB / 89.13 GiB, below 100 GB.
