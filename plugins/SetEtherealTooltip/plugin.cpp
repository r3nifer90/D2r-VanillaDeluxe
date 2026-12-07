#include <D2RLPlugin/context.h>
#include <D2RLPlugin/item.h>
#include <D2RLPlugin/shared_events.h>
#include <D2RLPlugin/localization.h>
#include <cstring>
namespace {
using namespace D2RL;
constexpr PluginInfo info={PluginInfoSize,4,"r3ni-set-eth-tooltip","Set Ethereal Tooltip","1.0.0","r3ni","Displays the native ethereal note on ethereal set items only.",PluginFlags::ModScopedOnly|PluginFlags::Client,{}};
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
  std::memcpy(label,"Ethereal (Cannot be Repaired)",sizeof("Ethereal (Cannot be Repaired)"));
 label[sizeof(label)-1]=0;
 // D2R UTF-8 color escape: blue, then reset to neutral white.
 constexpr char blue[]="\xc3\xbf""c3";constexpr char reset[]="\xc3\xbf""c0";
 const auto n=std::strlen(label);
 constexpr auto prefix=sizeof(blue)-1,suffix=sizeof(reset)-1;
 if(prefix+n+suffix+1>e->capacity)return;
 std::memcpy(e->text,blue,prefix);std::memcpy(e->text+prefix,label,n);
 std::memcpy(e->text+prefix+n,reset,suffix+1);
 e->length=static_cast<uint32_t>(prefix+n+suffix);
}
}
extern "C" __declspec(dllexport) const D2RL::PluginInfo* D2RLoaderGetPluginInfo() noexcept {return &info;}
extern "C" __declspec(dllexport) bool D2RLoaderLoadPlugin(const D2RL::PluginContext* ctx) noexcept {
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
extern "C" __declspec(dllexport) void D2RLoaderUnloadPlugin() noexcept {
 if(context&&events&&listener&&events->unregisterItemTooltipListener)events->unregisterItemTooltipListener(context,listener);
 listener=0;context=nullptr;items=nullptr;events=nullptr;loc=nullptr;
}
