#include <windows.h>
#include <D2RLPlugin/context.h>
#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/item.h>
#include <D2RLPlugin/input.h>
#include <D2RLPlugin/network.h>
#include <D2RLPlugin/overlay.h>
#include <D2RLPlugin/lifecycle_events.h>
#include <cstdio>
#include <cstring>
using namespace D2RL;
namespace {
constexpr unsigned slots=12;
struct Slot { uint32_t code; uint16_t level; uint8_t quality,state,sockets,filled; uint16_t durability,maxDurability; uint8_t present,reserved; };
struct Snapshot { uint32_t format; Slot equipment[slots]; };
static_assert(sizeof(Snapshot)<=Network::MaxPayloadSize);
const PluginInfo info{PluginInfoSize,4,"r3ni-inspect","Inspect LAN (preview)","0.1.1","r3ni","Read-only consensual LAN equipment snapshots; O opens or shares.",PluginFlags::ModScopedOnly|PluginFlags::Shared,{}};
const InventoryService* inv{};const ItemService* item{};const InputService* input{};const NetworkService* net{};const OverlayService* overlay{};const LifecycleService* life{};
const PluginContext* owner{};Input::ActionHandle action{};Network::ChannelHandle channel{};Overlay::CallbackHandle frameHandle{};Lifecycle::ListenerHandle gameHandles[3]{};
SRWLOCK lock=SRWLOCK_INIT;
Snapshot local{},remote{};Network::PeerHandle peer{};bool open{},shared{},received{},inGame{};
constexpr uint16_t msgSnapshot=1,msgRequest=2;
constexpr uint32_t format=0x49535031;
bool valid(const Snapshot& s){if(s.format!=format)return false;for(auto& e:s.equipment){if(e.present>1||e.quality>8||e.sockets>15||e.filled>e.sockets)return false;}return true;}
uint16_t clamp16(int64_t n){return n<0?0:n>65535?65535:(uint16_t)n;}
Snapshot capture(const PluginContext* c){
 Snapshot s{};PlayerHandle p{};if(inv->getLocalPlayer(c,&p)!=Inventory::Result::Success||!p)return s;s.format=format;
 for(unsigned i=0;i<slots;++i){ItemHandle h{};if(inv->getEquippedItem(c,p,i+1,&h)!=Inventory::Result::Success||!h)continue;
 Items::ItemInfo q{};q.structSize=sizeof(q);if(item->getItemInfo(c,h,&q)!=Items::Result::Success||q.container!=Items::ItemContainer::Equipment)continue;
 auto& d=s.equipment[i];d.code=q.code;d.level=clamp16(q.itemLevel);d.quality=(uint8_t)q.quality;d.state=(uint8_t)(q.stateFlags&Items::AllItemStates);d.sockets=(uint8_t)(q.socketCount>15?15:q.socketCount);d.filled=(uint8_t)(q.socketedItemCount>d.sockets?d.sockets:q.socketedItemCount);d.durability=clamp16(q.durability);d.maxDurability=clamp16(q.maximumDurability);d.present=1;
 }return s;
}
void sendOwn(const PluginContext* c,Network::PeerHandle p){Snapshot s{};AcquireSRWLockShared(&lock);if(shared&&inGame)s=local;ReleaseSRWLockShared(&lock);if(s.format!=format)return;if(p)net->sendToClient(c,channel,p,msgSnapshot,&s,sizeof(s));else net->sendToHost(c,channel,msgSnapshot,&s,sizeof(s));}
void receive(const void* data,uint32_t size){if(!data||size!=sizeof(Snapshot))return;Snapshot s{};memcpy(&s,data,sizeof(s));if(!valid(s))return;AcquireSRWLockExclusive(&lock);if(inGame&&open){remote=s;received=true;}ReleaseSRWLockExclusive(&lock);}
void host(const PluginContext* c,Network::ChannelHandle ch,Network::PeerHandle p,uint16_t id,const void* d,uint32_t n,void*) noexcept {
 if(ch!=channel||!p)return;AcquireSRWLockExclusive(&lock);if(inGame&&!peer)peer=p;bool ok=inGame&&peer==p;ReleaseSRWLockExclusive(&lock);if(!ok)return;
 if(id==msgSnapshot){receive(d,n);}else if(id==msgRequest&&n==0)sendOwn(c,p);
}
void client(const PluginContext* c,Network::ChannelHandle ch,uint16_t id,const void* d,uint32_t n,void*) noexcept {
 if(ch!=channel)return;if(id==msgSnapshot)receive(d,n);else if(id==msgRequest&&n==0)sendOwn(c,0);
}
void connected(const PluginContext* c,const Network::ConnectionEvent* e,void*) noexcept {
 if(!e||e->channel!=channel)return;AcquireSRWLockExclusive(&lock);
 if(e->state==Network::ConnectionState::Connected&&e->peer){if(!peer)peer=e->peer;}
 else if(e->peer==peer){peer=0;received=false;shared=false;}
 bool active=inGame&&open&&e->state==Network::ConnectionState::Connected;
 ReleaseSRWLockExclusive(&lock);
 if(active){sendOwn(c,e->peer);if(e->peer)net->sendToClient(c,channel,e->peer,msgRequest,nullptr,0);else net->sendToHost(c,channel,msgRequest,nullptr,0);}
}
void gameplay(const PluginContext*,const Lifecycle::GameplayEvent* e,void*) noexcept{
 if(!e)return;AcquireSRWLockExclusive(&lock);
 if(e->kind==Lifecycle::GameplayEventKind::GameLeft||e->kind==Lifecycle::GameplayEventKind::GameJoined){inGame=false;open=false;shared=false;received=false;peer=0;local={};remote={};}
 if(e->kind==Lifecycle::GameplayEventKind::LocalPlayerReady)inGame=true;
 ReleaseSRWLockExclusive(&lock);
}
Input::ActionResult key(const PluginContext* c,const Input::ActionEvent* e,void*) noexcept{
 if(!e||e->kind!=Input::ActionEventKind::Pressed)return Input::ActionResult::Ignored;
 AcquireSRWLockExclusive(&lock);if(open){open=false;shared=false;received=false;ReleaseSRWLockExclusive(&lock);return Input::ActionResult::Handled;}ReleaseSRWLockExclusive(&lock);
 Snapshot s=capture(c);if(!valid(s))return Input::ActionResult::Ignored;
 AcquireSRWLockExclusive(&lock);inGame=true;local=s;open=true;shared=true;received=false;auto p=peer;ReleaseSRWLockExclusive(&lock);
 if(p){sendOwn(c,p);net->sendToClient(c,channel,p,msgRequest,nullptr,0);}
 else {net->connectToHost(c,channel);sendOwn(c,0);net->sendToHost(c,channel,msgRequest,nullptr,0);}
 return Input::ActionResult::Handled;
}
const char* names[slots]={"Head","Amulet","Body","Right hand","Left hand","Right ring","Left ring","Belt","Boots","Gloves","Weapon swap R","Weapon swap L"};
const char* qualities[]={"Unknown","Inferior","Normal","Superior","Magic","Set","Rare","Unique","Crafted"};
void draw(const PluginContext* c,const Overlay::Frame* f,float x,float y,const char* text,float size,Overlay::Color color){Overlay::TextRequest r{};r.structSize=sizeof(r);r.canvas=f->canvas;r.position={x,y};r.color=color;r.textSize=size;r.text=text;r.textLength=(uint32_t)strlen(text);overlay->drawText(c,&r);}
void render(const PluginContext* c,const Overlay::Frame* f,void*) noexcept{
 if(!f||f->screenWidth<320||f->screenHeight<240)return;Snapshot s{};bool show,ready;AcquireSRWLockShared(&lock);show=open&&inGame;ready=received;s=remote;ReleaseSRWLockShared(&lock);if(!show)return;
 float scale=f->screenHeight/720.f;float x=f->screenWidth*.12f,y=f->screenHeight*.10f,w=f->screenWidth*.76f,h=f->screenHeight*.78f,sz=17*scale;
 Overlay::FilledRectangleRequest bg{};bg.structSize=sizeof(bg);bg.canvas=f->canvas;bg.rect={x,y,x+w,y+h};bg.color={.04f,.04f,.05f,.96f};overlay->drawFilledRectangle(c,&bg);
 Overlay::Color gold{.9f,.76f,.43f,1},white{.9f,.9f,.9f,1};draw(c,f,x+16*scale,y+12*scale,"INSPECT LAN - READ ONLY",24*scale,gold);
 draw(c,f,x+16*scale,y+48*scale,"O closes / shares your equipment while open",sz,white);
 if(!ready){draw(c,f,x+16*scale,y+82*scale,"Waiting for the other player to press O (both need this plugin).",sz,white);return;}
 for(unsigned i=0;i<slots;++i){auto& a=s.equipment[i];char line[160]{};if(!a.present)snprintf(line,sizeof(line),"%s: --",names[i]);else{char code[5]{};for(unsigned j=0;j<4;++j){char b=(char)(a.code>>(8*j));code[j]=(b>=32&&b<127)?b:' ';}snprintf(line,sizeof(line),"%s: %s | %s | ilvl %u | sockets %u/%u | durability %u/%u%s",names[i],code,qualities[a.quality],a.level,a.filled,a.sockets,a.durability,a.maxDurability,(a.state&Items::ItemStateEthereal)?" | ETH":"");}draw(c,f,x+16*scale,y+(88+25*i)*scale,line,sz,white);}
 draw(c,f,x+16*scale,y+(88+25*slots+12)*scale,"Preview: base codes and metadata only; no native item tooltips.",sz,gold);
}
}
extern "C" __declspec(dllexport) const PluginInfo* D2RLoaderGetPluginInfo() noexcept{return &info;}
extern "C" __declspec(dllexport) void D2RLoaderUnloadPlugin() noexcept;
extern "C" __declspec(dllexport) bool D2RLoaderLoadPlugin(const PluginContext* c) noexcept{
 if(!HasContext(c)||c->QueryService(&inv)!=ServiceQueryResult::Success||c->QueryService(&item)!=ServiceQueryResult::Success||c->QueryService(&input)!=ServiceQueryResult::Success||c->QueryService(&net)!=ServiceQueryResult::Success||c->QueryService(&overlay)!=ServiceQueryResult::Success||c->QueryService(&life)!=ServiceQueryResult::Success)return false;
 if(!inv||!item||!input||!net||!overlay||!life||!inv->getLocalPlayer||!inv->getEquippedItem||!item->getItemInfo||!input->registerAction||!net->registerChannel||!net->sendToHost||!net->sendToClient||!net->connectToHost||!overlay->registerFrameCallback||!overlay->drawFilledRectangle||!overlay->drawText||!life->registerGameplayEventListener)return false;
 owner=c;Network::ChannelRegistration n{};n.structSize=sizeof(n);n.localChannelId=1;n.compatibilityToken=0x495350310001ULL;n.hostMessage=host;n.clientMessage=client;n.connectionState=connected;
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
 Input::ActionRegistration k{};k.structSize=sizeof(k);k.logicalId="inspect";k.displayName="Inspect LAN";k.category="VanillaDeluxe";k.defaultPrimary={Input::Key::O,Input::Modifier::None};k.callback=key;
 if (input->registerAction(c, &k, &action) != Input::Result::Success) {
     c->LogError("Inspect LAN: O action registration failed");
     D2RLoaderUnloadPlugin();
     return false;
 }
 return true;
}
extern "C" __declspec(dllexport) void D2RLoaderUnloadPlugin() noexcept {AcquireSRWLockExclusive(&lock);open=false;shared=false;inGame=false;ReleaseSRWLockExclusive(&lock);
 if(owner){if(action&&input->unregisterAction)input->unregisterAction(owner,action);if(frameHandle&&overlay->unregisterFrameCallback)overlay->unregisterFrameCallback(owner,frameHandle);for(auto &h:gameHandles){if(h&&life->unregisterGameplayEventListener)life->unregisterGameplayEventListener(owner,h);h={};}if(channel&&net->unregisterChannel)net->unregisterChannel(owner,channel);}action={};frameHandle={};channel={};peer={};owner=nullptr;
}

