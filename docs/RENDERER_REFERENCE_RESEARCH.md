# Comparative renderer research â€” 2026-11-17

Research baseline: Punisher checkpoint `a712c28`. This is source inspection, not a build or gameplay acceptance test of these projects. No third-party implementation was copied and no runtime/dependency pin was changed.

## Pinned sources and useful techniques

| Project | Inspected revision | Runtime lineage / pin | Most relevant finding |
| --- | --- | --- | --- |
| [OpenShao](https://github.com/OAleex/OpenShao/tree/bc43d6e28121c9f6b67e3cc00dfe747364f3a569) | bc43d6e28121c9f6b67e3cc00dfe747364f3a569 | XboxXBERecomp f7b13fdbf9560a3b3928aea24e37c789b24408f0 | Versioned persistent shader/PSO storage; explicit depth adaptation; completed-present metrics |
| [DarkwatchDarkerEdition](https://github.com/linkssy2/DarkwatchDarkerEdition/tree/a4c5044c56a276dcc1c0ef35bc9edce2e867bcb5) | a4c5044c56a276dcc1c0ef35bc9edce2e867bcb5 | Xbox-XBERecomp 40e9c35451305f09ca9d86f677e4b9c2c37ff26b plus maintained patch | Detailed fence/upload timings; resource lifetime and replacement revision handling |
| [DefJamFFNY-recomp](https://github.com/vyanhursky/DefJamFFNY-recomp/tree/a5479de7c62c4cf2801a006b56a3b30398475b37) | a5479de7c62c4cf2801a006b56a3b30398475b37 | xboxrecomp submodule 8e61aec4f2506aa5faf20f78154d26bf7a0a1fc5 | Closest lineage; shared hardware-free texture signature fixture; seeded behavioral regression with explicit nondeterminism limits |

Pins come from OpenShao UPSTREAM.md, Darkwatch config/xbexbe-toolchain.json, and DefJam's Git tree submodule entry. Our xboxrecomp pin remains 343b6d8901723b37ce568b2418c5df4e1fe1d223; shader SDK remains cc9edda3a821a4204dc28783f429b88a27ade4f9.

### OpenShao

[prepare_graphics_cache.py](https://github.com/OAleex/OpenShao/blob/bc43d6e28121c9f6b67e3cc00dfe747364f3a569/tools/prepare_graphics_cache.py) derives a storage version from adapted backend and cache implementation bytes. [d3d12_cache.cpp](https://github.com/OAleex/OpenShao/blob/bc43d6e28121c9f6b67e3cc00dfe747364f3a569/src/d3d12_cache.cpp) adds adapter/driver identity for pipelines, root-signature identity to pipeline keys, and retries without a cached PSO when the driver rejects it. Persistence failure leaves rendering available. Transfer the design principles to a future D3D11 shader cache, not D3D12 PSO code. This addresses compilation/startup stutter, not demonstrated steady-state texture bandwidth.

[prepare_depth_compat.py](https://github.com/OAleex/OpenShao/blob/bc43d6e28121c9f6b67e3cc00dfe747364f3a569/tools/prepare_depth_compat.py) changes depth direction, comparison, shadow comparison and bias together. This reinforces testing the complete depth convention. It is not evidence that Punisher should reverse its existing convention. [prepare_perf_present.py](https://github.com/OAleex/OpenShao/blob/bc43d6e28121c9f6b67e3cc00dfe747364f3a569/tools/prepare_perf_present.py) measures frame intervals and completed Present costs, including slow-frame counts.

The [pinned SDK renderer](https://github.com/TGP482/XboxXBERecomp/blob/f7b13fdbf9560a3b3928aea24e37c789b24408f0/runtime/gpu/d3d12.cpp) hashes every byte up to 64 KiB, then only 64 evenly spaced 64-byte samples for larger surfaces. Its texture checks are gated once per present unless descriptor/palette changes. It explicitly acknowledges missed small writes and performs full row comparisons for CPU-owned targets after synchronization. This is not complete per-write texture invalidation.

The [render thread](https://github.com/TGP482/XboxXBERecomp/blob/f7b13fdbf9560a3b3928aea24e37c789b24408f0/runtime/gpu/render_thread.cpp) tracks GPU-written surface addresses and skips readbacks when no newer GPU data exists. It snapshots mutable resource headers into a ring: queued work must not reread a header after guest code changes it. These are directly relevant ownership principles, but depend on observing all CPU access and resource reuse.

[UPSTREAM.md](https://github.com/OAleex/OpenShao/blob/bc43d6e28121c9f6b67e3cc00dfe747364f3a569/UPSTREAM.md) identifies project source as GPL-2.0-or-later and SDK as MIT; it describes GPL-3-or-later combined builds with glslang. Keep project-specific code distinct from permissively licensed SDK code. No OpenShao code imported.

### Darkwatch

[The maintained SDK patch](https://github.com/linkssy2/DarkwatchDarkerEdition/blob/a4c5044c56a276dcc1c0ef35bc9edce2e867bcb5/patches/xbexbe.patch) separates fence-wait, texture-replacement/create and target-upload timings. It retains resources through readback/fence completion and explicitly distinguishes guest GPU timestamps from host fence IDs. Its texture cache adds an extension revision so optional texture settings can change without unnecessarily rebuilding unchanged replacements. The underlying check remains a once-per-frame sampled signature plus dirty epoch/palette hash; that is not a drop-in correctness guarantee for direct guest stores.

[gameplay_textures.h](https://github.com/linkssy2/DarkwatchDarkerEdition/blob/a4c5044c56a276dcc1c0ef35bc9edce2e867bcb5/xbexbe/src/common/gameplay_textures.h) indexes replacement metadata by shape/format/levels, hashes original content only for candidates, and loads/checks replacement pixels lazily. This concerns optional asset replacement, not detecting every write to live textures. Defer HD/mod infrastructure until the original game is playable.

[BUILDING.md](https://github.com/linkssy2/DarkwatchDarkerEdition/blob/a4c5044c56a276dcc1c0ef35bc9edce2e867bcb5/docs/BUILDING.md) distinguishes synthetic source checks from campaign acceptance and states clean-machine rebuild/packaging limits. Linux is an experimental Proton wrapper around the Windows runtime, not evidence of native Linux rendering. Root COPYRIGHT and licenses/README.md preserve third-party notices but do not establish a blanket project-code reuse license; do not assume SDK MIT licenses all project changes.

### DefJam

The [pinned SDK ready_texture_sig.h](https://github.com/sp00nznet/xboxrecomp/blob/8e61aec4f2506aa5faf20f78154d26bf7a0a1fc5/src/nv2a/ready_texture_sig.h) uses four independent hash lanes for complete small-texture coverage. Above 64 KiB it samples one 32-bit word every 61 words, plus the final word/tail. [nv2a_pgraph_d3d11.c](https://github.com/sp00nznet/xboxrecomp/blob/8e61aec4f2506aa5faf20f78154d26bf7a0a1fc5/src/nv2a/nv2a_pgraph_d3d11.c) describes throttled rechecking and the known sparse-sampling tradeoff. It also uploads guest mip chains. Our current exact memcmp already avoids serial hash dependency, so substituting this hash is not an established speedup and sampling would weaken coverage.

A concrete adversarial fixture for both SDK strategies is a 256-KiB texture with a single changed byte at offset 100: neither large-surface sampling pattern reads that byte. This follows from the inspected offsets; it is not a measured runtime test. Same-frame mutation, palette edits and allocation reuse need independent cases too.

[09-testing-harness.md](https://github.com/vyanhursky/DefJamFFNY-recomp/blob/a5479de7c62c4cf2801a006b56a3b30398475b37/docs/09-testing-harness.md) records fixture hashes, settings, input schedules, machine identity and separate visual approvals. Seeded fights still have frame-timing-dependent crowd nondeterminism. [fighter-replay-check.py](https://github.com/vyanhursky/DefJamFFNY-recomp/blob/a5479de7c62c4cf2801a006b56a3b30398475b37/scripts/fighter-replay-check.py) hashes behavioral state streams; it is not graphics command replay. Do not infer full draw replay from its name. scripts/regression_profile.py prepares verified optional mod-pack configurations; it is not a GPU profiler.

Project LICENSE grants MIT for repository code and separately notes SDK/component licenses. README performance/playability claims were not independently tested here. This project is the nearest implementation reference, but its own SDK version and title-specific fixes cannot be adopted wholesale without our patch-stack/ABI checks.

## Ordered implementation plan

1. **Measure ownership and validation cost precisely.** Add per-stage timing/counters for texture comparison, decode/upload, target validation, flush and readback waits; record resource identity/generation and synchronization reason. Existing byte counters alone do not prove that the 43.34 GB checked over 180 frames dominates CPU time. Keep profiling overhead separate from acceptance timing.
2. **Build offline textured-draw/mutation fixtures before reducing validation.** Extend existing synthetic resident tests with the unsampled-byte case above, two edits within one frame, palettes, address reuse, overlapping texture/target views, and mixed CPU/GPU equal-depth cases. Then capture a bounded draw sequence with owned state, indices, constants and resource versions. Vertex-only replay remains insufficient.
3. **Prove write coverage, then optimize.** Audit generated guest stores, host writes, resource locks and alias mappings. Evaluate page write tracking or explicit generation tracking only after proving it covers those writers. Preserve full comparison for untracked/ambiguous ranges. A once-per-frame cache or sampled hash must not silently become the correctness path.
4. **Reduce readback at proven CPU-read boundaries.** Track GPU-written generations and resource ownership; retain GPU resources until fences complete. Preserve current synchronization until lock/direct-load/alias behavior is understood. Do not reinterpret guest fences as host fence values.
5. **Add persistent shader caching if compile timing warrants it.** Key by source/compiler/options/schema and validate blobs; invalidate safely and fall back on compilation. Keep warm steady-state timing separate from cold-start results.
6. **One bounded paired benchmark per candidate after offline gates pass.** Same executable/reference switch, same adapter, immutable save fixture, visual review and strict faults. Require improvement beyond run variation and no fidelity regression. Resume unpaused integration only after useful performance/fidelity gates, not repeated manual combat.

No full framework migration is proposed. Existing device-binding, ABI and pushbuffer gaps are not resolved by these repositories. Current opt-in resident result remains ~15.01 fps in the paused checkpoint; playable performance, full draw equivalence and mission completion remain open.

## Toolchain/workflow follow-up — 2026-11-17 (after ad2d92e)

The user requested another direct comparison with successful ports and adoption
of their tools/process. Re-read current primary project build and diagnostic guides,
not just gameplay claims. Their declared support has limits: Tenchu Z explicitly
calls itself alpha with only the hub/early missions tested; Darkwatch's Linux path
is experimental Proton, not a validated native Linux renderer.

| Reference | Documented tools/software | Applicable practice |
| --- | --- | --- |
| OpenShao | XboxXBERecomp f7b13fdbf9560a3b3928aea24e37c789b24408f0; LLVM 21.1.8/Clang/LLD, CMake/Ninja, Python; D3D12/Vulkan, SDL/ImGui; Ghidra | Pinned SDK adaptations, optimized release, Ghidra XBE analysis, selected-draw captures of resources/constants/state |
| Darkwatch | XboxXBERecomp plus maintained patch; VS2022 Clang tools, CMake/Ninja, Python 3.12; D3D12 Windows runtime | Separate Release build, maintained hooks/config rather than generated-code edits, bounded fatal diagnostics and precise acceptance limits |
| Def Jam FFNY | xboxrecomp family; Python/pyxbe/Capstone; MSVC, CMake/Ninja; D3D11 Windows and Vulkan elsewhere | Optimized RelWithDebInfo with symbols, executable/source fingerprints, symbolized thread sampling and targeted scenario gates |
| Tenchu Z | ReXGlue for Xbox 360; D3D12/Vulkan | Reuse established platform runtime and game-specific integration; its PowerPC/XEX code generator cannot replace an original Xbox x86/XBE lifter |

Primary guides checked:
- https://github.com/OAleex/OpenShao/blob/main/UPSTREAM.md
- https://github.com/OAleex/OpenShao/blob/main/docs/BUILDING.md
- https://github.com/OAleex/OpenShao/blob/main/docs/GRAPHICS_DIAGNOSTICS.md
- https://github.com/linkssy2/DarkwatchDarkerEdition/blob/main/docs/BUILDING.md
- https://github.com/linkssy2/DarkwatchDarkerEdition/blob/main/docs/CODE_MAP.md
- https://github.com/vyanhursky/DefJamFFNY-recomp/blob/main/docs/build-and-play.md
- https://github.com/vyanhursky/DefJamFFNY-recomp/blob/main/CMakeLists.txt
- https://github.com/vyanhursky/DefJamFFNY-recomp/blob/main/docs/09-testing-harness.md
- https://github.com/Llamapixels/TenchuZRecomp/blob/main/README.md

### Applied immediately

1. Found an overlooked build mismatch: our punisher_probe target forced /Od for
   generated gameplay and host glue even in RelWithDebInfo. The renderer/runtime
   libraries were optimized, but gameplay was not. Added PUNISHER_OPTIMIZE_GUEST,
   default ON for optimized non-Debug /O2 /Ob2 builds; OFF retains the old reference.
   Preserved the exact old executable plus hash privately before rebuilding all
   114 generated source files. Build succeeded. Benchmark accepts --executable
   to compare preserved artifacts without overwriting the reference.
2. Used installed Ghidra 12.1.4 under the user's _Tools folder, first on a private
   flat image and then through the pinned SDK's documented tools/symbols/xbe2pe.py
   converter. The latter exports 12,734 symbolized entries. Headless Ghidra produced
   all 20 requested ABI reports. scripts/analyze_sdk_abi.py and the generic
   tools/ghidra/ExportAbiEvidence.java make the workflow repeatable; game bytes,
   decompiler output and databases stay under ignored private/.
3. Cross-checked seven argument mappings against callee instructions and observed
   direct callers; record metadata only in config/xbe_sdk_abi_review.json. This is
   static evidence, not an executed XboxXBERecomp port. Direct3D_CreateDevice has
   only three surviving inputs although the public API has six: an adapter/schema
   change is required, not invented register assignments. Thirteen placeholder
   mappings and missing D3D data bindings still prevent a justified wholesale swap.

### Revised priorities

Measure the optimized native build first. Preserve the functioning runtime and
benchmark while completing evidence-backed ABI recovery for the API-level renderer
alternative. Prefer the mature SDK's APIs/hooks where integration is proven; do not
replace the working runtime merely because another title's framework name differs.
Continue bounded captures and offline regressions, and add simulation-state gates
before claiming playable/mission-complete behavior. No new launcher/mod features
are needed to reach the immediate performance goal. The failed texture-watch trial
stays experimental and is not the default performance path.

### Measured outcome

The quiet preserved-/Od versus /O2 /Ob2 pair completed 180 intervals each without
strict faults or save changes. Reviewed fresh captures show the same paused
checkpoint/menu/HUD with small pose differences. Throughput 16.27689 -> 16.33830
fps (+0.38%) is effectively unchanged; game-thread CPU 6125 -> 4203.125 ms drops
31.38%. Keep optimized compilation for CPU headroom; continue renderer integration
work rather than claiming this solved playable performance. Pair evidence lives
in private/test_evidence/optimized_build_{reference,candidate}_01 and the separate
optimized_build_pair_review.json. No manual playthrough was used.
