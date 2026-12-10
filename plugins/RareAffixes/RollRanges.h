// Included in namespace Rare, after resolving the generation function types.
namespace RollRanges {
constexpr unsigned Marker = 255;
constexpr unsigned SlotCount = 10;
constexpr unsigned MaxAffixId = 0xffff;
using GetList = void* (*)(void*, unsigned);
using ReadMark = unsigned (*)(unsigned, void*, unsigned, unsigned);
using WriteMark = int (*)(unsigned, void*, unsigned, unsigned, unsigned);
using StatRow = const unsigned char* (*)(unsigned, unsigned);
using Preview = void* (*)(void*, unsigned char*, void*, bool);
GetList getList{};
ReadMark readMark{};
WriteMark writeMark{};
StatRow statRow{};
using BankTables = const unsigned char* (*)(unsigned);
BankTables bankTables{};
using UnitBank = unsigned char (*)(void*);
UnitBank unitBank{};
using PreviewApply = void (*)(int,void*,void*,const void*,int,int);
PreviewApply previewApply{};
Preview nativePreview{};
unsigned char* module{};
bool hooked{};
volatile LONG reportedSchema{};

bool validSchema(unsigned bank) {
    auto* def = statRow(bank, Marker);
    // Compiled ItemStatCost fields read by D2RCore's item save writer.
    return def && def[0x14] == 0 && def[0x15] == 16 && def[0x20] == 4;
}
void remember(void* item, unsigned bank, unsigned slot, unsigned id) {
    if (!hooked || slot >= SlotCount || !id || id > MaxAffixId) return;
    if (!validSchema(bank)) {
        if (context && !InterlockedCompareExchange(&reportedSchema, 1, 0))
            context->LogWarn("Rare Affixes: missing compiled affix marker. Run d2rl compile VanillaDeluxe and restart.");
        return;
    }
    if (void* list = getList(item, 0x40))
        writeMark(bank, list, Marker, id, slot + 1);
}
// Older rares can have permanent stats without a saved extra affix ID.
struct SavedStat { uint64_t key; int value; int reserved; };
struct Property { int code, param, low, high; };
#include "PreviewProperties.h"

// The layer packs the skill ID and level. The native preview may reroll
// a level, and two levels of the same skill can coexist on the real item.
void restoreProcGroup(unsigned bank, void* target, const SavedStat* entries, size_t length,
                      Descriptors& props, const PropertyRule& rule, bool maximum) {
    unsigned stat = unsigned(entries[0].key >> 32);
    unsigned skill = unsigned(entries[0].key) >> 6;
    uint64_t levels = 0;
    for (size_t i = 0; i < length; ++i)
        if (entries[i].value) levels |= uint64_t(1) << (entries[i].key & 63);
    for (unsigned level = 0; level < 64; ++level) {
        unsigned layer = (skill << 6) | level;
        if (!(levels & (uint64_t(1) << level)) && readMark(bank, target, stat, layer))
            writeMark(bank, target, stat, 0, layer);
    }
    if (!maximum) {
        size_t kept = 0;
        for (size_t j = 0; j < props.size; ++j) {
            if (props.rows[j].code == rule.code && props.rows[j].param == int(skill)) continue;
            props.rules[kept] = props.rules[j];
            props.rows[kept++] = props.rows[j];
        }
        props.size = kept;
    }
    for (size_t i = 0; i < length; ++i) {
        unsigned layer = unsigned(entries[i].key);
        unsigned value = unsigned(entries[i].value);
        if (!value) continue;
        if (readMark(bank, target, stat, layer) != value)
            writeMark(bank, target, stat, value, layer);
        // Charges pack current and maximum uses in the saved amount.
        int amount = rule.kind == Kind::Charges ? int(value >> 8) : int(value);
        if (!maximum) props.append({rule.code, int(skill), amount, int(layer & 63)});
    }
}
void restoreSaved(unsigned bank, void* list, void* temp, unsigned char* context, bool maximum) {
    const SavedStat* entries;
    size_t length, count;
    memcpy(&entries, static_cast<unsigned char*>(list) + 0x30, sizeof entries);
    memcpy(&length, static_cast<unsigned char*>(list) + 0x38, sizeof length);
    memcpy(&count, context + 0x2f0, sizeof count);
    if (!entries || !length || length > 4096 || count > Capacity) return;
    void* target = getList(temp, 0x40);
    if (!target || target == list) return;
    Descriptors props;
    for (size_t j = 0; j < count; ++j) {
        Property row;
        memcpy(&row, context + j*sizeof row, sizeof row);
        props.append(row);
    }
    if (!maximum) props.discardInconsistent(entries, length);
    for (size_t i = 0; i < length; ++i) {
        const auto& entry = entries[i];
        unsigned stat = unsigned(entry.key >> 32), layer = unsigned(entry.key);
        if (stat == Marker || !entry.value) continue;
        const PropertyRule* rule = fallbackRule(stat, layer);
        if (rule && (rule->kind == Kind::Trigger || rule->kind == Kind::Charges)) {
            size_t end = i + 1;
            while (end < length && (entries[end].key >> 6) == (entry.key >> 6)) ++end;
            restoreProcGroup(bank, target, entries + i, end - i, props, *rule, maximum);
            i = end - 1;
            continue;
        }
        Interval range;
        bool known = props.bounds(entry, range) != 0;
        int current = int(readMark(bank, target, stat, layer));
        if (stat == 59 && !savedAmount(entries, length, 326) && readMark(bank, target, 326, 0))
            writeMark(bank, target, 326, 0, 0);
        if (!known && rule && !maximum) {
            if (stat >= 48 && stat <= 59 && !layer)
                if (auto* combined = elementalFallback(stat, props, entries, length)) rule = combined;
            // The core provides 1–3 as a separate base staffmod range.
            if (!(stat == 107 && current && entry.value <= 3))
                props.append(fixed(*rule, entry, entries, length));
        }
        int endpoint = entry.value;
        if (known && range.lo <= entry.value && entry.value <= range.hi)
            endpoint = int(maximum ? range.hi : range.lo);
        if (current != endpoint) writeMark(bank, target, stat, unsigned(endpoint), layer);
    }
    if (!maximum) {
        memcpy(context, props.rows, props.size*sizeof(Property));
        memcpy(context + 0x2f0, &props.size, sizeof props.size);
    }
}
void* preview(void* source, unsigned char* context, void* owner, bool maximum) {
    void* temp = nativePreview(source, context, owner, maximum);
    if (!temp || temp == source || !source || !context) return temp;
    unsigned quality = 0;
    memcpy(&quality, context + 0x2f8, sizeof quality);
    if (quality != 4) return temp; // D2RCore's native rare preview category
    unsigned bank = unitBank(source);
    if (bank > 3) return temp;
    void* list = getList(source, 0x40);
    if (!list) return temp;
    if (!validSchema(bank) || !readMark(bank, list, Marker, 1)) {
        restoreSaved(bank, list, temp, context, maximum);
        return temp;
    }
    const auto* tables = bankTables(bank);
    if (!tables) return temp;
    size_t affixCount;
    memcpy(&affixCount, tables + 0x15f0, sizeof affixCount);
    const unsigned char* affixRows;
    memcpy(&affixRows, tables + 0x15e8, sizeof affixRows);
    if (!affixRows) return temp;
    for (unsigned slot = 1; slot <= SlotCount; ++slot) {
        unsigned id = readMark(bank, list, Marker, slot);
        if (!id || id > MaxAffixId || id > affixCount) break;
        const unsigned char* affix = affixRows + (id - 1) * 0x8c;
        alignas(16) unsigned char copy[0x8c];
        memcpy(copy, affix, sizeof copy);
        // Same three property records and fixed endpoints as D2RCore's
        // native rare preview. A repeated ID contributes on both iterations.
        for (unsigned pos = 0x2c; pos <= 0x4c; pos += 0x10) {
            unsigned value;
            memcpy(&value, affix + pos + (maximum ? 4 : 0), 4);
            memcpy(copy + pos, &value, 4);
            memcpy(copy + pos + 4, &value, 4);
        }
        previewApply(0, nullptr, temp, copy, 0, 0);
        if (!maximum) {
            size_t count;
            memcpy(&count, context + 0x2f0, sizeof count);
            if (count <= 44) {
                memcpy(context + count * 16, affix + 0x24, 48);
                count += 3;
                memcpy(context + 0x2f0, &count, sizeof count);
            }
        }
    }
    restoreSaved(bank, list, temp, context, maximum);
    return temp;
}
// Redirect only the two calls which build the lower and upper tooltip bounds.
constexpr uintptr_t Calls[] = {0x819860, 0x8198d1};
constexpr uintptr_t Relay = 0x377cb4, Builder = 0x378e30;
void callBytes(unsigned char* code, uintptr_t from, uintptr_t to) {
    int32_t distance = static_cast<int32_t>(to - (from + 5));
    code[0] = 0xe8; memcpy(code + 1, &distance, 4);
}
void relayBytes(unsigned char* code) {
    code[0] = 0x48; code[1] = 0xb8;
    Preview fn = preview; memcpy(code + 2, &fn, 8);
    code[10] = 0xff; code[11] = 0xe0;
}
bool change(bool enable) {
    unsigned char empty[12], jump[12], before[2][5], after[2][5];
    memset(empty, 0xcc, sizeof empty);
    relayBytes(jump);
    if (memcmp(module + Relay, enable ? empty : jump, 12)) return false;
    for (unsigned i = 0; i < 2; ++i) {
        callBytes(before[i], Calls[i], enable ? Builder : Relay);
        callBytes(after[i], Calls[i], enable ? Relay : Builder);
        if (memcmp(module + Calls[i], before[i], 5)) return false;
    }
    DWORD oldRelay, oldCalls, ignored;
    if (!VirtualProtect(module + Relay, 12, PAGE_EXECUTE_READWRITE, &oldRelay)) return false;
    // The two call sites are on the same page. Acquire both pages before writing.
    size_t length = Calls[1] - Calls[0] + 5;
    if (!VirtualProtect(module + Calls[0], length, PAGE_EXECUTE_READWRITE, &oldCalls)) {
        VirtualProtect(module + Relay, 12, oldRelay, &ignored); return false;
    }
    if (enable) memcpy(module + Relay, jump, 12);
    for (unsigned i = 0; i < 2; ++i) memcpy(module + Calls[i], after[i], 5);
    if (!enable) memcpy(module + Relay, empty, 12);
    FlushInstructionCache(GetCurrentProcess(), module + Relay, 12);
    FlushInstructionCache(GetCurrentProcess(), module + Calls[0], length);
    VirtualProtect(module + Calls[0], length, oldCalls, &ignored);
    VirtualProtect(module + Relay, 12, oldRelay, &ignored);
    return true;
}
bool start(HMODULE core) {
    if (hooked) return true;
    module = reinterpret_cast<unsigned char*>(core);
    if (!module || (uintptr_t)GetProcAddress(core,"BuildItemTooltipWithStatRanges") != (uintptr_t)module + 0x819530) return false;
    nativePreview = reinterpret_cast<Preview>(module + Builder);
    // Validate the actual services used by this build, not unrelated tables.
    readMark = reinterpret_cast<ReadMark>(GetProcAddress(core, "ReadWideListStat"));
    writeMark = reinterpret_cast<WriteMark>(GetProcAddress(core, "SetWideListStat"));
    if (!readMark || !writeMark) return false;
    getList = *reinterpret_cast<GetList*>(module + 0x6fed10);
    statRow = *reinterpret_cast<StatRow*>(module + 0x6ff1f0);
    bankTables = *reinterpret_cast<BankTables*>(module + 0x701e70);
    unitBank = *reinterpret_cast<UnitBank*>(module + 0x700700);
    previewApply = *reinterpret_cast<PreviewApply*>(module + 0x6ff7c0);
    if (!getList || !statRow || !bankTables || !unitBank || !previewApply) return false;
    hooked = change(true);
    return hooked;
}
void stop() {
    if (hooked && change(false)) hooked = false;
}
}
