#include "MM8PromotionBindings.h"

#include <algorithm>
#include <array>
#include <utility>

#include "Engine/Evt/EvtInstruction.h"
#include "Engine/Evt/EvtProgram.h"

#include "Utility/Exception.h"

namespace mm8 {
namespace {

constexpr int initialEvent = 58;
constexpr int followupEvent = 735;
constexpr std::array<EvtTargetCharacter, 5> fixedTargets = {
    CHOOSE_PLAYER1, CHOOSE_PLAYER2, CHOOSE_PLAYER3, CHOOSE_PLAYER4, CHOOSE_PLAYER5};

void requireBinding(bool valid, const char *field) {
    if (!valid)
        throw Exception("MM8 scoped promotion binding has an invalid {}", field);
}

// Only decoded semantic operands are copied, never a union's padding, native bytecode or resource text.
struct InstructionSignature {
    EvtOpcode opcode;
    int step;
    int target = 0;
    std::array<int, 3> operands = {};
    bool operator==(const InstructionSignature &) const = default;
};

using RouteSignature = std::vector<InstructionSignature>;
using ProgramSignature = std::array<RouteSignature, 2>;

RouteSignature copySignature(const EvtProgram &program, int eventId, size_t count) {
    const auto &instructions = program.function(eventId);
    requireBinding(instructions.size() == count, "route instruction count");
    RouteSignature result;
    result.reserve(count);
    for (size_t index = 0; index < count; ++index) {
        const auto &ir = instructions[index];
        requireBinding(ir.gameTitle == GameTitle::MM8 && ir.step == static_cast<int>(index) && ir.str.empty(),
                       "route title, unique ordered steps or unsupported string operand");
        InstructionSignature copied{ir.opcode, ir.step};
        switch (ir.opcode) {
        case EVENT_Compare:
        case EVENT_OnCanShowDialogItemCmp:
            copied.target = ir.target_step;
            [[fallthrough]];
        case EVENT_Set:
        case EVENT_Add:
        case EVENT_Subtract:
            copied.operands = {std::to_underlying(ir.data.variable_descr.type), ir.data.variable_descr.value, 0};
            break;
        case EVENT_ForPartyMember:
            copied.operands[0] = std::to_underlying(ir.who);
            break;
        case EVENT_Jmp:
            copied.target = ir.target_step;
            break;
        case EVENT_ShowMessage:
            copied.operands[0] = ir.data.text_id;
            break;
        case EVENT_SetNPCTopic:
            copied.operands = {ir.data.npc_topic_descr.npc_id, ir.data.npc_topic_descr.index, ir.data.npc_topic_descr.event_id};
            break;
        case EVENT_SetCanShowDialogItem:
            copied.operands[0] = ir.data.can_show_npc_dialogue;
            break;
        case EVENT_EndCanShowDialogItem:
        case EVENT_Exit:
            break;
        default:
            throw Exception("MM8 scoped promotion binding has an unsupported route instruction");
        }
        result.push_back(copied);
    }
    return result;
}

void opcode(const RouteSignature &route, int step, EvtOpcode expected) {
    requireBinding(route.at(step).opcode == expected, "route opcode");
}

void variable(const RouteSignature &route, int step, EvtOpcode expected, EvtVariable type, int value, int target = 0) {
    opcode(route, step, expected);
    requireBinding(route[step].operands == std::array<int, 3>{std::to_underlying(type), value, 0} &&
                   route[step].target == target, "route variable or branch operand");
}

void selector(const RouteSignature &route, int step, EvtTargetCharacter target) {
    opcode(route, step, EVENT_ForPartyMember);
    requireBinding(route[step].operands[0] == std::to_underlying(target), "route recipient selector");
}

void jump(const RouteSignature &route, int step, int target) {
    opcode(route, step, EVENT_Jmp);
    requireBinding(route[step].target == target, "route jump");
}

void message(const RouteSignature &route, int step) {
    opcode(route, step, EVENT_ShowMessage);
    // Resource ownership/range is the selected bundle's responsibility. The exact ID is frozen in the signature.
    requireBinding(route[step].operands[0] > 0, "route response reference");
}

ProgramSignature copyCheckedProgram(const EvtProgram &program) {
    ProgramSignature result = {copySignature(program, initialEvent, 62), copySignature(program, followupEvent, 31)};
    const auto &initial = result[0];
    variable(initial, 0, EVENT_OnCanShowDialogItemCmp, VAR_QBits_QuestsDone, 73, 3);
    for (int step : {1, 3}) {
        opcode(initial, step, EVENT_SetCanShowDialogItem);
        requireBinding(initial[step].operands[0] == (step == 3), "initial visibility policy");
        opcode(initial, step + 1, EVENT_EndCanShowDialogItem);
    }
    selector(initial, 5, CHOOSE_PARTY);
    variable(initial, 6, EVENT_Compare, VAR_PlayerItemInHands, 539, 9);
    message(initial, 7);
    opcode(initial, 8, EVENT_Exit);
    variable(initial, 9, EVENT_Compare, VAR_QBits_QuestsDone, 22, 12);
    message(initial, 10);
    jump(initial, 11, 13);
    message(initial, 12);
    for (int slot = 0; slot < 5; ++slot) {
        const int start = 13 + 9 * slot;
        selector(initial, start, fixedTargets[slot]);
        variable(initial, start + 1, EVENT_Compare, VAR_Class, std::to_underlying(CLASS_MM8_KNIGHT), start + 5);
        variable(initial, start + 2, EVENT_Add, VAR_Experience, 35000);
        variable(initial, start + 3, EVENT_Add, VAR_Award, 24);
        jump(initial, start + 4, start + 9);
        variable(initial, start + 5, EVENT_Set, VAR_Class, std::to_underlying(CLASS_MM8_CHAMPION));
        variable(initial, start + 6, EVENT_Add, VAR_Experience, 50000);
        variable(initial, start + 7, EVENT_Add, VAR_Award, 23);
        variable(initial, start + 8, EVENT_Subtract, VAR_PlayerItemInHands, 539);
    }
    variable(initial, 58, EVENT_Subtract, VAR_QBits_QuestsDone, 70);
    for (int step : {59, 60}) {
        opcode(initial, step, EVENT_SetNPCTopic);
        requireBinding(initial[step].operands == std::array<int, 3>{step == 59 ? 19 : 65, 2, followupEvent},
                       "initial continuation topic");
    }
    opcode(initial, 61, EVENT_Exit);

    const auto &followup = result[1];
    selector(followup, 0, CHOOSE_PLAYER1);
    variable(followup, 1, EVENT_Compare, VAR_Award, 23, 5);
    variable(followup, 2, EVENT_Compare, VAR_Award, 24, 5);
    message(followup, 3);
    opcode(followup, 4, EVENT_Exit);
    message(followup, 5);
    // Slot0 owns only the prerequisite gate; it deliberately has no promotion block in the follow-up.
    for (int slot = 1; slot < 5; ++slot) {
        const int start = 6 + 6 * (slot - 1);
        selector(followup, start, fixedTargets[slot]);
        variable(followup, start + 1, EVENT_Compare, VAR_Class, std::to_underlying(CLASS_MM8_KNIGHT), start + 4);
        variable(followup, start + 2, EVENT_Add, VAR_Award, 24);
        jump(followup, start + 3, start + 6);
        variable(followup, start + 4, EVENT_Set, VAR_Class, std::to_underlying(CLASS_MM8_CHAMPION));
        variable(followup, start + 5, EVENT_Add, VAR_Award, 23);
    }
    opcode(followup, 30, EVENT_Exit);
    return result;
}

void requireScope(const PromotionQuestScope &scope) {
    requireBinding(scope.title == GameTitle::MM8 && scope.source == EVT_SOURCE_GLOBAL &&
                   (scope.eventId == initialEvent || scope.eventId == followupEvent) && scope.nativeNpcId == 19 &&
                   scope.surface == MM8NpcTopicSurface::HOUSE && scope.surfaceHouseId == 179 && scope.npcHouseId == 179 &&
                   scope.loadedMapId == 27 && scope.topicSlot == 2 && scope.mapFilename == "d16.blv", "audited NPC/room/map/topic scope");
}

} // namespace

struct PromotionQuestBindingCatalog::State {
    struct Route {
        PromotionQuestScope scope;
        std::vector<PromotionQuestParticipantBinding> participants;
    };
    std::vector<Route> routes;
    ProgramSignature program;
};

PromotionQuestBindingCatalog::PromotionQuestBindingCatalog(GameTitle title, const ClassFormCatalog &forms,
    const EvtProgram &globalProgram, std::span<const PromotionQuestBindingDefinition> definitions) {
    requireBinding(title == GameTitle::MM8, "title");
    auto state = std::make_shared<State>();
    if (definitions.empty()) {
        _state = std::move(state);
        return;
    }
    requireBinding(definitions.size() == 2, "complete initial/follow-up route pair");
    state->program = copyCheckedProgram(globalProgram);
    for (const auto &definition : definitions) {
        requireScope(definition.scope);
        requireBinding(std::ranges::none_of(state->routes, [&](const auto &route) { return route.scope == definition.scope; }),
                       "duplicate route scope");
        requireBinding(!definition.participants.empty(), "explicit registered participant policies");
        State::Route route{definition.scope, {}};
        for (const auto &participant : definition.participants) {
            requireBinding(participant.source.form.has_value(), "registered participant source");
            (void)forms.resolve(participant.source.nativeShadow, participant.source.form);
            requireBinding(std::ranges::none_of(route.participants, [&](const auto &row) { return row.source == participant.source; }),
                           "duplicate registered source policy");
            PromotionQuestParticipantBinding binding{participant.source, participant.role, std::nullopt};
            switch (participant.role) {
            case PromotionQuestRole::PROMOTION_QUEST_ROLE_PROMOTE:
                requireBinding(participant.target.has_value(), "exact promotion target");
                binding.promotion = prepareClassFormPromotion(forms, participant.source, *participant.target);
                break;
            case PromotionQuestRole::PROMOTION_QUEST_ROLE_HONORARY:
                requireBinding(!participant.target, "honorary policy without promotion target");
                break;
            default:
                throw Exception("MM8 scoped promotion binding has an unknown participant policy");
            }
            route.participants.push_back(std::move(binding));
        }
        state->routes.push_back(std::move(route));
    }
    // Strict scope validation leaves only two possible keys. Unique admission therefore proves the complete pair.
    _state = std::move(state);
}

bool PromotionQuestBindingCatalog::empty() const noexcept {
    return !_state || _state->routes.empty();
}

const PromotionQuestParticipantBinding &PromotionQuestBindingCatalog::resolve(const PromotionQuestScope &scope,
    const EvtProgram &globalProgram, const ClassFormIdentity &source) const & {
    requireScope(scope);
    requireBinding(_state != nullptr, "unavailable catalog owner");
    const auto route = std::ranges::find(_state->routes, scope, &State::Route::scope);
    requireBinding(route != _state->routes.end(), "unbound route scope");
    requireBinding(copyCheckedProgram(globalProgram) == _state->program, "changed selected global program");
    const auto participant = std::ranges::find(route->participants, source, &PromotionQuestParticipantBinding::source);
    requireBinding(participant != route->participants.end(), "unbound registered source identity/version/shadow");
    return *participant;
}

} // namespace mm8
