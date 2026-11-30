# Uncensor restoration 2: gore-patch blood on environmental kills — 2026-11-26

Status: **implemented, overlay verified at runtime, blood NOT yet seen in a kill scene.** Opt-in only. The isolated play candidate enables it by default, with `--retail-tables` as the rollback. The normal executable and the disc files are unchanged.

## Source of the edits

The user supplied `the_punisher_gore_patch.zip` (v3.7), which was extracted privately to `private/analysis/gore_patch_3.7/`. Its only data change is `env_kills.tbl` inside `tables.vpp`. It was written for the PC table, and the Xbox table differs, so the PC file is never copied. Instead, `tools/uncensor_candidate/port_env_kills.py`:

1. recomputes the PC→gore difference per `$Group` on whitespace-normalised lines and refuses to run unless it equals the audited list below;
2. applies each edit to the matching Xbox group, with every anchor required to occur exactly once in that group;
3. keeps the table's byte length by removing the same number of trailing spaces and tabs at line ends outside the edited groups, so the archive layout is unchanged;
4. checks that the result differs from the Xbox table by exactly 13 semantic hunks.

| Group | Gore patch (PC) | Applied to Xbox |
|---|---|---|
| DClub Railing, Zoo Railing, Zoo Railing 2, Harbor Railing, Harbor Railing 2, Harbor Railing 3 (six rail kills; an earlier note said seven) | remove `"no_blood"` from `+DamageFlags`; add `+EffectPos: "head"` and `+EffectDeath: "blood_area2"` | same |
| Mortuary Piano | `+EffectDamage` `env_kill_cskt_hit` → `blood_hit_0`, plus `+EffectPos: "head"` | `blood_hit_1` instead: the Xbox `effects.tbl` has no `blood_hit_0`. Xbox `blood_hit_1` uses the same `blood_large` VFX but also plays "Gun Hit Flesh" |
| Mortuary Casket | split a line joined by a bare CR (`"head"\r+Acceleration`) | not needed: the Xbox table already has separate lines |
| Drugboat Forklift | first `camera1` trigger 0 → 1 | not needed: the Xbox table already has `camera1 1` |

`blood_area2` is defined in the Xbox `effects.tbl`, and `blood_area2.rxe` is in `mini.vpp`. The XBE loads `env_kills.tbl` (string at file offset 0x3771F0). `.tbx` files are named only for personas/voice/foley.

## Archive

`tools/uncensor_candidate/vpp_pack.py` replaces stored members. The retail header sector and directory names carry non-zero filler bytes, so it keeps the header, directory and trailer verbatim and changes only the size words and member placement. Before any write it proves the layout model by an identity repack. That identity repack is byte-exact for `tables.vpp`, `mini.vpp` (compressed), `misc.vpp` and `legals.vpp`. `verify()` then checks that every other member is unchanged. `tests/test_vpp_pack.py` passes 47/47 synthetic checks, covering filler, alignments 64/2048/4096, growth/shrink, compressed neighbours and refusals.

Output: `private/uncensor_assets/gore_env_kills_01/`. `env_kills.tbl` is `dc225f77…`, with a `.json` edit report. `overlay/tables.vpp` is `e6ed4a06…`, 5,996,544 bytes like retail, and differs only inside the `env_kills.tbl` member range.

## ISO-only build

`tools/uncensor_candidate/make_overlay.py --out DIR` needs only the ISO: it reads `data/tables.vpp` from it, applies the recipe and checks the pinned retail/table/archive hashes. The PC table and the gore zip are used only by the optional developer `port_env_kills.py --crosscheck PC_TBL GORE_TBL`, which confirms the recipe still matches the patch.

## Overlay

- Framework patch `zzzz…z-host-path-override.patch` (48 z) adds `g_xbox_host_path_override`, NULL by default. It is called after a drive/device rule translates a path.
- `src/patches/uncensored/asset_overlay.c`: `PUNISHER_ASSET_OVERLAY=<dir>` redirects exactly `\Device\CdRom0\data\tables.vpp` to `<dir>\tables.vpp`.
  - Unset: retail assets.
  - A directory without `tables.vpp`: exits 92 at startup.
  - An overlay whose size differs from the retail archive: exits 92 at the first open.
  - The launcher checks the overlay's SHA-256 before starting.
- CTest `asset_overlay` covers exact path, case folding, other archives, prefix/suffix, cache-partition paths, buffer bound and nulls: 9/9 pass.

## Verification

Candidate `c6c9bbbb…` is the playable 78e46e4a source set plus the colour hook and the overlay. It was built by `tools/uncensor_candidate/build_native.py`, which restored the normal `9070dff1` executable. `tools/uncensor_candidate/runtime_check_overlay.py` ran on cloned fixtures with a scale-1 window: **11/11 gates pass**.

| Mode | Result |
|---|---|
| uncensored (colour + overlay, 60 s) | overlay installed; `tables.vpp` redirected; byte `0x38E3C8` = 0 in 6/6 samples |
| retail (60 s) | "retail assets", no redirect; byte = 1 in 6/6 samples |
| missing overlay file | exit 92, refused |
| wrong-size overlay | exit 92 at first open, refused |
| both runs | 52 `tables.vpp` opens each; no CRASH/UNRESOLVED/UNIMPL lines; fixture unchanged |

The log differences between the two runs are timing lines only. The patched table produced no new messages. The first attempt's runs behaved the same, but its report step crashed on a regex escape; those logs are kept in `runtime_attempt1/`.

**Not verified:** blood in an actual rail kill or the piano kill. The fixture does not reach DClub, Zoo, Harbor or the Mortuary. Whether the retail Xbox code still suppresses blood in some other way is also unknown. The next check is user play of a rail kill in both modes.

## Play

```powershell
& python private/test_evidence/uncensor_gore_tables_01/play_candidate.py
```

`--retail-tables` drops the blood tables; `--retail-bw` restores the black-and-white filter. Saves and settings match the 78e46e4a launcher.
