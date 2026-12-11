# SpellProcs

## 0.3.15-spell · Amazon arrows and sorceress projectiles

Fire Ball (47,62) and Glacial Spike (55,96) use the Multishot branch exclusively. Burst Shot and its alternate item stat cannot queue repeats for those pairs. The shared table retains both entries for visual indexing. The regression test includes all four combinations of the two item effects for both spells. Both skilldesc variants use VDTipMulti.

### 0.3.14-spell · Amazon arrows

Target D2R 3.4.95032 and D2RLoader 1.3.1-beta. This is an incremental binary build from the released 0.3.13-spell startup fix. The historical elite checkpoint uses different rules. The complete upstream C++ for the startup fix was unavailable.

### Build

Use Python 3.10+ and x86-64 GNU binutils (as, ld and nm) on Linux. Tests require GCC. Supply R3niSpellProcs.dll from VanillaDeluxe_SpellProcs_Startup_FIX_95032_MODS.zip as baseline.dll.

    python3 build_arrows.py baseline.dll R3niSpellProcs.dll
    python3 test_arrows.py R3niSpellProcs.dll

Input SHA-256 `226ba9b21fee62b1a48661d56477348c635386fa4897c199bb608a5de857df75`

Output SHA-256 `06b4a7f6881eeb5835a0598d519f04c0f6fc42d02669f10ffe644a8333a8895e`

### Changes and dependencies

- Item stat 459 enables the existing side shots for Ice Arrow (21,28) and Exploding Arrow (16,41). Explosion children 42 and 656 are excluded.
- Burst Shot stat 467 uses Guided Arrow (22,86) with index 22 and network missile 858. Both missile tables append r3burst86 copied from guidedarrow with ClientSend=1. The HD map uses safe_arrow. Retain the original homing functions. Keep the prior 22 pairs and all previous missile IDs in order.
- Use the existing VDTipMulti and VDTipBurst labels in both skilldesc tables. The localization change splits Burst Shot into two words.
- Same r3ni-spell-procs plugin identity and configuration. Use the complete VanillaDeluxe_Amazon_Arrows_SpellProcs_0315_95032_MODS.zip on host and clients, extracting mods/ into the game directory. Replace the DLL in mods/VanillaDeluxe/d2rloader/plugins/ and the included data files together. Run `d2rl compile VanillaDeluxe` in the loader console on each machine.

### Verification

The standalone test runs the isolated decision and timer instructions from the built DLL. It covers 42,950 rule cases and 22 timer mappings. Checked both table variants, retained Shadow Steps and Inferno, and verified the ZIP. Live D2R, LAN and EnemySkills AI regression tests remain pending. Check actual side trajectories, Guided Arrow retargeting and damage, and a single activation per volley. Verify Sovereign and Dungeon Legends ranged, melee and support casts through the following AI action with Dual Daggers enabled.
