#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
#include <sys/mman.h>
#include "build/windows.h"
using B=unsigned char;
static B source[512],target[512],schema[324],tables[0x1700],affixes[3][140],list[0x50];
static unsigned ids[11],values[3],writes;
static unsigned W(const B*p){unsigned v;memcpy(&v,p,4);return v;}
static void set(B*p,unsigned v){memcpy(p,&v,4);}
static const B* row(unsigned bank,int id){assert(bank==3&&id>0&&id<3);return affixes[id];}
static void apply(int,void*,void* item,const void* ptr,int,int){
 assert(item==target);auto* a=(const B*)ptr;
 for(int i=0;i<3;i++){unsigned off=0x2c+16*i;assert(W(a+off)==W(a+off+4));values[i]+=W(a+off);}
}
struct TestContext { void LogWarn(const char*) const {} };
static const TestContext* context=nullptr;
#include "RollRanges.h"
#include "preview_cases.h"
#include <map>
extern "C" int VirtualProtect(void*,size_t,DWORD,DWORD*o){*o=32;return 1;}
extern "C" int FlushInstructionCache(void*,void*,size_t){return 1;}
extern "C" void* GetCurrentProcess(){return nullptr;}
extern "C" void* GetProcAddress(HMODULE module,const char* name){
 auto* base=static_cast<B*>(module);
 if(!strcmp(name,"BuildItemTooltipWithStatRanges"))return base+0x819530;
 if(!strcmp(name,"ReadWideListStat"))return base+0x831dc0;
 if(!strcmp(name,"SetWideListStat"))return base+0x831ed0;
 return nullptr;
}
static B* image;
struct Entry {uint64_t key;int32_t value;int32_t unused;};
static Entry entries[11];static std::vector<unsigned> stream;
#define MS __attribute__((ms_abi))
static MS B* getStat(unsigned n,unsigned id){assert(n==3&&id==255);return schema;}
static MS B* bank(unsigned n){assert(n==3);return tables;}
static MS void bits(void*,unsigned value,unsigned size){assert(size<=32);for(unsigned i=0;i<size;i++)stream.push_back((value>>i)&1);}
static unsigned take(size_t&pos,unsigned n){unsigned v=0;for(unsigned i=0;i<n;i++)v|=stream.at(pos++)<<i;return v;}
static void roundtrip(unsigned count,bool wide){
 std::vector<B> defs(256*324);
 memcpy(&defs[255*324],schema,324);
 auto *defsPtr=defs.data();memcpy(tables+0x1258,&defsPtr,8);set(tables+0x1260,256);
 for(unsigned i=0;i<count;i++)entries[i]={uint64_t(255)<<32|(i+1),int(ids[i+1]),0};
 auto* ep=entries;memcpy(list+0x30,&ep,8);set(list+0x38,count);
 B writer[80]={};stream.clear();
 auto write=(bool(MS *)(unsigned,void*,void*,bool))(image+0x3cb1c0);
 assert(write(3,list,writer,wide));assert(W(writer+32)==0);
 size_t pos=0;unsigned restored[11]{};
 for(unsigned i=0;i<count;i++){assert(take(pos,wide?16:9)==255);auto layer=take(pos,wide?32:4);assert(layer==i+1);restored[layer]=take(pos,16);}
 assert(pos==stream.size());assert(!memcmp(ids,restored,sizeof ids));memcpy(ids,restored,sizeof ids);
}
int main(int argc,char**argv){
 assert(argc==2);FILE*f=fopen(argv[1],"rb");assert(f);
 image=(B*)mmap(nullptr,0x910000,7,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);assert(image!=MAP_FAILED);
 auto section=[&](size_t addr,size_t offset,size_t n){assert(!fseek(f,offset,SEEK_SET));assert(fread(image+addr,1,n,f)==n);};
 section(0x1000,0x400,0x539cc6);section(0x53b000,0x53a200,0x1bfa70);section(0x80e000,0x73f200,0x29a59);fclose(f);
 *(void**)(image+0x6ff1f0)=(void*)getStat;
 *(void**)(image+0x701e70)=(void*)bank;*(void**)(image+0x6fe610)=(void*)bits;
 using namespace RollRanges;
 module=image;assert(change(true));assert(!change(true));assert(change(false));assert(!change(false));
 // Start via the same core slots as the production tooltip. No rare
 // generation hook or server-side affix accessor has been installed.
 *(void**)(image+0x6fed10)=(void*)+[](void*,unsigned)->void*{return list;};
 *(void**)(image+0x700700)=(void*)+[](void*)->unsigned char{return 3;};
 *(void**)(image+0x6ff7c0)=(void*)apply;
 assert(start(image)&&start(image)&&hooked);
 assert(previewApply==apply && unitBank(source)==3);
 stop();assert(!hooked);assert(start(image));
 unitBank=[](void*)->unsigned char{return 3;};
 previewApply=apply;
 const B* affixRows=affixes[1];
 memcpy(tables+0x15e8,&affixRows,sizeof affixRows);
 getList=[](void*item,unsigned mask)->void*{assert(mask==64);return item==source?list:target;};
 writeMark=[](unsigned bank,void* l,unsigned stat,unsigned id,unsigned slot){assert(bank==3&&stat==255&&l==list);ids[slot]=id;++writes;return 1;};
 readMark=[](unsigned bank,void* l,unsigned stat,unsigned slot){assert(bank==3&&l==list&&stat==255);return ids[slot];};
 statRow=[](unsigned,unsigned)->const B*{return schema;};
 bankTables=[](unsigned)->const B*{return tables;};
 nativePreview=[](void* item,B*,void*,bool)->void*{assert(item==source);return target;};
 source[0x1bd]=3;schema[0x15]=16;schema[0x20]=4;set(tables+0x15f0,2);
 for(unsigned i=0;i<3;i++){set(affixes[1]+0x2c+16*i,10+i);set(affixes[1]+0x30+16*i,20+i);set(affixes[2]+0x2c+16*i,2+i);set(affixes[2]+0x30+16*i,7+i);}
 B ctx[0x780]{};set(ctx+0x2f8,4);
 assert(preview(source,ctx,nullptr,false)==target && values[0]==0);
 for(unsigned i=0;i<6;i++)remember(source,3,i,i<2?1:2);
 assert(writes==6);
 roundtrip(6,false);roundtrip(6,true);
 readMark=[](unsigned bank, void* list, unsigned stat, unsigned slot)->unsigned {
     auto nativeRead=(unsigned(MS *)(unsigned,void*,unsigned,unsigned))(image+0x831dc0);
     return nativeRead(bank,list,stat,slot);
 };
 preview(source,ctx,nullptr,false);assert(values[0]==28&&values[1]==34&&values[2]==40&&W(ctx+0x2f0)==18);
 memset(values,0,sizeof values);preview(source,ctx,nullptr,true);
 assert(values[0]==68&&values[1]==74&&values[2]==80&&W(ctx+0x2f0)==18);
 // Plague Crest, ilvl 95: Ruby is recorded, the proc, poison-length
 // reduction and additional fire resistance survive only as final values.
 static B previewList[0x50];
 static unsigned fire, poison, nova;
 Entry saved[]={{uint64_t(39)<<32,74,0},{uint64_t(110)<<32,25,0},{uint64_t(201)<<32|3121,5,0}};
 Entry* sp=saved;memcpy(list+0x30,&sp,8);set(list+0x38,3);
 getList=[](void* item,unsigned mask)->void*{assert(mask==64);return item==source?list:previewList;};
 readMark=[](unsigned,void* l,unsigned stat,unsigned layer)->unsigned{
    if(l==list){assert(stat==255);return 0;}
    return stat==39?fire:stat==110?poison:stat==201&&layer==3121?nova:0;
 };
 writeMark=[](unsigned,void* l,unsigned stat,unsigned val,unsigned layer){
    assert(l==previewList);
    if(stat==39)fire=val;else if(stat==110)poison=val;else{assert(stat==201&&layer==3121);nova=val;}return 1;
 };
 memset(ctx,0,sizeof ctx);set(ctx+0x2f8,4);set(ctx+0x2f0,1);
 Property ruby{31,0,31,40};memcpy(ctx,&ruby,16);fire=31;
 preview(source,ctx,nullptr,false);
 assert(fire==74&&poison==25&&nova==5&&W(ctx+0x2f0)==3);
 assert(W(ctx+8)==74&&W(ctx+12)==74&&W(ctx+16)==88&&W(ctx+32)==128&&W(ctx+36)==48&&W(ctx+40)==5&&W(ctx+44)==49);
 saved[0].value=37;fire=31;memcpy(ctx,&ruby,16);
 preview(source,ctx,nullptr,false);assert(fire==31&&W(ctx+12)==40&&W(ctx+0x2f0)==3);
 // The tooltip may run before generation services are initialized and must
 // respect the bank selected by the native tooltip service.
 source[0x1bd]=0xff;fire=31;saved[0].value=74;memcpy(ctx,&ruby,16);
 preview(source,ctx,nullptr,false);assert(fire==74);
 // Fiend Tread: the temporary proc rolled level 49 while the saved Nova
 // is level 37. Exercise both bounds and keep independent saved proc levels.
 static unsigned procLevels[64], gold, armor;
 Entry boots[]={{uint64_t(79)<<32,31,0},{uint64_t(201)<<32|(48*64+37),5,0},
                {uint64_t(214)<<32,4,0}};
 sp=boots;memcpy(list+0x30,&sp,8);set(list+0x38,3);
 readMark=[](unsigned,void* l,unsigned stat,unsigned layer)->unsigned{
    if(l==list){assert(stat==255);return 0;}
    return stat==201?procLevels[layer&63]:stat==79?gold:armor;
 };
 writeMark=[](unsigned,void* l,unsigned stat,unsigned value,unsigned layer){
    assert(l==previewList);
    if(stat==201){assert(layer/64==48);procLevels[layer&63]=value;}
    else if(stat==79)gold=value;else{assert(stat==214);armor=value;}
    return 1;
 };
 memset(ctx,0,sizeof ctx);set(ctx+0x2f8,4);
 Property generated{128,48,5,49};memcpy(ctx,&generated,16);set(ctx+0x2f0,1);
 for(bool maximum:{false,true}){
    procLevels[49]=5;procLevels[37]=gold=armor=0;
    preview(source,ctx,nullptr,maximum);
    assert(procLevels[49]==0&&procLevels[37]==5&&gold==31&&armor==4);
    assert(W(ctx+0x2f0)==3);
    Property props[3];memcpy(props,ctx,sizeof props);
    assert(props[0].code==58&&props[0].low==31&&props[0].high==31);
    assert(props[1].code==128&&props[1].param==48&&props[1].low==5&&props[1].high==37);
    assert(props[2].code==141&&props[2].param==4);
 }
 SavedStat twoProcs[]={{uint64_t(201)<<32|(48*64+20),3,0},{uint64_t(201)<<32|(48*64+37),5,0}};
 Descriptors merged;procLevels[49]=5;
 restoreProcGroup(3,previewList,twoProcs,2,merged,*ruleFor(128),false);
 assert(merged.size==2&&procLevels[20]==3&&procLevels[37]==5&&!procLevels[49]);
 // The same cases exercise both the legacy path and the marker-aware path.
 static std::map<uint64_t, unsigned> amounts;
 static bool marked;
 readMark=[](unsigned,void* l,unsigned stat,unsigned layer)->unsigned{
    if(l==list) return stat==255 && layer==1 && marked ? 1 : 0;
    return amounts[uint64_t(stat)<<32|layer];
 };
 writeMark=[](unsigned,void* l,unsigned stat,unsigned value,unsigned layer){
    assert(l==previewList);amounts[uint64_t(stat)<<32|layer]=value;return 1;
 };
 previewApply=[](int,void*,void*,const void*,int,int){};
 memset(affixes[1]+0x24,0xff,48);
 for(auto& sample:previewCases()) for(bool withMarker:{false,true}){
    marked=withMarker;
    std::vector<SavedStat> input;
    for(auto e:sample.saved)input.push_back({uint64_t(e.stat)<<32|e.layer,e.value,0});
    auto* data=input.data();memcpy(list+0x30,&data,8);set(list+0x38,input.size());
    memset(ctx,0,sizeof ctx);set(ctx+0x2f8,4);
    memcpy(ctx,sample.initial.data(),16*sample.initial.size());set(ctx+0x2f0,sample.initial.size());
    for(bool high:{false,true}){
        amounts.clear();amounts[uint64_t(326)<<32]=2;
        preview(source,ctx,nullptr,high);
        size_t n=W(ctx+0x2f0);assert(n==sample.expected.size());
        for(Property expected:sample.expected){
            unsigned found=0;
            for(size_t j=0;j<n;++j)if(!memcmp(ctx+j*16,&expected,16))++found;
            assert(found==1);
        }
        for(const auto& e:input) {
            Interval span;bool described=false;
            for(auto prop:sample.expected)if(auto*r=ruleFor(prop.code))described |= contribution(*r,prop,e,span);
            int want=described?int(high?span.hi:span.lo):e.value;
            assert(int(amounts[e.key])==want);
        }
        if(!strcmp(sample.name,"Plague Razor"))assert(!amounts[uint64_t(326)<<32]);
    }
 }
 // Exercise an orphaned contribution for every catalog entry. Use intrinsic
 // units for both shifted stats and per-level coefficients. Check that the
 // recovered descriptors cover all saved stat/layer pairs on both passes.
 marked=false;
 for(const auto& rule:Rules) {
    std::vector<SavedStat> input;
    bool packed = rule.kind==Kind::Trigger || rule.kind==Kind::Charges;
    unsigned layer=0;
    if(rule.kind==Kind::Class)layer=rule.classId;
    if(rule.kind==Kind::Tab)layer=17;
    if(rule.kind==Kind::Skill)layer=277;
    if(packed)layer=48*64+37;
    for(unsigned j=0;j<rule.size;++j){
        int value=rule.kind==Kind::Element?int(24+12*j):8;
        if(rule.kind==Kind::Charges)value=(40<<8)|11;
        input.push_back({uint64_t(rule.stats[j])<<32|layer,value*(1<<rule.shift),0});
    }
    auto* data=input.data();memcpy(list+0x30,&data,8);set(list+0x38,input.size());
    memset(ctx,0,sizeof ctx);set(ctx+0x2f8,4);
    for(bool high:{false,true}){
        amounts.clear();preview(source,ctx,nullptr,high);
        for(auto e:input) {
            assert(amounts[e.key]==unsigned(e.value));
            Interval span;bool covered=false;
            for(size_t j=0;j<W(ctx+0x2f0);++j){
                Property prop;memcpy(&prop,ctx+j*16,16);
                if(packed){
                    covered |= prop.code==rule.code && prop.param==48 && prop.high==37 &&
                               prop.low==(rule.kind==Kind::Charges?40:e.value);
                }else covered |= contribution(*ruleFor(prop.code),prop,e,span);
            }
            assert(covered);
            if(!packed)assert(span.lo==e.value && span.hi==e.value);
        }
    }
 }
 schema[0x15]=0;remember(source,3,6,2);assert(writes==6);
 puts("PASS native core 95032 call/restore, native compact/wide serialization with duplicate affixes, independent endpoint reconstruction, legacy fallback and uncompiled tables");
}
