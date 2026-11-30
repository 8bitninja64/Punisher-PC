# Uncensor restoration 1: full-colour environmental kills — 2026-11-26

Status: **implemented, switch verified at runtime, visual effect NOT yet verified in a kill scene.** Not default-enabled in the normal executable. The isolated play candidate enables it by default with a `--retail-bw` rollback.

## Static evidence (retail XBE 890b2343…, read-only)

| Item | Guest VA | Finding |
|---|---|---|
| Flag byte | `0x0038E3C8` (.data, file offset `0x38BD48`) | Initial value `01` |
| Console command name | `0x0037A948` | `"Env_kill_black_and_white"`, help `"Toggles Env_kill_black_and_white"` at `0x0037A964` |
| Command registration | `0x0028EC30` | Registers the name/help and stores handler `0x0011F840` at `[0x00C81BBC]` |
| Handler | `0x0011F840` | Only direct writers: `mov byte [0x38E3C8],1` (`0x11F861`), `,0` (`0x11F86E`), `xor ...,1` (`0x11F87C`); prints state |
| Readers | `0x2B0B5`, `0x2C44D`, `0x123EA2`, `0x126E33`, `0x126F55`, `0x127FF2`, `0x1280E7`, `0x1281E1`, `0x12C345` | Each `mov al,[0x38E3C8]` / `test al,al`; zero skips the gated branch |

A scan of `.text` for the absolute address found no other writer. Indirect writes cannot be excluded statically, so the runtime check samples the byte while the game runs. The reader semantics are not fully named. Several readers also check other gates (`[0x460CD4]==0`, `[0x40506C]!=0`, player `+0x1F3`, damage flags `0x400`/`0x8000`), which fits an env-kill presentation path. The `bw_morph` effect (`effects.tbl`) has no direct code reference.

The setting is the game's own switch: the restoration writes the value the game's debug command would set. No instructions are skipped or rewritten.

## Implementation

- `src/patches/uncensored/env_kill_color.{c,h}`: `PUNISHER_ENV_KILL_COLOR=1` writes `0` once, after the XBE is mapped and before the entry point runs. It writes only if the byte holds the retail value `1`. Unset or `0` leaves the retail byte alone. Any other value, a mismatched byte or an unmapped address logs a refusal and exits with code 91. Messages go to stderr: the host's stdout and stderr share one log file, and buffered stdout interleaved and garbled the first attempt's log.
- `scripts/prepare_native_probe.py` inserts the call at a checked anchor in the generated host. The existing XBE SHA-256 gate is what keeps the fixed VA valid.
- `tools/uncensor_candidate/build_native.py` builds the playable 78e46e4a source set (archived `.candidate` sources) plus the hook. It backs up and restores the normal 9070 executable/PDB/receipt and the substituted root sources, then stages the controller package and a launcher.
- `tools/uncensor_candidate/runtime_check.py` runs three modes on a cloned checkpoint fixture with a scale-1 window. It reads the guest byte from the live process with ReadProcessMemory every 10 s.

## Verification

| Test | Result |
|---|---|
| `test_env_kill_color` (CTest `env_kill_color`, /W4 /WX standalone too) | Pass: mode parsing, retail no-write, exact single-byte write, refusal of second/foreign values, unmapped and bad mode |
| Candidate 01 (`62b535c3…`) runtime check | Colour mode passed. Retail-mode gates FAILED only because the log lines were garbled by stream interleaving, so no byte samples were taken. Kept as a record and superseded |
| Candidate 02 (`80a13af4…`) runtime check, 45 s per mode | **7/7 gates pass**: colour logs applied and the byte stays 0 in all 5 samples (0.5–40.6 s); retail logs retail and the byte stays 1 in all samples; `yes` exits 91; no CRASH/UNRESOLVED/UNIMPL lines; checkpoint fixture unchanged |
| Normal executable after builds | `9070dff1…` restored; root sources restored to their recorded hashes; five protected unfinished files unchanged. CMakeLists.txt differs only by the added source/test lines |

Evidence: `private/test_evidence/uncensor_env_kill_color_02/` (`manifest.json`, `build.log`, `restored.json`, `runtime/report.json`, per-mode logs).

**Not verified:** that an environmental kill or special interrogation actually renders in colour. That needs a kill scene in play (window/rail kills in the Crackhouse). Until it is seen in both modes, this is not a verified restoration and the normal build's default stays retail.

## Play

```powershell
& python private/test_evidence/uncensor_env_kill_color_02/play_candidate.py
```

It uses the same `private/play/raw_candidate_1097/saves` profile and settings as the 78e46e4a launcher, plus `PUNISHER_ENV_KILL_COLOR=1`. Pass `--retail-bw` for the retail filter.

## Restoration 2: gore-patch blood on environmental kills (now implemented, see UNCENSOR_GORE_TABLES.md)

The user-supplied `the_punisher_gore_patch.zip` (v3.7, US/UK) was extracted privately to `private/analysis/gore_patch_3.7/`. The US `pun.exe` and No B&W launcher are byte-identical to the existing PC installation, so the installed PC copy already carries the patch executable. The patch `tables.vpp` differs from the installed PC archive **only in `env_kills.tbl`**. The installed `.tbx` (XML) is unchanged. Delta: 136 diff lines, mostly whitespace. Semantic changes:

- six rail kills (an earlier count said seven): remove `"no_blood"` from `+DamageFlags`, add `+EffectPos: "head"` and `+EffectDeath: "blood_area2"`;
- casket: `+EffectPos`/`+Acceleration` split onto separate lines (a parse fix);
- piano: `+EffectDamage` `"env_kill_cskt_hit"` → `"blood_hit_0"` plus `+EffectPos: "head"`;
- fork: first `camera1` trigger frame 0 → 1.

The Xbox XBE names `env_kills.tbl` (plus a `Reparse_env_kills` console command), so the text table is the consumed form. The Xbox table differs from the PC one in other ways, so apply this semantic delta only, not the PC file. The runtime path layer (`kernel_path.c`) has no overlay. Next: a reviewed framework patch adding an opt-in read-only overlay directory, plus a VPP repacker that round-trips the retail archive byte-for-byte before writing a patched copy under `private/`.
