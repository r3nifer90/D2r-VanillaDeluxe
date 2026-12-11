"""Build the 95032 sorceress update using the production 0.3.10-burst DLL."""
import hashlib
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

BASE_SHA = 'd5a503a835ca0de843b7e9f0c328b5ec81e4eb29346017f54f8144b41006343a'
EXT = 0x24b000
TABLE = EXT + 0x200

def build(source, destination):
    image = bytearray(source.read_bytes())
    if hashlib.sha256(image).hexdigest() != BASE_SHA:
        raise ValueError('Expected the production 0.3.10-burst DLL with the Amazon update')
    pe = struct.unpack_from('<I', image, 60)[0]
    sections = pe + 24 + struct.unpack_from('<H', image, pe+20)[0]
    def u32(offset, value):
        struct.pack_into('<I', image, offset, value)
    def code(rva):
        return rva - 0x1000 + 0x400
    def branch(at, target, span):
        pos = code(at)
        image[pos:pos+span] = b'\xe9' + struct.pack('<i', target-at-5) + b'\x90'*(span-5)
    def redirect(at, old, new):
        off = code(at)+3
        assert at+7+struct.unpack_from('<i',image,off)[0] == old
        struct.pack_into('<i',image,off,new-at-7)
    labels = dict(allow=0x7452, deny=0x7428, amazon_and_original=0x9e60,
                  encoded=0x7a85, decoded_event=0x914a, decoded_visual=0x5c52, queued=0x7b06, create_server=0x9499,
                  visual_payload=0x9162, create_client=0x9d72)
    with tempfile.TemporaryDirectory() as temp:
        tmp=Path(temp)
        subprocess.run(['as','--64',Path(__file__).with_name('sorc_affixes.s'),'-o',tmp/'obj'], check=True)
        subprocess.run(['ld','-Ttext',hex(EXT),'-e','gate',*[f'--defsym={k}={v}' for k,v in labels.items()],
                        tmp/'obj','-o',tmp/'elf'],check=True)
        subprocess.run(['objcopy','-O','binary','-j','.text',tmp/'elf',tmp/'bin'],check=True)
        helpers=(tmp/'bin').read_bytes()
        symbols={line.split()[2]:int(line.split()[0],16) for line in
                 subprocess.check_output(['nm',tmp/'elf'],text=True).splitlines() if len(line.split())==3}
    assert len(helpers)<=TABLE-EXT
    table = bytes(image[0xa350:0xa350+240])+struct.pack('<6I',38,56,1,49,98,0)
    payload=helpers.ljust(TABLE-EXT,b'\0')+table
    rawsize=(len(payload)+511)&~511
    struct.pack_into('<8sIIIIIIHHI',image,sections+6*40,b'.sorc',len(payload),EXT,
                     rawsize,len(image),0,0,0,0,0x60000020)
    struct.pack_into('<H',image,pe+6,7)
    u32(pe+24+56,EXT+4096)
    u32(pe+24+4,0x9000+rawsize)
    image.extend(payload.ljust(rawsize,b'\0'))
    # All eight users of the shared skill/missile map, including the visual path.
    for at in (0x3408,0x5db8,0x6174,0x73d5,0x741a,0x79c2,0x97eb,0x9b21):
        bias=16 if at in (0x6174,0x73d5,0x79c2) else 0
        redirect(at,0xaf50+bias,TABLE+bias)
    for at in (0x618b,0x73e8,0x79d8,0x9808):
        assert image[code(at)+3]==21
        image[code(at)+3]=23
    u32(code(0x3434)+3,280)
    image[code(0x5c5e)+3]=21
    branch(0x73d0,symbols['gate'],5)
    branch(0x7a7e,symbols['encode_clone'],7)
    branch(0x5c4d,symbols['decode_visual'],5)
    branch(0x9143,symbols['decode_event'],7)
    branch(0x7b01,symbols['remember_bolt'],5)
    branch(0x9493,symbols['replay_bolt'],6)
    branch(0x9159,symbols['queue_bolt_visual'],9)
    branch(0x9d6c,symbols['draw_bolt'],6)
    # Room after the old visibility flags is padding. Clear the two new flags
    # alongside the last four old flags on unload and when switching characters.
    for at in (0x59cc,0x8712):
        pos=code(at)
        start=code(at-21)
        end=pos+7
        dest=0x217190
        clear=b'\xc7\x05'+struct.pack('<i',dest-(at-21+10))+bytes(4)
        clear+=b'\x66\xc7\x05'+struct.pack('<i',dest+4-(at-21+10+9))+bytes(2)
        image[start:end]=clear.ljust(end-start,b'\x90')
    # The former 20 dwords end exactly where the queue lock begins.
    new_cache=0x2471d0
    u32(sections+2*40+8,new_cache+22*4-0xc000)
    for at in (0x8731,0x9880):
        redirect(at,0x212110,new_cache)
    # Keep the loader manifest and log messages in sync.
    assert image.count(b'0.3.10-burst')>=3
    image=image.replace(b'0.3.10-burst',b'0.3.11-burst')
    destination.write_bytes(image)

if __name__=='__main__':
    build(Path(sys.argv[1]),Path(sys.argv[2]))
