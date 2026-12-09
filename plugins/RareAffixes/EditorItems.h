// Hero Studio writes an ordinary named item. Its one-shot property request
// occupies an otherwise unused layer of the existing saved metadata stat.
namespace EditorItems {
constexpr unsigned Layer = 15, KeyUnique = 0x4000, KeySet = 0x6000;
using Place = int (*)(void*, void*, void**, void*);
using Index = int (*)(void*);
static Place* dispatch{};
static Place original{};
static Index fileIndex{};
static ApplyFn assign{};
static bool shieldReady{};
static RollRanges::GetList getList{};
static RollRanges::ReadMark readMark{};
static RollRanges::WriteMark writeMark{};
static RollRanges::StatRow statRow{};
static void finish(void* item, void* game) {
    auto u = static_cast<unsigned char*>(item);
    if (!u || *reinterpret_cast<unsigned*>(u) != 4) return;
    auto itemGame = *reinterpret_cast<void**>(u + 0xd8);
    if (itemGame && itemGame != game) return;
    auto data = *reinterpret_cast<unsigned char**>(u + 0x10);
    if (!data) return;
    unsigned quality = *reinterpret_cast<unsigned*>(data);
    if (quality != 7 && quality != 5) return;
    unsigned bank = u[0x1bd];
    if (bank != 2 && bank != 3) return;
    auto list = getList(item, 0x40);
    if (!list) return;
    auto key = readMark(bank, list, RollRanges::Marker, Layer);
    if (!key) return;
    int index = fileIndex(item);
    unsigned tag = quality == 7 ? KeyUnique : KeySet;
    if (index < 0 || index >= 4096 || key != tag + unsigned(index)) return;
    if (!shieldReady && quality == 7 && (index == 282 || index == 337)) return;
    auto schema = statRow(bank, RollRanges::Marker);
    if (!schema || schema[0x14] || schema[0x15] != 16 || schema[0x20] != 4) return;
    writeMark(bank, list, RollRanges::Marker, 0, Layer);
    if (readMark(bank, list, RollRanges::Marker, Layer)) return;
    // In this native dispatcher cases 3/4 retrieve the unique/set record
    // using the file index already present on the decoded item.
    assign(quality == 7 ? 3 : 4, nullptr, item, nullptr, 0, 0);
}
static int place(void* game, void* owner, void** decoded, void* placement) {
    if (game && owner && *static_cast<unsigned*>(owner) == 0 && decoded) finish(*decoded, game);
    return original(game, owner, decoded, placement);
}
static bool start(unsigned char* core, bool shields) {
    if (dispatch) return true;
    if (!core) return false;
    auto entry = GetProcAddress(core, "PlaceDecodedSaveItem");
    const unsigned char expected[] = {0x4c,0x89,0xf1,0x48,0x89,0xda,0x49,0x89,0xf8,0x49,0x89,0xf1,0xff,0x15,0xa3,0xf4,0xec,0xff};
    if (entry != core + 0x82f2f0 || memcmp(core + 0x82f323, expected, sizeof expected)) return false;
    getList = *reinterpret_cast<RollRanges::GetList*>(core + 0x6fed10);
    statRow = *reinterpret_cast<RollRanges::StatRow*>(core + 0x6ff1f0);
    readMark = reinterpret_cast<RollRanges::ReadMark>(GetProcAddress(core, "ReadWideListStat"));
    writeMark = reinterpret_cast<RollRanges::WriteMark>(GetProcAddress(core, "SetWideListStat"));
    if (!getList || !statRow || !readMark || !writeMark) return false;
    const unsigned char applyEntry[] = {0x48,0x89,0x54,0x24,0x10,0x55,0x53,0x56,0x57,0x41,0x54,0x41,0x55};
    if (memcmp(reinterpret_cast<void*>(base + 0x3d3670),applyEntry,sizeof applyEntry)) return false;
    const unsigned char indexEntry[] = {0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9};
    if (memcmp(reinterpret_cast<void*>(base + 0x36ce70),indexEntry,sizeof indexEntry)) return false;
    auto slot = reinterpret_cast<Place*>(core + 0x6fe7d8);
    auto previous = __atomic_load_n(slot, __ATOMIC_ACQUIRE);
    if (!previous) return false;
    DWORD protection, ignored;
    if (!VirtualProtect(slot, sizeof(*slot), PAGE_EXECUTE_READWRITE, &protection)) return false;
    original = previous;
    fileIndex = reinterpret_cast<Index>(base + 0x36ce70);
    assign = reinterpret_cast<ApplyFn>(base + 0x3d3670);
    shieldReady = shields;
    bool ok = __atomic_compare_exchange_n(slot, &previous, &place, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
    VirtualProtect(slot, sizeof(*slot), protection, &ignored);
    if (ok) dispatch = slot;
    return ok;
}
static void stop() {
    if (!dispatch) return;
    DWORD protection, ignored;
    if (VirtualProtect(dispatch,sizeof(*dispatch),PAGE_EXECUTE_READWRITE,&protection)) {
        Place expected = place;
        __atomic_compare_exchange_n(dispatch,&expected,original,false,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE);
        VirtualProtect(dispatch,sizeof(*dispatch),protection,&ignored);
    }
    dispatch=nullptr;
}
}
