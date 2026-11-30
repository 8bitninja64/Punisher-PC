# Cheats — the game's own developer switches (2026-11-27)

F1 menu > Cheats. All off at every start. `PUNISHER_CHEATS=all` (or a comma list of
`invulnerable`, `slaughter`, `env_actions`, `ammo`) turns them on at launch for scripted tests;
`benchmark_checkpoint.py --cheats` passes it.

The supplied XBE registers its debug-console commands through `sub_00186A00`. All
228 registrations were enumerated (name, help text, variable, handler). Three of them
are plain switches, and the host writes exactly what their handlers write
(`src/patches/cheats/cheats.c`):

| Menu entry | Console command | What is written |
|---|---|---|
| Invulnerable | `invulnerable` (handler 0x000FEBE0) | bit 0x4 of the dword at +0x80 of the local player (pointer at 0x0040506C, the handler's handle −999) |
| Infinite Slaughter Mode | `slaughter_cheat` (0x000FF270) | byte 0x00BA7A14; the player update at 0x00101287 then refills the meter |
| Unlimited environment kills | `Unlimited_env_actions` (0x0010FE20) | byte 0x00BA7A44; the counter at 0x00111070 is then not consumed |

| Unlimited ammo | none (built from `set_ammo_clip` 0x000FEF90 / `set_ammo_reserve` 0x000FF020) | the held weapons' clip (+0x30 of the weapon at player +0x4D0 / +0x4D4) and the reserve for their type (player +0x508 + type × 4), topped up to the game's own maxima |

Unlimited ammo (2026-11-28) has no developer switch. The two `set_ammo_*` handlers
show where ammo lives and the clamps the game applies:
- clip limit `sub_0015DF80`: weapon table 0x00C91640 (0x1D0 bytes per type) +0xC, or
  +0x10 with its upgrade test;
- reserve limit `sub_0015E000`: table +0x18, scaled by its upgrade factor.

The host computes the same limits and refills to them, so no value exceeds what the
game itself allows. Melee weapons (limit 0) are left alone. Turning it off leaves the
ammo as it is.

How it applies:
- Re-applied on each method-5 fence tick while on, which follows new player objects
  after loads and respawns. Cleared once when turned off.
- The player pointer is used only inside guest RAM or its contiguous alias.
- Windows and Linux hooks are the same.

## Unlock all missions (2026-11-28)

F1 menu > Cheats > **Unlock all missions** is a one-shot button. It runs the game's own `unlock_all` developer command (handler 0x000B8D70, registered by `sub_0028AA10` as "unlock everything in the game"). The handler runs on the game thread, at the entry hook of the end-of-frame function `sub_00194970` (`src/probe_audio_capture.c`), once a profile is loaded (level count at 0x00448FB8, profile at 0x0038E3CC). Then reopen War Zone.

- What it unlocks: every mission in War Zone, plus what the handler itself sets in the loaded profile (extras, unlock flags, style points). If the game later saves the profile, those are saved too.  
- Tested on a copy of the user's saves (`levels_01/um_*.png`, `unlock_menu_*.png`): the button turns into "All missions unlocked", War Zone lists all 16 missions, and browsing the menus wrote nothing to the save files.  
- For automated tests, `PUNISHER_TEST_UNLOCK_ALL=<trigger file>` runs the same handler when that file appears (docs/LEVEL_SURVEY.md).

Other developer commands seen but not exposed:
- `unlock_all`: changes saved progress, so not a toggle;
- `set_ammo_clip` / `set_ammo_reserve`: take arguments through the console parser
  (their stores and limits are what Unlimited ammo uses);
- `slowmo`;
- `kill_self`.

## Evidence (private/test_evidence/cheats_01)

- Unit test `cheats` covers:
  - parsing;
  - exact bit and byte writes;
  - re-apply after the game clears them;
  - following a new player object;
  - no dereference of a null or invalid pointer;
  - clear once on off;
  - leaving the game's own later writes alone.
- ctest 100/100.
- Live memory, active-workload runs (cheats_active_01 / cheats_none_01):
  - player flags 0x38001C with the cheat vs 0x380018 without, so only bit 0x4
    differs;
  - the Slaughter and environment bytes are 1 vs 0;
  - both runs complete with no faults.
- f1_menu_check passes with the Cheats section.
- Not yet observed by a person in play: no damage taken, a full Slaughter meter,
  unlimited environmental kills. The switch states are verified; the gameplay
  effects are the developers' code.

## Evidence, Unlimited ammo (private/test_evidence/cheat_ammo_01)

- Unit test `cheats`: top-up to the table limits, the upgraded clip, the scaled
  reserve, the left-hand weapon, no write when full, no dereference of invalid
  pointers, and no change when off.
- Live, from the checkpoint save, firing for 40 s (ammo_probe.py):
  - without the cheat (ammo_none_01) the clip ran 8 -> 0 five times and the reserve
    fell 43 -> 3;
  - with `PUNISHER_CHEATS=ammo` (ammo_on_01) the clip stayed 8 and the reserve
    48 (the game's limit) throughout.
- ctest 107/107; f1_menu_check passes with the new entry.
