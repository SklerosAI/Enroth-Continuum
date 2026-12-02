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

#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8QuestMutationSource.h"

namespace minotaur_test {

inline constexpr int npcId = 71;
inline constexpr HouseId house = static_cast<HouseId>(418);
inline constexpr int bootstrapEvent = 69;
inline constexpr int initialEvent = 71;
inline constexpr int followupEvent = 740;
inline constexpr QuestBit activeQuest = static_cast<QuestBit>(76);
inline constexpr ItemId questItem = static_cast<ItemId>(541);
inline constexpr ItemId secondQuestItem = static_cast<ItemId>(732);
inline constexpr QuestBit completedQuest = static_cast<QuestBit>(87);
inline constexpr AwardId promotedAward = static_cast<AwardId>(28);
inline constexpr AwardId minotaurHonoraryAward = static_cast<AwardId>(29);
inline constexpr std::array<size_t, 5> order = {7, 0, 49, 12, 28};

inline mm8::ClassFormIdentity base() { return {4, mm8::ClassFormRef{"test.minotaur:base", 3}}; }
inline mm8::ClassFormIdentity promoted() { return {5, mm8::ClassFormRef{"test.minotaur:promoted", 3}}; }
inline mm8::ClassFormIdentity honorary() { return {4, mm8::ClassFormRef{"test.minotaur:honorary", 3}}; }
inline mm8::ClassFormIdentity unbound() { return {4, mm8::ClassFormRef{"test.minotaur:unbound", 3}}; }

inline mm8::PromotionQuestScope scope(int event) {
    mm8::PromotionQuestScope result;
    result.eventId = event;
    result.nativeNpcId = npcId;
    result.surfaceHouseId = result.npcHouseId = std::to_underlying(house);
    result.loadedMapId = 35;
    result.topicSlot = 0;
    result.mapFilename = "d24.blv";
    return result;
}

inline std::unique_ptr<MM8SessionResourceBundle> provider() {
    const auto &native = engine->_mm8SessionResources->view();
    if (!native.classForms)
        throw Exception("Minotaur fixture requires selected immutable class resources");
    mm8::ClassFormDefinition source{base(), native.classForms->resolve(4).rules};
    source.rules.name = "Minotaur-route source";
    source.promotions.push_back({promoted()});
    mm8::ClassFormDefinition target{promoted(), native.classForms->resolve(5).rules};
    target.rules.name = "Minotaur-route promoted";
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
    game.goToGame();
    pParty->_questBits.set(static_cast<QuestBit>(23)); // Explicit native door-access fixture, not quest acquisition.
    // Selected native incoming out08 event504 placement; avoid ticking an arbitrary indoor origin.
    game.teleportTo(pMapTable->GetMapInfo("d24.blv"), Vec3f(832, 849, 44), 272);
    game.goToGame();
    ASSERT_EQ(uCurrentlyLoadedLevelType, LEVEL_INDOOR);
    ASSERT_NE(pIndoor->GetSector(pParty->pos), 0);
    ASSERT_TRUE(engine->_localEventMap.isInteractive(456));
    ASSERT_EQ(engine->_localEventMap.instruction(456, 0).opcode, EVENT_Compare);
    ASSERT_EQ(engine->_localEventMap.instruction(456, 2).opcode, EVENT_SpeakInHouse);
    ASSERT_EQ(engine->_localEventMap.instruction(456, 2).data.house_id, house);
    bool entered = false;
    const auto correctHouse = [&] {
        return current_screen_type == SCREEN_HOUSE && window_SpeakInHouse && window_SpeakInHouse->houseId() == house;
    };
    for (size_t faceId = 0; faceId < pIndoor->faces.size() && !entered; ++faceId) {
        const BLVFace face = pIndoor->faces[faceId];
        if (face.eventId != 456 || !face.Clickable() || (face.attributes & FACE_EVENT_IS_HINT) ||
            face.facePlane.normal.xy().length() < 0.5f)
            continue;
        const Vec3f center = face.boundingBox.center();
        const Vec2f normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
        for (int side : {1, -1}) {
            const Vec3f stand(center.x + side * normal.x * 150, center.y + side * normal.y * 150, face.boundingBox.z1 + 1);
            if (!pIndoor->GetSector(stand))
                continue;
            const Vec2f delta = center.xy() - stand.xy();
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
                    // A face can be occluded from one side. Try the next bounded real-input approach.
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
    ASSERT_TRUE(entered) << "No clickable authored indoor face opened the native promotion house";
    ASSERT_EQ(pNPCStats->pNPCData[npcId].house, house);
    const auto npc = std::ranges::find(houseNpcs, &pNPCStats->pNPCData[npcId], &HouseNpcDesc::npc);
    ASSERT_NE(npc, houseNpcs.end());
    const int index = static_cast<int>(npc - houseNpcs.begin());
    if (currentHouseNpc != index) {
        game.pressGuiButton(fmt::format("House_Npc{}", index));
        game.tick();
    }
    ASSERT_GE(currentHouseNpc, 0);
    ASSERT_EQ(houseNpcs.at(currentHouseNpc).npc, &pNPCStats->pNPCData[npcId]);
    ASSERT_EQ(window_SpeakInHouse->houseId(), house);
}

inline std::string topicButton() {
    if (!pDialogueWindow)
        return {};
    const auto button = std::ranges::find_if(pDialogueWindow->vButtons, [](const GUIButton *candidate) {
        return candidate->msg == UIMSG_SelectHouseNPCDialogueOption &&
            candidate->msg_param == std::to_underlying(DIALOGUE_SCRIPTED_LINE_1);
    });
    return button == pDialogueWindow->vButtons.end() ? std::string() : (*button)->id;
}

inline void choose(EngineController &game, int expectedEvent) {
    ASSERT_EQ(pNPCStats->pNPCData[npcId].dialogue_1_evt_id, expectedEvent);
    const auto context = makeMM8NpcTopicContext(pNPCStats->pNPCData[npcId], 0);
    ASSERT_TRUE(context);
    ASSERT_TRUE(context->mm8NpcTopic);
    EXPECT_EQ(context->mm8NpcTopic->nativeNpcId, npcId);
    EXPECT_EQ(context->mm8NpcTopic->surface, MM8NpcTopicSurface::HOUSE);
    EXPECT_EQ(context->mm8NpcTopic->surfaceHouseId, 418);
    EXPECT_EQ(context->mm8NpcTopic->loadedMapId, 35);
    ASSERT_TRUE(isCurrentMM8NpcTopicContext(*context));
    const auto id = topicButton();
    ASSERT_FALSE(id.empty());
    game.pressGuiButton(id);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
}

inline void openInitial(EngineController &game) {
    enterHouse(game);
    choose(game, bootstrapEvent); // Actual original69 authors71; no direct NPC field assignment.
    game.goToGame();
    enterHouse(game);
    ASSERT_EQ(pNPCStats->pNPCData[npcId].dialogue_1_evt_id, initialEvent);
    EXPECT_TRUE(pParty->_questBits[activeQuest]);
}

inline void initializeNative(std::span<const size_t> occupied = order) {
    initializePromotionSubjects(occupied); // Explicit native progression/occupancy fixtures, not quest acquisition.
    for (size_t slot = 0; slot < order.size(); ++slot) {
        auto &body = pParty->pCharacters.rosterAt(order[slot]);
        body.classType = slot % 2 == 0 ? CLASS_MM8_MINOTAUR : CLASS_MM8_NECROMANCER;
        body._achievedAwardsBits.reset(promotedAward);
        body._achievedAwardsBits.reset(minotaurHonoraryAward);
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
    EXPECT_EQ(body._achievedAwardsBits[minotaurHonoraryAward], honoraryResult);
    EXPECT_EQ(body.health, before.body.health);
    EXPECT_EQ(body.mana, before.body.mana);
    EXPECT_EQ(body.uBirthYear, before.body.uBirthYear);
    EXPECT_EQ(body.uSkillPoints, before.body.uSkillPoints);
    EXPECT_EQ(body.uCurrentFace, before.body.uCurrentFace);
    EXPECT_EQ(body.uVoiceID, before.body.uVoiceID);
    EXPECT_EQ(body.uPrevFace, before.body.uPrevFace);
    EXPECT_EQ(body.uPrevVoiceID, before.body.uPrevVoiceID);
    EXPECT_EQ(body.pActiveSkills, before.body.pActiveSkills);
    EXPECT_EQ(body.mm8ActiveSkills, before.body.mm8ActiveSkills);
    EXPECT_EQ(body.mm8KnownSpells, before.body.mm8KnownSpells);
}

} // namespace minotaur_test
