#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <memory>
#include <numbers>
#include <span>
#include <string>
#include <vector>

#include "MM8ClassPackTestHelpers.h"
#include "MM8ScopedPromotionTestHelpers.h"

#include "Engine/Graphics/Outdoor.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8QuestMutationSource.h"
#include "Engine/MM8/MM8Resistance.h"

namespace vampire_test {

inline constexpr int npcId = 75;
inline constexpr HouseId house = static_cast<HouseId>(360);
inline constexpr int bootstrapEvent = 83;
inline constexpr int initialEvent = 90;
inline constexpr int followupEvent = 739;
inline constexpr QuestBit activeQuest = static_cast<QuestBit>(80);
inline constexpr ItemId questItem = static_cast<ItemId>(627);
inline constexpr ItemId secondQuestItem = static_cast<ItemId>(612);
inline constexpr AwardId promotedAward = static_cast<AwardId>(32);
inline constexpr AwardId vampireHonoraryAward = static_cast<AwardId>(33);
inline constexpr std::array<size_t, 5> order = {7, 0, 49, 12, 28};

inline mm8::ClassFormIdentity base() { return {4, mm8::ClassFormRef{"test.vampire:base", 3}}; }
inline mm8::ClassFormIdentity promoted() { return {5, mm8::ClassFormRef{"test.vampire:promoted", 3}}; }
inline mm8::ClassFormIdentity honorary() { return {4, mm8::ClassFormRef{"test.vampire:honorary", 3}}; }
inline mm8::ClassFormIdentity unbound() { return {4, mm8::ClassFormRef{"test.vampire:unbound", 3}}; }

inline mm8::PromotionQuestScope scope(int event) {
    mm8::PromotionQuestScope result;
    result.eventId = event;
    result.nativeNpcId = npcId;
    result.surfaceHouseId = result.npcHouseId = std::to_underlying(house);
    result.loadedMapId = 6;
    result.topicSlot = 1;
    result.mapFilename = "out06.odm";
    return result;
}

inline std::unique_ptr<MM8SessionResourceBundle> provider() {
    const auto &native = engine->_mm8SessionResources->view();
    if (!native.classForms)
        throw Exception("Vampire fixture requires selected immutable class resources");
    mm8::ClassFormDefinition source{base(), native.classForms->resolve(4).rules};
    source.rules.name = "Vampire-route source";
    source.promotions.push_back({promoted()});
    mm8::ClassFormDefinition target{promoted(), native.classForms->resolve(5).rules};
    target.rules.name = "Vampire-route promoted";
    target.rules.hpBase = target.rules.hpPerLevel = 1;
    target.rules.spBase = target.rules.spPerLevel = 0;
    target.rules.manaAttribute = mm8::ManaAttribute::None;
    mm8::ClassFormDefinition other{honorary(), native.classForms->resolve(4).rules};
    mm8::ClassFormDefinition unknown{unbound(), native.classForms->resolve(4).rules};
    const std::array forms = {source, target, other, unknown};
    const mm8::ClassFormCatalog catalog(GameTitle::MM8, copyProfileNativeClasses(*native.classForms), forms);
    std::array<mm8::PromotionQuestBindingDefinition, 2> bindings;
    for (size_t index = 0; index < bindings.size(); ++index) {
        bindings[index].scope = scope(index ? followupEvent : initialEvent);
        bindings[index].participants = {
            {base(), mm8::PromotionQuestRole::PROMOTION_QUEST_ROLE_PROMOTE, promoted()},
            {promoted(), mm8::PromotionQuestRole::PROMOTION_QUEST_ROLE_HONORARY, std::nullopt},
            {honorary(), mm8::PromotionQuestRole::PROMOTION_QUEST_ROLE_HONORARY, std::nullopt},
        };
    }
    const Blob games = dfs->read("data/games.lod");
    MM8SessionResourceInputs inputs{games, native.portraits, *pItemTable, *pMapTable, *pPortraitFrameTable, *pNPCStats,
        *pOverlayTable, *pMonsterStats, *pMonsterList, *pObjectTable, *pSpriteFrameTable, *pSpellStats, *pHostilityTable};
    inputs.additionalNpcDomains = native.additionalNpcDomains;
    inputs.forkContext = native.forkContext;
    inputs.customRecruits = native.customRecruits;
    inputs.classForms = &catalog;
    inputs.promotionQuestBindings = bindings;
    inputs.promotionQuestProgram = &engine->_globalEventMap;
    return std::make_unique<MM8SessionResourceBundle>(GameTitle::MM8, inputs);
}

inline void setIdentity(size_t roster, const mm8::ClassFormIdentity &identity) {
    auto &body = pParty->pCharacters.rosterAt(roster);
    body.classType = *mm8::engineClass(identity.nativeShadow);
    body.mm8ClassForm = identity.form;
}

inline void enterHouse(EngineController &game) {
    constexpr int door = 23;
    game.goToGame();
    // Selected native D21exit501 placement; no guessed first-frame outdoor position.
    game.teleportTo(pMapTable->GetMapInfo("out06.odm"), Vec3f(11624, 4562, 1280), 203);
    game.goToGame();
    ASSERT_EQ(uCurrentlyLoadedLevelType, LEVEL_OUTDOOR);
    ASSERT_TRUE(engine->_localEventMap.isInteractive(door));
    ASSERT_EQ(engine->_localEventMap.instruction(door, 0).opcode, EVENT_SpeakInHouse);
    ASSERT_EQ(engine->_localEventMap.instruction(door, 0).data.house_id, house);
    const auto correctHouse = [&] {
        return current_screen_type == SCREEN_HOUSE && window_SpeakInHouse && window_SpeakInHouse->houseId() == house;
    };
    bool entered = false;
    for (size_t faceId = 0; faceId < pOutdoor->faces.size() && !entered; ++faceId) {
        const BLVFace face = pOutdoor->faces[faceId];
        if (face.eventId != door || !face.Clickable() || (face.attributes & FACE_EVENT_IS_HINT) ||
            face.facePlane.normal.xy().length() < 0.5f)
            continue;
        const auto center = face.boundingBox.center();
        const auto normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
        for (int side : {1, -1}) {
            const Vec3f stand(center.x + side * normal.x * 180, center.y + side * normal.y * 180, face.boundingBox.z1 + 1);
            const auto delta = center.xy() - stand.xy();
            const int yaw = std::lround(std::atan2(delta.y, delta.x) * 180 / std::numbers::pi);
            const int aimedPitch = std::clamp<int>(std::lround(std::atan2(center.z - stand.z - pParty->eyeLevel, delta.length()) *
                180 / std::numbers::pi), -40, 40);
            for (int pitch : {aimedPitch, 0, -20, 20}) {
                game.teleportTo(engine->_currentLoadedMapId, stand, yaw, pitch);
                game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
                game.tick();
                if (correctHouse()) {
                    entered = true;
                    break;
                }
                if (current_screen_type != SCREEN_GAME)
                    game.goToGame();
                try {
                    game.pointMouseAtFace(faceId);
                    game.pressAndReleaseButton(BUTTON_LEFT);
                    game.tick();
                } catch (const Exception &) {
                    // Bounded real-input fallback for an occluded face.
                }
                if (correctHouse()) {
                    entered = true;
                    break;
                }
                if (current_screen_type != SCREEN_GAME)
                    game.goToGame();
            }
            if (entered)
                break;
        }
    }
    ASSERT_TRUE(entered) << "No actual native outdoor face opened the Vampire promotion house";
    const auto npc = std::ranges::find(houseNpcs, &pNPCStats->pNPCData[npcId], &HouseNpcDesc::npc);
    ASSERT_NE(npc, houseNpcs.end());
    const int index = static_cast<int>(npc - houseNpcs.begin());
    if (currentHouseNpc != index) {
        game.pressGuiButton(fmt::format("House_Npc{}", index));
        game.tick();
    }
    ASSERT_EQ(houseNpcs.at(currentHouseNpc).npc, &pNPCStats->pNPCData[npcId]);
}

inline std::string topicButton() {
    if (!pDialogueWindow)
        return {};
    const auto button = std::ranges::find_if(pDialogueWindow->vButtons, [](const GUIButton *candidate) {
        return candidate->msg == UIMSG_SelectHouseNPCDialogueOption &&
            candidate->msg_param == std::to_underlying(DIALOGUE_SCRIPTED_LINE_2);
    });
    return button == pDialogueWindow->vButtons.end() ? std::string() : (*button)->id;
}

inline void choose(EngineController &game, int expectedEvent) {
    ASSERT_EQ(pNPCStats->pNPCData[npcId].dialogue_2_evt_id, expectedEvent);
    const auto context = makeMM8NpcTopicContext(pNPCStats->pNPCData[npcId], 1);
    ASSERT_TRUE(context);
    ASSERT_TRUE(context->mm8NpcTopic);
    EXPECT_EQ(context->mm8NpcTopic->nativeNpcId, npcId);
    EXPECT_EQ(context->mm8NpcTopic->surface, MM8NpcTopicSurface::HOUSE);
    EXPECT_EQ(context->mm8NpcTopic->surfaceHouseId, 360);
    EXPECT_EQ(context->mm8NpcTopic->npcHouseId, 360);
    EXPECT_EQ(context->mm8NpcTopic->loadedMapId, 6);
    EXPECT_EQ(context->mm8NpcTopic->topicSlot, 1);
    EXPECT_EQ(context->mm8NpcTopic->expectedEventId, expectedEvent);
    EXPECT_EQ(pNPCStats->pNPCData[npcId].dialogue_3_evt_id, 738); // Adjacent native Lich follow-up is not this route.
    ASSERT_TRUE(isCurrentMM8NpcTopicContext(*context));
    const auto id = topicButton();
    ASSERT_FALSE(id.empty());
    game.pressGuiButton(id);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
}

inline void openInitial(EngineController &game) {
    enterHouse(game);
    choose(game, bootstrapEvent); // Actual original83 authors90 and exits; no direct NPC field assignment.
    game.goToGame();
    enterHouse(game);
    ASSERT_EQ(pNPCStats->pNPCData[npcId].dialogue_2_evt_id, initialEvent);
    EXPECT_TRUE(pParty->_questBits[activeQuest]);
}

inline void initializeNative(std::span<const size_t> occupied = order) {
    initializePromotionSubjects(occupied); // Explicit native progression/occupancy fixtures, not quest acquisition.
    for (size_t slot = 0; slot < order.size(); ++slot) {
        auto &body = pParty->pCharacters.rosterAt(order[slot]);
        body.classType = slot % 2 == 0 ? CLASS_MM8_VAMPIRE : CLASS_MM8_NECROMANCER;
        body._achievedAwardsBits.reset(promotedAward);
        body._achievedAwardsBits.reset(vampireHonoraryAward);
    }
}

inline void giveItem(size_t roster, ItemId id = questItem) {
    ASSERT_TRUE(mm8::addItemById(&pParty->pCharacters.rosterAt(roster).inventory, id));
}

inline int countItems(ItemId id = questItem) {
    int count = pParty->pPickedItem.itemId == id;
    for (const auto &body : pParty->pCharacters)
        for (const auto item : body.inventory.entries())
            count += item->itemId == id;
    return count;
}

struct Subject {
    Character body;
    mm8::ClassFormIdentity identity;
};

inline std::vector<Subject> subjects() {
    std::vector<Subject> result;
    for (const auto &body : pParty->pCharacters.roster())
        result.push_back({body, mm8::characterClassIdentity(body)});
    return result;
}

inline void expectSubject(size_t roster, const Subject &before, const mm8::ClassFormIdentity &identity,
                          uint64_t xp, bool promotion, bool honoraryResult) {
    SCOPED_TRACE(roster);
    const auto &body = pParty->pCharacters.rosterAt(roster);
    EXPECT_EQ(mm8::characterClassIdentity(body), identity);
    EXPECT_EQ(body.experience, before.body.experience + xp);
    EXPECT_EQ(body._achievedAwardsBits[promotedAward], promotion);
    EXPECT_EQ(body._achievedAwardsBits[vampireHonoraryAward], honoraryResult);
    EXPECT_EQ(body.health, before.body.health);
    EXPECT_EQ(body.mana, before.body.mana);
    EXPECT_EQ(body.uBirthYear, before.body.uBirthYear);
    EXPECT_EQ(body.uSkillPoints, before.body.uSkillPoints);
    EXPECT_EQ(body.uCurrentFace, before.body.uCurrentFace);
    EXPECT_EQ(body.uVoiceID, before.body.uVoiceID);
    EXPECT_EQ(body.uPrevFace, before.body.uPrevFace);
    EXPECT_EQ(body.uPrevVoiceID, before.body.uPrevVoiceID);
    EXPECT_EQ(body._stats, before.body._stats);
    EXPECT_EQ(body._statBonuses, before.body._statBonuses);
    for (Condition condition : allConditions())
        EXPECT_EQ(body.conditions.get(condition), before.body.conditions.get(condition));
    for (const auto &binding : mm8::resistanceStorageBindings()) {
        EXPECT_EQ(body.*binding.base, before.body.*binding.base);
        EXPECT_EQ(body.*binding.bonus, before.body.*binding.bonus);
    }
    EXPECT_EQ(body.pActiveSkills, before.body.pActiveSkills);
    EXPECT_EQ(body.mm8ActiveSkills, before.body.mm8ActiveSkills);
    EXPECT_EQ(body.mm8KnownSpells, before.body.mm8KnownSpells);
}

} // namespace vampire_test
