"""Verify the linked build-95032 preview addresses survived PE section conversion."""
import struct
import subprocess
import sys

addresses = struct.pack("<QQ", 0x819860, 0x8198D1)
data = subprocess.check_output([
    "objdump", "-s", "-j", ".rdata", sys.argv[1]
], text=True)
# objdump emits up to four groups of hex followed by a printable column.
section = bytearray()
for line in data.splitlines():
    columns = line.split(maxsplit=1)
    if len(columns) == 2 and all(c in "0123456789abcdefABCDEF" for c in columns[0]):
        section.extend(bytes.fromhex(columns[1].split("  ", 1)[0]))
if addresses not in section:
    sys.exit("Missing initialized rare tooltip call-site table in release .rdata")
