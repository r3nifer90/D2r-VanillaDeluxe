#include "equipment_snapshot.h"
#include <D2RLPlugin/item.h>
#include <algorithm>

namespace inspect {
// Run from a UI callback on the client owning the item. Publish only after
// both calls succeed; equipment may have changed since the request arrived.
D2RL::Items::Result readLocalEquippedItem(const D2RL::PluginContext* context,
    const D2RL::ItemService* items, D2RL::ItemHandle handle, EquippedItem& output) {
    using namespace D2RL;
    using Result = Items::Result;
    if (!context || !handle) return Result::InvalidArgument;
    if (!HasItemServiceField(items, ItemServiceTooltipFieldEnd) ||
        !items->getItemInfo || !items->getItemTooltip) return Result::Unsupported;
    Items::ItemInfo info{};
    info.structSize = sizeof(info);
    auto result = items->getItemInfo(context, handle, &info);
    if (result != Result::Success) return result;
    if (info.container != Items::ItemContainer::Equipment || !info.code)
        return Result::NotFound;
    uint32_t size = 0;
    result = items->getItemTooltip(context, handle, nullptr, 0, &size);
    for (unsigned attempt = 0; result == Result::BufferTooSmall && attempt < 3; ++attempt) {
        if (size < 2 || size > 65536) return Result::BufferTooSmall;
        std::vector<char> buffer(size);
        result = items->getItemTooltip(context, handle, buffer.data(), size, &size);
        if (result != Result::Success) continue;
        if (size < 2 || size > buffer.size() || buffer[size-1] != '\0' ||
            std::find(buffer.begin(), buffer.begin()+size-1, '\0') != buffer.begin()+size-1)
            return Result::Unavailable;
        output = {info.code, std::string(buffer.data(), size-1)};
        return Result::Success;
    }
    return result == Result::Success ? Result::Unavailable : result;
}
}
