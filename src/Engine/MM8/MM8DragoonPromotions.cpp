#include "MM8DragoonPromotions.h"

#include <algorithm>
#include <optional>
#include <string>
#include <vector>

#include "Engine/MM8/MM8Dragoon.h"
#include "Utility/Exception.h"

namespace mm8 {

std::vector<PromotionQuestBindingDefinition> dragoonPromotionBindings(
    std::span<const PromotionQuestBindingDefinition> authored, const EvtProgram *selectedProgram) {
    // A disabled or stale authored provider must not impersonate a reserved source, even at a different scope,
    // version or shadow. Selected class/program/site validation remains the binding catalog's responsibility.
    for (const auto &binding : authored)
        for (const auto &participant : binding.participants)
            if (participant.source.form && isDragoonFormId(participant.source.form->id))
                throw Exception("Authored MM8 promotion policy cannot replace a reserved built-in Dragoon participant");
    std::vector<PromotionQuestBindingDefinition> result(authored.begin(), authored.end());
    for (const auto family : {PromotionQuestFamily::KNIGHT, PromotionQuestFamily::CLERIC, PromotionQuestFamily::TROLL,
         PromotionQuestFamily::MINOTAUR, PromotionQuestFamily::VAMPIRE, PromotionQuestFamily::DRAGON,
         PromotionQuestFamily::DARK_ELF, PromotionQuestFamily::LICH}) {
        const auto &profile = promotionQuestFamilyProfile(family, selectedProgram);
        for (const auto &route : {profile.initial, profile.followup}) {
            for (const auto &site : route.sites) {
                const PromotionQuestScope scope{GameTitle::MM8, EVT_SOURCE_GLOBAL, route.eventId, site.nativeNpcId,
                    site.surface, site.surfaceHouseId, site.npcHouseId, site.loadedMapId, site.topicSlot, std::string(site.mapFilename)};
                auto found = std::ranges::find(result, scope, &PromotionQuestBindingDefinition::scope);
                if (found == result.end()) {
                    result.push_back({scope, {}});
                    found = result.end() - 1;
                }
                for (bool promoted : {false, true}) {
                    const bool promote = family == PromotionQuestFamily::KNIGHT && !promoted;
                    found->participants.push_back({dragoonClass(promoted), promote ?
                        PromotionQuestRole::PROMOTION_QUEST_ROLE_PROMOTE : PromotionQuestRole::PROMOTION_QUEST_ROLE_HONORARY,
                        promote ? std::optional(dragoonClass(true)) : std::nullopt});
                }
            }
        }
    }
    return result;
}

} // namespace mm8
