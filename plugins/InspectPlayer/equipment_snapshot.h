#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace inspect {

// Wire format: version, request ID, unit type, unit ID, record count,
// then (active equipment slot, item code, tooltip byte length, UTF-8 bytes).
// Each numeric field is little endian. Slots use the game's 1-based body IDs.
// The producer maps the active weapon set to slots 4 and 5 before encoding.
enum class UnitType : uint8_t { Player, Monster };
struct Target {
    uint32_t request;
    UnitType type;
    uint32_t unit;
};
struct EquippedItem {
    uint32_t code{};
    std::string tooltip;
};
using Equipment = std::array<EquippedItem, 10>;
using Bytes = std::vector<uint8_t>;

inline void put32(Bytes& dst, uint32_t n) {
    for (unsigned shift = 0; shift < 32; shift += 8)
        dst.push_back(static_cast<uint8_t>(n >> shift));
}

inline bool encode(Target target, const Equipment& items, Bytes& out) {
    if (!target.request || target.type > UnitType::Monster) return false;
    Bytes data{1};
    put32(data, target.request);
    data.push_back(static_cast<uint8_t>(target.type));
    put32(data, target.unit);
    const auto countIndex = data.size();
    data.push_back(0);
    for (size_t i = 0; i < items.size(); ++i) {
        const auto& item = items[i];
        if (!item.code && item.tooltip.empty()) continue;
        if (!item.code || item.tooltip.empty() || item.tooltip.size() > 65535 ||
            item.tooltip.find('\0') != std::string::npos) return false;
        ++data[countIndex];
        data.push_back(static_cast<uint8_t>(i + 1));
        put32(data, item.code);
        put32(data, static_cast<uint32_t>(item.tooltip.size()));
        data.insert(data.end(), item.tooltip.begin(), item.tooltip.end());
    }
    out.swap(data);
    return true;
}

inline bool decode(const Bytes& data, Target expected, Equipment& out) {
    if (data.size() < 11 || data[0] != 1 || !expected.request ||
        expected.type > UnitType::Monster) return false;
    size_t pos = 1;
    auto read32 = [&]() {
        uint32_t n = 0;
        for (unsigned shift = 0; shift < 32; shift += 8)
            n |= uint32_t(data[pos++]) << shift;
        return n;
    };
    if (read32() != expected.request ||
        data[pos++] != static_cast<uint8_t>(expected.type) ||
        read32() != expected.unit) return false;
    Equipment items{};
    const unsigned count = data[pos++];
    if (count > items.size()) return false;
    for (unsigned i = 0; i < count; ++i) {
        if (data.size() - pos < 9) return false;
        const unsigned slot = data[pos++];
        if (!slot || slot > items.size() || items[slot-1].code) return false;
        auto& item = items[slot-1];
        item.code = read32();
        const uint32_t length = read32();
        if (!item.code || !length || length > 65535 || length > data.size()-pos)
            return false;
        item.tooltip.assign(reinterpret_cast<const char*>(data.data()+pos), length);
        if (item.tooltip.find('\0') != std::string::npos) return false;
        pos += length;
    }
    if (pos != data.size()) return false;
    out.swap(items);
    return true;
}

} // namespace inspect
