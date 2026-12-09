#include <cassert>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include "build/windows.h"
namespace RollRanges {
constexpr unsigned Marker=255;
using GetList=void* (*)(void*,unsigned);
using ReadMark=unsigned (*)(unsigned,void*,unsigned,unsigned);
using WriteMark=int (*)(unsigned,void*,unsigned,unsigned,unsigned);
using StatRow=const unsigned char* (*)(unsigned,unsigned);
}
using ApplyFn=void (*)(int,void*,void*,const void*,int,int);
static uintptr_t base;
#include "EditorItems.h"

static unsigned char item[512],schema[64];
static int owner,game,quality,recordIndex,generated,placements,recordType;
static unsigned metadata,roll,observed;
static int placeNative(void* session,void* player,void** decoded,void*) {
    assert(session == &game && decoded && *decoded==item);
    (void)player; observed=roll; ++placements; return 37;
}
static void generate(int type,void* src,void* target,const void* row,int a,int b) {
    assert(type==recordType && !src && target==item && !row && !a && !b);
    assert(metadata==0);roll=10000+(++generated);
}
static unsigned read(unsigned bank,void* list,unsigned id,unsigned layer) {
    assert(bank==3 && list==item && id==255 && layer==15);return metadata;
}
static int write(unsigned bank,void* list,unsigned id,unsigned v,unsigned layer) {
    assert(read(bank,list,id,layer)!=0);metadata=v;return 0;
}
static void setup(int q,int i,unsigned marker) {
    memset(item,0,sizeof item);*reinterpret_cast<unsigned*>(item)=4;
    *reinterpret_cast<void**>(item+0x10)=&quality;
    *reinterpret_cast<void**>(item+0xd8)=&game;
    item[0x1bd]=3;quality=q;recordIndex=i;metadata=marker;roll=0;
    recordType=q==7?3:4;owner=0;schema[0x15]=16;schema[0x20]=4;
}
static void load() {void* ptr=item;assert(EditorItems::place(&game,&owner,&ptr,nullptr)==37);}
int main(){
    using namespace EditorItems;
    original=placeNative;assign=generate;readMark=read;writeMark=write;shieldReady=true;
    statRow=[](unsigned bank,unsigned id)->const unsigned char*{assert(bank==3 && id==255);return schema;};
    fileIndex=[](void*){return recordIndex;};
    getList=[](void* u,unsigned mask)->void*{assert(mask==0x40);return u;};
    for(int q: {7,5})for(int i=0;i<4096;++i) {
        setup(q,i,(q==7?KeyUnique:KeySet)+i);
        int before=generated;load();assert(generated==before+1 && roll==observed && !metadata);
        unsigned saved=roll;load();assert(generated==before+1 && observed==saved);
    }
    int before=generated;
    setup(7,337,0);load();setup(7,337,KeyUnique+282);load();setup(4,337,KeyUnique+337);load();
    setup(7,337,KeyUnique+337);owner=1;load();owner=0;item[0x1bd]=0;load();
    setup(7,337,KeyUnique+337);schema[0x15]=9;load();assert(metadata==KeyUnique+337);
    setup(7,282,KeyUnique+282);shieldReady=false;load();assert(metadata==KeyUnique+282);
    assert(before==generated);puts("8192 named records: one generation, placement, reload and unmarked controls passed.");
}
