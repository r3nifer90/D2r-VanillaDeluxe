// The property ID in a range descriptor is a compiled index. Multiple property
// IDs can produce the same stat, and one property can produce several stats.
enum class Kind { Scalar, Damage, Element, Parameter, Tab, Class, Skill, Trigger, Charges };
struct PropertyRule {
    int code;
    Kind kind;
    unsigned char shift, classId, size;
    unsigned short stats[5];
};
#include "RangeRules.h"

const PropertyRule* ruleFor(int code) {
    size_t lo = 0, hi = sizeof Rules / sizeof *Rules;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (Rules[mid].code < code) lo = mid + 1;
        else hi = mid;
    }
    return lo < sizeof Rules / sizeof *Rules && Rules[lo].code == code ? &Rules[lo] : nullptr;
}
int member(const PropertyRule& rule, unsigned stat) {
    for (unsigned j = 0; j < rule.size; ++j)
        if (rule.stats[j] == stat) return int(j);
    return -1;
}
struct Interval { int64_t lo = 0, hi = 0; };
bool contribution(const PropertyRule& rule, const Property& prop, const SavedStat& entry, Interval& sum) {
    int index = member(rule, unsigned(entry.key >> 32));
    if (index < 0 || rule.kind == Kind::Trigger || rule.kind == Kind::Charges) return false;
    unsigned layer = unsigned(entry.key), expected = 0;
    if (rule.kind == Kind::Class) expected = rule.classId;
    if (rule.kind == Kind::Skill) expected = unsigned(prop.param);
    if (rule.kind == Kind::Tab) expected = unsigned(prop.param)/3*8 + unsigned(prop.param)%3;
    if (expected != layer) return false;
    int a = prop.low, b = prop.high;
    if (rule.kind == Kind::Parameter && prop.param) a = b = prop.param;
    if (rule.kind == Kind::Element) a = b = index == 0 ? prop.low : index == 1 ? prop.high : prop.param;
    int64_t scale = int64_t(1) << rule.shift;
    sum.lo += int64_t(a < b ? a : b) * scale;
    sum.hi += int64_t(a < b ? b : a) * scale;
    return true;
}
constexpr size_t Capacity = 47;
struct Descriptors {
    Property rows[Capacity];
    const PropertyRule* rules[Capacity];
    size_t size = 0;
    void append(Property prop) {
        if (size == Capacity) return;
        rows[size] = prop;
        rules[size++] = ruleFor(prop.code);
    }
    uint64_t bounds(const SavedStat& entry, Interval& sum) const {
        uint64_t matched = 0;
        for (size_t j = 0; j < size; ++j)
            if (rules[j] && contribution(*rules[j], rows[j], entry, sum)) matched |= uint64_t(1) << j;
        return matched;
    }
    void discardInconsistent(const SavedStat* entries, size_t length) {
        // If a compound property is rejected, reconcile every contribution
        // sharing that property. Keep independent and overlapping valid rolls.
        uint64_t rejected = 0, previous;
        do {
            previous = rejected;
            for (size_t i = 0; i < length; ++i) {
                Interval span;
                uint64_t matches = bounds(entries[i], span);
                if ((matches & rejected) || entries[i].value < span.lo || entries[i].value > span.hi)
                    rejected |= matches;
            }
        } while (previous != rejected);
        size_t kept = 0;
        for (size_t j = 0; j < size; ++j) {
            if ((rejected & (uint64_t(1) << j)) || rows[j].code < 0) continue;
            rules[kept] = rules[j];
            rows[kept++] = rows[j];
        }
        size = kept;
    }
};
const PropertyRule* fallbackRule(unsigned stat, unsigned layer) {
    const PropertyRule* best = nullptr;
    for (const auto& rule : Rules) {
        if (member(rule, stat) < 0) continue;
        if (rule.kind == Kind::Class && rule.classId != layer) continue;
        if (rule.kind == Kind::Tab && layer%8 > 2) continue;
        if (layer && rule.kind != Kind::Skill && rule.kind != Kind::Class && rule.kind != Kind::Tab &&
            rule.kind != Kind::Trigger && rule.kind != Kind::Charges) continue;
        if (!best || rule.size < best->size) best = &rule;
    }
    return best;
}
int savedAmount(const SavedStat* entries, size_t length, unsigned stat) {
    uint64_t key = uint64_t(stat) << 32;
    for (size_t i = 0; i < length; ++i) if (entries[i].key == key) return entries[i].value;
    return 0;
}
// Prefer the native combined damage line if the entire elemental group is
// unrepresented. If one component has a known range, preserve it separately.
const PropertyRule* elementalFallback(unsigned stat, const Descriptors& props, const SavedStat* entries, size_t length) {
    for (const auto& rule : Rules) {
        if (rule.kind != Kind::Element || rule.stats[0] != stat) continue;
        for (size_t j = 0; j < rule.size; ++j) {
            SavedStat part{uint64_t(rule.stats[j]) << 32, 0, 0};
            Interval range;
            if (!savedAmount(entries, length, rule.stats[j]) || props.bounds(part, range)) return nullptr;
        }
        return &rule;
    }
    return nullptr;
}
Property fixed(const PropertyRule& rule, const SavedStat& entry, const SavedStat* entries, size_t length) {
    const unsigned layer = unsigned(entry.key);
    int value = entry.value / (1 << rule.shift);
    Property prop{rule.code, 0, value, value};
    switch (rule.kind) {
    case Kind::Parameter: prop = {rule.code, value, 0, 0}; break;
    case Kind::Skill: prop.param = int(layer); break;
    case Kind::Tab: prop.param = int(layer/8*3 + layer%8); break;
    case Kind::Element:
        prop.low = savedAmount(entries, length, rule.stats[0]);
        prop.high = savedAmount(entries, length, rule.stats[1]);
        if (rule.size == 3) prop.param = savedAmount(entries, length, rule.stats[2]);
        break;
    default: break;
    }
    return prop;
}
