import ctypes as C, re, sys
from pathlib import Path
src=Path(sys.argv[1]).read_text()
if sys.argv[1]=='plugin.s':
 src=re.sub(r'^\s*\.(type|size|ident|file|weak|local)\s+.*$', '',src,flags=re.M)
 src=re.sub(r'^\s*\.section\s+\.rodata.*$', '.section .rdata,"dr"',src,flags=re.M)
 src=re.sub(r'^\s*\.section\s+\.data.rel.ro.local.*$', '.section .rdata,"dr"',src,flags=re.M)
 src=re.sub(r'^\s*\.section\s+\.text\..*$', '.text',src,flags=re.M)
 src=re.sub(r'^\s*\.section\s+\.note\.GNU-stack.*$', '',src,flags=re.M)
 src=re.sub(r'\.comm\s+([^,]+),(\d+),(\d+)',r'.pushsection .bss,"bw"\n.balign \3\n\1:\n.space \2\n.popsection',src)
 src=src.replace('@PLT','').replace('snprintf','_snprintf')
lib=C.CDLL('libLLVM.so.19.1'); P=C.c_void_p; S=C.c_char_p; I=C.c_int; Q=C.POINTER(P); R=C.POINTER(S)
def fn(name,ret,*args):
 f=getattr(lib,'LLVM'+name); f.restype=ret; f.argtypes=list(args);return f
for nm in ['TargetInfo','Target','TargetMC','AsmParser','AsmPrinter']: fn('InitializeX86'+nm,None)()
tr=b'x86_64-pc-windows-msvc';target=P();err=S()
assert not fn('GetTargetFromTriple',I,S,Q,R)(tr,C.byref(target),C.byref(err))
tm=fn('CreateTargetMachine',P,P,S,S,S,I,I,I)(target,tr,b'generic',b'',2,0,0)
m=fn('ModuleCreateWithName',P,S)(b'inspect')
fn('SetTarget',None,P,S)(m,tr)
b=src.encode();fn('SetModuleInlineAsm2',None,P,S,C.c_size_t)(m,b,len(b))
rc=fn('TargetMachineEmitToFile',I,P,P,S,I,R)(tm,m,sys.argv[2].encode(),1,C.byref(err))
assert not rc,err.value
