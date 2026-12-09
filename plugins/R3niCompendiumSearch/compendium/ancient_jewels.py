"""Rebuild the compendium-only jewel icon and Cain description update."""
import argparse
import hashlib
import json
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile

from catalog_geometry import resources

BASE_DLL = "5a93a3dfefbddd696a587c75221576ec4f3529c535fd7b6ee2076e523e37763e"
MOD = "mods/VanillaDeluxe/"
DATA = MOD + "VanillaDeluxe.mpq/data/"
LAYOUT = DATA + "global/ui/layouts/r3libjewelshd.json"
LOCALIZATION = DATA + "local/lng/strings/ui.json"
DLL = MOD + "d2rloader/plugins/R3niCompendiumSearch.dll"
BASE_ICON = "items/misc/gem/perfect_diamond"
JEWELS = {
    18: "defenders_bile", 19: "guardians_thunder", 20: "protectors_frost",
    21: "defenders_fire", 22: "protectors_stone", 23: "guardians_light",
}


def icon_paths(unique_assets):
    entries = {name: tiers for row in unique_assets for name, tiers in row.items()}
    paths = {}
    for number, name in JEWELS.items():
        tiers = entries[name]
        asset = tiers["normal"]
        if set(tiers.values()) != {asset} or not asset.startswith("../misc/body_part/fragment_"):
            raise ValueError(f"Unexpected unique asset for {name}: {tiers}")
        paths[f"R3CMP8_Recipe{number}_title"] = "items/" + asset.removeprefix("../")
    if len(set(paths.values())) != len(JEWELS):
        raise ValueError("Expected six distinct unique icons")
    return paths


def compact(data):
    return json.dumps(data, ensure_ascii=False, separators=(",", ":")).encode()


def swap_icon(card, paths, seen):
    widgets = {w["name"]: w for w in card.get("children", [])}
    title = widgets.get("title", {}).get("fields", {}).get("text", "")
    key = title.removeprefix("@").removeprefix("d2r:")
    if key in paths:
        icon = widgets["Icon"]["fields"]
        if key in seen or icon["filename"] != BASE_ICON:
            raise ValueError(f"Unexpected source card: {key}")
        seen.add(key)
        icon["filename"] = paths[key]
        return paths[key]


def patch_layout(data, paths):
    root = json.loads(data)
    seen = set()

    def visit(widget):
        swap_icon(widget, paths, seen)
        for child in widget.get("children", []):
            visit(child)

    visit(root)
    if seen != paths.keys():
        raise ValueError("Incomplete browse catalogue")
    return compact(root)


def patch_search(data, paths):
    if hashlib.sha256(data).hexdigest() != BASE_DLL:
        raise ValueError("Requires the December 9 balance and compendium DLL")
    output = bytearray(data)
    seen = set()
    for start, end, card in resources(data):
        path = swap_icon(card, paths, seen)
        if path:
            suffix = data[start:end]
            if suffix.count(BASE_ICON.encode()) != 1:
                raise ValueError("Unexpected search widget")
            new = suffix.replace(BASE_ICON.encode(), path.encode()) + b"\0"
            stop = start + len(new)
            # These slots have spare bytes from the geometry generator.
            if any(data[end:stop]) or stop > len(data):
                raise ValueError("Search resource exceeds its slot")
            output[start:stop] = new
    if seen != paths.keys():
        raise ValueError("Incomplete search catalogue")
    return bytes(output)


def patch_cain(data):
    rows = json.loads(data)
    row, = [r for r in rows if r["Key"] == "cains_lucky_charm_a"]
    before = compact(row)
    for locale in row.keys() - {"Key", "id"}:
        text, sep, last = row[locale].rpartition("\n")
        expected = "Łącznie 256 kombinacji" if locale == "plPL" else "256 combinations in total"
        if not sep or last != expected:
            raise ValueError(f"Unexpected Cain description in {locale}")
        row[locale] = text
    if data.count(before) != 1:
        raise ValueError("Expected exactly one serialized Cain description")
    return data.replace(before, compact(row))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("balance_zip", type=Path)
    parser.add_argument("uniques_json", type=Path)
    parser.add_argument("output_zip", type=Path)
    args = parser.parse_args()
    paths = icon_paths(json.loads(args.uniques_json.read_text(encoding="utf-8-sig")))
    with ZipFile(args.balance_zip) as previous:
        files = {LAYOUT: patch_layout(previous.read(LAYOUT), paths),
                 LOCALIZATION: patch_cain(previous.read(LOCALIZATION)),
                 DLL: patch_search(previous.read(DLL), paths)}
    with ZipFile(args.output_zip, "x", ZIP_DEFLATED, compresslevel=9) as output:
        for name, content in files.items():
            output.writestr(name, content)
