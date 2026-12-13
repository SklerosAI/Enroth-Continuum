#include "MM8PromotionBindings.h"

#include <algorithm>
#include <array>
#include <memory>
#include <utility>
#include <vector>

#include "Engine/Evt/EvtInstruction.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/MM8/MM8Classes.h"

#include "Utility/Exception.h"

namespace mm8 {

namespace {
const PromotionQuestFamilyProfile &selectedDarkElfProfile(const EvtProgram &program);

bool matchesSite(const PromotionQuestScope &scope, int eventId, const PromotionQuestRouteSite &site) noexcept {
    return scope.title == GameTitle::MM8 && scope.source == EVT_SOURCE_GLOBAL && scope.eventId == eventId &&
        scope.nativeNpcId == site.nativeNpcId && scope.surface == site.surface && scope.surfaceHouseId == site.surfaceHouseId &&
        scope.npcHouseId == site.npcHouseId && scope.loadedMapId == site.loadedMapId && scope.topicSlot == site.topicSlot &&
        scope.mapFilename == site.mapFilename;
}

} // namespace

const PromotionQuestFamilyProfile &promotionQuestFamilyProfile(PromotionQuestFamily family, const EvtProgram *program) {
    if (family == PromotionQuestFamily::DARK_ELF && program)
        return selectedDarkElfProfile(*program);
    static constexpr std::array knightSites = {
        PromotionQuestRouteSite{19, MM8NpcTopicSurface::HOUSE, 179, 179, 27, 2, "d16.blv", 179, 58},
        PromotionQuestRouteSite{65, MM8NpcTopicSurface::HOUSE, 175, 175, 20, 2, "d09.blv", 0, 58},
        PromotionQuestRouteSite{65, MM8NpcTopicSurface::HOUSE, 179, 179, 27, 2, "d16.blv", 0, 58}};
    static constexpr std::array knightFollowupSites = {
        knightSites[0], knightSites[1], knightSites[2],
        PromotionQuestRouteSite{64, MM8NpcTopicSurface::HOUSE, 179, 179, 27, 0, "d16.blv", 0, 735}};
    static constexpr std::array clericSites = {PromotionQuestRouteSite{72, MM8NpcTopicSurface::HOUSE, 390, 390, 7, 2, "out07.odm", 390, 78}};
    static constexpr std::array trollInitialSites = {PromotionQuestRouteSite{56, MM8NpcTopicSurface::HOUSE, 339, 339, 4, 1, "out04.odm", 339, 36}};
    static constexpr std::array trollFollowupSites = {PromotionQuestRouteSite{80, MM8NpcTopicSurface::HOUSE, 339, 339, 4, 0, "out04.odm", 339, 734}};
    static constexpr std::array minotaurSites = {PromotionQuestRouteSite{71, MM8NpcTopicSurface::HOUSE, 418, 418, 35, 0, "d24.blv", 418, 69}};
    static constexpr std::array vampireSites = {PromotionQuestRouteSite{75, MM8NpcTopicSurface::HOUSE, 360, 360, 6, 1, "out06.odm", 360, 83}};
    static constexpr std::array dragonSites = {
        PromotionQuestRouteSite{21, MM8NpcTopicSurface::HOUSE, 178, 178, 28, 2, "d17.blv", 178, 62},
        PromotionQuestRouteSite{66, MM8NpcTopicSurface::HOUSE, 175, 175, 20, 2, "d09.blv", 0, 62},
        PromotionQuestRouteSite{66, MM8NpcTopicSurface::HOUSE, 178, 178, 28, 2, "d17.blv", 0, 62}};
    static constexpr std::array darkElfInitialSites = {PromotionQuestRouteSite{55, MM8NpcTopicSurface::STREET, 0, 0, 7, 1, "out07.odm", 0, 25}};
    static constexpr std::array darkElfFollowupSites = {PromotionQuestRouteSite{52, MM8NpcTopicSurface::HOUSE, 304, 304, 3, 2, "out03.odm", 304, 733}};
    static constexpr std::array lichInitialSites = {PromotionQuestRouteSite{74, MM8NpcTopicSurface::HOUSE, 355, 355, 6, 0, "out06.odm", 355, 86}};
    static constexpr std::array lichFollowupSites = {PromotionQuestRouteSite{75, MM8NpcTopicSurface::HOUSE, 360, 360, 6, 2, "out06.odm", 360, 738}};
    static constexpr PromotionQuestFamilyProfile knight{
        .family = PromotionQuestFamily::KNIGHT,
        .initial = {58, knightSites},
        .followup = {735, knightFollowupSites}, .bootstrapEvent = 0,
        .nativeSourceClass = 4, .nativeTargetClass = 5,
        .promotionAward = 23, .honoraryAward = 24, .initialStoryPolicy = PromotionQuestInitialStoryPolicy::KNIGHT_Q22,
        .initialItemGates = {PromotionQuestItemGate{539, 6, 7}, PromotionQuestItemGate{}}, .initialItemGateCount = 1,
        .promotionItemRemovals = {PromotionQuestItemRemoval{539, 8}, PromotionQuestItemRemoval{}}, .promotionItemRemovalCount = 1,
        .activeQuest = 70, .visibleQuest = 73,
        .observedTopics = {PromotionQuestTopicAddress{19, 2}, PromotionQuestTopicAddress{65, 2}, PromotionQuestTopicAddress{64, 0}}, .observedTopicCount = 3,
        .initialTopicWrites = {PromotionQuestTopicWrite{{19, 2}, 735, 59}, PromotionQuestTopicWrite{{65, 2}, 735, 60}},
        .initialTopicWriteCount = 2,
        .promotionExperience = 50000, .honoraryExperience = 35000,
        .initialInstructionCount = 62, .initialBlockStart = 13, .initialBlockStride = 9, .initialLastHonoraryJumpTarget = 58, .initialQuestSubtractStep = 58,
        .initialSuccessReplyStep = 10, .initialAlternateReplyStep = 12,
        .followupInstructionCount = 31, .followupMissingReplyStep = 3, .followupSuccessReplyStep = 5,
        .bootstrapInstructionCount = 0, .bootstrapReplyStep = -1,
    };
    static constexpr PromotionQuestFamilyProfile cleric{
        .family = PromotionQuestFamily::CLERIC,
        .initial = {81, clericSites},
        .followup = {737, clericSites}, .bootstrapEvent = 78,
        .nativeSourceClass = 2, .nativeTargetClass = 3,
        .promotionAward = 30, .honoraryAward = 31, .visibilityItem = 626,
        .initialItemGates = {PromotionQuestItemGate{626, 5, 6}, PromotionQuestItemGate{}}, .initialItemGateCount = 1,
        .promotionItemRemovals = {PromotionQuestItemRemoval{626, 8}, PromotionQuestItemRemoval{}}, .promotionItemRemovalCount = 1,
        .activeQuest = 78, .visibleQuest = 0,
        .observedTopics = {PromotionQuestTopicAddress{72, 2}, PromotionQuestTopicAddress{}}, .observedTopicCount = 1,
        .initialTopicWrites = {PromotionQuestTopicWrite{{72, 2}, 737, 55}, PromotionQuestTopicWrite{}}, .initialTopicWriteCount = 1,
        .promotionExperience = 35000, .honoraryExperience = 25000,
        .initialInstructionCount = 57, .initialBlockStart = 9, .initialBlockStride = 9, .initialLastHonoraryJumpTarget = 54, .initialQuestSubtractStep = 54,
        .initialSuccessReplyStep = 8, .initialAlternateReplyStep = -1,
        .followupInstructionCount = 31, .followupMissingReplyStep = 3, .followupSuccessReplyStep = 5,
        .bootstrapInstructionCount = 3, .bootstrapReplyStep = 0,
    };
    static constexpr PromotionQuestFamilyProfile troll{
        .family = PromotionQuestFamily::TROLL,
        .initial = {36, trollInitialSites},
        .followup = {734, trollFollowupSites}, .bootstrapEvent = 0,
        .nativeSourceClass = 6, .nativeTargetClass = 7,
        .promotionAward = 21, .honoraryAward = 22, .activeQuest = 68, .visibleQuest = 69,
        .observedTopics = {PromotionQuestTopicAddress{56, 1}, PromotionQuestTopicAddress{80, 0}}, .observedTopicCount = 2,
        .initialTopicWrites = {PromotionQuestTopicWrite{{56, 1}, 612, 47}, PromotionQuestTopicWrite{}}, .initialTopicWriteCount = 1,
        .promotionExperience = 35000, .honoraryExperience = 25000,
        .initialInstructionCount = 49, .initialBlockStart = 6, .initialBlockStride = 8, .initialLastHonoraryJumpTarget = 46, .initialQuestSubtractStep = 46,
        .initialSuccessReplyStep = 5, .initialAlternateReplyStep = -1,
        .followupInstructionCount = 31, .followupMissingReplyStep = 3, .followupSuccessReplyStep = 5,
        .bootstrapInstructionCount = 0, .bootstrapReplyStep = -1,
    };
    static constexpr PromotionQuestFamilyProfile minotaur{
        .family = PromotionQuestFamily::MINOTAUR,
        .initial = {71, minotaurSites},
        .followup = {740, minotaurSites}, .bootstrapEvent = 69,
        .nativeSourceClass = 8, .nativeTargetClass = 9,
        .promotionAward = 28, .honoraryAward = 29,
        .questSubtractRecipient = PromotionQuestTerminalRecipientPolicy::PARTY_AFTER_FIFTH_PROMOTION, .visibilityItem = 732,
        .initialItemGates = {PromotionQuestItemGate{541, 6, 7}, PromotionQuestItemGate{732, 9, 10}}, .initialItemGateCount = 2,
        .promotionItemRemovals = {PromotionQuestItemRemoval{541, 8}, PromotionQuestItemRemoval{732, 9}}, .promotionItemRemovalCount = 2,
        .terminalItemRemovals = {PromotionQuestTerminalItemRemoval{541, 66}, PromotionQuestTerminalItemRemoval{732, 67}},
        .terminalItemRemovalCount = 2,
        .activeQuest = 76, .visibleQuest = 0, .completionQuest = 87, .completionQuestAddStep = 65,
        .observedTopics = {PromotionQuestTopicAddress{71, 0}, PromotionQuestTopicAddress{}}, .observedTopicCount = 1,
        .initialTopicWrites = {PromotionQuestTopicWrite{{71, 0}, 740, 68}, PromotionQuestTopicWrite{}}, .initialTopicWriteCount = 1,
        .promotionExperience = 35000, .honoraryExperience = 25000,
        .initialInstructionCount = 70, .initialBlockStart = 13, .initialBlockStride = 10, .initialLastHonoraryJumpTarget = 64, .initialQuestSubtractStep = 64,
        .initialSuccessReplyStep = 12, .initialAlternateReplyStep = -1,
        .followupInstructionCount = 31, .followupMissingReplyStep = 3, .followupSuccessReplyStep = 5,
        .bootstrapInstructionCount = 3, .bootstrapReplyStep = 0,
    };
    static constexpr PromotionQuestFamilyProfile vampire{
        .family = PromotionQuestFamily::VAMPIRE,
        .initial = {90, vampireSites},
        .followup = {739, vampireSites}, .bootstrapEvent = 83,
        .nativeSourceClass = 12, .nativeTargetClass = 13,
        .promotionAward = 32, .honoraryAward = 33,
        .initialItemPolicy = PromotionQuestInitialItemPolicy::DUAL_PRESENCE, .initialItemPresenceReplySteps = {8, 13, 10, 15},
        .initialItemGates = {PromotionQuestItemGate{627, 6, -1}, PromotionQuestItemGate{612, 12, -1}}, .initialItemGateCount = 2,
        .promotionItemRemovals = {PromotionQuestItemRemoval{627, 8}, PromotionQuestItemRemoval{612, 9}}, .promotionItemRemovalCount = 2,
        .terminalItemRemovals = {PromotionQuestTerminalItemRemoval{627, 68}, PromotionQuestTerminalItemRemoval{612, 69}},
        .terminalItemRemovalCount = 2,
        .activeQuest = 80, .visibleQuest = 80,
        .observedTopics = {PromotionQuestTopicAddress{75, 1}, PromotionQuestTopicAddress{}}, .observedTopicCount = 1,
        .initialTopicWrites = {PromotionQuestTopicWrite{{75, 1}, 739, 70}, PromotionQuestTopicWrite{}}, .initialTopicWriteCount = 1,
        .promotionExperience = 35000, .honoraryExperience = 25000,
        .initialInstructionCount = 72, .initialBlockStart = 16, .initialBlockStride = 10, .initialLastHonoraryJumpTarget = 66, .initialQuestSubtractStep = 66,
        .initialSuccessReplyStep = 15, .initialAlternateReplyStep = -1,
        .followupInstructionCount = 31, .followupMissingReplyStep = 3, .followupSuccessReplyStep = 5,
        .bootstrapInstructionCount = 4, .bootstrapReplyStep = 0,
    };
    static constexpr PromotionQuestFamilyProfile dragon{
        .family = PromotionQuestFamily::DRAGON,
        .initial = {62, dragonSites}, .followup = {736, dragonSites}, .bootstrapEvent = 0,
        .nativeSourceClass = 14, .nativeTargetClass = 15,
        .promotionAward = 26, .honoraryAward = 27,
        .initialStoryPolicy = PromotionQuestInitialStoryPolicy::DRAGON_Q22_OVERRIDES_Q21,
        .questSubtractRecipient = PromotionQuestTerminalRecipientPolicy::PARTY_ALWAYS,
        .initialItemGates = {PromotionQuestItemGate{540, 6, 7}, PromotionQuestItemGate{}}, .initialItemGateCount = 1,
        .promotionItemRemovals = {PromotionQuestItemRemoval{540, 8}, PromotionQuestItemRemoval{}}, .promotionItemRemovalCount = 1,
        .activeQuest = 74, .visibleQuest = 75,
        .observedTopics = {PromotionQuestTopicAddress{21, 2}, PromotionQuestTopicAddress{66, 2}}, .observedTopicCount = 2,
        .initialTopicWrites = {PromotionQuestTopicWrite{{21, 2}, 736, 62}, PromotionQuestTopicWrite{{66, 2}, 736, 63}},
        .initialTopicWriteCount = 2,
        .promotionExperience = 35000, .honoraryExperience = 25000,
        .initialInstructionCount = 65, .initialBlockStart = 15, .initialBlockStride = 9,
        .initialLastHonoraryJumpTarget = 60, .initialQuestSubtractStep = 61,
        .initialSuccessReplyStep = 11, .initialAlternateReplyStep = 13,
        .followupInstructionCount = 31, .followupMissingReplyStep = 3, .followupSuccessReplyStep = 5,
        .bootstrapInstructionCount = 0, .bootstrapReplyStep = -1,
    };
    static constexpr PromotionQuestFamilyProfile darkElf{
        .family = PromotionQuestFamily::DARK_ELF,
        .initial = {25, darkElfInitialSites}, .followup = {733, darkElfFollowupSites}, .bootstrapEvent = 0,
        .nativeSourceClass = 10, .nativeTargetClass = 11,
        .promotionAward = 19, .honoraryAward = 20,
        .activeQuest = 39, .visibleQuest = 0,
        .completionQuest = 40, .completionQuestAddStep = 42,
        .secondaryCompletionQuest = 430, .secondaryCompletionQuestAddStep = 43,
        .observedTopics = {PromotionQuestTopicAddress{55, 1}, PromotionQuestTopicAddress{52, 2}}, .observedTopicCount = 2,
        .initialTopicWrites = {PromotionQuestTopicWrite{{55, 1}, 38, 44}, PromotionQuestTopicWrite{}}, .initialTopicWriteCount = 1,
        .promotionExperience = 35000, .honoraryExperience = 25000,
        .initialInstructionCount = 46, .initialBlockStart = 1, .initialBlockStride = 8,
        .initialLastHonoraryJumpTarget = 41, .initialQuestSubtractStep = 41,
        .initialSuccessReplyStep = 0, .initialAlternateReplyStep = -1,
        .followupInstructionCount = 32, .followupMissingReplyStep = 3, .followupSuccessReplyStep = 5,
        .followupBlockStart = 7, .followupQuestSubtractStep = 6,
        .bootstrapInstructionCount = 0, .bootstrapReplyStep = -1,
    };
    static constexpr PromotionQuestFamilyProfile lich{
        .family = PromotionQuestFamily::LICH,
        .initial = {89, lichInitialSites}, .followup = {738, lichFollowupSites}, .bootstrapEvent = 86,
        .nativeSourceClass = 0, .nativeTargetClass = 1, .promotionAward = 34, .honoraryAward = 35,
        .questSubtractRecipient = PromotionQuestTerminalRecipientPolicy::PARTY_ALWAYS,
        .initialItemGates = {PromotionQuestItemGate{611, 1, 2}, PromotionQuestItemGate{}}, .initialItemGateCount = 1,
        .promotionItemRemovals = {PromotionQuestItemRemoval{628, 8}, PromotionQuestItemRemoval{}}, .promotionItemRemovalCount = 1,
        .terminalItemRemovals = {PromotionQuestTerminalItemRemoval{611, 77}, PromotionQuestTerminalItemRemoval{}}, .terminalItemRemovalCount = 1,
        .recipientItem = 628, .initialRecipientItemMissingReplyStep = 28, .followupRecipientItemMissingReplyStep = 25,
        .activeQuest = 82, .visibleQuest = 0,
        .observedTopics = {PromotionQuestTopicAddress{74, 0}, PromotionQuestTopicAddress{75, 2}}, .observedTopicCount = 2,
        .initialTopicWrites = {PromotionQuestTopicWrite{{74, 0}, 742, 79}, PromotionQuestTopicWrite{}}, .initialTopicWriteCount = 1,
        .promotionExperience = 35000, .honoraryExperience = 25000,
        .initialInstructionCount = 81, .initialBlockStart = 31, .initialBlockStride = 9,
        .initialLastHonoraryJumpTarget = 76, .initialQuestSubtractStep = 78,
        .initialSuccessReplyStep = 30, .initialAlternateReplyStep = -1,
        .followupInstructionCount = 56, .followupMissingReplyStep = 3, .followupSuccessReplyStep = 5,
        .followupBlockStart = 27, .followupBlockStride = 7,
        .bootstrapInstructionCount = 4, .bootstrapReplyStep = 0,
    };
    switch (family) {
    case PromotionQuestFamily::KNIGHT: return knight;
    case PromotionQuestFamily::CLERIC: return cleric;
    case PromotionQuestFamily::TROLL: return troll;
    case PromotionQuestFamily::MINOTAUR: return minotaur;
    case PromotionQuestFamily::VAMPIRE: return vampire;
    case PromotionQuestFamily::DRAGON: return dragon;
    case PromotionQuestFamily::DARK_ELF: return darkElf;
    case PromotionQuestFamily::LICH: return lich;
    default: throw Exception("MM8 promotion family is unsupported");
    }
}

std::optional<PromotionQuestFamily> promotionQuestFamilyForEvent(int eventId) noexcept {
    switch (eventId) {
    case 58: case 735: return PromotionQuestFamily::KNIGHT;
    case 81: case 737: return PromotionQuestFamily::CLERIC;
    case 36: case 734: return PromotionQuestFamily::TROLL;
    case 71: case 740: return PromotionQuestFamily::MINOTAUR;
    case 90: case 739: return PromotionQuestFamily::VAMPIRE;
    case 62: case 736: return PromotionQuestFamily::DRAGON;
    case 25: case 733: return PromotionQuestFamily::DARK_ELF;
    case 89: case 738: return PromotionQuestFamily::LICH;
    default: return std::nullopt;
    }
}

const PromotionQuestRouteProfile &promotionQuestRouteProfile(int eventId, const EvtProgram *program) {
    const auto family = promotionQuestFamilyForEvent(eventId);
    if (!family)
        throw Exception("MM8 promotion route is unsupported");
    const auto &profile = promotionQuestFamilyProfile(*family, program);
    return profile.initial.eventId == eventId ? profile.initial : profile.followup;
}

const PromotionQuestRouteSite &promotionQuestRouteSite(const PromotionQuestScope &scope, const EvtProgram *program) {
    const auto &route = promotionQuestRouteProfile(scope.eventId, program);
    const auto site = std::ranges::find_if(route.sites, [&](const auto &candidate) { return matchesSite(scope, route.eventId, candidate); });
    if (site == route.sites.end())
        throw Exception("MM8 promotion scope has no exact compiled site");
    return *site;
}

namespace {
constexpr std::array<EvtTargetCharacter, 5> fixedTargets = {CHOOSE_PLAYER1, CHOOSE_PLAYER2, CHOOSE_PLAYER3, CHOOSE_PLAYER4, CHOOSE_PLAYER5};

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
        case EVENT_MoveNPC:
            copied.operands = {ir.data.npc_move_descr.npc_id, std::to_underlying(ir.data.npc_move_descr.location_id), 0};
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
    ProgramSignature result = {copySignature(program, profile.initial.eventId, profile.initialInstructionCount),
        copySignature(program, profile.followup.eventId, profile.followupInstructionCount), {}};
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
    } else if (profile.family == PromotionQuestFamily::CLERIC) {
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
    } else if (profile.family == PromotionQuestFamily::TROLL) {
        // Troll has a quest-bit visibility prelude and a single success reply, without any item gate or cleanup.
        variable(initial, 0, EVENT_OnCanShowDialogItemCmp, VAR_QBits_QuestsDone, 69, 3);
        for (int step : {1, 3}) {
            opcode(initial, step, EVENT_SetCanShowDialogItem);
            requireBinding(initial[step].operands[0] == (step == 3), "Troll visibility policy");
            opcode(initial, step + 1, EVENT_EndCanShowDialogItem);
        }
        message(initial, 5);
    } else if (profile.family == PromotionQuestFamily::MINOTAUR) {
        // Minotaur visibility is732, but execution first tests541, then independently732 with distinct replies.
        variable(initial, 0, EVENT_OnCanShowDialogItemCmp, VAR_PlayerItemInHands, 732, 3);
        for (int step : {1, 3}) {
            opcode(initial, step, EVENT_SetCanShowDialogItem);
            requireBinding(initial[step].operands[0] == (step == 3), "Minotaur visibility policy");
            opcode(initial, step + 1, EVENT_EndCanShowDialogItem);
        }
        selector(initial, 5, CHOOSE_PARTY);
        variable(initial, 6, EVENT_Compare, VAR_PlayerItemInHands, 541, 9);
        message(initial, 7);
        opcode(initial, 8, EVENT_Exit);
        variable(initial, 9, EVENT_Compare, VAR_PlayerItemInHands, 732, 12);
        message(initial, 10);
        opcode(initial, 11, EVENT_Exit);
        message(initial, 12);
    } else if (profile.family == PromotionQuestFamily::VAMPIRE) {
        // Vampire distinguishes neither item, only627, only612 and both before any reward or removal.
        variable(initial, 0, EVENT_OnCanShowDialogItemCmp, VAR_QBits_QuestsDone, 80, 3);
        for (int step : {1, 3}) {
            opcode(initial, step, EVENT_SetCanShowDialogItem);
            requireBinding(initial[step].operands[0] == (step == 3), "Vampire visibility policy");
            opcode(initial, step + 1, EVENT_EndCanShowDialogItem);
        }
        selector(initial, 5, CHOOSE_PARTY);
        variable(initial, 6, EVENT_Compare, VAR_PlayerItemInHands, 627, 12);
        variable(initial, 7, EVENT_Compare, VAR_PlayerItemInHands, 612, 10);
        message(initial, 8);
        opcode(initial, 9, EVENT_Exit);
        message(initial, 10);
        opcode(initial, 11, EVENT_Exit);
        variable(initial, 12, EVENT_Compare, VAR_PlayerItemInHands, 612, 15);
        message(initial, 13);
        opcode(initial, 14, EVENT_Exit);
        message(initial, 15);
    } else if (profile.family == PromotionQuestFamily::LICH) {
        selector(initial, 0, CHOOSE_PARTY);
        variable(initial, 1, EVENT_Compare, VAR_PlayerItemInHands, 611, 4);
        message(initial, 2);
        opcode(initial, 3, EVENT_Exit);
        for (int slot = 0; slot < 5; ++slot) {
            const int start = 4 + 5 * slot;
            selector(initial, start, fixedTargets[slot]);
            variable(initial, start + 1, EVENT_Compare, VAR_Class, std::to_underlying(CLASS_MM8_NECROMANCER), start + 3);
            jump(initial, start + 2, slot == 4 ? 30 : start + 5);
            variable(initial, start + 3, EVENT_Compare, VAR_PlayerItemInHands, 628, slot == 3 ? 27 : slot == 4 ? 30 : start + 5);
            if (slot < 4)
                jump(initial, start + 4, 28);
        }
        message(initial, 28);
        opcode(initial, 29, EVENT_Exit);
        message(initial, 30);
    } else if (profile.family == PromotionQuestFamily::DARK_ELF) {
        message(initial, 0); // The rescue owns reachability; the reward has no additional visibility/item gate.
    } else {
        variable(initial, 0, EVENT_OnCanShowDialogItemCmp, VAR_QBits_QuestsDone, 75, 3);
        for (int step : {1, 3}) {
            opcode(initial, step, EVENT_SetCanShowDialogItem);
            requireBinding(initial[step].operands[0] == (step == 3), "Dragon visibility policy");
            opcode(initial, step + 1, EVENT_EndCanShowDialogItem);
        }
        selector(initial, 5, CHOOSE_PARTY);
        variable(initial, 6, EVENT_Compare, VAR_PlayerItemInHands, 540, 9);
        message(initial, 7);
        opcode(initial, 8, EVENT_Exit);
        variable(initial, 9, EVENT_Compare, VAR_QBits_QuestsDone, 22, 11);
        variable(initial, 10, EVENT_Compare, VAR_QBits_QuestsDone, 21, 13);
        message(initial, 11);
        jump(initial, 12, 15);
        message(initial, 13);
        jump(initial, 14, 15);
    }
    const int sourceClass = std::to_underlying(*engineClass(profile.nativeSourceClass));
    const int targetClass = std::to_underlying(*engineClass(profile.nativeTargetClass));
    for (int slot = 0; slot < 5; ++slot) {
        const int start = profile.initialBlockStart + profile.initialBlockStride * slot;
        selector(initial, start, fixedTargets[slot]);
        variable(initial, start + 1, EVENT_Compare, VAR_Class, sourceClass, start + 5);
        variable(initial, start + 2, EVENT_Add, VAR_Experience, static_cast<int>(profile.honoraryExperience));
        variable(initial, start + 3, EVENT_Add, VAR_Award, profile.honoraryAward);
        // Compiled last targets preserve Minotaur's bypass and Dragon's always-reached Party selector.
        jump(initial, start + 4, slot == 4 ? profile.initialLastHonoraryJumpTarget : start + profile.initialBlockStride);
        variable(initial, start + 5, EVENT_Set, VAR_Class, targetClass);
        variable(initial, start + 6, EVENT_Add, VAR_Experience, static_cast<int>(profile.promotionExperience));
        variable(initial, start + 7, EVENT_Add, VAR_Award, profile.promotionAward);
        for (size_t index = 0; index < profile.promotionItemRemovalCount; ++index) {
            const auto &removal = profile.promotionItemRemovals[index];
            variable(initial, start + removal.instructionOffset, EVENT_Subtract, VAR_PlayerItemInHands, removal.itemId);
        }
    }
    if (profile.family == PromotionQuestFamily::MINOTAUR)
        selector(initial, 63, CHOOSE_PARTY);
    if (profile.family == PromotionQuestFamily::DRAGON)
        selector(initial, 60, CHOOSE_PARTY);
    if (profile.family == PromotionQuestFamily::LICH)
        selector(initial, 76, CHOOSE_PARTY);
    variable(initial, profile.initialQuestSubtractStep, EVENT_Subtract, VAR_QBits_QuestsDone, profile.activeQuest);
    if (profile.family == PromotionQuestFamily::VAMPIRE)
        selector(initial, 67, CHOOSE_PARTY); // Q80 subtraction is still under the fixed fifth selector.
    if (profile.completionQuest)
        variable(initial, profile.completionQuestAddStep, EVENT_Add, VAR_QBits_QuestsDone, profile.completionQuest);
    if (profile.secondaryCompletionQuest)
        variable(initial, profile.secondaryCompletionQuestAddStep, EVENT_Add, VAR_QBits_QuestsDone, profile.secondaryCompletionQuest);
    for (size_t index = 0; index < profile.terminalItemRemovalCount; ++index) {
        const auto &removal = profile.terminalItemRemovals[index];
        variable(initial, removal.instructionStep, EVENT_Subtract, VAR_PlayerItemInHands, removal.itemId);
    }
    for (size_t index = 0; index < profile.initialTopicWriteCount; ++index) {
        const auto &write = profile.initialTopicWrites[index];
        opcode(initial, write.instructionStep, EVENT_SetNPCTopic);
        requireBinding(initial[write.instructionStep].operands ==
                       std::array<int, 3>{write.address.nativeNpcId, write.address.topicSlot, write.eventId},
                       "initial continuation topic address and value");
    }
    if (profile.cauriRescueOrder) {
        opcode(initial, 45, EVENT_MoveNPC);
        requireBinding(initial[45].operands == std::array<int, 3>{55, 0, 0}, "Cauri terminal relocation");
        requireBinding(initial[0].operands[0] == 27, "Cauri initial native response");
    }
    opcode(initial, profile.initialInstructionCount - 1, EVENT_Exit);

    const auto &followup = result[1];
    selector(followup, 0, CHOOSE_PLAYER1);
    variable(followup, 1, EVENT_Compare, VAR_Award, profile.promotionAward, 5);
    variable(followup, 2, EVENT_Compare, VAR_Award, profile.honoraryAward, 5);
    if (profile.cauriRescueOrder) {
        jump(followup, 3, 32);
        variable(followup, 32, EVENT_Compare, VAR_QBits_QuestsDone, 40, 35);
        message(followup, 33);
        opcode(followup, 34, EVENT_Exit);
        message(followup, 35);
        opcode(followup, 36, EVENT_Exit);
        requireBinding(followup[33].operands[0] == 919 && followup[35].operands[0] == 920 &&
                       followup[5].operands[0] == 920, "Cauri informational completion responses");
    } else {
        message(followup, 3);
    }
    opcode(followup, 4, EVENT_Exit);
    message(followup, 5);
    if (profile.followupQuestSubtractStep >= 0)
        variable(followup, profile.followupQuestSubtractStep, EVENT_Subtract, VAR_QBits_QuestsDone, profile.activeQuest);
    if (profile.family == PromotionQuestFamily::LICH) {
        for (int slot = 1; slot < 5; ++slot) {
            const int start = 6 + 5 * (slot - 1);
            selector(followup, start, fixedTargets[slot]);
            variable(followup, start + 1, EVENT_Compare, VAR_Class, sourceClass, start + 3);
            jump(followup, start + 2, slot == 4 ? 25 : start + 5);
            variable(followup, start + 3, EVENT_Compare, VAR_PlayerItemInHands, 628, slot == 3 ? 24 : slot == 4 ? 27 : start + 5);
            if (slot < 4)
                jump(followup, start + 4, 25);
        }
        message(followup, 25);
        opcode(followup, 26, EVENT_Exit);
    }
    for (int slot = 1; slot < 5; ++slot) {
        const int start = profile.followupBlockStart + profile.followupBlockStride * (slot - 1);
        selector(followup, start, fixedTargets[slot]);
        variable(followup, start + 1, EVENT_Compare, VAR_Class, sourceClass, start + 4);
        variable(followup, start + 2, EVENT_Add, VAR_Award, profile.honoraryAward);
        jump(followup, start + 3, start + profile.followupBlockStride);
        variable(followup, start + 4, EVENT_Set, VAR_Class, targetClass);
        variable(followup, start + 5, EVENT_Add, VAR_Award, profile.promotionAward);
        if (profile.recipientItem)
            variable(followup, start + 6, EVENT_Subtract, VAR_PlayerItemInHands, profile.recipientItem);
    }
    opcode(followup, profile.cauriRescueOrder ? 31 : profile.followupInstructionCount - 1, EVENT_Exit);
    if (profile.bootstrapEvent) {
        result[2] = copySignature(program, profile.bootstrapEvent, profile.bootstrapInstructionCount);
        message(result[2], 0);
        variable(result[2], 1, EVENT_Add, VAR_QBits_QuestsDone, profile.activeQuest);
        opcode(result[2], 2, EVENT_SetNPCTopic);
        requireBinding(profile.initial.sites.size() == 1, "single-site native bootstrap family");
        const auto &site = profile.initial.sites.front();
        requireBinding(result[2][2].operands ==
                       std::array<int, 3>{site.nativeNpcId, site.topicSlot, profile.initial.eventId},
                       "native bootstrap continuation");
        if (profile.family == PromotionQuestFamily::VAMPIRE || profile.family == PromotionQuestFamily::LICH)
            opcode(result[2], 3, EVENT_Exit);
    }
    return result;
}

const PromotionQuestFamilyProfile &selectedDarkElfProfile(const EvtProgram &program) {
    const auto &original = promotionQuestFamilyProfile(PromotionQuestFamily::DARK_ELF);
    static constexpr std::array rescuedSites = {
        PromotionQuestRouteSite{55, MM8NpcTopicSurface::STREET, 0, 304, 7, 1, "out07.odm", 0, 25},
        PromotionQuestRouteSite{55, MM8NpcTopicSurface::HOUSE, 304, 304, 3, 1, "out03.odm", 0, 25}};
    static const PromotionQuestFamilyProfile rescued = [&] {
        auto result = original;
        result.initial.sites = rescuedSites;
        result.initialInstructionCount = 47;
        result.followupInstructionCount = 37;
        result.followupMissingReplyStep = 33;
        result.cauriRescueOrder = true;
        return result;
    }();
    // Count selects a candidate only. The entire finite grammar, including added operands and original reward
    // blocks, must validate before a different scope or house mutation is admitted.
    const auto &candidate = program.function(25).size() == 47 ? rescued : original;
    (void)copyCheckedProgram(program, candidate);
    return candidate;
}

PromotionQuestFamily requireScope(const PromotionQuestScope &scope, const EvtProgram &program) {
    const auto family = promotionQuestFamilyForEvent(scope.eventId);
    requireBinding(family.has_value(), "audited reward route");
    (void)promotionQuestRouteSite(scope, &program);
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
    size_t maximumDefinitions = 0;
    for (auto family : {PromotionQuestFamily::KNIGHT, PromotionQuestFamily::CLERIC, PromotionQuestFamily::TROLL,
                       PromotionQuestFamily::MINOTAUR, PromotionQuestFamily::VAMPIRE, PromotionQuestFamily::DRAGON,
                       PromotionQuestFamily::DARK_ELF, PromotionQuestFamily::LICH}) {
        const auto &profile = promotionQuestFamilyProfile(family);
        maximumDefinitions += profile.initial.sites.size() + profile.followup.sites.size();
    }
    // The repaired Cauri route adds its exact relocated house alongside the immediate rescue conversation.
    if (globalProgram.hasEvent(25) && globalProgram.function(25).size() == 47)
        maximumDefinitions++;
    requireBinding(definitions.size() <= maximumDefinitions, "bounded compiled family site definitions");
    for (const auto &definition : definitions) {
        const auto family = requireScope(definition.scope, globalProgram);
        if (std::ranges::find(state->signatures, family, &State::FamilySignature::family) == state->signatures.end())
            state->signatures.push_back({family, copyCheckedProgram(globalProgram, promotionQuestFamilyProfile(family, &globalProgram))});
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
        const auto &profile = promotionQuestFamilyProfile(signature.family, &globalProgram);
        const bool originalKnightOnly = signature.family == PromotionQuestFamily::KNIGHT &&
            std::ranges::none_of(state->routes, [&](const auto &route) {
                return promotionQuestFamilyForEvent(route.scope.eventId) == PromotionQuestFamily::KNIGHT &&
                    route.scope.nativeNpcId != profile.initial.sites.front().nativeNpcId;
            });
        // Existing Knight packs retain their original pair. Opting into relocation requires all seven exact sites.
        for (const auto &event : {profile.initial, profile.followup}) {
            const auto required = originalKnightOnly ? event.sites.first(1) : event.sites;
            for (const auto &site : required)
                requireBinding(std::ranges::any_of(state->routes, [&](const auto &route) {
                    return matchesSite(route.scope, event.eventId, site);
                }), "complete compiled site coverage for every admitted family");
        }
    }
    _state = std::move(state);
}

bool PromotionQuestBindingCatalog::empty() const noexcept {
    return !_state || _state->routes.empty();
}

const PromotionQuestParticipantBinding &PromotionQuestBindingCatalog::resolve(const PromotionQuestScope &scope,
    const EvtProgram &globalProgram, const ClassFormIdentity &source) const & {
    requireScope(scope, globalProgram);
    requireBinding(_state != nullptr, "unavailable catalog owner");
    const auto route = std::ranges::find(_state->routes, scope, &State::Route::scope);
    requireBinding(route != _state->routes.end(), "unbound route scope");
    for (const auto &signature : _state->signatures)
        requireBinding(copyCheckedProgram(globalProgram, promotionQuestFamilyProfile(signature.family, &globalProgram)) == signature.program,
                       "changed selected family program or bootstrap");
    const auto participant = std::ranges::find(route->participants, source, &PromotionQuestParticipantBinding::source);
    requireBinding(participant != route->participants.end(), "unbound registered source identity/version/shadow");
    return *participant;
}

} // namespace mm8
