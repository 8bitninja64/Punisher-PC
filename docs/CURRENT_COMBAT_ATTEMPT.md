# Bounded combat/effect attempt and death/reload observation

Native 13515c00cbe9b8f55d8e84c1ba197108b5e271f363d095b6467b72250d5f2b56,
300-second limit, isolated fixture, existing compact/protection/audio settings.
No native or framework behavior was changed. RenderDoc 1.47 DLL was enabled;
its hash is in the manifest. This run is diagnostic, never quiet performance.

The intended combat/effect gate did **not pass**. No scored kill or Slaughter
activation was verified. Y produced no observed effect at checkpoint entry;
this does not establish a rendering fault or sufficient Slaughter charge.
Movement/firing reached a visible enemy/health indicator through the damaged wall,
but navigation and aiming did not produce a confirmed kill before Frank died.
Do not repeat this route without a new actionable question.

A useful partial observation is retained: scene00081 shows Game Over / You are
dead. A selected Restart Section; scene00096 shows the recovered checkpoint room,
score 2276 and ammo 8. These establish one death-screen/reload return on the
current build, not long-term post-death stability or a fix for the historical TLS
fault. The later fade was normal death presentation, not demonstrated corruption.

## RenderDoc attempt failed its deadline

RenderDoc initialized successfully and reported started=1, but no complete marker
or .rdc file was produced. The trigger arrived 299.567 seconds after the manifest;
the runtime's unchanged 300-second watchdog exited 3. Whole process duration was
301.344 seconds. The nearby finish trigger also failed to reach the controlled
30-flip exit. The late capture is an orchestration failure, not proof of a renderer
hang. Do not use this run as a RenderDoc capture or silently extend its deadline.

The normal-menu reload in CURRENT_RELOAD_GATE.md remains a separate successful
run. This run's report correctly has controlled_exit=false, and the wrapper exits
nonzero. The exact failed executable, PDB and build receipt are retained under
combat_effect_current_01/failed_build, with matching launch/receipt hashes.

## Reproduction and workflow changes

```
python scripts/checkpoint_session.py --name combat_effect_current_01 --reference-manifest private/test_evidence/quiet_current_gate_01/manifest.json --seconds 300 --renderdoc D:/Game_Projects/Recomps/_Tools/RenderDoc_1.47_64/RenderDoc_1.47_64/renderdoc.dll
```

The session helper now supports optional RenderDoc capture, reports capture hashes,
rejects a requested but incomplete capture, and preserves failed binaries/symbols.
The executed helper is archived separately from those final reporting refinements.
Syntax check passes; no second game run validates the refinements. Functional
review remains explicit/manual, separate from process/capture completion.

Next inspect simulation clock/cadence against existing original-runtime contracts
before more manual combat acceptance: passing idle frame time does not prove
normal simulation speed. Retain the existing xemu/Ghidra references and avoid
another long route just to seek the rare crash or a successful kill.

Evidence: private/test_evidence/combat_effect_current_01, including input.txt,
run.log, manifest/report, hashed functional_review.json and failed build.
All six unfinished files match. Project size 97.0276 decimal GB. Completed reload
partition scaffolds were fully archived/reconstruction-hash checked before retirement;
recovery: private/analysis/storage_combat_gate_20261118. Ordinary saves, original
assets and active play profile were untouched.
