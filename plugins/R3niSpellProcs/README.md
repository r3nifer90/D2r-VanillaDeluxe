# R3niSpellProcs

## 0.3.11-burst

This production update extends the Amazon-enabled 0.3.10-burst build for VanillaDeluxe, D2R build 95032 and D2RLoader 1.3.1. Lightning (49/98) uses the spell Multishot affix. Charged Bolt (38/56) uses Burst Shot, repeating each native bolt at +5 and +10 game frames. The original cast determines the bolt count and ordinals. The repeats carry the same ordinals through the server queue and local drawing. Missile 854 is the additional Charged Bolt visual. Existing burst visual IDs end at 841. IDs 842–853 are separate mod missiles.

### Build

Use Python 3 and GNU binutils for x86-64 on Linux. Start from the release DLL in VanillaDeluxe_SpellProcs_0310_Restore_MODS.zip, SHA-256 d5a503a835ca0de843b7e9f0c328b5ec81e4eb29346017f54f8144b41006343a. The other project sources in this directory predate this Burst Shot baseline. The source for this incremental update is the assembly and reproducible binary build script here.

    python3 build_sorc.py /path/to/0.3.10/R3niSpellProcs.dll R3niSpellProcs.dll
    python3 test_sorc.py R3niSpellProcs.dll

Output SHA-256 is 15d569b402607a898dfe89f3bd5a15a6c99b88751f6d2f647fb21bd27579c7ed. No configuration edits are required. Install the matching game package over mods on both host and clients, then run `d2rl compile VanillaDeluxe` in D2RLoader on each installation.

### Verification

The offline x86-64 harness runs the built selector, spread builder, enqueue routine and frame dispatcher. Cases cover the existing 20 projectile entries, Amazon javelins, both sorceress skills, disallowed combinations, and the two repeats for 1, 3, 14 and 28 bolts. The visual binding uses the native chargedbolt HD resource. Both table variants carry the same new id and matching tooltip calculations. Live gameplay, hit registration, multiplayer rendering and EnemySkills encounters require a game session.
