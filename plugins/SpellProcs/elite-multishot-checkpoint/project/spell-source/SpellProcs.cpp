#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <D2RLPlugin/context.h>
#include <D2RLPlugin/lifecycle_events.h>
#include "sites.h"
#include "elite_multishot.h"
#include "wide_event_contract.hpp"

extern "C" void* memset(void* p,int v,size_t n){auto* b=static_cast<volatile unsigned char*>(p);while(n--)*b++=static_cast<unsigned char>(v);return p;}
extern "C" void* memcpy(void* p,const void* q,size_t n){auto* b=static_cast<volatile unsigned char*>(p);auto* a=static_cast<const volatile unsigned char*>(q);while(n--)*b++=*a++;return p;}
extern "C" int memcmp(const void* p,const void* q,size_t n){auto* a=static_cast<const unsigned char*>(p);auto* b=static_cast<const unsigned char*>(q);while(n--){if(*a!=*b)return *a<*b?-1:1;++a;++b;}return 0;}

#include "combat_observer_api.h"
namespace SP {struct PreserveError {DWORD value=GetLastError();~PreserveError() noexcept {SetLastError(value);}};}
#include "wide_event_bridge.hpp"

namespace SP {
using namespace D2RL;
namespace Wide=ruffneckk::cast_triggers::wide_events;
const PluginContext* context=nullptr;
const LifecycleService* lifecycle=nullptr;
Lifecycle::ListenerHandle tablesHandle=0,gameHandles[2]={};
uintptr_t base=0,core=0;
DWORD tls=TLS_OUT_OF_INDEXES;
volatile LONG active=0,activation=0;
volatile LONG diagnosticPresent=0;

SRWLOCK cacheLock=SRWLOCK_INIT;

struct Text {
 char value[768]={};size_t n=0;
 void Add(const char* s){while(*s&&n<766)value[n++]=*s++;value[n]=0;}
 void Num(uint64_t x){char b[24];int i=0;do{b[i++]=static_cast<char>('0'+x%10);x/=10;}while(x);while(i&&n<766)value[n++]=b[--i];value[n]=0;}
};
void Log(const char* s,bool error=false) noexcept {if(context){if(error)context->LogError(s);}}
bool Running() noexcept {return InterlockedCompareExchange(&active,0,0)!=0;}

bool Readable(uintptr_t p,size_t n) noexcept {
 if(!p||p+n<p)return false;const uintptr_t end=p+n;
 while(p<end){MEMORY_BASIC_INFORMATION m={};if(!VirtualQuery(reinterpret_cast<void*>(p),&m,sizeof(m))||m.State!=MEM_COMMIT||(m.Protect&(PAGE_NOACCESS|PAGE_GUARD))||!(m.Protect&0xff))return false;const auto next=reinterpret_cast<uintptr_t>(m.BaseAddress)+m.RegionSize;if(next<=p)return false;p=next;}return true;
}
template<class T> bool Read(const void* p,size_t offset,T& result) noexcept {auto a=reinterpret_cast<uintptr_t>(p)+offset;if(!Readable(a,sizeof(T)))return false;memcpy(&result,reinterpret_cast<void*>(a),sizeof(T));return true;}
bool Equal(const char* a,const char* b) noexcept {if(!a||!b)return false;while(*a&&*b){char x=*a++,y=*b++;if(x>='A'&&x<='Z')x+=32;if(y>='A'&&y<='Z')y+=32;if(x!=y)return false;}return *a==*b;}
template<size_t N> bool Match(uintptr_t at,const uint8_t (&bytes)[N]) noexcept {return Readable(at,N)&&memcmp(reinterpret_cast<void*>(at),bytes,N)==0;}
bool Player(void* p,uint32_t* id=nullptr) noexcept {uint32_t type=99,n=0;if(!Read(p,0,type)||type!=0||!Read(p,8,n))return false;if(id)*id=n;return true;}
bool Automatic(void* p) noexcept {uint32_t f=0;return !Read(p,0x128,f)||(f&0x10000000u)!=0;}
uint32_t Frame(void* game) noexcept {uint32_t f=0;Read(game,0x170,f);return f;}

using SkillFn=int32_t(__fastcall*)(void*,void*,int32_t,int32_t,int32_t,int32_t,int32_t) noexcept;
using CreateFn=void*(__fastcall*)(void*,void*) noexcept;
using DoFn=int32_t(__fastcall*)(void*,void*) noexcept;
using HitFn=int32_t(__fastcall*)(void*,void*,void*,int32_t) noexcept;
using ReportFn=void(__fastcall*)(void*,void*,void*,void*) noexcept;
using TargetFn=void*(__fastcall*)(void*,void*) noexcept;
using LookupFn=void*(__fastcall*)(void*,int32_t,int32_t) noexcept;
using RecordFn=const uint8_t*(__fastcall*)(uint8_t,int32_t) noexcept;
using DispatchFn=int32_t(__fastcall*)(void*,int32_t,void*,void*,void*,void*) noexcept;
using PositionFn=int32_t(__fastcall*)(void*,void*,int32_t,int32_t,int32_t,void*) noexcept;
using UnitFn=int32_t(__fastcall*)(void*,void*,int32_t,int32_t,void*,int32_t,int32_t) noexcept;
SkillFn originalSkill=nullptr;CreateFn originalCreate=nullptr;DoFn originalDo=nullptr;
HitFn originalHit=nullptr;ReportFn originalReport=nullptr;
PositionFn originalPosition=nullptr;UnitFn originalUnit=nullptr;
TargetFn getTarget=nullptr;LookupFn lookup=nullptr;RecordFn record=nullptr;DispatchFn dispatch=nullptr;
using UsedFn=void*(__fastcall*)(void*) noexcept;
UsedFn getUsed=nullptr;

// Frames are borrowed stack objects. No Unit*, Damage*, or frame pointer is
// retained after the native callback returns. TLS keeps host game threads apart.
struct Origin {void* game=nullptr;uint32_t owner=0,skill=0;bool manual=false;};
struct Invocation {Origin origin;int stat=0;Invocation* previous=nullptr;bool tripled=false;void* traceOwner=nullptr;uint32_t traceClass=0;};
Invocation* Current() noexcept {return tls==TLS_OUT_OF_INDEXES?nullptr:static_cast<Invocation*>(TlsGetValue(tls));}
struct Scope {
 Invocation invocation;
 Scope(Origin o,int stat=0):invocation{o,stat,Current()}{TlsSetValue(tls,&invocation);}
 ~Scope(){TlsSetValue(tls,invocation.previous);}
 Scope(const Scope&)=delete;Scope& operator=(const Scope&)=delete;
};

// Only proven descendants of manually cast spells are admitted. Unknown and
// item-proc projectiles cannot acquire eligibility merely by hitting a monster.
constexpr uint32_t CacheSize=65536,ProbeLimit=128;
struct Projectile {uintptr_t game=0;uint32_t guid=0,kind=0,owner=0,skill=0;uint8_t state=0;};
Projectile projectiles[CacheSize];
uint32_t Hash(uintptr_t game,uint32_t guid) noexcept {uint64_t x=(game>>4)^(static_cast<uint64_t>(guid)*0x9e3779b97f4a7c15ULL);x^=x>>33;return static_cast<uint32_t>(x)&(CacheSize-1);}
bool Identity(void* unit,uint32_t& guid,uint32_t& kind) noexcept {uint32_t t=99;return Read(unit,0,t)&&t==3&&Read(unit,4,kind)&&Read(unit,8,guid);}
Origin FindKey(void* game,uint32_t guid,uint32_t kind,bool remove=false) noexcept {
 Origin result={};
 const auto g=reinterpret_cast<uintptr_t>(game);const auto start=Hash(g,guid);
 AcquireSRWLockExclusive(&cacheLock);
 for(uint32_t i=0;i<ProbeLimit;++i){auto& r=projectiles[(start+i)&(CacheSize-1)];if(!r.state)break;if(r.state==1&&r.game==g&&r.guid==guid&&r.kind==kind){result={game,r.owner,r.skill,true};if(remove)r.state=2;break;}}
 ReleaseSRWLockExclusive(&cacheLock);return result;
}
void Remember(void* game,void* missile,Origin origin) noexcept {
 uint32_t guid=0,kind=0;if(!Identity(missile,guid,kind))return;
 const auto g=reinterpret_cast<uintptr_t>(game);const auto start=Hash(g,guid);int32_t slot=-1;bool found=false;
 AcquireSRWLockExclusive(&cacheLock);
 for(uint32_t i=0;i<ProbeLimit;++i){const uint32_t pos=(start+i)&(CacheSize-1);auto& r=projectiles[pos];
  if(r.state==1&&r.game==g&&r.guid==guid){slot=static_cast<int32_t>(pos);found=true;break;}
  if(r.state!=1&&slot<0)slot=static_cast<int32_t>(pos);
  if(!r.state)break;
 }
 if(slot>=0){auto& r=projectiles[slot];if(origin.manual){r={g,guid,kind,origin.owner,origin.skill,1};}else if(found)r.state=2;}
 ReleaseSRWLockExclusive(&cacheLock);

}
struct CastTicket {uintptr_t game=0;uint32_t owner=0,skill=0,cast=0;bool used=false;};
CastTicket castTickets[1024];
// The native cast ID (Unit+12c; Core SetUnitCastId ordinal 2005) is shared by
// all projectiles of one cast. Keep only integer identities, never Unit pointers.
bool CastOnce(void* game,void* player,uint32_t skill,bool rememberOnly=false) noexcept {
 uint32_t owner=0,cast=0;if(!Player(player,&owner)||!Read(player,0x12c,cast)||cast==0xffffffffu)return false;
 const uintptr_t g=reinterpret_cast<uintptr_t>(game);const uint32_t start=Hash(g,owner)&1023;
 bool first=false;AcquireSRWLockExclusive(&cacheLock);
 for(uint32_t n=0;n<1024;++n){auto& r=castTickets[(start+n)&1023];
  if(!r.used||(r.game==g&&r.owner==owner)){
   first=!r.used||r.skill!=skill||r.cast!=cast;
   r={g,owner,skill,cast,true};break;
  }
 }
 ReleaseSRWLockExclusive(&cacheLock);return rememberOnly||first;
}
void Reset() noexcept {AcquireSRWLockExclusive(&cacheLock);memset(projectiles,0,sizeof(projectiles));memset(castTickets,0,sizeof(castTickets));ReleaseSRWLockExclusive(&cacheLock);}

bool IsSpell(void* game,int32_t id,bool& repeating) noexcept {
 repeating=false;if(!game||!record||id<0||id>32767)return false;
 uint8_t bank=0;if(!Read(game,0x106,bank)||bank<2||bank>3)return false;
 const auto* r=record(bank,id);uint64_t flags=0;uint8_t anim=0,sequence=0;
 if(!r||!Read(r,0x24,flags)||!Read(r,0x30,anim)||!Read(r,0x32,sequence)||(flags&0x20))return false;
 repeating=(flags&(1ULL<<11))!=0;
 return anim==10||(anim==18&&(sequence==10||(repeating&&sequence==18)));
}

// This callback filters the existing event list, not the player stat array.
// Only the native CtC effect20 for the requested stat reaches Core. Its chance,
// wide skill/level encoding, RNG and target rules remain native and unchanged.
bool Filter(void* game,int event,void* owner,void* target,void*& damage,uint64_t key,Wide::Effect effect) {


 auto* invocation=Current();if(!Running()||!invocation||!invocation->stat){return false;}

 if(Wide::StatId(key)!=invocation->stat){return false;}
 if(reinterpret_cast<uintptr_t>(effect)!=core+Wide::Effect20Rva){return false;}
 damage=nullptr;return true;
}
void Dispatch(void* game,void* owner,void* target,int stat) noexcept {

 if(!Running()||!dispatch||!game||!Player(owner)||Automatic(owner))return;
 if(auto* now=Current();now&&now->stat){return;}
 Scope scope({},stat);Wide::Bridge bridge(nullptr,Filter,nullptr);
 // Attack stat has its melee-attempt registration on event 7. Hit stat has
 // its missile-hit registration on event 6. All unrelated event effects are
 // suppressed by the borrowed bridge and original event lists remain intact.

 dispatch(game,stat==195?7:6,owner,target,nullptr,&bridge);


}

bool FinalCrossbowAttack(void* unit,int32_t id) noexcept;
using EliteProbeFn=void(__cdecl*)(uint32_t,uint32_t,int32_t,int32_t,int32_t,uint32_t,uint32_t,uint32_t,uint32_t) noexcept;
void TraceCast(uint32_t cls,int32_t id,int32_t level,int32_t result) noexcept {
 PreserveError preserve;
 HMODULE h=GetModuleHandleW(L"r3ni-elite-multishot-probe.dll");
 if(!h)return;
 auto fn=reinterpret_cast<EliteProbeFn>(GetProcAddress(h,"R3niEliteMultishotObserveV2"));
 if(fn)fn(101,cls,id,-1,level,0,result!=0,0,0);
}
int32_t __fastcall Skill(void* game,void* unit,int32_t id,int32_t level,int32_t pay,int32_t item,int32_t effect) noexcept {

 if(!Running())return originalSkill(game,unit,id,level,pay,item,effect);
 uint32_t owner=0;bool repeating=false;
 const bool player=Player(unit,&owner);
 const bool manual=game&&pay==1&&!item&&!effect&&level>0&&player&&!Automatic(unit)
  &&!(Current()&&Current()->stat)&&(IsSpell(game,id,repeating)||FinalCrossbowAttack(unit,id));
 void* target=manual?getTarget(game,unit):nullptr;
 int32_t result=0;

 uint32_t traceClass=0;bool trace=false;
 if(!player&&InterlockedCompareExchange(&diagnosticPresent,0,0)){
  PreserveError preserve;uint32_t type=99;
  trace=Read(unit,0,type)&&type==1&&Read(unit,4,traceClass)&&EliteMultishot::Eligible(type,traceClass);
 }
 {Scope scope({game,owner,static_cast<uint32_t>(id),manual&&id!=12});
 if(trace){scope.invocation.traceOwner=unit;scope.invocation.traceClass=traceClass;}
 result=originalSkill(game,unit,id,level,pay,item,effect);}
 if(trace)TraceCast(traceClass,id,level,result);

 if(result&&manual){CastOnce(game,unit,static_cast<uint32_t>(id),true);Dispatch(game,unit,target,195);}
 return result;
}
} // namespace SP
#include "endgame_sets.h"
#include "spell_multishot.h"
namespace SP {
// The new crossbow explicitly grants its bow-attack marker. Ordinary weapons,
// monsters, automated item casts and unlisted skill IDs retain the old path.
// Use the existing successful SkillHandler call and native CtC dispatcher:
// one on-attack roll per accepted attack/volley, before any hit is required.
bool FinalCrossbowAttack(void* unit,int32_t id) noexcept {
 // Multiple Shot has no native melee-attempt event. Dispatch once after
 // the successful player SkillHandler call, never for individual arrows.
 if(id==12)return true;
 switch(id){case 0:case 6:case 7:case 11:case 12:case 16:case 21:case 22:case 26:case 27:case 31:break;default:return false;}
 return EndgameSets::getStat&&EndgameSets::getStat(unit,458,0)>0;
}
// Some native player/animation paths produce missiles without a borrowed
// SkillHandler frame. Recover only a direct, currently executing learned spell:
// actual SC/sequence mode, exact live used-skill row, matching missile skill,
// host game/bank, positive level, and no automatic/item-event context.
// An unknown missile scope is deliberately not eligible to become a new root.
Origin DirectSpellOrigin(void* game,void* params,void* owner,Invocation* current) noexcept {
 Origin none={};uint32_t uid=0,mode=0;uintptr_t actualGame=0;uint8_t bank=0,unitBank=0;
 int32_t sid=-1,level=0,itemOwner=0;uint16_t usedId=0xffff;uintptr_t row=0;
 if(!getUsed||!game||!Player(owner,&uid)||Automatic(owner)||
    !Read(params,0x3c,sid)||!Read(params,0x40,level)||sid<0||sid>32767||level<1||
    !Read(owner,0xd8,actualGame)||actualGame!=reinterpret_cast<uintptr_t>(game)||
    !Read(game,0x106,bank)||bank<2||bank>3||!Read(owner,0x1bd,unitBank)||unitBank!=bank||
    !Read(owner,0xc,mode)||(mode!=10&&mode!=18))return none;
 if(current&&(!current->origin.manual||current->stat||current->origin.game!=game||current->origin.owner!=uid||current->origin.skill!=static_cast<uint32_t>(sid)))return none;
 bool repeating=false;if(!IsSpell(game,sid,repeating))return none;
 void* used=getUsed(owner);
 if(!used||!Read(used,0,row)||!row||!Read(reinterpret_cast<void*>(row),0,usedId)||usedId!=sid||
    record(bank,sid)!=reinterpret_cast<const uint8_t*>(row)||!Read(used,0x4c,itemOwner)||itemOwner!=-1)return none;
 return {game,uid,static_cast<uint32_t>(sid),true};
}
void ObserveElite(const Multishot::Plan& plan,uint32_t primary,uint32_t extras) noexcept {
 // Only the relevant root pairs, avoid module lookup and extra memory reads on unrelated missiles.
 if(plan.ownerType!=1)return;
 PreserveError preserve;
 HMODULE h=GetModuleHandleW(L"r3ni-elite-multishot-probe.dll");if(!h)return;
 auto fn=reinterpret_cast<EliteProbeFn>(GetProcAddress(h,"R3niEliteMultishotObserveV2"));
 if(fn)fn(plan.ownerType,plan.ownerClass,plan.obsSkill,plan.obsMissile,plan.obsLevel,plan.enabled,primary,extras,plan.reason);
}
// Optional bounded diagnostic of simulated missile trajectories; no new hooks.
struct TraceEntry { void* game; uint32_t guid,kind,volley; int32_t side; unsigned samples; };
SRWLOCK trajectoryLock=SRWLOCK_INIT;
TraceEntry trajectory[128]={};
unsigned trajectoryUsed=0,volleyCounter=0;
using TrajectoryFn=void(__cdecl*)(uint32_t,uint32_t,int32_t,uint32_t,uint32_t,int32_t,int32_t,uint32_t) noexcept;
void EmitTrajectory(const TraceEntry& e,void* missile,uint32_t stage) noexcept {
 PreserveError preserve;
 HMODULE h=GetModuleHandleW(L"r3ni-elite-multishot-probe.dll");if(!h)return;
 auto fn=reinterpret_cast<TrajectoryFn>(GetProcAddress(h,"R3niEliteTrajectoryObserveV1"));if(!fn)return;
 int32_t x=0,y=0;bool valid=Multishot::Position(missile,x,y);
 fn(e.volley,e.guid,e.side,e.kind,stage,x,y,valid);
}
unsigned TraceVolley(const Multishot::Plan& plan) noexcept {
 if(!plan.enabled||!EliteMultishot::Eligible(plan.ownerType,plan.ownerClass)||!InterlockedCompareExchange(&diagnosticPresent,0,0))return 0;
 if(!TryAcquireSRWLockExclusive(&trajectoryLock))return 0;
 unsigned v=trajectoryUsed+3<=128?++volleyCounter:0;
 ReleaseSRWLockExclusive(&trajectoryLock);return v;
}
void TraceCreated(void* game,void* missile,unsigned volley,int side) noexcept {
 if(!volley||!missile)return;PreserveError preserve;
 uint32_t guid=0,kind=0;if(!Identity(missile,guid,kind))return;
 TraceEntry e{game,guid,kind,volley,side,0};
 if(!TryAcquireSRWLockExclusive(&trajectoryLock))return;
 bool stored=trajectoryUsed<128;if(stored)trajectory[trajectoryUsed++]=e;
 ReleaseSRWLockExclusive(&trajectoryLock);
 if(stored)EmitTrajectory(e,missile,0);
}
void TraceStep(void* game,void* missile,uint32_t guid,uint32_t kind) noexcept {
 if(!InterlockedCompareExchange(&diagnosticPresent,0,0))return;
 switch(kind){case 58:case 59:case 91:case 62:case 96:case 192:case 55:case 755:case 478:case 697:break;default:return;}
 PreserveError preserve;
 if(!TryAcquireSRWLockExclusive(&trajectoryLock))return;
 TraceEntry copy{};bool found=false;
 for(unsigned i=0;i<trajectoryUsed;++i){auto& e=trajectory[i];
  if(e.game==game&&e.guid==guid&&e.kind==kind&&e.samples<4){++e.samples;copy=e;found=true;break;}}
 ReleaseSRWLockExclusive(&trajectoryLock);
 if(found)EmitTrajectory(copy,missile,copy.samples);
}
void* __fastcall Create(void* game,void* params) noexcept {

 if(!Running())return originalCreate(game,params);
 Origin origin={};auto* current=Current();void* owner=nullptr;uint32_t id=0;
 Read(params,8,owner);
 if(current&&!current->stat&&current->origin.manual&&current->origin.game==game
   &&Read(params,8,owner)&&Player(owner,&id)&&id==current->origin.owner&&!Automatic(owner))origin=current->origin;
 bool recovered=false;
 if(!origin.manual){origin=DirectSpellOrigin(game,params,owner,current);recovered=origin.manual;}
 // An unproven nested creation shadows the source as well. This prevents an
 // automatic descendant from inheriting the surrounding manual spell frame.


 EndgameSets::MissileChoice choice(params);
 Multishot::Plan triplet(params);
 Scope scope(origin);if(triplet.enabled)scope.invocation.tripled=true;
 uint32_t extras=0;
 const unsigned volley=TraceVolley(triplet);
 void* missile=originalCreate(game,params);
 if(missile){
  Remember(game,missile,origin);TraceCreated(game,missile,volley,0);
  if(triplet.enabled){for(int side=-1;side<=1;side+=2){alignas(16) uint8_t copy[0xa0];if(triplet.Side(copy,side)){void* extra=originalCreate(game,copy);if(extra){++extras;Remember(game,extra,origin);TraceCreated(game,extra,volley,side);}}}}
  if(recovered){
   if(CastOnce(game,owner,origin.skill)){Dispatch(game,owner,getTarget(game,owner),195);}
  }
 }
 ObserveElite(triplet,missile!=nullptr,extras);
 return missile;
}
int32_t __fastcall MissileDo(void* game,void* missile) noexcept {

 if(!Running())return originalDo(game,missile);
 uint32_t guid=0,kind=0;const bool known=Identity(missile,guid,kind);
 Origin origin=known?FindKey(game,guid,kind):Origin{};Scope scope(origin);
 if(known)TraceStep(game,missile,guid,kind);
 const int32_t result=originalDo(game,missile);
 // The dispatcher may already have freed the Unit before returning 2.
 // Expire by the captured identity; never dereference missile after original.
 if(result==2&&known)FindKey(game,guid,kind,true);return result;
}
int32_t __fastcall MissileHit(void* game,void* missile,void* target,int32_t expire) noexcept {

 if(!Running())return originalHit(game,missile,target,expire);
 uint32_t guid=0,kind=0;const bool known=Identity(missile,guid,kind);
 Origin origin=known?FindKey(game,guid,kind):Origin{};Scope scope(origin);
 const int32_t result=originalHit(game,missile,target,expire);
 if(result==2&&known)FindKey(game,guid,kind,true);return result;
}
void __fastcall Report(void* game,void* attacker,void* defender,void* damage) noexcept {

 // Native report is post-permission and pre-death. Do not retain, clone or
 // modify the 0x180-byte owning Damage object or rerun any defense roll.
 Origin origin={};uint32_t owner=0,flags=0,targetType=99;uint16_t result=0;
 auto* invocation=Current();
 const bool eligible=Running()&&invocation&&!invocation->stat&&invocation->origin.manual
  &&invocation->origin.game==game&&Player(attacker,&owner)&&owner==invocation->origin.owner
  &&!Automatic(attacker)&&Read(defender,0,targetType)&&targetType==1
  &&Read(damage,0,flags)&&!(flags&0x20)&&Read(damage,4,result)
  &&(result&1)&&!(result&0x8390);
 if(eligible)origin=invocation->origin;


 originalReport(game,attacker,defender,damage);
 if(origin.manual){Dispatch(game,attacker,defender,198);}
}

ConsoleCommandResult Status(D2R::Game::Client*,const ConsoleCommandContext*,void*) noexcept {
 if(context)context->WriteConsoleMessage(Running()?"R3NI_SPELL_PROCS version=0.2.5-elite-trajectory-trace active=1":"R3NI_SPELL_PROCS version=0.2.5-elite-trajectory-trace active=0");
 return ConsoleCommandResult::Handled;
}

bool Check(uintptr_t rva,const uint8_t* expected,uint32_t size,const char* name) noexcept {
 if(context->CheckExpectedBytes(rva,expected,size))return true;
 Text t;t.Add("SP_NATIVE_REJECT site=");t.Add(name);t.Add(" rva=");t.Num(rva);Log(t.value,true);return false;
}
template<size_t N> bool Check(uintptr_t rva,const uint8_t (&bytes)[N],const char* name) noexcept {return Check(rva,bytes,static_cast<uint32_t>(N),name);}
bool Bind() noexcept {
 HMODULE h=GetModuleHandleW(L"D2RCore.dll");core=reinterpret_cast<uintptr_t>(h);
 if(!h||!Readable(core+Wide::DispatchBodyRva,Wide::DispatchBodyBytes.size())||!Readable(core+Wide::SkillEffectBodyRva,Wide::SkillEffectBodyBytes.size())||!Wide::Validate(reinterpret_cast<const uint8_t*>(core)))return false;
 if(reinterpret_cast<uintptr_t>(GetProcAddress(h,MAKEINTRESOURCEA(1307)))!=core+Wide::DispatchExportRva)return false;
 dispatch=reinterpret_cast<DispatchFn>(core+Wide::DispatchExportRva);
 if(!EndgameSets::Bind(core))Log("EHS_HOLY_DISABLED: stat-reader contract mismatch; ordinary SpellProcs remains available.",true);
 const uint8_t instruction[]={0xff,0x15,0x2c,0x05,0x33,0x00};int32_t displacement=0;uintptr_t endpoint=0;
 if(!Match(core+0x3deb66,instruction)||!Read(reinterpret_cast<void*>(core+0x3deb66),2,displacement)
   ||!Read(reinterpret_cast<void*>(core+0x3deb66+6+displacement),0,endpoint)||endpoint!=base+0x97790)return false;
 record=reinterpret_cast<RecordFn>(endpoint);getTarget=reinterpret_cast<TargetFn>(base+Sites::TargetRva);
 getUsed=reinterpret_cast<UsedFn>(base+Sites::UsedSkillRva);
 return true;
}
bool Validate() noexcept {
 using namespace Sites;
 return Check(SkillHandlerRva,SkillHandlerBytes,"skill_handler")
  &&Check(SkillHandlerContextRva,SkillHandlerContextBytes,"skill_context")
  &&Check(SkillStrideRva,SkillStrideBytes,"skill_stride")
  &&Check(CreateMissileRva,CreateMissileBytes,"create_missile")
  &&Check(MissileDoRva,MissileDoBytes,"missile_do")
  &&Check(MissileHitRva,MissileHitBytes,"missile_hit")
  &&Check(ReportRva,ReportBytes,"damage_report")
  &&Check(ReportCallRva,ReportCallBytes,"damage_report_call")
  &&Check(ReportAdmissionRva,ReportAdmissionBytes,"damage_permission")
  &&Check(TargetRva,TargetBytes,"target_lookup")
  &&Check(UsedSkillRva,UsedSkillBytes,"live_used_skill")
  &&Check(MissileSkillFieldsRva,MissileSkillFieldsBytes,"missile_skill_fields")
  &&Check(CastIdRva,CastIdBytes,"native_cast_identity");
}
void OnTables(const PluginContext*,const Lifecycle::DataTablesLoadedEvent* e,void*) noexcept {
 if(!e||e->structSize<Lifecycle::DataTablesLoadedEventRequiredSize||InterlockedCompareExchange(&activation,1,0)!=0)return;
 if(GetModuleHandleW(L"d2rl-ruffneckk-cast-triggers.dll")||GetModuleHandleW(L"d2rl-celestialrayone-cast-on-cast.dll")){
  Log("SP_REFUSED: remove both supplied Cast Triggers / Cast on Cast DLLs; SpellProcs owns its own source tracking.",true);InterlockedExchange(&activation,3);return;}

 if(!Bind()||!Validate()){Log("SP_REFUSED: Core/native contract mismatch; no hooks installed.",true);InterlockedExchange(&activation,3);return;}
 using namespace Sites;
 const bool ok=context->InstallInlineHook(SkillHandlerRva,SkillHandlerBytes,sizeof(SkillHandlerBytes),Skill,&originalSkill)
  &&context->InstallInlineHook(CreateMissileRva,CreateMissileBytes,sizeof(CreateMissileBytes),Create,&originalCreate)
  &&context->InstallInlineHook(MissileDoRva,MissileDoBytes,sizeof(MissileDoBytes),MissileDo,&originalDo)
  &&context->InstallInlineHook(MissileHitRva,MissileHitBytes,sizeof(MissileHitBytes),MissileHit,&originalHit)
  &&context->InstallInlineHook(ReportRva,ReportBytes,sizeof(ReportBytes),Report,&originalReport);
 if(!ok){InterlockedExchange(&activation,3);Log("SP_REFUSED: hook installation failed; installed wrappers only forward. Restart before retrying.",true);return;}
 InterlockedExchange(&activation,2);InterlockedExchange(&active,1);
 Log("SP_READY version=0.2.5-elite-trajectory-trace on_attack=manual_spell_cast on_striking=confirmed_manual_spell_hit chance=native item_stats=195,198 source_tracking=1 live_used_skill_recovery=1 native_cast_id_dedup=1 per_caster_holy_set=1");
}
void OnGame(const PluginContext*,const Lifecycle::GameplayEvent* e,void*) noexcept {
 if(!e||e->structSize<Lifecycle::GameplayEventSize)return;
 InterlockedExchange(&diagnosticPresent,e->kind==Lifecycle::GameplayEventKind::GameJoined&&GetModuleHandleW(L"r3ni-elite-multishot-probe.dll")?1:0);
 AcquireSRWLockExclusive(&trajectoryLock);trajectoryUsed=volleyCounter=0;ReleaseSRWLockExclusive(&trajectoryLock);
 Reset();Log("SP_SESSION_RESET: prior projectile identities discarded.");
}
const PluginInfo info={sizeof(PluginInfo),4,"r3ni-spell-procs","Spell Procs","0.2.5-elite-trajectory-trace","r3ni","Adds the opt-in three-projectile spell affix; preserves player spell CtC, Holy Bolt variants and physical Multishot procs.",PluginFlags::ModScopedOnly|PluginFlags::NativeHooks|PluginFlags::Shared,{}};
}
extern "C" __declspec(dllexport) uint32_t R3niSpellProcsCombatStateV1() noexcept {return R3niDiagnostics::SupportedState|static_cast<uint32_t>(InterlockedCompareExchange(&SP::activation,0,0));}
extern "C" __declspec(dllexport) const D2RL::PluginInfo* D2RLoaderGetPluginInfo() noexcept {return &SP::info;}
extern "C" __declspec(dllexport) bool D2RLoaderLoadPlugin(const D2RL::PluginContext* ctx) noexcept {
 using namespace SP;
 if(!D2RL::HasContext(ctx)||!ctx->GetApi()||!Equal(ctx->activeMod,"VanillaDeluxe")||ctx->loadScope!=D2RL::LoadScope::Mod)return false;
 context=ctx;base=ctx->exeBase;
 tls=TlsAlloc();if(tls==TLS_OUT_OF_INDEXES)return false;
 if(ctx->QueryService(&lifecycle)!=ServiceQueryResult::Success||!lifecycle||lifecycle->serviceVersion!=1||lifecycle->serviceSize<LifecycleServiceSize||!lifecycle->registerDataTablesLoadedListener||!lifecycle->registerGameplayEventListener)return false;
 const auto command=MakeConsoleCommand("r3ni_spell_procs",Status,"Show whether Spell Procs is active.");
 if(!ctx->RegisterConsoleCommand(command))return false;
 Lifecycle::DataTablesLoadedListener listener={.structSize=Lifecycle::DataTablesLoadedListenerSize,.callback=OnTables};
 if(lifecycle->registerDataTablesLoadedListener(ctx,&listener,&tablesHandle)!=Lifecycle::Result::Success)return false;
 Lifecycle::GameplayEventKind kinds[]={Lifecycle::GameplayEventKind::GameJoined,Lifecycle::GameplayEventKind::GameLeft};
 for(uint32_t i=0;i<2;++i){Lifecycle::GameplayEventListener l={.structSize=Lifecycle::GameplayEventListenerSize,.kind=kinds[i],.callback=OnGame};if(lifecycle->registerGameplayEventListener(ctx,&l,&gameHandles[i])!=Lifecycle::Result::Success)return false;}
 Log("Spell Procs 0.2.5-elite-trajectory-trace by r3ni; production build without recording; waiting for DataTablesLoaded; existing item chance and level preserved.");return true;
}
extern "C" __declspec(dllexport) void D2RLoaderUnloadPlugin() noexcept {
 using namespace SP;InterlockedExchange(&active,0);InterlockedExchange(&activation,4);
 if(lifecycle&&context){if(tablesHandle&&lifecycle->unregisterDataTablesLoadedListener)lifecycle->unregisterDataTablesLoadedListener(context,tablesHandle);for(auto h:gameHandles)if(h&&lifecycle->unregisterGameplayEventListener)lifecycle->unregisterGameplayEventListener(context,h);}
 Reset();if(tls!=TLS_OUT_OF_INDEXES){TlsFree(tls);tls=TLS_OUT_OF_INDEXES;}
 context=nullptr;
}
extern "C" BOOL WINAPI DllMain(HINSTANCE instance,DWORD reason,LPVOID){return TRUE;}
