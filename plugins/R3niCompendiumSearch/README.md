# R3ni Item Compendium Search

The VanillaDeluxe client plugin searches the item catalogue and displays native widgets. The v9 controller lives in `v9/Search.cpp`. The loader identifies the released binary as version 0.8.4. The catalogue revision below targets D2R build 95032 with D2RLoader 1.3.1.

## Catalogue revision of 2026-12-09

Browse pages and search results use the same height calculation for localized labels. The generator measures explicit and wrapped lines, reserves space for the title and icon, and places the separator below the tallest column. Where a second affix column repeats the end of the first column in all its translations, the first column uses the full width.

The deployed controller contains generated search resources from earlier releases, including Adreona's Revenge. This revision updates the serialized widgets and the corresponding result strides in that released controller. Reproducing it requires the previous DLL from `VanillaDeluxe_Adreonas_Revenge_Search_FIX_MODS.zip` and the three localized string tables from the 2026-12-09 balance and compendium patch. The executable section, loader API, plugin identifier and configuration are preserved.

## Reproducing the DLL

Use Python 3, Pillow 13.0.0, and the DejaVu Serif font at the path specified in `compendium/catalog_geometry.py`. Use a separate output path. The generator checks the input digest and the complete set of 1,283 templates before writing the output.

```sh
python compendium/catalog_geometry.py previous/R3niCompendiumSearch.dll mods/VanillaDeluxe/VanillaDeluxe.mpq/data/local/lng/strings release/R3niCompendiumSearch.dll
```

| File | SHA-256 |
| --- | --- |
| Previous DLL | ae83f08d7f0153497391810d9cfc65490343bbfa523451e36f3b39c365814712 |
| Updated DLL | 5a93a3dfefbddd696a587c75221576ec4f3529c535fd7b6ee2076e523e37763e |

## Installation and verification

Install the matching archive in the game directory on each participating computer. The DLL goes in `mods/VanillaDeluxe/d2rloader/plugins/`. It requires no additional configuration. For the balance tables in the same archive, run `d2rl compile VanillaDeluxe` in the D2RLoader console.

Offline validation covered the JSON records and their height strides, the unchanged executable section, the bounds of 2,483 browse cards and 1,283 search templates, the 130 distinct documented recipes, and the final ZIP. No running D2R client or LAN pair was available for visual testing.

## Ancient jewel icons and Cain's Lucky Charm (2026-12-09)

The six Ancient jewels use the per-unique inventory artwork registered in the
mod's `data/hd/items/uniques.json`. Both the Jewels tab and the embedded search
cards use those paths. The shared localized description of Cain's Lucky Charm
contains the skill and random-affix lines.

Rebuild the three-file UI archive with the same Python environment as above.
Use the deployed balance ZIP, the current mod's HD unique asset registry, and
a new output path.

```sh
python compendium/ancient_jewels.py VanillaDeluxe_Balans_i_Kompendium_95032_MODS.zip uniques.json VanillaDeluxe_Kompendium_Klejnoty_Starozytnych_FIX_MODS.zip
```

The input DLL digest is `5a93a3dfefbddd696a587c75221576ec4f3529c535fd7b6ee2076e523e37763e`.
The release DLL digest is `ad6a675b66a5720cad28989528bde1dcafe8d96c3a5542f841850038375cb031`.
Install over the balance patch on each client and restart the game.
Offline checks compared all 25 browse cards, 1,283 search templates, the DLL
executable section and all 13 Cain translations, and reopened the final ZIP.
In-game rendering and LAN were not exercised.

## Six unique skill-bonus cards (build 95032)

The skill-bonus update extends the Ancient jewel release. Six embedded search cards and their twelve browse entries receive space for the new affix line. Search identities, card strides and the executable code stay the same. The generator sizes the field using all thirteen localizations and checks clearance above each separator.

```sh
python compendium/skill_bonus_geometry.py previous/R3niCompendiumSearch.dll updated/ui.json R3niCompendiumSearch.dll
```

Install the balance ZIP on both peers. It includes the corresponding localized strings and browse layouts. Release DLL SHA-256: `5ba999467c6cec52142c6335530d4ca7fca2c4a02c6d6521caca0248dd91b13f`. The package was checked offline.
