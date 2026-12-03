#include "Testing/Game/GameTest.h"
#include "MM8ClassPackTestHelpers.h"

#include "Engine/Engine.h"
#include "Engine/Party.h"
#include "Engine/Tables/HouseTable.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/UIChest.h"
#include "GUI/UI/UIHouses.h"

#include "Media/Audio/AudioPlayer.h"

#include "Utility/Exception.h"

static constexpr SoundId kMM8Gold = static_cast<SoundId>(133); // MM8's "gold01".
static constexpr SoundId kMM8EndTurnBased = static_cast<SoundId>(139); // MM8's "batlleen".
static constexpr SoundId kMM8StartTurnBased = static_cast<SoundId>(140); // MM8's "batllest".
static constexpr SoundId kMM8OpenChest = static_cast<SoundId>(141); // MM8's "openchest0101".
static constexpr SoundId kMM8OpenBook = static_cast<SoundId>(163); // MM8's "openbook".
static constexpr SoundId kMM8CloseBook = static_cast<SoundId>(164); // MM8's "closebook".
static constexpr SoundId kMM8AlarmBell = static_cast<SoundId>(200); // MM8's "Alarm Bell 1b", MM7's gold01 number.

static HouseId firstMapTemple() {
    for (auto trigger : engine->_localEventMap.enumerateTriggers(EVENT_SpeakInHouse)) {
        const HouseId house = engine->_localEventMap.instruction(trigger.eventId, trigger.eventStep).data.house_id;
        if (houseTable[house].uType == HOUSE_TYPE_TEMPLE)
            return house;
    }
    throw Exception("Dagger Wound has no temple door");
}

static void enterAndLeaveTurnBasedMode(EngineController &game) {
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    ASSERT_TRUE(pParty->bTurnBasedModeOn);
    for (int i = 0; i < 100 && pParty->bTurnBasedModeOn; i++) {
        game.pressAndReleaseKey(PlatformKey::KEY_RETURN); // Enter is ignored while a monster holds the turn.
        game.tick();
    }
    ASSERT_FALSE(pParty->bTurnBasedModeOn);
}

static AccessibleVector<SoundId> turnBasedCues(const TestMultiTape<SoundId> &sounds) {
    return sounds.flatten().filter([](SoundId id) {
        return id == kMM8StartTurnBased || id == kMM8EndTurnBased || id == SOUND_StartTurnBasedMode || id == SOUND_EndTurnBasedMode;
    });
}

GAME_TEST(MM8Sounds, TempleDonationPlaysTheCoinSound) {
    // MM8 rang an alarm bell instead of the coin sound when the party paid gold.
    createClassProfileHero(game);
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
    const HouseId temple = firstMapTemple();
    pack_test::enterOutdoorHouse(game, "out01.odm", temple);
    const int price = houseTable[temple].fPriceMultiplier;
    ASSERT_GE(pParty->GetGold(), price);
    auto gold = tapes.gold();
    auto sounds = tapes.sounds();
    test.startTaping();
    game.tick(); // Record the initial state before the input changes it.
    pack_test::pressHouseDialogue(game, DIALOGUE_TEMPLE_DONATE);
    EXPECT_EQ(gold.delta(), -price);
    EXPECT_CONTAINS(sounds.flatten(), kMM8Gold);
    EXPECT_MISSES(sounds.flatten(), kMM8AlarmBell);
}

GAME_TEST(MM8Sounds, TurnBasedTogglePlaysTheBattleCues) {
    // MM8 entered and left turn-based mode in silence.
    createClassProfileHero(game);
    auto turnBased = tapes.turnBasedMode();
    auto sounds = tapes.sounds();
    test.startTaping();
    game.tick(); // Record the initial state before the input changes it.
    enterAndLeaveTurnBasedMode(game);
    EXPECT_EQ(turnBased, tape(false, true, false));
    EXPECT_EQ(turnBasedCues(sounds), tape(kMM8StartTurnBased, kMM8EndTurnBased));
}

GAME_TEST(MM8Sounds, OpeningAChestPlaysTheChestSound) {
    // MM8 opened chests in silence.
    createClassProfileHero(game);
    game.teleportTo(engine->_currentLoadedMapId, Vec3f(-19512 + 300, 4872, 640), 180);
    game.tick();
    auto chest = tapes.custom([] { return pGUIWindow_CurrentChest ? pGUIWindow_CurrentChest->chestId() : -1; });
    auto sounds = tapes.sounds();
    test.startTaping();
    game.tick(); // Record the initial state before the input changes it.
    game.pointMouseAtFace(3391);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    EXPECT_EQ(chest, tape(-1, 0));
    EXPECT_CONTAINS(sounds.flatten(), kMM8OpenChest);
}

GAME_TEST(MM8Sounds, QuestBookPlaysTheBookSounds) {
    // MM8 opened and closed the quest book in silence.
    createClassProfileHero(game);
    auto screen = tapes.screen();
    auto sounds = tapes.sounds();
    test.startTaping();
    game.tick(); // Record the initial state before the input changes it.
    game.pressAndReleaseKey(PlatformKey::KEY_Q);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_BOOKS);
    game.pressGuiButton("QuestBook_Close");
    game.tick();
    EXPECT_EQ(screen, tape(SCREEN_GAME, SCREEN_BOOKS, SCREEN_GAME));
    EXPECT_EQ(sounds.flatten().filter([](SoundId id) { return id == kMM8OpenBook || id == kMM8CloseBook; }),
              tape(kMM8OpenBook, kMM8CloseBook));
}

GAME_TEST(MM8Sounds, RawSoundIdApiContractKeepsNativeIds) {
    // A raw sound id is already MM8's own, so 200 plays MM8's alarm bell and not the coin sound.
    auto sounds = tapes.sounds();
    test.startTaping();
    game.tick(); // Record the initial state before the input changes it.
    game.runGameRoutine([] { pAudioPlayer->playUISound(kMM8AlarmBell); });
    game.tick();
    EXPECT_CONTAINS(sounds.flatten(), kMM8AlarmBell);
    EXPECT_MISSES(sounds.flatten(), kMM8Gold);
}

GAME_TEST(MM7InterfaceSounds, TurnBasedTogglePlaysTheVanillaCues) {
    // MM7 plays its own turn-based cues, not the ids MM8 moved them to.
    game.startNewGame();
    auto turnBased = tapes.turnBasedMode();
    auto sounds = tapes.sounds();
    test.startTaping();
    game.tick(); // Record the initial state before the input changes it.
    enterAndLeaveTurnBasedMode(game);
    EXPECT_EQ(turnBased, tape(false, true, false));
    EXPECT_EQ(turnBasedCues(sounds), tape(SOUND_StartTurnBasedMode, SOUND_EndTurnBasedMode));
}
