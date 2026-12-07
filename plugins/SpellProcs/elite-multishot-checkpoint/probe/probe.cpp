#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include <D2RLPlugin/context.h>
#include <D2RLPlugin/lifecycle_events.h>
#include "../project/spell-source/elite_multishot.h"
namespace {
using namespace D2RL;
const PluginContext* ctx=nullptr;
const LifecycleService* life=nullptr;
Lifecycle::ListenerHandle listener=0,deathListener=0;
volatile LONG count=0,other=0,deaths=0;
constexpr PluginInfo info={PluginInfoSize,4,"r3ni-elite-multishot-probe","Elite Multishot Probe","1.0.0","r3ni","Read-only optional Spell Procs missile observation.",PluginFlags::ModScopedOnly|PluginFlags::Shared,{}};
void log(const char* text) noexcept {if(ctx)ctx->LogInfo(text);}
void state() noexcept {
 HMODULE h=GetModuleHandleW(L"R3niSpellProcs.dll");
 auto f=h?reinterpret_cast<uint32_t(__cdecl*)() noexcept>(GetProcAddress(h,"R3niSpellProcsCombatStateV1")):nullptr;
 char line[180];snprintf(line,sizeof(line),"ELITE_MS_STATUS module=%u export=%u state=0x%08x (low byte 2=active, 3=rejected)",h!=nullptr,f!=nullptr,f?f():0);
 log(line);
}
void joined(const PluginContext*,const Lifecycle::GameplayEvent*,void*) noexcept {InterlockedExchange(&count,0);InterlockedExchange(&other,0);InterlockedExchange(&deaths,0);state();}
void died(const PluginContext*,const Lifecycle::MonsterDeathEvent* e,void*) noexcept {
 if(!e)return;
 // SDK exposes identity independently of missile creation; confirms boss presence even if no missile hook fires.
 char line[180];snprintf(line,sizeof(line),"ELITE_MS_DEATH class=%u eligible=%u records=%ld",e->monster.classId,EliteMultishot::Eligible(1,e->monster.classId),InterlockedCompareExchange(&count,0,0));if(EliteMultishot::Eligible(1,e->monster.classId)||InterlockedIncrement(&deaths)<=60)log(line);
}
}
extern "C" __declspec(dllexport) void R3niEliteMultishotObserveV1(uint32_t type,uint32_t cls,int32_t skill,int32_t missile,int32_t level,uint32_t enabled,uint32_t primary,uint32_t extras) noexcept {
 if(EliteMultishot::Eligible(type,cls)){if(InterlockedIncrement(&count)>500)return;}else if(InterlockedIncrement(&other)>60)return;
 char line[256];snprintf(line,sizeof(line),"ELITE_MS_CREATE type=%u class=%u eligible=%u skill=%d missile=%d level=%d triplet=%u primary=%u extras=%u",type,cls,EliteMultishot::Eligible(type,cls),skill,missile,level,enabled,primary,extras);log(line);
}
extern "C" __declspec(dllexport) const D2RL::PluginInfo* D2RLoaderGetPluginInfo() noexcept{return &info;}
extern "C" __declspec(dllexport) bool D2RLoaderLoadPlugin(const D2RL::PluginContext* c) noexcept {
 if(!D2RL::HasContext(c))return false;ctx=c;
 if(c->QueryService(&life)==ServiceQueryResult::Success&&life&&life->serviceVersion==1&&life->serviceSize>=LifecycleServiceSize){
  Lifecycle::GameplayEventListener l={.structSize=Lifecycle::GameplayEventListenerSize,.kind=Lifecycle::GameplayEventKind::GameJoined,.callback=joined};
  life->registerGameplayEventListener(c,&l,&listener);
  Lifecycle::MonsterDeathListener d={.structSize=Lifecycle::MonsterDeathListenerSize,.callback=died};
  if(life->registerMonsterDeathListener)life->registerMonsterDeathListener(c,&d,&deathListener);
 }
 log("ELITE_MS_PROBE_READY limit=500; optional observer; no hooks installed");state();return true;
}
extern "C" __declspec(dllexport) void D2RLoaderUnloadPlugin() noexcept {
 if(ctx&&life){if(listener)life->unregisterGameplayEventListener(ctx,listener);if(deathListener&&life->unregisterMonsterDeathListener)life->unregisterMonsterDeathListener(ctx,deathListener);}ctx=nullptr;
}
