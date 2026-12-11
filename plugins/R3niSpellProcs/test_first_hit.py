"""Run shipped x86-64 scope, arbitration and effect code using the Win64 ABI."""
import ctypes as C
import mmap
import struct
import sys
import tempfile
from pathlib import Path
from build_first_hit import build, check_image_layout

tmp=tempfile.TemporaryDirectory()
out=Path(tmp.name)/'test.dll'
sym=build(Path(sys.argv[1]),out)
image=out.read_bytes()
if len(sys.argv)>2: assert image==Path(sys.argv[2]).read_bytes()
pe=struct.unpack_from('<I',image,60)[0]
mem=mmap.mmap(-1,struct.unpack_from('<I',image,pe+24+56)[0],prot=7)
addr=C.addressof(C.c_char.from_buffer(mem))
def put(off,b):mem[off:off+len(b)]=b
table=pe+24+struct.unpack_from('<H',image,pe+20)[0]
for i in range(struct.unpack_from('<H',image,pe+6)[0]):
    _,_,rva,n,off=struct.unpack_from('<8sIIII',image,table+40*i)
    put(rva,image[off:off+n])
# Reproduce the 0.3.12 missing page before executing any mapped code.
section_count = struct.unpack_from('<H', image, pe+6)[0]
state_header = table + 40*(section_count-1)
assert image[state_header:state_header+8].rstrip(b'\0') == b'.casts'
page = struct.unpack_from('<I', image, pe+24+32)[0]
broken = bytearray(image)
for field in (state_header+12, pe+24+56):
    value = struct.unpack_from('<I', broken, field)[0]
    struct.pack_into('<I', broken, field, value+page)
try:
    check_image_layout(broken)
except ValueError as exc:
    assert '.casts' in str(exc)
else:
    raise AssertionError('Accepted the 0.3.12 section gap')

# Inspect the actual exported manifest and ABI resource in the shipped image.
def u32(offset):
    return struct.unpack_from('<I', mem, offset)[0]

def ascii_at(offset):
    return mem[offset:mem.find(b'\0', offset)].decode('ascii')

directories = pe + 24 + 112
export = struct.unpack_from('<I', image, directories)[0]
functions, names, ordinals = struct.unpack_from('<III', mem, export+28)
exports = {}
for i in range(u32(export+24)):
    ordinal = struct.unpack_from('<H', mem, ordinals+2*i)[0]
    exports[ascii_at(u32(names+4*i))] = u32(functions+4*ordinal)
assert {'D2RLoaderGetPluginInfo', 'D2RLoaderLoadPlugin', 'D2RLoaderUnloadPlugin'} <= exports.keys()
get_info = C.CFUNCTYPE(C.c_void_p)(addr+exports['D2RLoaderGetPluginInfo'])
manifest = get_info()-addr
assert struct.unpack_from('<II', mem, manifest) == (72, 4)
preferred_base = struct.unpack_from('<Q', image, pe+24+24)[0]
def manifest_string(field):
    pointer = struct.unpack_from('<Q', mem, manifest+field)[0]
    return ascii_at(pointer-preferred_base)
assert manifest_string(8) == 'r3ni-spell-procs'
assert manifest_string(24) == '0.3.13-spell'
resource = struct.unpack_from('<I', image, directories+16)[0]
node = resource
for key, is_directory in ((10, True), (1001, True), (0, False)):
    assert struct.unpack_from('<HH', mem, node+12) == (0, 1)
    assert u32(node+16) == key
    entry = u32(node+20)
    assert bool(entry >> 31) == is_directory
    node = resource+(entry & 0x7fffffff)
assert u32(node+4) == 4 and u32(u32(node)) == 4
print('PE layout, exported plugin manifest and loader ABI resource passed')
def rel(off,target,ins=0xe8):return bytes([ins])+struct.pack('<i',target-off-5)
def wrapper(where,pre,target,post,args):
    prefix=bytes.fromhex(pre)
    put(where,prefix+rel(where+len(prefix),target)+bytes.fromhex(post))
    return C.CFUNCTYPE(C.c_uint,*args)(addr+where)
P=C.c_void_p
# Enter via r14, just as Report does before calling its native continuation.
claim=wrapper(0x248610,'41564989fe',sym['claim'],'4489f0415ec3',[P])
root=wrapper(0x248640,'4883ec284889f94889f2',sym['root_scope'],'4883c428c3',[P,P])
child=wrapper(0x248670,'4883ec284889f94889f2',sym['missile_scope'],'4883c428c3',[P,P])
roll=wrapper(0x248690,'4883ec284989c94989d04889f989f2',sym['roll_affixes'],'4883c428c3',[P,C.c_uint,P,P])
# Use non-calling mutex and animation stubs in this single-threaded game fixture.
for off in (0x9e20,0x9e30):put(off,b'\xc3')
put(0x1e80,bytes.fromhex('31c083fa0c0f95c0c3'))
class Scope(C.Structure):
    _fields_=[('game',P),('owner',C.c_uint),('skill',C.c_uint),('manual',C.c_uint),('ticket',C.c_uint),('stat',C.c_uint),('previous',P)]
player=C.create_string_buffer(512);other=C.create_string_buffer(512)
def root_for(cast_id,player=player,skill=51,owner=1,manual=1):
    struct.pack_into('<I',player,0x12c,cast_id)
    s=Scope(32,owner,skill,manual)
    root(C.byref(s),player)
    return s
def branch(parent):
    s=Scope(parent.game,parent.owner,parent.skill,parent.manual,0,0,C.addressof(parent))
    child(C.byref(s),player)
    return s
def take(s):return claim(C.byref(s))
# Replay counts in chronological order independently of whether a random roll succeeds.
a=root_for(1); first=branch(a); ticks=branch(first)
assert sum(take(ticks) for _ in range(117))==1
miss=root_for(16); assert miss.ticket and miss.ticket!=a.ticket
b=root_for(19); second=branch(b)
assert sum(take(second) for _ in range(67))==1
assert not take(first)
# Two live walls, delayed first hit, two players, nonmanual origins, and physical ability.
late=root_for(20); newest=root_for(21); alt=root_for(21,other,owner=2)
for s in (alt,newest,late,miss):assert take(branch(s)) and not take(s)
for s in (root_for(22,manual=0),root_for(22,skill=12),Scope(32,1,48,0,0,304)):
    assert not take(branch(s))
direct=Scope(32,1,51,1); child(C.byref(direct),player)
same=Scope(32,1,51,1); child(C.byref(same),player)
assert direct.ticket==same.ticket and take(direct) and not take(same)
# Exercise the exact DLL code that snapshots active item layers and calls native effect 20.
# The terminal effect increments a counter and records its Win64 arguments.
seen=0x248c00
code=bytes.fromhex('49ba')+struct.pack('<Q',addr+seen)+bytes.fromhex('418b0241ff024c8b5c24304d895cc20849894a284d8942304d894a3841895240c3')
put(0x248b00,code);put(0xc048,struct.pack('<Q',addr+0x248b00-0x3d1460))
keys=(C.c_uint64*8)(195<<32|2,100,304<<32|123,5,304<<32|456,10,304<<32|789,0)
stats=C.create_string_buffer(300)
struct.pack_into('<Q',player,0x88,C.addressof(stats))
for merged in (False,True):
    put(seen,bytes(72));struct.pack_into('<I',stats,0x1c,0x80000000 if merged else 0)
    struct.pack_into('<QQ',stats,0xa8 if merged else 0x30,C.addressof(keys),4)
    roll(32,6,player,1234)
    assert struct.unpack_from('<I',mem,seen)==(2,)
    assert struct.unpack_from('<QQ',mem,seen+8)==(keys[2],keys[4])
    assert struct.unpack_from('<QQQI',mem,seen+40)==(32,C.addressof(player),1234,6)
print("Win64 first-hit arbitration and separate stat dispatch passed")
import subprocess
so=Path(tmp.name)/'first_hit_fixture.so'
subprocess.run(['gcc','-O2','-fPIC','-shared',Path(__file__).with_name('first_hit_fixture.c'),'-o',so],check=True)
fixture=C.CDLL(str(so));fixture.integration.argtypes=[P]
result=fixture.integration(addr)
assert result==0,result
print("Production Skill / Remember / MissileDo / MissileHit / Report: 195 damage calls, failed roll, nested automatic Nova, six NPC actions passed")
