#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include <cwchar>
#include <cstring>
#include <atomic>
#include <D2RLPlugin/context.h>
#include <D2RLPlugin/lifecycle_events.h>
#include <D2RLPlugin/overlay.h>
#include <D2RLPlugin/threads.h>
using namespace D2RL;
namespace {
constexpr PluginInfo info={PluginInfoSize,4,"r3ni-sovereign-frame-probe","Sovereign Frame Probe","1.2.0","r3ni","Read-only buffered frame timing.",PluginFlags::ModScopedOnly|PluginFlags::Client,{}};
const PluginContext* ctx=nullptr;
const LifecycleService* life=nullptr;
const OverlayService* overlay=nullptr;
const ThreadService* threads=nullptr;
HANDLE stopEvent=nullptr,worker=nullptr;
std::atomic<uint64_t> session{0},pending{0},queuedAt{0};
std::atomic<bool> serviceDisabled{false};
Lifecycle::ListenerHandle handles[4]{};
Overlay::CallbackHandle frameHandle=0;
wchar_t path[1024]{};
struct Event { ULONGLONG tick, duration, frame; int level; unsigned kind, value; ULONGLONG readBytes=0, cpuMs=0, sampleMs=0,uiCpuMs=0; };
Event events[2048]{};
unsigned used=0, dropped=0;
SRWLOCK lock=SRWLOCK_INIT;
std::atomic<bool> active{false};
std::atomic<int> level{-1};
ULONGLONG previous=0,lastSample=0,lastRead=0,lastCPU=0,lastUiCPU=0;
void sample(ULONGLONG now, ULONGLONG& bytes, ULONGLONG& cpu, ULONGLONG& interval, ULONGLONG& uiCpu) noexcept {
 IO_COUNTERS io{}; FILETIME created{},exited{},kernel{},user{};
 if(!GetProcessIoCounters(GetCurrentProcess(),&io)||!GetProcessTimes(GetCurrentProcess(),&created,&exited,&kernel,&user))return;
 ULARGE_INTEGER k{},u{};k.LowPart=kernel.dwLowDateTime;k.HighPart=kernel.dwHighDateTime;u.LowPart=user.dwLowDateTime;u.HighPart=user.dwHighDateTime;
 auto total=(k.QuadPart+u.QuadPart)/10000;
 if(lastSample){interval=now-lastSample;bytes=io.ReadTransferCount-lastRead;cpu=total-lastCPU;}
 FILETIME tc{},te{},tk{},tu{};
 if(GetThreadTimes(GetCurrentThread(),&tc,&te,&tk,&tu)){
  ULARGE_INTEGER a{},b{};a.LowPart=tk.dwLowDateTime;a.HighPart=tk.dwHighDateTime;b.LowPart=tu.dwLowDateTime;b.HighPart=tu.dwHighDateTime;
  auto t=(a.QuadPart+b.QuadPart)/10000;if(lastSample&&t>=lastUiCPU)uiCpu=t-lastUiCPU;lastUiCPU=t;
 }
 lastSample=now;lastRead=io.ReadTransferCount;lastCPU=total;
}
void append(Event e) noexcept {
 if(!TryAcquireSRWLockExclusive(&lock))return;
 if(used<2048)events[used++]=e;else ++dropped;
 ReleaseSRWLockExclusive(&lock);
}
// A bounded SDK-queued heartbeat; no native hooks or reads of game memory.
void gameHeartbeat(const PluginContext*,void* token) noexcept {
 const auto gen=(uint64_t)(uintptr_t)token;
 if(session.load()!=gen||pending.load()!=gen)return;
 const auto now=GetTickCount64(), queued=queuedAt.load();
 if(now>=queued&&now-queued>=100)append({now,now-queued,0,level.load(),11,0});
 uint64_t expected=gen;pending.compare_exchange_strong(expected,0);
}
DWORD WINAPI heartbeatWorker(void*) noexcept {
 SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
 while(WaitForSingleObject(stopEvent,100)==WAIT_TIMEOUT){
  if(!active.load()||serviceDisabled.load()||!threads||!threads->runOnGameThread)continue;
  const auto gen=session.load();if(!gen)continue;
  uint64_t expected=0;
  if(!pending.compare_exchange_strong(expected,gen))continue;
  queuedAt=GetTickCount64();
  auto result=threads->runOnGameThread(ctx,gameHeartbeat,(void*)(uintptr_t)gen);
  if(result!=Threads::Result::Success){
   expected=gen;pending.compare_exchange_strong(expected,0);
   if(result==Threads::Result::Unavailable||result==Threads::Result::OwnerInactive){serviceDisabled=true;append({GetTickCount64(),0,0,level.load(),12,(unsigned)result});}
  }
 }
 return 0;
}
void write(const char* line) noexcept {
 if(!path[0])return;
 HANDLE f=CreateFileW(path,FILE_APPEND_DATA,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
 if(f==INVALID_HANDLE_VALUE)return;
 DWORD n;WriteFile(f,line,(DWORD)strlen(line),&n,nullptr);CloseHandle(f);
}
void flush() noexcept {
 AcquireSRWLockExclusive(&lock);
 HANDLE f=CreateFileW(path,FILE_APPEND_DATA,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
 if(f!=INVALID_HANDLE_VALUE){
 char line[256];DWORD n;
 for(unsigned i=0;i<used;++i){auto&e=events[i];int len=snprintf(line,sizeof(line),"tick=%llu duration_ms=%llu frame=%llu level=%d kind=%u value=%u read_bytes=%llu cpu_ms=%llu sample_ms=%llu ui_cpu_ms=%llu\r\n",e.tick,e.duration,e.frame,e.level,e.kind,e.value,e.readBytes,e.cpuMs,e.sampleMs,e.uiCpuMs); if(len>0&&len<(int)sizeof(line))WriteFile(f,line,len,&n,nullptr);}
 int len=snprintf(line,sizeof(line),"flush events=%u dropped=%u\r\n",used,dropped);if(len>0)WriteFile(f,line,len,&n,nullptr);
 CloseHandle(f);used=0;dropped=0;
 }
 ReleaseSRWLockExclusive(&lock);
}
void frame(const PluginContext*,const Overlay::Frame* f,void*) noexcept {
 if(!f||f->structSize<Overlay::FrameSize)return;
 if(!active.load()){previous=0;lastSample=0;return;}
 auto now=GetTickCount64();
 bool gap=previous&&now-previous>=100;
 ULONGLONG bytes=0,cpu=0,interval=0,uiCpu=0;
 if(gap||!lastSample||now-lastSample>=250)sample(now,bytes,cpu,interval,uiCpu);
 if(gap)append({now,now-previous,f->frameNumber,level.load(),10,0,bytes,cpu,interval,uiCpu});
 previous=now;
}
void game(const PluginContext*,const Lifecycle::GameplayEvent* e,void*) noexcept {
 if(!e||e->structSize<Lifecycle::GameplayEventSize)return;
 using K=Lifecycle::GameplayEventKind;
 if(e->kind==K::GameJoined){active=false;pending=0;++session;serviceDisabled=false;level=-1;}
 if(e->kind==K::LocalPlayerReady)active=true;
 if(e->kind==K::LevelChanged)level=e->currentValue;
 append({GetTickCount64(),0,0,level.load(),(unsigned)e->kind,(unsigned)e->currentValue});
 if(e->kind==K::GameLeft){active=false;++session;pending=0;flush();}
}
}
extern "C" __declspec(dllexport) const PluginInfo* D2RLoaderGetPluginInfo() noexcept{return &info;}
extern "C" __declspec(dllexport) bool D2RLoaderLoadPlugin(const PluginContext* c) noexcept {
 if(!HasContext(c))return false;ctx=c;
 HMODULE self=nullptr;
 if(GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,reinterpret_cast<LPCWSTR>(&D2RLoaderLoadPlugin),&self)){
 DWORD n=GetModuleFileNameW(self,path,1024);if(n&&n<980){while(n&&path[n-1]!=L'\\')--n;wcscpy(path+n,L"r3ni-sovereign-frame-probe.log");}else path[0]=0;}
 write("FRAME_PROBE 1.2 kind=10 frame gap >=100ms; kind=11 authoritative game queue delay >=100ms; kind=12 heartbeat unavailable; kind=1 joined,2 left,3 ready,5 level; tick=system monotonic ms; process-wide CPU/I-O deltas since previous sample (not per-plugin)\r\n");
 if(c->QueryService(&life)==ServiceQueryResult::Success&&life&&life->serviceVersion==1&&life->serviceSize>=LifecycleServiceSize&&life->registerGameplayEventListener){
 Lifecycle::GameplayEventKind kinds[]={Lifecycle::GameplayEventKind::GameJoined,Lifecycle::GameplayEventKind::LocalPlayerReady,Lifecycle::GameplayEventKind::LevelChanged,Lifecycle::GameplayEventKind::GameLeft};
 for(unsigned i=0;i<4;++i){Lifecycle::GameplayEventListener l={.structSize=Lifecycle::GameplayEventListenerSize,.kind=kinds[i],.callback=game};auto r=life->registerGameplayEventListener(c,&l,&handles[i]);char b[100];snprintf(b,sizeof(b),"lifecycle kind=%u result=%u\r\n",(unsigned)kinds[i],(unsigned)r);write(b);}
 }
 if(c->QueryService(&overlay)==ServiceQueryResult::Success&&overlay&&overlay->serviceVersion==1&&overlay->serviceSize>=OverlayServiceSize&&overlay->registerFrameCallback){
 Overlay::CallbackRegistration r={.structSize=Overlay::CallbackRegistrationSize,.phase=Overlay::Phase::AfterGameUi,.callback=frame};auto result=overlay->registerFrameCallback(c,&r,&frameHandle);char b[100];snprintf(b,sizeof(b),"frame registration=%u\r\n",(unsigned)result);write(b);
 }else write("overlay unavailable\r\n");
 if(c->QueryService(&threads)==ServiceQueryResult::Success&&threads&&threads->serviceVersion==1&&threads->serviceSize>=ThreadServiceSize&&threads->runOnGameThread){
 stopEvent=CreateEventW(nullptr,TRUE,FALSE,nullptr);
 if(stopEvent)worker=CreateThread(nullptr,0,heartbeatWorker,nullptr,0,nullptr);
 write(worker?"heartbeat worker started\r\n":"heartbeat worker unavailable\r\n");
 }else write("thread service unavailable\r\n");
 return true;
}
extern "C" __declspec(dllexport) void D2RLoaderUnloadPlugin() noexcept {active=false;if(stopEvent)SetEvent(stopEvent);if(worker){WaitForSingleObject(worker,INFINITE);CloseHandle(worker);worker=nullptr;}if(stopEvent){CloseHandle(stopEvent);stopEvent=nullptr;}if(ctx&&overlay&&frameHandle&&overlay->unregisterFrameCallback)overlay->unregisterFrameCallback(ctx,frameHandle);if(ctx&&life&&life->unregisterGameplayEventListener)for(auto h:handles)if(h)life->unregisterGameplayEventListener(ctx,h);flush();ctx=nullptr;}
