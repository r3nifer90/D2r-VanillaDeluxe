"""Run the isolated, hash-pinned PE dispatch and mapping instructions on x86-64 Linux."""
import ctypes
import hashlib
from pathlib import Path
import subprocess
import tempfile
import struct
import sys

dll = Path(sys.argv[1]).read_bytes()
assert hashlib.sha256(dll).hexdigest() == '06b4a7f6881eeb5835a0598d519f04c0f6fc42d02669f10ffe644a8333a8895e'
# Only the rule lookup, timer lookup and return branches are needed.
segments = {
    0x5c4d:0x5c52, 0x73d0:0x7428, 0x7a7e:0x7a83, 0x9143:0x9148,
    0x9e60:0x9ea1, 0x24b000:0x24b09e, 0x24b140:0x24b200, 0x24b200:0x24b320
}
asm = ['.intel_syntax noprefix', '.text', '''
.global allowed, encode, visual, event
allowed:
    push rbp
    mov rbp,rsp
    mov [rbp-32],edx
    mov eax,edi
    mov ecx,esi
    jmp lookup
encode:
    push r15
    mov r15d,edi
    jmp timer
visual:
    mov eax,edi
    jmp draw
event:
    mov eax,edi
    jmp receive
''']
entries = {0x73d0:'lookup:',0x7a7e:'timer:',0x5c4d:'draw:',0x9143:'receive:'}
returns = {0x7428:'xor eax,eax; pop rbp; ret',0x7452:'mov eax,1; pop rbp; ret',
           0x7a85:'mov eax,r15d; pop r15; ret',0x5c52:'ret',0x914a:'ret'}
for addr in sorted(set(segments)|set(returns)):
    asm.append(f'.org {addr}')
    if addr in returns:
        asm.append(returns[addr])
        continue
    offset = addr - (0xc00 if addr < 0x10000 else 0x23f800)
    data = dll[offset:offset+segments[addr]-addr]
    asm.extend([entries.get(addr,''),'.byte '+','.join(map(str,data))])
with tempfile.TemporaryDirectory() as d:
    src = Path(d)/'rules.S'
    src.write_text('\n'.join(asm)+'\n')
    lib = Path(d)/'rules.so'
    subprocess.run(['gcc','-shared','-nostdlib','-Wl,-z,noexecstack',src,'-o',lib],check=True)
    test = ctypes.CDLL(str(lib))
    pairs = list(struct.iter_unpack('<III',dll[0xba00:0xbb08]))
    multi = {(15,38),(25,43),(16,41),(21,28)}
    burst = {(22,86)}
    for sid, mid, only in pairs:
        if not only:
            multi.add((sid,mid))
        if sid not in (47,49,55):
            burst.add((sid,mid))
    ids = {x for x,y in multi|burst}|{0,12,27,31}
    for sid in ids:
        for mid in range(859):
            for stat, expected in [(459,multi),(467,burst)]:
                assert test.allowed(sid,mid,stat)==int((sid,mid) in expected),(sid,mid,stat)
    for skill, missile in [(47,62),(55,96)]:
        for has_multi, has_burst in [(False,False),(False,True),(True,False),(True,True)]:
            sides = has_multi and test.allowed(skill,missile,459)
            repeats = has_burst and test.allowed(skill,missile,467)
            assert bool(sides) == has_multi and not repeats
    timers = dict(enumerate(range(822,842)))
    timers.update({20:854,22:858})
    for slot, missile in timers.items():
        assert test.encode(slot)==missile
        assert test.visual(missile)==test.event(missile)==slot
    for missile in set(range(859))-set(timers.values()):
        assert test.visual(missile)==-1
    print(len(ids)*859*2,'dispatch checks;',len(timers),'timer mappings')
