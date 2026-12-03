#include "MM8TransitionRules.h"

#include <cstdint>
#include <string>

#include "Engine/MM8/MM8Executable.h"

#include "Utility/Exception.h"
#include "Utility/String/Ascii.h"

namespace mm8 {

TransitionRules decodeTransitionRules(const Executable &exe) {
    TransitionRules rules;
    // MM8-Rel.exe 0x4425C4..0x4425F4 scans 14 pointers, including its unused placeholder.
    for (int i = 0; i < kSpecialTransitionCount; ++i) {
        const auto name = exe.string(exe.u32(0x4F90DC + 4 * i));
        if (!name || name->empty())
            throw Exception("'{}' has no special transition name at row {}", exe.displayPath(), i);
        rules.specialMaps[i] = *name;
    }
    // Native constructor 0x442611 compares the house animation before deciding whether to open a movie.
    if (exe.u8(0x442611) != 0x66 || exe.u8(0x442612) != 0x81 || exe.u8(0x442613) != 0x38)
        throw Exception("'{}' has no transition still-image dispatch at 0x442611", exe.displayPath());
    rules.stillAnimation = exe.i16(0x442614);
    if (rules.stillAnimation < 1)
        throw Exception("'{}' has an invalid transition animation marker", exe.displayPath());
    return rules;
}

const TransitionRules &transitionRules() {
    static const TransitionRules rules = decodeTransitionRules(executable());
    return rules;
}

int specialTransitionString(const TransitionRules &rules, std::string_view map) {
    for (int i = 0; i < kSpecialTransitionCount; ++i)
        if (ascii::noCaseEquals(rules.specialMaps[i], map))
            return i + 1;
    return 0;
}

} // namespace mm8
