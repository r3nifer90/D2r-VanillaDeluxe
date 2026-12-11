# R3niSpellProcs

## On Spells suffix eligibility update (95032)

The twelve On Spells suffixes now roll on wands, staves and sorceress orbs. This data-only update removes magic quivers from the eligible types for both magic and rare rolls. To apply over the 0.3.13 installation, replace both expansion and base `magicsuffix.txt` tables and run `d2rl compile VanillaDeluxe` on each installation. The existing suffix indices and values are preserved.

## 0.3.13-spell

Startup hotfix for D2R build 95032 and D2RLoader 1.3.1-beta. Version 0.3.12 left a 4 KiB gap before the cast state section. Windows rejected the DLL with error 193 before the loader could query the plugin manifest. The linker now places the state directly after the page-aligned code and the packer uses that same address. It validates the section layout before writing the DLL.

Use the 0.3.11 baseline and the build and test commands below to produce 0.3.13. Release DLL SHA-256: `226ba9b21fee62b1a48661d56477348c635386fa4897c199bb608a5de857df75`. Apply the hotfix over the 0.3.12 On Spells package in the game directory on each installation. The replacement DLL uses the existing game tables and configuration.

Verified the gap in the 0.3.12 release, added a regression for that layout, called the new binary's exported manifest accessor, and checked the loader ABI resource. The first-hit, non-player passthrough and prior projectile fixtures passed. Replaying the two Fire Walls from the captured session yielded one opportunity per wall. Windows game startup, live Sovereign and Dungeon Legends fights, and LAN gameplay still require an in-game test.

## 0.3.12-spell

Build 95032 with D2RLoader 1.3.1-beta. Replaces only the synthetic attack and striking dispatch for player spells. The native weapon events still belong to D2R. The first successful monster hit of a manual spell spends that cast's opportunity before the native damage callback returns. Each equipped spell-effect layer uses the game's own chance, skill level, RNG and target. Later hits, periodic damage, automatic spell casts and their missiles cannot start another roll. Independent casts and players do not share a cooldown. Existing Multishot and Burst Shot rules keep their original native handlers. Existing INI settings apply.

The new item stat uses dormant slot 304, with a saved skill/level parameter and no native attack event. The property is `vd-spell-hit`. Twelve previously unspawnable expansion suffix slots provide two tiers each of Fire Ball, Charged Bolt, Frost Nova, Nova, Lightning and Chain Lightning. They use the existing chance and level data for the corresponding low and high tiers of offensive spell suffixes. Both magic and rare items can roll these on wands, staves, sorceress orbs and magic quivers. Existing unique item rows and saved prefix/suffix indices are preserved.

Build on Linux with Python 3, x86-64 GCC and GNU binutils. Generate the 0.3.11 baseline as described below, then run

    python3 build_first_hit.py 0.3.11/R3niSpellProcs.dll R3niSpellProcs.dll
    python3 test_first_hit.py 0.3.11/R3niSpellProcs.dll R3niSpellProcs.dll
    python3 test_sorc.py R3niSpellProcs.dll

Release DLL SHA-256 is `74bf5ff6027a816066e18bfba9c016a5b76a8993ecf0533a1f2bff822baddc25`. To rebuild game data, pass the output ZIP, DLL and the existing four input ZIPs to `build_first_hit_data.py` in order: Rare_Affix_Ranges_014, Szesc_Unikatow_Pointmody_95032, Affix_Level_FIX and Balans_i_Kompendium_95032. Extract the result over the game directory on the solo installation, LAN host and clients. Run `d2rl compile VanillaDeluxe` in each loader console and restart the game.

Verified on executable code with simulated game callbacks. The actual damage, missile and skill wrappers pass through 195 damage callbacks, spend an opportunity after a failed roll, suppress a triggered Nova and preserve the original skill result for six non-player actions. The prior projectile and Burst Shot fixture passes. Replaying a captured 0.3.11 session yields one opportunity for each of the two walls that hit (117 and 67 eligible damage reports), and zero for the third wall that missed. Live 0.3.12 game and LAN testing is pending.

## 0.3.11-burst

This production update extends the Amazon-enabled 0.3.10-burst build for VanillaDeluxe, D2R build 95032 and D2RLoader 1.3.1. Lightning (49/98) uses the spell Multishot affix. Charged Bolt (38/56) uses Burst Shot, repeating each native bolt at +5 and +10 game frames. The original cast determines the bolt count and ordinals. The repeats carry the same ordinals through the server queue and local drawing. Missile 854 is the additional Charged Bolt visual. Existing burst visual IDs end at 841. IDs 842–853 are separate mod missiles.

### Build

Use Python 3 and GNU binutils for x86-64 on Linux. Start from the release DLL in VanillaDeluxe_SpellProcs_0310_Restore_MODS.zip, SHA-256 d5a503a835ca0de843b7e9f0c328b5ec81e4eb29346017f54f8144b41006343a. The other project sources in this directory predate this Burst Shot baseline. The source for this incremental update is the assembly and reproducible binary build script here.

    python3 build_sorc.py /path/to/0.3.10/R3niSpellProcs.dll R3niSpellProcs.dll
    python3 test_sorc.py R3niSpellProcs.dll

Output SHA-256 is 15d569b402607a898dfe89f3bd5a15a6c99b88751f6d2f647fb21bd27579c7ed. No configuration edits are required. Install the matching game package over mods on both host and clients, then run `d2rl compile VanillaDeluxe` in D2RLoader on each installation.

### Verification

The offline x86-64 harness runs the built selector, spread builder, enqueue routine and frame dispatcher. Cases cover the existing 20 projectile entries, Amazon javelins, both sorceress skills, disallowed combinations, and the two repeats for 1, 3, 14 and 28 bolts. The visual binding uses the native chargedbolt HD resource. Both table variants carry the same new id and matching tooltip calculations. Live gameplay, hit registration, multiplayer rendering and EnemySkills encounters require a game session.
