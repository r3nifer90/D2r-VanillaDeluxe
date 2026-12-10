#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <initializer_list>
#include <D2RLPlugin/context.h>
#include <D2RLPlugin/lifecycle_events.h>
#include <D2RLPlugin/item.h>
#include <D2RLPlugin/shared_events.h>
#include <D2RLPlugin/localization.h>
extern "C" void* memset(void* p,int c,size_t n){auto* b=(volatile unsigned char*)p;while(n--)*b++=(unsigned char)c;return p;}
extern "C" void* memcpy(void* p,const void* q,size_t n){auto* a=(volatile unsigned char*)p;auto* b=(const volatile unsigned char*)q;while(n--)*a++=*b++;return p;}
extern "C" int memcmp(const void* p,const void* q,size_t n){auto* a=(const unsigned char*)p;auto* b=(const unsigned char*)q;while(n--){if(*a!=*b)return *a<*b?-1:1;++a;++b;}return 0;}
namespace EthTooltip {
using namespace D2RL;
const ItemService* items=nullptr;
const SharedEventService* events=nullptr;
const LocalizationService* loc=nullptr;
const PluginContext* context=nullptr;
SharedEvents::ListenerHandle listener=0;
bool eligible(const Items::ItemInfo& item) noexcept {
 return item.quality==Items::Quality::Set && (item.stateFlags&Items::ItemStateEthereal)!=0 && item.container!=Items::ItemContainer::Ground;
}
void tooltip(const PluginContext* ctx,SharedEvents::ItemTooltipEvent* e,void*) noexcept {
 if(!e||e->structSize<SharedEvents::ItemTooltipEventSize||!e->item||!e->text||!e->capacity||!items)return;
 Items::ItemInfo item{};item.structSize=Items::ItemInfoSize;
 if(items->getItemInfo(ctx,e->item,&item)!=Items::Result::Success||!eligible(item))return;
 char label[256]{};
 uint32_t needed=0;
 if(!loc||!loc->getStringById||loc->getStringById(ctx,22745,label,sizeof(label),&needed)!=Localization::Result::Success||!label[0])
  memcpy(label,"Ethereal (Cannot be Repaired)",sizeof("Ethereal (Cannot be Repaired)"));
 label[sizeof(label)-1]=0;
 // D2R UTF-8 color escape: blue, then reset to neutral white.
 constexpr char blue[]="\xc3\xbf""c3";constexpr char reset[]="\xc3\xbf""c0";
 size_t n=0;while(label[n])++n;
 constexpr auto prefix=sizeof(blue)-1,suffix=sizeof(reset)-1;
 if(prefix+n+suffix+1>e->capacity)return;
 memcpy(e->text,blue,prefix);memcpy(e->text+prefix,label,n);
 memcpy(e->text+prefix+n,reset,suffix+1);
 e->length=static_cast<uint32_t>(prefix+n+suffix);
}

bool start(const D2RL::PluginContext* ctx) noexcept {
 using namespace D2RL;
 if(!HasContext(ctx))return false;
 if(ctx->QueryService(&items)!=ServiceQueryResult::Success||!HasItemServiceField(items,offsetof(ItemService,getItemInfo)+sizeof(Items::GetItemInfoFn))||!items->getItemInfo)return false;
 if(ctx->QueryService(&events)!=ServiceQueryResult::Success||!HasSharedEventServiceField(events,SharedEventServiceSize)||!events->registerItemTooltipListener)return false;
 if(ctx->QueryService(&loc)!=ServiceQueryResult::Success||!HasLocalizationServiceField(loc,LocalizationServiceSize))loc=nullptr;
 SharedEvents::ItemTooltipListener l{};
 l.structSize=SharedEvents::ItemTooltipListenerSize;l.region=SharedEvents::ItemTooltipRegion::Attributes;l.position=SharedEvents::ItemTooltipPosition::Bottom;l.anchor=SharedEvents::ItemTooltipAnchor::None;l.fallback=SharedEvents::ItemTooltipFallback::RegionBottom;l.callback=tooltip;
 if(events->registerItemTooltipListener(ctx,&l,&listener)!=SharedEvents::Result::Success)return false;
 context=ctx;return true;
}

void stop() noexcept {
 if(context&&events&&listener&&events->unregisterItemTooltipListener)events->unregisterItemTooltipListener(context,listener);
 listener=0;context=nullptr;items=nullptr;events=nullptr;loc=nullptr;
}

}

namespace Rare {
using namespace D2RL;
#include "native_contracts.h"
const PluginContext* context=nullptr;const LifecycleService* lifecycle=nullptr;
uintptr_t base=0;DWORD tls=TLS_OUT_OF_INDEXES;bool installed=false;
volatile LONG active=0;
using RareFn=int(__fastcall*)(void*,void*);
using RandomFn=uint32_t(__fastcall*)(void*,uint32_t);
using SideFn=uint32_t(__fastcall*)(void*,int);
using TypeFn=int(__fastcall*)(void*);
using RowFn=const unsigned char*(__fastcall*)(uint8_t,int);
using SelectFn=int(__fastcall*)(void*,int,int,int,int,int,int);
using ApplyFn=void(__fastcall*)(int,void*,void*,const void*,int,int);
using RequiredFn=int(__fastcall*)(void*,void*);
RareFn originalRare=nullptr;RandomFn originalRandom=nullptr;
SideFn prefix=nullptr,suffix=nullptr;TypeFn itemType=nullptr;
RowFn row=nullptr;SelectFn select=nullptr;ApplyFn apply=nullptr;RequiredFn required=nullptr;
constexpr uintptr_t RareRva=0x58bba0,RandomRva=0x367160;
constexpr unsigned char RareBytes[]={0x48,0x89,0x54,0x24,0x10,0x55,0x56,0x57,0x41,0x55,0x41,0x57,0x48,0x83,0xec,0x60};
constexpr unsigned char RandomBytes[]={0x8b,0x01,0x4c,0x69,0xc0,0xc5,0x90,0xc6,0x6a,0x8b,0x41,0x04,0x4c,0x03,0xc0,0x49,0x8b,0xc0,0x44,0x89,0x01};
bool Equal(const char* a,const char* b){if(!a||!b)return false;while(*a&&*a==*b){++a;++b;}return *a==*b;}
bool Readable(uintptr_t p,size_t n){if(!p||p+n<p)return false;uintptr_t end=p+n;while(p<end){MEMORY_BASIC_INFORMATION m={};if(!VirtualQuery((void*)p,&m,sizeof(m))||m.State!=MEM_COMMIT||(m.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;uintptr_t next=(uintptr_t)m.BaseAddress+m.RegionSize;if(next<=p)return false;p=next;}return true;}
template<class T>bool Read(const void* p,size_t off,T& out){uintptr_t a=(uintptr_t)p+off;if(!p||!Readable(a,sizeof(T)))return false;memcpy(&out,(void*)a,sizeof(T));return true;}
struct Error {DWORD value=GetLastError();~Error(){SetLastError(value);}};
struct Scope {void* item;Scope* previous=nullptr;unsigned target=0;bool nightmare;Scope(void* p,bool nm):item(p),nightmare(nm){Error keep;previous=(Scope*)TlsGetValue(tls);TlsSetValue(tls,this);}~Scope(){Error keep;TlsSetValue(tls,previous);}};
__attribute__((noinline)) uint32_t __fastcall Random(void* seed,uint32_t maximum){
 uint32_t result=originalRandom(seed,maximum);Error keep;
 if(InterlockedCompareExchange(&active,0,0)&&maximum==8&&(uintptr_t)__builtin_return_address(0)==base+0x58bc9d){
  auto* scope=(Scope*)TlsGetValue(tls);
  if(scope&&scope->target==0){
   if(scope->nightmare){
    constexpr unsigned counts[]={4,4,5,5,6,6,7,8};scope->target=counts[result&7];
    // Three native affixes leave a duplicate opportunity even at target four.
    return 0;
   }
   while(result>=6)result=originalRandom(seed,8);
   scope->target=5+result;
   return 1;
  }
 }
 return result;
}
bool Eligible(void* item,uint8_t& bank,bool& nightmare){
 uint32_t kind=0,quality=0;void* data=nullptr;void* game=nullptr;uint8_t difficulty=0,gameBank=0;
 if(!Read(item,0,kind)||kind!=4||!Read(item,0x10,data)||!Read(data,0,quality)||quality!=6||!Read(item,0x1bd,bank)||bank<2||bank>3||!Read(item,0xd8,game)||!Read(game,0x104,difficulty)||difficulty<1||difficulty>2||!Read(game,0x106,gameBank)||gameBank!=bank)return false;
 nightmare=difficulty==1;
 if(itemType(item)==58)return false;
 // Existing / loaded / already generated items are never upgraded again.
 for(int i=0;i<3;++i)if(prefix(item,i)||suffix(item,i))return false;
 return true;
}
unsigned Count(void* item,SideFn fn){unsigned n=0;for(int i=0;i<3;++i)if(fn(item,i))++n;return n;}
int Group(const unsigned char* record){int g=-1;if(!record||!Read(record,0x5c,g))return -1;return g;}
void RequireLevel(void* item,int level){
 int current=required(item,nullptr);if(current<0||current>255||level<=current||level>255)return;
 // item_levelreq is additive. Apply the positive difference through the same
 // permanent item-property path, rather than overwriting a unit base stat.
 alignas(16) unsigned char synthetic[0x8c]={};int none=-1,property=263,delta=level-current;
 for(unsigned off:{0x24u,0x34u,0x44u})memcpy(synthetic+off,&none,4);
 memcpy(synthetic+0x24,&property,4);memcpy(synthetic+0x2c,&delta,4);memcpy(synthetic+0x30,&delta,4);
 apply(0,nullptr,item,synthetic,0,0);
}
#include "RollRanges.h"
void Extend(void* item,uint8_t bank,unsigned target,bool nightmare){
 const unsigned perSide=nightmare?4:5,maxTotal=nightmare?8:10;
 unsigned np=Count(item,prefix),ns=Count(item,suffix);if(np>3||ns>3||target<4||target>maxTotal)return;
 struct Entry {int id,group;bool isPrefix;};Entry entries[10]={};unsigned used=0;bool repeated=false;
 for(int i=0;i<3;++i)for(SideFn fn:{prefix,suffix}){int id=(int)fn(item,i);if(id){int g=Group(row(bank,id));if(g<0)return;entries[used++]={id,g,fn==prefix};}}
 void* data=nullptr;if(!Read(item,0x10,data))return;
 void* seed=(unsigned char*)data+4;
 unsigned extraSlot=0;
 while(np+ns<target){
  if(np>=perSide&&ns>=perSide)break;
  bool wantPrefix=np<perSide&&(ns>=perSide||originalRandom(seed,2)!=0);bool success=false;
  for(unsigned attempt=0;attempt<64&&!success;++attempt){
   if((wantPrefix?np:ns)>=perSide){wantPrefix=!wantPrefix;continue;}
   // Only an exact already eligible affix can be repeated. Never substitute
   // another tier from its group. One duplicate consumes one of the target slots.
   int id=0;bool repeatCandidate=false;
   bool tryRepeat=false;
   if(!repeated&&attempt==0){
    if(nightmare){unsigned roll;do{roll=originalRandom(seed,16);}while(roll>=10);tryRepeat=roll==0;}
    else tryRepeat=originalRandom(seed,4)==0;
   }
   if(tryRepeat){
    unsigned candidates[10],count=0;
    for(unsigned j=0;j<used;++j)if(entries[j].isPrefix==wantPrefix)candidates[count++]=j;
    if(count){unsigned pick;do{pick=originalRandom(seed,8);}while(pick>=count);
     id=entries[candidates[pick]].id;repeatCandidate=true;}
   }
   if(!id)id=select(item,1,1,0,wantPrefix?1:0,0,0);
   if(id<=0){wantPrefix=!wantPrefix;continue;}
   const unsigned char* record=row(bank,id);int group=Group(record);if(group<0)continue;
   unsigned groupCount=0;bool exact=false;
   for(unsigned j=0;j<used;++j)if(entries[j].group==group){++groupCount;if(entries[j].id==id&&entries[j].isPrefix==wantPrefix)exact=true;}
   if(repeatCandidate){if(repeated||groupCount!=1||!exact)continue;}
   else if(groupCount)continue;
   alignas(16) unsigned char chosen[0x8c];if(!Readable((uintptr_t)record,sizeof(chosen)))continue;memcpy(chosen,record,sizeof(chosen));
   apply(0,nullptr,item,chosen,0,0);
   RequireLevel(item,chosen[0x65]);
   RollRanges::remember(item,bank,extraSlot++,id);
   entries[used++]={id,group,wantPrefix};
   if(repeatCandidate)repeated=true;
   if(wantPrefix)++np;else ++ns;
   success=true;
  }
  if(!success)break;
 }
}
int __fastcall Generate(void* item,void* drop){
 if(!InterlockedCompareExchange(&active,0,0))return originalRare(item,drop);
 uint8_t bank=0;bool nightmare=false,eligible=false;{Error keep;eligible=Eligible(item,bank,nightmare);}
 if(!eligible)return originalRare(item,drop);
 Scope scope(item,nightmare);int result=originalRare(item,drop);
 if(result&&scope.target){Error keep;Extend(item,bank,scope.target,scope.nightmare);}
 return result;
}
#include "UniqueShieldPointmods.h"
#include "EditorItems.h"
void __cdecl Tables(const PluginContext* ctx,const Lifecycle::DataTablesLoadedEvent*,void*) noexcept {
 if (!UniqueShields::start(ctx)) ctx->LogWarn("Rare Affixes: unique shield pointmods unavailable for this build.");
 if (!EditorItems::start(static_cast<unsigned char*>(GetModuleHandleW(L"D2RCore.dll")), UniqueShields::nativeApply != nullptr)) ctx->LogWarn("Hero Studio: first-load item properties unavailable.");
 if(installed){InterlockedExchange(&active,1);return;}
 HMODULE core=GetModuleHandleW(L"D2RCore.dll");select=(SelectFn)GetProcAddress(core,"SelectExpansionMagicAffix");required=(RequiredFn)GetProcAddress(core,"ReadWideItemLevelRequirement");
 if(!core||!select||!required){ctx->LogError("Rare Affixes: required native item services unavailable.");return;}
 for(const auto& c:Contracts)if(!Readable(base+c.rva,24)||memcmp((void*)(base+c.rva),c.bytes,24)){ctx->LogError("Rare Affixes: native item contract mismatch.");return;}
 prefix=(SideFn)(base+0x36cd50);suffix=(SideFn)(base+0x36cde0);itemType=(TypeFn)(base+0x372c90);row=(RowFn)(base+0x314250);apply=(ApplyFn)(base+0x3d3670);
 if(!Readable(base+RareRva,sizeof(RareBytes))||memcmp((void*)(base+RareRva),RareBytes,sizeof(RareBytes))||!Readable(base+RandomRva,sizeof(RandomBytes))||memcmp((void*)(base+RandomRva),RandomBytes,sizeof(RandomBytes))){ctx->LogError("Rare Affixes: unsupported native game build.");return;}
 if(!ctx->InstallInlineHook(RandomRva,RandomBytes,sizeof(RandomBytes),Random,&originalRandom)||!ctx->InstallInlineHook(RareRva,RareBytes,sizeof(RareBytes),Generate,&originalRare)){ctx->LogError("Rare Affixes: native hook installation failed.");return;}
 if(!RollRanges::start(core))ctx->LogWarn("Rare Affixes: extra roll preview unavailable for this core.");
 installed=true;InterlockedExchange(&active,1);
}
const PluginInfo info={sizeof(PluginInfo),4,"r3ni-rare-affixes","Rare Affixes","0.1.7","r3ni","Nightmare: 4-8 affixes, 10% duplicate attempt; Hell: 5-10, 25%; at most one pair; jewels unchanged. Ethereal set tooltip.",PluginFlags::ModScopedOnly|PluginFlags::NativeHooks|PluginFlags::Shared,{}};
}
extern "C" __declspec(dllexport) const D2RL::PluginInfo* D2RLoaderGetPluginInfo() noexcept{return &Rare::info;}
extern "C" __declspec(dllexport) bool D2RLoaderLoadPlugin(const D2RL::PluginContext* ctx) noexcept{
 using namespace Rare;if(!HasContext(ctx)||!ctx->GetApi()||!Equal(ctx->activeMod,"VanillaDeluxe")||ctx->loadScope!=LoadScope::Mod)return false;
 context=ctx;base=ctx->exeBase;tls=TlsAlloc();if(tls==TLS_OUT_OF_INDEXES)return false;
 if(ctx->QueryService(&lifecycle)!=ServiceQueryResult::Success||!lifecycle||lifecycle->serviceVersion!=1||lifecycle->serviceSize<LifecycleServiceSize||!lifecycle->registerDataTablesLoadedListener){TlsFree(tls);tls=TLS_OUT_OF_INDEXES;return false;}
 Lifecycle::DataTablesLoadedListener listener{sizeof(listener),0,Tables,nullptr};Lifecycle::ListenerHandle handle=0;
 if(lifecycle->registerDataTablesLoadedListener(ctx,&listener,&handle)!=Lifecycle::Result::Success){TlsFree(tls);tls=TLS_OUT_OF_INDEXES;return false;}if(!EthTooltip::start(ctx))ctx->LogWarn("Rare Affixes: ethereal set tooltip unavailable; rare generation unchanged.");return true;
}
extern "C" __declspec(dllexport) void D2RLoaderUnloadPlugin() noexcept{EthTooltip::stop();using namespace Rare;InterlockedExchange(&active,0);EditorItems::stop();RollRanges::stop();if(tls!=TLS_OUT_OF_INDEXES){TlsFree(tls);tls=TLS_OUT_OF_INDEXES;}installed=false;context=nullptr;}
#ifdef RARE_FIXTURE
extern "C" __declspec(dllexport) void RareFixtureInit(uintptr_t nativeBase,void** functions){using namespace Rare;base=nativeBase;originalRare=(RareFn)functions[0];originalRandom=(RandomFn)functions[1];prefix=(SideFn)functions[2];suffix=(SideFn)functions[3];itemType=(TypeFn)functions[4];row=(RowFn)functions[5];select=(SelectFn)functions[6];apply=(ApplyFn)functions[7];required=(RequiredFn)functions[8];tls=TlsAlloc();InterlockedExchange(&active,1);}
extern "C" __declspec(dllexport) int RareFixtureGenerate(void* item,void* drop){return Rare::Generate(item,drop);}
extern "C" __declspec(dllexport) uint32_t RareFixtureContextSize(){return sizeof(D2RL::PluginContext);}
extern "C" __declspec(dllexport) uintptr_t RareFixtureRandom(){return (uintptr_t)Rare::Random;}
#endif
extern "C" BOOL WINAPI DllMain(HINSTANCE,DWORD,LPVOID){return TRUE;}

