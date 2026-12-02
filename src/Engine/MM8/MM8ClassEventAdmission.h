#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

class EvtInstruction;

namespace mm8 {

/** True for a native Class Set/Add/Subtract anywhere in the selected function, including later/unreached steps. */
bool writesNativeClass(std::span<const EvtInstruction> function);

/**
 * Conservative invocation admission only, not a VM or a promotion adapter. registeredForms is indexed by the
 * complete retained roster. Potential recipients are all occupied members, legacy storage0 when enabled, and
 * every native Add Players operand in this function. No branch/selector simulation, random draw or mutation.
 * Compare-only functions and native-only potential recipients remain unchanged. Unreached branches may refuse.
 * A malformed roster operand cannot narrow the possible recipient domain when registered bodies exist.
 */
bool admitsNativeClassEvent(std::span<const EvtInstruction> function, std::span<const uint8_t> registeredForms,
                           std::span<const size_t> occupied, bool fixEmptyTargets);

} // namespace mm8
