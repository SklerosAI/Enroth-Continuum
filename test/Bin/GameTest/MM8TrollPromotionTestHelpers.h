#pragma once

#include <array>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "MM8ClassPackTestHelpers.h"
#include "MM8ScopedPromotionTestHelpers.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8QuestMutationSource.h"
#include "Engine/MM8/MM8Resistance.h"

namespace troll_test {

inline constexpr int initialNpc = 56;
inline constexpr int followupNpc = 80;
inline constexpr HouseId house = static_cast<HouseId>(339);
inline constexpr int initialEvent = 36;
inline constexpr int followupEvent = 734;
inline constexpr int postEvent = 612;
inline constexpr QuestBit activeQuest = static_cast<QuestBit>(68);
inline constexpr QuestBit visibleQuest = static_cast<QuestBit>(69);
inline constexpr QuestBit recruitQuest = static_cast<QuestBit>(412);
inline constexpr AwardId promotedAward = static_cast<AwardId>(21);
inline constexpr AwardId trollHonoraryAward = static_cast<AwardId>(22);
inline constexpr std::array<size_t, 5> order = {7, 0, 49, 11, 28}; // Native recruit12 stays inactive.

inline mm8::ClassFormIdentity base() { return {4, mm8::ClassFormRef{"test.troll:base", 3}}; }
inline mm8::ClassFormIdentity promoted() { return {5, mm8::ClassFormRef{"test.troll:promoted", 3}}; }
inline mm8::ClassFormIdentity honorary() { return {6, mm8::ClassFormRef{"test.troll:honorary", 3}}; }
inline mm8::ClassFormIdentity unbound() { return {6, mm8::ClassFormRef{"test.troll:unbound", 3}}; }

inline mm8::PromotionQuestScope scope(int event) {
    mm8::PromotionQuestScope value;
    value.eventId = event;
    value.nativeNpcId = event == followupEvent ? followupNpc : initialNpc;
    value.surfaceHouseId = value.npcHouseId = std::to_underlying(house);
    value.loadedMapId = 4;
    value.topicSlot = event == followupEvent ? 0 : 1;
    value.mapFilename = "out04.odm";
    return value;
}

inline std::unique_ptr<MM8SessionResourceBundle> provider() {
    const auto &native = engine->_mm8SessionResources->view();
    if (!native.classForms)
        throw Exception("Troll fixture requires selected class resources");
    mm8::ClassFormDefinition source{base(), native.classForms->resolve(4).rules};
    source.rules.name = "Troll-route source";
    source.promotions.push_back({promoted()});
    mm8::ClassFormDefinition target{promoted(), native.classForms->resolve(5).rules};
    target.rules.name = "Troll-route promoted";
    target.rules.hpBase = target.rules.hpPerLevel = 1;
    target.rules.spBase = target.rules.spPerLevel = 0;
    target.rules.manaAttribute = mm8::ManaAttribute::None;
    mm8::ClassFormDefinition other{honorary(), native.classForms->resolve(6).rules};
    mm8::ClassFormDefinition unknown{unbound(), native.classForms->resolve(6).rules};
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

inline void selectNpc(EngineController &game, bool followup) {
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    ASSERT_NE(window_SpeakInHouse, nullptr);
    ASSERT_EQ(window_SpeakInHouse->houseId(), house);
    const int id = followup ? followupNpc : initialNpc;
    const auto npc = std::ranges::find(houseNpcs, &pNPCStats->pNPCData[id], &HouseNpcDesc::npc);
    ASSERT_NE(npc, houseNpcs.end());
    const int index = static_cast<int>(npc - houseNpcs.begin());
    if (currentHouseNpc != index) {
        // Selecting a resident removes the room's portrait buttons. Return through actual Back input first.
        for (int back = 0; currentHouseNpc >= 0 && back < 2; ++back) {
            game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
            game.tick();
            ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
        }
        ASSERT_EQ(currentHouseNpc, -1);
        game.pressGuiButton(fmt::format("House_Npc{}", index));
        game.tick();
    }
    ASSERT_EQ(houseNpcs.at(currentHouseNpc).npc, &pNPCStats->pNPCData[id]);
}

inline void enterHouse(EngineController &game, bool followup = false) {
    pack_test::enterOutdoorHouse(game, "out04.odm", house);
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out04.odm"));
    ASSERT_EQ(engine->_localEventMap.instruction(27, 0).opcode, EVENT_SpeakInHouse);
    ASSERT_EQ(engine->_localEventMap.instruction(27, 0).data.house_id, house);
    selectNpc(game, followup);
}

inline std::string topicButton(bool followup = false) {
    if (!pDialogueWindow)
        return {};
    const int slot = followup ? 0 : 1;
    const auto found = std::ranges::find_if(pDialogueWindow->vButtons, [slot](const GUIButton *button) {
        return button->msg == UIMSG_SelectHouseNPCDialogueOption &&
            button->msg_param == std::to_underlying(DIALOGUE_SCRIPTED_LINE_1) + slot;
    });
    return found == pDialogueWindow->vButtons.end() ? std::string() : (*found)->id;
}

inline void choose(EngineController &game, int event) {
    const bool followup = event == followupEvent;
    const int npc = followup ? followupNpc : initialNpc;
    const int slot = followup ? 0 : 1;
    ASSERT_EQ(followup ? pNPCStats->pNPCData[npc].dialogue_1_evt_id : pNPCStats->pNPCData[npc].dialogue_2_evt_id, event);
    const auto context = makeMM8NpcTopicContext(pNPCStats->pNPCData[npc], slot);
    ASSERT_TRUE(context);
    ASSERT_TRUE(context->mm8NpcTopic);
    EXPECT_EQ(context->mm8NpcTopic->nativeNpcId, npc);
    EXPECT_EQ(context->mm8NpcTopic->topicSlot, slot);
    EXPECT_EQ(context->mm8NpcTopic->surface, MM8NpcTopicSurface::HOUSE);
    EXPECT_EQ(context->mm8NpcTopic->surfaceHouseId, 339);
    EXPECT_EQ(context->mm8NpcTopic->loadedMapId, 4);
    ASSERT_TRUE(isCurrentMM8NpcTopicContext(*context));
    const auto id = topicButton(followup);
    ASSERT_FALSE(id.empty());
    game.pressGuiButton(id);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
}

inline void initializeNative(std::span<const size_t> occupied = order) {
    for (size_t slot = 0; slot < order.size(); ++slot) {
        auto &body = pParty->pCharacters.rosterAt(order[slot]);
        ASSERT_FALSE(body.mm8ClassForm);
        body.classType = slot % 2 == 0 ? CLASS_MM8_TROLL : CLASS_MM8_NECROMANCER;
        body.conditions.resetAll();
        body.pCharacterBuffs.fill(SpellBuff{});
        body.mm8CharacterBuffs.fill(SpellBuff{});
        body.inventory.clear();
        body.uLevel = 10;
        body.experience = 1000 + 100 * slot;
        body.uSkillPoints = 37 + slot;
        body.health = 17 + slot;
        body.mana = 7;
        body.uBirthYear = 1150;
        body.setSkillValue(SKILL_FIRE, CombinedSkillValue(63, MASTERY_GRANDMASTER));
        body.setSkillValue(SKILL_REGENERATION, CombinedSkillValue::none());
        body.setSpellKnown(*mm8::engineSpell(2), true);
        body._achievedAwardsBits.reset(promotedAward);
        body._achievedAwardsBits.reset(trollHonoraryAward);
    }
    pParty->pCharacters.setActiveRosterIds(occupied);
    pParty->setActiveCharacterIndex(0);
    pParty->_questBits.set(activeQuest);
    pParty->_questBits.set(visibleQuest);
    for (size_t slot = 0; slot < occupied.size(); ++slot)
        GameUI_ReloadPlayerPortraits(slot, pParty->pCharacters[slot].uCurrentFace);
}

struct Subject { Character body; mm8::ClassFormIdentity identity; };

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
    EXPECT_EQ(body._achievedAwardsBits[trollHonoraryAward], honoraryResult);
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
    EXPECT_EQ(body.pActiveSkills, before.body.pActiveSkills);
    EXPECT_EQ(body.mm8ActiveSkills, before.body.mm8ActiveSkills);
    EXPECT_EQ(body.mm8KnownSpells, before.body.mm8KnownSpells);
    EXPECT_TRUE(mm8::sameQuestInventorySource(body.inventory, before.body.inventory));
    for (const auto &binding : mm8::resistanceStorageBindings()) {
        EXPECT_EQ(body.*binding.base, before.body.*binding.base);
        EXPECT_EQ(body.*binding.bonus, before.body.*binding.bonus);
    }
}

} // namespace troll_test
