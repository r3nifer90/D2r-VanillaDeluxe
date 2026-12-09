# Staffmod Class Filter

Native D2RLoader patch for VanillaDeluxe on D2R build 95032 with D2RLoader 1.3.1-beta. It selects class-specific skill bonuses for equipment, including Shield Throw on scepters and Paladin shields. The original Shield Throw release supplies the itemtypes tables.

## December 9 compatibility corrections

The first Shield Throw release occupied two of Assassin Dual Daggers 1.1.1's three combat slots. Moving the selector to 0xA169A0 solved that conflict but placed it inside the enabled Amazon Jab Tempo patch. The 19:12 log shows Jab applying before the staffmod filter. Replaying that order reproduces the failure at staffmod operation 214.

This revision compacts the class dispatch and splits the legacy roll routine across slots used by the staffmod patch in the 19:00 session. Every checked byte and its expected input belong to that previously loaded patch. The new JSON omits all writes touching the three Dual Daggers slots and does not access the Jab routine. The previously released tables, pointmod roll rules and item categories are preserved.

Install the JSON in `mods/VanillaDeluxe/d2rloader/patches/` on the host and all clients with the game closed, then restart D2RLoader. This correction over the Shield Throw release needs no table compilation.

## Verification

Run the compatibility check on the distributed JSON. Additional arguments check surrounding patch files in the same install.

```sh
python patches/StaffmodClassFilter/check_compatibility.py patches/StaffmodClassFilter/r3ni-staffmod-class-filter-95032.json
```

For a startup regression, pass the build 95032 text dump (starting at RVA 0x1000), the full loader log and one JSON per active memory patch, including global patches. Inputs match the log by patch name and operation count where logged.

```sh
python patches/StaffmodClassFilter/replay_startup.py build-95032-text.bin d2rloader.log mod-patches/*.json global-patches/*.json
```

The replay uses captured bytes for staffmods and the three dagger reservations. At other addresses it starts from the first declared expected value. It applies the JSON writes in startup order and checks the dagger reservations at the plugin's position in the log. It does not run other DLLs or launch the game.

The December 9 fixtures reproduced both previous failures and passed for the new JSON with all 23 active memory patches. Separate checks covered 149 EnemySkills signature ranges, the selector branches in both data table banks and the resulting six tier-four scepter outcomes. In-game combat and LAN were not exercised in this environment.

The modified routines are in `selectors.S`. Assemble with GNU binutils for x86-64. The linker rejects any section that exceeds its allotted span.

```sh
as --64 -o selectors.o selectors.S
ld -T layout.ld -o selectors.elf selectors.o
```
