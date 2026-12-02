#pragma once

#include <algorithm>
#include <array>
#include <bit>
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

namespace lich_test {

inline constexpr int initialNpc = 74;
inline constexpr int followupNpc = 75;
inline constexpr int bootstrapEvent = 86;
inline constexpr int initialEvent = 89;
inline constexpr int followupEvent = 738;
inline constexpr QuestBit activeQuest = static_cast<QuestBit>(82);
inline constexpr ItemId questItem = static_cast<ItemId>(611);
inline constexpr ItemId jar = static_cast<ItemId>(628);
inline constexpr AwardId promotedAward = static_cast<AwardId>(34);
inline constexpr AwardId lichHonoraryAward = static_cast<AwardId>(35);
inline constexpr std::array<size_t, 5> order = {7, 0, 49, 12, 28};

inline mm8::ClassFormIdentity base() { return {4, mm8::ClassFormRef{"test.lich:base", 3}}; }
inline mm8::ClassFormIdentity promoted() { return {1, mm8::ClassFormRef{"test.lich:promoted", 3}}; }
inline mm8::ClassFormIdentity honorary() { return {4, mm8::ClassFormRef{"test.lich:honorary", 3}}; }
inline mm8::ClassFormIdentity unbound() { return {4, mm8::ClassFormRef{"test.lich:unbound", 3}}; }

inline mm8::PromotionQuestScope scope(int event) {
    mm8::PromotionQuestScope result;
    result.eventId = event;
    const bool followup = event == followupEvent;
    result.nativeNpcId = followup ? followupNpc : initialNpc;
    result.surfaceHouseId = result.npcHouseId = followup ? 360 : 355;
    result.loadedMapId = 6;
    result.topicSlot = followup ? 2 : 0;
    result.mapFilename = "out06.odm";
    return result;
}

inline std::unique_ptr<MM8SessionResourceBundle> provider() {
    const auto &native = engine->_mm8SessionResources->view();
    if (!native.classForms)
        throw Exception("Lich fixture requires selected immutable class resources");
    mm8::ClassFormDefinition source{base(), native.classForms->resolve(4).rules};
    source.rules.name = "Lich-route source";
    source.promotions.push_back({promoted()});
    mm8::ClassFormDefinition target{promoted(), native.classForms->resolve(1).rules};
    target.rules.name = "Lich-route promoted";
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

inline void enterHouse(EngineController &game, bool followup = false) {
    const int npcId = followup ? followupNpc : initialNpc;
    const HouseId house = static_cast<HouseId>(followup ? 360 : 355);
    const int door = followup ? 23 : 13;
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
    ASSERT_TRUE(entered) << "No actual native outdoor face opened the Lich promotion house";
    const auto npc = std::ranges::find(houseNpcs, &pNPCStats->pNPCData[npcId], &HouseNpcDesc::npc);
    ASSERT_NE(npc, houseNpcs.end());
    const int index = static_cast<int>(npc - houseNpcs.begin());
    if (currentHouseNpc != index) {
        game.pressGuiButton(fmt::format("House_Npc{}", index));
        game.tick();
    }
    ASSERT_EQ(houseNpcs.at(currentHouseNpc).npc, &pNPCStats->pNPCData[npcId]);
}

inline std::string topicButton(bool followup = false) {
    if (!pDialogueWindow)
        return {};
    const auto button = std::ranges::find_if(pDialogueWindow->vButtons, [&](const GUIButton *candidate) {
        return candidate->msg == UIMSG_SelectHouseNPCDialogueOption &&
            candidate->msg_param == std::to_underlying(followup ? DIALOGUE_SCRIPTED_LINE_3 : DIALOGUE_SCRIPTED_LINE_1);
    });
    return button == pDialogueWindow->vButtons.end() ? std::string() : (*button)->id;
}

inline void choose(EngineController &game, int expectedEvent) {
    const bool followup = expectedEvent == followupEvent;
    const int npcId = followup ? followupNpc : initialNpc;
    const auto &npc = pNPCStats->pNPCData[npcId];
    ASSERT_EQ(followup ? npc.dialogue_3_evt_id : npc.dialogue_1_evt_id, expectedEvent);
    const auto context = makeMM8NpcTopicContext(npc, followup ? 2 : 0);
    ASSERT_TRUE(context);
    ASSERT_TRUE(context->mm8NpcTopic);
    EXPECT_EQ(context->mm8NpcTopic->nativeNpcId, npcId);
    EXPECT_EQ(context->mm8NpcTopic->surface, MM8NpcTopicSurface::HOUSE);
    EXPECT_EQ(context->mm8NpcTopic->surfaceHouseId, followup ? 360 : 355);
    EXPECT_EQ(context->mm8NpcTopic->npcHouseId, followup ? 360 : 355);
    EXPECT_EQ(context->mm8NpcTopic->loadedMapId, 6);
    EXPECT_EQ(context->mm8NpcTopic->topicSlot, followup ? 2 : 0);
    EXPECT_EQ(context->mm8NpcTopic->expectedEventId, expectedEvent);
    ASSERT_TRUE(isCurrentMM8NpcTopicContext(*context));
    const auto id = topicButton(followup);
    ASSERT_FALSE(id.empty());
    game.pressGuiButton(id);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
}

inline void openInitial(EngineController &game) {
    enterHouse(game);
    choose(game, bootstrapEvent); // Actual original86 authors89 and exits; no direct NPC field assignment.
    game.goToGame();
    enterHouse(game);
    ASSERT_EQ(pNPCStats->pNPCData[initialNpc].dialogue_1_evt_id, initialEvent);
    EXPECT_TRUE(pParty->_questBits[activeQuest]);
}

inline void initializeNative(std::span<const size_t> occupied = order) {
    initializePromotionSubjects(occupied); // Explicit native progression/occupancy fixtures, not quest acquisition.
    for (size_t slot = 0; slot < order.size(); ++slot) {
        auto &body = pParty->pCharacters.rosterAt(order[slot]);
        body.classType = slot % 2 == 0 ? CLASS_MM8_NECROMANCER : CLASS_MM8_CLERIC;
        body.uCurrentFace = slot == 2 ? 1 : 0;
        body.uVoiceID = slot == 2 ? 0 : 1;
        body.uSex = slot == 2 ? SEX_FEMALE : SEX_MALE;
        body.uPrevFace = 4;
        body.uPrevVoiceID = 5;
        body.sResFireBase = 3;
        body.sResAirBase = 20;
        body.sResWaterBase = mm8::resistanceStorage(65535);
        body.sResEarthBase = mm8::resistanceStorage(32768);
        body.sResMindBase = 7;
        body.sResBodyBase = 8;
        if (const auto occupiedSlot = pParty->pCharacters.activeIndexForRoster(order[slot]))
            GameUI_ReloadPlayerPortraits(*occupiedSlot, body.uCurrentFace);
        body._achievedAwardsBits.reset(promotedAward);
        body._achievedAwardsBits.reset(lichHonoraryAward);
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
    EXPECT_EQ(body._achievedAwardsBits[lichHonoraryAward], honoraryResult);
    EXPECT_EQ(body.health, before.body.health);
    EXPECT_EQ(body.mana, before.body.mana);
    EXPECT_EQ(body.uBirthYear, before.body.uBirthYear);
    EXPECT_EQ(body.uSkillPoints, before.body.uSkillPoints);
    const bool nativeLich = !before.identity.form && before.identity.nativeShadow == 0 && identity == mm8::ClassFormIdentity{1, std::nullopt};
    Character appearance = before.body;
    if (nativeLich) {
        appearance.uPrevFace = before.body.uCurrentFace;
        appearance.uPrevVoiceID = before.body.uVoiceID;
        appearance.uSex = engine->_mm8SessionResources->view().portraits.sexes[before.body.uCurrentFace];
        appearance.uCurrentFace = appearance.uSex == SEX_FEMALE ? 27 : 26;
        appearance.uVoiceID = appearance.uCurrentFace;
        for (auto field : {&Character::sResFireBase, &Character::sResAirBase, &Character::sResWaterBase, &Character::sResEarthBase})
            appearance.*field = std::bit_cast<int16_t>(std::max<uint16_t>(20, std::bit_cast<uint16_t>(before.body.*field)));
        appearance.sResMindBase = appearance.sResBodyBase = mm8::resistanceStorage(65000);
    }
    EXPECT_EQ(body.uCurrentFace, appearance.uCurrentFace);
    EXPECT_EQ(body.uVoiceID, appearance.uVoiceID);
    EXPECT_EQ(body.uPrevFace, appearance.uPrevFace);
    EXPECT_EQ(body.uPrevVoiceID, appearance.uPrevVoiceID);
    EXPECT_EQ(body._stats, before.body._stats);
    EXPECT_EQ(body._statBonuses, before.body._statBonuses);
    for (Condition condition : allConditions())
        EXPECT_EQ(body.conditions.get(condition), before.body.conditions.get(condition));
    for (const auto &binding : mm8::resistanceStorageBindings()) {
        EXPECT_EQ(body.*binding.base, appearance.*binding.base);
        EXPECT_EQ(body.*binding.bonus, before.body.*binding.bonus);
    }
    EXPECT_EQ(body.pActiveSkills, before.body.pActiveSkills);
    EXPECT_EQ(body.mm8ActiveSkills, before.body.mm8ActiveSkills);
    EXPECT_EQ(body.mm8KnownSpells, before.body.mm8KnownSpells);
}

} // namespace lich_test
