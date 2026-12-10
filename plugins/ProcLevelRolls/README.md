# ProcLevelRolls

## 0.1.15-spell-items

D2R build 95032 and D2RLoader 1.3.1-beta. Unique items can roll levels for the VanillaDeluxe On Spells property (stat 304). Magefist and both saved aliases roll level 15–20 Fire Ball with an 8% chance. Eye of the Allfather uses its existing Twister variant at level 45–50 with a 20% chance. The plugin reads configs/ProcLevelRolls.ini and supports the legacy copy in plugins/.

Build with Python 3 and ziglang 0.13.0 by running python build.py. The release DLL has SHA-256 74c7024890d4630ad304f2c9e32a47f429b6bd548e4327aeb5e91eb86fcdf94d. Install the item data and DLLs from the matching package on the host and clients and run d2rl compile VanillaDeluxe. The On Spells runtime requires Spell Procs 0.3.13-spell.

Verified PE layout, loader exports, ABI resource and eight core compatibility checks against the reference DLL. Verified both unique item tables and their existing aliases. Live game and LAN testing pending.
