#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <sys/mman.h>
#include <array>
using Bytes=unsigned char;
using U=uint32_t;
using Q=uint64_t;
#define MS __attribute__((ms_abi))
static int roomLevel, lockCount;
static U id=1;
static int game, player;
static Bytes *plugin,*exe;
template<class T> void put(Bytes* p,T v){std::memcpy(p,&v,sizeof v);}
static MS void* room(void* p){assert(p==&player);return &roomLevel;}
static MS int level(void* p){assert(p==&roomLevel);return roomLevel;}
static MS U playerId(void* p){assert(p==&player);return id;}
static MS void acquire(void* p){assert(p==plugin+0x279e8 && lockCount++==0);}
static MS void release(void* p){assert(p==plugin+0x279e8 && --lockCount==0);}
static void stub(Bytes* where,void* fn){
    where[0]=0x48;where[1]=0xb8;put(where+2,fn);where[10]=0xff;where[11]=0xe0;
}
static void load(FILE* f,Bytes* dest,long off,size_t size){
    assert(!fseek(f,off,SEEK_SET));assert(fread(dest,1,size,f)==size);
}
// Enter as if just after the resurrection handler's prologue. A synthetic
// continuation tags native fallback with bit 16 and returns to the harness.
extern "C" int enter(void* site,void* game,void* player);
asm(".text\n"
    "enter: push %r13; push %r14; sub $40,%rsp; mov %rsi,%r14; mov %rdx,%r13; jmp *%rdi\n");
extern "C" int roomPortal(void* site,int map,int room);
asm("roomPortal: push %rbp; sub $160,%rsp; mov %esi,%ebp; mov %rdx,144(%rsp); jmp *%rdi\n");
int main(int argc,char**argv){
    assert(argc==4);
    auto alloc=[](size_t n){auto* p=(Bytes*)mmap(nullptr,n,7,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);assert(p!=MAP_FAILED);return p;};
    plugin=alloc(0x2d000);exe=alloc(0x500000);
    FILE*f=fopen(argv[1],"rb");assert(f);load(f,plugin+0x1000,0x400,0xc758);
    assert(!fseek(f,0,SEEK_END));size_t length=ftell(f)-0x26400;assert(length<=4096);load(f,plugin+0x2c000,0x26400,length);fclose(f);
    f=fopen(argv[2],"rb");assert(f);load(f,exe+0x4b65e5,0x4b65e5-0x1000,16);fclose(f);
    const Bytes replay[]={0x49,0x8b,0xcd,0xe8,0x53,0x4e,0xe9,0xff,0x48,0x8b,0xc8,0xe8,0x1b,0x96,0xe3,0xff};
    assert(!memcmp(exe+0x4b65e5,replay,16));assert(memmem(plugin+0x2c000,512,replay,16));
    // Exercise the new code with the real register convention and real row format.
    unsigned entry;assert(sscanf(argv[3],"%x",&entry)==1);
    stub(exe+0x34b440,(void*)room);put(plugin+0x27148,exe+0x34b440);
    put(plugin+0x27158,&level);stub(plugin+0x9de0,(void*)playerId);
    put(plugin+0xe018,&acquire);put(plugin+0xe008,&release);
    auto resume=[](Bytes*p,bool native){
        if(native){*p++=0x0d;put(p,U(65536));p+=4;}
        const Bytes ret[]={0x48,0x83,0xc4,40,0x41,0x5e,0x41,0x5d,0xc3};memcpy(p,ret,sizeof ret);
    };
    resume(exe+0x4b65f5,true);resume(exe+0x4b6614,false);
    put(plugin+0x27a10,&game);put(plugin+0x27a08,Q(1));
    auto* row=plugin+0x13000+255*48;put(row,&game);put(row+8,Q(1));put(row+16,id);
    auto check=[&](int lvl,int expected){roomLevel=lvl;assert(enter(plugin+entry,&game,&player)==expected);assert(lockCount==0);};
    for(int town:{1,40,75,103,109}){
        put(row+20,town);
        for(int map=175;map<=293;map+=2){
            put(row+24,map);check(map,town);check(map+1,town);
        }
    }
    put(row+20,1);put(row+24,217);
    check(215,65536+215);check(219,65536+219);check(1,65536+1);
    put(row+8,Q(2));check(217,65536+217);put(row+8,Q(1));
    ++id;check(217,65536+217);--id;
    put(row+20,2);check(217,65536+217);put(row+20,1);
    put(row,(void*)nullptr);check(217,65536+217);
    for(auto offset:{0x8723,0x8780}){
        Bytes ret[]={0xb8,0,0,0,0,0x48,0x81,0xc4,160,0,0,0,0x5d,0xc3};
        ret[1]=offset==0x8723;memcpy(plugin+offset,ret,sizeof ret);
    }
    for(int map=1;map<=300;++map){
        assert(roomPortal(plugin+0x8717,map,map)==1);
        assert(roomPortal(plugin+0x8717,map,map+1)==int(map>=175&&map<=293&&(map&1)));
        assert(!roomPortal(plugin+0x8717,map,map+2));
    }
    puts("PASS resurrection dispatch, 60 map-room pairs, five towns, stale and foreign travel records, room portal matching.");
}
