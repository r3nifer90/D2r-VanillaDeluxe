# Staffmod Class Filter

Native D2RLoader patch for VanillaDeluxe, D2R build 95032 and D2RLoader 1.3.1-beta. The patch controls class-specific skill bonuses on generated items, including Shield Throw on scepters and Paladin shields. The Shield Throw itemtypes tables are distributed in its original balance patch.

## 2026-12-09 compatibility correction

The earlier Shield Throw selector occupied two 14-byte slots reserved by Assassin Dual Daggers 1.1.1. The loader applies this JSON before Dual Daggers registers its combat modifications. Moving the selector preserves the three reservations and the expected-byte validation of both components. The relocated selector is assembled at 0xA169A0 and ends before 0xA16A10. The rebalance, recipe, UI and combat DLLs are independent of this correction.

With the game closed, overwrite the JSON in `mods/VanillaDeluxe/d2rloader/patches/` on each computer playing the mod. Restart the loader. No data-table compilation is needed when installing this correction over the Shield Throw pointmod patch.

## Regression check

Run from the repository root using Python 3.

```sh
python patches/StaffmodClassFilter/check_compatibility.py patches/StaffmodClassFilter/r3ni-staffmod-class-filter-95032.json
```

Append other installed patch JSONs with expected-byte ranges to check for collisions with them. The check always includes the three Dual Daggers reservations and the EnemySkills native signature ranges in this repository. An archived Shield Throw JSON from before the correction makes the same check fail on two reservations.

Offline validation on build 95032 covered all expected bytes, the original failing case, 16 neighbouring patches, 149 EnemySkills signature ranges, and 810 normal/legacy selector and eligibility cases across both table banks. Combat, visual skill effects and LAN were not exercised in a running client.
