"""Reproduce the deployed quiet build with the December item catalog."""
import argparse
import csv
import hashlib
from pathlib import Path
import struct

SOURCE_SHA256 = "3549a1543f92d836b99db6b493b47ef7cceaffdef3bd65dd49c4578d392fa503"

def build(source, catalog):
    image = bytearray(source.read_bytes())
    if hashlib.sha256(image).hexdigest() != SOURCE_SHA256:
        raise ValueError("Expected the deployed 0.1.6-test quiet build")
    sizes = {}
    for row in csv.DictReader(catalog.open(), delimiter="\t"):
        code = int.from_bytes(row["code"].encode("ascii").ljust(4, b" "), "little")
        assert code not in sizes
        sizes[code] = (int(row["width"]), int(row["height"]))
    table = b"".join(struct.pack("<IBB2x", code, *sizes[code]) for code in sorted(sizes))
    pe = struct.unpack_from("<I", image, 60)[0]
    opt = pe + 24
    count, = struct.unpack_from("<H", image, pe + 6)
    opt_size, = struct.unpack_from("<H", image, pe + 20)
    section = opt + opt_size + 40 * count
    assert section + 40 <= 0x400 and not any(image[section:section+40])
    rva = struct.unpack_from("<I", image, opt + 56)[0]
    assert len(image) % 512 == 0 and rva % 4096 == 0
    disk_size = (len(table) + 511) & ~511
    struct.pack_into("<8sIIIIIIHHI", image, section, b".sizes", len(table), rva,
                     disk_size, len(image), 0, 0, 0, 0, 0x40000040)
    struct.pack_into("<H", image, pe + 6, count + 1)
    struct.pack_into("<I", image, opt + 56, rva + ((len(table) + 4095) & ~4095))
    data_size, = struct.unpack_from("<I", image, opt + 8)
    struct.pack_into("<I", image, opt + 8, data_size + disk_size)
    # collect and findAnchor each inline the same bounded binary search.
    for load, compare, address in [(0x158e, 0x15bf, 0x1594), (0x6a1d, 0x6a4f, 0x6a23)]:
        for instruction, prefix in [(load, b"\x41\xbb"), (compare, b"\x41\x81\xfa")]:
            off = instruction - 0x1000 + 0x400
            assert image[off:off+len(prefix)+4] == prefix + struct.pack("<I", 838)
            struct.pack_into("<I", image, off + len(prefix), len(sizes))
        off = address - 0x1000 + 0x400 + 3
        assert address + 7 + struct.unpack_from("<i", image, off)[0] == 0x38000
        struct.pack_into("<i", image, off, rva - address - 7)
    image = image.replace(b"0.1.6-test", b"0.1.7-mods")
    return image + table.ljust(disk_size, b"\0")

if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    for arg in ("source", "catalog", "output"):
        parser.add_argument(arg, type=Path)
    args = parser.parse_args()
    args.output.write_bytes(build(args.source, args.catalog))
