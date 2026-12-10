"""Reproduce the VanillaDeluxe extension from yinyin333333's release DLL."""
import hashlib
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

def build(source, output):
    data = bytearray(source.read_bytes())
    if hashlib.sha256(data).hexdigest() != 'c630680c40a41bc9738ded688ce332ebf5adda9a9cafa0585d2e806ca3bc0cd6':
        raise ValueError('Expected upstream 1.2.3')
    root = Path(__file__).resolve().parent
    with tempfile.TemporaryDirectory() as tmp:
        obj, elf, binary = [Path(tmp)/name for name in ('routes.o','routes.elf','routes.bin')]
        subprocess.run(['as','--64',root/'routes.s','-o',obj], check=True)
        subprocess.run(['ld','-T',root/'layout.ld',obj,'-o',elf], check=True)
        subprocess.run(['objcopy','-O','binary','-j','.text',elf,binary], check=True)
        symbols = {name:int(addr,16) for addr,_,name in (line.split() for line in subprocess.check_output(['nm',elf],text=True).splitlines())}
        code = binary.read_bytes()
    pe = struct.unpack_from('<I',data,60)[0]
    sections = pe+24+struct.unpack_from('<H',data,pe+20)[0]
    assert struct.unpack_from('<H',data,pe+6)[0] == 6 and sections+7*40 <= 0x400
    assert len(code) < 4096 and len(data)%512 == 0
    def redirect(rva, before, dest):
        off = rva-0x1000+0x400
        assert data[off:off+len(before)] == before
        data[off:off+len(before)] = b'\xe9'+struct.pack('<i',symbols[dest]-rva-5)+b'\x90'*(len(before)-5)
    redirect(0xb5b6,bytes.fromhex('40863d43ba0100'),'install_routes')
    redirect(0x8717,bytes.fromhex('488b8c24900000003bcd755d'),'warden')
    raw_size=(len(code)+511)&~511
    struct.pack_into('<8sIIIIIIHHI',data,sections+6*40,b'.routes',len(code),0x2c000,raw_size,len(data),0,0,0,0,0x60000020)
    struct.pack_into('<H',data,pe+6,7)
    struct.pack_into('<I',data,pe+24+56,0x2d000)
    size=struct.unpack_from('<I',data,pe+24+4)[0]
    struct.pack_into('<I',data,pe+24+4,size+raw_size)
    struct.pack_into('<I',data,pe+24+64,0)
    output.write_bytes(data+code.ljust(raw_size,b'\0'))
    return symbols
if __name__ == '__main__':
    build(Path(sys.argv[1]),Path(sys.argv[2]))
