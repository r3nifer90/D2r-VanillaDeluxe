"""Reproducible incremental update from the exact published Burst Shot DLL."""
import hashlib
from pathlib import Path
import struct
import subprocess as sp
import sys
import tempfile

BASE="15d569b402607a898dfe89f3bd5a15a6c99b88751f6d2f647fb21bd27579c7ed"
HERE=Path(__file__).resolve().parent
def check_image_layout(image):
    """Verify the on-disk sections and the contiguous mapped image before shipping."""
    pe=struct.unpack_from('<I',image,60)[0]
    opt=pe+24
    alignment,file_alignment=struct.unpack_from('<II',image,opt+32)
    image_size,headers_size=struct.unpack_from('<II',image,opt+56)
    count=struct.unpack_from('<H',image,pe+6)[0]
    table=opt+struct.unpack_from('<H',image,pe+20)[0]
    def align(value,unit):
        return (value+unit-1)//unit*unit
    if table+40*count>headers_size or headers_size%file_alignment:
        raise ValueError('Invalid PE section table')
    expected=align(headers_size,alignment)
    for index in range(count):
        name,size,rva,raw,offset=struct.unpack_from('<8s4I',image,table+40*index)
        if rva!=expected:
            raise ValueError(f'{name!r} starts at {rva:#x}; expected {expected:#x}')
        if raw and (offset<headers_size or offset%file_alignment or raw%file_alignment or offset+raw>len(image)):
            raise ValueError(f'Invalid on-disk section {name!r}')
        expected=align(rva+max(size,raw),alignment)
    if expected!=image_size:
        raise ValueError('Incorrect SizeOfImage')

def build(src,dst):
    b=bytearray(src.read_bytes())
    if hashlib.sha256(b).hexdigest()!=BASE: raise ValueError("Expected 0.3.11-burst for build 95032")
    pe=struct.unpack_from('<I',b,60)[0]
    table=pe+24+struct.unpack_from('<H',b,pe+20)[0]
    start=0x24c000
    with tempfile.TemporaryDirectory() as d:
        wd=Path(d)
        sp.run(['gcc','-c','-O2','-fpie','-fvisibility=hidden','-mabi=ms','-mno-red-zone','-fno-strict-aliasing','-fno-stack-protector','-ffreestanding','-fno-builtin','-fno-asynchronous-unwind-tables',HERE/'first_hit.c','-o',wd/'c.o'],check=True)
        sp.run(['as','--64',HERE/'first_hit.s','-o',wd/'asm.o'],check=True)
        (wd/'sections').write_text(f'SECTIONS {{ . = {start}; .text : {{ *(.text*) *(.rodata*) }} . = ALIGN(0x1000); state_start = .; .bss : {{ *(.bss*) }} }}')
        symbols=dict(tls_set_value=0xb250,enter_lock=0x9e20,leave_lock=0x9e30,cache_lock=0xc058,core_base=0xc048,is_spell=0x1e80,root_done=0x26a3,create_done=0x3595,remembered=0x1b4e,do_done=0x38de,hit_done=0x3b2e,remember_origin=0x1a50)
        sp.run(['ld','-T',wd/'sections',*[f'--defsym={k}={v}' for k,v in symbols.items()],wd/'c.o',wd/'asm.o','-o',wd/'elf'],check=True)
        sp.run(['objcopy','-O','binary','-j','.text',wd/'elf',wd/'text'],check=True)
        code=(wd/'text').read_bytes()
        sym={r[2]:int(r[0],16) for line in sp.check_output(['nm',wd/'elf'],text=True).splitlines() if len(r:=line.split())==3}
        size=int(sp.check_output(['size','-A',wd/'elf'],text=True).split('.bss')[1].split()[0])
    state=sym["state_start"]
    def branch(at,dest,n,call=False):
        r=at-0xc00
        b[r:r+n]=bytes([0xe8 if call else 0xe9])+struct.pack('<i',dest-at-5)+b'\x90'*(n-5)
    for at,name,n,call in [(0x269c,'root',7,False),(0x358f,'create',6,False),(0x1b48,'remember',6,False),(0x38d9,'restore_do',5,False),(0x3b29,'restore_hit',5,False),(0x3dee,'claim',5,True),(0x921d,'echo',5,True),(0x240f,'roll_affixes',6,True)]:
        branch(at,sym[name],n,call)
    for at in [0x61e5,0x9121,0x9d56]:branch(at,sym["untracked_scope"],6,True)
    for at in [0x1e67,0x58b7,0x66d7]:branch(at,sym['reset'],7,True)
    branch(0x26df,0x2705,6)
    branch(0x3714,0x375a,6)
    struct.pack_into('<I',b,0x3e08-0xc00+2,304)
    for at in [0x35df,0x3667,0x36d8]:
        assert b[at-0xc00:at-0xc00+3]==b'\x4c\x8d\x85'
        struct.pack_into('<i',b,at-0xc00+3,0x1d8)
    raw=(len(code)+511)&~511
    assert len(code)<state-start and table+9*40<=0x400
    struct.pack_into('<8sIIIIIIHHI',b,table+7*40,b'.spell',len(code),start,raw,len(b),0,0,0,0,0x60000020)
    struct.pack_into('<8sIIIIIIHHI',b,table+8*40,b'.casts',size,state,0,0,0,0,0,0,0xc0000080)
    struct.pack_into('<H',b,pe+6,9)
    struct.pack_into('<I',b,pe+24+56,(state+size+4095)&~4095)
    for off,inc in [(4,raw),(12,size)]:
        p=pe+24+off
        struct.pack_into('<I',b,p,struct.unpack_from('<I',b,p)[0]+inc)
    image=b.replace(b'0.3.11-burst',b'0.3.13-spell')+code.ljust(raw,b'\0')
    check_image_layout(image)
    dst.write_bytes(image)
    return sym
if __name__=='__main__':build(Path(sys.argv[1]),Path(sys.argv[2]))
