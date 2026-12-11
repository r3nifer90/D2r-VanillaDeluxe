"""Execute the built x86-64 selector and burst queue with a simulated game clock."""
import ctypes as C
import mmap
import struct
import sys
from pathlib import Path

dll=Path(sys.argv[1]).read_bytes()
pe=struct.unpack_from('<I',dll,60)[0]
count=struct.unpack_from('<H',dll,pe+6)[0]
table=pe+24+struct.unpack_from('<H',dll,pe+20)[0]
mem=mmap.mmap(-1,0x250000,prot=7)
addr=C.addressof(C.c_char.from_buffer(mem))
def put(rva,data):
    mem[rva:rva+len(data)]=data
for i in range(count):
    _,_,rva,n,off=struct.unpack_from('<8sIIII',dll,table+40*i)
    put(rva,dll[off:off+n])
def jump(site,target):
    put(site,b'\xe9'+struct.pack('<i',target-site-5))
def fn(offset,*args):
    return C.CFUNCTYPE(C.c_int,*args)(addr+offset)
# Invoke the real selector with the same locals/registers as SpellProcs.
start=0x248600
wrap=bytes.fromhex('554889e54883ec208955e089f889f1')
put(start,wrap);jump(start+len(wrap),0x73d0)
put(0x7452,bytes.fromhex('b801000000c9c3'));put(0x7428,bytes.fromhex('31c0c9c3'))
allowed=fn(start,C.c_int,C.c_int,C.c_int)
root=0x24b200
for i in range(20):
    skill,missile,burst_only=struct.unpack_from('<III',mem,root+i*12)
    assert bool(allowed(skill,missile,459))==(not burst_only)
    assert allowed(skill,missile,467)
assert [allowed(49,98,x) for x in (459,467)]==[1,0]
assert [allowed(38,56,x) for x in (459,467)]==[0,1]
for skill,missile in [(49,56),(38,98),(999,56),(53,98)]:
    assert not any(allowed(skill,missile,x) for x in (459,467))
assert allowed(15,38,459) and allowed(25,43,459)
# Run the actual enqueue + dispatch loops in a single-threaded game fixture.
for r in (0x9e20,0x9e30):put(r,b'\xc3')
put(0x1330,bytes.fromhex('c70207000000b801000000c3'))
frame=C.c_uint32(0)
put(0x15d0,b'\x48\xb8'+struct.pack('<Q',C.addressof(frame))+bytes.fromhex('8b00c3'))
seen=[]
@C.CFUNCTYPE(None,C.c_void_p)
def record(event):
    e=C.string_at(event,48)
    seen.append((frame.value,struct.unpack_from('<I',e,24)[0],e[47]))
# Tail-call the SysV recorder, saving the Win64 nonvolatile registers it may change.
import tempfile,subprocess
with tempfile.TemporaryDirectory() as work:
    so=Path(work)/'mock.so'; src=Path(work)/'mock.c'
    src.write_text('typedef void (*cb)(void*); cb listener; __attribute__((ms_abi)) void emit(void *g,void *e){listener(e);}\n'
                   '__attribute__((ms_abi)) void dummy(void){}\n'
                   'int fan(void*fn,void*p,void*out,int side){return ((int(__attribute__((ms_abi)) *)(void*,void*,int))fn)(p,out,side); }\n'
                   'void queue(void*fn, void* game, void* desc){((void(__attribute__((ms_abi)) *)(void*,void*,void*,int,int))fn)(game,game,desc,0,0);}\n'
                   'void tick(void*fn,void* game){((void(__attribute__((ms_abi)) *)(void*))fn)(game);}')
    subprocess.run(['cc','-shared','-fPIC','-O2',src,'-o',so],check=True)
    lib=C.CDLL(str(so));C.c_void_p.in_dll(lib,'listener').value=C.cast(record,C.c_void_p).value
    put(0x8ed0,b'\x48\xb8'+struct.pack('<Q',C.cast(lib.emit,C.c_void_p).value)+b'\xff\xe0')
    lib.queue.argtypes=[C.c_void_p]*3;lib.tick.argtypes=[C.c_void_p]*2
    lib.fan.argtypes=[C.c_void_p,C.c_void_p,C.c_void_p,C.c_int]
    for skill,missile in [(49,98),(47,62),(45,91),(395,697),(84,192),(101,55)]:
        desc=C.create_string_buffer(184);desc[160]=bytes([1])
        for off,value in [(32,missile),(60,skill),(64,20),(168,100),(172,101),(176,10),(180,0)]:
            struct.pack_into('<i',desc,off,value)
        vectors=[]
        for side in (-1,1):
            out=C.create_string_buffer(160)
            assert lib.fan(addr+0x7690,desc,out,side)&1
            assert struct.unpack_from('<I',out,32)[0]==missile
            vectors.append(struct.unpack_from('<ii',out,44))
        assert vectors[0][0]==vectors[1][0]>0 and vectors[0][1]<0<vectors[1][1]
    p=C.create_string_buffer(184)
    for count in (1,3,14,28):
        frame.value=0;seen.clear()
        for ordinal in range(count):
            for off,value in [(32,56),(60,38),(64,20),(112,1),(116,ordinal),(168,100),(172,101),(176,12),(180,-3)]:
                struct.pack_into('<i',p,off,value)
            lib.queue(addr+0x7910,1,C.addressof(p))
        for t in range(16):
            frame.value=t;lib.tick(addr+0x7f30,1)
        assert sorted(seen)==[(t,854,i) for t in (5,10) for i in range(count)],seen
print('Passed: 20 existing projectile pairs, Amazon variants, isolated sorceress effects, real queue with two complete repeats at frames 5 and 10.')
