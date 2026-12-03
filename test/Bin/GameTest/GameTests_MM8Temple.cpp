#include <algorithm>
#include <array>
#include <cstdlib>
#include <functional>
#include <ranges>

#include "Testing/Game/GameTest.h"
#include "MM8BountyTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/MM8/MM8Executable.h"
#include "Engine/MM8/MM8ServiceFeedback.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "GUI/GUIMessageQueue.h"
#include "Media/Audio/SoundList.h"

static void enterFirstMapService(EngineController &game, HouseType type) {
    // Actual first-map door and service, with explicit party placement rather than a walked-travel claim.
    game.goToGame();
    game.teleportTo(pMapTable->GetMapInfo("out01.odm"), Vec3f(0, 0, 1000), 0);
    for (auto trigger : engine->_localEventMap.enumerateTriggers(EVENT_SpeakInHouse)) {
        const HouseId house = engine->_localEventMap.instruction(trigger.eventId, trigger.eventStep).data.house_id;
        if (houseTable[house].uType != type)
            continue;
        pack_test::enterOutdoorHouse(game, "out01.odm", house);
        ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
        ASSERT_NE(window_SpeakInHouse, nullptr);
        ASSERT_EQ(window_SpeakInHouse->houseId(), house);
        return;
    }
    throw Exception("No authored first-map door for the requested service");
}

static void selectMember(EngineController &game, size_t slot) {
    game.pressAndReleaseKey(slot == 0 ? PlatformKey::KEY_DIGIT_1 : PlatformKey::KEY_DIGIT_2);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    ASSERT_TRUE(pParty->hasActiveCharacter());
    ASSERT_EQ(pParty->activeCharacterIndex(), slot);
}

static void heal(EngineController &game) {
    game.pressGuiButton("HouseDialogue_Option0");
    game.tick(2);
}

static void checkSelectedHealing(EngineController &game, TestController &test, CommonTapeRecorder &tapes,
                                 const std::function<void(const char *)> &capture = {}) {
    createClassProfileHero(game);
    bounty_test::recruitDeliveryCleric(game);
    if (capture)
        engine->config->debug.NoVideo.setValue(false);
    enterFirstMapService(game, HOUSE_TYPE_TEMPLE);
    const int price = houseTable[window_SpeakInHouse->houseId()].fPriceMultiplier;
    ASSERT_GT(price, 0);
    ASSERT_GE(pParty->GetGold(), 2 * price);
    const auto stats = std::array{pParty->pCharacters[0]._stats, pParty->pCharacters[1]._stats};
    auto &hero = pParty->pCharacters[0];
    auto &cleric = pParty->pCharacters[1];
    // Wound and mana fixtures are applied only while the real house pauses world updates.
    hero.health = hero.GetMaxHealth() - 3;
    cleric.health = 1;
    cleric.mana = 0;
    const int heroHealth = hero.health;
    const auto gold = pParty->GetGold();
    const auto time = pParty->GetPlayingTime();
    selectMember(game, 1);
    if (capture)
        capture("injured");
    auto sounds = tapes.sounds();
    test.startTaping();
    heal(game);
    EXPECT_EQ(cleric.health, cleric.GetMaxHealth());
    EXPECT_EQ(cleric.mana, cleric.GetMaxMana());
    EXPECT_EQ(cleric.GetMajorConditionIdx(), CONDITION_GOOD);
    EXPECT_EQ(hero.health, heroHealth);
    EXPECT_EQ(pParty->GetGold(), gold - price);
    EXPECT_EQ(pParty->GetPlayingTime(), time);
    EXPECT_CONTAINS(sounds.flatten(), mm8::kTempleHealingSound);
    EXPECT_MISSES(sounds.flatten(), SOUND_heal);
    if (capture)
        capture("healed");
    const auto soundCount = std::ranges::count(sounds.flatten(), mm8::kTempleHealingSound);
    // A queued heal from the old menu is refused after the selected member is fully healthy.
    game.runGameRoutine([] {
        engine->_messageQueue->addMessageCurrentFrame(UIMSG_SelectProprietorDialogueOption, std::to_underlying(DIALOGUE_TEMPLE_HEAL), 0);
    });
    game.tick(2);
    EXPECT_EQ(pParty->GetGold(), gold - price);
    EXPECT_EQ(std::ranges::count(sounds.flatten(), mm8::kTempleHealingSound), soundCount);
    ASSERT_EQ(window_SpeakInHouse->currentDialogue(), DIALOGUE_MAIN);
    selectMember(game, 0);
    heal(game);
    EXPECT_EQ(hero.health, hero.GetMaxHealth());
    EXPECT_EQ(cleric.health, cleric.GetMaxHealth());
    EXPECT_EQ(pParty->GetGold(), gold - 2 * price);
    EXPECT_EQ(hero._stats, stats[0]);
    EXPECT_EQ(cleric._stats, stats[1]);
    EXPECT_EQ(pParty->GetPlayingTime(), time);
    if (capture) {
        ASSERT_NE(pMovie_Track, nullptr);
        capture("party-healed");
    }
}

GAME_TEST(MM8Temple, NativeHealingCueMatchesOriginalCallAndProvider) {
    const auto &exe = mm8::executable();
    ASSERT_EQ(exe.u8(0x4B8186), 0x68); // push imm32 in the original full HP/SP restoration branch.
    EXPECT_EQ(exe.i32(0x4B8187), std::to_underlying(mm8::kTempleHealingSound));
    const auto *sound = pSoundList->soundInfo(mm8::kTempleHealingSound);
    ASSERT_NE(sound, nullptr);
    EXPECT_EQ(sound->name, "heal");
    ASSERT_NE(pSoundList->soundInfo(SOUND_heal), nullptr);
    EXPECT_NE(pSoundList->soundInfo(SOUND_heal)->name, sound->name);
}

GAME_TEST(MM8Temple, HealingChargesOnlyForSelectedMemberAndRejectsStaleRepeat) {
    checkSelectedHealing(game, test, tapes);
}

GAME_TEST(MM8Temple, CuresAndRevivesAgedConditionsAfterTavernStaysWithoutHealingOtherRosterRecords) {
    createClassProfileHero(game);
    bounty_test::recruitDeliveryCleric(game);
    for (int night = 0; night < 3; ++night) {
        enterFirstMapService(game, HOUSE_TYPE_TAVERN);
        const auto day = pParty->GetPlayingTime().toDays();
        game.pressGuiButton("HouseDialogue_Option0"); // Rent the authored tavern's room.
        game.tick();
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE); // Finish sleeping until the next dawn.
        game.tick();
        game.goToGame();
        ASSERT_EQ(pParty->GetPlayingTime().toDays(), day + 1);
    }
    enterFirstMapService(game, HOUSE_TYPE_TEMPLE);
    const int base = houseTable[window_SpeakInHouse->houseId()].fPriceMultiplier;
    ASSERT_GT(base, 0);
    // Condition-onset and payment fixtures isolate each transaction after ordinary input advances three nights.
    pParty->SetGold(10000);
    const auto time = pParty->GetPlayingTime();
    const auto since = time - Duration::fromDays(3);
    ASSERT_TRUE(since.isValid());
    auto &hero = pParty->pCharacters[0];
    auto &cleric = pParty->pCharacters[1];
    auto &inactive = pParty->pCharacters.rosterAt(1);
    inactive.conditions.set(CONDITION_DEAD, since);
    inactive.health = 0;
    const auto heroHealth = hero.health;
    const auto heroMana = hero.mana;
    for (Condition condition : allConditions()) {
        if (condition == CONDITION_GOOD)
            continue;
        SCOPED_TRACE(std::to_underlying(condition));
        cleric.conditions.resetAll();
        cleric.conditions.set(condition, since);
        cleric.health = condition >= CONDITION_DEAD && condition <= CONDITION_ERADICATED ? 0 : 1;
        cleric.mana = 0;
        selectMember(game, 0);
        selectMember(game, 1); // The temple must allow selecting an incapacitated member for revival.
        const int factor = condition == CONDITION_ERADICATED ? 10 :
            (condition == CONDITION_DEAD || condition == CONDITION_PETRIFIED ? 5 : 1);
        const int days = condition == CONDITION_ZOMBIE ? 1 : 4;
        const auto gold = pParty->GetGold();
        heal(game);
        EXPECT_EQ(pParty->GetGold(), gold - base * factor * days);
        EXPECT_EQ(cleric.GetMajorConditionIdx(), CONDITION_GOOD);
        EXPECT_EQ(cleric.health, cleric.GetMaxHealth());
        EXPECT_EQ(cleric.mana, cleric.GetMaxMana());
        EXPECT_TRUE(cleric.CanAct());
        EXPECT_EQ(hero.health, heroHealth);
        EXPECT_EQ(hero.mana, heroMana);
        EXPECT_EQ(inactive.conditions.get(CONDITION_DEAD), since);
        EXPECT_EQ(inactive.health, 0);
        EXPECT_EQ(pParty->GetPlayingTime(), time);
    }
}

GAME_TEST(MM8Temple, InsufficientGoldPreservesAfflictionAndCanRetryWithExactPayment) {
    createClassProfileHero(game);
    bounty_test::recruitDeliveryCleric(game);
    enterFirstMapService(game, HOUSE_TYPE_TEMPLE);
    const int price = houseTable[window_SpeakInHouse->houseId()].fPriceMultiplier;
    ASSERT_GT(price, 0);
    auto &cleric = pParty->pCharacters[1];
    const auto since = pParty->GetPlayingTime();
    cleric.conditions.set(CONDITION_POISON_SEVERE, since);
    cleric.health = 1;
    cleric.mana = 0;
    pParty->SetGold(price - 1); // Payment refusal fixture.
    selectMember(game, 1);
    auto sounds = tapes.sounds();
    test.startTaping();
    heal(game);
    EXPECT_EQ(pParty->GetGold(), price - 1);
    EXPECT_EQ(cleric.health, 1);
    EXPECT_EQ(cleric.mana, 0);
    EXPECT_EQ(cleric.conditions.get(CONDITION_POISON_SEVERE), since);
    EXPECT_MISSES(sounds.flatten(), mm8::kTempleHealingSound);
    EXPECT_MISSES(sounds.flatten(), SOUND_heal);
    pParty->SetGold(price);
    heal(game);
    EXPECT_EQ(pParty->GetGold(), 0);
    EXPECT_EQ(cleric.GetMajorConditionIdx(), CONDITION_GOOD);
    EXPECT_EQ(cleric.health, cleric.GetMaxHealth());
    EXPECT_EQ(cleric.mana, cleric.GetMaxMana());
    EXPECT_CONTAINS(sounds.flatten(), mm8::kTempleHealingSound);
}

GAME_TEST(MM8Temple, DISABLED_SelectedHealingCapture) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *stem = std::getenv("MM8_TEMPLE_CAPTURE_STEM");
    ASSERT_NE(stem, nullptr);
    checkSelectedHealing(game, test, tapes, [&](const char *name) {
        const auto path = fmt::format("{}-{}.png", stem, name);
        ASSERT_TRUE(isOffscreenCapturePath(path.c_str()));
        writeOffscreenCapture(path.c_str(), drawOffscreenGameFrame(game, true));
    });
}
