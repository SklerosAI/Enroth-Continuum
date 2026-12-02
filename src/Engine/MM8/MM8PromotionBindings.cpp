#include "MM8PromotionBindings.h"

#include <algorithm>
#include <array>
#include <utility>

#include "Engine/Evt/EvtInstruction.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/MM8/MM8Classes.h"

#include "Utility/Exception.h"

namespace mm8 {

const PromotionQuestFamilyProfile &promotionQuestFamilyProfile(PromotionQuestFamily family) {
    static constexpr PromotionQuestFamilyProfile knight{
        .family = PromotionQuestFamily::KNIGHT,
        .initialEvent = 58, .followupEvent = 735, .bootstrapEvent = 0,
        .nativeNpcId = 19, .surfaceHouseId = 179, .npcHouseId = 179, .loadedMapId = 27,
        .topicSlot = 2, .mapFilename = "d16.blv",
        .nativeSourceClass = 4, .nativeTargetClass = 5,
        .promotionAward = 23, .honoraryAward = 24, .questItem = 539, .activeQuest = 70, .visibleQuest = 73,
        .topicNpcIds = {19, 65}, .topicCount = 2,
        .promotionExperience = 50000, .honoraryExperience = 35000,
        .initialInstructionCount = 62, .initialBlockStart = 13, .initialQuestSubtractStep = 58,
        .initialMissingReplyStep = 7, .initialSuccessReplyStep = 10, .initialAlternateReplyStep = 12,
        .followupInstructionCount = 31, .followupMissingReplyStep = 3, .followupSuccessReplyStep = 5,
        .bootstrapInstructionCount = 0, .bootstrapReplyStep = -1,
    };
    static constexpr PromotionQuestFamilyProfile cleric{
        .family = PromotionQuestFamily::CLERIC,
        .initialEvent = 81, .followupEvent = 737, .bootstrapEvent = 78,
        .nativeNpcId = 72, .surfaceHouseId = 390, .npcHouseId = 390, .loadedMapId = 7,
        .topicSlot = 2, .mapFilename = "out07.odm",
        .nativeSourceClass = 2, .nativeTargetClass = 3,
        .promotionAward = 30, .honoraryAward = 31, .questItem = 626, .activeQuest = 78, .visibleQuest = 0,
        .topicNpcIds = {72, 0}, .topicCount = 1,
        .promotionExperience = 35000, .honoraryExperience = 25000,
        .initialInstructionCount = 57, .initialBlockStart = 9, .initialQuestSubtractStep = 54,
        .initialMissingReplyStep = 6, .initialSuccessReplyStep = 8, .initialAlternateReplyStep = -1,
        .followupInstructionCount = 31, .followupMissingReplyStep = 3, .followupSuccessReplyStep = 5,
        .bootstrapInstructionCount = 3, .bootstrapReplyStep = 0,
    };
    switch (family) {
    case PromotionQuestFamily::KNIGHT: return knight;
    case PromotionQuestFamily::CLERIC: return cleric;
    default: throw Exception("MM8 promotion family is unsupported");
    }
}

std::optional<PromotionQuestFamily> promotionQuestFamilyForEvent(int eventId) noexcept {
    switch (eventId) {
    case 58: case 735: return PromotionQuestFamily::KNIGHT;
    case 81: case 737: return PromotionQuestFamily::CLERIC;
    default: return std::nullopt;
    }
}

namespace {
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
using ProgramSignature = std::array<RouteSignature, 3>; // Initial, follow-up, optional native bootstrap.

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

ProgramSignature copyCheckedProgram(const EvtProgram &program, const PromotionQuestFamilyProfile &profile) {
    ProgramSignature result = {copySignature(program, profile.initialEvent, profile.initialInstructionCount),
        copySignature(program, profile.followupEvent, profile.followupInstructionCount), {}};
    const auto &initial = result[0];
    if (profile.family == PromotionQuestFamily::KNIGHT) {
        variable(initial, 0, EVENT_OnCanShowDialogItemCmp, VAR_QBits_QuestsDone, 73, 3);
        for (int step : {1, 3}) {
            opcode(initial, step, EVENT_SetCanShowDialogItem);
            requireBinding(initial[step].operands[0] == (step == 3), "Knight visibility policy");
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
    } else {
        // The Cleric's success visibility falls directly into selector4. It has no success EndCanShow opcode,
        // no quest22 reply branch, and a distinct execution-time item gate for a stale offered action.
        variable(initial, 0, EVENT_OnCanShowDialogItemCmp, VAR_PlayerItemInHands, 626, 3);
        opcode(initial, 1, EVENT_SetCanShowDialogItem);
        requireBinding(initial[1].operands[0] == 0, "Cleric hidden visibility policy");
        opcode(initial, 2, EVENT_EndCanShowDialogItem);
        opcode(initial, 3, EVENT_SetCanShowDialogItem);
        requireBinding(initial[3].operands[0] == 1, "Cleric item visibility policy");
        selector(initial, 4, CHOOSE_PARTY);
        variable(initial, 5, EVENT_Compare, VAR_PlayerItemInHands, 626, 8);
        message(initial, 6);
        opcode(initial, 7, EVENT_Exit);
        message(initial, 8);
    }
    const int sourceClass = std::to_underlying(*engineClass(profile.nativeSourceClass));
    const int targetClass = std::to_underlying(*engineClass(profile.nativeTargetClass));
    for (int slot = 0; slot < 5; ++slot) {
        const int start = profile.initialBlockStart + 9 * slot;
        selector(initial, start, fixedTargets[slot]);
        variable(initial, start + 1, EVENT_Compare, VAR_Class, sourceClass, start + 5);
        variable(initial, start + 2, EVENT_Add, VAR_Experience, static_cast<int>(profile.honoraryExperience));
        variable(initial, start + 3, EVENT_Add, VAR_Award, profile.honoraryAward);
        jump(initial, start + 4, start + 9);
        variable(initial, start + 5, EVENT_Set, VAR_Class, targetClass);
        variable(initial, start + 6, EVENT_Add, VAR_Experience, static_cast<int>(profile.promotionExperience));
        variable(initial, start + 7, EVENT_Add, VAR_Award, profile.promotionAward);
        variable(initial, start + 8, EVENT_Subtract, VAR_PlayerItemInHands, profile.questItem);
    }
    variable(initial, profile.initialQuestSubtractStep, EVENT_Subtract, VAR_QBits_QuestsDone, profile.activeQuest);
    for (size_t index = 0; index < profile.topicCount; ++index) {
        const int step = profile.initialQuestSubtractStep + 1 + static_cast<int>(index);
        opcode(initial, step, EVENT_SetNPCTopic);
        requireBinding(initial[step].operands == std::array<int, 3>{profile.topicNpcIds[index], profile.topicSlot, profile.followupEvent},
                       "initial continuation topic");
    }
    opcode(initial, profile.initialInstructionCount - 1, EVENT_Exit);

    const auto &followup = result[1];
    selector(followup, 0, CHOOSE_PLAYER1);
    variable(followup, 1, EVENT_Compare, VAR_Award, profile.promotionAward, 5);
    variable(followup, 2, EVENT_Compare, VAR_Award, profile.honoraryAward, 5);
    message(followup, 3);
    opcode(followup, 4, EVENT_Exit);
    message(followup, 5);
    for (int slot = 1; slot < 5; ++slot) {
        const int start = 6 + 6 * (slot - 1);
        selector(followup, start, fixedTargets[slot]);
        variable(followup, start + 1, EVENT_Compare, VAR_Class, sourceClass, start + 4);
        variable(followup, start + 2, EVENT_Add, VAR_Award, profile.honoraryAward);
        jump(followup, start + 3, start + 6);
        variable(followup, start + 4, EVENT_Set, VAR_Class, targetClass);
        variable(followup, start + 5, EVENT_Add, VAR_Award, profile.promotionAward);
    }
    opcode(followup, 30, EVENT_Exit);
    if (profile.family == PromotionQuestFamily::CLERIC) {
        result[2] = copySignature(program, profile.bootstrapEvent, profile.bootstrapInstructionCount);
        message(result[2], 0);
        variable(result[2], 1, EVENT_Add, VAR_QBits_QuestsDone, 78);
        opcode(result[2], 2, EVENT_SetNPCTopic);
        requireBinding(result[2][2].operands == std::array<int, 3>{72, 2, 81}, "Cleric bootstrap continuation");
    }
    return result;
}

PromotionQuestFamily requireScope(const PromotionQuestScope &scope) {
    const auto family = promotionQuestFamilyForEvent(scope.eventId);
    requireBinding(family.has_value(), "audited reward route");
    const auto &profile = promotionQuestFamilyProfile(*family);
    requireBinding(scope.title == GameTitle::MM8 && scope.source == EVT_SOURCE_GLOBAL &&
                   scope.nativeNpcId == profile.nativeNpcId && scope.surface == MM8NpcTopicSurface::HOUSE &&
                   scope.surfaceHouseId == profile.surfaceHouseId && scope.npcHouseId == profile.npcHouseId &&
                   scope.loadedMapId == profile.loadedMapId && scope.topicSlot == profile.topicSlot &&
                   scope.mapFilename == profile.mapFilename, "audited NPC/room/map/topic scope");
    return *family;
}

} // namespace

struct PromotionQuestBindingCatalog::State {
    struct Route {
        PromotionQuestScope scope;
        std::vector<PromotionQuestParticipantBinding> participants;
    };
    std::vector<Route> routes;
    struct FamilySignature {
        PromotionQuestFamily family;
        ProgramSignature program;
    };
    std::vector<FamilySignature> signatures;
};

PromotionQuestBindingCatalog::PromotionQuestBindingCatalog(GameTitle title, const ClassFormCatalog &forms,
    const EvtProgram &globalProgram, std::span<const PromotionQuestBindingDefinition> definitions) {
    requireBinding(title == GameTitle::MM8, "title");
    auto state = std::make_shared<State>();
    if (definitions.empty()) {
        _state = std::move(state);
        return;
    }
    requireBinding(definitions.size() == 2 || definitions.size() == 4, "complete audited family route pairs");
    for (const auto &definition : definitions) {
        const auto family = requireScope(definition.scope);
        if (std::ranges::find(state->signatures, family, &State::FamilySignature::family) == state->signatures.end())
            state->signatures.push_back({family, copyCheckedProgram(globalProgram, promotionQuestFamilyProfile(family))});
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
    for (const auto &signature : state->signatures) {
        const auto &profile = promotionQuestFamilyProfile(signature.family);
        for (int event : {profile.initialEvent, profile.followupEvent})
            requireBinding(std::ranges::any_of(state->routes, [=](const auto &route) { return route.scope.eventId == event; }),
                           "complete initial/follow-up pair for every admitted family");
    }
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
    for (const auto &signature : _state->signatures)
        requireBinding(copyCheckedProgram(globalProgram, promotionQuestFamilyProfile(signature.family)) == signature.program,
                       "changed selected family program or bootstrap");
    const auto participant = std::ranges::find(route->participants, source, &PromotionQuestParticipantBinding::source);
    requireBinding(participant != route->participants.end(), "unbound registered source identity/version/shadow");
    return *participant;
}

} // namespace mm8
