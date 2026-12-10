# R3niRareAffixes

VanillaDeluxe, game build 95032, D2RLoader / D2RCore 1.3.1-beta. Mod-scoped, shared ABI 4 plugin for offline and TCP/IP games. No INI settings.

## 0.1.4

Extends the 0.1.3 generation and ethereal set tooltip implementation. Each successful extra affix selection on a new rare records its combined MagicAffix row ID on the item's permanent magic stat list. Repeated selections occupy distinct layers. A reserved ItemStatCost row (255) has 16 value bits and four layer bits, both on disk and for transmission. The same row previously had no save format and no references in the supplied mod tables. Keep the updated tables with saves containing these items. Preserve MagicAffix row order across later mod edits, as for native item affixes.

Both native calls which build the lower and upper rare tooltip preview now also apply the extra affixes to the temporary item. The lower-bound pass appends their property definitions to the native range formatter. Generation probabilities come from the existing generator; marker writes consume no rolls. Old drops have no markers.

## Build and install

Use the D2RLoader ABI 4 (0.3.0) SDK include directory. From build/, set D2RL_SDK_INCLUDE and run sh build.sh. The release build uses GNU g++ with MS x64 calling convention, Python 3, libLLVM 19, and GNU ld with the i386pep target. The build/windows.h header provides only the Win64 declarations used in this build. The KERNEL32 import library is generated locally. Only R3niRareAffixes.dll belongs in the mod.

From the plugin directory run python package.py PATH/TO/VanillaDeluxe.mpq/data/global/excel. This edits the marker definition on copies of the active and base itemstatcost.txt, and packages them with the DLL. Extract the ZIP into the game directory on each peer, run d2rl compile VanillaDeluxe in the D2RLoader console, then restart. The marker is recognized only when its compiled schema is present.

## Verification

Run g++ -std=c++20 -O2 test.cpp -o build/test on x86-64 Linux and then build/test /path/to/D2RCore.dll. The test runs the build's native item stat serializer in compact and wide mode and the native list reader, checks identical affixes in separate slots, previews the minimum and maximum of three properties, verifies a legacy item and a missing schema, and applies and restores the two call redirects on a copy of the core. The item store and rendering calls in this fixture are substitutes. The Windows client and LAN session were not run.

Release DLL SHA-256: 9475c3f4ba8775d471273e5f1033db0589301c0ef827c8ca55dbfb782ce864c7.

## 0.1.5 — Boneflame and Herald of Zakarum

On build 95032 and D2RLoader 1.3.1-beta, the mod's two shield properties use the existing item RNG to select a skill and then a rank from 1 to 3. Native property function 12 accepts a continuous skill-ID range and a fixed rank. The plugin extends it only for item_singleskill (stat 107) tagged with val1 31066 or 31096. The two properties use parameter 1 and bounds 66–95 or 96–125. Each pool contains the original thirty skills and one extra skill (Venomous Vipers 585 or Shield Throw 189). A single ordinary class-skill stat is then written to the new item. Existing saves require no migration. Unmarked function-12 properties use the original handler. The installer uses the existing ABI 4 hook API and checks the entry bytes at RVA 0x3cca50.

Use the build instructions above. For this release install the six-unique balance ZIP, containing both versions of properties.txt and uniqueitems.txt, on both peers. Compile the mod data on each peer. The package.py helper above targets only the older 0.1.4 data change.

Run the existing native serializer test plus the shield routing test on x86-64 Linux:

```sh
g++ -std=c++20 -O2 unique_shield_test.cpp -o build/shield-test
build/shield-test
```

The shield fixture covers all 186 class/skill/rank outcomes, endpoint handling and stock property forwarding using substituted RNG and stat-write calls. Static compatibility checks cover the captured hook entry, 23 adjacent patches, three Dual Daggers slots and 149 EnemySkills checks. Runtime rendering, actual drops, LAN synchronization and combat were not tested.

Release DLL SHA-256: `88e7fef75bf1dfdcf88ba61dfa1058e0f7ed2d5f15f333a935a3c28f84f0cc65`.

## 0.1.6 — Hero Studio items on character load

Targets VanillaDeluxe 95032 with D2RLoader 1.3.1-beta and the ABI 4 SDK. Build with the procedure above. Install the existing six-unique balance update for the shield properties. Install this DLL and the active and base itemstatcost.txt from the 0.1.4 range update on both peers. Compile the data and restart the game.

The companion editor writes the real equipment base, unique or set quality, physical file index, and a pending property request in saved stat 255, layer 15. The value is 0x4000 plus the unique index or 0x6000 plus the set index. Layer 15 is separate from the rare roll markers. On the first server placement of a player's decoded item, the handler checks its table bank, schema, item quality and matching index, consumes the request, and invokes the game's property dispatcher using the item's own RNG. This can call the 0.1.5 shield handler. The normal character save carries the resulting properties into subsequent sessions. The editor must place the fresh item in the character inventory. No configuration change is needed.

The placement function chains the loader's existing target and preserves its return value. The module checks the loader call site, property dispatcher and unique index accessor before installation. It logs a warning if it cannot support the build. Existing items without the request are passed through.

The following checks run on an x86-64 Linux host, in addition to the serializer and shield tests above.

```sh
g++ -std=c++20 -O2 editor_items_test.cpp -o build/editor-items-test
build/editor-items-test
g++ -std=c++20 -O2 editor_native_test.cpp -o build/editor-native-test
build/editor-native-test /path/to/D2RLoader-95032-text.bin
```

The first fixture covers 8192 combinations of quality and file index, repeated placement, ordinary items and invalid requests. The second executes the property dispatcher from the captured build with controlled records and property callees, checking 12 unique, two legacy set and 19 modern set descriptors. Neither fixture starts a Windows game or exercises a LAN session.

Release DLL SHA-256 `5ed40f6fe49b15521285f76d459f1f8783f8931afa1b52e971db29e40e1369e0`.

## 0.1.7 — Legacy rare item Ctrl preview

For an unmarked rare, the preview now reads the permanent magic stats and restores missing layers to the temporary item. This preserves the saved trigger skill, level and chance. A single-element resistance or poison-length reduction outside its recorded affix bounds uses the saved total when the original range cannot be recovered. The known ranges on marked rares retain the existing reconstruction path. This build requires only replacing the plugin DLL on each peer.

The regression fixture uses the decoded Plague Crest stats (fire resistance 74, poison length reduction 25 and 5% level 49 Nova when struck), checks the native range descriptor inputs and retains a control Ruby roll within 31–40. The range, native core, shield and editor fixtures passed. In-game rendering and LAN were not exercised.

DLL SHA-256: ff1c7ea57f3984bdb788adb72b1e614feba2fe8b209e5d3f2a0273dd9c9bcc67

## 0.1.8 — Initialize the rare tooltip independently

The data-tables callback initializes roll previews before checking the drop generator and its game-code contracts. On subsequent callbacks the preview can retry even if the generator is already installed. The preview uses the same item-bank service, affix table and property dispatcher as the native range builder. Legacy items use their permanent saved stats when no extra affix identity survived. Install only the replacement DLL on each peer and restart.

The build-95032 fixture initializes and removes the preview through the core service slots with the drop generator absent. It exercises marker serialization, repeated affixes, the legacy Plague Crest stats and selection of the tooltip bank independently of the server-side generation filter. The editor and shield regression fixtures passed. In-game rendering and LAN were not exercised. Release DLL SHA-256: eb152e8544b9a2ef76e354bd959dd05eda56d1252ab703d1a2eea63babcf3c63.

## 0.1.9 — Preserve initialized data during Windows DLL assembly

The COFF conversion of GCC common declarations now restores the preceding section. Since the shield handlers were added, their common variables appeared between the shield signature and the rare preview call-site table. Earlier conversions left that table in zero-initialized storage. This caused the existing build check to reject both native preview calls, even with the correct D2RCore. The release build now checks the linked read-only section for the address pair.

An offline replay ran the actual 0.1.5 and 0.1.9 DLL initializer code against the supplied 95032 core image with captured service pointers and substituted Windows memory-protection calls. The old DLL rejected initialization. The new one installed the preview. The marker, Plague Crest fallback, shield pointmod and editor fixtures passed. In-game rendering and LAN were not exercised. Install only the replacement DLL on each peer and restart. DLL SHA-256: 3e31285e3fd00fe31c11520ac57f2cac49a10ae3463f2863cc429fc20377ddf8.

## 0.1.10 — Fiend Tread Ctrl preview

The rare preview now uses the item's saved trigger chance and skill level on both preview copies. This removes extra levels introduced when a trigger property is rolled again during preview construction. Multiple levels actually present on the item are retained. The lower-bound formatter also receives missing gold-find and defense-per-character-level properties. For an older rare with no record of the gold affix, the tooltip uses its saved amount. Defense uses the item's saved coefficient so the game can scale it with character level.

Build and install as for 0.1.9. Overwrite R3niRareAffixes.dll on each peer and restart. This update changes only the DLL. The serializer, Plague Crest, shield and editor fixtures passed. A separate offline replay initialized the linked release on the supplied 95032 core and exercised both installed preview paths with substituted item services, a level 37 Nova, a simulated level 49 Nova on the preview copy, 31% gold and scaling defense. It verified the temporary stats and formatter inputs. In-game rendering and LAN were not exercised.

DLL SHA-256: 0c157cacb7db9fa0a502c25a100fd5ee231927f70dc3c4ac51feeac9849d60b2.

## 0.1.11 — Reconcile rare item tooltips against saved stats

The Ctrl preview uses the installed mod's compiled property IDs and the stats and layers they produce. It compares all recorded contributions to each saved stat. This handles aliases, repeated contributions, shared elemental properties, proc levels, skill and class layers, defense, leech, fixed-point life, per-level coefficients, and elemental damage with a duration. When a recorded range cannot account for the saved total, the formatter receives the saved value in the property's native units. A legacy save without the original extra affix ID cannot generally recover its original tier. Unrelated proven ranges remain available. Trigger and charge previews retain the real skill level. The change applies to existing rares and to rares with saved extra affix IDs.

The compiled active and base banks agreed for all 123 distinct property codes used across 573 spawnable rare prefix rows, 522 suffix rows, and 486 automagic rows. The generator verifies each property reference against the compiled record and reads the real property index. Run `python3 generate_range_rules.py /path/to/installed/excel --check` from this plugin directory to check the committed header against both banks. Omit `--check` to regenerate the header after table changes. Five additional single-resistance pierce properties represent the independent parts of a combined pierce bonus.

Build and install as in 0.1.10. This is a DLL-only update for build 95032 with D2RLoader 1.3.1-beta. Run the existing serializer and preview fixture with the 95032 D2RCore. It now also checks both bounds for every generated rule, the marker-aware and legacy routes for the new examples, a mixed resistance case and independent skill layers. The Pain Knuckle, Glyph Cloak and Plague Razor inputs use saved magic stats decoded from the supplied character. Soul Rock uses the reported values. A separate offline replay drove the installed entry point of the linked DLL on the supplied core with simulated item services, and checked both bounds for these four items, Fiend Tread and Plague Crest. The shield pointmod and editor fixtures also passed. No Windows UI or LAN session was run.

Release DLL SHA-256: f8d71a8d09fadd776293ffeecb44fed1e2098d0f445fc1934d4caf4b868737f1.
