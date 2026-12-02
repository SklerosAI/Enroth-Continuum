#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Application/GameConfig.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIDialogues.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/NPCTopics.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UIGame.h"

#include "Utility/Exception.h"
#include "Utility/ScopeGuard.h"

// Minimal native identities for an owned-script input control. Quest acquisition and progression below are explicit
// fixtures. The actual map/house/NPC/topic and complete native EVT program are never replaced or patched by this test.
static constexpr int promotionNpc = 19;
static constexpr int relocatedPromotionNpc = 65;
static constexpr HouseId promotionHouse = static_cast<HouseId>(179);
static constexpr int promotionDoorEvent = 201;
static constexpr int initialPromotionTopic = 58;
static constexpr int recurringPromotionTopic = 735;
static constexpr QuestBit activePromotionQuest = static_cast<QuestBit>(70);
static constexpr QuestBit visiblePromotionTopic = static_cast<QuestBit>(73);
static constexpr AwardId promotionAward = static_cast<AwardId>(23);
static constexpr AwardId honoraryAward = static_cast<AwardId>(24);
static constexpr ItemId promotionItem = static_cast<ItemId>(539);
static constexpr std::array<size_t, 5> promotionRosterOrder = {7, 0, 49, 12, 28};

static void createNativePromotionHero(EngineController &game) {
    game.goToMainMenu();
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_A);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    game.pressGuiButton("PartyCreation_Skill0");
    game.tick();
    game.pressGuiButton("PartyCreation_Skill1");
    game.tick();
    while (CharacterCreation_GetUnspentAttributePointCount() > 0) {
        const int before = CharacterCreation_GetUnspentAttributePointCount();
        for (Attribute stat : allStatAttributes()) {
            game.pressGuiButton(fmt::format("PartyCreation_Plus{}", std::to_underlying(stat)));
            game.tick();
            if (CharacterCreation_GetUnspentAttributePointCount() < before)
                break;
        }
        ASSERT_LT(CharacterCreation_GetUnspentAttributePointCount(), before);
    }
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.tick(11); // Finish the authored starting-guard arrival before entering a later native conversation.
    game.goToGame();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_EQ(pParty->pCharacters.rosterSize(), 50u);
}

static void initializePromotionSubjects(std::span<const size_t> occupied) {
    // Fixture only: choose occupied native identities and historical progression. No custom character/class provider.
    // In particular an unoccupied native storage0 is NOT a substitute for the first occupied native identity7.
    for (size_t slot = 0; slot < promotionRosterOrder.size(); ++slot) {
        auto &character = pParty->pCharacters.rosterAt(promotionRosterOrder[slot]);
        ASSERT_FALSE(character.mm8ClassForm);
        character.classType = slot % 2 == 0 ? CLASS_MM8_KNIGHT : CLASS_MM8_NECROMANCER;
        character.conditions.resetAll();
        character.pCharacterBuffs.fill(SpellBuff{});
        character.mm8CharacterBuffs.fill(SpellBuff{});
        character.inventory.clear();
        character.uLevel = 10;
        character.experience = 1000 + 100 * slot;
        character.uSkillPoints = 37 + slot;
        character.health = 17 + slot;
        character.mana = slot % 2 == 0 ? 0 : 7;
        character.uBirthYear = 1150;
        character.setSkillValue(SKILL_FIRE, CombinedSkillValue(63, MASTERY_GRANDMASTER));
        character.setSkillValue(SKILL_REGENERATION, CombinedSkillValue::none());
        character.setSpellKnown(*mm8::engineSpell(2), true);
        character._achievedAwardsBits.reset(promotionAward);
        character._achievedAwardsBits.reset(honoraryAward);
    }
    pParty->pCharacters.setActiveRosterIds(occupied);
    pParty->setActiveCharacterIndex(0);
    pParty->_questBits.set(activePromotionQuest);
    pParty->_questBits.set(visiblePromotionTopic);
    pParty->_questBits.reset(static_cast<QuestBit>(21)); // Keep the initial authored promoter placement.
    pParty->_questBits.reset(static_cast<QuestBit>(22));
    for (size_t slot = 0; slot < pParty->pCharacters.size(); ++slot)
        GameUI_ReloadPlayerPortraits(slot, pParty->pCharacters[slot].uCurrentFace);
}

static void givePromotionItem() {
    ASSERT_FALSE(pParty->pCharacters.empty());
    const auto item = mm8::addItemById(&pParty->pCharacters.back().inventory, promotionItem);
    ASSERT_TRUE(item);
}

static int countPromotionItems() {
    int count = pParty->pPickedItem.itemId == promotionItem;
    for (const auto &character : pParty->pCharacters)
        for (const auto item : character.inventory.entries())
            count += item->itemId == promotionItem;
    return count;
}

static void enterAuthoredPromotionHouse(EngineController &game) {
    game.goToGame();
    game.teleportTo(pMapTable->GetMapInfo("d16.blv"), Vec3f(0, 0, 1000), 0);
    game.goToGame();
    ASSERT_EQ(uCurrentlyLoadedLevelType, LEVEL_INDOOR);
    ASSERT_TRUE(engine->_localEventMap.isInteractive(promotionDoorEvent));
    ASSERT_EQ(engine->_localEventMap.instruction(promotionDoorEvent, 0).opcode, EVENT_SpeakInHouse);
    ASSERT_EQ(engine->_localEventMap.instruction(promotionDoorEvent, 0).data.house_id, promotionHouse);
    bool entered = false;
    const auto correctHouse = [&] {
        return current_screen_type == SCREEN_HOUSE && window_SpeakInHouse && window_SpeakInHouse->houseId() == promotionHouse;
    };
    for (size_t faceId = 0; faceId < pIndoor->faces.size() && !entered; ++faceId) {
        const BLVFace face = pIndoor->faces[faceId];
        if (face.eventId != promotionDoorEvent || !face.Clickable() || (face.attributes & FACE_EVENT_IS_HINT) ||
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
    ASSERT_EQ(pNPCStats->pNPCData[promotionNpc].house, promotionHouse);
    const auto npc = std::ranges::find(houseNpcs, &pNPCStats->pNPCData[promotionNpc], &HouseNpcDesc::npc);
    ASSERT_NE(npc, houseNpcs.end());
    const int index = static_cast<int>(npc - houseNpcs.begin());
    if (currentHouseNpc != index) {
        game.pressGuiButton(fmt::format("House_Npc{}", index));
        game.tick();
    }
    ASSERT_GE(currentHouseNpc, 0);
    ASSERT_EQ(houseNpcs.at(currentHouseNpc).npc, &pNPCStats->pNPCData[promotionNpc]);
    ASSERT_EQ(window_SpeakInHouse->houseId(), promotionHouse);
}

static std::string promotionChoiceButton() {
    if (!pDialogueWindow)
        return {};
    for (const auto *button : pDialogueWindow->vButtons)
        if (button->msg == UIMSG_SelectHouseNPCDialogueOption && button->msg_param == std::to_underlying(DIALOGUE_SCRIPTED_LINE_3))
            return button->id;
    return {};
}

static void pressPromotionChoice(EngineController &game, int expectedEvent) {
    ASSERT_EQ(pNPCStats->pNPCData[promotionNpc].dialogue_3_evt_id, expectedEvent);
    const auto context = makeMM8NpcTopicContext(pNPCStats->pNPCData[promotionNpc], 2);
    ASSERT_TRUE(context);
    ASSERT_TRUE(context->mm8NpcTopic);
    EXPECT_EQ(context->mm8NpcTopic->nativeNpcId, promotionNpc);
    EXPECT_EQ(context->mm8NpcTopic->surface, MM8NpcTopicSurface::HOUSE);
    EXPECT_EQ(context->mm8NpcTopic->surfaceHouseId, std::to_underlying(promotionHouse));
    EXPECT_EQ(context->mm8NpcTopic->npcHouseId, std::to_underlying(promotionHouse));
    EXPECT_EQ(context->mm8NpcTopic->loadedMapId, 27);
    EXPECT_EQ(context->mm8NpcTopic->topicSlot, 2);
    EXPECT_EQ(context->mm8NpcTopic->expectedEventId, expectedEvent);
    ASSERT_TRUE(isCurrentMM8NpcTopicContext(*context));
    const auto button = promotionChoiceButton();
    ASSERT_FALSE(button.empty());
    game.pressGuiButton(button);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
}

struct NativePromotionSubject {
    Class classType;
    int health;
    int mana;
    uint64_t experience;
    int skillPoints;
    int birthYear;
    bool promoted;
    bool honorary;
    std::array<CombinedSkillValue, 39> learned;
    std::array<bool, 132> spells;
};

static std::vector<NativePromotionSubject> snapshotPromotionSubjects() {
    std::vector<NativePromotionSubject> result;
    for (const auto &character : pParty->pCharacters.roster()) {
        NativePromotionSubject saved{character.classType, character.health, character.mana, character.experience,
            character.uSkillPoints, character.uBirthYear, character._achievedAwardsBits[promotionAward],
            character._achievedAwardsBits[honoraryAward]};
        for (int skill = 0; skill < 39; ++skill)
            saved.learned[skill] = character.getSkillValue(*mm8::engineSkill(skill));
        for (int spell = 1; spell <= 132; ++spell)
            if (const auto engineSpell = mm8::engineSpell(spell))
                saved.spells[spell - 1] = character.knowsSpell(*engineSpell);
        result.push_back(std::move(saved));
    }
    return result;
}

static void assertPromotionSubject(size_t roster, const NativePromotionSubject &before, Class expectedClass,
    uint64_t addedExperience, bool promoted, bool honorary) {
    SCOPED_TRACE(roster);
    const auto &character = pParty->pCharacters.rosterAt(roster);
    EXPECT_FALSE(character.mm8ClassForm);
    EXPECT_EQ(character.classType, expectedClass);
    EXPECT_EQ(character.experience, before.experience + addedExperience);
    EXPECT_EQ(character._achievedAwardsBits[promotionAward], promoted);
    EXPECT_EQ(character._achievedAwardsBits[honoraryAward], honorary);
    EXPECT_EQ(character.health, before.health);
    EXPECT_EQ(character.mana, before.mana);
    EXPECT_EQ(character.uSkillPoints, before.skillPoints);
    EXPECT_EQ(character.uBirthYear, before.birthYear);
    for (int skill = 0; skill < 39; ++skill)
        EXPECT_EQ(character.getSkillValue(*mm8::engineSkill(skill)), before.learned[skill]);
    for (int spell = 1; spell <= 132; ++spell)
        if (const auto engineSpell = mm8::engineSpell(spell))
            EXPECT_EQ(character.knowsSpell(*engineSpell), before.spells[spell - 1]);
}

static void assertInitialPromotionResult(const std::vector<NativePromotionSubject> &before) {
    ASSERT_EQ(before.size(), 50u);
    for (size_t roster = 0; roster < before.size(); ++roster) {
        const bool occupied = pParty->pCharacters.activeIndexForRoster(roster).has_value();
        const bool knight = occupied && before[roster].classType == CLASS_MM8_KNIGHT;
        assertPromotionSubject(roster, before[roster], knight ? CLASS_MM8_CHAMPION : before[roster].classType,
            occupied ? (knight ? 50000 : 35000) : 0, before[roster].promoted || knight, before[roster].honorary || (occupied && !knight));
    }
    EXPECT_EQ(countPromotionItems(), 0);
    EXPECT_FALSE(pParty->_questBits[activePromotionQuest]);
    EXPECT_EQ(pNPCStats->pNPCData[promotionNpc].dialogue_3_evt_id, recurringPromotionTopic);
    EXPECT_EQ(pNPCStats->pNPCData[relocatedPromotionNpc].dialogue_3_evt_id, recurringPromotionTopic);
}

GAME_TEST(MM8NativePromotions, AuthoredInitialQuestHandlesOneThroughFiveOccupiedNativeMembers) {
    const bool oldFix = engine->config->gameplay.FixMM8EmptyEventTargets.value();
    ScopeGuard restore([&] { engine->config->gameplay.FixMM8EmptyEventTargets.setValue(oldFix); });
    engine->config->gameplay.FixMM8EmptyEventTargets.setValue(true);
    for (size_t count = 1; count <= promotionRosterOrder.size(); ++count) {
        SCOPED_TRACE(count);
        createNativePromotionHero(game); // Fresh native world for each authored NPC, not a reused NPC/geometry cache.
        game.runGameRoutine([&] {
            initializePromotionSubjects(std::span(promotionRosterOrder).first(count));
            givePromotionItem();
        });
        enterAuthoredPromotionHouse(game);
        ASSERT_EQ(countPromotionItems(), 1);
        const auto before = snapshotPromotionSubjects();
        const auto time = pParty->GetPlayingTime();
        const auto gold = pParty->GetGold();
        pressPromotionChoice(game, initialPromotionTopic);
        assertInitialPromotionResult(before);
        EXPECT_EQ(pParty->GetPlayingTime(), time);
        EXPECT_EQ(pParty->GetGold(), gold);
        ASSERT_EQ(pParty->pCharacters.size(), count);
        for (size_t slot = 0; slot < count; ++slot)
            EXPECT_EQ(pParty->pCharacters.rosterIdAt(slot), promotionRosterOrder[slot]);
    }
}

GAME_TEST(MM8NativePromotions, AuthoredFollowupExcludesFirstSlotAndDoesNotRepeatExperienceOrConsumeAnotherItem) {
    const bool oldFix = engine->config->gameplay.FixMM8EmptyEventTargets.value();
    ScopeGuard restore([&] { engine->config->gameplay.FixMM8EmptyEventTargets.setValue(oldFix); });
    engine->config->gameplay.FixMM8EmptyEventTargets.setValue(true);
    createNativePromotionHero(game);
    game.runGameRoutine([&] { initializePromotionSubjects(promotionRosterOrder); givePromotionItem(); });
    enterAuthoredPromotionHouse(game);
    const auto initial = snapshotPromotionSubjects();
    pressPromotionChoice(game, initialPromotionTopic);
    assertInitialPromotionResult(initial);
    game.goToGame();
    game.runGameRoutine([&] {
        // Later-progression fixture: two former honorary recipients now have native Knight identity. The authored
        // followup requires the new first member's award, but deliberately never promotes that first occupied slot.
        pParty->pCharacters.rosterAt(12).classType = CLASS_MM8_KNIGHT;
        pParty->pCharacters.rosterAt(0).classType = CLASS_MM8_KNIGHT;
        pParty->pCharacters.setActiveRosterIds(std::array<size_t, 5>{12, 28, 0, 7, 49});
        pParty->setActiveCharacterIndex(0);
        for (size_t slot = 0; slot < pParty->pCharacters.size(); ++slot)
            GameUI_ReloadPlayerPortraits(slot, pParty->pCharacters[slot].uCurrentFace);
        givePromotionItem();
    });
    enterAuthoredPromotionHouse(game);
    ASSERT_EQ(countPromotionItems(), 1);
    const auto before = snapshotPromotionSubjects();
    const auto time = pParty->GetPlayingTime();
    pressPromotionChoice(game, recurringPromotionTopic);
    for (size_t roster = 0; roster < before.size(); ++roster) {
        const auto slot = pParty->pCharacters.activeIndexForRoster(roster);
        const bool targeted = slot && *slot > 0;
        const bool knight = targeted && before[roster].classType == CLASS_MM8_KNIGHT;
        assertPromotionSubject(roster, before[roster], knight ? CLASS_MM8_CHAMPION : before[roster].classType, 0,
            before[roster].promoted || knight, before[roster].honorary || (targeted && !knight));
    }
    EXPECT_EQ(pParty->pCharacters.rosterAt(12).classType, CLASS_MM8_KNIGHT);
    EXPECT_EQ(pParty->pCharacters.rosterAt(0).classType, CLASS_MM8_CHAMPION);
    EXPECT_EQ(countPromotionItems(), 1);
    EXPECT_EQ(pParty->GetPlayingTime(), time);
    EXPECT_FALSE(pParty->_questBits[activePromotionQuest]);
    game.goToGame();
    enterAuthoredPromotionHouse(game);
    const auto repeated = snapshotPromotionSubjects();
    pressPromotionChoice(game, recurringPromotionTopic);
    for (size_t roster = 0; roster < repeated.size(); ++roster)
        assertPromotionSubject(roster, repeated[roster], repeated[roster].classType, 0,
            repeated[roster].promoted, repeated[roster].honorary);
    EXPECT_EQ(countPromotionItems(), 1);
}

GAME_TEST(MM8NativePromotions, HiddenOfferAndChangedHandInItemRefuseWithoutQuestRewards) {
    const bool oldFix = engine->config->gameplay.FixMM8EmptyEventTargets.value();
    ScopeGuard restore([&] { engine->config->gameplay.FixMM8EmptyEventTargets.setValue(oldFix); });
    engine->config->gameplay.FixMM8EmptyEventTargets.setValue(true);
    createNativePromotionHero(game);
    game.runGameRoutine([&] {
        initializePromotionSubjects(std::span(promotionRosterOrder).first(2));
        pParty->_questBits.reset(visiblePromotionTopic);
        givePromotionItem();
    });
    enterAuthoredPromotionHouse(game);
    EXPECT_TRUE(promotionChoiceButton().empty());
    EXPECT_EQ(pNPCStats->pNPCData[promotionNpc].dialogue_3_evt_id, initialPromotionTopic);
    game.goToGame();
    pParty->_questBits.set(visiblePromotionTopic);
    enterAuthoredPromotionHouse(game);
    ASSERT_FALSE(promotionChoiceButton().empty());
    // The offer was drawn while the item existed. Remove it before the real topic input is dispatched; the native
    // item predicate must be re-read, without relying on a cached eligibility or claiming a custom quest transaction.
    game.runGameRoutine([&] {
        for (auto &character : pParty->pCharacters)
            if (auto item = character.inventory.find(promotionItem))
                character.inventory.take(item);
    });
    ASSERT_EQ(countPromotionItems(), 0);
    const auto before = snapshotPromotionSubjects();
    pressPromotionChoice(game, initialPromotionTopic);
    for (size_t roster = 0; roster < before.size(); ++roster)
        assertPromotionSubject(roster, before[roster], before[roster].classType, 0, before[roster].promoted, before[roster].honorary);
    EXPECT_TRUE(pParty->_questBits[activePromotionQuest]);
    EXPECT_EQ(pNPCStats->pNPCData[promotionNpc].dialogue_3_evt_id, initialPromotionTopic);
    game.goToGame();
    game.runGameRoutine([&] { givePromotionItem(); });
    enterAuthoredPromotionHouse(game);
    pressPromotionChoice(game, initialPromotionTopic);
    assertInitialPromotionResult(before);
}

GAME_TEST(MM8NativePromotions, AuthoredFollowupRechecksFirstMemberAwardBeforeChangingLaterKnights) {
    const bool oldFix = engine->config->gameplay.FixMM8EmptyEventTargets.value();
    ScopeGuard restore([&] { engine->config->gameplay.FixMM8EmptyEventTargets.setValue(oldFix); });
    engine->config->gameplay.FixMM8EmptyEventTargets.setValue(true);
    createNativePromotionHero(game);
    game.runGameRoutine([&] { initializePromotionSubjects(promotionRosterOrder); givePromotionItem(); });
    enterAuthoredPromotionHouse(game);
    pressPromotionChoice(game, initialPromotionTopic);
    game.goToGame();
    game.runGameRoutine([&] {
        pParty->pCharacters.rosterAt(promotionRosterOrder[0])._achievedAwardsBits.reset(promotionAward);
        pParty->pCharacters.rosterAt(promotionRosterOrder[0])._achievedAwardsBits.reset(honoraryAward);
        pParty->pCharacters.rosterAt(promotionRosterOrder[2]).classType = CLASS_MM8_KNIGHT;
        givePromotionItem();
    });
    enterAuthoredPromotionHouse(game);
    const auto before = snapshotPromotionSubjects();
    pressPromotionChoice(game, recurringPromotionTopic);
    for (size_t roster = 0; roster < before.size(); ++roster)
        assertPromotionSubject(roster, before[roster], before[roster].classType, 0, before[roster].promoted, before[roster].honorary);
    EXPECT_EQ(countPromotionItems(), 1);
}

GAME_TEST(MM8NativePromotions, CompatibilityModeReproducesOriginalEmptySlotRosterZeroRewardsInThePort) {
    const bool oldFix = engine->config->gameplay.FixMM8EmptyEventTargets.value();
    ScopeGuard restore([&] { engine->config->gameplay.FixMM8EmptyEventTargets.setValue(oldFix); });
    engine->config->gameplay.FixMM8EmptyEventTargets.setValue(false);
    createNativePromotionHero(game);
    game.runGameRoutine([&] {
        initializePromotionSubjects(std::array<size_t, 1>{0});
        pParty->pCharacters.rosterAt(0).classType = CLASS_MM8_KNIGHT;
        givePromotionItem();
    });
    enterAuthoredPromotionHouse(game);
    const auto before = snapshotPromotionSubjects();
    pressPromotionChoice(game, initialPromotionTopic);
    // GOG dispatcher byte research establishes this fallback. This test executes our port, not the original game.
    // The first block promotes storage0. Four absent fixed slots subsequently treat that same Champion as honorary.
    for (size_t roster = 0; roster < before.size(); ++roster)
        assertPromotionSubject(roster, before[roster], roster == 0 ? CLASS_MM8_CHAMPION : before[roster].classType,
            roster == 0 ? 50000 + 4 * 35000 : 0, before[roster].promoted || roster == 0, before[roster].honorary || roster == 0);
    EXPECT_EQ(countPromotionItems(), 0);
    EXPECT_FALSE(pParty->_questBits[activePromotionQuest]);
    EXPECT_EQ(pNPCStats->pNPCData[promotionNpc].dialogue_3_evt_id, recurringPromotionTopic);
}
