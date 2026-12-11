"""Reproduce the 95032 SpellProcs arrow update from the exact 0.3.13 release."""
import hashlib
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

BASE = '226ba9b21fee62b1a48661d56477348c635386fa4897c199bb608a5de857df75'
START = 0x24b140
SYMBOLS = dict(old_rules=0x24b000, check_item_stat=0x7452, reject_pair=0x7428,
               old_encode=0x24b03d, queue_timer=0x7a85, old_visual=0x24b05a,
               visual_index=0x5c52, old_event=0x24b083, event_index=0x914a)

def assemble():
    with tempfile.TemporaryDirectory() as temp:
        obj = Path(temp) / 'arrows.o'
        binary = Path(temp) / 'arrows.bin'
        subprocess.run(['as', '--64', Path(__file__).with_name('arrows.S'), '-o', obj], check=True)
        args = ['ld', '-m', 'elf_x86_64', '--oformat=binary', '-Ttext', hex(START), '-e', 'arrows']
        args.extend(f'--defsym={key}={hex(value)}' for key, value in SYMBOLS.items())
        subprocess.run([*args, obj, '-o', binary], check=True)
        labels = {}
        for line in subprocess.check_output(['nm', '-g', '--defined-only', obj], text=True).splitlines():
            offset, _, name = line.split()
            labels[name] = START + int(offset, 16)
        return binary.read_bytes(), labels

def build(source):
    if hashlib.sha256(source).hexdigest() != BASE:
        raise ValueError('Expected SpellProcs 0.3.13-spell startup fix, build 95032')
    image = bytearray(source)
    # Grow the trailing 22 DWORD visual IDs to 24 within the same PE page.
    size_field = image.index(b'.data\0\0\0') + 8
    if struct.unpack_from('<I', image, size_field)[0] != 0x23b228:
        raise ValueError('Unexpected visual ID storage')
    struct.pack_into('<I', image, size_field, 0x23b230)
    code, labels = assemble()
    if len(code) > 0xc0 or any(image[0xb940:0xba00]) or any(image[0xbb08:0xbb20]):
        raise ValueError('Unexpected .sorc layout')
    image[0xb940:0xb940+len(code)] = code
    for site, name in [(0x73d0,'arrows'), (0x7a7e,'encode_timer'),
                       (0x5c4d,'decode_visual'), (0x9143,'decode_event')]:
        struct.pack_into('<Bi', image, site-0xc00, 0xe9, labels[name]-site-5)

    # Paired scans require an even count. Pad with an unreachable skill/missile.
    struct.pack_into('<6I', image, 0xbb08, 22, 86, 1, 0xffffffff, 0xffffffff, 1)
    for site in [0x618b,0x73e8,0x79d8,0x9808]:
        image[site-0xc00+3] = 25
    struct.pack_into('<I', image, 0x3434-0xc00+3, 16+24*12)
    image[0x5c5e-0xc00+3] = 23
    # Clear all four final bytes (20..23) of the per-frame visual map.
    # Replace the last word clear and preceding dword clear with one qword clear.
    for site in [0x59b7,0x86fd]:
        offset = site-0xc00
        clear = b'\x48\xc7\x05' + struct.pack('<iI', 0x217190-site-11, 0)
        image[offset:offset+19] = clear.ljust(19,b'\x90')
    return image.replace(b'0.3.13-spell',b'0.3.15-spell')

if __name__ == '__main__':
    output = build(Path(sys.argv[1]).read_bytes())
    Path(sys.argv[2]).write_bytes(output)
    print(hashlib.sha256(output).hexdigest())
