#pragma once

#include <optional>
#include <span>

struct EvtContext;
class EvtInstruction;

struct MM8TwoMapHuntBranch {
    int nextStep;
    const EvtInstruction *firstClear = nullptr;
};

/**
 * @param context                       Running event and its source.
 * @param event                         Instructions of that event.
 * @param step                          Current monster check step.
 * @return                              Branch for a recognized two-map hunt, including any first-clear quest bit write.
 */
std::optional<MM8TwoMapHuntBranch> mm8TwoMapHuntBranch(const EvtContext &context, std::span<const EvtInstruction> event, int step);
