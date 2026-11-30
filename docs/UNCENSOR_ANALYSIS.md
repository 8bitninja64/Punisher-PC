# Uncensor investigation

2026-11-26 decision on further uncensoring: stop at evidence. (1) The disc's older XML export of the same table (`env_kills.tbx`, 34 of 94 groups) has no `no_blood` flags, but it also lacks other later flags such as `no_physics_before_ragdoll`, and it uses no blood effects in any group. The shipped table only adds non-blood effects to those kills (fireplace, furnace, steam, cell door, snake, knife rack, spear). Nothing shows cut blood in the 24 remaining `no_blood` env kills or the 4 quick kills, so none are changed. (2) "Gore Level" is a player-facing option, not a hidden censor: string #313 sits in the options list between Game Difficulty (#312) and Show Tutorial Messages (#314), the options screen at 0x62AD5-0x62B53 handles 0x138/0x139/0x143 in sequence, and its values are #319 NONE, #320 NORMAL and #321 HIGH. Still open: the default value and whether HIGH is selectable on the USA menu. That is a quick in-game look at Options, and it would change what this project recommends, not the game.


2026-11-26 leads after restorations 1-2 (research only, nothing changed):
- The remaining 24 env-kill groups and 4 quick kills with "no_blood" (electric chair, noose, fireplace, furnace, cremation, shrinkwrap, eel tank, toilet and similar) were not touched by the gore patch. Most plausibly have no blood by design, so adding blood there would be invention, not restoration. No change without evidence of a cut.
- The game has a built-in gore setting: the event `Verify_Gore_Level` (events_new.tbl:815, `Gore Level` integer), the Environment_Action flag `Disable on No Gore` (events_new.tbl:555) and the localized option name "Gore Level"/"Niveau violence" (strings.tbl:2194). The XBE event-name table is alphabetical (`Verify_Gore_Level` pointer at .data 0x0038E730). The dispatcher and the global gore-level value have not been traced. Next gate: trace the handler and read the live value on the USA disc. If the USA build runs below full gore, that would be a third, evidence-based restoration; if it is already full, close the lead.

2026-11-26 update: restoration 1 (full-colour env kills via the game's own flag 0x0038E3C8) is implemented and runtime-switch verified; the gore patch 3.7 table delta is identified. Both are covered in UNCENSOR_ENV_KILL_COLOR.md, which supersedes the "no modification implemented" note below.

## Verified static observations (2026-11-16)

The archive reader was subsequently extended and verified across the supplied
disc: the second length is stored bytes, the first decoded bytes; unequal sizes
use zlib, and member alignment comes from the fifth header word. The original
table-only observations below remain historical. See RESOURCE_COVERAGE.md.

The Xbox image contains `data/tables.vpp` (plural), 5,996,544 bytes. The observed archive starts with little-endian magic 0x51890ACE, version 3, 62 entries, and its file length. A 2048-byte header is followed by 32-byte directory records: a 24-byte null-terminated name and two equal 32-bit length words. Payloads start at the next 2048-byte boundary and are individually aligned. This archive leaves 2048 uninterpreted trailing bytes. Equal length words are observed, not proof of their general semantics.

`tools/vpp_inspect.py` extracted 62 members into private/analysis/tables, with offsets, lengths and SHA-256 hashes in a private manifest. Readable tables include camera triggers for environmental kills, blood-related effect definitions, a black/white morph effect resource, a gore-level verification event, and dismemberment-related animation/sound references. These are research leads. Their presence does not demonstrate disabled content or the behavior of the historical patch.

The archive includes both .tbl and .tbx forms; determine which are consumed on Xbox before designing an asset override. Do not modify only one representation and assume a gameplay change.

## External references

Requested [PC gore patch](https://community.pcgamingwiki.com/files/file/963-the-punisher-gore-patch/), [PCGamingWiki game page](https://www.pcgamingwiki.com/wiki/The_Punisher_(2005)), and [historical Xbox discussion](https://www.scoobynet.com/computer-and-technology-related-34/507437-can-you-disable-the-censorship-on-the-punisher.html) all returned HTTP 403 through the research tool on this date. No patch was downloaded or validated. User-supplied descriptions remain unverified leads.

The existing PC folder contains executables and a no-black-and-white tool. It has not been executed, modified, or assumed equivalent to the Xbox build. No Xbox demo was supplied. Neither absence blocks runtime work.

## Next evidence gates

1. Map relevant table tokens to XBE strings and their code references.
2. Trace archive loader choice between .tbl and .tbx.
3. Identify the filter/camera/gore controls and compare actual retail execution.
4. Implement narrow version/hash-gated overrides under src/patches/uncensored, retaining retail mode.
5. Compare the same interrogation/execution sequences with and without each change; only then mark a restoration verified and default-enabled.

No uncensor modification has been implemented or behaviorally tested yet.

## Read-only PC comparison

The existing PC data/tables.vpp was inspected privately without changing or executing the installation. Both archives contain 62 members: 46 are byte-identical and 16 differ. A private text comparison covers effects, environmental kills, their sounds and quick kills (private/analysis/pc_xbox_tables.diff). PC archive provenance is unknown; differences may reflect platform/version changes or modifications. They cannot be attributed to the historical gore patch. No PC table has been substituted into Xbox assets.
