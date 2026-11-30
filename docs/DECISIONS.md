# Engineering decisions
2026-11-27 (later): REVERTED the guest-vsync-off default after a playtest freeze. The user started at their checkpoint and walked toward the door; after about 11,000 frames the executor hit a pushbuffer 'bad target' (garbage word 0x51890ACE at 0x00DD9000, after a jump to 0x0070F848) during the area streaming (disc reads), and the game waited forever. That error has never appeared in any earlier game run. With --guest-vsync (the game's own per-frame GPU wait kept) the user finished the whole level with no freeze (68,600 frames). Likely mechanism: without the per-frame wait the game runs further ahead and reuses pushbuffer memory the executor has not yet parsed. That is unproven. The automated walk (freeze_repro_1/2) did not reproduce it from the benchmark fixture. The game's switch is on by default again; --guest-vsync-off is experimental. Evidence: private/test_evidence/playtest_freeze_01.
2026-11-27 (later): Make PUNISHER_DECODE_FAST=2 (patch 58z: lazy software depth clear, per-batch attribute readers) the default. The active AB/BA passed every gate (-6.1%). The checkpoint was neutral (-0.46%, mixed pairs), which meets the pre-declared no-regression rule. Rollback: --decode-level1.
2026-11-27 (later): Make the shader bytecode cache and PUNISHER_DECODE_FAST launcher defaults (rollbacks: --no-shader-cache, --decode-reference). The release-delay failure of decode_hot_paths_01 was the release publisher waiting for the renderer lock while HLSL compiled, not GPU latency: GPU waits were 16 ms and lock waits 250-282 ms. A new pre-declared AB/BA with the warm cache in both arms (decode_hot_paths_02) passed every gate: active -2.1%, checkpoint -10.0%, release delays 16 ms in all twelve runs. The cache stores the compiler's exact bytes (verified identical) and is invalidated by the compiler DLL identity and all inputs.
2026-11-27 (later): Keep PUNISHER_DECODE_FAST opt-in, not default. It is exact (verify mode clean in game and in ctest). The checkpoint AB/BA passed (-11.1%, about 81 fps). The active AB/BA passed mean (-3.1%), p95 (-7.0%) and all pairs, but failed the pre-declared release_delay gate: 282 ms in new run 6, which happens at the level-load SetDisplayMode before measurement. Reference run 1 had 250 ms at the same point. The gate stands as declared. Next: diagnose that load-time publication delay (now the blocker for every AB/BA), then run a new AB/BA. Do not rerun this one unchanged (docs/DECODE_FAST.md).
2026-11-27 (later): Turn the game's own vsync switch (0x00BA7BA1) off by default. Its only effects are the per-frame post-present GPU wait and a presentation interval this runtime does not enforce; the game clears it itself around loading. The host presenter's vsync prevents tearing, and the variable timestep keeps time. Launcher --guest-vsync rolls back.
2026-11-27 (later): Default the texture guard cache. Exactness: every site that clears a guarded page's protection (write fault, exclude_texture, host I/O) bumps texture_epoch, so validated_epoch==texture_epoch implies still fully guarded. Texture suites pass in both modes and threaded.
2026-11-27 (later): Precise host-I/O texture epoch by default. A guarded texture has every page protected, so only I/O that unprotects a guarded page can change one; the global bump on every file read forced about 170 needless compares per frame. Tests: texture suite in both modes, with leases and the submit thread. Note: one reference-arm run showed a 250 ms release delay; all new-arm runs were 16 ms.
2026-11-27 (later): REJECTED light present sync (PUNISHER_LIGHT_PRESENT_SYNC: no GPU drain at presents with the hand-off and the publisher). The pre-declared AB/BA failed: +0.59% mean, mixed pairs (light_present_01/lp_ab_result.json). The GPU has already finished by the present, so the drain costs nothing. The checkpoint baseline is confirmed at about 14.5 ms (about 69 fps).
2026-11-27 (later): Default to packet recycling and the fence release publisher. The publisher is also a fix: with the submit thread, a busy decode thread could hold completed releases for seconds during loading (4,016 ms seen). Publication is now driven by the fence event, under the renderer lock, oldest first.
2026-11-27 (later): Make the D3D11 submit thread the default. This is a new hypothesis versus the rejected two-stage candidate: async releases, the deferred fence and the GPU hand-off cut barriers to about 1 per frame, and fence tickets remove release barriers entirely. The pre-declared AB/BA passed (-16.6% mean).
2026-11-27 (later): Measured the ticket cost (PUNISHER_TICKET_TIMING, ticket_timing_run_01). context->Flush is about 53 us per ticket, about 9.6% of the graphics thread; End, poll and draw submission are small. REJECTED lazy flush v2 (flush only when the oldest unflushed ticket is older than 2 ms; waits flush first): it cut Flushes 71% (128k -> 37k), but the run measured 17.86 ms against about 17.4 ms for the default (lazy_flush_smoke_02). The submission cost moves into the driver's own flushes and present rather than disappearing. With the earlier 0.5 ms variant, two lazy-flush designs have now shown no gain. Do not retry without a different submission model (for example fewer, larger submissions by batching releases in the guest stream).
2026-11-27 (later): Render scale is opt-in (--render-scale), not default: the pre-declared cost bound (<=2%) failed at 2x (+4.4%). Supersampled CPU readbacks are accepted as the meaning of a higher internal resolution; native scale 1 remains the exact path.
2026-11-27 (later): REJECTED two ticket-cost experiments. (1) Lazy context Flush for completion tickets (PUNISHER_LAZY_FLUSH): a smoke run gave 18.55 ms with a worse p95, and it still flushed about half the time; no AB/BA. (2) Ticket reuse when no GPU work was submitted since the newest ticket (PUNISHER_TICKET_REUSE, about 35% of releases): the pre-declared AB/BA failed, +0.76% mean with mixed pairs (ticket_reuse_01/tr_ab_result.json); its 58.8 fps smoke run was noise. The driver wait under enqueue_completion (KERNELBASE WaitForSingleObjectEx) is not reduced by issuing fewer tickets. Do not retry either without a new hypothesis.
2026-11-27 (later): Default to the GPU frame hand-off only for GPU-owned 32-bit frames. CPU frames, PVIDEO compositing, 16-bit/AA frames, GDI and any failure keep the CPU copy. The presenter moves to the renderer's adapter (RECOMP_PRESENT_ADAPTER=performance) because hybrid laptops cannot share across adapters. Timing comparisons now use --d3d-present, the presenter players actually run.
2026-11-27 (later): Widescreen uses the game's own widescreen projection value, written by a hook, and not the emulated EEPROM widescreen setting: that setting makes the XDK display-mode path stall before any pushbuffer work. The D3D widescreen flag only drives the TV encoder on a console. 2D stays as the game draws it (stretched); pillarboxing is a possible later improvement.
2026-11-27 (later): Make the deferred method-5 fence signal default. Only methods with a guest-visible effect are ordering points: 13 drains, 5 is queued in order; NOP and unimplemented methods poll. The added throttled poll fixes a 4.4 s publication delay that a long scan caused during loading. Five pre-declared gates passed (-1.71% mean).
2026-11-27: Make asynchronous guest semaphore releases the default (launcher --sync-semaphore rollback). This is a new hypothesis, not a retry of the rejected offline queue: the live per-window counters show about 30 GPU-draining releases per frame (about 4 ms), which the synthetic fixture did not contain. Correctness: 98/98 native tests incl. async ordering, byte-identical replay, f1/runtime checks. Quiet pre-declared AB/BA passed all four gates (-4.87% mean, -2.26% p95). Releases publish only after real event-query completion; software methods drain first; unprotected dirty targets keep the synchronous path.
2026-11-26: Keep the two-stage submit renderer opt-in. Correctness is proven: suites in 4 modes, negative controls, and byte-identical corpus replay. The pre-declared AB/BA gate failed (-1.4%/+9.2% mean), so no speedup is claimed and the normal build is unchanged. The packet format (src/renderer/draw_packet.h) is API-neutral for a later Linux submit stage. No framework patch was needed. Do not rerun the same AB/BA without a new hypothesis; the target is barrier frequency.
2026-11-26: Linux renders through an OpenGL 3.3 back end that ports the D3D11 base path, not a new design: same ownership, texture and combiner semantics, GLSL translated line by line, glClipControl for D3D conventions, EGL surfaceless context, and present through the framework presenter. Correctness is gated per draw by replaying one recorded back-end stream through both renderers. Optimisations follow only after that gate, in the order measured (deferred readback first).
2026-11-26: User decision: uncensored is the default, overriding the earlier 'default only after visual verification' gate. Retail stays available (--retail; PUNISHER_ENV_KILL_COLOR=0, PUNISHER_ASSET_OVERLAY=0). Historical-patch features whose original data is unavailable (demo blood) are reconstructed only from data the retail table already defines.
2026-11-26: The user's Xbox ISO is the only game input for builds and play. Community patches are reduced to audited recipes kept in the repo; developer fixtures stay optional.
2026-11-26: Port community data patches semantically per group, never by copying the PC file. Keep the patched member's byte length, and redirect a single allowlisted archive through an opt-in overlay; disc files stay untouched. Where the Xbox lacks the PC's effect (blood_hit_0), use the closest existing Xbox effect and document it.
2026-11-26: Hold lifted by the user. Prioritise uncensor restoration over further micro-optimisation. Implement restorations as the game's own data switches applied from the host (hash/value gated, retail mode retained). Never edit generated code. Keep the normal executable retail until a restoration is seen working in a kill scene. For the gore patch, port only its semantic table delta, never the PC table file.


2026-11-19: Honor explicit project hold. Preserve current candidate, rollback, saves, private provenance and dirty work; no further engineering runs until requested. Hold documentation supersedes earlier continuous-work directives. See PROJECT_ON_HOLD.md.

2026-11-19: Accept mathematically exact10MHz QPC specialization after6M equality checks and both quiet AB/BA mean/p95 gates; retain old expression for other frequencies. Do not change polling/dependency semantics. First-pair mean reduction0.53% and reference variation prohibit advertising a reliable7% gain. Keep0237 rollback;78e46e4a remains isolated raw/controller/pacing play candidate. Do not spend another iteration tuning this clock path; next gains require reducing graphics work. See STABLE60_2026-11-19.md.

2026-11-19: User confirmed237ef36e gameplay/controller working and delegated mission testing to themselves; engineering resumed for frame pacing. Verified full working-build ZIP backup under frame_pacing_01. Found GDI Sleep(16) window cadence; plain D3D toggle regressed native mean26.82->34.85ms and was REJECTED. Implemented new-frame notifications/coalesced owned snapshots, retaining PVIDEO changes and repaint polling. Replay600 produced/600 presented, zero measured skips; ready-to-submit p9518.054->0.110ms (host timing, not scanout/GPU).20 ownership/overlay checks and17 launcher tests pass. New0237c49f native600-frame run clean/fixture unchanged/reviewed scene: mean27.403ms,p9531.836ms versus working26.821/30.323; +2.17/+4.99%, within declared5% guard but p95 narrowly, no FPS gain claim. Qualified source patch59 applied; normal9070 remains untouched/GDI. User play launcher private/test_evidence/frame_pacing_event_01/play_candidate.py uses existing saves; --gdi-present rollback. User smoothness feedback pending. See FRAME_PACING.md and frame_pacing_event_01/qualification.json.

2026-11-19: Added optional SDL2 controller backend feeding the existing Windows XInput-shaped adapter, with native XInput fallback. Exact connected Bluetooth device recognized as 8BitDo Ultimate 2 using pinned SDL2 2.32.10 and vendored mapping database. Worker owns pumping/hotplug; stable ports, bounded snapshots, supported rumble only, joined cleanup. 76 virtual checks and106 actual Xbox USB-chain checks pass; missing/disabled fallback checks pass;5 existing input CTests and15 launcher tests pass. Controller candidate237ef36e launched successfully on existing raw_candidate_1097 saves; game log confirms port1 8BitDo. Physical sample was at rest; user gameplay confirmation still pending, no rumble available through this mapping. Normal9070 and protected unfinished files unchanged. No new FPS or full-suite claim. See docs/CONTROLLERS.md and private/test_evidence/controller_sdl_01/qualification.json.

2026-11-19 handoff: Raw-program native candidate10972fe4 completed quiet same-executable600-frame AB/BA comparisons: mean29.294631->26.886665ms and29.460580->26.537572ms; p9533.766745->30.339325ms and35.375320->31.100735ms. Both gates pass, clean exits and unchanged fixtures; four gameplay scenes reviewed. This is short-checkpoint evidence (~37-38FPS), not sustained60FPS. Full candidate suite, comparison to normal9070 and active-input qualification remain pending; normal binary not promoted. See docs/HANDOFF_2026-11-19.md.

2026-11-19: Added isolated actual-executor raw snapshot producer with exact compact/mask7/physical float3-color-float2 admission and original generic fallback. Index map/triangle expansion unchanged; position/color/UV copies retain per-attribute bounds/defaults and order, no retained guest data. Final3/3 CTests11.73s, matching reference/candidate corpus hashes over16009 callbacks (210 raw), full21844-vertex strips/fans/collisions/unaligned overlap and rejected raw handoff observed software fallback. 65753 guarded physical/alias/overflow/special-float comparisons pass; copied ABI matches renderer fixture. No new GPU special-value fidelity claim. Next isolated native candidate connecting both qualified fixtures, receipt/admission/visual checks, then complete same-executable mean/p95 comparison before any integration. Original synthetic speed gate remains failed, not relabeled. 9070/unfinished preserved, no game run/production change;60FPS/campaign still open. Evidence raw_program_executor_01/qualification.json; tools/raw_program_batch.

2026-11-19: Raw batch affinity control256 sequences passes outputs;14 waits>5ms in initial unpinned block, none in later pinned/pinned/unpinned blocks. Pinning not sole cause; no polling fix or repeated unchanged timing. Built copied actual-renderer raw ABI/28-byte indexed input path with separate shader/layout cache keys and immediate ownership. Final6/6 tests22.46s, including exact mixed-layout flush counts, physical/tiled mutation, host I/O, CPU readback, program/target/geometry changes, completion and existing renderer gates. Wrong-index control produces4 pixel failures. Original synthetic performance gate remains failed: this prototype is correctness/applicability work, not performance acceptance. Next implement isolated actual-executor raw snapshot eligibility/bounds/read-order/index/fallback tests, then require complete native measurement before integration. No production/native change or game capture;9070 and six unfinished hashes unchanged. Evidence raw_program_renderer_01/qualification.json and raw_batch_affinity_01;60FPS/campaign remain unverified.

2026-11-19: Implemented isolated raw snapshots within four-state programmable batches (tools/raw_program_batch), retaining actual shader/decoder corpus and immediate ownership. First qualification caught unequal logical buffer capacities; corrected02 uses identical31 draws/sequence.5,632,032 output components plus source/constants mutation and wrong-state controls pass. Complete wall gate FAILS2/4; all four CPU-cycle comparisons improve, no native trial/integration. Separate GPU diagnostic raw0.496-0.509ms versus decoded0.737-0.754ms does not reproduce long waits. Query-free phase diagnostic reproduces completion94.14/112.25ms per8 sequences on both arms versus4.63-8.23ms later; raw submission11.41-13.29ms versus24.48-30.88ms. Do not add nested/independent timings or call this an FPS gain/GPU regression. Next root-cause question: first-CPU fixture affinity/completion polling versus driver/GPU queue latency; bounded scheduling control before further path changes. 9070 executable and six unfinished hashes unchanged. Evidence raw_program_batch_diagnostic_01/report.json; no game run/production tests or campaign/60FPS claim.

2026-11-19: Current9070 normal-engine120-frame dual-thread/GPU profile clean, fixture unchanged, scene00003 reviewed. GraphicsCPU3468.75ms/game1031.25ms overlap3690.5855ms frame wall.441 wall stacks: fixed99, programmable98, completion77, command75; not additive CPU budgets.262 GPU draw intervals total2.876224ms within30.731264ms envelope; gaps are not proven idle. Initial profile01 omitted register spans and is explicitly non-normal, not a comparison. Added --normal-engine preset; corrected02 runtime settings match launcher, 21 harness/15 launcher tests pass. Current executable and six unfinished hashes unchanged; no performance integration. Next bounded architecture experiment should cover combined raw vertex ownership/decoding/transform/submission cost and whole-strip validity, not another skinning-only optimization or threshold/batch-limit sweep. Retained raw fixed fixture has exact w/validity across2688 cases per flip mode, but does not qualify a live GPU batch path. Evidence private/test_evidence/pfb_service_graphics_profile_02/review.json.60FPS/campaign remain open.

2026-11-19: Promote measured event-driven PFB service through receipt-gated launcher selection, with explicit serial reference. Preserve real completion, alias coherence and owner-only flip state. Full build exposed isolated fixture linkage; use explicit native startup registration of one-shot shutdown in the existing diagnostic bridge and fixture stubs for absent services, retaining original assertions.95/95 suite,9 source fixtures and900 active frames pass. Original renderer/executor hot behavior unchanged; graphics CPU remains next architectural target. Do not extrapolate a fixed FPS gain from one noisier normal-build pair.

2026-11-19: Advance event-driven PFB candidate to production qualification after repeated same-exe mean/p95 improvements (3.62/4.00% and9.10/9.51%). Process CPU drops20.61/21.98% including helper; do not add game/gfx CPU reductions to frame wall. Keep exact3cfd normal until baseline comparison, full tests and active smoke pass. Preserve fences/alias/flip gates and explicit disable/reference mode; no FPS extrapolation beyond this workload.

2026-11-19: Use bounded event-driven service rather than always-on polling; fallback remains original owner. Candidate closes permission before final submit/publication, never changes backend completion. Preserve da5 short run as functional evidence only; direct benchmark exit exposed report/teardown gap, fixed after measurement in revised candidate. Reject missing service report for future enabled admission. Do not repeat a failed speed pair unchanged.

2026-11-19: Use owner-controlled shared/exclusive permission to serialize PFB clear against flip/segment closure; helper never reads flip state or publishes GET. Clear only bit16 atomically. Do not introduce an always-spinning helper from correctness evidence; first implement bounded event-driven request servicing and count its CPU overhead. Production unchanged.

2026-11-19: Use original guest handshake rather than treating synthetic missed wakeup as deadlock. Actual post-flush recheck avoids sleep in delayed-patch and tested off-ring cases. Preserve progress/latch/completion consistency when prototyping independent PFB service; no reason from these cases alone to weaken fences or require full GPU completion for flush acknowledgment. No production integration or new capture from fixture-only evidence.

2026-11-19: Keep PFB service coupled until complete publication/patch handshake is established. Reject both blanket any-stale-GET prohibition and inference that8192-byte packet bound alone permits asynchronous ack. New delayed-write control demonstrates the missing temporal proof. Isolate final-publication CAS rather than edit runtime: synthetic reset preservation is useful but not measured gameplay benefit. Reused retained xemu/Ghidra and actual source; RenderDoc cannot settle CPU ordering. No runtime or completion/alias semantics changed.

2026-11-19: Added external read-only all-thread CPU census; busy/idle/exited-worker fixture and missing/reused-identity controls pass, exact2015.625ms CPU reconciliation. One unchanged3cfd120-frame diagnostic clean/fixture unchanged/live scene00004 reviewed. External3799.9833ms window accounts8593.75ms process CPU exactly: graphics3328.125, initial/game2437.5, APU1156.25, NVIDIAworker1125, presentation328.125, USB171.875, timer31.25, XAudio15.625ms. No errors/missing endpoint identities. HelperprocessCPU62.5ms/maxcollection4.3071ms; external window differs from internal3577.909ms and is not quietFPS. Start symbols identify thread owners, not hot instructions or tail causes; overlapping CPU totals must not be added to frame wall. Audio/driver account~81% of prior two-thread residual here, not proven decoder-tail cause. No runtime optimization, audio bypass or old-candidate retry. Next architectural audit: PFB publication/GET mutation/resource ownership versus genuine completion using retained xemu/Ghidra and actual walker fixtures before any ack change. Source/working3cfd/six unfinished hashes unchanged. Evidence thread_census_native_01/qualification.json and tools/thread_census.

2026-11-19: Native batch decoder82c260c5 builds/restores normal3cfd exactly.120-frame audit clean/fixture unchanged/live scene reviewed; cumulative512481 batches/114177097 vertices include loading. First quiet600-frame same-exe pair mean29.852952->28.690156ms improves3.90%, p9534.51058->35.59493 worsens3.14%; gate FAILS. Both clean/fixture unchanged/live2276/008 scenes reviewed. No reverse pair, baseline comparison, integration or unchanged retry. Retained all-row analysis: candidate block3 p9540.724ms; gfx CPU-625ms/game-484.375ms while other-thread residual+1062.5ms. Residual is not causal attribution; current two-thread profiles leave substantial process CPU unattributed. Next all-thread CPU census aligned to benchmark, with lifecycle/missing coverage and diagnostic overhead gates; one bounded normal-build capture only if needed. No new FPS/60FPS/campaign claim. Working3cfd/source/six unfinished hashes verified. Evidence batch_decode_native_01/qualification.json, pair_01.json, tail_review.json.

2026-11-19: Isolated batch-format decoding in tools/batch_decode_probe passes final3/3 CTests,65753 guarded checks and actual-producer byte equivalence. Specializes physical mask7 float3/color/float2 once per batch; fresh ordered reads, exact bounds/defaults, generic inline/immediate/format fallback. Historical477/512 callbacks eligible, not current admission. Early per-vertex variants and short separate-process comparisons show unrelated-path variation; final05 adjacent longer same-process timing improves all9 eligible pairs (512vertices28.47-31.92%), fallback median worst -3.10%, individual controls noisy. CPU producer+owning sink only; no GPU/game gain or integration. Current3cfd/source/six unfinished hashes unchanged. Next isolated default-off native build, audited admission and quiet same-exe mean/p95 both orders; stop first-pair failure, compare accepted candidate to preserved normal before integration. 60FPS/campaign remain open. Evidence batch_decode_05/qualification.json and report.json.

2026-11-19: Index candidate2c072cbf builds with default-off option; guarded builder restores exact3cfd exe/PDB/receipt and renderer/executor/scanner.120-frame admission clean/unchanged fixture, scene00003 reviewed2276/008; cumulative2124675 deliveries/97178400 words include loading. First quiet same-exe600-frame pair FAILS: mean29.681553->29.837592ms(-0.526% reduction),p9534.48649->36.81023(-6.738%). Both clean/scenes reviewed, no audit/profile/RenderDoc/concurrent build/GPU work. Stop under declared first-pair gate; no reverse repeat or production integration. Native dispatch benefit is unproven despite offline gain. Current3cfd and six unfinished hashes unchanged. Receipt runner rejects nonexperiment before save clone. Evidence index_span_native_01/pair_01.json. Next investigate actual-producer batch format specialization using retained fetch_attr evidence, with exact read-order/bounds/fallback and complete-cost gates; no new capture needed.

2026-11-19: Implemented copied actual executor/walker bulk ARRAY_ELEMENT16/32 dispatch in tools/index_span_probe. Final4032 equivalence cases and3/3 CTests pass4.86s, including full65536 indices/8192 register bytes after partial PUT, inactive primitives, odd/full saturation, callback-mutated later commands, existing jump/call/DMA_GET tests and trace/invalid rejection. Initial2-word timing inconsistent; final threshold>=4. Per-word admission check slowed constants in02; moved once per packet in03. All10 eligible size/method groups improve every ABBA pair. Noneligible16/64-word constant medians3.2036->3.2339ms/10.53355->10.54115ms per20000 loops;4-word1.28095->1.31615ms, residual cost retained. CPU dispatch only, no GPU/game gain claim. Production3cfd/six unfinished hashes unchanged; no new native run. Next isolated native candidate with default-off option and bounded admission audit, then quiet same-exe mean/p95 comparisons both orders if eligible volume is present. Preserve all alias/fence/error and save gates; no integration from synthetic gains. Evidence index_span_01/02/03, final report index_span_03/report.json.

2026-11-19: Offline completion diagnostic passes32 timestamped replays per run with unchanged GPU outputs. Initial reference:1004 polls every replay, long final GetData wall despite~0.75ms draw intervals. Separate backoff avoids stall, but same-exe ABBA no longer reproduces it in reference; reference median poll0.743/0.760ms vs backoff1.142/1.148ms(unpinned/pinned). No generally beneficial polling fix; keep diagnostic-only. One current3cfd120-frame native profile clean/unchanged save/scene00003 reviewed2276/008. Wall3812.0377ms, graphicsCPU3437.5ms, gameCPU2312.5ms(overlap);264 GPU draws sum2.814976ms/envelope24.762368ms, other commands/gaps not idle proof.5455 PFB waits total1509.799ms nested, max2.2876ms; last-false-ready max0.9072ms, no offline long stall.459 disjoint gfx stacks:program114,fixed114,command77,completion69,other52; remaining categories retained. No native performance claim or code change. Next actual-executor/walker bulk index-packet prototype with exact saturation/primitive/register/DMA_GET/partial-PUT/callback gates; command volume/benefit unproven. Evidence direct_submit_timing_01/backoff_01/poll_abba_01 and program_batch_profile_01/review.json; protected six hashes unchanged.

2026-11-19: Added isolated direct-owned-vertex destination fixture; production3cfd26d7 unchanged.115198 exact decoded vertices/5632032 GPU components, guest mutation ownership and negative controls pass. Initial direct_submit_01 complete wall loses0.59-1.26% all4 pairs despite CPU-only cycle gains7.06-22.21%. Phase follow-up justified by flat timings: submission lower all4 orders, but completion changes232-256ms/20passes to17-18ms within run; complete gate fails2/4. No integration or native run. Nested submission/completion wall is not GPU duration; coarse short-window GetThreadTimes readings include zeros. Do not conclude decoding itself is slower or promote CPU-only gains. Next one bounded timestamp/event-poll diagnostic in this fixture to separate GPU duration from host scheduling before more optimization trials. Existing native comparisons remain separate evidence. Presentation CPU-copy path confirmed but retained low attribution/final-frame-transfer evidence does not justify rewrite. Six unfinished hashes preserved; tools/direct_submit_probe and private/test_evidence/direct_submit_phases_01/report.json.

2026-11-19: Integrated measured four-record programmable batching in native3cfd26d7 (56 framework patches unchanged). Renderer bytes match measured69864f21 candidate; rebuilt executable differs, no binary-identity claim. Receipt-qualified normal default with --unbatched-programs reference; benchmark --indexed-programs explicit. Full95/95 native tests179.36s with option enabled, actual integrated-source5/5 fixture19.21s, launcher15/harness17 and three launcher configurations pass.900-frame active smoke delivers24 inputs, exit0/no faults/unchanged save fixture; scenes00003/00008 reviewed live textured2276/008. Mean32.9183ms(30.378FPS),p9541.5967ms is qualification only, not matched speedup or steady30/60FPS. Acceptance performance basis remains prior same-source quiet AB/BA1.04/6.07% mean and0.39/5.92%p95 gains. Original six unfinished hashes and8a66 rollback preserved. Evidence program_batch_integration_01/qualification.json. Next address broader submission/ownership costs, not another batch-limit sweep; campaign and60FPS remain open.

2026-11-19: Advance revised indexed programmable constants after exact boundary gates, clean native admission, and both quiet run orders improving mean/p95. Retain all four windows, including weak first-pair gain; do not average away variability or extrapolate synthetic gains. Integrate with exact receipt capability and reference override, then full regression/active-input qualification. Reuse verified existing8a66 rollback via build manifest normal_backup; compare all three file hashes and require backup path under private/test_evidence.

2026-11-19: Preserve original identical-constant coalescing in indexed programmable batches by exact consecutive record reuse. Native qualification must use that revised source. Keep complete draw validation and all existing flush/completion boundaries. Diagnostic receipt guard must check archived candidate source, not restored normal source; existing verifier unchanged and wrong-renderer/missing-patch negative checks pass. No native integration until clean both-order mean/p95 benefit.

2026-11-19: Advance indexed programmable constants to a copied-renderer ownership/boundary fixture after all four predeclared4-state timing pairs and GPU output/negative gates pass. Retain separate immutable per-draw constants; never ignore changing rows96-99 or skip texture mutation/alias/fence validation.16-state synthetic gains are exploratory. No native integration until actual renderer regression gates and isolated matched native benefit pass. Reuse existing RenderDoc frame; no new gameplay run.

2026-11-19: Reject immutable GPU decoded-buffer cache after its predeclared warm complete-cost gate fails. Preserve all eight timing pairs and exact source/fixture hashes in gpu_lease_01. No repeated unchanged trial, native admission, or relaxed coherence/error/completion handling. Native8a66 is untouched. Review batching of programmable submissions across constant changes as a separate architectural question; establish applicability from retained state/capture evidence before implementation.

2026-11-19 cumulative audit: preserved b73 versus current8a66, one matched quiet600-frame pair: mean36.3296->30.2239ms (16.81% lower), p9544.0314->34.5221ms (21.60% lower). Both clean/fixture unchanged/scenes reviewed; same compiler settings. Directional net benefit, not repeated or sustained60FPS evidence. Current120-frame dual-thread/PFB/GPU capture: graphicsCPU3609.375ms over3857.3641ms wall (93.57%); gameCPU2515.625ms overlaps.465 graphics stacks: programmable121, fixed106, command88, completion71, other50, presentation22, ordinary5, clipping2. GPU296 draws total2.935328ms within22.500352ms envelope; other commands/gaps excluded from draw sum.5440 PFB pairs1556.9997ms nested upper-bound wall:1093.6692 command/other,149.1221 Map,134.314 End/Flush,176.2387 poll,0 flip-held,3.6557 yield/reschedule. No pacing fix justified. Evidence cumulative_engine_01 and fixed_epoch_profile_01; no production changes. Next isolated GPU-owned decoded-input reuse feasibility to remove decode/copy/upload together; prior failed CPU-cache/raw-atlas candidates stay closed, exact coherence/completion and complete-cost gates required.

2026-11-19: Accept fixed-only index epochs after exact630-case/forced-wrap gates, full renderer checks, clean smoke and both-order native mean/p95 benefit. Retain per-draw clearing as --clear-fixed-indices and require patch56 receipts in launcher/harness. Production rebuild sources/compiler settings match the trial but .text hashes differ; do not call binaries identical or infer the reason. Full current tests and active smoke are separately recorded. Before further optimization, compare cumulative current build with preserved b73 under matched settings; this avoids treating unrelated historical FPS or summed gains as progress.

2026-11-19: Advance only the fixed producer index-generation candidate to bounded native timing after current-profile evidence and representative ownership-inclusive fixture gains. Preserve4096-slot hash/collision/read order; never retain guest inputs between draws. Native gate: >=3% lower mean and betterp95 in forward and reverse pairs; stop on forward failure. Do not extrapolate synthetic gains or smoke FPS.

2026-11-19: Use current b1dc dual-thread/GPU/PFB evidence instead of extrapolating b73 profiles. Distinguish180 direct PFB-poll stacks from171 event-wait stacks through original driver00322C90. Do not convert469 wall samples into exclusive CPU timings or add1541ms paired waits to3902ms frame wall. Next isolated experiment changes only per-draw fixed index bookkeeping: same4096-slot hash, collision/read order and fresh input/state every draw; force wrap in correctness tests. Full-cost repeated fixture benefit is required before another native experiment; no production change from sampling alone.

2026-11-19: Enable indexed fixed states only for receipts matching patch55 and the exact renderer/shader. Accept repeated same-executable quiet benefits plus full regressions and bounded active no-regression screen; do not claim sustained gameplay or60FPS. Keep --cpu-fixed reference. During integration, preserve literal legacy shader indexing via compile macros: zero-base refactoring changed colors in the actual-source fixture. Retain failure evidence, require exact GPU equality, and do not attribute it to a specific compiler/driver bug without proof. No completion, alias, mutation or error semantics were weakened.

Advance indexed fixed-state architecture toward production qualification after exact CPU/GPU sequence checks, actual alias/mutation checks, required wrong-index failure, clean native smoke and both-order native mean/p95 wins. Preserve all matrices using owned state records; do not weaken constant equality by ignoring them. Keep one-strip/state synthetic losses visible and do not present17-36% fixture gains as native FPS.

Reject77dae4ef native fixed append after a clear first-pair regression; do not run a reverse pair or lower the production threshold. Retain the successful exact-state/alias checks and RenderDoc evidence. GPU state equality is not gratuitous: mode5 reads four normal matrices and sampled adjacent draws change them. Investigate state-indexed GPU batching, not ignoring matrices or weakening texture/fence semantics. Controlled benchmark exit skips shutdown counters; do not claim native append/state hit counts from them.

Reject native admission of the untextured external collector despite its fixture win: historical1126/1126 draws are textured, and pending target ownership is not registered. Keep consolidation inside existing renderer queue instead. The new fixed append always performs draw(s,b,true) validation and abandons append if validation flushes; no texture/alias/completion shortcuts. Advance only this variant to isolated native qualification after six tests and four offline timing orders.

Test a distinct strip-consolidation mechanism after decoded-cache rejection: own each prepared strip immediately and share unchanged fixed-state construction/validation. Preserve original strip preflight and keys; conservative register invalidation plus explicit composite/viewport/AA/flip comparisons. Exact reconstruction verification runs in regression mode. Final fixture gain warrants boundary engineering only, not native promotion. Idealized grouping still excludes real costs and is not used as speed evidence.

Reject native decoded-input cache promotion after reverse-order gate failure. Preserve exact verified implementation as an experiment and retain all four complete windows. Native correctness and85% cross-frame stable reuse do not imply critical-path savings. Keep current production executable unchanged. Avoid tuning per-draw cache allocations as the default next task; identify a larger graphics-thread cost from existing evidence before another candidate.

Advance exact write-tracked decoded-input reuse to an isolated native candidate after live observation confirms substantial cross-flip stable generations. Do not promote diagnostic36.48FPS or offline27-40% CPU savings as native gains. Keep fresh constants/programs, exact source/index keys, fallbacks for unsupported/current/inline layouts, native/GPU ownership exclusions, and lease protection across validation and copying. Observation-only capture is complete; do not repeat it without a new unanswered question.

Keep write-tracked decoded-input caching isolated. Read leases protect the validation/copy interval, distinguish unrelated writes, and pass actual concurrent alias fault/native-I/O/GPU ownership checks. Decide applicability from bounded native generation/key observation, not more synthetic tuning. RenderDoc cannot observe guest CPU writes and does not answer this blocker.

Close metadata caching after the complete executor gate rather than promoting a tiny-loop gain. Preserve partial program-write invalidation and fresh constant/vertex reads; no production change is justified. The retained dominant program is only nine instructions and typical callbacks are much larger than the winning four-vertex fixture. The next distinct hypothesis is cross-frame vertex reuse backed by exact write tracking, not the already rejected fresh-byte comparison cache or unprotected address reuse.

Revise the register-span promotion gate explicitly after version2 scalar control also loses workload and fails120s/all-input acceptance. Do not relabel the failed gate as passed or attribute its88.523FPS to engine improvement. Accept the repeated forward/reverse quiet mean/p95 benefit and broad actual-command equivalence as sufficient for this bounded optimization, with full95-test native suite, real checkpoint smoke and explicit scalar fallback. Ordinary combat survival is not a reliable per-change performance gate; sustained performance and unmodified mission completion remain release requirements. No health/AI/fence/coherence changes. Framework patch54 reproduces the tested candidate logic; generated fixture now exercises that actual integrated API and walker, rather than a duplicate candidate.

Use original game normalization evidence to correct benchmark inputs rather than changing game deadzones. Version2 uses40% stick strength; retain24/168 commands and16/112-second input bounds and explicitly record version/strength. Preserve original v1 measurements, correct their movement/camera interpretation, and never mix versions in A/B claims. One bounded read-only live validation establishes actual movement; no encounter solver, damage patch or RenderDoc needed for this input defect.

Make minimum duration opt-in and receipt-verified instead of silently changing historical fixed-frame benchmarks. Require both limits, log actual completed count, validate elapsed CSV duration and runtime acknowledgment, retain the watchdog and a100000-row partial-failure ceiling. Do not rebuild/promote production merely for this test infrastructure change. No gameplay state writes or discarded intervals.

Reject register-span active speedup attribution after workload collapse. Retain every frame and mark the comparison failed rather than trimming death-screen frames. One read-only diagnostic repeat is sufficient to identify GAME OVER; no RenderDoc capture or encounter automation is justified by this result. Preserve candidate as experimental and its unapplied promotion draft. Next acceptance must keep a comparable live scene for the full window; death is not evidence of a rendering fix or proof of a batching defect.

Advance register spans to sustained active same-binary comparison: both predeclared quiet gates pass, requiring lower mean and p95 in both orders. Preserve full windows, no arbitrary threshold changes or discarded tails. Do not equate3-5% quiet frame-time reduction with60 FPS or infer all wall saving from CPU counters. Production remains unchanged until the active gate.

Adopt the user's explicit60 FPS target; it replaces the prior provisional30 FPS assumption. Judge improvements against16.667ms frames and sustained correctness, retaining existing33.616 FPS measurements as baseline evidence only. Do not promise60 from the packet candidate or substitute locked30 as success.

Carry the register-span candidate forward only on combined-path evidence, keeping synthetic timings separate from native FPS. Compare every draw rather than only the last callback. Preserve callback mutation, GET, semaphore and register values; retain plain single-word overhead as a control. The combined recording-backend result is promising but does not authorize default integration.

Evaluate packet-level plain-register delivery as a distinct architectural candidate, preserving the first-word flush/initialization, every register value, diagnostic accounting and partial PUT boundaries. Do not skip NO_OPERATION callbacks or predecode across them. Single-word dispatch stays scalar after measured regression. Current candidate remains generated offline only; combined-path and native gates precede any framework patch.

Extend active integration testing beyond the prior 27-second window instead of reopening rejected micro-optimizations. One bounded 142.787-second run shows sustained average speed above30 FPS but persistent frame tails. Keep the 168-command workload and minimum120s measurement gate for architectural integration; preserve original short-mode deadlines and all correctness protections. No production change or speedup claimed.

Close scoped kernel LTO on reverse-order evidence: the modest forward gain shrinks to0.67% and p95 regresses5.84%. The original3% gate remains recorded as unmet; its status was not rewritten. One separately predeclared confirmation addressed the risk of rejecting useful gains solely on an arbitrary cutoff. This confirmation fails, so no active candidate run/default change. Do not repeatedly tune compiler flags to rescue the result.

Do not promote scoped kernel LTO from one native pair below the predeclared3% mean threshold. Preserve the positive2.87% signal and passing95-test evidence accurately; this is not a measured regression or proof that LTO cannot help. No threshold revision, reverse-order boots or active-gameplay claim. Production source inputs and53 patches match across the two compared builds; compiler settings alone differ.

Use opt-in per-frame thread cycles to narrow the tail question while administrator ETW tracing is unavailable. Do not convert cycles to milliseconds/instructions or infer a specific scheduler delay. The bounded capture associates slow frames with additional graphics CPU cycles; no pacing, polling or priority change justified. Normalb73 executable restored, instrumentation source remains optional and validated.

Do not dismiss current frame-time tails as verification-capture overhead:56 of99 slow frames occur in the first15s, well before the approximately18s request. Keep full measured windows, distinguish capture timing from CPU/GPU attribution, and do not claim a quiet native baseline from post-hoc exclusions.

Do not pursue clipping or presentation micro-optimization merely after downstream indexing failed. Disjoint current-stack attribution assigns their entire paths24/417 and15/417 samples; transform reuse is already implemented within eligible batches. Residual parser/dispatch63/417 includes state work and diagnostics, not just decoding. Require evidence for eliminating a larger preparation/ownership stage before building another candidate.

Reject downstream ordinary-vertex deduplication despite71.79% selected payload reduction. Complete offline transport loses4/4 warmed pairs with exact expanded GPU outputs. Retain startup outlier separately, never use it to claim improvement. Do not integrate or run a gameplay comparison for this losing candidate. Preserving indices upstream is a distinct unproved design requiring clipping/output/ownership correctness; payload savings alone are insufficient.

Investigate ordinary transformed triangle-list transport as a distinct mechanism from rejected raw-program input reuse. Retained RenderDoc exact-byte duplication supports a bounded complete-cost experiment; it does not prove speedup. Preserve triangle order, all128 vertex bytes, draw/state/alias/completion boundaries and ownership. Include deduplication CPU cost, extra index upload/binding and drain before considering native integration; avoid changing fixed-function GPU admission.

Prioritize graphics-thread throughput and frame-time consistency. Mission completion is a release acceptance gap, not justification for repeated encounter automation. Reuse current profiles; require a distinct mechanism, preserved correctness and representative native benefit before integration. Use RenderDoc for concrete pipeline discrepancies. Close broad_progression_01 without interpreting ordinary health loss as an engine defect.

Keep BLOCKERS.md as a concise current decision list, with its prior contents preserved exactly under docs/history. Do not let superseded next-step paragraphs reopen closed investigations. Current average-speed evidence supports broad usability/progression verification; it does not support speculative native patches or another round of per-encounter analysis.

Promote verified original GP-JIT execution to interactive default: original listener/parameter and retained bus/output comparisons pass, and the same DLL meets the current active-workload average-speed target. Keep explicit --legacy-audio and --gp-dsp controls; never silently fall back when verification fails. Stage existing artifacts without overwriting different builds. No new DSP implementation or speculative latency workaround.

Use the active900-frame result as limited engine-throughput evidence, not a speedup or combat pass. Retain capture overhead and all slow frames. Endpoint ammo is unchanged, so do not infer individual shot/reload outcomes from input acknowledgment. Average speed is already above the provisional target in this scene; prioritize concrete runtime/fidelity failures or a whole-path measured mechanism over more scalar-loop tuning.

Close exact-order SIMD RGB lighting candidate: broad exact-output checks pass, but actual-executor timings are mixed/within spread. Do not integrate. Current sample attribution does not justify leading with state-object caching. Before further arithmetic micro-optimization, measure one bounded active engine workload using the existing runner, preserving ordinary saves and distinguishing renderer stress from verified combat/mission acceptance.

Reject owned-input GPU integration despite fewer upload bytes and passing1MiB control. Preserve the failed16MiB baseline and exclude captured timings; RenderDoc changes correctness and timing. Retain immutable versions, fresh-byte comparisons and completion guards. Do not change native buffer sizes based on this fixture or resume encounter automation. Further work must target a distinct measured graphics-thread cost.

Keep engineering focused on graphics-thread throughput. Preserve the failing isolated GPU input experiment and reject integration/timing claims until actual captured outputs and queued mutation checks pass. Use a focused RenderDoc capture only to answer its input/binding mismatch; do not capture another gameplay route for this question. Production benefit still requires a quiet native comparison after an offline win.

Keep address keys as lookup hints only;compare every current owned source byte before reuse,allocate immutable versions on changes,and never automatically recycle outstanding slots. The CPU-only prototype validates that contract but does not establish GPU lifetime or a runtime optimization. Retain initial packed and noisy short measurements as limited evidence;use final same-core128-pass pairs with separate wall,thread CPU and cycle accounting. No production integration.

Use a diagnostic-only bounded capture at accepted resident callbacks, copying existing decoded inputs rather than rereading guest memory or disabling the resident path. Preserve explicit limits:512 callbacks/16MiB,not a full frame,not timing,not proof of guest immutability. Actual layout and repeat counts now justify evaluating owned input reuse with mutation/alias tests; they do not justify a production cache. Restore exact working runner after capture.

Reject native index-epoch candidate despite positive tiny-draw executor timing and95/95 passing CTests: the quiet live pair shows no benefit. Reversed the runtime patch/benchmark switch and restored exact b73 artifacts. Preserve private candidate evidence; do not spend reverse-order boots to rescue a losing candidate. Use actual measured callback sizes to qualify future architectural experiments; no guest-data cache or completion shortcut introduced.

Reject prepared float descriptors in the real executor despite passing output equivalence. General-path regressions disqualify integration; do not select an all-float synthetic workload to hide fallback costs. Stop this decoder tuning branch. Next throughput work must remove repeated upstream preparation, not add another downstream copying queue or weaken GPU/guest dependencies. Gameplay-specific automation remains deferred.

User explicitly prioritizes engine speed over measuring individual hostage/gameplay situations. Current profile supports host graphics preparation. Test draw-local decoder setup as a distinct batching mechanism; preserve original bounds, values and guest visibility. Require full-executor benefit before native integration.

User course correction: stop treating individual encounter automation as the main
engineering objective. Ended newly launched live_08 through controlled exit before
RenderDoc capture (66.390s, exit0, fixture unchanged). No gameplay acceptance.
Priority is now a consolidated current-build blocker assessment and the highest-impact
measured runtime/rendering change, followed by sustained playability validation.
Do not resume hostage-route work unless evidence identifies a native defect or it
is required by a bounded integration gate after engineering progress. Existing
encounter results are supporting coverage, not the project completion criterion.

Separate object-table lifecycle from filtered actor inventory. Classify raw state,
not inferred death; validate slot/header identity twice and never read health from
a reused handle/non-actor. Keep failures explicit. Use guest-clock deltas rather
than paused wall intervals for encounter timing;25.178s is observed clock advance,
not a proven scripted deadline. No boot solely to repeat the current static aim.

Keep ordinary-input functional evidence distinct from runtime fixes. live_07 shows
release and banking work without native changes. Fixed window movement pulses are
position-dependent; mode5/12 held-state gating alone cannot guarantee special entry.
A single80% follow-up pulse is not a reliable hold recipe;10 alternating800ms80%
pulses at850ms spacing reached BROKEN with target health constant4.49524. Preserve
both failed and successful attempts. Static actor-height projection does not prove
hostage-safe exposure; the close hostage overlaps it and furniture occludes the ray.

Use live configured control parameters before inferring a guest pressure defect.
Window kind1/D8/K45/mode4 confirms the original non-type4 health factor; ordinary
pressure reaches BROKEN/dialogue. Keep native behavior unchanged. The previous
health floor15 excluded the below7.5 factor regime; it was a diagnostic limit,
not a correctness dependency. Preserve route failures and do not label a manually
recovered test an automated-route pass. Mode5 is visibly a valid held state here;
mode12 alone is not an adequate entry-controller acknowledgment.

Use original instructions over inferred decompiler casts: control+0 is signed
integer (CVTSI2SS); control+8 is float (DIVSS). Conditional health factor is not a
license to bypass game health/error checks or claim a successful interrogation.
Context-reader synthetic tests validate capture guards, not native equivalence.
No new tools installed: existing Ghidra read-only export and retained samples suffice.

Separate private route-controller errors from observer lifetime. live_04 stopped
because six forward pulses ended atx21.894 while still advancing, not because of
a game fault. The bounded budget is now12; identity, progress and final doorway
checks unchanged. Route errors retain traceback and request pause without finish
or false room-ready; failure-path fixture passes. Independent observer continues
within its deadline. live_05 route passes, avoiding manual entry repetition.
Window input directions must follow its help, not the normal choke recipe.

Add scripts/observation_io.py for diagnostic JSON sharing races only: retry
PermissionError for at most250ms (configurable up to1s), never retry malformed
JSON or missing files. Keep identity/freshness checks at callers. Real Windows
exclusive-lock fixture recovered read in47ms and replace in62ms;6 tests pass.
No native behavior or performance change. Faster live_03 route changes the next
experiment: automate acknowledged waypoints to window tutorial, retain failure
read tracing, and spend the bounded gameplay window on actual interrogation.

Bounded mission_progress_live_02 stopped on an observer invalid-pointer error;
native cleanup exited0 after168.031s with no runtime fault lines.317 samples
validate only inactive interrogation state, not held/interrogation fields. Shortcut
through the first room reached the bat room but health fell3 ->1; no new encounter
or checkpoint pass. Error address/stack was not retained, so cause is unresolved.
A bounded read-transcript recorder with5 passing tests now instruments the next
private driver; no checks bypassed. See INTERROGATION_STATE.md. Native/fixture/
unfinished unchanged. Next capture must localize this observer failure before
claiming live interrogation validation; do not repeat the shortcut as proven safe.

Interrogation acknowledgment now traced to original instructions: actor state
1 ->2 requires more than3 guest seconds strictly inside the meter band; state3
is a separate dialogue-gated transition. Private read-only observer implemented,
eight synthetic tests pass, including guest float boundary rounding and stale
identity rejection. No new gameplay run or native change; live validation remains
required. See INTERROGATION_STATE.md. Next use these fields in the next bounded
progression run, then complete the window interrogation and onward checkpoint.

2026-11-18: allow explicitly spaced frame requests in bounded mission sessions.
`checkpoint_session.py --capture-interval 10 --capture-limit 180` keeps evidence
throughout a longer run; defaults remain 4 seconds/60 request cycles. The limit
counts requests, not BMP files: a trigger can yield a burst. Existing outer timeout,
fixture preservation and failure reporting remain covered by five passing tests.
No production runtime change. Do not classify tutorial/menu pauses or unfinished
action animations as broken gameplay input. Future controllers must acknowledge
actual mode/state transitions, not infer success from host PAD delivery.

Stop repeating manual entry-only tests. Retain the verified route and context
controls from mission_progress_live_01; next validation should target window
interrogation completion and onward checkpoint progression in one bounded run.
Do not attach RenderDoc solely to navigate: existing captures answer geometry;
a new capture is justified by a specific visual/pipeline discrepancy.

Adjoining-room entry controller corrected: opening the door does not guarantee
player traversal. Bounded ordinary forward pulses now pass; live_02 reaches the
bat encounter and banked HUD2426 (+150), but rescue/room exit remain incomplete.
Native exit249.781s clean; fixture/unfinished unchanged. Harness now permits an
explicit120-1800s mission session (default240 unchanged); five lifecycle tests
pass. No longer live test yet. See VERIFIED_ACTOR_DAMAGE.md.


navigation_route_live_02 verifies the forward-first doorway route: ordinary X
KICK DOOR, source crosses x21 to19.12743, adjoining room visible, health3. Native
exit167.062s controlled/no faults; fixture/unfinished hashes unchanged. Controller
review timeout retained: crossing preceded timeout, late decision did not execute.
No mission/checkpoint pass. See VERIFIED_ACTOR_DAMAGE.md; reuse this entry route.


Bounded navigation_gap_live_01: right-first approach blocked before z-63 gap.
Six right and eight forward pulses stop at x27.72872/z-66.77461; health 3.
276 samples, 150.297 s clean controlled exit, fixture/unfinished hashes unchanged.
No portal/checkpoint pass. Next use proven forward strip before lateral approach.
See VERIFIED_ACTOR_DAMAGE.md. Native unchanged; no new CTest/performance claim.


Slaughter prerequisite follow-up: original-XBE caller registers and four helper
predicates traced with read-only Ghidra. Camera mode 1 and additional actor/weapon
checks precede the charge gate; 00193B80 returns its scalar in XMM0, despite the
inferred integer decompiler signature. Existing bounded effect/ordinary activation
evidence revalidated; no new gameplay run or native change. See
SLAUGHTER_ACTIVATION_GATE.md. Next mission navigation/checkpoint gate remains open.


Keep render sightlines separate from navigation/capsule clearance. The bounded
walk stops at x 21.41; lower-body render samples remain obstructed there. A nearby
full-height gap is only a candidate pending fresh visual and collision evidence.
Banking is now observed; its exact caller/timing rule is not inferred from one
wall-time interval. Historical traversal is context, not current-build acceptance.


Keep damage, lethal-hit reward and banked score separate. Pending100 and charge
+0.5 are verified; HUD total 2276 remains unchanged. Do not claim that the new
reacquisition branch improved the run: zero reacquisition pulses executed. Next
use bounded ordinary gameplay/interaction to advance mission and observe banking.


Preserve the successful rightward exposure route and use guest progress plus
firing counters to acknowledge scripted input. Serialize capture completion
before gameplay pulses; capture-free positive control verifies 12 damage. Keep
requested input separate from observed firing, global trace calls separate from
player shots, and actor damage separate from kill/reward acceptance.


Use final-frame depth with draw attribution, not arbitrary-height point clearance
as visibility proof. Later draw 6386 changes one candidate pixel after event 5762.
A closer depth may be the actor itself; preserve raw measurements rather than
labeling every nearer sample an obstruction. Retain existing exposure/hit gates.


Retain visible exposure and original query filters. RenderDoc identifies draw 4780
as a foreground alpha-textured panel, opaque at the two inspected pixels. Do not
treat its whole quad as solid guest geometry or infer a native bug. Current-frame
coverage must precede further upper-reference/movement trials. No production edit.


Correct the diagnostic target model instead of forcing inactive/query-rejected
actors visible or changing game flags. Enforce original 0015E6D0 bit1000/type/
context exclusions in read-only selection, preserving protected/self exclusions.
The exact inactive-state name is not established; the query rejection is proven.
Next inspect an eligible upper reference at the original position; no movement
needed by retained mesh evidence. Keep 0.1-unit sampled clearance, visible review,
<=0.6-degree alignment and single traced-shot gates.


Do not relax clearance to accept a single clear center ray. Retained final pose
still fails one margin sample. Next movement budget is 12x50 ms (600 ms ceiling),
based on observed 0.0824..0.0991 units per pulse; preserve 1.5-unit displacement
stop, negative-Z checks, -0.9 offset objective, settled aiming, visible exposure
and at most one traced shot. Add 81-ray margin checks before and after aiming.
The eight-pulse session remains terminal and unchanged; no retroactive extension.


Use retained world-space mesh and verified transforms to choose the next small
movement; stop guessing aim/hold sequences from screenshots. Selected candidate
is -1.0 world Z, with sampled clearance margin. First short left-stick pulse must
establish actual movement direction; cap displacement and total hold. Keep live
visibility, alignment, protected-actor and collision/damage gates. Single-draw
clearance is only a candidate filter, never firing authorization by itself.


Use measured settled-camera feedback for private aiming diagnostics. Six offline
cases and one live convergence pass justify retaining it for this fixture, not
claiming universal convergence. New budget: eight <=100-ms corrections, <=800 ms
total versus prior four <=250-ms (1000 ms); alignment and exposure gates unchanged.
RenderDoc wall/depth evidence directs next work toward sightline/position selection.
Do not remove real scene occlusion or label rejected draws as a particular actor.


Retire constant 100-ms-gain extrapolation to repeated 250-ms aim corrections in
future diagnostic attempts. Retained data shows residual motion and gain variation.
Private offline guards require stable camera identity/orientation over a sampled
window; proposals use observed response and bounded shorter pulses. These are
unvalidated live diagnostics, not production camera changes. Preserve exposure,
alignment, correction-count and actual collision/damage acceptance gates.


Stop using nearest camera-angle fallback center alone as a firing-test target.
The full-input run aligns successfully but hits intervening world geometry; retained
frames are consistent with a wall. Add line-of-sight/exposure evidence to the next
positive-hit setup. Do not bypass collisions or weaken damage gates. No new GPU
capture is needed absent a visual/guest contradiction; RenderDoc cannot prove
guest occlusion. No production changes accepted from this diagnostic.


Live aim calibration rejected the first 100-ms 40% horizontal pulse: measured
rotation -0.01154985 degrees, below the predeclared 0.05-degree minimum. No vertical
pulse, corrections, shot or tracer attachment. aim_live_01 ended cleanly in
94.015 s / 160 s ceiling, exit 0, no faults, fixture unchanged. Original stick
normalization traced with Ghidra; unchanged generated helper passes 80 offline
value/ABI cases. 40% raw becomes 0.166605622 after the 30% deadzone; full input
becomes 1.0. Downstream camera response remains unresolved. No production bug or
speedup claimed. Next one bounded full-magnitude calibration with unchanged
rejection/alignment gates. See AIM_GEOMETRY_TRACE.md.


Calibrate stick response from live camera measurements before the next shot;
never convert historical angles directly into guessed hold durations. Use original
configured actor height for a fallback-center aiming reference, while retaining
skeletal/occlusion caveats and actual collision identity as the acceptance gate.
Bound to two calibration pulses and at most four corrections; stop without firing
if alignment remains inadequate. No production geometry change. See AIM_GEOMETRY_TRACE.md.

Do not change damage rules in response to the current miss. The external trace
records a non-object collision on the reviewed shot path, explaining absent actor
damage/reward. Reuse the validated debugger for positive-hit evidence only after
measured aim geometry is available; no reticle-flag hit oracle or screenshot-only
retry. Preserve original collision semantics. RenderDoc is unnecessary for this
guest non-object result absent a concrete visual contradiction. See SHOT_PATH_TRACE.md.

External collision-call tracer implemented independently of the native build.
Five synthetic debugger cases pass: two-thread TLS/entry capture, timeout detach,
unrelated fault/breakpoint forwarding and bounded event cap. Current PDB and
compiled linker-thunk calls validate the reviewed collision-to-damage path.
No title attachment this milestone; native and unfinished work unchanged.
Next one bounded shot trace at 00162830/000F0BE0 with exact EXE/PDB hashes,
then correlate collision identity with damage/reward. See tools/call_watch/README.md
and SHOT_PATH_TRACE.md. No FPS or gameplay-acceptance claim.

Prefer the original persistent firing-accounting fields over inferring a shot
from controller input or brief reticle flags. A bounded one-trigger control shows
counter 0 -> 1 and ammo 8 -> 7. Keep conditional hit counter semantics explicit:
weapon-state shortcuts and damage predicates mean it cannot prove actor collision.
Next diagnostic must capture actual collision identity; no production change or
additional aiming loop justified by this control. See SHOT_PATH_TRACE.md.

Reconcile complete sample streams before treating paused screenshots as state
coverage. reticle_target_live_01 contains 12 positive target flags that spot
checks missed. Do not use selected handle plus flag as a hit oracle: original
00106390 may return true for another intersected actor. Stop screenshot-only aim
retries; require actual shot/collision identity plus common-clock observation
before a further bounded combat test. Ghidra answers this guest predicate question;
existing RenderDoc Slaughter capture remains sufficient absent a pixel/binding
contradiction. No renderer, targeting, reward or charge-threshold change justified.
See RETICLE_TARGET_TRACE.md.

Current-build actor damage observation: full handle 0x00D000CF changes health
5 -> 2.5 -> 1.25; no hostile kill or reward increase. 879 samples, clean controlled
272.359-second exit, no faults, fixture/native/unfinished work unchanged. Original
XBE contains matching protected-actor halving/counter branch; historical actor
flags support it, but live branch predicates were not captured. Do not mistake
this hands-up target for an enemy-combat gate. Read-only detail observer now adds
raw classification flags/counter for the next targeted test. No production fix.
See ACTOR_DAMAGE_GATE.md; mission completion remains unverified.

Current-build score observer passes its HUD control, but timed combat replay does
not reproduce a hit: 810 samples retain score 2276, pending reward 0 and charge
1.5375. Target is visibly off reticle before final shots. Clean controlled exit
174.422 s, no faults, fixture/native/unfinished work unchanged. Do not infer a
score bug or repeat blind timed aiming. Original actor handle lookup now traced;
read-only observer validates 51 historical actors and rejects reused/removed slots.
Next visual-feedback aiming plus identity-checked damage/reward observation.
See REWARD_SCORE_TRACE.md; no production change or additional Slaughter test.

Reward/score observation clarified offline; no new playthrough or native change.
Original HUD sums per-section banked scores, while player+0x14F8 is pending reward.
Historical dump components [0,0,2276,0] reproduce HUD 2276; individual fields do not.
Unchanged generated ceil/integer helper chain passes 276 finite-input/ABI cases.
Read-only score observer passes retained-dump and negative controls. No arithmetic
fix justified. Next capture pending/banked reward with the proven aiming sequence
before inferring a combat failure from unchanged HUD. See REWARD_SCORE_TRACE.md.

Ordinary earned-charge/Slaughter activation gate now passes on native b73a7619.
Read-only observation recorded charge 1.5375 -> 2.0375 during ordinary firing;
normal Y activated the effect, drained charge to zero and exited. No gameplay
state writes. HUD score stayed 2276: no confirmed kill is claimed. Corrected
harness completed in 232.266 s, controlled exit, no faults, fixture unchanged.
696 samples and effect frame retained in combat_charge_live_02. All six unfinished
files match. Existing RenderDoc evidence reused; no native change or FPS claim.
See COMBAT_CHARGE_GATE.md. Next confirmed combat/interaction and mission coverage;
do not repeat activation-only boots or weaken original thresholds.

Ordinary combat/charge gate interrupted by a reproduced capture-trigger sharing
violation, not an identified native crash. Fine aim/rotation/firing work, but no
kill or charge increase; final aiming sequence was never delivered. Exact build
and honest interruption report retained. Harness now retries only Windows 32/33
within two seconds and preserves reports on orchestration failures. Four focused
Windows/lifecycle tests pass; no game rerun for this fix. Native b73a7619 unchanged.
See COMBAT_CHARGE_GATE.md. Next bounded normal combat with corrected harness and
observed aim direction; no input-only or diagnostic-charge acceptance.
New untracked PC gore-patch archive is preserved and inventoried, not applied.

Slaughter refusal traced to original charge gate: checkpoint has 1.5375, needs >=2.
Current-build ordinary Y control remains inactive. A clearly labeled isolated
four-byte charge setup to the normal maximum 20 enables original Y activation;
effect drains and returns to normal rendering. This is diagnostic, not earned
charge/combat acceptance. RenderDoc captures/replays 308 draws and confirms scene
source plus dependent lookup bindings. Controlled exit 116.969 s, no faults,
immutable fixture unchanged. Native b73a7619 unchanged; six unfinished paths match.
Corrected offline replay decoding for current 656-byte constants: 0 -> 9 decoded
states, identical output pixels. See SLAUGHTER_ACTIVATION_GATE.md. Next bounded
ordinary combat/charge and interaction coverage; no further effect workaround.

Read-only original-XBE Ghidra audit and current-build timer measurement pass.
The title uses elapsed seconds, original 1/120..0.25-second bounds, and a separate
scale divisor. Two unpaused windows advance guest timers within 0.2% of host time;
two paused windows hold gameplay timers constant. 450 samples, 45-second capture,
137.484-second controlled session, no faults, immutable fixture unchanged.
Native b73a7619 unchanged; existing 95/95 CTests apply. No pacing fix or FPS claim.
See TITLE_FRAME_TIMING.md. Next trace Slaughter activation prerequisites and reuse
retained effect fixtures; do not repeat cadence captures or the failed combat route.
All six unfinished paths remain byte-identical.

Integrated a reproduced shared-TSC initialization race fix through patch 53.
The old counter returns 1,000,000 guest seconds then zero in a forced concurrent
first-use test; Windows once initialization prevents the partial-origin read.
Rate remains 733333333 Hz, matching original-XBE wrappers verified with Ghidra.
Four bracketed real-clock intervals per implementation pass; this is not a speedup.
Full native build, launcher preflight and 95/95 CTests pass (137.08 seconds).
New native b73a7619...; no game run on it yet. No causal claim about combat or TLS.
See GUEST_CLOCK_INITIALIZATION.md. Next audit title frame-delta consumers before
inferring normal simulation speed. All six unfinished paths remain unchanged.

Bounded current-build combat/effect attempt did not pass: no scored kill or
Slaughter activation verified. Game Over and subsequent checkpoint return are
visually verified, but the late RenderDoc request hit the unchanged watchdog
(exit 3); no .rdc or controlled exit completed. Do not label the run successful.
Exact failed exe/PDB/receipt preserved. See CURRENT_COMBAT_ATTEMPT.md.
Next inspect simulation clock/cadence contracts before repeating combat routes.
No native change; six unfinished paths preserved; size 97.0276 decimal GB.

Current-build normal-menu section reload passes: unpaused ammo 8 -> 6, confirmed
Restart Section restores 8, and post-reload firing yields 7. Score stays 2276.
Controlled exit zero after 176.485 seconds; no logged faults or fixture changes.
This is one bounded functional scenario, not death/reload, the historical TLS
crash fix, sustained combat or mission completion. See CURRENT_RELOAD_GATE.md.
Next bounded combat/effect validation; do not repeat quiet timing or reload loops.
Native 13515c00 and unfinished work remain unchanged; size 96.7391 decimal GB.

Current native 13515c00 passes the short quiet checkpoint gate: 600 intervals,
mean 27.846 ms, p95 32.591 ms, 35.911 FPS; 23 intervals exceed 33.333 ms, max
42.192 ms. No profiler/RenderDoc/GPU timestamps, faults or fixture changes.
Scene verified. This is not a historical speedup, sustained combat result or
campaign completion. See QUIET_CURRENT_GATE.md. Move to bounded functional
integration; do not keep optimizing idle fixtures after this gate passes.
All unfinished paths are preserved. Project size 96.5986 decimal GB.

Read-only Ghidra audit scanned 868,576 instructions; its 13 low-bit matches
are not confirmed inline packet construction. Retained five-draw fixture has
zero inline words. This is limited evidence, not proof of global absence.
Keep inline candidates offline and deprioritize this branch until title usage
is demonstrated; no native fix is justified by synthetic correctness alone.
See INLINE_TITLE_AUDIT.md. Next bounded gate is quiet current-build frame timing,
then functional integration if the documented budget passes. No game run here;
native 13515c00 and all six unfinished files remain unchanged.

Expanded inline controls expose two independent fidelity issues. Width-only
fix fails 56/64 mixed layouts; component alignment plus element-span checks pass
all 64. Correct layout still fails all four fixed-transform output comparisons;
removing the unconditional inline transform bypass passes all four exactly.
Both are isolated candidates, not production fixes or game-speed claims. Pinned
xemu layout/draw source supports investigation but is not a hardware oracle.
Next inspect title inline packet state before changing its transform behavior,
and cover malformed element bounds/restoration. See tools/inline_layout_probe/
README.md and private/test_evidence/inline_layout_02. Native and unfinished work
remain byte-identical; no game run.

Offline inline-layout defect reproduced: signed-short and packed-normal formats
are assigned too many bytes, dropping all three synthetic primitives. A separate
candidate passes exact decoder-boundary comparisons (nine attributes per case),
with the float control unchanged. No production change or title-use claim.
The initial output fixture exposed the separate inline transform exception and
was not a valid equivalence oracle; failures are retained. Next resolve mixed
format alignment and transform semantics before integration. See
tools/inline_layout_probe/README.md and inline_layout_01/report.json.
Native 13515c00 and all six unfinished paths remain unchanged.

Current bounded GPU capture: native 13515c00..., 294 draws, 2.745920 ms GPU
draw intervals inside a 21.170176-ms envelope. The 18.424256-ms gaps remain
unclassified. Graphics CPU is 3156.25 ms over 3425.5546 ms wall (92.1% of one
core). Prioritize host preparation/submission/dependencies over shader tuning.
No quiet FPS gain or completion-policy change accepted. Six affected CTests,
seven harness controls and offline timestamp/pixel/error controls pass.
See GPU_TIMESTAMP_CAPTURE.md. Campaign and sustained combat remain unverified.
Earlier entries below are historical, including their then-current next steps.

Reject the v1.0.0 DSP upgrade for startup despite exact replay and lower median
cost: cold frames regress in all paired cases. No speculative warmup execution,
queue-latency increase or hidden underrun counters. See GP_JIT_V1_EVALUATION.md.

Use actual live ownership and eligible free extents to diagnose memory pressure.
High-water never falls and is not a leak metric. Keep strict image exclusion,
reclamation and pool size; the new actual-runtime pressure regression establishes
reuse under synthetic exhaustion, not later-mission safety. See CONTIGUOUS_PRESSURE.md.

- Stop the mixed synthetic upload branch after failing its reproduction gate.
  Do not fit allocation policies to an easier workload. Next verify real held
  keyboard/window delivery as a distinct bounded functional gate. Preserve all
  failed evidence, including the stale-binary run; enforce successful build
  completion and freshness before measurement.

- Use retained RenderDoc CPU call metadata to localize Map cost by resource.
  Require a mixed-stream reproducer before reopening an upload-policy candidate;
  full DISCARD serialization extents are not native copied-byte counts.

- Reject the owned fixed callback grouping adapter: it reduces submissions but
  fails consistent total-cost benefit versus CPU in three of four orders.
  Preserve its narrow ownership/pixel controls; do not install it in gameplay
  or infer gains from the idealized GPU bound. See OWNED_GROUPING.md.

- Current complete short PFB/thread capture points to graphics CPU execution
  and submission, not flip holds or late acknowledgment callback scheduling.
  Next test complete owned grouping offline; retain the rejected per-strip GPU
  threshold and ring-policy decisions. See CURRENT_PFB_PROFILE.md.

- Retain diagnostic evidence on an opt-in wall deadline at completed flips;
  exit 97 for partial results and never count them as requested-frame acceptance.
  Keep the hard watchdog for stalls inside draws. No production performance
  policy changes follow from this diagnostic fix.

- Reject the watchdog-ended sparse live run. Fix opt-in partial diagnostic
  retention before rerunning; do not lengthen watchdogs or treat coarse log FPS
  as accepted benchmark data. See PFB_SPARSE_LIVE.md.

- Do not promote a completion-policy change: unchanged tests recovered without
  one. Keep the earlier timeout as an intermittent observation and preserve the
  offline GetData/yield split diagnostic for recurrence. No GPU execution or FPS
  improvement is established. See COMPLETION_ISOLATION.md.

- Integrate the offline-verified sparse PFB diagnostic, not either cadence
  candidate. Preserve request snapshots and acknowledgment-overlap counts; expose
  whole-capture phase totals as unavailable. Reject the parameter candidate's
  stale GET boundary. xemu's independently completed PFB model and successful
  ports' HLE KickOff hooks are architectural evidence, not permission to copy a
  no-op across differing native command-ownership rules.
- Retain the completion-reference timeout as a failing acceptance gate. Its
  preserved-recorder control also fails; bounded diagnostic prefixes are not
  passing correctness tests. Do not increase the timeout or forge completion.

- Use the current e4c310ce... RenderDoc frame as a private offline debugging
  baseline. Do not infer missing textures from null slots whose stage mode is 0,
  or infer wrong lighting from scene darkness alone. Keep replay GPU event sums
  separate from live frame/CPU time. No renderer change follows from this audit;
  require a localized discrepancy and reference before shader/state correction.

- Retain PFB diagnostic prefix as explicitly incomplete evidence, not an accepted
  600-interval benchmark. Keep overflow rejection and all failure artifacts. No
  scheduling or completion fix is accepted. Phase-0 service cadence deserves an
  offline dependency audit; neither Sleep(0) nor flip pacing is supported as the
  dominant PFB delay in this prefix. GPU-event pending spans remain nested in CPU
  wall phases and must not be labeled GPU execution. Validate sparse recording
  offline before another game capture. See PFB_LATENCY.md for acceptance gates.
- Keep optional dual-thread wall-stack profiling separate from quiet FPS. The
  game thread's measured hot PFB-flush spin is a graphics dependency, not a
  gameplay algorithm to replace. Preserve flip-held acknowledgement, GET and
  actual GPU completion while investigating latency. Do not equate sampled
  waits with exclusive GPU time. Retain the rejected vblank helper decision.
- Reject integration of the bounded per-draw raw-fetch fixture: owned raw input
  halves upload bytes but does not consistently reduce total completed-work
  time. Preserve the fixture and all orders, including outliers. A persistent
  mirror or grouping needs a distinct reuse/ownership hypothesis first.

- Honor the user's sub-100-GB project storage target. Distinguish sparse logical
  size from actual allocation. Remove only verified duplicate/regenerable data;
  preserve historical sparse image extents with a tested recovery path, and
  losslessly compress unique captures/dumps. Keep actual saves, active inputs,
  current executables/symbols and all uncommitted development work.

- Reuse the existing vertex comparison pipeline for supplied shader assets.
  Keep instructions unchanged, label generated inputs as synthetic, record every
  output including nonfinite values, and require exact CPU replay plus bounded
  GPU error. Do not rewrite pixel specialization when the retained selected slow
  states already take the existing shortcut; first establish a new opportunity.

- Feed actual privately supplied pixel-program definitions into the existing
  D3D11 fixture, preserving their instructions and varying only controlled
  runtime inputs. Compare against the scalar combiner and explicit texture-stage
  oracle. Keep asset bytes private and distinguish these tests from real material
  bindings, filtering, original-hardware comparison and gameplay.

- Close the packaged mode-6 gap with verified register order and existing owned
  draw state. Test actual scalar and D3D11 paths, compact resident handoff,
  filtering, matrix/palette mutations and exact unsupported-mode diagnostics.
  Preserve the previous executable and full regression evidence. Do not convert
  metadata coverage into a claim of campaign use, visual fidelity or FPS gain.

- Inventory all supplied resources before seeking later-mission failures by
  playing. Verify archive semantics against the Xbox loader, retain ordered
  duplicate names without extraction, and reject malformed compression/lengths.
  Treat packaged unsupported bump-mapping mode 6 as an offline implementation
  target; do not equate asset presence with proven gameplay reachability.

- Verify the complete host-input-to-USB-report software path with actual
  production modules and deterministic Windows device endpoints. Keep physical
  hardware, window-message delivery, OHCI and title acceptance separate. Reuse
  existing draw merging; do not retime an already implemented optimization.

- Diagnose cold DSP cost with fresh-process replay of retained bus/output
  traffic. Keep strict output checks and exclusive timing files. A cold stall
  during silence in retained captures does not establish audible failure in
  another run; do not increase latency, change gain or hide underrun counters.
  Initial EP reset=0 is point-in-time evidence, not proof of whole-game absence.
  Move to offline input-chain compatibility without another startup playthrough.

- Supply original-reference input only at a verified successful XInput return,
  in the exact caller stack local, with byte readback and caller/stack/status
  checks. Never force success or patch game progression. Use caller hardware
  breakpoints instead of relying on single-step interrupt timing. A supervised
  snapshot session can be reattached without restarting the title.

- Migrate a private reference copy explicitly after original key capture and
  native-save signature verification. Preserve the payload and all existing
  native progress/default keys. Original UI rejection of the zero-key copy and
  acceptance of the re-signed copy establishes an actual compatibility benefit.

- Reject unused-constant masking when retained raw constants show no opportunity.
  Preserve partial replay evidence and its timeout honestly; do not spend another
  game launch or replay to rescue a weak optimization. Keep the native runtime
  unchanged while functional original-reference input is investigated.

- Reject CPU matrix preparation when complete executor timings fail to show
  a consistent small-strip gain, even though isolated math and exact mutation
  tests pass. Archive the generated public-source candidate, binary and input
  hashes. Keep it outside production and spend no game run on it.

- Close a performance candidate without a reference rerun when it executes
  no candidate draws. Retain the verified optional implementation and honest
  result, then inspect existing trace data before collecting more gameplay.
  Do not force tiny strips through the known slower GPU path. Investigate
  CPU reuse across strips with explicit register invalidation instead.

- Add a separate fixed-function resident capability that owns shared state
  and inputs, preserves exact CPU projection validity, and uses existing
  clipping/depth/completion behavior. Select only measured large lit batches
  (256 decoded vertices / 768 indices); small changing-state draws regress.
  Require complete synthetic fallback/mutation coverage and native 89/89
  before one matched game comparison. Preserve the earlier executable and
  exact measured sources; leave interactive selection unchanged meanwhile.

- Preserve exact CPU projection w through a weighted-position preflight;
  reject the whole batch before submission if any projection fails. Qualify
  archived GPU outputs through the real clip/depth renderer and retain a
  deliberate depth mutation control. Treat that propagation test separately
  from a live fixed-function shader and its submission cost. Share state per
  draw in the implementation; never transport the oracle's 8-KiB case records.

- Qualify fixed-function GPU arithmetic against the actual static CPU executor
  in an isolated test, including weighted modes, current/missing attributes and
  lighting state mutations. Require exact validity and quantized color, report
  float tolerance honestly, and prove detection of a wrong GPU position. Do not
  mistake the large independent-case buffer or validation readback for production
  transport. Preserve whole-batch projection rejection before any renderer use.

- Reject the attribute loop/getter candidate after exact tests show regressions
  in seven of ten workloads; spend no title run on it. Gate pure method-survey
  counting on the already-cached survey switch at both walker call sites. Keep
  execution, parse health and strict faults unchanged and verify full command/
  GET transcripts with survey on/off. Promote the diagnostics cost fix after
  87 native tests; claim only its isolated walker gain, not new game throughput.

- Sample the actual rendering worker during a bounded checkpoint window, with
  preallocated memory and static pinned PE unwind tables. Resume it before IO
  and resolve exact-build symbols afterward. Report wait stacks, truncations,
  depth limits and sampler cost explicitly. Preserve the archived executable
  and PDB so future builds cannot invalidate symbolization. The denser profile
  selects attribute decoding for offline work; diagnostic FPS is not promotion
  evidence and existing unsuccessful ring/polling variants remain closed.

- Keep matrix-preparation timing separate from whole-executor benefit. Preserve
  the isolated helper and failing stale-cache control, but do not add a runtime
  cache or GPU fixed-function adapter based on long-reuse microbenchmarks alone.
  The original CPU SIMD path remains unchanged while sampling density improves.

- Transport resident attributes compactly at the executor boundary only when
  the consumer explicitly accepts that layout. Preserve full records for dense
  programs and ordinary registrations. Validate masks against compiled layouts
  before queued state changes, and own all data before callback return. Promote
  launcher selection after exact offline checks and the single matched game pair
  shows +10.05% throughput with no faults; retain the full-record control.
  This is a measured incremental gain, not steady 30-fps or mission acceptance.

- Expose the verified GP/JIT backend as an explicit interactive launcher option
  after the repaired runtime passes a bounded input/audio smoke. Validate its
  receipt before save creation or launch and retain environment isolation. Keep
  defaults unchanged; one startup starvation and incomplete broader fidelity
  are explicit limits, not hidden by the clean gameplay interval.

- Verify per-title key exports at original XBE entry through read-only GDB,
  checking original instruction bytes and thunk targets. Keep extracted key
  bytes private and separate offline signature mismatch from UI load acceptance.
  Do not change the default key under existing native saves. The failed headless
  mode is superseded by the proven normal-display capture, not retried unchanged.

- Prepare original save references with the pinned XboxDev FATX library on
  exclusively new sparse disks. Require reopen/byte-exact import and a synthetic
  mutation control, preserve EEPROM/media and use snapshot writes. A title boot
  or unsuccessful automated input does not prove save acceptance or rejection.
  Preserve the native zero-key HMAC finding separately from the input gate;
  investigate the real key contract before altering compatibility behavior.

- Reject the polling candidate for production after its one game pair shows
  no benefit (26.3317 vs 27.1542 fps). Archive its patch outside the active stack
  and preserve its exact build/probe/evidence. Restore the tested reference
  runtime. Both this and the HRTF experiment are closed without fresh evidence;
  next investigate original-execution save compatibility using isolated media.

- Remove only ownership queries whose results are unused by the ack register.
  Keep fresh calls for PMC and PCRTC individually: caching one answer across
  the loop would change the concurrency contract. Preserve clock arithmetic,
  acknowledgement masks and flip/DMA ordering. Exact extracted-code output
  comparisons and local timing qualify the change; game benefit needs its own
  bounded gate, with an all-register same-executable reference available.

- Close HRTF game timing after the corrected-build pair shows no benefit.
  Exact offline filter speedups do not imply end-to-end gains: the candidate
  completes cleanly but is 3.27% lower FPS in this pair. Keep scalar default;
  do not rerun to seek a preferred result. Inspect existing GPU-worker evidence
  for a new independent target before spending another title boot.

- Fix the captured GP corruption at its allocator classification source.
  Empty coalesced records do not participate in address ordering. Search only
  nonempty records and verify both containment bounds, preserving allocation
  placement and original DSP/game behavior. Validate against explicit live
  allocation ownership, not against another call to the same resolver. The
  exact damaging-store dump and failing original fixture justify this change.

- Follow the preserved crash's data chain to the first damaging store.
  The scalar failure rules out HRTF optimization as a necessary trigger.
  A 24-bit-looking pattern alone does not identify its writer. Use hardware
  data breakpoints across contiguous/tiled/private aliases with exact-build
  address pinning; verify new-thread coverage, detach and exception forwarding
  on synthetic children first. Keep the original lookup and all game code
  intact. Diagnostic runs cannot count as quiet performance acceptance.

- Make bulk physical transfers agree with the existing per-byte resolver.
  Page alignment alone does not establish backing continuity: named heap blocks
  and exact image boundaries can split a page. Query classification and span
  together under the heap lock, retain the old algorithm as a failing control,
  and verify that writes preserve the alternate backing. Do not infer the
  historical game crash cause from a synthetic corruption reproduction.

- Compare equivalent audio output boundaries before interpreting clipping.
  Use verified process-only Windows capture for the supplied xemu and replay
  the retained native WAV through its actual host backend. This exposes host
  processing without another native game run. Anchor long audio sequences
  before refining short passages; a short-window match can select unrelated
  content. Keep waveform residuals and untested gameplay audio explicit.

- Optimize the measured HRTF filter with bit-exact products, tap accumulation
  order and settled-parameter reuse; preserve subnormals and processor rounding.
  Offline speedups do not justify default promotion when the game gate faults
  before measurement. Keep scalar default and retain the candidate opt-in.
  Preserve the unexpected curve fault as unresolved, with original disassembly
  and exact failed build. Add tested full-memory dumps to checkpoint benchmarks
  instead of repeatedly playing to reproduce a fault without sufficient state.

- Localize a backend mismatch to the first state word and instruction before
  selecting a preferred backend. IFcc/IFcc.U decoding was absent in the C
  donor; the JIT follows the processor manual. Apply the small correction to
  generated build copies, preserve the clean donor and a failing original
  control, and qualify synthetic semantics plus complete retained native
  traffic. Do not change original DSP/game instructions to force agreement.

- Give image-backed PCM unique physical pages by strictly excluding the image
  from contiguous allocations. A same-build A/B proves the cause, and exact
  original/native decoded bytes rule out format/decoder changes. Refuse an
  impossible physical range instead of silently falling back to a second
  backing page. Cover pinned requests as well as ordinary allocation. Preserve
  legacy/preference modes for controls; do not globally prioritize image RAM
  over legitimate APU metadata. Keep GP/JIT acceptance separate.

- Require real audio output evidence before enabling the GP by default. The
  startup recording exposes upstream clipping despite exact synthetic DSP
  fixtures. Record one bounded bus stream and replay it offline. Keep cycle
  accounting separate from data equivalence, and retain the C/JIT dynamic
  scratch-address mismatch as a distinct unresolved gate. Use original PCM
  captures to reject the tempting but incorrect 8-to-16-bit format change.

- Adopt xemu's pinned JIT only after complete output/state comparisons and a
  real MSVC-to-GNU boundary test. Keep allocations inside the providing DLL,
  version the C API, validate the build receipt, and retain the C reference.
  Preserve all upstream licenses. Offline boundary timing proves the speed
  benefit; the different-executable game comparison is supporting evidence.
  Use a fixed checkpoint once per accepted runtime change, not repeated play.

- Keep actual GP execution opt-in after correctness acceptance: it matches the
  xemu listener transfer exactly, but costs about 18.4% FPS in the same-binary
  checkpoint comparison. Use a matched control rather than attributing the
  whole gap from the historical 33.48-fps result to DSP work. Next optimize with
  offline graph workloads. Record the GP page-mapping requirement in a real VEH
  test; direct MMIO-function tests alone missed the native integration gap.
- The native binary now links the unchanged xemu C DSP core, with its explicit
  GPL-2.0-or-later provenance and retained license texts. Keep donor assertions
  active, default execution off, and original title instructions/assets intact.

- Take the original DSP's DMA destination and call target as the program-load
  evidence, rather than inferring it from the host descriptor's length. Verify
  all words against private decoded artifacts; preserve donor poison/assertions.
  Test the GP boundary with actual reset, DMA and instruction execution, including
  omitted-bootstrap and omitted-doorbell controls, before native integration.

- Attribute the four listener coefficient mismatches to GP state using the same
  original translated converter and listener on both inputs. Keep the math intact:
  zero state exactly reproduces native, actual state exactly reproduces xemu.
  Prioritize the real GP device bridge over a silent listener-specific patch or
  an approximate host-effects switch. The latter does not cover four programs.

- Use the user's now-working xemu as an actual title reference. Copy firmware,
  EEPROM and HDD privately, use snapshot mode, and verify exact XBE bytes at
  hardware breakpoints. Keep guest-memory writes and software breakpoints out of
  the capture driver. Compare matching native/original listener inputs before
  attributing coefficient differences. Do not treat successful API returns or
  reads from unimplemented GP memory as valid DSP state.
- Preserve generated-file timestamps only after full byte hashes prove contents
  unchanged. Supported hook regeneration changes only the required source chunk,
  avoiding an unnecessary full native rebuild without editing generated bodies.

- Use the real donor peripheral/DMA path for title effects, but reject unsupported
  peripheral accesses in the surrounding reference fixture. Preserve original
  effect bytes and separate initial-image reverb execution from actual listener
  settings. Capture those through original calls and deferred-commit semantics
  before selecting any runtime effect replacement.

- Compare recognized host effects with actual private title DSP execution before
  adoption. Preserve full integer accumulator precision through final output-bin
  addition; early clipping in the SDK float crosstalk path differs on nonempty
  outputs. Keep the verified candidate offline until live state/routing bindings
  are established. An effect's fallthrough is modeled by fixture code appended
  after its exact bytes, never by modifying the title's program.

- Validate actual donor DMA and bootstrap separately from game integration, with
  byte expectations and controls that omit transfers. Keep donor model completion
  timing distinct from hardware proof. Assess the existing SDK host-effects path
  against the title's actual image and DSP reference before implementing the much
  larger GP/EP device bridge. No additional playthrough is needed for these gates.

- Compile xemu's unmodified C DSP interpreter as an isolated pinned reference.
  Only host declarations, endian helpers and optional tracing are adapted in
  project-owned probe headers. Keep donor code clean, preserve its GPL provenance,
  and require a failing no-execution control. A working core alone does not
  justify replacing the APU's missing MMIO/DMA/scheduling integration.

- Reuse pinned upstream audio fixtures before changing audio behavior. Separate
  passing voice/output contracts from actual GP/EP program execution: the current
  DSP bypass cannot establish effects fidelity. Assess a pinned interpreter
  outside the game first, retaining its distinct license/provenance and requiring
  synthetic execution evidence before a runtime integration decision.

- Preserve native evidence before guest TLS/stack diagnostics can fault again.
  Enable unique private dump paths in normal play and retain the launch-matching
  executable, symbols and receipt after a failure. Verify this with synthetic
  faults and archive mutation tests rather than another long gameplay session.
  Keep in-process dump reliability limits and the unresolved historical cause
  explicit; a passing crash fixture is not a gameplay stability fix.

- Handle lost Windows keyboard taps with an explicit launcher-selected 50-ms
  minimum for buttons, keeping zero as the upstream default. Do not extend
  movement/aim keys or physical-controller states. Preserve immediate focus-loss
  clearing, long-hold release, and autorepeat semantics. Use deterministic timing
  and unchanged-source negative controls, then one real keyboard acceptance run.

- Treat an instruction operand decoded from another candidate entry as an
  overlapping stream, not a reason to truncate the original body. Preserve both
  candidates, verify corrected tails against original bytes/Ghidra, regenerate
  through supported stages and compare every emitted function. Keep strict
  diagnostics for genuine unsupported paths. Use failing old-code native controls
  to prove stack/frame repair; do not infer unrelated crash fixes.

- Actual launcher acceptance must exercise Windows input and normal window close.
  A title screen or passing scripted-pad benchmark does not prove keyboard play.
  If taps fail, log their arrival and reproduce the sampling case offline before
  another game run. Preserve separate persistent saves and immutable benchmarks.

- Reuse fixed-function eye-space position/weights only within the same vertex.
  Preserve the original arithmetic as a compile-time test control and the
  unskinned lighting path's implicit w=1. Require full output-byte equivalence
  and consistent larger CPU measurements; reject noisy short timings. Keep
  synthetic gains separate from absolute checkpoint FPS. Bound manual acceptance
  attempts and stop navigation without a new gate instead of replaying the route.

- Gate gameplay evidence on delivered controller events, since the USB script
  clock differs from process time. A frame taken before a firing event is not an
  input failure. Distinguish observed ammunition changes from movement commands
  merely being delivered, and backend audio accounting from audible fidelity.
  Keep persistent play saves separate from immutable benchmark fixtures; seed
  once with hash verification and exclude diagnostic environment variables.

- Cache process-start capture and near-clip options at programmable backend entry,
  matching the existing scalar clip option lifetime. Keep the trigger file live
  and configured capture on the scalar path. Validate this small CPU change with
  an offline executor sink and both run orders before game integration; its large
  synthetic percentage applies only to programmable transport, not whole frames.

- Use one captured native frame for counter inspection and offline shader
  substitution before another performance run. Counter collection covers all
  draws; expensive state inspection covers only selected events to avoid replaying
  the frame prefix hundreds of times. RenderDoc is optional and private captures
  never enter version control. Exact matching of redundant combiner tails may
  reuse the existing simple-program path; all other programs retain the general
  interpreter. Require scalar mutation tests, full-frame byte equality and a
  quiet same-executable control before claiming a native performance gain.

- Configured flip capture must emit only completed requested flips, even while
  its trigger is inactive. Periodic report/early-draw target dumps are partial
  diagnostics and cannot serve as frame or gameplay evidence. Reject scene-gate
  failures despite successful timing; use the menu's displayed B action and
  settled unpaused capture. The 29.14-fps idle result is separate from combat,
  audio, simulation-speed and mission coverage.

- Integrate direct XBE loading and independent symbol/extraction audits as
  analysis tools, preserving working runtime and generated-code boundaries.
  Verify candidate ABI metadata against callee/callers and test argument meaning,
  not just transport self-consistency. Correct MakeRequestedSpace to minimum
  stack/requested EAX. Record raw upstream validation errors even when CTest
  permits them. Keep xemu separate, use loopback/paused read-only probes, and
  distinguish debugger transport from actual Xbox/title execution. Firmware
  absence must not cause repeated boot attempts or stop independent native work.

- Attribute renderer costs by input category and API before further changes.
  Ordinary Map, not memcpy, state binding or final-frame readback, dominates the
  measured window. Close inconsistent/slower ring, unbound and sized-buffer
  experiments without game timing. Use actual GPU capture/replay to investigate
  the gap between simplified upload fixtures and the real workload. RenderDoc is
  a diagnostic tool only; it must not become a required runtime dependency.

- Capture bounded geometry signatures once and compare admission/capacity/key
  policies offline. SHA-256 identifies candidates for analysis only; live reuse
  still requires exact owned bytes. The trace-supported 64-MiB/512-entry revision
  passes correctness and reduces modeled traffic but gives no useful checkpoint
  gain. Close caching work and keep it disabled. Measured final-frame Map/transfer
  is too small to justify a presentation rewrite now; instrument flush sub-stages.

- Use the user's PC executable as a private, read-only renderer reference.
  Hash-gate title addresses, validate COM objects/arguments in assembly and
  distinguish wrapper/mod behavior from retail behavior. Do not transplant PC
  routines/assets. Test the persistent-buffer principle through an opt-in bounded
  host geometry cache: sampled keys only locate candidates, full owned bytes prove
  equality, second sightings admit immutable buffers, misses use normal upload.
  Preserve state/constants, mutation handling and real completion. The first game
  profile shows no gain and substantial turnover; do not run a quiet pair until
  a concrete correction passes offline evidence.

2026-11-16:

- Preserve both supplied inputs in place. All extraction and analysis goes under ignored private/. Ignore the existing PC installation in its entirety before staging.
- Pin dependency checkouts by full commit in a manifest; keep their separate Git histories under ignored external/. No remote project repository is authorized or created.
- Evaluate both frameworks with the actual XBE before selecting a runtime. XboxRecomp has a portable analysis pipeline; XboxXBERecomp supplies XDK 5849 signatures but the game's D3D8LTCG requires ABI validation.
- Analyze all executable sections for the first comparison, not just .text. The XBE also marks data sections executable; candidate functions and ABI inference are not verified semantics.
- Use upstream XDVDFS reader, then independently compare every extracted file's bytes to its ISO extent. No redundant ISO utility installation needed.
- VPP inspection accepts only the observed v3 equal-length layout, and rejects unknown compression and unsafe names. Preserve uninterpreted trailing bytes in the original archive.
- Do not enable speculative uncensor patches. Collect evidence now; default enabled policy applies when a restoration is implemented and behavior verified.
- No system tool installation needed so far: Python, Capstone, CMake, MSVC and Clang are already present. Use Clang for the alternative framework, as upstream specifies.

- Provisionally use XboxRecomp for runtime bring-up based on actual linked entry execution; retain the alternative raw pipeline for comparison.
- Store local dependency fixes as reviewed patches against pinned commits. Correct runtime volume semantics and translator flags; do not bypass guest validation or waits.

- Enable implemented DMA GPU execution, guest-built events and paced vblank for this hash-gated probe. Resolve the guest semaphore on actual release commands; do not mirror submitted counters. Track runtime-observed discovery seeds as addresses and evidence notes, with no proprietary instruction bytes.

- Use a narrowly verified XDK software-method completion bridge for method 5, rather than synthesizing an interrupt register path that the upstream acknowledgment worker currently clears. The original handler only signals the same KEVENT; other software methods are not claimed as implemented.
- Enable the existing APU model for startup. Add optional native stack sampling to distinguish blocked workers from game loops. Controller testing uses the actual translated USB driver and OHCI model.

- Preserve PsCreateSystemThreadEx CreateSuspended for spawned workers using the native thread creation flag. The Bink mission worker is intentionally created before its event handles; starting it early violates the original initialization order. Do not mask the resulting invalid-handle exception or fabricate event handles.

- A GPU scan work budget is a scheduling boundary, not completion. Preserve GET and pending command state on yield and resume from actual GET even when PUT is unchanged. The remaining recorded-buffer jump cycle must be diagnosed; do not skip it, fabricate a fence or report playable gameplay.

- Implement observed GPU software method 13 by invoking the original translated fixup routine on the GPU worker with an isolated guest stack. Preserve GPU command ordering and CPU state. The verified dispatch arithmetic selects the original metadata record; never replace recorded-buffer jumps with guessed continuations.

- Enable the existing heap/contiguous reclamation path after observed mission-transition exhaustion. Preserve the 64 MiB arena. Implement requested NV097 matrix blending rather than removing draws; captured method state demonstrates mode 5 use. Keep replay snapshots private.

- Enable the implemented DISPATCH gate for original XInput submission ordering: completion DPCs must wait until the raised-IRQL pending-status store is complete. Validate real transfers and existing ordering tests; never force feedback status to success. Use presentation-time frames for gameplay QA because periodic draw-surface dumps can be shadow maps or unfinished draws. Scope /Ob2 to software GPU files after an identical-output combiner benchmark; no fast-math changes.

- Specialize only exactly matched combiner words and mathematically equivalent texture addressing. Retain generic fallbacks, differential-test finite output bits and NaN classification, and measure actual completed gameplay frames separately from synthetic speedups.

- Accumulate raster diagnostics on worker stacks and merge after synchronization, avoiding per-pixel data races and cache-line contention. Preserve triangle ordering, pixel math and actual guest framebuffer writes.

- Cache only texture address geometry at state updates, with an explicit temporary-layout update for backend decoding. Keep texels/palettes live. Use optional batch/raster wall-time counters to choose further performance work; synthetic gains are not evidence of whole-game gains.

- Test cross-draw raster queuing only behind RECOMP_RASTER_DEFER until mission evidence passes. Allow only vertex-assembly methods between queued draws; flush before state/completion boundaries and disable merging for possible target feedback. Match patch stacks by reconstructed prefixes so overlapping reviewed hunks remain reproducible without overwriting unknown edits.

- Use integer arithmetic only for blend pairs exhaustively matching all UNORM8 inputs; retain the general evaluator for other factors/equations. Explore hardware rendering by forwarding complete guest state rather than registering the existing incomplete stage-zero backend.

- Keep the D3D11 backend opt-in while establishing fidelity. Select the hardware adapter explicitly, preserve the scalar guest vertex pipeline and complete combiner state, use real occlusion results, and finish/read back GPU writes before guest semaphore completion. Keep hardware-versus-scalar rounding tolerance bounded to one UNORM byte in differential checks. Do not treat menu frame rates as gameplay performance evidence.

- Treat target memory as GPU-owned between submissions and completion/readback. Validate guest CPU changes once after completion, preserving legal host writes without a whole-frame scan at every draw. Keep real completion/readback semantics while measuring their cost. Hardware draw state is copied, so submit it at scan boundaries and explicit completion points; software raster state changes retain their existing drains.

- Preserve real USB/XInput gameplay when testing: scale only explicitly scripted stick reports using a bounded optional percentage. Do not modify interrogation pressure, enemy health, scoring or outcomes to make an automated interaction pass. Keep per-draw progress logs opt-in after native samples identify logging on the GPU hot path; periodic diagnostics and error reporting remain.

- Resolve the semaphore from live memory on every release; use contained actual reads rather than repeated VirtualQuery calls. Reject inaccessible/unmapped targets and restore a guard flag consumed by validation. Never cache completion pointers or manufacture completion.

- Reuse transformed vertices only for identical indices inside one immutable draw, and bypass reuse whenever vertex-program context writes are enabled. Keep RECOMP_XF_CACHE=0 for reference runs. Surface-transfer optimizations must preserve byte layout, padding and unaligned access; no readback is skipped.

- Limit color readback to conservative projected/scissored dirty bounds, with a rounding margin and full fallback for nonfinite or nonpositive homogeneous w. Keep a real one-pixel CopySubresourceRegion/Map completion for depth-only or clipped work; PUNISHER_READBACK_FULL retains the full-surface reference. Differential tests hash all guest memory after each synchronization. API reference: https://learn.microsoft.com/en-us/windows/win32/api/d3d11/nf-d3d11-id3d11devicecontext-copysubresourceregion .

- Revalidate CPU-visible render-target memory before direct SRV sampling after completion. Invalidate validation on every synchronization, including targets only sampled since the prior boundary. Do not assume cached GPU pixels remain authoritative after a CPU ownership interval.

- Implement dependent texture AR/GB as normalized lookups using the selected earlier texture-stage result, without perspective division by the current coordinates. Stage 1 reads stage 0; stages 2 and 3 use method 0x1E78 selectors. Semantics reference: https://registry.khronos.org/OpenGL/extensions/NV/NV_texture_shader.txt ; NV2A selector encoding cross-check: https://github.com/xemu-project/xemu/blob/master/hw/xbox/nv2a/pgraph/glsl/psh.c . Project-authored implementation; no copied shader generator code.

- Route the hash-verified title’s observed non-3D object bindings through a project handler. Implement actual NV062/NV09F SRCCOPY with completion/readback before copying guest bytes; never fake success for unsupported blit operations. Source semantics: https://github.com/xemu-project/xemu/blob/master/hw/xbox/nv2a/pgraph/pgraph.c and https://github.com/xemu-project/xemu/blob/master/hw/xbox/nv2a/pgraph/vk/blit.c . Implementation is project-authored from register semantics, with local bounds/completion regressions.

- Cache texture/sampler descriptor lookups only, using map nodes that live for the renderer lifetime. Continue comparing guest texture and palette bytes on every draw. Do not infer immutable texture memory across a pushbuffer walk: software fixups and other ownership transitions need explicit consideration before any such optimization.

- Confirm checkpoints by observing Restart Section after an actual gameplay death; a loading screen alone proves only a transition. Record section-2 success separately from mission completion and unresolved native stability issues.

- Update linear render-target validation snapshots only for completed readback pixels. Preserve the prior snapshot for untouched pixels and retain the full guest-memory comparison at the next ownership boundary. Keep swizzled snapshots on the original full-copy path and expose PUNISHER_SNAPSHOT_FULL for differential checks.

- Record hostage outcomes individually: surviving civilians plus successful talk/bonus verify rescue. Entering the room or defeating an enemy alone does not. Keep normal combat deaths separate from native failures and mission completion.

- Validate small GPU software-callback spans with bounded actual reads and the existing guard-restoring exception filter. Keep event signaling and guest fixup execution outside that validation handler so unrelated execution faults remain visible.

- 2026-11-17 user-directed workflow reset: prioritize bounded checkpoint benchmarks, replayable graphics fixtures and an XboxXBERecomp API-level feasibility comparison, informed by Tenchu Z and original-Xbox Tenchu RFD. Suspend repeated manual mission retries. Preserve 2605982 as the baseline; matching XDK 5849 does not establish matching LTCG ABI. See RELEASE_PLAN.md for decision gates.

- 2026-11-17: use isolated, hash-verified checkpoint copies and bounded flip measurements. Require fresh complete capture review before accepting scene identity. Keep profiling runs separate and label paused throughput separately from simulation speed. Stop full alternative-runtime migration at proven device-binding/pushbuffer gaps; use an isolated unmodified SDK shader-generator probe to assess narrower reuse. Successful HLSL compilation is not GPU correctness evidence.

- 2026-11-17 vertex replay: compare raw instruction outputs independently of viewport/fog/raster policy, record the secondary-color-alpha compatibility adjustment, preserve failing evidence, and keep context-writing shaders on CPU. Reject GPU transform-to-CPU readback based on measured batch costs. GPU timestamp-only speed is not frame-rate evidence. A compiler switch is rejected by matched corpus measurements. The next candidate must retain vertex results on GPU through drawing and pass draw/depth/clip equivalence before promotion.

- GPU-resident draw rollout: retain native API/kernel and command execution; use the pinned MIT shader generator behind a project adapter. Preserve near/eye clipping in a geometry shader, bypass fully-inside reconstruction, and keep far clipping disabled as in the reference. Own all queued inputs/indices/constants before callback return; flush prior users before texture replacement. Indexed reuse and compatible batching earn retention through bounded measurements. Relative constant addressing remains on CPU because upstream clamping differs from the current interpreter. Keep the path opt-in until textured draw/frame and mixed-path depth gates pass. Same-executable CPU/resident results establish the initial gain; later-build queued measurements are labeled separately.

- 2026-11-17 repository comparison: retain current runtime and exact texture validation. Prioritize cost attribution, offline texture mutation/depth fixtures, proven writer coverage and GPU ownership. Do not substitute sparse signatures or once-per-frame checks as complete invalidation. Persistent shader caching is secondary unless compilation timings justify it. Pinned references and reuse boundaries are recorded in RENDERER_REFERENCE_RESEARCH.md; no third-party code imported.

- Resource optimization gates: same-draw identical-stage reuse and copy-before-map
  batching are opt-in only. Preserve texture/palette checks across every draw and
  disable local reuse when any stage references a known target. Preserve copyback
  order for overlapping ranges. A 0.43% paired throughput change is insufficient
  evidence for promotion. Record nested CPU timings as such, especially Map wall
  time; do not call it GPU execution time. Do not infer writer coverage from locks
  when generated stores and aliased mappings bypass them.

- Recognize actual runtime backing domains: tiled 0xF0000000 aliases contiguous
  0x80000000, while low RAM is separate. Unknown ranges cannot prove disjointness.
  Notify observed image writes after copying and prepare both source/destination
  before copying. Keep range-copy optimization opt-in. A single diagnostic run
  showing zero dirty readbacks avoided closes this experiment for the paused
  workload; no timing pair is justified. Do not turn partial write notifications
  into permission to skip exact checks or semaphore CPU visibility.

- Keep CPU-access protection in an isolated probe until all alias and lifecycle
  gates pass. Preserve actual GPU event completion even when CPU visibility is
  deferred. Service readback on its owner thread through a private mapping; failed
  requests must leave consumer aliases inaccessible. Rearm requires externally
  quiescent consumers: handler serialization alone cannot stop ordinary RW stores.
  The observed synthetic 200-to-20 readback reduction at 10% access is a mechanism
  result, not evidence of game FPS or actual target access frequency.

- Supersede the prior fixed-owner-thread/all-consumers-stopped live integration
  requirements with serialized immediate-context access and revoke-both-aliases
  BEFORE exact CPU validation or GPU work. D3D11 supports thread migration with
  serialization. Preserve real semaphore GPU completion, use a private view for
  materialization, and fall back eagerly for uncertain or host-owned ranges.
  Runtime file I/O, guest protection updates/queries and page-watch instrumentation
  must not silently bypass tracking. The measured +12.94% quiet checkpoint gain
  justifies retaining opt-in integration; it does not justify default promotion.

- Reuse successful event completion only while no new GPU resource work has been
  submitted. Keep a repeat-event reference for offline validation and report actual
  game reuse opportunity before spending another quiet timing pair on this change.

- Keep texture write tracking experimental after zero bytes avoided in its first
  game diagnostic. Preserve conservative host/target exclusions; do not weaken
  them to manufacture a speedup. Move to other measured costs.

- Adopt the reference projects' optimized builds with symbols, pinned SDK patches,
  Ghidra-based ABI recovery and bounded capture/test gates. Keep /O2 /Ob2 for
  gameplay after clean checkpoint validation and lower CPU cost; the +0.38% FPS
  observation is below a defensible performance claim. Preserve /Od reference.
- Keep reviewed ABI metadata separate from production config until adapter probes
  validate actual argument delivery. Reuse XboxXBERecomp APIs where proven; defer
  wholesale migration until required bindings and optimized-away inputs work.

- Keep scanner output immutable and apply hash/pin-checked reviewed bindings in a
  private SDK overlay. Represent optimized-away inputs explicitly as unused with
  fail-fast reads, never as guessed registers or zero values. Correct the false
  IsBusy identification to preserve waiting semantics. Compile and test the actual
  SDK bridge before any framework switch.
- Retain SIMD skinning on SSE2 after bitwise differential checks, 28 native tests
  and a clean bounded checkpoint. Preserve scalar fallback/reference; do not use
  FMA/reassociation. The variable offline timing supports the local optimization,
  not a claim of game-FPS gain. No further quiet pair for this small helper yet.
- SDK source compilation/data completeness is not renderer readiness: address
  recorded vertex arrays/control flow/fixups with offline replay before booting.
- Keep the new command walker offline until delivery, state and resources are
  validated. Execute the original fixup via supported isolated SDK generation;
  never guess its jump result when a snapshot lacks its low-memory record.
- Balanced synchronous I/O leases remain confined to experimental texture tracking.
  Preserve permanent pending/protection exclusions. The second zero-reuse result
  closes this performance approach; continue graphics adapter work offline.
- Extend the SDK assembler with a separate wide-index entry point, retaining the
  existing API and owning queued geometry bytes. Validate the real D3D12 backend
  on synthetic input before attempting a full game migration.
- The SDK backend now executes real GPU fixtures. Keep Draw32 direct-only until
  threaded ownership/completion are covered. Require exact per-draw texture and
  palette snapshots for Punisher: the retained sampled/frame policy fails the
  queued-mutation negative control. Do not trade known missed writes for speed.
- Reject a performance-motivated SDK switch on the current offline workload:
  two orders produce identical pixels and a slower SDK path with exact checks.
  Keep the working renderer and test its excessive vertex-buffer discard cost.
- Keep the validated upload ring opt-in and disabled: eliminating almost every
  whole-buffer discard does not improve the shared synthetic workload. Close the
  experiment after this result, with no additional game run or reverse pair.
- Do not connect the offline event queue to guest semaphore publication: its
  apparent first-order benefit disappears in reverse order. Preserve the bounded
  real-query fixture, with the existing synchronous live behavior unchanged.
- Leave exact owned constant-upload caching disabled: removing 4466 of 4494 maps
  does not improve the tested workload in either order. Next evaluate compact
  resident attribute transport, supported by the four captured program masks.
- Retain packed input transport as opt-in after offline gains and a clean bounded
  checkpoint. Diagnostic 16.34 fps is not a game gain; do not repeat upload timing
  boots. Investigate actual host-access lifetime before revisiting texture checks.
- Revisit texture coverage only for the newly identified synchronous protection
  call lifetime. Keep the existing default and preserve foreign protections and
  pending I/O. Its clean diagnostic recovers coverage and justifies one quiet pair.
- Retain protection leases behind experimental gating after a clean quiet pair
  confirms +22.43% (21.23 fps). Stop texture comparison micro-optimization now that
  measured traffic is down 98.89%; inspect remaining geometry/submission costs.
- 2026-11-29: Reopened the upload ring in the game itself (the 2026-11-18 closure used only a synthetic workload). A submit-thread capture showed the driver blocked in DISCARD maps; the four-mission AB/BA passed, so PUNISHER_VERTEX_UPLOAD_RING is now a default (docs/UPLOAD_RING.md).
- 2026-11-29: Track swizzled render targets without the render worker (PUNISHER_TRACK_SWIZZLED, default). It was tied to the worker only because the worker needed it; alone it removes the per-present readback of render-to-texture targets and passed a four-mission AB/BA (-9.7%).

2026-11-29: Guest vsync switch off is the launcher default again (with the runpb-return guard), after the user played the 2026-11-27 freeze route without a freeze (about 98,000 frames, no faults). --guest-vsync rolls back. See docs/GUEST_VSYNC.md.

2026-11-29: Specialised combiner pixel shaders are the default (PUNISHER_PS_SPEC, docs/PS_SPEC.md). The first pre-declared AB/BA failed its median gate, which suits CPU-side changes; a second gate, declared before its runs for a change that only removes GPU pixel work (clear gain where GPU-bound, no regression elsewhere), passed on fresh runs. The failure is recorded, not overwritten. Exactness rests on the bit-level self-test over every state seen in all 16 missions.
