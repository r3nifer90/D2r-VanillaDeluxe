# R3ni Stash Sort

## 0.1.7-mods — 2026-12-08

The 0.1.6-test sorter had 838 known inventory footprints. A missing code prevents selection of the first visible item or stops collection of the page before any move. The 7 December VanillaDeluxe weapons, armor and misc tables contain 990 distinct codes. All 838 previous dimensions agree. The base variant contains 989 of these with matching dimensions.

The release updates both copies of the size lookup in the deployed quiet DLL. It keeps the loader ABI, UI route, personal/shared page checks, move scheduler and plugin ID. The complete sorted catalog is in sizes.tsv. Unknown codes continue to stop the operation. Refresh the catalog when introducing a base or changing its inventory size.

### Reproduce the released DLL

Requires Python 3 and the deployed 0.1.6-test quiet DLL (SHA-256 3549a1543f92d836b99db6b493b47ef7cceaffdef3bd65dd49c4578d392fa503). The script derives the read-only PE section from sizes.tsv and updates the version, bounds and table references. From this directory run:

    python build_release.py path/to/old/R3niStashSort.dll sizes.tsv R3niStashSort.dll

Output SHA-256: fa9948a10370ce6eee464f883157dbe717ba4d4a7b8ac372809f352d6fa33203. The production C++ snapshot in src documents the plugin logic. The byte-reproducible release uses the deployed DLL as input.

### Compatibility and installation

VanillaDeluxe, D2RLoader 1.3.1, SDK 0.3.0 / ABI 4, D2RCore stamp 0x6ab37824, image size 0x12e0000. Requires the existing HD 16×13 stash layout and Sort button. Close the game and replace mods/VanillaDeluxe/d2rloader/plugins/R3niStashSort.dll. No config, table compile or layout replacement. Sorting requires the offline game or the authoritative TCP/IP host. A remote LAN client cannot initiate it.

### Tests

Run the SDK mock with compatible D2RLPlugin headers:

    g++ -std=c++20 -O2 -I/path/to/plugin-sdk/include tests/plugin_test.cpp -o sort_test
    ./sort_test

Regression fixtures cover the new map, scroll, dye and other item codes in the first and later slots, page selection, per-item identity, dense 41/52-item pages, other-page isolation and cancellation. The two released PE callbacks were separately executed against all 990 catalog codes plus an unknown code and compared with 0.1.6. No live D2R client or LAN trial was run for this release.
