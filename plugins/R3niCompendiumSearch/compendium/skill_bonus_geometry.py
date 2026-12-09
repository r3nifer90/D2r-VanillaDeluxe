"""Fit the six skill-bonus cards in the December 9 Ancient jewel catalogue."""
import hashlib
import json
from pathlib import Path
import sys
from catalog_geometry import PREFIX, resources, text_height, values

KEYS = {f"R3LIB_U{n}_a" for n in (23, 41, 258, 283, 338, 414)}


def resize(card, strings):
    widgets = {w["name"]: w["fields"] for w in card.get("children", [])}
    affixes = widgets.get("a", {})
    ref = affixes.get("text", "").removeprefix("@").removeprefix("d2r:")
    if ref not in KEYS:
        return None
    r = affixes["rect"]
    r["height"] = max(text_height(t, r["width"], affixes["style"]["pointSize"])
                      for t in values(ref, strings).values())
    if r["y"] + r["height"] + 24 > widgets["Separator"]["rect"]["y"]:
        raise ValueError(f"{ref} needs a larger card and stride")
    return ref


def patch_search(data, strings):
    if hashlib.sha256(data).hexdigest() != "ad6a675b66a5720cad28989528bde1dcafe8d96c3a5542f841850038375cb031":
        raise ValueError("Requires the Ancient jewel catalogue release")
    output = bytearray(data)
    seen = []
    for start, end, card in resources(data):
        ref = resize(card, strings)
        if ref:
            seen.append(ref)
            raw = json.dumps(card, ensure_ascii=False, separators=(",", ":")).encode()
            if not raw.startswith(PREFIX) or len(raw) != len(PREFIX)+end-start:
                raise ValueError("Unexpected search resource length")
            output[start:end] = raw[len(PREFIX):]
    if sorted(seen) != sorted(KEYS):
        raise ValueError("Missing or repeated search card")
    return bytes(output)


if __name__ == "__main__":
    old, ui, new = map(Path, sys.argv[1:])
    strings = {r["Key"]: r for r in json.loads(ui.read_text(encoding="utf-8-sig"))}
    new.write_bytes(patch_search(old.read_bytes(), strings))
