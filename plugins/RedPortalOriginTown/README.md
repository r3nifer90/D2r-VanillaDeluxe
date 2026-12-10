# Red Portal Origin Town – VanillaDeluxe map returns

Build 95032, D2RLoader ABI 4 / 1.3.1-beta. This is a reproducible extension to yinyin333333's RedPortalOriginTown 1.2.3. Its plugin ID, manifest, existing portal handling and TOML settings are retained. The base DLL is available at commit a92d419ef39be0ac04c280179d79e9fb390ff7cd in yinyin333333/D2RL-yin-Junk-Room, under for d2rloader/RedPortalOriginTown. build.py verifies the release SHA-256 before extending it.

The resurrection handler previously selected the town of the current level's act. The extension reads the existing traveller record under the plugin's shared lock. It requires the current game, session generation, player ID, matching map or its paired Warden room, and a valid town. Otherwise execution resumes the original town calculation. A successful match uses the game's original resurrection warp and coordinate selection. If the loader declines this hook, the plugin warns and continues providing its existing portal functionality.

For a town portal, the existing act checks still apply. The level comparison now also accepts the paired Warden room for the recorded map. The mod uses odd map IDs 175–293 followed by their Warden rooms. No new state, settings or save format are introduced.

## Build and verification

Run on x86-64 Linux with Python 3, GNU binutils and g++. The test requires the captured build-95032 executable text section starting at RVA 0x1000.

```sh
python build.py /path/to/1.2.3/RedPortalOriginTown.dll RedPortalOriginTown.dll
as --64 routes.s -o routes.o
ld -T layout.ld routes.o -o routes.elf
g++ -std=c++20 -O2 test.cpp -o test
./test RedPortalOriginTown.dll /path/to/D2RLoader-95032-text.bin "$(nm routes.elf | awk '/ T resurrect$/{print $1}')"
```

The test executes the release machine code with substituted game and lock functions. It checks all five towns across 60 map-room pairs, native fallback, distinct players and epochs, and the original versus paired-room route comparison. The input trace independently recorded four resurrections from level 217 to Harrogath with town 1 in the traveller record. No Warden traversal appeared in the trace. A live game or LAN run has not been performed.

Extract the release ZIP in the game directory on each peer. Replace mods/VanillaDeluxe/d2rloader/plugins/RedPortalOriginTown.dll and restart. No data compilation is needed. Release DLL SHA-256 is 3d9a1a8e01f5c727baa16377b4790da9da4ad3a17246e397ce38ac29041bbd57.
