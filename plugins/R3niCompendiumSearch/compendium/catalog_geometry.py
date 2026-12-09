"""Recalculate the dimensions of native D2R catalogue widgets and search resources."""
import argparse
import hashlib
import json
import math
import re
import struct
from functools import lru_cache
from pathlib import Path

from PIL import ImageFont

BASE_DLL = "ae83f08d7f0153497391810d9cfc65490343bbfa523451e36f3b39c365814712"
FONT = "/usr/share/fonts/truetype/dejavu/DejaVuSerif.ttf"
PREFIX = b'{"fields":{"rect":{"x":0,"y":0'
SUFFIX = re.compile(rb'\x00(,"width":2220,"height":\d+}},"children":)')


@lru_cache(maxsize=32)
def face(size):
    return ImageFont.truetype(FONT, round(size * 1.32))


@lru_cache(maxsize=65536)
def width(word, size):
    return face(size).getlength(word)


@lru_cache(maxsize=131072)
def text_height(text, box_width, size):
    limit = (box_width - 8) * 0.94
    lines = 0
    for line in re.sub(r"ÿc.", "", text).split("\n"):
        lines += 1
        used = 0
        for word in line.split():
            w = width(word, size)
            sep = width(" ", size) if used else 0
            if used and used + sep + w > limit:
                lines += 1
                used = 0
                sep = 0
            if w > limit:
                extra = math.ceil(w / limit) - 1
                lines += extra
                w -= extra * limit
            used += sep + w
    return lines * math.ceil(size * 1.73) + 8


def values(ref, strings):
    row = strings.get(ref.removeprefix("@").removeprefix("d2r:"), {})
    return {k: v for k, v in row.items() if k not in ("id", "Key")} or {"enUS": ref}


def reflow(card, strings):
    nodes = {w["name"]: w for w in card["children"]}
    a, b = nodes.get("a"), nodes.get("b")
    if a and b:
        left = values(a["fields"]["text"], strings)
        right = values(b["fields"]["text"], strings)
        def flat(s):
            return "".join(s.split()).casefold()
        if all(flat(left.get(lang, left.get("enUS", ""))).endswith(flat(text))
               for lang, text in right.items()):
            ar = a["fields"]["rect"]
            br = b["fields"]["rect"]
            ar["width"] = br["x"] + br["width"] - ar["x"]
            card["children"].remove(b)
    bottom = 0
    shift = 0
    # Some results contain an additional caption after the separator.
    for child in sorted(card["children"], key=lambda w: w["name"] != "title"):
        if child["name"] == "Separator":
            continue
        fields = child["fields"]
        rect = fields["rect"]
        if child["name"] != "title":
            rect["y"] += shift
        if "text" in fields:
            size = fields.get("style", {}).get("pointSize", 32)
            rect["height"] = max(text_height(t, rect["width"], size)
                                 for t in set(values(fields["text"], strings).values()))
            if child["name"] == "title":
                shift = max(0, rect["y"] + rect["height"] + 8 - 81)
        bottom = max(bottom, rect["y"] + rect["height"])
    sep = nodes["Separator"]["fields"]["rect"]
    sep["y"] = bottom + 24
    height = sep["y"] + sep["height"] + 20
    card["fields"]["rect"]["height"] = height
    return height


def resources(data):
    for match in SUFFIX.finditer(data):
        start = match.start(1)
        end = data.index(0, match.end())
        yield start, end, json.loads(PREFIX + data[start:end])


def patch_search(data, strings):
    if hashlib.sha256(data).hexdigest() != BASE_DLL:
        raise ValueError("Unexpected search DLL version")
    result = bytearray(data)
    pe = struct.unpack_from("<I", data, 60)[0]
    count = struct.unpack_from("<H", data, pe + 6)[0]
    optional = pe + 24
    image_base = struct.unpack_from("<Q", data, optional + 24)[0]
    sections = optional + struct.unpack_from("<H", data, pe + 20)[0]
    regions = []
    for i in range(count):
        pos = sections + i * 40
        name = data[pos:pos + 8].rstrip(b"\0")
        _, va, length, offset = struct.unpack_from("<IIII", data, pos + 8)
        if name in (b".rdata", b".vdcards", b".vaspear", b".vdadre"):
            regions.append((offset, offset + length, image_base + va))
    heights = {}
    seen = set()
    for start, end, card in resources(data):
        a, _, va = next(region for region in regions if region[0] <= start < region[1])
        old = card["fields"]["rect"]["height"]
        new = reflow(card, strings)
        encoded = json.dumps(card, ensure_ascii=False, separators=(",", ":")).encode()
        # The widget parser accepts integral JSON numbers for either float type.
        encoded = encoded.replace(b'"leading":1.0', b'"leading":1').replace(b'"kerning":1.0', b'"kerning":1')
        assert encoded.startswith(PREFIX)
        suffix = encoded[len(PREFIX):]
        if len(suffix) > end - start:
            raise ValueError(f"Too little resource space at {start:#x}")
        result[start:end] = suffix.ljust(end - start, b"\0")
        heights[va + start - a] = (old, new)
    for begin, end, _ in regions:
        for pos in range(begin, end - 16, 8):
            addr = struct.unpack_from("<Q", data, pos)[0]
            if addr not in heights:
                continue
            old, new = heights[addr]
            if struct.unpack_from("<Q", data, pos + 8)[0] != old:
                raise ValueError(f"Unexpected result template at {pos:#x}")
            struct.pack_into("<I", result, pos + 8, new)
            seen.add(addr)
    if len(heights) != 1283 or seen != heights.keys():
        raise ValueError("Incomplete result template coverage")
    return bytes(result)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path)
    parser.add_argument("strings", type=Path, help="Patched data/local/lng/strings directory")
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    rows = {}
    for filename in ("item-modifiers.json", "ui.json", "item-names.json"):
        for row in json.loads((args.strings / filename).read_text(encoding="utf-8-sig")):
            rows[row["Key"]] = row
    args.output.write_bytes(patch_search(args.input.read_bytes(), rows))


if __name__ == "__main__":
    main()
