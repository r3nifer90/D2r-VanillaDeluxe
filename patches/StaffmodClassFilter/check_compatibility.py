"""Check build-95032 staffmod writes against Dual Daggers and EnemySkills.

Run with a staffmod JSON path. Optional additional arguments are neighbouring
D2RLoader patch JSONs from the same installation. No game process is required.
"""
import json
import re
import sys
from pathlib import Path

# Dual Daggers 1.1.1's three combat dispatch slots each require 14 free bytes.
DAGGER_SLOTS = (0x3ED5C0, 0x3ED600, 0x3ED620)


def ranges(path):
    for row in json.loads(path.read_text(encoding="utf-8-sig"))["patches"]:
        start = int(str(row["rva"]), 0)
        expected = bytes.fromhex(row["expected"])
        if not expected:
            raise ValueError(f"{path}: missing expected bytes at {start:#x}")
        yield range(start, start + len(expected))


def check(patch, others):
    writes = {offset for span in ranges(patch) for offset in span}
    conflicts = []
    def check_range(label, span):
        if any(addr in writes for addr in span):
            conflicts.append(f"{label} at {span.start:#x}..{span.stop-1:#x}")
    for start in DAGGER_SLOTS:
        check_range("Dual Daggers", range(start, start + 14))
    # Amazon Jab Tempo has an 84-byte routine preceding the end of this
    # shared padding range. A previous staffmod release claimed its first word.
    check_range("Amazon Jab Tempo", range(0xA169A0, 0xA169A0 + 84))
    for other in others:
        for span in ranges(other):
            check_range(other.name, span)
    source = Path(__file__).resolve().parents[2] / "plugins/EnemySkills/base-1.2.4"
    checks = 0
    for contract in sorted(source.glob("*contract*.inc")):
        for values, start in re.findall(
            r"\[\]\s*=\s*\{([^}]*)\}\s*;\s*if\(!Check\((0x[0-9a-fA-F]+),",
            contract.read_text()
        ):
            size = len(bytes(int(v.strip(), 0) for v in values.split(",") if v.strip()))
            address = int(start, 0)
            check_range(contract.name, range(address, address + size))
            checks += 1
    if not checks:
        raise ValueError("No EnemySkills native checks found")
    if conflicts:
        raise SystemExit("\n".join(conflicts))
    print(f"Checked 3 Dual Daggers slots, {checks} EnemySkills checks and {len(others)} adjacent patch files.")


if __name__ == "__main__":
    check(Path(sys.argv[1]), [Path(arg) for arg in sys.argv[2:]])
