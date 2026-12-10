from pathlib import Path
import struct,subprocess,sys,ziglang
R=Path(__file__).resolve().parent;B=R/'built';B.mkdir(exist_ok=True)
def run(*args):subprocess.run([sys.executable,'-m','ziglang',*map(str,args)],check=True)
def resource(kind,name,data):return struct.pack('<IIHHHHIHHII',len(data),32,65535,kind,65535,name,0,0x30,0,0,0)+data+b'\0'*((-len(data))%4)
mingw=Path(ziglang.__file__).parent/'lib/libc/mingw'
definition=B/'kernel32.def'
run('cc','-E','-P','-x','c','-DDEF_X64','-I'+str(mingw/'def-include'),mingw/'lib-common/kernel32.def.in','-o',definition)
kernel=B/'kernel32.lib'
run('dlltool','-m','i386:x86-64','-d',definition,'-l',kernel)
res=B/'plugin.res';res.write_bytes(resource(0,0,b'')+resource(10,1001,struct.pack('<I',4)))
for name,S,file in [('ProcLevelRolls',R/'rolls','ProcLevelRolls.cpp')]:
    extra=[]
    if name=='ProcLevelRolls':
        for part in ['buffer','hook','trampoline','hde/hde64']:
            obj=B/(part.replace('/','-')+'.obj');run('cc','-target','x86_64-windows-gnu','-O2','-DNDEBUG','-fno-builtin','-fno-stack-protector','-I'+str(S/'third_party/minhook/include'),'-c',S/'third_party/minhook/src'/(part+'.c'),'-o',obj);extra.append(obj)
    obj=B/(name+'.obj');run('c++','-target','x86_64-windows-gnu','-std=c++20','-O2','-g','-fno-exceptions','-fno-rtti','-fno-builtin','-fno-stack-protector','-I'+str(S/'third_party/plugin-sdk/include'),'-c',S/file,'-o',obj)
    dll=B/f'{name}.dll';dll.parent.mkdir(parents=True,exist_ok=True)
    run('lld-link','/dll','/entry:DllMain','/nodefaultlib','/opt:ref','/machine:x64','/timestamp:0','/out:'+str(dll),obj,res,*extra,kernel)
    print('Built',name,dll.stat().st_size,flush=True)
