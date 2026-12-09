// Included in Rare after the loader context and executable base are available.
namespace UniqueShields {
struct Property { int code, parameter, minimum, maximum; };
using Apply = int (__fastcall *)(unsigned char, int, void*, void*, const Property*,
                                 int, short, short, int, int, int, void*);
using Roll = int (__fastcall *)(void*, int, int);
static Apply nativeApply{};
static Roll roll{};
constexpr short Necromancer = 31066, Paladin = 31096;
constexpr uintptr_t ApplyRva = 0x3cca50, RollRva = 0x3d5860;
constexpr unsigned char Entry[] = {0x48,0x8b,0xc4,0x48,0x89,0x58,0x08,
                                   0x48,0x89,0x68,0x10,0x48,0x89,0x70,0x18};

static int __fastcall apply(unsigned char bank, int mode, void* owner, void* item,
                            const Property* property, int set, short stat, short marker,
                            int previous, int state, int flags, void* extra) {
    if (!property || !item || stat != 107 || (marker != Necromancer && marker != Paladin))
        return nativeApply(bank, mode, owner, item, property, set, stat, marker,
                           previous, state, flags, extra);

    const int first = marker == Paladin ? 96 : 66;
    // Endpoint previews receive collapsed descriptors. Only the complete
    // generation descriptor requests a new class skill.
    if (property->minimum != first || property->maximum != first + 29) return 0;
    const int extraSkill = marker == Paladin ? 189 : 585;
    const int index = roll(item, 0, 30);
    const int skill = index == 30 ? extraSkill : first + index;
    Property selected{property->code, roll(item, 1, 3), skill, skill};
    return nativeApply(bank, mode, owner, item, &selected, set, stat, marker,
                       previous, state, flags, extra);
}

static bool start(const PluginContext* ctx) {
    if (nativeApply) return true;
    roll = reinterpret_cast<Roll>(base + RollRva);
    return ctx->InstallInlineHook(ApplyRva, Entry, sizeof Entry, apply, &nativeApply);
}
}
