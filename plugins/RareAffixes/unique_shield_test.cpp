#include <cassert>
#include <cstdint>
#include <cstdio>
#include <initializer_list>
#define __fastcall
static uintptr_t base;
struct PluginContext {
    template<class F>
    bool InstallInlineHook(uintptr_t, const void*, unsigned, F, F*) const { return false; }
};
#include "UniqueShieldPointmods.h"

using namespace UniqueShields;
static int item, owner, extra;
static int calls, writes, indexRoll, rankRoll, expectedStat, expectedMarker;
static Property result;
static int sample(void* target, int low, int high) {
    assert(target == &item);
    if (++calls == 1) {
        assert(low == 0 && high == 30);
        return indexRoll;
    }
    assert(calls == 2 && low == 1 && high == 3);
    return rankRoll;
}
static int capture(unsigned char bank, int mode, void* src, void* target, const Property* p,
                   int set, short stat, short marker, int previous, int state, int flags, void* end) {
    assert(bank == 3 && mode == 2 && src == &owner && target == &item);
    assert(stat == expectedStat && marker == expectedMarker && set == 1 && previous == 6);
    assert(state == 7 && flags == 8 && end == &extra);
    result = *p;
    ++writes;
    return 17;
}
static int applyTest(const Property& property, short marker, short stat = 107) {
    calls = writes = 0;
    expectedStat = stat;
    expectedMarker = marker;
    return apply(3, 2, &owner, &item, &property, 1, stat, marker, 6, 7, 8, &extra);
}
int main() {
    nativeApply = capture;
    roll = sample;
    for (short marker : {Necromancer, Paladin}) {
        int first = marker == Paladin ? 96 : 66;
        Property p{625, 1, first, first + 29};
        for (indexRoll = 0; indexRoll <= 30; ++indexRoll) {
            for (rankRoll = 1; rankRoll <= 3; ++rankRoll) {
                int skill = indexRoll < 30 ? first + indexRoll : (marker == Paladin ? 189 : 585);
                assert(applyTest(p, marker) == 17 && writes == 1 && calls == 2);
                assert(result.parameter == rankRoll && result.minimum == skill && result.maximum == skill);
                assert(result.code == p.code && p.parameter == 1 && p.minimum == first && p.maximum == first + 29);
            }
        }
        for (int endpoint : {p.minimum, p.maximum}) {
            Property preview{p.code, p.parameter, endpoint, endpoint};
            assert(applyTest(preview, marker) == 0 && calls == 0 && writes == 0);
        }
        assert(applyTest(p, marker, 83) == 17 && calls == 0 && writes == 1);
    }
    // Ordinary function-12 properties, including items carrying two such rolls.
    for (int first : {66, 96}) {
        Property p{124, 2, first, first + 29};
        assert(applyTest(p, 0) == 17 && calls == 0 && writes == 1);
        assert(result.parameter == 2 && result.minimum == first && result.maximum == first + 29);
    }
    puts("186 shield outcomes, collapsed endpoints and unmarked property forwarding passed.");
}
