# Engine throughput priority — 2026-11-18

2026-11-19: Revised programmable batching native69864f21: forward control30.525625->candidate30.208440ms mean,p9536.542915->36.400060; reverse control32.246909->candidate30.289583,p9539.493565->37.156145. Both-order gatePASS; graphicsCPU saves0.46875/1.97917ms per frame separately, overlapping frame wall. Real gains are much smaller and more variable than synthetic59-65%. Admission counters cumulative only. No60FPS/sustained claim. Next production qualification, not more unchanged trial repetitions.

2026-11-19: Actual-renderer batching fixture now validates full per-draw resource checks and owned indexed constants. Exact equal-record reuse prevents extra flushes on draws the original renderer already coalesced. Initialb71 smoke is correctness-only and overlaps fixture activity; its41.112ms mean is not comparable performance evidence. Rebuild revised source and verify periodic admission counters, then run quiet same-exe AB/BA with no concurrent tests/builds. Production8a66 unchanged.

2026-11-19: New offline indexed-programmable-state candidate batches across constant changes using owned records and per-vertex tags.4-state total-wall reductions59.55/64.07/64.48/65.12% on historical477-draw stream-output workload, including decode/copy/upload/completion.122GPUdraws versus477. These large synthetic savings omit actual renderer pixel/resource/fence boundaries and existing native coalescing; do not extrapolate FPS. RenderDoc confirms only three selected adjacent constant-only pipeline transitions, not a whole-frame opportunity count. Next implement actual renderer boundary fixture before any native timing.

2026-11-19: Immutable GPU decoded-input reuse with actual generation/read-lease validation failed complete-cost gate: warm per477draw sequence27.47645->31.68070ms,30.58210->26.66200,29.90450->27.71780,31.512625->25.52915; all cold orders regress27.68-39.10%. Warm1816hits/92misses per1908draws sharply reduces vertex uploads but does not prove repeatable gain. Includes lookup/lease/allocation/submission/completion; no pixel pipeline/native barriers/coalescing and no FPS claim. No integration. Next assess programmable constant-indexed batching applicability, reusing the accepted fixed-state ownership approach only if actual boundaries permit it.

2026-11-19 cumulative audit: preserved b73 versus current8a66, one matched quiet600-frame pair: mean36.3296->30.2239ms (16.81% lower), p9544.0314->34.5221ms (21.60% lower). Both clean/fixture unchanged/scenes reviewed; same compiler settings. Directional net benefit, not repeated or sustained60FPS evidence. Current120-frame dual-thread/PFB/GPU capture: graphicsCPU3609.375ms over3857.3641ms wall (93.57%); gameCPU2515.625ms overlaps.465 graphics stacks: programmable121, fixed106, command88, completion71, other50, presentation22, ordinary5, clipping2. GPU296 draws total2.935328ms within22.500352ms envelope; other commands/gaps excluded from draw sum.5440 PFB pairs1556.9997ms nested upper-bound wall:1093.6692 command/other,149.1221 Map,134.314 End/Flush,176.2387 poll,0 flip-held,3.6557 yield/reschedule. No pacing fix justified. Evidence cumulative_engine_01 and fixed_epoch_profile_01; no production changes. Next isolated GPU-owned decoded-input reuse feasibility to remove decode/copy/upload together; prior failed CPU-cache/raw-atlas candidates stay closed, exact coherence/completion and complete-cost gates required.

2026-11-19 current8a66bf5a: fixed index initialization replaced by per-draw generations only for receipt-qualified GPU fixed path. Matched f260 quiet pairs save1.7631/2.2342ms mean wall; graphics-thread CPU saves1.7448/1.6927ms per frame separately (not additive). Full production regressions and900-frame active input smoke pass; active28.944FPS is not a matched gain. The b1 profile below precedes this change; its21 fixed-table-fill samples no longer describe current work. Remaining preparation/ownership/completion leads need evidence, not summed historical timing. First verify cumulative gain against preserved b73 in current matched conditions before another candidate.

2026-11-19 current profile b1dc2253: one120-frame dual-thread/PFB/GPU capture complete, clean/fixture unchanged, live scene00003 reviewed. Frame wall3901.552ms; graphicsCPU3625ms (92.91%), gameCPU2437.5ms. These overlap and are not additive. GPU one294-draw frame:2.911136ms draw intervals within33.714176ms envelope; gaps include submission/other commands.469 stacks per thread; disjoint graphics paths fixed preparation128, programmable110, completion85, command61, outside59, presentation18, ordinary7, fixed fallback1. Game180 direct PFB-spin and171 original-driver event-wait stacks (distinct categories).5513 exact PFB pairs total1541.4921ms upper-bound wall, nested in frame wall:1087.5999ms command/other,138.8 Map,133.2452 End/Flush,178.8373 poll,0 flip-held,3.0097 yield/reschedule. No avoidable pacing delay proved.21 fixed-producer stacks in CRT fill loop; native disassembly confirms16KiB cache_slot memset. Next fixed-only generation-bookkeeping fixture on newly admitted tiny strips, preserving all input/state/ownership/completion checks. Prior programmable index-epoch failure remains closed. Evidence indexed_fixed_profile_01/{review,path_partition,pfb_summary,dual_summary,fixed_clear_sites}.json.

2026-11-19 current executable b1dc2253 integrates renderer-owned indexed fixed states and shared validated state through patch55. Prior same-exe a4bc3e41 quiet AB/BA remains repeated gain evidence (7.08/7.84% mean). Current b1dc active candidate/control screen:35.9132/38.1848ms mean,46.6662/47.2291ms p95, both900 frames/live/clean. Candidate graphics CPU30031.25ms across32321.846ms frame wall; CPU reference32375ms across34366.330ms. These CPU totals overlap game/GPU work and are not additive. Current active throughput27.845FPS is not60FPS. Need one bounded current dual-thread/GPU/PFB capture: old b73 attribution below cannot establish the remaining costs after both accepted changes.

New indexed fixed-state candidatea4bc3e41 has repeatable quiet native benefit:7.08/7.84% mean and7.05/9.90%p95 improvement over same-exe CPU fixed control. Renderer owns up to60 states per GPU batch and retains normal alias/texture/completion checks. This replaces the failed simple same-state append approach; full production qualification is next,60FPS remains open.

Current result: fixed shared-state/renderer-append GPU candidate is rejected after measured16.57% mean and11.16%p95 native regression. RenderDoc reveals many small fixed GPU draws and genuinely changing normal matrices. The next architectural experiment is immutable state-indexed GPU batching across matrix changes while retaining pixel/resource boundaries. Historical fixture gain is not game benefit. Productiona4 remains unchanged; see fixed_append_native_04/comparison_summary.json.

Fixed-group follow-up: external collector is not applicable (all historical source groups textured). The renderer-owned append variant retains full texture/target validation, passes actual alias/native-I/O checks, and saves13-24% only in the synthetic fixture. Next isolated native qualification; no default change or FPS claim. See owned_fixed_boundaries_01/report.json.

Latest state: production a4f46363 retains accepted register spans. Decoded-input caching failed reverse native timing and is closed. Owned fixed-strip grouping plus shared fixed-state preparation passes a synthetic untextured full-cost fixture, but requires ordering/completion/fallback boundary tests before native use. See tools/owned_fixed_groups/README.md. Historical profiles below are not current-executable timing.

Per user direction, stop encounter-by-encounter automation as the development
objective. Focus on engine speed; use gameplay only for bounded regression checks.

Historical profile executable b73a7619c050865eccc68c2d95484a418ce634e20548b01b1a6ae5ecec8a325e:
`engine_profile_current_01` completed120 intervals/3474.1655ms, controlled exit0,
fixture unchanged/no logged faults. Both417-sample CPU traces and5378 exact PFB
pairs are complete. Scene00003 reviewed as Crackhouse2276/ammo008. GPU timestamps
cover one298-draw frame. All sources below belong to this executable; older PFB,
upload and quiet reports remain historical and are not speedup comparisons.

Command: benchmark_checkpoint.py --name engine_profile_current_01 --frames 120
--max-measure-ms 10000 --sample-both --pfb-latency --gpu-timestamps --unpaused
--compact-inputs --protection-leases --gp-jit [existing gp_jit_dll_01 DLL]
--hrtf-reference.

| Evidence | Result | Implication |
| --- | --- | --- |
| Graphics CPU / window wall | 3078.125 /3474.1655ms,88.6% one core | Host graphics execution is still a leading constraint |
| Game wait/PFB samples | 330/417,79.1% | Do not optimize guest gameplay based on polling stacks |
| GPU draw intervals | 2.657664ms | Shader execution is not the leading measured cost |
| GPU envelope | 22.943744ms |20.28608ms gaps include other commands/submission/scheduling, not classified idle |
| CPU Draw API wall | .0257ms | Excludes preparation, uploads and query issue |
| First graphics application sites | upload47,sync43,fetch_attr41,method30,program preparation26,lighting23,skinning15 | Sample counts include waits; not additive CPU milliseconds |
| Paired PFB wall |1256.329ms | Nested in frame wall; not extra cost |
| Exclusive PFB phases |808.938 command/other,151.545 Map,103.086 End/Flush,180.399 poll,12.362 yield ms | Broad host preparation dominates request latency; flip-held0 |

Pending-query overlap164.130ms is nested inside polling. CPU threads overlap each
other and GPU execution. Diagnostic mean28.9514ms/p9532.5472ms is NOT quiet performance
acceptance or an FPS gain. Sampler suspension13.534/15.436ms is separately retained.

Do not reopen rejected raw per-draw fetching, owned grouping, upload rings or the
non-reproducing mixed-upload fixture without a new mechanism. Instead, the new
standalone batch_attribute_probe amortizes float decoder preparation.1,711,617
reference-equivalence checks pass; float paths improve even at3 vertices. See its
README for per-format ratios and limits. Non-float cases can regress. No runtime
patch is promoted from these isolated timings.

Next implementation gate: exercise draw-local preparation in a copied real executor
with its index deduplication, compact interleaved outputs and complete transport
cost. Keep state/guest-memory visibility, fallback, alias and completion semantics.
Only a passing full-cost candidate warrants a native A/B build and quiet timing.
Sustained engine performance remains an acceptance gate; mission-specific controller
work is not the next task. Native95/95 suite is unchanged and was not rerun here.

## Full-executor gate result

The prepared_attribute_01 experiment now completes the gate above and rejects
the candidate. Both correctness corpora pass; the full executor plus owning sink
regresses on most mixed workloads and full-path controls. See
`tools/prepared_attribute_probe/README.md` for exact scope and results. No native
change or FPS gain. Do not carry isolated decoder ratios into performance claims.

Close this decoder-tuning branch. The next architectural question is how much
upstream input/state preparation repeats across adjacent compatible draws and
can be omitted without losing guest-memory visibility. Existing downstream owned
grouping does not answer that question and is already rejected. Reuse retained
command/RenderDoc evidence first; a new capture is justified only if it can
quantify safe reuse and state/mutation boundaries. No benefit is yet established.

## Index-bookkeeping gate

A distinct experiment removed the16KiB table clear per program draw using
generation tags, without caching guest inputs. Tiny executor workloads improved,
but the native same-binary quiet600-interval pair did not:27.6676 ->28.4684ms
mean,32.0127 ->33.5298ms p95. Both runs clean;95/95 candidate CTests passed.
The runtime candidate was reversed and exact b73 executable/PDB/receipt restored.
See tools/index_epoch_probe/README.md and private index_epoch_01/native_pair_review.json.

Resident counters strictly inside both measurement windows average approximately
1056 output triangle indices per callback. This is not a unique-vertex count or
a size distribution, but it rules out treating4-vertex results as representative.
Next throughput work must qualify costs at the actual larger workload sizes and
preserve command/mutation ordering. Do not reopen this bookkeeping branch.
The36.14fps control is short unpaused idle checkpoint evidence, not combat or
campaign acceptance, and not a gain over the preserved original executable.

## Actual resident-input footprint

Retained b73 caller attribution:44 stacks include fetch_attr,29 through resident
program preparation,8 through fixed vertices,5 through lighting,2 other. Of47
upload stacks,40 are at Map(ordinary24,resident14,index2),7 at copy. These are
wall-stack frequencies,not exclusive CPU milliseconds or GPU durations.

A single diagnostic96d66098 build records512 accepted resident callbacks without
disabling that path or rereading guest vertex memory.8,960,804-byte capture owns
5,550,368 decoded input bytes.346,154 guest-attribute observations contain121,721
matching cross-draw repeats(35.16%) and zero observed changed repeats. The dominant
layout is float3 position+float2 UV at stride20 and packed color at stride4.
See tools/input_footprint_probe/README.md for actual size histogram,controls and
limits. RenderDoc post-submission resources cannot establish these guest addresses.

Exact b73 artifacts and runtime source restored. Next use the retained workload
for an architectural input-reuse experiment including ownership/invalidation and
full submission costs. Matching decoded values alone never authorize reuse. No
raw source bytes, intervening-write history or full render state were captured;
this is not a frame replay and cannot predict a game speedup.

## Owned-input CPU prerequisite

The captured dominant mask7 layout covers477 callbacks/115198 vertices.39749
vertex address pairs repeat:1388 adjacent,38361 after380 accepted callbacks.
This supports persistent ownership research rather than treating the35% repeat
headline as adjacent batching opportunity;no frame boundaries were captured.

A bounded owned-version prototype reconstructs consistent split-source bytes,
checks every decoded bit through the actual decoder and retains old versions
on mutation. CPU-only final cold sequence costs1.88046ms reference versus2.30804ms
candidate;thread cycles4.765M versus5.901M. Artificial warm replay is roughly tied
and does not prove future guest stability. See tools/owned_input_probe/README.md.

No runtime change. The next discriminating gate is actual GPU upload/submission/
completion with these ownership costs included;it must offset the measured cold
CPU overhead and preserve outstanding versions. Do not infer an FPS gain from
raw byte-count reduction or select the earlier packed/noisy timings.

## Owned-input GPU gate result

The gate above is now closed without integration. See tools/owned_input_gpu/README.md.
The uninstrumented1MiB control passes outputs/mutation/completion but cold wall
time worsens25.144 ->28.000ms per captured sequence; warm is mixed. Default16MiB
baseline has an input-delivery discrepancy absent under RenderDoc, so it supplies
no accepted timing. Do not infer native defects or benefits from either control.
No more input-store tuning without a new complete-cost mechanism. Next inspect
the remaining graphics-thread command/state preparation against the retained
current-build attribution, selecting a distinct cost before another experiment.

## Lighting gate and measurement gap

Retained stack attribution identifies23 direct lit_color samples,9 at the RGB
loop. Exact-order SIMD RGB passes the expanded full-executor corpus but yields
no consistent speedup; see tools/lighting_simd_probe/README.md. No integration.
The long mission-session harness records only30 terminal intervals; the checkpoint
smoke scenario performs inputs before measurement. Neither is sustained active
engine performance evidence. Next use one bounded input-during-measurement workload
before selecting another local optimization; no hostage-route automation.

## Active engine baseline

The input-during-measurement gap is now partially closed:900 current-build
intervals average33.752fps, with24 acknowledged commands and a fresh endpoint
image. Graphics CPU92.9% of one core; p9535.333ms and11% of frames exceed33.333ms.
See ACTIVE_ENGINE_WORKLOAD.md for scope. One capture burst contributes overhead;
endpoint frames do not prove individual shots or sustained combat. This is an
absolute baseline, not an optimization comparison. Do not repeat it merely to
prove average speed again; prioritize a concrete remaining engine/fidelity defect.
