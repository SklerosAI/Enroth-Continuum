#include "MM8SessionPack.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>
#include <utility>

#include "Engine/Evt/EvtInstruction.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/MM8/MM8ClassFormManifest.h"
#include "Engine/MM8/MM8CustomRecruits.h"
#include "Engine/MM8/MM8PromotionManifest.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Snapshots/MM8NpcState.h"
#include "Engine/Tables/NPCTable.h"
#include "Utility/Exception.h"

namespace mm8 {
namespace {

void requirePack(bool valid, const char *field) {
    if (!valid)
        throw Exception("MM8 session pack has an invalid {}", field);
}

void preflightPromotionResources(const MM8SessionResourceInputs &base, const EvtProgram &program,
                                std::span<const NPCTopic> topics) {
    const auto &authored = base.npcs.pOriginalNPCData;
    requirePack(authored.size() == MM8NpcBacking::npcCount && topics.size() == 1000, "authored NPC/topic table shape");
    // Only the selected authored NPC table and independently validated additional domains can admit these writes.
    // Live NPC edits are deliberately not consulted and cannot expand the frozen resource domains.
    requirePack(!authored[19].name.empty() && std::to_underlying(authored[19].house) == 179 &&
                authored[19].dialogue_3_evt_id == 58 && !authored[65].name.empty(), "audited initial NPC/house/topic source");
    requirePack(!topics[58].pTopic.empty() && !topics[735].pTopic.empty(), "authored initial/follow-up topic labels");
    const auto permitsTopic = [&](uint32_t id) {
        return std::ranges::find(base.additionalNpcDomains.topics, id) != base.additionalNpcDomains.topics.end() ||
            std::ranges::any_of(authored, [=](const NPCData &npc) {
                return npc.dialogue_1_evt_id == id || npc.dialogue_2_evt_id == id || npc.dialogue_3_evt_id == id ||
                    npc.dialogue_4_evt_id == id || npc.dialogue_5_evt_id == id || npc.dialogue_6_evt_id == id;
            });
    };
    requirePack(permitsTopic(735), "frozen continuation topic domain");
    const std::array responses = {std::pair{58, 7}, std::pair{58, 10}, std::pair{58, 12}, std::pair{735, 3}, std::pair{735, 5}};
    for (const auto &[event, step] : responses) {
        const auto &ir = program.instruction(event, step);
        requirePack(ir.opcode == EVENT_ShowMessage && ir.data.text_id > 0 && std::cmp_less_equal(ir.data.text_id, topics.size()),
                    "selected promotion response reference");
        requirePack(!topics[ir.data.text_id - 1].pText.empty(), "selected promotion response text");
    }
}

} // namespace

std::unique_ptr<MM8SessionResourceBundle> loadMM8SessionPack(GameTitle title, const MM8SessionResourceInputs &base,
    const FileSystem &files, const ClassFormNativeContext &nativeClasses, const EvtProgram &globalProgram,
    std::span<const NPCTopic> authoredTopics) {
    requirePack(title == GameTitle::MM8, "title");
    requirePack(!base.classForms && !base.customRecruits && !base.forkContext && base.promotionQuestBindings.empty() &&
                !base.promotionQuestProgram, "single startup definition source");
    const auto classes = loadClassFormCatalog(files, title, nativeClasses);
    const auto bindings = loadPromotionQuestBindings(files, title);
    if (!bindings.empty()) {
        // Validate the entire typed route/graph before resource indexing. The candidate constructs its own catalog
        // again against its own copied forms; this temporary preflight is never borrowed or published.
        const PromotionQuestBindingCatalog checked(title, classes, globalProgram, bindings);
        preflightPromotionResources(base, globalProgram, authoredTopics);
    }
    MM8SessionResourceInputs inputs = base;
    inputs.classForms = &classes;
    inputs.promotionQuestBindings = bindings;
    inputs.promotionQuestProgram = bindings.empty() ? nullptr : &globalProgram;
    CustomRecruitRules rules;
    rules.classForms = classes; // Exactly the same loaded source; factory and live bundle cannot select different rules.
    return loadMM8SessionResourceBundle(title, inputs, files, rules);
}

} // namespace mm8
