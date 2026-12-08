#include "platform.h"
#include <D2RLPlugin/context.h>
#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/shared_events.h>
#include <D2RLPlugin/lifecycle_events.h>
#include <D2RLPlugin/threads.h>
#include <D2RLPlugin/overlay.h>
#include <D2RLPlugin/panels.h>
#include <D2RLPlugin/resources.h>
#include "packing.h"
#include "planning.h"
#include "base_sizes.h"
#include "native_ui.h"
#include "runtime_log.h"
#ifndef STASH_SORT_TEST
extern "C" void* memset(void* p,int v,size_t n){auto* b=static_cast<volatile unsigned char*>(p);while(n--)*b++=static_cast<unsigned char>(v);return p;}
extern "C" void* memcpy(void* p,const void* q,size_t n){auto* b=static_cast<volatile unsigned char*>(p);auto* a=static_cast<const volatile unsigned char*>(q);while(n--)*b++=*a++;return p;}
extern "C" void* memmove(void* p,const void* q,size_t n){auto* b=static_cast<volatile unsigned char*>(p);auto* a=static_cast<const volatile unsigned char*>(q);if(b<a){for(size_t i=0;i<n;++i)b[i]=a[i];}else{while(n){--n;b[n]=a[n];}}return p;}
#endif
namespace StashSort {
using namespace D2RL;
using Items::ItemContainer;
constexpr int Width=16,Height=13;
constexpr uint32_t StashMask=Items::ContainerBit(ItemContainer::PersonalStash)|Items::ContainerBit(ItemContainer::SharedStash);
const PluginContext* ctx=nullptr;
const InventoryService* inventory=nullptr;const ItemService* items=nullptr;
const SharedEventService* events=nullptr;
const PanelService* panels=nullptr;const ResourceService* resources=nullptr;
Panels::RegistrationHandle triggerPanel=0;Resources::RegistrationHandle triggerResource=0;
const ThreadService* threads=nullptr;const LifecycleService* lifecycle=nullptr;const OverlayService* overlay=nullptr;
SharedEvents::ListenerHandle messageHandle=0;
Lifecycle::ListenerHandle lifeHandles[2]{};Overlay::CallbackHandle overlayHandle=0;
volatile LONG busy=0,status=0,enabled=0; // 0 idle, 1 UI capture, 2 queued, 3 running, 4 UI confirmation.
alignas(8) volatile LONG64 epoch=0,statusUntil=0;
enum Status {None,Empty,PageUnavailable,Queued,Sorted,Packed,Cancelled,Cursor,Changed,InvalidLayout,UnknownBase,ReadFailed,MoveFailed,HostOnly,Working,Unavailable,NoSafeSpace,Partial,VerifyFailed,Confirming,ViewFailed,ViewSkipped};
const char* statusText(int s) noexcept {
    switch(s){case Empty:return "Sort: this page is empty.";
    case PageUnavailable:return "Sort: cannot read the open stash page. See R3niStashSort.runtime.log.";
    case Queued:return "Sort: waiting for game thread...";case Working:return "Sort: packing page...";
    case Sorted:return "Sort: page packed.";case Packed:return "Sort: no better safe layout found; page unchanged.";
    case Cancelled:return "Sort: cancelled.";case Cursor:return "Sort: put down the item on your cursor first.";
    case Changed:return "Sort: page or item changed; try again.";case InvalidLayout:return "Sort: unexpected item layout; nothing moved.";
    case UnknownBase:return "Sort: unknown item size; nothing moved. See loader log.";
    case ReadFailed:return "Sort: cannot read all page items; nothing moved.";
    case MoveFailed:return "Sort: Core rejected the move transaction. See loader log.";
    case HostOnly:return "Sort: available in offline games and on the TCP/IP host.";
    case NoSafeSpace:return "Sort: no safe rearrangement found; free some space and retry. Nothing moved.";
    case Partial:return "Sort: stopped after some moves; see runtime log.";
    case VerifyFailed:return "Sort: final item verification failed; see runtime log.";
    case Confirming:return "Sort: checking stash display...";
    case ViewFailed:return "Sort: items moved but display verification failed; see runtime log.";
    case ViewSkipped:return "Sort: moves completed; display check cancelled after navigation.";
    case Unavailable:return "Sort: required shared-stash support unavailable.";
    default:return "Stash Sort 0.1.7-mods: idle (16 x 13).";}
}
LONG read(volatile LONG& x) noexcept {return InterlockedCompareExchange(&x,0,0);}
uint64_t read64(volatile LONG64& x) noexcept {return static_cast<uint64_t>(InterlockedCompareExchange64(&x,0,0));}
bool equal(const char* a,const char* b) noexcept {if(!a||!b)return false;while(*a&&*a==*b){++a;++b;}return *a==*b;}
void log(const char* s) noexcept {RuntimeLog::write(s);if(ctx)ctx->LogInfo(s);}
struct Text {char b[256]{};int n=0;void add(const char* s) noexcept {while(*s&&n<254)b[n++]=*s++;b[n]=0;}
    void num(uint64_t v) noexcept {char t[24];int k=0;do{t[k++]=static_cast<char>('0'+v%10);v/=10;}while(v);while(k&&n<254)b[n++]=t[--k];b[n]=0;}};
void notice(Status s,int milliseconds=5000) noexcept {
    InterlockedExchange(&status,s);InterlockedExchange64(&statusUntil,static_cast<LONG64>(GetTickCount64()+milliseconds));
    log(statusText(s));
}
bool cursorEmpty(PlayerHandle p) noexcept {
    ItemHandle cursor=0;auto r=inventory->getCursorItem(ctx,p,&cursor);
    return !cursor&&(r==Inventory::Result::Success||r==Inventory::Result::NotFound);
}
bool stash(ItemContainer c) noexcept {return c==ItemContainer::PersonalStash||c==ItemContainer::SharedStash;}
bool samePage(const Items::ItemInfo& a,ItemContainer c,uint32_t page) noexcept {
    return a.container==c&&(c!=ItemContainer::SharedStash||a.sharedStashPage==page);
}
struct Request {PlayerHandle player;Items::ItemInfo anchor;NativeUI::GridSnapshot visible;uint64_t revision;};
Request request{};
struct DisplayCheck {uint64_t revision;ItemContainer container;uint32_t page;int count,attempt;uint32_t cells[Width*Height];};
DisplayCheck displayCheck{};
struct Page {
    Items::ItemInfo info[Packing::MaxItems];Packing::Item rectangles[Packing::MaxItems];
    int count;bool failed,unknown;ItemContainer container;uint32_t page;
};
Inventory::IterationAction collect(const PluginContext*,const Items::ItemInfo* it,void* data) noexcept {
    auto& p=*static_cast<Page*>(data);
    if(!it||it->structSize<Items::ItemInfoRequiredSize){p.failed=true;return Inventory::IterationAction::Stop;}
    if(!samePage(*it,p.container,p.page))return Inventory::IterationAction::Continue;
    if(p.count>=Packing::MaxItems||!it->handle){p.failed=true;return Inventory::IterationAction::Stop;}
    int w=0,h=0;if(!baseSize(it->code,w,h)){
        Text t;t.add("StashSort: no dimensions for item code ");t.num(it->code);t.add(" runtimeId=");t.num(it->runtimeId);log(t.b);
        p.unknown=p.failed=true;return Inventory::IterationAction::Stop;
    }
    int i=p.count++;p.info[i]=*it;p.rectangles[i]={it->handle,w,h,it->x,it->y};
    return Inventory::IterationAction::Continue;
}
// UI ItemInfo selects the page only. Handles and seeds belong to the bank
// which produced the snapshot; never use them as game-thread move sources.
bool sameSelector(const Items::ItemInfo& a,const Items::ItemInfo& b) noexcept {
    return a.runtimeId==b.runtimeId&&a.code==b.code&&a.classId==b.classId&&
        samePage(a,b.container,b.sharedStashPage)&&a.x==b.x&&a.y==b.y;
}
void logSelector(const char* stage,const Items::ItemInfo& a) noexcept {
    Text t;t.add(stage);t.add(" runtimeId=");t.num(a.runtimeId);t.add(" code=");t.num(a.code);
    t.add(" classId=");t.num(a.classId);t.add(" container=");t.num(static_cast<uint32_t>(a.container));
    t.add(" page=");t.num(a.sharedStashPage);t.add(" x=");t.num(static_cast<uint32_t>(a.x));t.add(" y=");t.num(static_cast<uint32_t>(a.y));log(t.b);
}
Status perform(const Request& r) noexcept {
    if(r.revision!=read64(epoch)){log("GAME_CANCEL: navigation/session changed before snapshot.");return Cancelled;}
    PlayerHandle player=0;
    auto pr=inventory->getLocalPlayer(ctx,&player);
    if(pr!=Inventory::Result::Success||!player){Text t;t.add("GAME_REJECT: local player result=");t.num(static_cast<uint32_t>(pr));log(t.b);return ReadFailed;}
    if(!cursorEmpty(player))return Cursor;
    if(!stash(r.anchor.container)||(r.anchor.container==ItemContainer::SharedStash&&r.anchor.sharedStashPage==Items::DefaultValue)){
        log("GAME_REJECT: invalid page selector.");return Changed;
    }
    logSelector("GAME_SELECTOR",r.anchor);
    Page page{};page.container=r.anchor.container;page.page=r.anchor.sharedStashPage;
    Inventory::ItemFilter filter{};filter.structSize=Inventory::ItemFilterSize;filter.containerMask=Items::ContainerBit(page.container);
    auto er=inventory->forEachInventoryItem(ctx,player,&filter,collect,&page);
    Text snapshot;snapshot.add("GAME_SNAPSHOT result=");snapshot.num(static_cast<uint32_t>(er));snapshot.add(" items=");snapshot.num(page.count);
    snapshot.add(" failed=");snapshot.num(page.failed);log(snapshot.b);
    if(er!=Inventory::Result::Success||page.failed)return page.unknown?UnknownBase:ReadFailed;
    int matches=0;
    for(int i=0;i<page.count;++i){
        if(sameSelector(page.info[i],r.anchor))++matches;
        else if(page.info[i].runtimeId==r.anchor.runtimeId)logSelector("GAME_ANCHOR_MISMATCH",page.info[i]);
    }
    if(matches!=1){Text reject;reject.add("GAME_REJECT: anchor matches=");reject.num(matches);log(reject.b);return Changed;}
    // A vacancy schedule is safe only when the client's starting occupancy
    // agrees with the server, including ALL items, not just the anchor.
    uint32_t initialCells[Width*Height]{};
    for(int i=0;i<page.count;++i){const auto& a=page.rectangles[i];
        if(a.x<0||a.y<0||a.x+a.w>Width||a.y+a.h>Height)return InvalidLayout;
        for(int y=0;y<a.h;++y)for(int x=0;x<a.w;++x){auto& cell=initialCells[(a.y+y)*Width+a.x+x];
            if(cell)return InvalidLayout;cell=page.info[i].runtimeId;
        }
    }
    for(int i=0;i<Width*Height;++i)if(initialCells[i]!=r.visible.cells[i]){log("INITIAL_VIEW_MISMATCH: client and game grid differ; nothing moved.");return Changed;}
    log("GAME_ANCHOR: matched page selector and complete client grid; using fresh game-thread handles.");
    auto planning=Planning::build(page.rectangles,page.count,Width,Height);
    const auto& plan=planning.layout;
    if(!plan.valid||!Packing::validate(page.rectangles,plan.positions,page.count,Width,Height))return InvalidLayout;
    Text planned;planned.add("PACKING_PLAN passes=");planned.num(planning.passes);planned.add(" localPasses=");planned.num(planning.localPasses);
    planned.add(" moves=");planned.num(planning.moves.count);planned.add(" freeRectangle=");planned.num(plan.score.freeRectangle);log(planned.b);
    int moved=0;for(int i=0;i<page.count;++i)if(plan.positions[i].x!=page.info[i].x||plan.positions[i].y!=page.info[i].y)++moved;
    if(!moved)return Packed;
    const auto& schedule=planning.moves;
    if(planning.alternatives){Text retry;retry.add("REACHABLE_PACKING attempts=");retry.num(planning.alternatives);retry.add(" accepted=");retry.num(schedule.valid);log(retry.b);}
    Text scheduled;scheduled.add("SAFE_SCHEDULE valid=");scheduled.num(schedule.valid);scheduled.add(" steps=");scheduled.num(schedule.count);
    scheduled.add(" temporary=");scheduled.num(schedule.temporary);scheduled.add(" items=");scheduled.num(page.count);scheduled.add(" strategy=");scheduled.num(schedule.strategy);log(scheduled.b);
    if(!schedule.valid){
        // Record a complete reproducible layout on refusal; counts alone cannot
        // establish whether a different sequence could have succeeded.
        for(int i=0;i<page.count;++i){const auto& a=page.rectangles[i];Text t;t.add("REFUSED_RECT id=");t.num(a.id);
            t.add(" code=");t.num(page.info[i].code);t.add(" w=");t.num(a.w);t.add(" h=");t.num(a.h);t.add(" x=");t.num(a.x);t.add(" y=");t.num(a.y);
            t.add(" targetX=");t.num(plan.positions[i].x);t.add(" targetY=");t.num(plan.positions[i].y);log(t.b);
        }return NoSafeSpace;
    }
    // Core emits a remove/add pair PER item, not remove-all/add-all. Never
    // move into another item's current rectangle, even if the atomic batch
    // occupancy validator would allow that swap. Preflight the ENTIRE schedule
    // first, then perform one ordinary identity-preserving Move per vacancy.
    for(int k=0;k<schedule.count;++k){
        if(r.revision!=read64(epoch))return k?Partial:Cancelled;
        if(!cursorEmpty(player))return k?Partial:Cursor;
        const auto& step=schedule.steps[k];const auto& source=page.info[step.item];
        Items::ExistingItemOperation op{};op.structSize=Items::ExistingItemOperationSize;
        op.kind=Items::ExistingItemOperationKind::Move;op.item=source.handle;
        auto& dest=op.move.destination;dest.structSize=Items::ItemDestinationSize;dest.container=page.container;
        dest.placement=Items::Placement::Exact;dest.x=step.to.x;dest.y=step.to.y;dest.sharedStashPage=page.page;
        Items::ExistingItemTransaction tx{};tx.structSize=Items::ExistingItemTransactionSize;
        tx.player=player;tx.operationCount=1;tx.operations=&op;
        Items::ExistingItemTransactionResult result{};result.structSize=Items::ExistingItemTransactionResultSize;
        auto rc=items->executeExistingItemTransaction(ctx,&tx,&result);
        if(rc!=Items::Result::Success||result.committedOperationCount!=1){
            Text t;t.add("MOVE_FAILED step=");t.num(k);t.add(" result=");t.num(static_cast<uint32_t>(rc));t.add(" committed=");t.num(result.committedOperationCount);
            t.add(" runtimeId=");t.num(source.runtimeId);t.add(" temporary=");t.num(step.temporary);log(t.b);return k?Partial:MoveFailed;
        }
    }
    // Verify every original identity and its metadata on the game thread.
    Page after{};after.container=page.container;after.page=page.page;
    er=inventory->forEachInventoryItem(ctx,player,&filter,collect,&after);
    if(er!=Inventory::Result::Success||after.failed||after.count!=page.count){log("FINAL_VERIFY_FAILED: page read/count mismatch.");return VerifyFailed;}
    for(int i=0;i<page.count;++i){int matches=0;const auto& before=page.info[i];
        for(int j=0;j<after.count;++j){const auto& now=after.info[j];if(now.handle!=before.handle)continue;
            bool metadata=now.runtimeId==before.runtimeId&&now.code==before.code&&now.classId==before.classId&&now.quality==before.quality&&
                now.qualityRecordId==before.qualityRecordId&&now.generationSeed==before.generationSeed&&now.itemSeed==before.itemSeed&&
                now.itemLevel==before.itemLevel&&now.quantity==before.quantity&&now.durability==before.durability&&now.maximumDurability==before.maximumDurability&&
                now.socketCount==before.socketCount&&now.socketedItemCount==before.socketedItemCount&&now.stateFlags==before.stateFlags;
            for(int z=0;z<3;++z)metadata=metadata&&now.prefixIds[z]==before.prefixIds[z]&&now.suffixIds[z]==before.suffixIds[z];
            if(metadata&&now.x==plan.positions[i].x&&now.y==plan.positions[i].y)++matches;
        }
        if(matches!=1){logSelector("FINAL_VERIFY_FAILED",before);return VerifyFailed;}
    }
    displayCheck={};displayCheck.revision=r.revision;displayCheck.container=page.container;displayCheck.page=page.page;displayCheck.count=page.count;
    for(int i=0;i<page.count;++i)for(int y=0;y<page.rectangles[i].h;++y)for(int x=0;x<page.rectangles[i].w;++x)
        displayCheck.cells[(plan.positions[i].y+y)*Width+plan.positions[i].x+x]=page.info[i].runtimeId;
    Text done;done.add("FINAL_VERIFY_OK items=");done.num(page.count);done.add(" moves=");done.num(schedule.count);done.add(" container=");done.num(static_cast<uint32_t>(page.container));
    done.add(" page=");done.num(page.page);log(done.b);
    return Sorted;
}
void checkDisplay(const PluginContext*,void*) noexcept {
    if(read(busy)!=4)return;
    if(displayCheck.revision!=read64(epoch)){log("DISPLAY_CHECK: cancelled by navigation/session.");notice(ViewSkipped);InterlockedExchange(&busy,0);return;}
    NativeUI::Selection selection{};NativeUI::GridSnapshot visible{};
    const auto result=NativeUI::select(selection,&visible);
    bool matches=result==NativeUI::Result::Found&&visible.tab==(displayCheck.container==ItemContainer::SharedStash?1:0);
    int mismatchedCells=0;
    for(int i=0;i<Width*Height;++i)if(visible.cells[i]!=displayCheck.cells[i])++mismatchedCells;
    if(matches&&!mismatchedCells){Text t;t.add("DISPLAY_VERIFY_OK items=");t.num(displayCheck.count);t.add(" attempts=");t.num(displayCheck.attempt+1);log(t.b);notice(Sorted);InterlockedExchange(&busy,0);return;}
    // Queue a later UI update, allowing normal client packets to be consumed.
    if(++displayCheck.attempt<12&&threads->runOnUiThread(ctx,checkDisplay,nullptr)==Threads::Result::Success)return;
    Text t;t.add("DISPLAY_VERIFY_FAILED result=");t.num(static_cast<uint32_t>(result));t.add(" mismatchedCells=");t.num(mismatchedCells);log(t.b);
    int shown=0;
    for(int i=0;i<Width*Height&&shown<6;++i)if(visible.cells[i]!=displayCheck.cells[i]){
        Text cell;cell.add("DISPLAY_CELL x=");cell.num(i%Width);cell.add(" y=");cell.num(i/Width);
        cell.add(" expectedId=");cell.num(displayCheck.cells[i]);cell.add(" actualId=");cell.num(visible.cells[i]);log(cell.b);++shown;
    }
    notice(ViewFailed);InterlockedExchange(&busy,0);
}
void run(const PluginContext*,void*) noexcept {
    if(InterlockedCompareExchange(&busy,3,2)!=2)return;
    const Request copy=request;notice(Working);Status result=perform(copy);
    if(result==Sorted){
        InterlockedExchange(&busy,4);notice(Confirming);
        if(threads->runOnUiThread(ctx,checkDisplay,nullptr)==Threads::Result::Success)return;
        log("DISPLAY_VERIFY_FAILED: UI callback unavailable.");notice(ViewFailed);
    }else notice(result);
    InterlockedExchange(&busy,0);
}
struct AnchorSearch {NativeUI::Selection selected;Items::ItemInfo item;int matches;};
Inventory::IterationAction findAnchor(const PluginContext*,const Items::ItemInfo* it,void* data) noexcept {
    auto& q=*static_cast<AnchorSearch*>(data);
    if(!it||it->structSize<Items::ItemInfoSize||it->runtimeId!=q.selected.runtimeId)return Inventory::IterationAction::Continue;
    const auto expected=q.selected.tab?ItemContainer::SharedStash:ItemContainer::PersonalStash;
    int w=0,h=0;
    if(it->container!=expected||!it->handle||!baseSize(it->code,w,h)||
       (expected==ItemContainer::SharedStash&&it->sharedStashPage==Items::DefaultValue)||
       q.selected.x<it->x||q.selected.y<it->y||q.selected.x>=it->x+w||q.selected.y>=it->y+h)return Inventory::IterationAction::Continue;
    q.item=*it;++q.matches;return Inventory::IterationAction::Continue;
}
void sortSelected() noexcept {
    if(!read(enabled)){notice(Unavailable);return;}
    log("BUTTON: single-click sort requested.");
    if(InterlockedCompareExchange(&busy,1,0)!=0){notice(Working);return;}
    PlayerHandle player=0;
    if(inventory->getLocalPlayer(ctx,&player)!=Inventory::Result::Success||!player){notice(Unavailable);InterlockedExchange(&busy,0);return;}
    if(!cursorEmpty(player)){notice(Cursor);InterlockedExchange(&busy,0);return;}
    AnchorSearch search{};
    NativeUI::GridSnapshot visible{};
    const auto selection=NativeUI::select(search.selected,&visible);
    Text detail;detail.add("UI_SELECTION result=");detail.num(static_cast<uint32_t>(selection));detail.add(" runtimeId=");detail.num(search.selected.runtimeId);detail.add(" tab=");detail.num(search.selected.tab);log(detail.b);
    if(selection!=NativeUI::Result::Found){notice(selection==NativeUI::Result::Empty?Empty:PageUnavailable);InterlockedExchange(&busy,0);return;}
    Inventory::ItemFilter filter{};filter.structSize=Inventory::ItemFilterSize;filter.containerMask=StashMask;
    auto result=inventory->forEachInventoryItem(ctx,player,&filter,findAnchor,&search);
    if(result!=Inventory::Result::Success||search.matches!=1){notice(Changed);InterlockedExchange(&busy,0);return;}
    detail=Text{};detail.add("PAGE_SELECTED container=");detail.num(static_cast<uint32_t>(search.item.container));detail.add(" page=");detail.num(search.item.sharedStashPage);detail.add(" anchor=");detail.num(search.item.runtimeId);log(detail.b);
    logSelector("UI_SELECTOR",search.item);
    request={player,search.item,visible,read64(epoch)};
    notice(Queued);InterlockedExchange(&busy,2);
    auto queued=threads->runOnGameThread(ctx,run,nullptr);
    if(queued!=Threads::Result::Success){InterlockedCompareExchange(&busy,0,2);notice(queued==Threads::Result::Unavailable?HostOnly:Unavailable);}
}
SharedEvents::UiMessageAction message(const PluginContext*,const SharedEvents::UiMessageEvent* event,void*) noexcept {
    using SharedEvents::UiMessageAction;
    // target/command/text occupy the first 48 bytes. Do not require the
    // optional trailing character-creation metadata for a stash button.
    if(!event||event->structSize<offsetof(SharedEvents::UiMessageEvent,text)+sizeof(event->text))return UiMessageAction::Continue;
    const bool panelRoute=(equal(event->target,"PanelManager")||equal(event->target,"PanelManagerMessage"))&&equal(event->command,"OpenPanel");
    if((panelRoute&&equal(event->text,"r3ni-stash-sort/SortPage"))||equal(event->target,"BankPanelMessage")){
        Text seen;seen.add("UI_MESSAGE target=");seen.add(event->target?event->target:"<null>");seen.add(" command=");seen.add(event->command?event->command:"<null>");seen.add(" text=");seen.add(event->text?event->text:"<null>");log(seen.b);
    }
    if(panelRoute&&equal(event->text,"r3ni-stash-sort/SortPage")){
        // OpenPanel is a stock typed UI command. Consume it before native panel
        // handling: this is an action route, and must not open/close any panel.
        sortSelected();return UiMessageAction::Consume;
    }
    if(equal(event->target,"BankPanelMessage")){InterlockedIncrement64(&epoch);}
    return UiMessageAction::Continue;
}
void onSession(const PluginContext*,const Lifecycle::GameplayEvent*,void*) noexcept {
    InterlockedIncrement64(&epoch);InterlockedExchange64(&statusUntil,0);
    // Core discards queued work when the session ends. Never reset a callback
    // already running; it owns the request until it returns.
    InterlockedCompareExchange(&busy,0,2);
}
void draw(const PluginContext*,const Overlay::Frame* f,void*) noexcept {
    if(!f||f->structSize<Overlay::FrameRequiredSize||read64(statusUntil)<=GetTickCount64())return;
    const char* s=statusText(read(status));uint32_t length=0;while(s[length])++length;
    Overlay::TextRequest t{};t.structSize=Overlay::TextRequestSize;t.canvas=f->canvas;t.position={f->screenWidth*0.14f,f->screenHeight*0.11f};
    t.color={1.0f,0.85f,0.35f,1.0f};t.textSize=f->defaultTextSize;t.text=s;t.textLength=length;overlay->drawText(ctx,&t);
}
ConsoleCommandResult command(D2R::Game::Client*,const ConsoleCommandContext*,void*) noexcept {ctx->WriteConsoleMessage("Use the Sort button on the open stash page.");return ConsoleCommandResult::Handled;}
ConsoleCommandResult showStatus(D2R::Game::Client*,const ConsoleCommandContext*,void*) noexcept {ctx->WriteConsoleMessage("Stash Sort 0.1.7-mods | 16x13 | PS/SS | offline/TCPIP host | author: r3ni");ctx->WriteConsoleMessage(statusText(read(status)));return ConsoleCommandResult::Handled;}
void cleanup() noexcept {
    InterlockedExchange(&enabled,0);
    if(ctx){
        if(messageHandle&&events)events->unregisterUiMessageListener(ctx,messageHandle);
        if(triggerPanel&&panels)panels->unregisterPanel(ctx,triggerPanel);
        if(triggerResource&&resources)resources->unregisterResource(ctx,triggerResource);
        if(overlayHandle&&overlay)overlay->unregisterFrameCallback(ctx,overlayHandle);
        for(auto h:lifeHandles)if(h&&lifecycle)lifecycle->unregisterGameplayEventListener(ctx,h);
    }
    triggerPanel=triggerResource=0;messageHandle=overlayHandle=0;lifeHandles[0]=lifeHandles[1]=0;
    ctx=nullptr;RuntimeLog::close();
}
bool load(const PluginContext* context) noexcept {
    RuntimeLog::open();RuntimeLog::write("LOAD: Stash Sort 0.1.7-mods starting; no exeBase early exit.");
    if(!HasContext(context)||!context->GetApi()){RuntimeLog::write("LOAD_FAILED: context/API size mismatch.");return false;}
    ctx=context;
    log(ctx->activeMod?ctx->activeMod:"<activeMod null>");
    Text start;start.add("CONTEXT exeBase=");start.num(ctx->exeBase);start.add(" contextSize=");start.num(ctx->contextSize);log(start.b);
#ifndef STASH_SORT_TEST
    NativeUI::core=reinterpret_cast<uintptr_t>(GetModuleHandleW(L"D2RCore.dll"));
#endif
    if(ctx->loadScope!=LoadScope::Mod||!equal(ctx->activeMod,"VanillaDeluxe")){log("StashSort: requires VanillaDeluxe mod scope.");return false;}
    if(ctx->QueryService(&inventory)!=ServiceQueryResult::Success||!HasInventoryServiceField(inventory,InventoryServiceSize)||!inventory->getLocalPlayer||!inventory->getCursorItem||!inventory->forEachInventoryItem){log("LOAD_FAILED: Inventory service.");return false;}
    if(ctx->QueryService(&items)!=ServiceQueryResult::Success||!HasItemServiceField(items,ItemServiceRequiredSize)||!items->getItemInfo||!items->executeExistingItemTransaction||!HasItemServiceCapability(items,Items::ItemServiceCapability::SharedStashWrite)){log("LOAD_FAILED: Item service / SharedStashWrite.");return false;}
    if(ctx->QueryService(&threads)!=ServiceQueryResult::Success||!HasThreadServiceField(threads,ThreadServiceSize)||!threads->runOnGameThread||!threads->runOnUiThread){log("LOAD_FAILED: Thread service.");return false;}
    if(ctx->QueryService(&events)!=ServiceQueryResult::Success||!HasSharedEventServiceField(events,SharedEventServiceSize)||!events->registerUiMessageListener||!events->unregisterUiMessageListener){log("LOAD_FAILED: SharedEvent service.");return false;}
    if(ctx->QueryService(&lifecycle)!=ServiceQueryResult::Success||!HasLifecycleServiceField(lifecycle,LifecycleServiceSize)||!lifecycle->registerGameplayEventListener||!lifecycle->unregisterGameplayEventListener){log("LOAD_FAILED: Lifecycle service.");return false;}
    // Register the action name as an owned panel route too. Its OpenPanel
    // command is consumed by our listener before presentation. The tiny empty
    // resource keeps the route valid throughout native UI message parsing.
    if(ctx->QueryService(&panels)!=ServiceQueryResult::Success||!HasPanelServiceField(panels,static_cast<uint32_t>(offsetof(PanelService,unregisterPanel)+sizeof(panels->unregisterPanel)))||!panels->registerPanel||!panels->unregisterPanel||
       ctx->QueryService(&resources)!=ServiceQueryResult::Success||!HasResourceServiceField(resources,ResourceServiceRequiredSize)||!resources->registerResource||!resources->unregisterResource){log("LOAD_FAILED: panel action route services.");return false;}
    constexpr char layout[]=R"({"type":"Panel","name":"r3ni-stash-sort/SortPage","fields":{"rect":{"x":0,"y":0,"width":1,"height":1}}})";
    Resources::ResourceRegistration resource{};resource.structSize=Resources::ResourceRegistrationSize;
    resource.path="data/global/ui/layouts/r3ni-stash-sort/SortPage.json";resource.bytes=layout;resource.byteCount=sizeof(layout)-1;
    if(resources->registerResource(ctx,&resource,&triggerResource)!=Resources::Result::Success){log("LOAD_FAILED: SortPage resource.");return false;}
    Panels::PanelRegistration panel{};panel.structSize=Panels::PanelRegistrationSize;panel.localId="SortPage";
    if(panels->registerPanel(ctx,&panel,&triggerPanel)!=Panels::Result::Success){log("LOAD_FAILED: SortPage route.");return false;}
    SharedEvents::UiMessageListener ml{};ml.structSize=SharedEvents::UiMessageListenerSize;ml.priority=100;ml.callback=message;
    auto mr=events->registerUiMessageListener(ctx,&ml,&messageHandle);
    if(mr!=SharedEvents::Result::Success){Text failure;failure.add("LOAD_FAILED: UI listener result=");failure.num(static_cast<uint32_t>(mr));log(failure.b);return false;}
    log("REGISTERED: UI listener; route=PanelManager:OpenPanel:r3ni-stash-sort/SortPage.");
    for(int i=0;i<2;++i){Lifecycle::GameplayEventListener l{};l.structSize=Lifecycle::GameplayEventListenerSize;l.kind=i?Lifecycle::GameplayEventKind::GameJoined:Lifecycle::GameplayEventKind::GameLeft;l.callback=onSession;
        if(lifecycle->registerGameplayEventListener(ctx,&l,&lifeHandles[i])!=Lifecycle::Result::Success){log("LOAD_FAILED: lifecycle listener registration.");return false;}}
    if(ctx->QueryService(&overlay)==ServiceQueryResult::Success&&HasOverlayServiceField(overlay,OverlayServiceSize)&&overlay->registerFrameCallback&&overlay->unregisterFrameCallback&&overlay->drawText){
        Overlay::CallbackRegistration o{};o.structSize=Overlay::CallbackRegistrationSize;o.callback=draw;overlay->registerFrameCallback(ctx,&o,&overlayHandle);
    }
    if(!ctx->RegisterConsoleCommand("stashsort",command,"Show instructions for the stash Sort button."))log("StashSort: optional stashsort console command unavailable.");
    if(!ctx->RegisterConsoleCommand("stashsort_status",showStatus,"Show stash sorter version and state."))log("StashSort: optional status command unavailable.");
    InterlockedExchange(&enabled,1);log("ACTIVE: Stash Sort 0.1.7-mods; single Sort click; 16x13; r3ni.");return true;
}
const PluginInfo info={sizeof(PluginInfo),4,"r3ni-stash-sort","R3ni Stash Sort","0.1.7-mods","r3ni","Single-click packing of the open personal/shared stash page using vacancy-ordered Move transactions and display verification.",PluginFlags::ModScopedOnly|PluginFlags::Shared,{}};
}
#ifndef STASH_SORT_TEST
extern "C" __declspec(dllexport) const D2RL::PluginInfo* D2RLoaderGetPluginInfo() noexcept {return &StashSort::info;}
extern "C" __declspec(dllexport) bool D2RLoaderLoadPlugin(const D2RL::PluginContext* ctx) noexcept {if(StashSort::load(ctx))return true;StashSort::cleanup();return false;}
extern "C" __declspec(dllexport) void D2RLoaderUnloadPlugin() noexcept {StashSort::cleanup();}
extern "C" BOOL WINAPI DllMain(HINSTANCE h,DWORD reason,LPVOID){if(reason==DLL_PROCESS_ATTACH)RuntimeLog::module=h;return TRUE;}
#endif
