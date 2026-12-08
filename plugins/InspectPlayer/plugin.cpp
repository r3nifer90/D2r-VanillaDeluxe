#include <windows.h>
#include <D2RLPlugin/context.h>
#include <D2RLPlugin/input.h>
#include <D2RLPlugin/network.h>
#include <D2RLPlugin/overlay.h>
#include <D2RLPlugin/lifecycle_events.h>
#include "native.h"
#include <D2RLPlugin/threads.h>
#include <atomic>
#include <cstdio>
using namespace D2RL;
#ifdef _WIN32
using WinPoint=POINT; using WinRect=RECT;
#else
struct WinPoint{int x,y;};
struct WinRect{int left,top,right,bottom;};
extern "C" int GetCursorPos(WinPoint*),ScreenToClient(void*,WinPoint*),GetClientRect(void*,WinRect*);
using DWORD=unsigned;
extern "C" DWORD GetWindowThreadProcessId(void*,DWORD*),GetCurrentProcessId();
extern "C" void* GetForegroundWindow();
extern "C" uint64_t GetTickCount64();
extern "C" short GetAsyncKeyState(int);
#endif
#include "surface.h"
namespace {
const PluginInfo info{PluginInfoSize,4,"r3ni-inspect","Inspect Equipment","1.0.2","r3ni","Point at an ally and press O. Read-only equipped items for players and summons.",PluginFlags::Shared|PluginFlags::ModScopedOnly,{}};
const InputService* input{};const NetworkService* net{};const OverlayService* overlay{};const LifecycleService* life{};
const PluginContext* owner{};Input::ActionHandle action{};Network::ChannelHandle channel{};Overlay::CallbackHandle frameHandle{};Lifecycle::ListenerHandle gameHandles[3]{};
using Peer=Network::PeerHandle;
enum Kind:uint16_t{Hello=1,Request,Reply,Joined,Left};
struct Packet{unsigned from,to,serial;uint16_t slot,offset,total,count;char text[192];};
constexpr unsigned header=offsetof(Packet,text);
struct Event{Peer peer;Kind kind;Packet p;};
Event events[64];unsigned begin{},end{};SRWLOCK queueLock=SRWLOCK_INIT;
struct PeerInfo{Peer handle;unsigned id;bool known;};PeerInfo peers[8];
native::Gear panel{},outgoing{};
native::Target target{};unsigned self{},serial{},nextSlot{},nextByte{},servedSerial{},servedTo{};
bool inGame{},shown{},pending{},served{},asClient{};
uint64_t retry{},connectAt{},noticeUntil{};native::Point clicked{};
bool chooser{},oHeld{};uint64_t lastPress{},refresh{};native::Target hovered{},options[32]{};unsigned optionCount{};
const char* caption(const native::Target& t){
 if(!t.unit.type)return "Player";
 switch(t.unit.row){case 417:return "Shadow Warrior";case 418:return "Shadow Master";default:return "Valkyrie";}
}
const char* notice="";const char* title="";
bool mouse(native::Point& fraction){
 auto win=GetForegroundWindow();WinPoint p{};WinRect r{};
 DWORD pid{};if(!win||!GetWindowThreadProcessId(win,&pid)||pid!=GetCurrentProcessId())return false;
 if(!GetCursorPos(&p)||!ScreenToClient(win,&p)||!GetClientRect(win,&r)||r.right<=0||r.bottom<=0)return false;
 fraction={float(p.x)/r.right,float(p.y)/r.bottom};return fraction.x>=0&&fraction.x<=1&&fraction.y>=0&&fraction.y<=1;
}
void enqueue(Peer peer,Kind kind,const void* data,unsigned n){
 if(kind<=Reply&&(n<header||n>sizeof(Packet)||!data))return;
 Event e{peer,kind,{}};if(data)memcpy(&e.p,data,n);
 if(kind<=Reply&&(e.p.count>sizeof(e.p.text)||n!=header+e.p.count||e.p.slot>=native::slotCount))return;
 AcquireSRWLockExclusive(&queueLock);if(end-begin<64)events[end++%64]=e;ReleaseSRWLockExclusive(&queueLock);
}
bool pop(Event& e){
 AcquireSRWLockExclusive(&queueLock);bool ok=begin!=end;if(ok)e=events[begin++%64];ReleaseSRWLockExclusive(&queueLock);return ok;
}
void host(const PluginContext*,Network::ChannelHandle ch,Peer p,uint16_t k,const void* d,uint32_t n,void*) noexcept{if(ch==channel&&p&&k>=Hello&&k<=Reply)enqueue(p,Kind(k),d,n);}
void client(const PluginContext*,Network::ChannelHandle ch,uint16_t k,const void* d,uint32_t n,void*) noexcept{if(ch==channel&&k>=Hello&&k<=Reply)enqueue(0,Kind(k),d,n);}
void connected(const PluginContext*,const Network::ConnectionEvent* e,void*) noexcept{
 if(e&&e->channel==channel&&(e->state==Network::ConnectionState::Connected||e->state==Network::ConnectionState::Disconnected))enqueue(e->peer,e->state==Network::ConnectionState::Connected?Joined:Left,nullptr,0);
}
void send(Peer p,Kind k,const Packet& m){if(p)net->sendToClient(owner,channel,p,k,&m,header+m.count);else net->sendToHost(owner,channel,k,&m,header+m.count);}
void route(Kind k,const Packet& p){for(auto& x:peers)if(x.handle&&x.known&&x.id==p.to){send(x.handle,k,p);return;}if(asClient)send(0,k,p);}
void process(Event& e,native::Ptr local){
 PeerInfo* sender=nullptr;for(auto& x:peers)if(x.handle&&x.handle==e.peer)sender=&x;
 if(e.kind==Left){if(sender)*sender={};if(!e.peer)asClient=false;return;}
 if(e.kind==Joined||e.kind==Hello){
  if(e.peer&&!sender)for(auto& x:peers)if(!x.handle){x.handle=e.peer;sender=&x;break;}
  if(!e.peer)asClient=true;
  if(e.kind==Hello&&sender){sender->id=e.p.from;sender->known=true;}
  if(e.kind==Joined)send(e.peer,Hello,{self});return;
 }
 auto p=e.p;if(e.peer&&(!sender||!sender->known||sender->id!=p.from))return;
 if(p.to!=self){if(e.peer)route(e.kind,p);return;}
 if(e.kind==Request){
  if(p.count||p.offset>=native::capacity)return;
  if(!served||servedSerial!=p.serial||servedTo!=p.from){
   if(!native::capture(local,local,outgoing))return;
   served=true;servedSerial=p.serial;servedTo=p.from;
  }
  auto text=outgoing.slot[p.slot].text;unsigned len=strlen(text);
  if(p.offset>len)return;
  Packet answer{self,p.from,p.serial,p.slot,p.offset,(uint16_t)len};
  answer.count=len-p.offset>sizeof(answer.text)?sizeof(answer.text):len-p.offset;
  memcpy(answer.text,text+p.offset,answer.count);route(Reply,answer);
 }else if(shown&&target.unit.type==0&&p.from==target.unit.id&&p.serial==serial&&p.slot==nextSlot&&p.offset==nextByte&&p.total<native::capacity&&p.count<=p.total-p.offset&&p.offset<=p.total&&(p.count||p.offset==p.total)){
  auto s=panel.slot[nextSlot].text;memcpy(s+nextByte,p.text,p.count);nextByte+=p.count;s[nextByte]=0;
  if(nextByte==p.total){++nextSlot;nextByte=0;}retry=0;
 }
}
void gameplay(const PluginContext*,const Lifecycle::GameplayEvent* e,void*) noexcept{
 if(!e)return;
 if(e->kind==Lifecycle::GameplayEventKind::LocalPlayerReady){self=e->playerId;inGame=true;connectAt=0;return;}
 inGame=shown=pending=served=asClient=false;noticeUntil=refresh=lastPress=0;hovered={};chooser=oHeld=false;memset(peers,0,sizeof peers);
 AcquireSRWLockExclusive(&queueLock);begin=end;ReleaseSRWLockExclusive(&queueLock);
}
bool press(){
 auto now=GetTickCount64();
 if(lastPress&&now-lastPress<180)return true;
 lastPress=now;
 if(shown){shown=false;return true;}
 pending=mouse(clicked);return pending;
}
Input::ActionResult key(const PluginContext*,const Input::ActionEvent* e,void*) noexcept{
 if(!e||e->kind!=Input::ActionEventKind::Pressed)return Input::ActionResult::Ignored;

 return press()?Input::ActionResult::Handled:Input::ActionResult::Ignored;
}
const char* labels[]={"Helm","Amulet","Armor","Main hand","Off hand","Ring","Ring","Belt","Boots","Gloves"};
struct Cell{int x,y;};constexpr Cell layout[]={{1,0},{2,0},{1,1},{0,1},{2,1},{0,2},{2,2},{1,2},{2,3},{0,3}};
Overlay::Color gold{.93f,.78f,.48f,1},white{.93f,.94f,.95f,1},dim{.56f,.58f,.61f,1};
void box(const Overlay::Frame& f,float x,float y,float w,float h,Overlay::Color color){
 if(surface::collecting){surface::bounds(int(x),int(y),int(w),int(h));return;}
 Overlay::FilledRectangleRequest r{};r.structSize=sizeof r;r.canvas=f.canvas;r.rect={x,y,x+w,y+h};r.color=color;overlay->drawFilledRectangle(owner,&r);
}
void line(const Overlay::Frame& f,float x,float y,const char* s,unsigned n,float size,Overlay::Color color){
 if(surface::collecting){surface::add(x,y,s,n,size);return;}
 if(!n)return;Overlay::TextRequest r{};r.structSize=sizeof r;r.canvas=f.canvas;r.position={x,y};r.color=color;r.textSize=size;r.text=s;r.textLength=n;overlay->drawText(owner,&r);
}
unsigned markup(const unsigned char* s,unsigned n){
 if(n>=4&&s[0]==0xee&&s[1]==0x81&&s[2]==0xbe)return 4;
 if(n>=4&&s[0]==0xc3&&s[1]==0xbf&&s[2]=='c')return 4;
 return n>=3&&s[0]==0xff&&s[1]=='c'?3:0;
}
Overlay::Color tint(char id){
 switch(id){case '1':return {1,.36f,.32f,1};case '2':return {.25f,1,.34f,1};case '3':return {.55f,.58f,1,1};case '4':case '7':return gold;case '5':return dim;case '8':return {1,.65f,.2f,1};case '9':return {1,1,.36f,1};default:return white;}
}
unsigned cleaned(const char* s,unsigned len,char* out,unsigned max,Overlay::Color& color){
 unsigned j=0;for(unsigned i=0;i<len;){unsigned k=markup((const unsigned char*)s+i,len-i);
 if(k){if(!j)color=tint(s[i+k-1]);i+=k;continue;}
 unsigned char b=s[i];unsigned count=b>=240?4:b>=224?3:b>=192?2:1;
 if(i+count>len||j+count>=max)break;
 if(b>=32){memcpy(out+j,s+i,count);j+=count;}i+=count;
 }out[j]=0;return j;
}
struct Range{unsigned start,len;};
bool previous(const char* s,unsigned& endPos,Range& r){
 while(endPos&&(s[endPos-1]=='\n'||s[endPos-1]=='\r'))--endPos;
 if(!endPos)return false;unsigned start=endPos;while(start&&s[start-1]!='\n')--start;
 r={start,endPos-start};endPos=start;return true;
}
void display(const Overlay::Frame& f){
 float z=f.screenHeight/780.f;if(z>f.screenWidth/1240.f)z=f.screenWidth/1240.f;
 float left=f.screenWidth-540*z,y=f.screenHeight*.13f;native::Point m{};mouse(m);m.x*=f.screenWidth;m.y*=f.screenHeight;
 box(f,left,y,530*z,410*z,{.035f,.035f,.04f,.97f});line(f,left+15*z,y+12*z,title,strlen(title),22*z,gold);
 const char* hint=(target.unit.type==0&&nextSlot<10)?"Reading player equipment...":"Read only   /   O to close";
 line(f,left+15*z,y+42*z,hint,strlen(hint),15*z,dim);
 int hover=-1;
 for(unsigned i=0;i<10;++i){
  float x=left+(12+169*layout[i].x)*z,top=y+(75+80*layout[i].y)*z;
  bool hot=m.x>=x&&m.x<x+163*z&&m.y>=top&&m.y<top+73*z;if(hot)hover=i;
  box(f,x,top,163*z,73*z,hot?Overlay::Color{.25f,.2f,.12f,1}:Overlay::Color{.12f,.12f,.14f,1});
  line(f,x+6*z,top+6*z,labels[i],strlen(labels[i]),14*z,dim);
  const char* s=panel.slot[i].text;unsigned pos=strlen(s);Range r{};char text[128];Overlay::Color color=gold;
  if(previous(s,pos,r)){unsigned n=cleaned(s+r.start,r.len,text,25,color);line(f,x+6*z,top+30*z,text,n,13*z,color);}
 }
 if(hover<0)return;const char* s=panel.slot[hover].text;if(!*s)return;
 float x=10*z,w=left-20*z,top=16*z;
 float size=16*z;unsigned chars=(unsigned)(w/(size*.68f));if(chars<12)chars=12;
 static int prevHover=-1;static unsigned page=0;static bool held=false;
 if(prevHover!=hover){prevHover=hover;page=0;}bool down=(GetAsyncKeyState(0x22)&0x8000)!=0,up=(GetAsyncKeyState(0x21)&0x8000)!=0;
 unsigned rows=(unsigned)((f.screenHeight-60*z)/(size*1.22f));if(!rows)return;
 if(!held){if(up&&page)--page;if(down)++page;}held=up||down;
 box(f,x,top,w,f.screenHeight-32*z,{.025f,.025f,.03f,.97f});
 unsigned pos=strlen(s),row=0;Range r{};
 static char buf[native::capacity];while(previous(s,pos,r)){
  Overlay::Color color=white;unsigned n=cleaned(s+r.start,r.len,buf,sizeof buf,color);unsigned i=0;
  while(i<n){unsigned take=n-i>chars?chars:n-i;
   while(take&&i+take<n&&((unsigned char)buf[i+take]&0xc0)==0x80)--take;
   if(!take)break;
   if(row/rows==page)line(f,x+9*z,top+7*z+(row%rows)*size*1.22f,buf+i,take,size,color);
   i+=take;++row;
  }
 }
 if(page&&page*rows>=row)page=row?(row-1)/rows:0;
 if(row>rows){const char* help="PgUp / PgDn";line(f,x+9*z,f.screenHeight-41*z,help,strlen(help),14*z,dim);}
}
void frame(const Overlay::Frame* f){
 if(!f||f->screenHeight<240||f->screenWidth<320)return;
 native::Point m{};bool hasMouse=mouse(m);
 bool held=(GetAsyncKeyState('O')&0x8000)!=0;
 if(held&&!oHeld&&hasMouse)press();
 oHeld=held;
 auto now=GetTickCount64();auto local=native::viewer();
 if(!local&&inGame)local=native::find(0,self).ptr;
 native::Unit viewer{};
 if(!local||!native::read(local,viewer)||viewer.type!=0){
  // In single player the client table identifies the local unit unambiguously.
  unsigned found=0;native::Ptr candidate=0;native::Ptr heads[128]{};
  if(native::read(native::base+0x2a23910,heads)){
   for(unsigned b=0;b<128;++b)if(heads[b])native::chain(0,b,heads[b],[&](native::Target t){candidate=t.ptr;return ++found>1;});
  }
  if(found!=1||!native::read(candidate,viewer)){
   if(pending){pending=false;notice="Inspect: character equipment is unavailable.";noticeUntil=now+3000;}
   if(now<noticeUntil)line(*f,30,80,notice,strlen(notice),18,gold);
   return;
  }
  local=candidate;
 }
 inGame=true;self=viewer.id;

 if(!shown&&!chooser&&now>=refresh){
  hovered=hasMouse?native::select(local,{m.x*f->screenWidth,m.y*f->screenHeight},f->screenWidth,f->screenHeight):native::Target{};
  refresh=now+100;
 }
 float z=f->screenHeight/900.f,left=f->screenWidth*.35f,top=f->screenHeight*.17f;
 if(now>=connectAt){if(!asClient&&!peers[0].handle)net->connectToHost(owner,channel);if(asClient)send(0,Hello,{self});connectAt=now+3000;}
 Event e{};for(unsigned i=0;i<32&&pop(e);++i)process(e,local);
 if(pending){pending=false;target=native::select(local,{clicked.x*f->screenWidth,clicked.y*f->screenHeight},f->screenWidth,f->screenHeight);
  if(chooser){
   target={};float y=clicked.y*f->screenHeight-top-45*z;
   if(clicked.x*f->screenWidth>=left&&clicked.x*f->screenWidth<left+300*z&&y>=0&&y<28*z*optionCount){
    auto t=options[unsigned(y/(28*z))];target=native::find(t.unit.type,t.unit.id);
    if(target.unit.row!=t.unit.row||!native::eligible(target,local))target={};
   }
   chooser=false;
  }else if(!target.ptr){
   optionCount=0;native::allies(local,[&](native::Target t){if(optionCount<32)options[optionCount++]=t;});
   if(optionCount==1&&options[0].unit.type==1)target=options[0];
   else chooser=optionCount!=0;
  }
  shown=target.ptr!=0;
  if(shown){++serial;nextByte=nextSlot=0;retry=0;for(auto& s:panel.slot)s.text[0]=0;
   if(target.unit.type==0){title="Player equipment";}else{
    title=target.unit.row==418?"Shadow Master":target.unit.row==417?"Shadow Warrior":"Valkyrie";
    shown=native::capture(local,target.ptr,panel);notice="Equipment is unavailable.";
   }
  }else notice="Point at a player, Shadow Master, Shadow Warrior or Valkyrie.";
  noticeUntil=shown?0:now+2500;
 }
 if(shown&&target.unit.type==0&&nextSlot<10&&now>=retry){
  route(Request,{self,target.unit.id,serial,(uint16_t)nextSlot,(uint16_t)nextByte});retry=now+450;
 }
 if(chooser){
  box(*f,left,top,300*z,(49+28*optionCount)*z,{.04f,.04f,.05f,.97f});
  line(*f,left+8*z,top+8*z,"Point at a target and press O",29,16*z,gold);
  for(unsigned i=0;i<optionCount;++i){
   float y=top+(45+28*i)*z;bool hot=hasMouse&&m.x*f->screenWidth>=left&&m.x*f->screenWidth<left+300*z&&m.y*f->screenHeight>=y&&m.y*f->screenHeight<y+28*z;
   if(hot)box(*f,left,y,300*z,28*z,{.25f,.2f,.12f,1});
   const char* text=caption(options[i]);line(*f,left+8*z,y,text,strlen(text),17*z,hot?gold:white);
  }
 }else if(shown)display(*f);
 else if(hasMouse&&hovered.ptr){
  const char* text=caption(hovered);float x=m.x*f->screenWidth+14*z,y=m.y*f->screenHeight+16*z;
  if(x+178*z>f->screenWidth)x-=192*z;if(y+29*z>f->screenHeight)y-=48*z;
  box(*f,x,y,178*z,28*z,{.04f,.04f,.05f,.94f});line(*f,x+5*z,y+3*z,"[O]",3,16*z,gold);
  line(*f,x+38*z,y+3*z,text,strlen(text),16*z,white);
 }
 else if(now<noticeUntil)line(*f,30,80,notice,strlen(notice),18,gold);
}
const ThreadService* ui{};void* timer{};std::atomic<uint64_t> queuedAt{};std::atomic<bool> stopping{};
void pulse(const PluginContext*,void*) noexcept{
 queuedAt.store(0);if(stopping.load())return;
 auto win=GetForegroundWindow();DWORD pid{};WinRect r{};
 if(!win||!GetWindowThreadProcessId(win,&pid)||pid!=GetCurrentProcessId()||!GetClientRect(win,&r)||r.right<320||r.bottom<240){surface::hide();return;}
 Overlay::Frame f{};f.screenWidth=float(r.right);f.screenHeight=float(r.bottom);
 surface::begin();frame(&f);surface::finish(win,r.right,r.bottom);
}
void tick(void*,unsigned char){
 if(stopping.load())return;
 auto now=GetTickCount64();auto last=queuedAt.load();
 if(last&&now-last<1500)return;
 if(!queuedAt.compare_exchange_strong(last,now))return;
 if(ui->runOnUiThread(owner,pulse,nullptr)!=Threads::Result::Success)queuedAt.store(0);
}
void render(const PluginContext*,const Overlay::Frame* f,void*) noexcept{
 // Use the ordinary renderer as well (including exclusive fullscreen).
 frame(f);
}

}
extern "C" __declspec(dllexport) const PluginInfo* D2RLoaderGetPluginInfo() noexcept{return &info;}
extern "C" __declspec(dllexport) void D2RLoaderUnloadPlugin() noexcept;
extern "C" __declspec(dllexport) bool D2RLoaderLoadPlugin(const PluginContext* c) noexcept{
 if(!HasContext(c)||!c->exeBase)return false;
 native::base=c->exeBase;
 if(!native::compatible()){c->LogError("Inspect: incompatible native build, expected 95032.");return false;}
 if(c->QueryService(&input)!=ServiceQueryResult::Success||c->QueryService(&net)!=ServiceQueryResult::Success||c->QueryService(&overlay)!=ServiceQueryResult::Success||c->QueryService(&life)!=ServiceQueryResult::Success)return false;
 if(!input||!net||!overlay||!life||!input->registerAction||!net->registerChannel||!net->sendToHost||!net->sendToClient||!net->connectToHost||!overlay->registerFrameCallback||!overlay->drawText||!overlay->drawFilledRectangle||!life->registerGameplayEventListener)return false;
 owner=c;Network::ChannelRegistration n{};n.structSize=sizeof(n);n.localChannelId=1;n.compatibilityToken=0x495350320001ULL;n.hostMessage=host;n.clientMessage=client;n.connectionState=connected;
 if(net->registerChannel(c,&n,&channel)!=Network::Result::Success){c->LogError("Inspect LAN: network channel registration failed");D2RLoaderUnloadPlugin();return false;}

 const Lifecycle::GameplayEventKind events[] = {
     Lifecycle::GameplayEventKind::GameJoined,
     Lifecycle::GameplayEventKind::GameLeft,
     Lifecycle::GameplayEventKind::LocalPlayerReady
 };
 for (unsigned i = 0; i < 3; ++i) {
     Lifecycle::GameplayEventListener listener{};
     listener.structSize = sizeof(listener);
     listener.kind = events[i];
     listener.callback = gameplay;
     if (life->registerGameplayEventListener(c, &listener, &gameHandles[i]) != Lifecycle::Result::Success) {
         c->LogError("Inspect LAN: gameplay listener registration failed");
         D2RLoaderUnloadPlugin();
         return false;
     }
 }
 Overlay::CallbackRegistration r{};r.structSize=sizeof(r);r.phase=Overlay::Phase::AfterGameUi;r.callback=render;if(overlay->registerFrameCallback(c,&r,&frameHandle)!=Overlay::Result::Success){c->LogError("Inspect LAN: overlay registration failed");D2RLoaderUnloadPlugin();return false;}
 Input::ActionRegistration k{};k.structSize=sizeof(k);k.logicalId="inspect";k.displayName="Inspect equipped items";k.category="VanillaDeluxe";k.defaultPrimary={Input::Key::O,Input::Modifier::None};k.callback=key;
 if (input->registerAction(c, &k, &action) != Input::Result::Success) {
     c->LogError("Inspect LAN: O action registration failed");
     D2RLoaderUnloadPlugin();
     return false;
 }
 stopping.store(false);queuedAt.store(0);
 if(c->QueryService(&ui)==ServiceQueryResult::Success&&ui&&ui->runOnUiThread){
  CreateTimerQueueTimer(&timer,nullptr,tick,nullptr,100,75,0);
 }
 return true;
}
extern "C" __declspec(dllexport) void D2RLoaderUnloadPlugin() noexcept {stopping.store(true);
 if(timer){DeleteTimerQueueTimer(nullptr,timer,(void*)(intptr_t)-1);timer=nullptr;}
 surface::close();inGame=shown=pending=false;
 if(owner){if(action&&input->unregisterAction)input->unregisterAction(owner,action);if(frameHandle&&overlay->unregisterFrameCallback)overlay->unregisterFrameCallback(owner,frameHandle);for(auto &h:gameHandles){if(h&&life->unregisterGameplayEventListener)life->unregisterGameplayEventListener(owner,h);h={};}if(channel&&net->unregisterChannel)net->unregisterChannel(owner,channel);}action={};frameHandle={};channel={};owner=nullptr;
}

