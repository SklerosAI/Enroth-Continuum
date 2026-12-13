#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <numbers>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "MM8ClassPackTestHelpers.h"
#include "MM8ScopedPromotionTestHelpers.h"

#include "Engine/Graphics/Outdoor.h"
#include "Engine/Objects/Decoration.h"
#include "GUI/UI/UIDialogue.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8QuestMutationSource.h"
#include "Engine/MM8/MM8Resistance.h"
#include "Engine/Resources/EngineFileSystem.h"

namespace dark_elf_test {

inline constexpr int initialNpc = 55;
inline constexpr int followupNpc = 52;
inline constexpr int initialEvent = 25;
inline constexpr int followupEvent = 733;
inline constexpr int postEvent = 38;
inline constexpr QuestBit activeQuest = static_cast<QuestBit>(39);
inline constexpr QuestBit completionQuest = static_cast<QuestBit>(40);
inline constexpr QuestBit rescueQuest = static_cast<QuestBit>(430);
inline constexpr ItemId rescueItem = static_cast<ItemId>(339);
inline constexpr AwardId promotedAward = static_cast<AwardId>(19);
inline constexpr AwardId darkElfHonoraryAward = static_cast<AwardId>(20);
inline constexpr auto order = promotionRosterOrder;

inline mm8::ClassFormIdentity base() { return {4, mm8::ClassFormRef{"test.darkelf:base", 3}}; }
inline mm8::ClassFormIdentity promoted() { return {5, mm8::ClassFormRef{"test.darkelf:promoted", 3}}; }
inline mm8::ClassFormIdentity honorary() { return {4, mm8::ClassFormRef{"test.darkelf:honorary", 3}}; }
inline mm8::ClassFormIdentity unbound() { return {4, mm8::ClassFormRef{"test.darkelf:unbound", 3}}; }

inline bool repairedRescueOrder() {
    return mm8::promotionQuestFamilyProfile(mm8::PromotionQuestFamily::DARK_ELF, &engine->_globalEventMap).cauriRescueOrder;
}

inline mm8::PromotionQuestScope scope(int event) {
    if (event == initialEvent)
        return {GameTitle::MM8, EVT_SOURCE_GLOBAL, event, initialNpc, MM8NpcTopicSurface::STREET, 0,
            repairedRescueOrder() ? 304 : 0,
            7, 1, "out07.odm"};
    return {GameTitle::MM8, EVT_SOURCE_GLOBAL, event, followupNpc, MM8NpcTopicSurface::HOUSE, 304, 304, 3, 2, "out03.odm"};
}

inline std::unique_ptr<MM8SessionResourceBundle> provider() {
    const auto &native = engine->_mm8SessionResources->view();
    if (!native.classForms)
        throw Exception("Dark Elf fixture requires selected immutable class resources");
    mm8::ClassFormDefinition source{base(), native.classForms->resolve(4).rules};
    source.rules.name = "Dark Elf-route source";
    source.promotions.push_back({promoted()});
    mm8::ClassFormDefinition target{promoted(), native.classForms->resolve(5).rules};
    target.rules.name = "Dark Elf-route promoted";
    target.rules.hpBase = target.rules.hpPerLevel = 1;
    target.rules.spBase = target.rules.spPerLevel = 0;
    target.rules.manaAttribute = mm8::ManaAttribute::None;
    mm8::ClassFormDefinition other{honorary(), native.classForms->resolve(4).rules};
    mm8::ClassFormDefinition unknown{unbound(), native.classForms->resolve(4).rules};
    const std::array forms = {source, target, other, unknown};
    const mm8::ClassFormCatalog catalog(GameTitle::MM8, copyProfileNativeClasses(*native.classForms), forms);
    std::vector<mm8::PromotionQuestBindingDefinition> bindings;
    const auto &profile = mm8::promotionQuestFamilyProfile(mm8::PromotionQuestFamily::DARK_ELF, &engine->_globalEventMap);
    for (const auto &route : {profile.initial, profile.followup}) {
        for (const auto &site : route.sites) {
            mm8::PromotionQuestBindingDefinition binding;
            binding.scope = {GameTitle::MM8, EVT_SOURCE_GLOBAL, route.eventId, site.nativeNpcId, site.surface,
                site.surfaceHouseId, site.npcHouseId, site.loadedMapId, site.topicSlot, std::string(site.mapFilename)};
            binding.participants = {
                {base(), mm8::PromotionQuestRole::PROMOTION_QUEST_ROLE_PROMOTE, promoted()},
                {promoted(), mm8::PromotionQuestRole::PROMOTION_QUEST_ROLE_HONORARY, std::nullopt},
                {honorary(), mm8::PromotionQuestRole::PROMOTION_QUEST_ROLE_HONORARY, std::nullopt},
            };
            bindings.push_back(std::move(binding));
        }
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

inline void initializeNative(std::span<const size_t> occupied = order) {
    initializePromotionSubjects(occupied); // Explicit progression/occupancy fixtures, not quest acquisition.
    for (size_t slot = 0; slot < order.size(); ++slot) {
        auto &body = pParty->pCharacters.rosterAt(order[slot]);
        body.classType = slot % 2 == 0 ? CLASS_MM8_DARK_ELF : CLASS_MM8_NECROMANCER;
        body._achievedAwardsBits.reset(promotedAward);
        body._achievedAwardsBits.reset(darkElfHonoraryAward);
    }
    pParty->_questBits.set(activeQuest);
    pParty->_questBits.reset(completionQuest);
    pParty->_questBits.reset(rescueQuest);
}

inline int countItems(ItemId id = rescueItem) {
    int count = pParty->pPickedItem.itemId == id;
    for (const auto &body : pParty->pCharacters)
        for (const auto item : body.inventory.entries())
            count += item->itemId == id;
    return count;
}

inline void rescue(EngineController &game, bool carriesItem = true) {
    game.goToGame();
    const MapId map = pMapTable->GetMapInfo("out07.odm");
    game.teleportTo(map, Vec3f(0, 0, 1000), 0);
    game.goToGame();
    const auto decoration = std::ranges::find(pLevelDecorations, 132, &LevelDecoration::uEventID);
    ASSERT_NE(decoration, pLevelDecorations.end());
    const size_t index = decoration - pLevelDecorations.begin();
    const Vec3f position = decoration->vPosition;
    if (carriesItem && countItems() == 0)
        ASSERT_TRUE(mm8::addItemById(&pParty->pCharacters.front().inventory, rescueItem));
    const int before = countItems();
    ASSERT_EQ(before, carriesItem ? 1 : 0);
    for (const Vec2f delta : {Vec2f(180, 0), Vec2f(-180, 0), Vec2f(0, 180), Vec2f(0, -180)}) {
        const int yaw = std::lround(std::atan2(-delta.y, -delta.x) * 180 / std::numbers::pi);
        for (int pitch : {-20, 0, 20}) {
            game.teleportTo(map, position + Vec3f(delta.x, delta.y, 1), yaw, pitch);
            try {
                game.pointMouseAtDecoration(index);
            } catch (const Exception &) {
                continue; // A bounded alternative approaches the same actual decoration; no event/NPC edits.
            }
            game.pressAndReleaseButton(BUTTON_LEFT);
            game.tick();
            if (!carriesItem) {
                EXPECT_EQ(current_screen_type, SCREEN_GAME);
                EXPECT_FALSE(pParty->_questBits[completionQuest]);
                EXPECT_FALSE(pParty->_questBits[rescueQuest]);
                return;
            }
            if (current_screen_type == SCREEN_NPC_DIALOGUE && speakingNpcId == initialNpc) {
                EXPECT_EQ(countItems(), 0);
                EXPECT_TRUE(pParty->_questBits[completionQuest]);
                EXPECT_EQ(pParty->_questBits[rescueQuest], !repairedRescueOrder());
                EXPECT_EQ(pNPCStats->pNPCData[initialNpc].house, static_cast<HouseId>(repairedRescueOrder() ? 304 : 0));
                return;
            }
            if (current_screen_type != SCREEN_GAME)
                game.goToGame();
        }
    }
    FAIL() << "No visible authored rescue decoration accepted actual mouse input";
}

inline void enterFollowup(EngineController &game) {
    const HouseId house = static_cast<HouseId>(304);
    pack_test::enterOutdoorHouse(game, "out03.odm", house);
    ASSERT_EQ(engine->_localEventMap.instruction(45, 0).opcode, EVENT_SpeakInHouse);
    ASSERT_EQ(engine->_localEventMap.instruction(45, 0).data.house_id, house);
    const auto npc = std::ranges::find(houseNpcs, &pNPCStats->pNPCData[followupNpc], &HouseNpcDesc::npc);
    ASSERT_NE(npc, houseNpcs.end());
    const int index = static_cast<int>(npc - houseNpcs.begin());
    if (currentHouseNpc != index) {
        game.pressGuiButton(fmt::format("House_Npc{}", index));
        game.tick();
    }
    ASSERT_EQ(houseNpcs.at(currentHouseNpc).npc, &pNPCStats->pNPCData[followupNpc]);
}

inline std::string topicButton(bool street) {
    if (!pDialogueWindow)
        return {};
    const auto button = std::ranges::find_if(pDialogueWindow->vButtons, [street](const GUIButton *candidate) {
        return candidate->msg == (street ? UIMSG_SelectNPCDialogueOption : UIMSG_SelectHouseNPCDialogueOption) &&
            candidate->msg_param == std::to_underlying(street ? DIALOGUE_SCRIPTED_LINE_2 : DIALOGUE_SCRIPTED_LINE_3);
    });
    return button == pDialogueWindow->vButtons.end() ? std::string() : (*button)->id;
}

inline void choose(EngineController &game, int expectedEvent) {
    const bool street = expectedEvent != followupEvent;
    const int npc = street ? initialNpc : followupNpc;
    const int column = street ? 1 : 2;
    ASSERT_EQ(street ? pNPCStats->pNPCData[npc].dialogue_2_evt_id : pNPCStats->pNPCData[npc].dialogue_3_evt_id, expectedEvent);
    const auto context = makeMM8NpcTopicContext(pNPCStats->pNPCData[npc], column);
    ASSERT_TRUE(context);
    ASSERT_TRUE(isCurrentMM8NpcTopicContext(*context));
    EXPECT_EQ(context->mm8NpcTopic->surface, street ? MM8NpcTopicSurface::STREET : MM8NpcTopicSurface::HOUSE);
    EXPECT_EQ(context->mm8NpcTopic->surfaceHouseId, street ? 0 : 304);
    EXPECT_EQ(context->mm8NpcTopic->npcHouseId, std::to_underlying(pNPCStats->pNPCData[npc].house));
    if (expectedEvent == initialEvent)
        EXPECT_EQ(context->mm8NpcTopic->npcHouseId, repairedRescueOrder() ? 304 : 0);
    const auto window = pDialogueWindow.get();
    const uint64_t epoch = currentMM8NpcConversationGeneration();
    const auto id = topicButton(street);
    ASSERT_FALSE(id.empty());
    game.pressGuiButton(id);
    game.tick(2);
    ASSERT_EQ(current_screen_type, street ? SCREEN_NPC_DIALOGUE : SCREEN_HOUSE);
    // A refusal can retain the initial topic/house. Successful initial publication restores native house0.
    if (expectedEvent == initialEvent && pNPCStats->pNPCData[initialNpc].dialogue_2_evt_id == postEvent)
        EXPECT_EQ(pNPCStats->pNPCData[initialNpc].house, static_cast<HouseId>(0));
    if (street) {
        EXPECT_EQ(pDialogueWindow.get(), window);
        EXPECT_EQ(currentMM8NpcConversationGeneration(), epoch);
    }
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
    EXPECT_EQ(body._achievedAwardsBits[darkElfHonoraryAward], honoraryResult);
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

} // namespace dark_elf_test
