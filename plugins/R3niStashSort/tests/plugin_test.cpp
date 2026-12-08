#define STASH_SORT_TEST
#include "../src/StashSort.cpp"
#include <D2RLPlugin/item_interactions.h>
#include "dense_fixtures.h"

#include <cassert>
#include <vector>
#include <string>
#include <cstdio>
#include <cstring>
using namespace D2RL;
using D2RL::Items::ItemContainer;
namespace Mock {
std::vector<Items::ItemInfo> database;
std::vector<std::string> logs;
ItemInteractions::ItemInteractionListener itemListener{};
SharedEvents::UiMessageListener uiListener{};
Lifecycle::GameplayEventListener lifeListeners[2]{};
int lifeCount=0,commits=0,queries=0,enumerations=0;bool failRead=false,failTxn=false;int failAt=-1;bool hideClient=false,skipUI=false;
bool gamePhase=false,splitBanks=false;int staleUiReads=0;
constexpr ItemHandle ServerOffset=0x100000;
PlayerHandle player=55;ItemHandle cursor=0;
Inventory::Result cursorResult=Inventory::Result::NotFound;
Threads::Result queueResult=Threads::Result::Success;
Threads::Callback pendingUI=nullptr;void* uiData=nullptr;
Threads::Callback pending=nullptr;void* pendingData=nullptr;
InventoryService inv{};ItemService item{};ItemInteractionService interaction{};SharedEventService event{};ThreadService thread{};LifecycleService life{};
PanelService panelService{};ResourceService resourceService{};
PluginContext context{};PluginApi api{};
void logger(const PluginContext*,const char* s) noexcept {logs.emplace_back(s);}
void console(const PluginContext*,const char*,ConsoleMessageKind) noexcept {}
bool regCommand(const PluginContext*,const ConsoleCommandRegistration*) noexcept {return true;}
Inventory::Result getPlayer(const PluginContext*,PlayerHandle* p) noexcept {*p=player+(gamePhase&&splitBanks?ServerOffset:0);return Inventory::Result::Success;}
Inventory::Result getCursor(const PluginContext*,PlayerHandle p,ItemHandle* v) noexcept {if(p!=player+(gamePhase&&splitBanks?ServerOffset:0))return Inventory::Result::StaleHandle;*v=cursor;return cursorResult;}
Items::Result getInfo(const PluginContext*,ItemHandle h,Items::ItemInfo* p) noexcept {
    if(gamePhase&&splitBanks&&h<ServerOffset){++staleUiReads;return Items::Result::StaleHandle;}
    for(const auto& it:database)if(it.handle+(gamePhase&&splitBanks?ServerOffset:0)==h){*p=it;return Items::Result::Success;}return Items::Result::StaleHandle;
}
Inventory::Result enumerate(const PluginContext* c,PlayerHandle p,const Inventory::ItemFilter* f,Inventory::ItemCallback cb,void* data) noexcept {
    ++enumerations;if(failRead||p!=player+(gamePhase&&splitBanks?ServerOffset:0))return Inventory::Result::Unavailable;
    for(const auto& it:database)if(f->containerMask&Items::ContainerBit(it.container)){
        auto snapshot=it;if(gamePhase&&splitBanks){snapshot.handle+=ServerOffset;snapshot.generationSeed+=77;snapshot.itemSeed+=99;}
        if(cb(c,&snapshot,data)==Inventory::IterationAction::Stop)break;
    }
    return Inventory::Result::Success;
}
Items::Result txn(const PluginContext*,const Items::ExistingItemTransaction* tx,Items::ExistingItemTransactionResult* result) noexcept {
    assert(gamePhase);
    assert(tx->structSize==Items::ExistingItemTransactionSize&&tx->player==player+(splitBanks?ServerOffset:0)&&tx->operationCount>0);
    if(failTxn||commits==failAt){result->committedOperationCount=0;result->failureIndex=0;return Items::Result::Conflict;}
    assert(tx->operationCount==1); // no batch swap against an occupied client grid
    std::vector<int> selected;std::vector<Packing::Item> rects;std::vector<Packing::Position> pos;
    ItemContainer container=ItemContainer::Unknown;uint32_t page=Items::DefaultValue;
    for(unsigned i=0;i<tx->operationCount;++i){const auto& op=tx->operations[i];
        assert(op.structSize==Items::ExistingItemOperationSize&&!op.flags&&op.kind==Items::ExistingItemOperationKind::Move);
        const auto& d=op.move.destination;assert(d.structSize==Items::ItemDestinationSize&&d.placement==Items::Placement::Exact);
        if(!i){container=d.container;page=d.sharedStashPage;}
        assert(d.container==container&&d.sharedStashPage==page);
        bool found=false;for(int j=0;j<(int)database.size();++j)if(database[j].handle+(splitBanks?ServerOffset:0)==op.item){
            const auto& it=database[j];assert(StashSort::samePage(it,container,page));
            int iw,ih;assert(baseSize(it.code,iw,ih));
            for(int other=0;other<(int)database.size();++other)if(other!=j&&StashSort::samePage(database[other],container,page)){
                int ow,oh;assert(baseSize(database[other].code,ow,oh));
                assert(!MoveSchedule::overlap({(int)d.x,(int)d.y},iw,ih,{database[other].x,database[other].y},ow,oh));
            }
            for(int k:selected)assert(k!=j);selected.push_back(j);
            int w,h;assert(baseSize(it.code,w,h));rects.push_back({it.handle,w,h,it.x,it.y});pos.push_back({(int)d.x,(int)d.y});found=true;
        }assert(found);
    }
    assert(Packing::validate(rects.data(),pos.data(),rects.size(),16,13));
    // Cross-check every non-source item: no other page can be touched by batch.
    int scopeCount=0;for(const auto& it:database)if(StashSort::samePage(it,container,page))++scopeCount;
    assert(scopeCount>=(int)selected.size());
    for(unsigned i=0;i<selected.size();++i){database[selected[i]].x=pos[i].x;database[selected[i]].y=pos[i].y;}
    result->committedOperationCount=tx->operationCount;result->failureIndex=Items::NoFailedOperation;++commits;
    return Items::Result::Success;
}
Threads::Result queueUi(const PluginContext*,Threads::Callback cb,void* data) noexcept {assert(!pendingUI);pendingUI=cb;uiData=data;return Threads::Result::Success;}
Threads::Result queue(const PluginContext*,Threads::Callback cb,void* data) noexcept {if(queueResult!=Threads::Result::Success)return queueResult;assert(!pending);pending=cb;pendingData=data;return Threads::Result::Success;}
ItemInteractions::Result registerItem(const PluginContext*,const ItemInteractions::ItemInteractionListener* l,ItemInteractions::ListenerHandle* h) noexcept {itemListener=*l;*h=1;return ItemInteractions::Result::Success;}
ItemInteractions::Result unregisterItem(const PluginContext*,ItemInteractions::ListenerHandle) noexcept {return ItemInteractions::Result::Success;}
SharedEvents::Result registerUi(const PluginContext*,const SharedEvents::UiMessageListener* l,SharedEvents::ListenerHandle* h) noexcept {uiListener=*l;*h=2;return SharedEvents::Result::Success;}
SharedEvents::Result unregisterUi(const PluginContext*,SharedEvents::ListenerHandle) noexcept {return SharedEvents::Result::Success;}
Lifecycle::Result registerLife(const PluginContext*,const Lifecycle::GameplayEventListener* l,Lifecycle::ListenerHandle* h) noexcept {lifeListeners[lifeCount++]=*l;*h=2+lifeCount;return Lifecycle::Result::Success;}
Lifecycle::Result unregisterLife(const PluginContext*,Lifecycle::ListenerHandle) noexcept {return Lifecycle::Result::Success;}
Panels::Result registerPanel(const PluginContext*,const Panels::PanelRegistration* r,Panels::RegistrationHandle* h) noexcept {assert(!strcmp(r->localId,"SortPage"));*h=21;return Panels::Result::Success;}
Panels::Result unregisterPanel(const PluginContext*,Panels::RegistrationHandle) noexcept {return Panels::Result::Success;}
Resources::Result registerResource(const PluginContext*,const Resources::ResourceRegistration* r,Resources::RegistrationHandle* h) noexcept {assert(!strcmp(r->path,"data/global/ui/layouts/r3ni-stash-sort/SortPage.json"));assert(strstr(static_cast<const char*>(r->bytes),"r3ni-stash-sort/SortPage"));*h=22;return Resources::Result::Success;}
Resources::Result unregisterResource(const PluginContext*,Resources::RegistrationHandle) noexcept {return Resources::Result::Success;}
ServiceQueryResult query(const PluginContext*,ServiceId id,uint32_t v,const void** s) noexcept {
    ++queries;assert(v==1);switch(id){case ServiceId::Inventory:*s=&inv;break;case ServiceId::Item:*s=&item;break;
    case ServiceId::Thread:*s=&thread;break;case ServiceId::ItemInteraction:*s=&interaction;break;
    case ServiceId::SharedEvent:*s=&event;break;
    case ServiceId::Panel:*s=&panelService;break;case ServiceId::Resource:*s=&resourceService;break;case ServiceId::Lifecycle:*s=&life;break;
    default:*s=nullptr;return ServiceQueryResult::Unavailable;}
    return ServiceQueryResult::Success;
}
void initialize(){
    inv.serviceSize=InventoryServiceSize;inv.serviceVersion=1;inv.getLocalPlayer=getPlayer;inv.getCursorItem=getCursor;inv.forEachInventoryItem=enumerate;
    item.serviceSize=ItemServiceSize;item.serviceVersion=1;item.getItemInfo=getInfo;item.executeExistingItemTransaction=txn;item.capabilities=1;
    thread.serviceSize=ThreadServiceSize;thread.serviceVersion=1;thread.runOnGameThread=queue;thread.runOnUiThread=queueUi;
    interaction.serviceSize=ItemInteractionServiceSize;interaction.serviceVersion=1;interaction.supportedContainerMask=StashSort::StashMask;interaction.registerListener=registerItem;interaction.unregisterListener=unregisterItem;
    event.serviceSize=SharedEventServiceSize;event.serviceVersion=1;event.registerUiMessageListener=registerUi;event.unregisterUiMessageListener=unregisterUi;
    life.serviceSize=LifecycleServiceSize;life.serviceVersion=1;life.registerGameplayEventListener=registerLife;life.unregisterGameplayEventListener=unregisterLife;
    panelService.serviceSize=PanelServiceSize;panelService.serviceVersion=1;panelService.registerPanel=registerPanel;panelService.unregisterPanel=unregisterPanel;
    resourceService.serviceSize=ResourceServiceSize;resourceService.serviceVersion=1;resourceService.registerResource=registerResource;resourceService.unregisterResource=unregisterResource;
    api.apiSize=PluginApiSize;api.queryService=query;api.logInfo=logger;api.registerConsoleCommand=regCommand;api.writeConsoleMessage=console;
    context.contextSize=sizeof(context);context.abiVersion=4;context.api=&api;context.activeMod="VanillaDeluxe";context.loadScope=LoadScope::Mod;
}
void reset(){
    assert(!pending&&!pendingUI);failAt=-1;hideClient=skipUI=false;gamePhase=splitBanks=false;staleUiReads=0;database.clear();commits=enumerations=0;failRead=failTxn=false;queueResult=Threads::Result::Success;cursor=0;cursorResult=Inventory::Result::NotFound;
    StashSort::busy=0;StashSort::status=0;StashSort::statusUntil=0;StashSort::enabled=1;
    for(int i=0;i<5;++i){Items::ItemInfo it{};it.structSize=Items::ItemInfoSize;it.handle=100+i;it.runtimeId=100+i;it.code=Items::MakeItemCode("rin");it.container=ItemContainer::SharedStash;it.sharedStashPage=7;it.x=i*3;it.y=i*2;it.generationSeed=1234+i;it.itemSeed=93847+i;it.quality=Items::Quality::Unique;it.qualityRecordId=20+i;it.socketedItemCount=i%2;it.quantity=1;database.push_back(it);}
    // Other shared page, personal stash and inventory must stay byte-for-byte.
    for(int i=0;i<3;++i){auto it=database[0];it.handle=200+i;it.runtimeId=200+i;it.sharedStashPage=8;it.container=i==0?ItemContainer::SharedStash:i==1?ItemContainer::PersonalStash:ItemContainer::Inventory;database.push_back(it);}
}
void run(){assert(pending);auto cb=pending;auto data=pendingData;pending=nullptr;gamePhase=true;cb(&context,data);gamePhase=false;
    if(!skipUI){int attempts=0;while(pendingUI){assert(++attempts<=12);auto cbUI=pendingUI;pendingUI=nullptr;cbUI(&context,uiData);}}
}
SharedEvents::UiMessageAction send(const char* target,const char* command,const char* value=nullptr){SharedEvents::UiMessageEvent e{};e.structSize=SharedEvents::UiMessageEventSize;e.target=target;e.command=command;e.text=value;return uiListener.callback(&context,&e,nullptr);}
}

namespace UI {
std::vector<uint8_t> code(0x820000);
uint8_t root[8]{},bank[8]{},basic[8]{},tabs[0x1800]{},grid[0x700]{},unit[16]{},rootVar[8]{};
int tab=1,page=7,width=16;bool empty=false,missing=false;
template<class T>void set(void* b,int off,T v){memcpy(static_cast<uint8_t*>(b)+off,&v,sizeof v);}
bool read(uintptr_t p,void* out,size_t n){
    struct Region {const void* p;size_t n;};
    Region regions[]={{code.data(),code.size()},{root,sizeof root},{bank,sizeof bank},{basic,sizeof basic},{tabs,sizeof tabs},{grid,sizeof grid},{unit,sizeof unit},{rootVar,sizeof rootVar}};
    for(auto r:regions){uintptr_t a=reinterpret_cast<uintptr_t>(r.p);if(p>=a&&p-a<=r.n&&n<=r.n-(p-a)){memcpy(out,reinterpret_cast<const void*>(p),n);return true;}}return false;
}
void* panel(void* r,const char* name){assert(r==root);return !missing&&!strcmp(name,"BankExpansionLayout")?bank:nullptr;}
void* child(void* p,const char* name){
    if(p==bank&&!strcmp(name,"BankTabs")){set(tabs,0x16c4,tab);return tabs;}
    if(p==bank&&!strcmp(name,"basicstash_container"))return basic;
    if(p==basic&&!strcmp(name,"grid")){set(grid,0x628,width);set(grid,0x62c,13);return grid;}return nullptr;
}
void* at(void* g,const NativeUI::Point* p){
    assert(g==grid);if(empty||Mock::hideClient)return nullptr;
    for(const auto& item:Mock::database){if(item.container!=(tab?ItemContainer::SharedStash:ItemContainer::PersonalStash)||(tab&&item.sharedStashPage!=(uint32_t)page))continue;
        int w,h;assert(baseSize(item.code,w,h));if(p->x>=item.x&&p->x<item.x+w&&p->y>=item.y&&p->y<item.y+h){set(unit,0,uint32_t(4));set(unit,8,item.runtimeId);return unit;}}
    return nullptr;
}
void init(){
    NativeUI::core=reinterpret_cast<uintptr_t>(code.data());NativeUI::reader=read;
    set(code.data(),0,uint16_t(0x5a4d));set(code.data(),0x3c,uint32_t(0x100));set(code.data(),0x100,uint32_t(0x4550));
    set(code.data(),0x108,uint32_t(0x6ab37824));set(code.data(),0x150,uint32_t(0x12e0000));
    const uint8_t a[]={0x48,0x8b,0x05,0x55,0xc6,0x26,0x00,0x48,0x8b,0x08};memcpy(code.data()+0x495554,a,sizeof a);
    const uint8_t b[]={0xff,0x15,0x66,0xdf,0x26,0};memcpy(code.data()+0x49556c,b,sizeof b);
    const uint8_t c[]={0xff,0x15,0xca,0xc5,0x26,0};memcpy(code.data()+0x496c80,c,sizeof c);
    const uint8_t d[]={0xff,0x15,0xa4,0x98,0xef,0xff};memcpy(code.data()+0x8150be,d,sizeof d);
    set(rootVar,0,reinterpret_cast<uintptr_t>(root));set(code.data(),0x701bb0,reinterpret_cast<uintptr_t>(rootVar));
    set(code.data(),0x7034d8,reinterpret_cast<uintptr_t>(panel));set(code.data(),0x703250,reinterpret_cast<uintptr_t>(child));set(code.data(),0x70e968,reinterpret_cast<uintptr_t>(at));
    assert(NativeUI::contract());
}
void reset(){Mock::reset();tab=1;page=7;width=16;empty=missing=false;}
void click(){assert(Mock::send("PanelManager","OpenPanel","r3ni-stash-sort/SortPage")==SharedEvents::UiMessageAction::Consume);}
}
int main(){
    using namespace Mock;initialize();UI::init();
    // Runtime services MUST initialize even when exeBase is zero. This was the
    // old silent no-op branch. A button in JSON alone does not prove DLL readiness.
    assert(!context.exeBase&&StashSort::load(&context)&&queries>0&&StashSort::read(StashSort::enabled)==1);StashSort::cleanup();lifeCount=0;
    item.capabilities=0;assert(!StashSort::load(&context));StashSort::cleanup();item.capabilities=1;assert(StashSort::load(&context));
    for (int position : {0, 3}) {
        for (const char* code : {"md1", "csc", "kcr", "cah", "d00", "p2a"}) {
            UI::reset();
            database[position].code = Items::MakeItemCode(code[0], code[1], code[2]);
            auto original = database;
            UI::click();
            run();
            assert(commits > 0 && StashSort::read(StashSort::status) == StashSort::Sorted);
            for (unsigned i = 0; i < database.size(); ++i) {
                auto actual = database[i];
                if (i < 5) { actual.x = original[i].x; actual.y = original[i].y; }
                assert(!memcmp(&actual, &original[i], sizeof actual));
            }
        }
    }
    UI::reset();
    assert(send("PanelManager","OpenPanel","r3ni-compendium/Search")==SharedEvents::UiMessageAction::Continue&&!pending);
    assert(send("BankPanelMessage","R3niSort")==SharedEvents::UiMessageAction::Continue&&!pending);
    auto before=database;UI::click();assert(pending);run();assert(commits>0);
    for(unsigned i=0;i<database.size();++i){auto a=database[i],b=before[i];if(i<5){a.x=b.x;a.y=b.y;}assert(!memcmp(&a,&b,sizeof a));}
    {int previous=commits;UI::click();run();assert(commits==previous&&StashSort::read(StashSort::status)==StashSort::Packed);}
    UI::reset();UI::page=8;UI::click();run();assert(commits==0); // single item already at origin; page 7 untouched
    UI::reset();UI::empty=true;UI::click();assert(!pending&&commits==0&&StashSort::read(StashSort::status)==StashSort::Empty);
    UI::reset();UI::tab=2;UI::click();assert(!pending&&commits==0); // Materials/Gems/Runes refuse
    UI::reset();UI::width=10;UI::click();assert(!pending&&commits==0);
    UI::reset();UI::missing=true;UI::click();assert(!pending&&commits==0);
    UI::reset();UI::code[0x8150be]^=1;UI::click();assert(!pending&&commits==0);UI::code[0x8150be]^=1;
    UI::reset();cursor=999;cursorResult=Inventory::Result::Success;UI::click();assert(!pending&&commits==0);
    UI::reset();UI::click();cursor=999;cursorResult=Inventory::Result::Success;run();assert(commits==0);
    UI::reset();UI::click();database[0].sharedStashPage=9;run();assert(commits==0);
    UI::reset();UI::click();database[0].code=Items::MakeItemCode("amu");run();assert(commits==0);
    UI::reset();UI::click();database[0].classId++;run();assert(commits==0);
    UI::reset();UI::click();database[0].runtimeId++;run();assert(commits==0);
    UI::reset();UI::click();database[0].x++;run();assert(commits==0);
    UI::reset();UI::click();database[1].x++;run();assert(commits==0&&StashSort::read(StashSort::status)==StashSort::Changed);
    assert(logs.back().find("page or item changed")!=std::string::npos);
    UI::reset();UI::click();database.push_back(database[0]);run();assert(commits==0);
    UI::reset();UI::click();failRead=true;run();assert(commits==0&&StashSort::read(StashSort::status)==StashSort::ReadFailed);
    // Model separate UI/game item banks: UI handles are stale on the game
    // thread and seeds differ, but selector identity/position remains stable.
    UI::reset();splitBanks=true;before=database;UI::click();run();assert(commits>0&&staleUiReads==0);
    for(unsigned i=0;i<database.size();++i){auto a=database[i],b=before[i];if(i<5){a.x=b.x;a.y=b.y;}assert(!memcmp(&a,&b,sizeof a));}
    {int previous=commits;UI::click();run();assert(commits==previous&&StashSort::read(StashSort::status)==StashSort::Packed);}
    UI::reset();splitBanks=true;UI::tab=0;for(int i=0;i<5;++i){database[i].container=ItemContainer::PersonalStash;database[i].sharedStashPage=Items::DefaultValue;}database[6].container=ItemContainer::Inventory;
    UI::click();run();assert(commits>0&&staleUiReads==0);
    // Unrelated panel traffic must not fill the diagnostic log each frame.
    auto logCount=logs.size();for(int i=0;i<1000;++i)send("PanelManager","OpenPanel","AutoMap");assert(logs.size()==logCount);
    UI::reset();UI::click();send("BankPanelMessage","SharedStashRight");run();assert(commits==0&&StashSort::read(StashSort::status)==StashSort::Cancelled);
    UI::reset();queueResult=Threads::Result::Unavailable;UI::click();assert(!pending&&StashSort::read(StashSort::busy)==0&&StashSort::read(StashSort::status)==StashSort::HostOnly);
    UI::reset();before=database;failTxn=true;UI::click();run();assert(commits==0&&!memcmp(database.data(),before.data(),database.size()*sizeof(database[0])));
    UI::reset();UI::click();pending=nullptr;StashSort::onSession(&context,nullptr,nullptr);UI::click();run();assert(commits>0);
    UI::reset();UI::tab=0;for(int i=0;i<5;++i){database[i].container=ItemContainer::PersonalStash;database[i].sharedStashPage=Items::DefaultValue;}database[6].container=ItemContainer::Inventory;database[6].x=1;
    UI::click();run();assert(commits>0);
    // The user reproduced missing items independently on PS and SS. Test
    // the exact sequence within one session and inspect all cells after each.
    UI::reset();UI::tab=0;for(int i=0;i<5;++i)database[i].container=ItemContainer::PersonalStash;
    database[6].container=ItemContainer::Inventory;before=database;
    UI::click();run();assert(commits>0&&StashSort::read(StashSort::status)==StashSort::Sorted);
    auto personalAfter=database;UI::tab=1;UI::page=8;database[5].x=9;database[5].y=8;
    UI::click();run();assert(StashSort::read(StashSort::status)==StashSort::Sorted);
    for(int i=0;i<5;++i)assert(!memcmp(&database[i],&personalAfter[i],sizeof(database[i])));
    // A failed later move stops the plan, preserving a valid intermediate grid.
    UI::reset();failAt=1;UI::click();run();assert(commits==1&&StashSort::read(StashSort::status)==StashSort::Partial);
    // A successful server move must not be reported as Sorted when client cells
    // are missing. Retry bounded UI callbacks and emit an explicit failure.
    UI::reset();UI::click();hideClient=true;run();assert(commits>0&&StashSort::read(StashSort::status)==StashSort::ViewFailed);
    UI::reset();skipUI=true;UI::click();run();assert(pendingUI&&StashSort::read(StashSort::busy)==4);
    {int previous=commits;UI::click();assert(!pending&&commits==previous);}
    send("BankPanelMessage","SharedStashRight");auto check=pendingUI;pendingUI=nullptr;check(&context,nullptr);
    assert(StashSort::read(StashSort::busy)==0&&StashSort::read(StashSort::status)==StashSort::ViewSkipped);
    // Page count belongs to the loader. Exercise the same loaded plugin with
    // different total counts, first/last pages and transitions in both directions.
    const int counts[]={1,2,5,20,21,40,100,200,5,1};int pageCases=0;
    for(int count:counts)for(int target: {0,count-1}){
        UI::reset();splitBanks=true;database.erase(database.begin()+5); // remove original page-8 sentinel
        for(int i=0;i<5;++i)database[i].sharedStashPage=static_cast<uint32_t>(target);
        for(int page=0;page<count;++page)if(page!=target){auto it=database[0];it.handle=1000+page;it.runtimeId=1000+page;it.sharedStashPage=page;it.x=0;it.y=0;database.push_back(it);}
        UI::page=target;before=database;UI::click();assert(pending);run();assert(commits>0);
        for(unsigned i=0;i<database.size();++i){auto got=database[i],old=before[i];
            if(i<5){got.x=old.x;got.y=old.y;}assert(!memcmp(&got,&old,sizeof got));}
        {int previous=commits;UI::click();run();assert(commits==previous);}++pageCases;
    }
    // Synthetic dense layouts matching the two reported item COUNTS. These
    // are not reconstructed user layouts: the runtime log lacks item rectangles.
    // Old planning rejects both; exercise the shipping path on SS pages 3 and 2
    // with a full 20-page bank, split UI/game handles and unchanged sentinels.
    int denseCases=0;
    for(auto fixture:{std::pair{Dense41,41},std::pair{Dense46,46}}){
        UI::reset();splitBanks=true;auto prototype=database[0];database.clear();UI::page=fixture.second==41?3:2;
        for(int i=0;i<fixture.second;++i){const auto& rectangle=fixture.first[i];auto it=prototype;
            it.handle=1000+i;it.runtimeId=1000+i;it.sharedStashPage=UI::page;it.x=rectangle.x;it.y=rectangle.y;it.code=0;
            for(auto base:BaseSizes)if(base.w==rectangle.w&&base.h==rectangle.h){it.code=base.code;break;}assert(it.code);
            database.push_back(it);
        }
        for(int page=0;page<20;++page)if(page!=UI::page){auto it=prototype;it.handle=4000+page;it.runtimeId=4000+page;it.sharedStashPage=page;database.push_back(it);}
        auto ps=prototype;ps.handle=5000;ps.runtimeId=5000;ps.container=ItemContainer::PersonalStash;database.push_back(ps);
        before=database;UI::click();run();assert(commits>0&&StashSort::read(StashSort::status)==StashSort::Sorted);
        for(unsigned i=0;i<database.size();++i){auto got=database[i],old=before[i];if(i<(unsigned)fixture.second){got.x=old.x;got.y=old.y;}assert(!memcmp(&got,&old,sizeof got));}
        ++denseCases;
    }
    printf("Dense non-first SS pages: %d scenarios passed (41/46 items, 20 tabs); all intermediate client destinations vacant.\n",denseCases);
    // Shrinking/removing a selected page after capture must never redirect to 0.
    UI::reset();UI::page=99;for(int i=0;i<5;++i)database[i].sharedStashPage=99;
    UI::click();assert(pending);database.erase(database.begin(),database.begin()+5);UI::page=0;
    before=database;run();assert(commits==0&&StashSort::read(StashSort::status)==StashSort::Changed);
    assert(!memcmp(database.data(),before.data(),database.size()*sizeof(database[0])));
    printf("Page-count regression: %d first/last-page scenarios passed (1,2,5,20,21,40,100,200 tabs, growth/shrink transitions), plus removed-page refusal.\n",pageCases);
    StashSort::cleanup();puts("Single-click plugin: split UI/game banks, fresh authoritative handles, strict runtime/base/position/page matching, quiet unrelated UI traffic, native UI selection, different PS/SS pages, empty/special tabs, changed Core rejection, zero-exeBase startup, identity preservation, cursor/navigation/session cancellation vacancy-ordered moves, independent PS/SS display checks, missing-display detection, partial failure and transaction failures passed.");
}
