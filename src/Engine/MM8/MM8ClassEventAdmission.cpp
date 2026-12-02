#include "MM8ClassEventAdmission.h"

#include <algorithm>

#include "Engine/Evt/EvtInstruction.h"
#include "Engine/MM8/MM8Roster.h"

namespace mm8 {

bool writesNativeClass(std::span<const EvtInstruction> function) {
    return std::ranges::any_of(function, [](const EvtInstruction &instruction) {
        return (instruction.opcode == EVENT_Set || instruction.opcode == EVENT_Add || instruction.opcode == EVENT_Subtract) &&
            instruction.data.variable_descr.type == VAR_Class;
    });
}

bool admitsNativeClassEvent(std::span<const EvtInstruction> function, std::span<const uint8_t> registeredForms,
                           std::span<const size_t> occupied, bool fixEmptyTargets) {
    if (!writesNativeClass(function))
        return true;
    const bool hasRegistered = std::ranges::any_of(registeredForms, [](uint8_t value) { return value != 0; });
    if (!hasRegistered)
        return true;
    for (size_t roster : occupied)
        if (roster >= registeredForms.size() || registeredForms[roster])
            return false;
    if (!fixEmptyTargets && !registeredForms.empty() && registeredForms[0])
        return false;
    for (const auto &instruction : function) {
        if (instruction.opcode != EVENT_Add || instruction.data.variable_descr.type != VAR_MM8_Players)
            continue;
        const int roster = instruction.data.variable_descr.value;
        if (roster < 0 || roster >= kRosterSize || static_cast<size_t>(roster) >= registeredForms.size() || registeredForms[roster])
            return false;
    }
    return true;
}

} // namespace mm8
