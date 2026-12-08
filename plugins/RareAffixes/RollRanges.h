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
void* preview(void* source, unsigned char* context, void* owner, bool maximum) {
    void* temp = nativePreview(source, context, owner, maximum);
    if (!temp || temp == source || !source || !context) return temp;
    unsigned quality = 0;
    memcpy(&quality, context + 0x2f8, sizeof quality);
    if (quality != 4) return temp; // D2RCore's native rare preview category
    unsigned bank = static_cast<unsigned char*>(source)[0x1bd];
    if (bank < 2 || bank > 3 || !validSchema(bank)) return temp;
    void* list = getList(source, 0x40);
    if (!list) return temp;
    const auto* tables = bankTables(bank);
    if (!tables) return temp;
    size_t affixCount;
    memcpy(&affixCount, tables + 0x15f0, sizeof affixCount);
    for (unsigned slot = 1; slot <= SlotCount; ++slot) {
        unsigned id = readMark(bank, list, Marker, slot);
        if (!id || id > MaxAffixId || id > affixCount) break;
        const unsigned char* affix = row(bank, id);
        if (!affix) break;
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
        apply(0, nullptr, temp, copy, 0, 0);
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
    if (!getList || !statRow || !bankTables) return false;
    hooked = change(true);
    return hooked;
}
void stop() {
    if (hooked && change(false)) hooked = false;
}
}
