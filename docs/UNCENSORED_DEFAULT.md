# Uncensored by default — 2026-11-26

**The user decided (2026-11-26) that the game plays uncensored by default.** Retail stays one switch away:
- `python scripts/play_native.py --retail`
- or, for the executable directly: `PUNISHER_ENV_KILL_COLOR=0` plus `PUNISHER_ASSET_OVERLAY=0`.

This supersedes the earlier "default-on only after a kill scene is seen" gate in CLAUDE.md. The kill scenes themselves still have not been watched; see "Not verified".

## The historical Xbox patch, feature by feature

The reference is the fan-made "Punisher Uncensored Patch" v2.0 for the Xbox (XboxScene forums). It patched `default.xbe` and `tables.vpp`. The original posts are behind a bot check or offline, so the feature list comes from search-indexed excerpts of the XboxScene and ScoobyNet threads (links below). Its stated features, and the status of each here:

| Historical patch feature | Here | How |
|---|---|---|
| Remove the black-and-white filter during interrogation executions | **Restored, default** | The game's own flag byte 0x0038E3C8 is cleared before the title runs (`env_kill_color.c`). The same byte also does more. It gates the 15 `+Pal` effects in `env_kills.tbl` (the parser at 0x1260D0 loads a `+Pal` effect name only when the byte is 0; they include two `blood_hit_1` and the turret, gate, toilet, jeep, forklift and casket hits). It also gates the kill-time render skips at 0x2B0B5 and 0x2C44D (env-kill states 4 and 8), and the 10,000 effect-timer stretch at 0x123EA2. |
| Blood during the punch and face-smash interrogations (taken from the Xbox demo) | **Reconstructed, default** | The demo tables are not available. The retail table still defines this blood but switches it off. `int analog punch`: `no_blood` removed from all three damage steps, and its defined `+Decal` enabled with `use_decal`. `int analog face`: its defined `+Decal` enabled (it already uses `blood_area2`). The table header documents that a decal needs `use_decal`, and Harbor Display Case shows `"use_decal"` commented out. Done by `tools/uncensor_candidate/port_env_kills.py` (`HISTORICAL_HUNKS`). |
| Remove the interrogation-kill censor that keeps the camera centred on the player | **Restored, default (2026-11-29)** | Not a code switch: each kill's death animation (`int_amove_dead`) fires a `cameraN` trigger, almost always at frame 1, that cuts to a camera placed in the level for that kill (sub_00111220). Seen at the Chop Shop grinder: the cut frames the top of Frank's head and the victim leaves the screen. The overlay blanks all 58 of these triggers (spaces, same size), so the interrogation camera stays on the victim. `camera-move` only acts after a cut (flag 0x00BA7A53) and is left alone. `port_env_kills.py` `blank_kill_camera_cuts`. |

Also restored by default (from the PC gore patch 3.7; see UNCENSOR_GORE_TABLES.md): blood deaths on the six rail kills, and the piano lid hit.

## Research notes

- **PC gore patch 3.7 "No Black & White" launcher:** a Delphi trainer, read statically and never run. On a timer it writes 0 to `pun.exe` 0x70E22E–0x70E231 with `WriteProcessMemory`, and nothing else. Its slider sets the timer.
- **PC addresses do not map directly:** the two PC bytes with readers (0x70E230 and 0x70E231) sit in unrelated game-state code. The Xbox bytes after 0x38E3C8 are unreferenced padding.
- **The retail tables stop here:** the older XML export (`env_kills.tbx`) adds no blood anywhere (UNCENSOR_ANALYSIS.md). Gore Level is a player option, NONE/NORMAL/HIGH.

## Verification

- **Unit tests:** `env_kill_color` (unset now means colour) and `asset_overlay` (default choice and `0`) pass. `tests/test_overlay_iso_only.py` passes with the ISO as the only input; `tests/test_vpp_pack.py` passes 47/47.
- **Overlay hashes:** the overlay is built from the ISO with pinned hashes: table `5da14c2c…`, archive `f9079cce…` (with the kill camera cuts removed; previously `034392d7…` / `5272eb0b…`), the same size as retail.
- **Normal executable:** rebuilt as `fc42439c…` (the previous 9070 is backed up in `private/test_evidence/normal_9070_backup_20261126`).
- **Runtime check:** `tools/uncensor_candidate/runtime_check_default.py` passed 9/9 gates (`private/test_evidence/uncensored_default_01`):
  - the launcher default gives colour (byte 0 in every sample) and redirects `tables.vpp`;
  - `--retail` keeps black-and-white (byte 1) and the retail tables;
  - the bare executable with no variables is uncensored and picks up the overlay;
  - the overlay contains the punch/face decals and the rail blood;
  - no fault lines, and the fixture is unchanged.

## Not verified

2026-11-29: the Chop Shop grinder kill was watched in play with the defaults: colour and blood on, but the camera cut away (recorded frames in the session scratchpad). The kill camera cuts are now removed by the overlay, and the user confirmed in play (2026-11-29) that the grinder kill now stays on the victim.

## Sources

- [XboxScene: The Punisher Uncensored Patch](https://forums.xboxscene.org/index.php?topic=115338.0)
- [ScoobyNet: Can you disable the censorship on "The Punisher"](https://www.scoobynet.com/computer-and-technology-related-34/507437-can-you-disable-the-censorship-on-the-punisher.html)
- [Neoseeker: UNCENSOR CODES!](https://www.neoseeker.com/forums/7328/t519845-uncensor-codes/)
- [PCGamingWiki: The Punisher Gore patch](https://community.pcgamingwiki.com/files/file/963-the-punisher-gore-patch/)
- [The Escapist on the 2005 game's gore and the fan patches](https://www.escapistmagazine.com/the-punisher-game-2005-volition-ultra-violent-gore-torture-adaptation/)
