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
