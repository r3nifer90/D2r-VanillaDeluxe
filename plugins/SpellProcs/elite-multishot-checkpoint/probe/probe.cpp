#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <D2RLPlugin/context.h>
#include <D2RLPlugin/lifecycle_events.h>
#include "../project/spell-source/elite_multishot.h"
namespace {
using namespace D2RL;
const PluginContext* ctx=nullptr;
const LifecycleService* life=nullptr;
Lifecycle::ListenerHandle handles[4]={};
constexpr PluginInfo info={PluginInfoSize,4,"r3ni-elite-multishot-probe","Elite Multishot Probe","1.4.0","r3ni","Buffered read-only Spell Procs observations.",PluginFlags::ModScopedOnly|PluginFlags::Shared,{}};
struct Record{uint32_t type,cls;int32_t skill,missile,level;uint32_t enabled,primary,extras,reason;uint64_t tick=0;};
SRWLOCK lock=SRWLOCK_INIT;
struct Trajectory {uint64_t tick;uint32_t volley,guid;int32_t side;uint32_t kind,stage;int32_t x,y;uint32_t valid;};
Trajectory paths[640];unsigned pathUsed=0;
Record records[2000];unsigned used=0,ordinary=0,elite=0,deathCount=0,castCount=0,otherPairCount=0;wchar_t path[1024]={};
void log(const char* msg) noexcept {
 if(!path[0])return;
 HANDLE f=CreateFileW(path,FILE_APPEND_DATA,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
 if(f==INVALID_HANDLE_VALUE)return;DWORD n;WriteFile(f,msg,(DWORD)strlen(msg),&n,nullptr);WriteFile(f,"\r\n",2,&n,nullptr);CloseHandle(f);
}
void state(const char* label) noexcept {
 HMODULE h=GetModuleHandleW(L"R3niSpellProcs.dll");
 auto f=h?reinterpret_cast<uint32_t(__cdecl*)() noexcept>(GetProcAddress(h,"R3niSpellProcsCombatStateV1")):nullptr;
 char line[200];snprintf(line,sizeof(line),"ELITE_MS_STATUS %s module=%u export=%u state=0x%08x",label,h!=nullptr,f!=nullptr,f?f():0);log(line);
}
void flush() noexcept {
 AcquireSRWLockExclusive(&lock);
 
 HANDLE f=CreateFileW(path,FILE_APPEND_DATA,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
 if(f!=INVALID_HANDLE_VALUE){
  for(unsigned i=0;i<used;++i){auto&r=records[i];char line[300];int n=snprintf(line,sizeof(line),"ELITE_MS_EVENT tick=%llu type=%u class=%u eligible=%u skill=%d missile=%d level=%d triplet=%u primary=%u extras=%u reason=%u\r\n",r.tick,r.type,r.cls,EliteMultishot::Eligible(1,r.cls),r.skill,r.missile,r.level,r.enabled,r.primary,r.extras,r.reason);DWORD wrote;if(n>0&&n<(int)sizeof(line))WriteFile(f,line,n,&wrote,nullptr);}
  for(unsigned i=0;i<pathUsed;++i){auto&r=paths[i];char line[240];int n=snprintf(line,sizeof(line),"ELITE_MS_PATH tick=%llu volley=%u guid=%u side=%d missile=%u stage=%u x=%d y=%d valid=%u\r\n",r.tick,r.volley,r.guid,r.side,r.kind,r.stage,r.x,r.y,r.valid);DWORD w;if(n>0&&n<(int)sizeof(line))WriteFile(f,line,n,&w,nullptr);}
  pathUsed=0;
  char summary[240];int n=snprintf(summary,sizeof(summary),"ELITE_MS_COUNTS casts=%u valid_pairs=%u other_pairs=%u ordinary=%u deaths=%u stored=%u\r\n",castCount,elite,otherPairCount,ordinary,deathCount,used);DWORD wrote;if(n>0&&n<(int)sizeof(summary))WriteFile(f,summary,n,&wrote,nullptr);
  CloseHandle(f);used=0;
 }
 ReleaseSRWLockExclusive(&lock);
}
void game(const PluginContext*,const Lifecycle::GameplayEvent* e,void*) noexcept {
 if(!e)return;
 if(e->kind==Lifecycle::GameplayEventKind::GameLeft){flush();state("left");}
 else if(e->kind==Lifecycle::GameplayEventKind::GameJoined){flush();AcquireSRWLockExclusive(&lock);elite=ordinary=deathCount=castCount=otherPairCount=0;ReleaseSRWLockExclusive(&lock);state("joined");}
 else state("ready");
}
void died(const PluginContext*,const Lifecycle::MonsterDeathEvent* e,void*) noexcept {
 if(!e)return;bool ok=EliteMultishot::Eligible(1,e->monster.classId);if(!ok)return;
 // Bounded boss deaths buffered like projectile records (type 100 is the marker).
 if(!TryAcquireSRWLockExclusive(&lock))return;
 if(deathCount++<40&&used<2000)records[used++]={100,e->monster.classId,-1,-1,0,0,0,0,0,GetTickCount64()};
 ReleaseSRWLockExclusive(&lock);
}
}
extern "C" __declspec(dllexport) void R3niEliteMultishotObserveV2(uint32_t type,uint32_t cls,int32_t skill,int32_t missile,int32_t level,uint32_t enabled,uint32_t primary,uint32_t extras,uint32_t reason) noexcept {
 if(!TryAcquireSRWLockExclusive(&lock))return;
 bool ok=EliteMultishot::Eligible(1,cls);
 bool accept=false;
 if(type==101||type==102)accept=castCount++<1000;
 else if(ok&&reason==2)accept=otherPairCount++<300;
 else if(ok)accept=elite++<500;
 else accept=ordinary++<60;
 if(used<2000&&accept)records[used++]={type,cls,skill,missile,level,enabled,primary,extras,reason,GetTickCount64()};
 ReleaseSRWLockExclusive(&lock);
}
extern "C" __declspec(dllexport) void R3niEliteTrajectoryObserveV1(uint32_t volley,uint32_t guid,int32_t side,uint32_t kind,uint32_t stage,int32_t x,int32_t y,uint32_t valid) noexcept {
 if(!TryAcquireSRWLockExclusive(&lock))return;
 if(pathUsed<640)paths[pathUsed++]={GetTickCount64(),volley,guid,side,kind,stage,x,y,valid};
 ReleaseSRWLockExclusive(&lock);
}
extern "C" __declspec(dllexport) const D2RL::PluginInfo* D2RLoaderGetPluginInfo() noexcept{return &info;}
extern "C" __declspec(dllexport) bool D2RLoaderLoadPlugin(const D2RL::PluginContext* c) noexcept {
 if(!D2RL::HasContext(c))return false;ctx=c;
 HMODULE self=nullptr; if(GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,reinterpret_cast<LPCWSTR>(&D2RLoaderLoadPlugin),&self)){
 DWORD n=GetModuleFileNameW(self,path,1024);if(n>0&&n<1000){while(n&&path[n-1]!=L'\\')--n;wcscpy(path+n,L"r3ni-elite-multishot-probe.log");}else path[0]=0;
 }
 log("ELITE_MS_PROBE 1.4; tick=monotonic milliseconds; type=102 cast begin primary=mode extras=unit id; type=101 cast result primary=success extras=unit id reason=duration ms; type=1 missile; reason 0=enabled 1=scope/params 2=pair 3=owner 4=descendant 5=origin-position 6=target-position 7=aim-mode 8=coordinates; type=100 death");
 if(c->QueryService(&life)==ServiceQueryResult::Success&&life&&life->serviceVersion==1&&life->serviceSize>=LifecycleServiceSize){
  Lifecycle::GameplayEventKind kinds[]={Lifecycle::GameplayEventKind::GameJoined,Lifecycle::GameplayEventKind::LocalPlayerReady,Lifecycle::GameplayEventKind::GameLeft};
  for(unsigned i=0;i<3;++i){Lifecycle::GameplayEventListener l={.structSize=Lifecycle::GameplayEventListenerSize,.kind=kinds[i],.callback=game};if(life->registerGameplayEventListener){auto r=life->registerGameplayEventListener(c,&l,&handles[i]);char b[100];snprintf(b,sizeof(b),"lifecycle kind=%u result=%u",(unsigned)kinds[i],(unsigned)r);log(b);}}
  Lifecycle::MonsterDeathListener d={.structSize=Lifecycle::MonsterDeathListenerSize,.callback=died};if(life->registerMonsterDeathListener){auto r=life->registerMonsterDeathListener(c,&d,&handles[3]);char b[100];snprintf(b,sizeof(b),"death registration=%u",(unsigned)r);log(b);}
 }
 state("loaded");return true;
}
extern "C" __declspec(dllexport) void D2RLoaderUnloadPlugin() noexcept {
 flush();state("unload");
 if(ctx&&life){for(unsigned i=0;i<3;++i)if(handles[i]&&life->unregisterGameplayEventListener)life->unregisterGameplayEventListener(ctx,handles[i]);if(handles[3]&&life->unregisterMonsterDeathListener)life->unregisterMonsterDeathListener(ctx,handles[3]);}ctx=nullptr;
}
