#include "MM8SessionPack.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <exception>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "Engine/Evt/EvtInstruction.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/MM8/MM8ClassFormManifest.h"
#include "Engine/MM8/MM8CustomRecruits.h"
#include "Engine/MM8/MM8EnhancedMinotaur.h"
#include "Engine/MM8/MM8Dragoon.h"
#include "Engine/MM8/MM8DragoonPromotions.h"
#include "Engine/MM8/MM8EnhancedMinotaurSettings.h"
#include "Engine/MM8/MM8PromotionManifest.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/MM8/MM8Valkyrie.h"
#include "Engine/Mods/PrivateMods.h"
#include "Engine/Snapshots/MM8NpcState.h"
#include "Engine/Tables/NPCTable.h"
#include "Library/Logger/Logger.h"
#include "Utility/Exception.h"

namespace mm8 {
namespace {

void requirePack(bool valid, const char *field) {
    if (!valid)
        throw Exception("MM8 session pack has an invalid {}", field);
}

template<class Npc>
auto &authoredPromotionTopic(Npc &npc, int slot) noexcept {
    static constexpr std::array<unsigned int NPCData::*, 6> fields = {
        &NPCData::dialogue_1_evt_id, &NPCData::dialogue_2_evt_id, &NPCData::dialogue_3_evt_id,
        &NPCData::dialogue_4_evt_id, &NPCData::dialogue_5_evt_id, &NPCData::dialogue_6_evt_id};
    return npc.*fields[slot];
}

void preflightPromotionResources(const MM8SessionResourceInputs &base, const EvtProgram &program,
                                std::span<const NPCTopic> topics, std::span<const PromotionQuestBindingDefinition> bindings) {
    const auto &authored = base.npcs.pOriginalNPCData;
    requirePack(authored.size() == MM8NpcBacking::npcCount && topics.size() == 1000, "authored NPC/topic table shape");
    const auto permitsTopic = [&](uint32_t id) {
        return std::ranges::find(base.additionalNpcDomains.topics, id) != base.additionalNpcDomains.topics.end() ||
            std::ranges::any_of(authored, [=](const NPCData &npc) {
                return npc.dialogue_1_evt_id == id || npc.dialogue_2_evt_id == id || npc.dialogue_3_evt_id == id ||
                    npc.dialogue_4_evt_id == id || npc.dialogue_5_evt_id == id || npc.dialogue_6_evt_id == id;
            });
    };
    std::vector<PromotionQuestFamily> admitted;
    for (const auto &binding : bindings) {
        const auto family = promotionQuestFamilyForEvent(binding.scope.eventId);
        requirePack(family.has_value(), "audited reward family");
        if (std::ranges::find(admitted, *family) != admitted.end())
            continue;
        admitted.push_back(*family);
        const auto &profile = promotionQuestFamilyProfile(*family, &program);
        // An authored NPC can start unplaced and later occupy several exact, independently admitted sites.
        for (const auto &route : {profile.initial, profile.followup}) {
            for (const auto &site : route.sites) {
                const auto &npc = authored[site.nativeNpcId];
                requirePack(!npc.name.empty() && std::to_underlying(npc.house) == site.sourceAuthoredHouseId &&
                    authoredPromotionTopic(npc, site.topicSlot) == static_cast<unsigned int>(site.sourceAuthoredEventId),
                    "audited authored NPC/house/topic site");
            }
        }
        for (size_t site = 0; site < profile.observedTopicCount; ++site)
            requirePack(!authored[profile.observedTopics[site].nativeNpcId].name.empty(), "authored observed topic identity");
        std::vector<int> events = {profile.initial.eventId, profile.followup.eventId};
        if (profile.bootstrapEvent)
            events.push_back(profile.bootstrapEvent);
        for (size_t write = 0; write < profile.initialTopicWriteCount; ++write)
            events.push_back(profile.initialTopicWrites[write].eventId);
        for (int event : events)
            requirePack(event > 0 && std::cmp_less(event, topics.size()) && !topics[event].pTopic.empty() &&
                        permitsTopic(event), "frozen authored promotion topic definition");
        std::vector<std::pair<int, int>> responses = {
            {profile.initial.eventId, profile.initialSuccessReplyStep},
            {profile.followup.eventId, profile.followupMissingReplyStep}, {profile.followup.eventId, profile.followupSuccessReplyStep}};
        if (profile.initialItemPolicy == PromotionQuestInitialItemPolicy::DUAL_PRESENCE) {
            for (auto presence : {PromotionQuestItemPresence::NEITHER, PromotionQuestItemPresence::FIRST_ONLY,
                                 PromotionQuestItemPresence::SECOND_ONLY})
                responses.push_back({profile.initial.eventId, profile.initialItemPresenceReplySteps[static_cast<size_t>(presence)]});
        } else {
            for (size_t gate = 0; gate < profile.initialItemGateCount; ++gate)
                responses.push_back({profile.initial.eventId, profile.initialItemGates[gate].missingReplyStep});
        }
        if (profile.cauriRescueOrder)
            responses.push_back({profile.followup.eventId, 35});
        if (profile.recipientItem) {
            responses.push_back({profile.initial.eventId, profile.initialRecipientItemMissingReplyStep});
            responses.push_back({profile.followup.eventId, profile.followupRecipientItemMissingReplyStep});
        }
        if (profile.initialAlternateReplyStep >= 0)
            responses.push_back({profile.initial.eventId, profile.initialAlternateReplyStep});
        if (profile.bootstrapEvent)
            responses.push_back({profile.bootstrapEvent, profile.bootstrapReplyStep});
        for (const auto &[event, step] : responses) {
            const auto &ir = program.instruction(event, step);
            requirePack(ir.opcode == EVENT_ShowMessage && ir.data.text_id > 0 && std::cmp_less_equal(ir.data.text_id, topics.size()),
                        "selected promotion response reference");
            requirePack(!topics[ir.data.text_id - 1].pText.empty(), "selected promotion response text");
        }
    }
}

std::unique_ptr<MM8SessionResourceBundle> loadPack(GameTitle title, const MM8SessionResourceInputs &base, const FileSystem &files,
    const ClassFormNativeContext &nativeClasses, const EvtProgram &globalProgram, std::span<const NPCTopic> authoredTopics,
    const AppearanceRequirementsProvider &appearanceRequirements, DragoonProvider dragoonProvider, bool enhancedMinotaur) {
    const auto minotaurPath = enhancedMinotaur ? std::optional(enhancedMinotaurDefaultPath()) : std::nullopt;
    const bool dragoon = dragoonProvider == DRAGOON_PROVIDER_INCLUDED || mods::dragoonClassEnabled(title);
    std::vector<ClassFormDefinition> builtins;
    if (enhancedMinotaur) {
        const auto forms = enhancedMinotaurForms(nativeClasses);
        builtins.insert(builtins.end(), forms.begin(), forms.end());
    }
    if (dragoon) {
        const auto forms = dragoonForms(nativeClasses);
        builtins.insert(builtins.end(), forms.begin(), forms.end());
    }
    const auto classes = loadClassFormCatalog(files, title, nativeClasses, builtins);
    const auto appearances = loadAppearanceCatalog(files, title, appearanceRequirements);
    auto bindings = loadPromotionQuestBindings(files, title, &globalProgram);
    if (enhancedMinotaur)
        bindings = enhancedMinotaurPromotionBindings(bindings, &globalProgram);
    if (dragoon)
        bindings = dragoonPromotionBindings(bindings, &globalProgram);
    if (!bindings.empty()) {
        // Validate the entire typed route/graph before resource indexing. The candidate constructs its own catalog
        // again against its own copied forms; this temporary preflight is never borrowed or published.
        const PromotionQuestBindingCatalog checked(title, classes, globalProgram, bindings);
        preflightPromotionResources(base, globalProgram, authoredTopics, bindings);
    }
    MM8SessionResourceInputs inputs = base;
    inputs.classForms = &classes;
    inputs.enhancedMinotaurDefaultPath = minotaurPath;
    inputs.appearances = &appearances;
    inputs.promotionQuestBindings = bindings;
    inputs.promotionQuestProgram = bindings.empty() ? nullptr : &globalProgram;
    CustomRecruitRules rules;
    rules.classForms = classes; // Exactly the same loaded source; factory and live bundle cannot select different rules.
    rules.appearances = appearances;
    rules.enhancedMinotaurDefaultPath = minotaurPath;
    CustomRecruitBuiltins recruits;
    if (dragoon)
        recruits = valkyrieRecruit();
    return loadMM8SessionResourceBundle(title, inputs, files, rules, recruits);
}

} // namespace

std::unique_ptr<MM8SessionResourceBundle> loadMM8SessionPack(GameTitle title, const MM8SessionResourceInputs &base,
    const FileSystem &files, const ClassFormNativeContext &nativeClasses, const EvtProgram &globalProgram,
    std::span<const NPCTopic> authoredTopics, const AppearanceRequirementsProvider &appearanceRequirements, DragoonProvider dragoonProvider) {
    requirePack(title == GameTitle::MM8, "title");
    requirePack(!base.classForms && !base.customRecruits && !base.forkContext && base.promotionQuestBindings.empty() &&
                !base.promotionQuestProgram && !base.appearances && !base.enhancedMinotaurRefusalReason, "single startup definition source");
    if (mods::enhancedMinotaurEnabled(title)) {
        try {
            return loadPack(title, base, files, nativeClasses, globalProgram, authoredTopics, appearanceRequirements, dragoonProvider, true);
        } catch (const std::exception &error) {
            auto fallback = base;
            fallback.enhancedMinotaurRefusalReason = error.what();
            auto result = loadPack(title, fallback, files, nativeClasses, globalProgram, authoredTopics, appearanceRequirements, dragoonProvider, false);
            MM_WARNING("Ignoring the enhanced Minotaur mod: {}. Original Minotaur classes remain in use.", error.what());
            return result;
        }
    }
    return loadPack(title, base, files, nativeClasses, globalProgram, authoredTopics, appearanceRequirements, dragoonProvider, false);
}

} // namespace mm8
