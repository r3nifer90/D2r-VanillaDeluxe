"""Replay JSON writes in log order and verify the mapped staffmod and dagger bytes."""
import argparse
import json
import re
from pathlib import Path

from check_compatibility import DAGGER_SLOTS

ENTRY = re.compile(r"\[(PATCH|ERROR)\]\s+(.+?) \[(?:mod|global)\] — (.*)")
DAGGERS = re.compile(r"\[(?:PLUGIN|ERROR)\]\s+VanillaDeluxe Assassin Dual Daggers\b")
TEXT_RVA = 0x1000


def replay(text, log, files):
    patches = {}
    for path in files:
        patch = json.loads(path.read_text(encoding="utf-8-sig"))
        name = patch["name"]
        if name in patches:
            raise ValueError(f"Duplicate input for {name}")
        patches[name] = patch
    # Verify the filter and dagger reservations against the supplied text dump.
    # For unrelated game/data locations use the first patch's declared input.
    # Every later read sees all earlier writes in loader order.
    name_filter = "VanillaDeluxe Staffmod Class Filter [95032]"
    memory = {}
    def seed(rva, size):
        start = rva - TEXT_RVA
        if start < 0 or start + size > len(text):
            raise ValueError(f"Missing captured code at {rva:#x}")
        memory.update(enumerate(text[start:start + size], rva))
    for row in patches[name_filter]["patches"]:
        seed(int(row["rva"], 0), len(bytes.fromhex(row["expected"])))
    for rva in DAGGER_SLOTS:
        seed(rva, 14)
    applied = []
    checked_slots = False
    for line in log.splitlines():
        if DAGGERS.search(line):
            for rva in DAGGER_SLOTS:
                if bytes(memory[rva + i] for i in range(14)) != bytes([0xcc])*14:
                    raise ValueError(f"Dual Daggers combat slot {rva:#x} is occupied")
            checked_slots = True
        match = ENTRY.search(line)
        if not match:
            continue
        kind, name, status = match.groups()
        if kind == "ERROR" and "Patch application failed" not in status:
            continue
        rows = patches[name]["patches"]
        count = re.search(r"(\d+) changes?", status)
        if count and len(rows) != int(count[1]):
            raise ValueError(f"{name}: wrong input revision for log")
        for index, row in enumerate(rows, 1):
            rva = int(row["rva"], 0)
            expected = bytes.fromhex(row["expected"])
            if row["op"] == "bytes":
                value = bytes.fromhex(row["bytes"])
            else:
                width = {"write-u8": 1, "write-u16": 2, "write-u32": 4, "write-u64": 8}[row["op"]]
                value = int(str(row["value"]), 0).to_bytes(width, "little")
            if len(expected) != len(value):
                raise ValueError(f"{name}: mismatched field lengths at {rva:#x}")
            actual = bytes(memory.get(rva+i, byte) for i, byte in enumerate(expected))
            if actual != expected:
                raise ValueError(f"{name}: patch {index}, RVA {rva:#x}, expected {expected.hex()}, found {actual.hex()}")
            memory.update(enumerate(value, rva))
        applied.append(name)
    if not checked_slots or set(applied) != set(patches) or len(applied) != len(patches):
        raise ValueError("Incomplete log or patch set")
    return len(applied)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("text", type=Path)
    parser.add_argument("log", type=Path)
    parser.add_argument("patches", nargs="+", type=Path)
    args = parser.parse_args()
    count = replay(args.text.read_bytes(), args.log.read_text(encoding="utf-8-sig"), args.patches)
    print(f"{count} JSON patches replayed; all three Dual Daggers combat slots passed.")
