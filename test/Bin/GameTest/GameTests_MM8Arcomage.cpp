#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <array>
#include <memory>
#include <numbers>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Arcomage/Arcomage.h"

#include "Engine/Engine.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/LocationFunctions.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Localization.h"
#include "Engine/Evt/Processor.h"
#include "Engine/MM8/MM8ArcomageRules.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/MM8/MM8Sounds.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Objects/ItemEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Tables/ChestTable.h"
#include "Engine/Tables/HouseTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"
#include "Engine/Tables/QuestTable.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/ItemGrid.h"
#include "GUI/UI/MM8ChestLayout.h"
#include "GUI/UI/UIChest.h"
#include "GUI/UI/UIHouses.h"

#include "Library/Environment/Interface/Environment.h"

#include "Utility/ScopeGuard.h"
#include "Utility/ScopedRollback.h"

#include "MM8ChestTestHelpers.h"
#include "MM8ClassPackTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8FortuneTestHelpers.h"
#include "OffscreenCaptureForTest.h"

extern std::array<ArcomagePlayer, 2> am_Players;
extern int current_player_num;
extern int current_card_slot_index;
extern int max_tower_height;
extern int max_resources_amount;
extern int opponent_mastery;
extern int start_tower_height;
extern int start_wall_height;
extern int start_quarry_level;
extern int start_magic_level;
extern int start_zoo_level;
extern int start_bricks_amount;
extern int start_gems_amount;
extern int start_beasts_amount;
extern char drawn_card_anim_start;
extern char playdiscard_anim_start;
extern int played_card_id;
extern int discarded_card_id;

static void createArcomageHero(EngineController &game) {
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_A, PlatformKey::KEY_R, PlatformKey::KEY_I}) {
        game.pressAndReleaseKey(key);
        game.tick();
    }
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
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

static std::string skillTabRow(Skill skill, CombinedSkillValue value) {
    // A skills tab row as a player reads it, the name, the mastery above Novice, then the rank.
    std::string label = localization->skillName(skill);
    if (value.mastery() > MASTERY_NOVICE)
        label += " " + localization->masteryName(value.mastery());
    return fmt::format("{} {}", label, value.level());
}

static std::vector<std::vector<std::string>> skillTabScreens(const TestMultiTape<DrawnText> &tape, std::span<const Skill> skills) {
    // The rows of the given skills on every frame that drew any of them, without repeats.
    const auto plain = [](std::string_view text) {
        std::string result;
        for (size_t i = 0; i < text.size(); ++i) {
            if (text[i] == '\f')
                i += 5; // A color tag is a form feed and five digits.
            else
                result += text[i];
        }
        return result;
    };
    std::vector<std::vector<std::string>> result;
    for (const auto &frame : tape) {
        std::vector<std::string> rows;
        for (Skill skill : skills) {
            const std::string &name = localization->skillName(skill);
            for (const DrawnText &label : frame) {
                const std::string text = plain(label.text);
                if (text != name && !text.starts_with(name + " "))
                    continue;
                for (const DrawnText &rank : frame) // The rank is drawn separately, right-aligned in the same column.
                    if (rank.position.y == label.position.y && rank.position.x > label.position.x && rank.position.x < label.position.x + 200 &&
                        !rank.text.empty() && std::ranges::all_of(rank.text, [](char c) { return c >= '0' && c <= '9'; }))
                        rows.push_back(fmt::format("{} {}", text, rank.text));
            }
        }
        if (!rows.empty() && (result.empty() || result.back() != rows))
            result.push_back(std::move(rows));
    }
    return result;
}

GAME_TEST(MM8Arcomage, FirstTavernSuppliesDeckAndPreparesNativeMatch) {
    createArcomageHero(game);
    const auto doors = engine->_localEventMap.enumerateTriggers(EVENT_SpeakInHouse);
    const auto door = std::ranges::find_if(doors, [](const EventTrigger &trigger) {
        return static_cast<int>(engine->_localEventMap.instruction(trigger.eventId, trigger.eventStep).data.house_id) ==
            mm8::kFirstArcomageTavern;
    });
    ASSERT_NE(door, doors.end());
    game.runGameRoutine([&] { runEvent(EvtContext(EVT_SOURCE_MAP, door->eventId)); });
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    ASSERT_EQ(static_cast<int>(window_SpeakInHouse->houseId()), mm8::kFirstArcomageTavern);
    const auto mainOptions = window_SpeakInHouse->listDialogueOptions();
    EXPECT_NE(std::ranges::find(mainOptions, DIALOGUE_TAVERN_ARCOMAGE_MAIN), mainOptions.end());
    game.pressGuiButton("HouseDialogue_Option3");
    game.tick();
    const auto arcomageOptions = window_SpeakInHouse->listDialogueOptions();
    EXPECT_NE(std::ranges::find(arcomageOptions, DIALOGUE_TAVERN_ARCOMAGE_RESULT), arcomageOptions.end());
    // Exercise native settings/media preparation without manufacturing a win or claiming a played championship.
    bool prepared = false;
    game.runGameRoutine([&] {
        pArcomageGame->PrepareArcomage();
        prepared = true;
    });
    for (int frame = 0; frame < 3 && !prepared; ++frame)
        game.tick(); // PrepareArcomage's internal Present yields to the test controller before sprite loading.
    ASSERT_TRUE(prepared);
    ASSERT_NE(pArcomageGame->pGameBackground, nullptr);
    ASSERT_NE(pArcomageGame->pSprites, nullptr);
    ASSERT_NE(pArcomageGame->pfntComic, nullptr);
    const auto sprites = engine->resources()->localizedIcon("sprites.pcx");
    EXPECT_GT(std::ranges::count(sprites.pixels(), 0, &Color::a), 0);
    EXPECT_EQ(std::ranges::count(sprites.pixels(), Color(0, 0, 255)), 0);
    const auto cards = arcomageCardDefinitions();
    ASSERT_EQ(cards.size(), 102);
    for (size_t card = 0; card < cards.size(); ++card) {
        SCOPED_TRACE(card);
        Recti source;
        pArcomageGame->GetCardRect(card, &source);
        ASSERT_GE(source.x, 0);
        ASSERT_GE(source.y, 0);
        ASSERT_LE(source.x + source.w, sprites.width());
        ASSERT_LE(source.y + source.h, sprites.height());
        // Card art is embedded in the localized atlas. The old MM7 row assumption sampled white unused cells.
        int illustrated = 0;
        for (int y = source.y + 20; y < source.y + 70; ++y)
            for (int x = source.x + 5; x < source.x + 90; ++x)
                illustrated += sprites[y][x] != Color(255, 255, 255);
        EXPECT_GT(illustrated, 3000);
    }
    EXPECT_EQ(pParty->uNumArcomageWins, 0);
    EXPECT_FALSE(pParty->_questBits[static_cast<QuestBit>(mm8::kArcomageChampionQuest)]);
}

static void startArcomageMatch(EngineController &game) {
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    game.pressGuiButton("HouseDialogue_Option3");
    game.tick();
    game.pressGuiButton("HouseDialogue_Option2");
    game.tick(40);
    ASSERT_TRUE(pArcomageGame->_gameInProgress);
    // Only the AI receives its initial five cards synchronously. The human's six cards are dealt by
    // PlayerTurn, one eleven-frame animation at a time; clicks during that deal are intentionally ignored.
    // A reopened match can still be on the AI's opening turn at the first observation. Let it play normally.
    for (int frame = 0; frame < 256 && pArcomageGame->_gameInProgress &&
        (current_player_num != 0 || drawn_card_anim_start || playdiscard_anim_start); ++frame)
        game.tick();
    ASSERT_TRUE(pArcomageGame->_gameInProgress);
    ASSERT_EQ(current_player_num, 0);
    ASSERT_FALSE(drawn_card_anim_start);
    ASSERT_FALSE(playdiscard_anim_start);
    ASSERT_EQ(std::ranges::count_if(am_Players[0].cards_at_hand, [](int card) { return card != -1; }), 6);
}

static void enterFirstArcomageTavern(EngineController &game) {
    game.teleportTo(pMapTable->GetMapInfo("out01.odm"), Vec3f(2648, 11200, 736), 0);
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    if (houseNpcs.size() > 1) {
        auto proprietor = std::ranges::find(houseNpcs, HOUSE_PROPRIETOR, &HouseNpcDesc::type);
        ASSERT_NE(proprietor, houseNpcs.end());
        game.pressGuiButton(fmt::format("House_Npc{}", proprietor - houseNpcs.begin()));
        game.tick(2);
    }
}

static void openFirstArcomageMatch(EngineController &game) {
    const auto doors = engine->_localEventMap.enumerateTriggers(EVENT_SpeakInHouse);
    const auto door = std::ranges::find_if(doors, [](const EventTrigger &trigger) {
        return static_cast<int>(engine->_localEventMap.instruction(trigger.eventId, trigger.eventStep).data.house_id) ==
            mm8::kFirstArcomageTavern;
    });
    ASSERT_NE(door, doors.end());
    game.runGameRoutine([&] { runEvent(EvtContext(EVT_SOURCE_MAP, door->eventId)); });
    game.tick();
    startArcomageMatch(game);
}

static void clickArcomageCard(EngineController &game, int slot, PlatformMouseButton button = BUTTON_LEFT) {
    ASSERT_TRUE(pArcomageGame->_gameInProgress);
    ASSERT_EQ(current_player_num, 0);
    ASSERT_FALSE(drawn_card_anim_start);
    ASSERT_FALSE(playdiscard_anim_start);
    ASSERT_GE(slot, 0);
    ASSERT_LT(slot, 10);
    ASSERT_NE(am_Players[0].cards_at_hand[slot], -1);
    const int count = std::ranges::count_if(am_Players[0].cards_at_hand, [](int card) { return card != -1; });
    const int spacing = (render->GetRenderDimensions().w - 96 * count) / (count + 1);
    const Pointi point = Pointi(spacing + slot * (96 + spacing) + 48, 327 + 64) + am_Players[0].card_shift[slot];
    // Unlike ordinary GUI buttons, Arcomage plays the slot selected by the preceding hover frame.
    // Button events do not synthesize pointer motion, so reproduce both parts of the player's gesture.
    game.moveMouse(point);
    game.tick();
    ASSERT_EQ(current_card_slot_index, slot);
    const int card = am_Players[0].cards_at_hand[slot];
    game.pressAndReleaseButton(button, point);
    game.tick();
    ASSERT_TRUE(playdiscard_anim_start);
    ASSERT_EQ(am_Players[0].cards_at_hand[slot], -1);
    ASSERT_EQ(button == BUTTON_LEFT ? played_card_id : discarded_card_id, card);
}

GAME_TEST(MM8Arcomage, NativeCardsPlayDiscardOpponentTurnAndOrdinaryResign) {
    // Playing, discarding and resigning should leave the duel responsive and return the party to the tavern.
    createArcomageHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    ASSERT_NO_FATAL_FAILURE(enterFirstArcomageTavern(game));
    ASSERT_NO_FATAL_FAILURE(startArcomageMatch(game));
    // Declared hand fixture: one ordinary turn-ending card and cards from all four atlas rows, including MM8 additions.
    max_tower_height = 100; // Keep the declared interaction fixture alive across ordinary AI responses.
    for (auto &player : am_Players) {
        player.tower_height = 40;
        player.wall_height = 50;
        player.resource_bricks = 30;
        player.resource_gems = 30;
        player.resource_beasts = 30;
    }
    constexpr std::array hand = {3, 28, 56, 87, 91, 101};
    std::ranges::copy(hand, am_Players[0].cards_at_hand);
    auto turns = tapes.custom([] { return pArcomageGame->_gameInProgress ? current_player_num : -1; });
    auto quarry = tapes.custom([] { return am_Players[0].quarry_level; });
    auto resigning = tapes.custom([] { return pArcomageGame->_gameInProgress && pArcomageGame->_checkExit; });
    auto screen = tapes.screen();
    auto wins = tapes.custom([] { return pParty->uNumArcomageWins; });
    auto losses = tapes.custom([] { return pParty->uNumArcomageLoses; });
    auto quads = tapes.hudQuads();
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(clickArcomageCard(game, 0));
    game.tick(7); // The card effect runs at animation stage 15, before the AI's turn.
    EXPECT_EQ(quarry.delta(), 1);
    game.tick(100);
    EXPECT_EQ(turns, tape(0, 1, 0));
    EXPECT_CONTAINS(quads.flatten(), [](const DrawnQuad &quad) { return quad.texture == "sprites.pcx" && quad.position == Pointi(8, 56); });
    int discardSlot = 0;
    while (discardSlot < 6 && !arcomageCardDefinitions()[am_Players[0].cards_at_hand[discardSlot]].can_be_discarded)
        ++discardSlot;
    ASSERT_LT(discardSlot, 6);
    const int discard = am_Players[0].cards_at_hand[discardSlot];
    ASSERT_NO_FATAL_FAILURE(clickArcomageCard(game, discardSlot, BUTTON_RIGHT));
    game.tick(100);
    EXPECT_EQ(turns, tape(0, 1, 0, 1, 0));
    EXPECT_NE(am_Players[0].cards_at_hand[discardSlot], discard);
    test.stopTaping();
    if (const char *path = std::getenv("ENROTH_MM8_ARCOMAGE_CAPTURE")) {
        ASSERT_TRUE(isOffscreenCapturePath(path));
        ASSERT_FALSE(std::filesystem::exists(path));
        RgbaImage frame;
        game.runGameRoutine([&] { frame = render->MakeFullScreenshot(); });
        writeOffscreenCapture(path, frame);
    }
    test.startTaping();
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    EXPECT_EQ(resigning, tape(false, true));
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    for (int frame = 0; frame < 30 && pArcomageGame->_gameInProgress; ++frame)
        game.tick();
    test.stopTaping();
    EXPECT_EQ(turns, tape(0, 1, 0, 1, 0, -1));
    EXPECT_EQ(resigning, tape(false, true, false));
    EXPECT_EQ(screen, tape(SCREEN_HOUSE));
    EXPECT_EQ(wins, tape(0));
    EXPECT_EQ(losses, tape(0, 1));
}

GAME_TEST(MM8Arcomage, NativeWallExchangeSwapsInsteadOfAddingNinetyEight) {
    createArcomageHero(game);
    openFirstArcomageMatch(game);
    max_tower_height = 100;
    am_Players[0].tower_height = 40;
    am_Players[1].tower_height = 40;
    am_Players[0].wall_height = 10;
    am_Players[1].wall_height = 30;
    am_Players[0].resource_bricks = 30;
    am_Players[0].cards_at_hand[0] = 91; // Native wall-exchange card, selected through ordinary input.
    ASSERT_NO_FATAL_FAILURE(clickArcomageCard(game, 0));
    game.tick(7);
    EXPECT_EQ(am_Players[0].wall_height, 30);
    EXPECT_EQ(am_Players[1].wall_height, 10);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(30);
    EXPECT_FALSE(pArcomageGame->_gameInProgress);
    EXPECT_EQ(current_screen_type, SCREEN_HOUSE);
}

GAME_TEST(MM8Arcomage, ResigningDuringCardAnimationDoesNotSkipTheReopenedHumanTurn) {
    // Resigning mid-play could hand the next duel's opening turn to the opponent.
    createArcomageHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    auto turns = tapes.custom([] { return current_player_num; });
    for (int match = 0; match < 2; ++match) {
        SCOPED_TRACE(match);
        if (match) {
            test.startTaping();
            game.tick();
        }
        ASSERT_NO_FATAL_FAILURE(enterFirstArcomageTavern(game));
        ASSERT_NO_FATAL_FAILURE(startArcomageMatch(game));
        if (match) {
            test.stopTaping();
            EXPECT_EQ(turns, tape(0)); // A stale interrupted animation must not grant the opponent an opening turn.
        }
        am_Players[0].resource_bricks = 30;
        am_Players[0].cards_at_hand[0] = 3; // Declared ordinary native card, played through real input.
        ASSERT_NO_FATAL_FAILURE(clickArcomageCard(game, 0));
        ASSERT_TRUE(playdiscard_anim_start);
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
        ASSERT_TRUE(pArcomageGame->_checkExit);
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick(30);
        ASSERT_FALSE(pArcomageGame->_gameInProgress);
        ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
        game.goToGame();
    }
}

GAME_TEST(MM8Arcomage, NativeLightningShardUsesStrictTowerVersusEnemyWallCondition) {
    createArcomageHero(game);
    for (int tower : {31, 30, 29}) {
        SCOPED_TRACE(tower);
        openFirstArcomageMatch(game);
        max_tower_height = 100;
        am_Players[0].tower_height = tower;
        am_Players[1].tower_height = 40;
        am_Players[1].wall_height = 30;
        am_Players[0].resource_gems = 30;
        am_Players[0].cards_at_hand[0] = 95; // Declared native conditional-card hand fixture; actual play input follows.
        ASSERT_NO_FATAL_FAILURE(clickArcomageCard(game, 0));
        game.tick(7); // Observe its effect before the AI can play a response.
        EXPECT_EQ(am_Players[1].tower_height, tower > 30 ? 32 : 40);
        EXPECT_EQ(am_Players[1].wall_height, tower > 30 ? 30 : 22);
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick(30);
        ASSERT_FALSE(pArcomageGame->_gameInProgress);
        ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
        game.goToGame();
    }
}

GAME_TEST(MM8Arcomage, NativeVenuesPayOnceAndRequireAllElevenWins) {
    createArcomageHero(game);
    pParty->SetGold(0);
    int expectedGold = 0;
    for (int house = mm8::kFirstArcomageTavern; house <= mm8::kLastArcomageTavern; ++house) {
        const HouseId tavern = static_cast<HouseId>(house);
        ASSERT_EQ(houseTable[tavern].uType, HOUSE_TYPE_TAVERN);
        recordArcomageGameResult(tavern, false);
        EXPECT_FALSE(pParty->mm8ArcomageWins[house - mm8::kFirstArcomageTavern]);
        EXPECT_FALSE(pParty->_questBits[static_cast<QuestBit>(mm8::kArcomageChampionQuest)]);
        recordArcomageGameResult(tavern, true);
        expectedGold += static_cast<int>(houseTable[tavern].fPriceMultiplier * 100);
        EXPECT_EQ(pParty->GetGold(), expectedGold);
        EXPECT_EQ(pParty->_questBits[static_cast<QuestBit>(mm8::kArcomageChampionQuest)], house == mm8::kLastArcomageTavern);
        EXPECT_TRUE(pParty->pCharacters[0]._achievedAwardsBits[static_cast<AwardId>(house - 43)]);
        recordArcomageGameResult(tavern, true);
        EXPECT_EQ(pParty->GetGold(), expectedGold);
    }
    EXPECT_EQ(pParty->uNumArcomageWins, 22);
    EXPECT_EQ(pParty->uNumArcomageLoses, 11);
    EXPECT_TRUE(pParty->pCharacters[0]._achievedAwardsBits[static_cast<AwardId>(36)]);
    EXPECT_TRUE(pParty->pCharacters[0]._achievedAwardsBits[static_cast<AwardId>(37)]);
    EXPECT_TRUE(std::ranges::all_of(pParty->pArcomageWins, [](bool won) { return !won; }));
    EXPECT_FALSE(pParty->_questBits[static_cast<QuestBit>(mm8::kArcomageRewardQuest)]);
    EXPECT_FALSE(pParty->warlordRingClaimed);
}

GAME_TEST(MM8Arcomage, NativeTonkHandInAndRewardChestGate) {
    createArcomageHero(game);
    game.teleportTo(pMapTable->GetMapInfo("out02.odm"), Vec3f(8609, -15609, 265), 0);
    ASSERT_TRUE(mm8::isArcomageRewardChest(static_cast<int>(engine->_currentLoadedMapId), 18, engine->_localEventMap));
    const Chest originalChest = vChests[18];
    const auto nativeContents = [](const Chest &chest) {
        std::vector<ItemId> items;
        for (auto entry : chest.inventory.entries())
            if (entry->itemId != ITEM_MM8_WARLORDS_RING)
                items.push_back(entry->itemId);
        std::ranges::sort(items);
        return items;
    };
    game.runGameRoutine([] { runEvent(EvtContext(EVT_SOURCE_MAP, 99)); });
    game.tick();
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_FALSE(vChests[18].inventory.find(ITEM_MM8_WARLORDS_RING));
    EXPECT_FALSE(pParty->pCharacters[0]._achievedAwardsBits[static_cast<AwardId>(mm8::kArcomageChampionAward)]);
    game.runGameRoutine([] { runEvent(EvtContext(EVT_SOURCE_GLOBAL, 597)); });
    game.tick();
    EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(173)]);
    EXPECT_FALSE(pParty->_questBits[static_cast<QuestBit>(mm8::kArcomageRewardQuest)]);
    for (int house = mm8::kFirstArcomageTavern; house <= mm8::kLastArcomageTavern; ++house)
        recordArcomageGameResult(static_cast<HouseId>(house), true);
    const int64_t initialExperience = pParty->pCharacters[0].experience;
    game.runGameRoutine([] { runEvent(EvtContext(EVT_SOURCE_GLOBAL, 597)); });
    game.tick();
    EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(mm8::kArcomageRewardQuest)]);
    EXPECT_EQ(pParty->pCharacters[0].experience, initialExperience + 50000);
    EXPECT_TRUE(pParty->pCharacters[0]._achievedAwardsBits[static_cast<AwardId>(mm8::kArcomageChampionAward)]);
    EXPECT_EQ(pNPCStats->pNPCData[410].dialogue_2_evt_id, 0);
    vChests[18].inventory.clear();
    int fillerCount = 0;
    while (vChests[18].inventory.tryAdd(Item(static_cast<ItemId>(797))))
        ++fillerCount;
    ASSERT_GT(fillerCount, 0);
    mm8::prepareWarlordReward(18);
    EXPECT_FALSE(vChests[18].inventory.find(ITEM_MM8_WARLORDS_RING));
    EXPECT_EQ(std::ranges::distance(vChests[18].inventory.entries()), fillerCount);
    EXPECT_FALSE(pParty->warlordRingClaimed);
    vChests[18].inventory.take(*vChests[18].inventory.entries().begin());
    mm8::prepareWarlordReward(18);
    ASSERT_TRUE(vChests[18].inventory.find(ITEM_MM8_WARLORDS_RING));
    EXPECT_FALSE(pParty->warlordRingClaimed);
    vChests[18] = originalChest;
    game.runGameRoutine([] { runEvent(EvtContext(EVT_SOURCE_MAP, 99)); });
    game.tick();
    EXPECT_EQ(current_screen_type, SCREEN_CHEST);
    EXPECT_EQ(nativeContents(vChests[18]), nativeContents(originalChest));
    ASSERT_TRUE(vChests[18].inventory.find(ITEM_MM8_WARLORDS_RING));
    EXPECT_EQ(std::ranges::distance(vChests[18].inventory.entries(ITEM_MM8_WARLORDS_RING)), 1);
    EXPECT_FALSE(pParty->warlordRingClaimed);
    const InventoryEntry ring = vChests[18].inventory.find(ITEM_MM8_WARLORDS_RING);
    const Pointi click = chestTable[vChests[18].chestTypeId].inventoryOffset + ring.geometry().topLeft() * 32 + Pointi(16, 16);
    game.pressAndReleaseButton(BUTTON_LEFT, mm8ChestScreenPoint(click));
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_MM8_WARLORDS_RING);
    EXPECT_TRUE(pParty->warlordRingClaimed);
    pParty->placeHeldItemInInventoryOrDrop();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    vChests[18] = originalChest; // Model a regenerated map chest, keeping the party's acquired identity ledger.
    game.runGameRoutine([] { runEvent(EvtContext(EVT_SOURCE_MAP, 99)); });
    game.tick();
    EXPECT_EQ(current_screen_type, SCREEN_CHEST);
    EXPECT_FALSE(vChests[18].inventory.find(ITEM_MM8_WARLORDS_RING));
    EXPECT_EQ(nativeContents(vChests[18]), nativeContents(originalChest));
}

GAME_TEST(MM8WarlordRing, PhysicalSkillsTemporaryArmsmasterAndTransfer) {
    createArcomageHero(game);
    pParty->pCharacters.rosterAt(1) = pParty->pCharacters[0];
    ScopeGuard restoreActiveMembers([] {
        constexpr std::array<size_t, 1> original = {0};
        pParty->pCharacters.setActiveRosterIds(original);
    });
    constexpr std::array<size_t, 2> members = {0, 1};
    pParty->pCharacters.setActiveRosterIds(members);
    Character &first = pParty->pCharacters[0];
    Character &second = pParty->pCharacters[1];
    first.inventory.clear();
    second.inventory.clear();
    std::array<int, 39> before{};
    for (int native = 0; native < 39; ++native) {
        const Skill skill = *mm8::engineSkill(native);
        first.setSkillValue(skill, CombinedSkillValue::novice(3));
        second.setSkillValue(skill, CombinedSkillValue::novice(3));
        before[native] = first.getActualSkillValue(skill).level();
    }
    const Mastery classCap = first.maxSkillMastery(SKILL_ARMSMASTER);
    const Color naturalTrainingColor = GetSkillColor(first, SKILL_ARMSMASTER, MASTERY_GRANDMASTER);
    ASSERT_TRUE(first.inventory.equip(ITEM_SLOT_MAIN_HAND, Item(static_cast<ItemId>(1)))); // Native plain sword.
    const int naturalDamageBonus = first.GetSkillBonus(ATTRIBUTE_MELEE_DMG_BONUS);
    const Duration naturalRecovery = first.GetAttackRecoveryTime(false);
    Item ring(ITEM_MM8_WARLORDS_RING);
    ring.SetIdentified();
    ASSERT_TRUE(first.inventory.equip(ITEM_SLOT_RING1, ring));
    EXPECT_EQ(first.GetSkillBonus(ATTRIBUTE_MELEE_DMG_BONUS), naturalDamageBonus + 30); // Rank 15, GM's double damage.
    EXPECT_LT(first.GetAttackRecoveryTime(false), naturalRecovery);
    for (int native = 0; native < 39; ++native) {
        const Skill skill = *mm8::engineSkill(native);
        const bool physical = native <= 11 || native == 27 || native == 32 || native == 33;
        SCOPED_TRACE(native);
        if (skill == SKILL_ARMSMASTER)
            EXPECT_EQ(first.getActualSkillValue(skill), CombinedSkillValue(15, MASTERY_GRANDMASTER));
        else
            EXPECT_EQ(first.getActualSkillValue(skill).level(), before[native] + (physical ? 5 : 0));
        EXPECT_EQ(first.getSkillValue(skill), CombinedSkillValue::novice(3));
    }
    EXPECT_EQ(first.maxSkillMastery(SKILL_ARMSMASTER), classCap);
    EXPECT_EQ(GetSkillColor(first, SKILL_ARMSMASTER, MASTERY_GRANDMASTER), naturalTrainingColor);
    EXPECT_EQ(GetSkillColor(first, SKILL_DIPLOMACY, MASTERY_NOVICE), ui_character_skillinfo_cant_learn);
    first.setSkillValue(SKILL_AXE, CombinedSkillValue::none());
    EXPECT_EQ(first.getActualSkillValue(SKILL_AXE), CombinedSkillValue::none());
    first.setSkillValue(SKILL_ARMSMASTER, CombinedSkillValue::none());
    EXPECT_EQ(first.getActualSkillValue(SKILL_ARMSMASTER), CombinedSkillValue(15, MASTERY_GRANDMASTER));
    EXPECT_EQ(first.getSkillValue(SKILL_ARMSMASTER), CombinedSkillValue::none());
    first.inventory.entry(ITEM_SLOT_RING1)->flags |= ITEM_BROKEN;
    EXPECT_EQ(first.getActualSkillValue(SKILL_ARMSMASTER), CombinedSkillValue::none());
    first.inventory.entry(ITEM_SLOT_RING1)->flags &= ~ITEM_BROKEN;
    Item transferred = first.inventory.take(first.inventory.entry(ITEM_SLOT_RING1));
    EXPECT_EQ(first.getActualSkillValue(SKILL_ARMSMASTER), CombinedSkillValue::none());
    ASSERT_TRUE(second.inventory.equip(ITEM_SLOT_RING1, transferred));
    EXPECT_EQ(second.getActualSkillValue(SKILL_ARMSMASTER), CombinedSkillValue(15, MASTERY_GRANDMASTER));
    second.setSkillValue(SKILL_ARMSMASTER, CombinedSkillValue(17, MASTERY_GRANDMASTER));
    EXPECT_EQ(second.getActualSkillValue(SKILL_ARMSMASTER), CombinedSkillValue(22, MASTERY_GRANDMASTER));
}

GAME_TEST(MM8WarlordRing, ThreeDistinctRingsUpgradeMeditationAndDeduplicateBonuses) {
    createArcomageHero(game);
    Character &character = pParty->pCharacters[0];
    character.inventory.clear();
    for (int native = 0; native < 39; ++native)
        character.setSkillValue(*mm8::engineSkill(native), CombinedSkillValue::novice(3));
    character.setSkillValue(SKILL_FIRE, CombinedSkillValue::none());
    const int skillPoints = character.uSkillPoints;
    for (int index = 0; index < 3; ++index) {
        Item ring(static_cast<ItemId>(797 + index));
        ring.SetIdentified();
        ASSERT_TRUE(character.inventory.equip(static_cast<ItemSlot>(static_cast<int>(ITEM_SLOT_RING1) + index), ring));
    }
    for (int native = 0; native < 39; ++native) {
        const Skill skill = *mm8::engineSkill(native);
        SCOPED_TRACE(native);
        if (skill == SKILL_FIRE) {
            EXPECT_EQ(character.getActualSkillValue(skill), CombinedSkillValue::none());
            EXPECT_EQ(character.getSkillValue(skill), CombinedSkillValue::none());
            continue;
        }
        const bool special = skill == SKILL_ARMSMASTER || skill == SKILL_ALCHEMY || skill == SKILL_MEDITATION;
        EXPECT_EQ(character.getActualSkillValue(skill), CombinedSkillValue(special ? 15 : 8,
                  special ? MASTERY_GRANDMASTER : MASTERY_NOVICE));
        EXPECT_EQ(character.getSkillValue(skill), CombinedSkillValue::novice(3));
    }
    EXPECT_EQ(character.uSkillPoints, skillPoints);
    character.setSkillValue(SKILL_MEDITATION, CombinedSkillValue(21, MASTERY_GRANDMASTER));
    EXPECT_EQ(character.getActualSkillValue(SKILL_MEDITATION), CombinedSkillValue(26, MASTERY_GRANDMASTER));
    character.inventory.entry(ITEM_SLOT_RING1)->flags |= ITEM_BROKEN; // Broken sapphire means the set is incomplete.
    EXPECT_EQ(character.getActualSkillValue(SKILL_AIR), CombinedSkillValue::novice(3));
    EXPECT_EQ(character.getActualSkillValue(SKILL_MEDITATION), CombinedSkillValue(26, MASTERY_GRANDMASTER));
    character.inventory.clear();
    character.setSkillValue(SKILL_MEDITATION, CombinedSkillValue::novice(3));
    for (int index = 0; index < 3; ++index) {
        Item duplicate(ITEM_MM8_WARLORDS_RING);
        duplicate.SetIdentified();
        ASSERT_TRUE(character.inventory.equip(static_cast<ItemSlot>(static_cast<int>(ITEM_SLOT_RING1) + index), duplicate));
    }
    EXPECT_EQ(character.getActualSkillValue(SKILL_MEDITATION), CombinedSkillValue::novice(3));
    EXPECT_EQ(character.getActualSkillValue(SKILL_ALCHEMY), CombinedSkillValue::novice(3));
    EXPECT_EQ(character.getActualSkillValue(SKILL_ARMSMASTER), CombinedSkillValue(15, MASTERY_GRANDMASTER));
}

GAME_TEST(MM8WarlordRing, EachRingAddsItsOwnBonusOnlyWhileWornAndWhole) {
    // Championship rings in the backpack do nothing. Worn, each ring adds five ranks to its own learned category and
    // grants its special skill, the full set grants all three special skills at Grandmaster, and a broken ring stops
    // counting.
    constexpr std::array<Skill, 6> watched = {SKILL_AIR, SKILL_MERCHANT, SKILL_SWORD, SKILL_MEDITATION, SKILL_ALCHEMY, SKILL_ARMSMASTER};
    using Skills = std::array<CombinedSkillValue, 6>;
    const CombinedSkillValue none = CombinedSkillValue::none();
    const CombinedSkillValue three = CombinedSkillValue::novice(3);
    const CombinedSkillValue eight = CombinedSkillValue::novice(8);
    const CombinedSkillValue master10(10, MASTERY_MASTER);
    const CombinedSkillValue master15(15, MASTERY_MASTER);
    const CombinedSkillValue grandmaster15(15, MASTERY_GRANDMASTER);
    const Skills plain = {three, three, three, none, none, none};
    constexpr ItemId magister = static_cast<ItemId>(797);
    constexpr ItemId architect = static_cast<ItemId>(798);
    constexpr ItemId warlord = ITEM_MM8_WARLORDS_RING;
    struct Case {
        std::vector<ItemId> rings;
        std::vector<Skills> worn; // After each ring goes on, then after the first ring breaks.
    };
    const std::array<Case, 4> cases = {
        Case{{magister}, {Skills{eight, three, three, master10, none, none}, plain}},
        Case{{architect}, {Skills{three, eight, three, none, grandmaster15, none}, plain}},
        Case{{warlord}, {Skills{three, three, eight, none, none, grandmaster15}, plain}},
        Case{{magister, architect, warlord}, {Skills{eight, three, three, master10, none, none},
                                              Skills{eight, eight, three, master15, grandmaster15, none},
                                              Skills{eight, eight, eight, grandmaster15, grandmaster15, grandmaster15},
                                              Skills{three, eight, eight, none, grandmaster15, grandmaster15}}},
    };
    for (const Case &current : cases) {
        SCOPED_TRACE(current.rings.size());
        SCOPED_TRACE(std::to_underlying(current.rings.front()));
        test.prepareForNextTest();
        createArcomageHero(game);
        Character &hero = pParty->pCharacters[0];
        hero.inventory.clear();
        for (Skill skill : watched)
            hero.setSkillValue(skill, CombinedSkillValue::none());
        for (Skill skill : {SKILL_AIR, SKILL_MERCHANT, SKILL_SWORD})
            hero.setSkillValue(skill, CombinedSkillValue::novice(3)); // One learned skill per ring category.
        for (ItemId id : current.rings) {
            Item ring;
            mm8::setItemIdIntoNull(&ring, id, std::to_underlying(ITEM_IDENTIFIED));
            ASSERT_TRUE(hero.inventory.tryAdd(ring));
        }
        game.goToInventory(0);
        auto skillTape = charTapes.custom(0, [watched](const Character &character) {
            Skills result;
            for (size_t i = 0; i < watched.size(); ++i)
                result[i] = character.getActualSkillValue(watched[i]);
            return result;
        });
        auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
        test.startTaping();
        game.tick(); // Record the initial state.
        std::vector<ItemId> expectedHeld = {ITEM_NULL};
        for (ItemId id : current.rings) {
            const InventoryEntry stored = hero.inventory.find(id);
            ASSERT_TRUE(stored);
            ASSERT_EQ(stored.zone(), INVENTORY_ZONE_GRID);
            game.pressAndReleaseButton(BUTTON_LEFT, characterInventoryGridOrigin(GameTitle::MM8) + stored.geometry().topLeft() * 32 + Pointi(16, 16));
            game.tick();
            game.pressAndReleaseButton(BUTTON_LEFT, {540, 180}); // The paperdoll body.
            game.tick();
            expectedHeld.insert(expectedHeld.end(), {id, ITEM_NULL});
        }
        InventoryEntry first = hero.inventory.find(current.rings.front());
        ASSERT_TRUE(first);
        ASSERT_NE(first.zone(), INVENTORY_ZONE_GRID);
        first->flags |= ITEM_BROKEN; // Declared fixture, nothing in MM8 breaks a ring above item 151.
        game.tick();
        test.stopTaping();
        std::vector<Skills> expectedSkills = {plain};
        expectedSkills.insert(expectedSkills.end(), current.worn.begin(), current.worn.end());
        EXPECT_EQ(std::vector(skillTape.begin(), skillTape.end()), expectedSkills);
        EXPECT_EQ(std::vector(heldTape.begin(), heldTape.end()), expectedHeld);
    }
}

GAME_TEST(MM8WarlordRing, SkillsTabListsWhatAWholeRingGrantsOnlyWhileItIsWorn) {
    // The skills tab kept the rows it was opened with. A ring put on there didn't list the Armsmaster it grants, and a
    // ring taken off there left an Armsmaster row at rank 0.
    constexpr std::array<Skill, 2> watched = {SKILL_SWORD, SKILL_ARMSMASTER};
    const std::string sword3 = skillTabRow(SKILL_SWORD, CombinedSkillValue::novice(3));
    const std::string sword8 = skillTabRow(SKILL_SWORD, CombinedSkillValue::novice(8));
    const std::string armsmaster = skillTabRow(SKILL_ARMSMASTER, CombinedSkillValue(15, MASTERY_GRANDMASTER));
    for (bool broken : {false, true}) {
        SCOPED_TRACE(broken);
        test.prepareForNextTest();
        createArcomageHero(game);
        Character &hero = pParty->pCharacters[0];
        hero.inventory.clear();
        hero.setSkillValue(SKILL_SWORD, CombinedSkillValue::novice(3));
        hero.setSkillValue(SKILL_ARMSMASTER, CombinedSkillValue::none());
        hero.uSkillPoints = 20;
        Item ring;
        // Nothing in MM8 breaks a ring above item 151, so a broken championship ring is a declared fixture.
        mm8::setItemIdIntoNull(&ring, ITEM_MM8_WARLORDS_RING, std::to_underlying(ITEM_IDENTIFIED) | (broken ? std::to_underlying(ITEM_BROKEN) : 0));
        const InventoryEntry stored = hero.inventory.tryAdd(ring);
        ASSERT_TRUE(stored);
        const Pointi storedCell = characterInventoryGridOrigin(GameTitle::MM8) + stored.geometry().topLeft() * 32 + Pointi(16, 16);
        game.goToInventory(0);
        auto textTape = tapes.drawnTexts();
        auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
        auto trainedTape = charTapes.custom(0, [](const Character &character) { return character.getSkillValue(SKILL_ARMSMASTER); });
        auto pointsTape = charTapes.custom(0, [](const Character &character) { return character.uSkillPoints; });
        test.startTaping();
        game.pressGuiButton("CharacterWindow_Skills");
        game.tick();
        game.pressGuiButton("CharacterWindow_Inventory");
        game.tick();
        game.pressAndReleaseButton(BUTTON_LEFT, storedCell);
        game.tick();
        game.pressGuiButton("CharacterWindow_Skills");
        game.tick();
        game.pressAndReleaseButton(BUTTON_LEFT, {540, 180}); // The paperdoll body, next to the open skills tab.
        game.tick();
        game.pressGuiButton("CharacterWindow_Inventory");
        game.tick();
        game.pressGuiButton("CharacterWindow_Skills");
        game.tick();
        if (!broken) {
            game.pressGuiButton("CharacterSkill_35"); // Armsmaster, which the ring grants and nobody taught.
            game.tick();
        }
        game.pressAndReleaseButton(BUTTON_LEFT, {610, 310}); // Shows the rings on the paperdoll.
        game.tick();
        game.pressAndReleaseButton(BUTTON_LEFT, {506, 218}); // The first ring slot.
        game.tick();
        test.stopTaping();
        if (broken)
            EXPECT_EQ(skillTabScreens(textTape, watched), (std::vector<std::vector<std::string>>{{sword3}}));
        else
            EXPECT_EQ(skillTabScreens(textTape, watched), (std::vector<std::vector<std::string>>{{sword3}, {sword8, armsmaster}, {sword3}}));
        EXPECT_EQ(heldTape, tape(ITEM_NULL, ITEM_MM8_WARLORDS_RING, ITEM_NULL, ITEM_MM8_WARLORDS_RING));
        EXPECT_EQ(trainedTape, tape(CombinedSkillValue::none()));
        EXPECT_EQ(pointsTape, tape(20));
    }
}

GAME_TEST(MM8WarlordRing, OverlappingRingsAddFiveRanksOnceOnTheSkillsTab) {
    // Rings whose categories overlap add five ranks to a skill they share once, a second copy of a ring adds nothing,
    // and a learned rank above a ring's floor keeps its five and takes the ring's mastery.
    constexpr std::array<Skill, 5> watched = {SKILL_SWORD, SKILL_BODYBUILDING, SKILL_MERCHANT, SKILL_ARMSMASTER, SKILL_ALCHEMY};
    const std::string sword3 = skillTabRow(SKILL_SWORD, CombinedSkillValue::novice(3));
    const std::string sword8 = skillTabRow(SKILL_SWORD, CombinedSkillValue::novice(8));
    const std::string bodybuilding3 = skillTabRow(SKILL_BODYBUILDING, CombinedSkillValue::novice(3));
    const std::string bodybuilding8 = skillTabRow(SKILL_BODYBUILDING, CombinedSkillValue::novice(8));
    const std::string merchant3 = skillTabRow(SKILL_MERCHANT, CombinedSkillValue::novice(3));
    const std::string merchant8 = skillTabRow(SKILL_MERCHANT, CombinedSkillValue::novice(8));
    const std::string armsmaster12 = skillTabRow(SKILL_ARMSMASTER, CombinedSkillValue(12, MASTERY_EXPERT));
    const std::string armsmaster17 = skillTabRow(SKILL_ARMSMASTER, CombinedSkillValue(17, MASTERY_GRANDMASTER));
    const std::string alchemy15 = skillTabRow(SKILL_ALCHEMY, CombinedSkillValue(15, MASTERY_GRANDMASTER));
    using Screens = std::vector<std::vector<std::string>>;
    const Screens plain = {{sword3, bodybuilding3, merchant3, armsmaster12}};
    constexpr ItemId architect = static_cast<ItemId>(798);
    constexpr ItemId warlord = ITEM_MM8_WARLORDS_RING;
    struct Case {
        std::array<ItemId, 2> rings;
        Screens worn; // After each ring goes on.
    };
    const std::array<Case, 2> cases = {
        Case{{architect, warlord}, {{sword3, bodybuilding8, merchant8, armsmaster12, alchemy15},
                                    {sword8, bodybuilding8, merchant8, armsmaster17, alchemy15}}},
        Case{{warlord, warlord}, {{sword8, bodybuilding8, merchant3, armsmaster17}}},
    };
    for (const Case &current : cases) {
        SCOPED_TRACE(std::to_underlying(current.rings.front()));
        test.prepareForNextTest();
        createArcomageHero(game);
        Character &hero = pParty->pCharacters[0];
        hero.inventory.clear();
        for (Skill skill : watched)
            hero.setSkillValue(skill, CombinedSkillValue::none());
        for (Skill skill : {SKILL_SWORD, SKILL_BODYBUILDING, SKILL_MERCHANT})
            hero.setSkillValue(skill, CombinedSkillValue::novice(3));
        hero.setSkillValue(SKILL_ARMSMASTER, CombinedSkillValue(12, MASTERY_EXPERT));
        std::vector<Pointi> cells;
        for (ItemId id : current.rings) {
            Item ring;
            mm8::setItemIdIntoNull(&ring, id, std::to_underlying(ITEM_IDENTIFIED));
            const InventoryEntry stored = hero.inventory.tryAdd(ring);
            ASSERT_TRUE(stored);
            cells.push_back(characterInventoryGridOrigin(GameTitle::MM8) + stored.geometry().topLeft() * 32 + Pointi(16, 16));
        }
        game.goToInventory(0);
        auto textTape = tapes.drawnTexts();
        auto wornTape = charTapes.custom(0, [](const Character &character) {
            int count = 0;
            for (ItemSlot slot : allRingSlots())
                count += static_cast<bool>(character.inventory.entry(slot));
            return count;
        });
        test.startTaping();
        game.pressGuiButton("CharacterWindow_Skills");
        game.tick();
        for (Pointi cell : cells) {
            game.pressGuiButton("CharacterWindow_Inventory");
            game.tick();
            game.pressAndReleaseButton(BUTTON_LEFT, cell);
            game.tick();
            game.pressAndReleaseButton(BUTTON_LEFT, {540, 180}); // The paperdoll body.
            game.tick();
            game.pressGuiButton("CharacterWindow_Skills");
            game.tick();
        }
        test.stopTaping();
        Screens expected = plain;
        expected.insert(expected.end(), current.worn.begin(), current.worn.end());
        EXPECT_EQ(skillTabScreens(textTape, watched), expected);
        EXPECT_EQ(wornTape, tape(0, 1, 2));
    }
}

static void captureArcomageProgress(EngineController &game, const char *suffix) {
    const char *base = std::getenv("ARCOMAGE_PROGRESS_CAPTURE_BASE");
    if (!base)
        return;
    const std::string path = std::string(base) + "-" + suffix + ".png";
    ASSERT_TRUE(isOffscreenCapturePath(path.c_str()));
    ASSERT_FALSE(std::filesystem::exists(path));
    writeOffscreenCapture(path.c_str(), drawOffscreenGameFrame(game, true));
}

static void leaveArcomageTavern(EngineController &game) {
    for (int i = 0; i < 4 && current_screen_type != SCREEN_GAME; ++i) {
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
    }
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

static void openFirstMM8ChampionshipProgress(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(enterFirstArcomageTavern(game));
    game.pressGuiButton("HouseDialogue_Option3");
    game.tick(2);
    const auto options = window_SpeakInHouse->listDialogueOptions();
    auto progress = std::ranges::find(options, DIALOGUE_TAVERN_ARCOMAGE_PROGRESS);
    ASSERT_NE(progress, options.end());
    game.pressGuiButton(fmt::format("HouseDialogue_Option{}", progress - options.begin()));
    game.tick(2);
}

GAME_TEST(MM8Arcomage, ProgressUsesNativeElevenVenuesAndBarkeepAndJournalInputs) {
    createArcomageHero(game);
    for (bool &won : pParty->pArcomageWins)
        won = true; // MM7's thirteen-venue ledger must not count toward native MM8 progress.
    EXPECT_EQ(remainingArcomageTaverns().size(), 11u);
    EXPECT_TRUE(arcomageChampionshipJournalEntries().empty());
    auto initial = tapes.drawnTexts();
    test.startTaping();
    openFirstMM8ChampionshipProgress(game);
    captureArcomageProgress(game, "barkeep");
    EXPECT_TRUE(std::ranges::any_of(initial.flatten(), [](const DrawnText &text) {
        return text.text.find("0 / 11 inns won") != std::string::npos;
    }));
    test.stopTaping();
    leaveArcomageTavern(game);
    pParty->pArcomageWins.fill(false);
    game.runGameRoutine([] { runEvent(EvtContext(EVT_SOURCE_GLOBAL, 597)); }); // Native Tonk offer.
    game.tick();
    ASSERT_TRUE(pParty->_questBits[static_cast<QuestBit>(mm8::kArcomageActiveQuest)]);
    EXPECT_EQ(arcomageChampionshipJournalEntries().size(), 12u);
    const HouseId first = static_cast<HouseId>(mm8::kFirstArcomageTavern);
    const HouseId second = static_cast<HouseId>(mm8::kFirstArcomageTavern + 1);
    recordArcomageGameResult(first, true);
    recordArcomageGameResult(second, false);
    const auto remaining = remainingArcomageTaverns();
    ASSERT_EQ(remaining.size(), 10u);
    EXPECT_EQ(std::ranges::find(remaining, first), remaining.end());
    EXPECT_NE(std::ranges::find(remaining, second), remaining.end());
    auto updated = initial;
    test.startTaping();
    openFirstMM8ChampionshipProgress(game);
    EXPECT_TRUE(std::ranges::any_of(updated.flatten(), [](const DrawnText &text) {
        return text.text.find("1 / 11 inns won") != std::string::npos;
    }));
    test.stopTaping();
    leaveArcomageTavern(game);

    // Ordinary map changes retain the native venue ledger and rebuilt progress UI.
    game.teleportTo(pMapTable->GetMapInfo("out02.odm"), Vec3f(8609, -15609, 265), 0);
    game.teleportTo(pMapTable->GetMapInfo("out01.odm"), Vec3f(2648, 11200, 736), 0);
    EXPECT_EQ(remainingArcomageTaverns(), remaining);
    openFirstMM8ChampionshipProgress(game);
    EXPECT_EQ(remainingArcomageTaverns(), remaining);
    leaveArcomageTavern(game);
    const auto entries = arcomageChampionshipJournalEntries();
    ASSERT_EQ(entries.size(), 11u);
    auto journal = initial;
    test.startTaping();
    game.pressAndReleaseKey(PlatformKey::KEY_Q);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_BOOKS);
    captureArcomageProgress(game, "journal-first");
    for (size_t page = 0; page < entries.size(); ++page) {
        if (page == 0)
            game.pressAndReleaseKey(PlatformKey::KEY_RIGHT);
        else
            game.pressGuiButton("QuestBook_NextPage");
        game.tick(4);
        if (page == 0)
            captureArcomageProgress(game, "journal-second");
    }
    for (size_t i = 1; i < entries.size(); ++i)
        EXPECT_TRUE(std::ranges::any_of(journal.flatten(), [&](const DrawnText &text) {
            return text.text.find(entries[i]) != std::string::npos;
        })) << entries[i];
    test.stopTaping();
    game.pressGuiButton("QuestBook_PreviousPage");
    game.tick(4);
    game.pressGuiButton("QuestBook_Close");
    game.tick();
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
    for (int house = mm8::kFirstArcomageTavern; house <= mm8::kLastArcomageTavern; ++house)
        recordArcomageGameResult(static_cast<HouseId>(house), true);
    ASSERT_EQ(arcomageChampionshipJournalEntries().size(), 1u);
    game.runGameRoutine([] { runEvent(EvtContext(EVT_SOURCE_GLOBAL, 597)); });
    game.tick();
    ASSERT_TRUE(pParty->_questBits[static_cast<QuestBit>(mm8::kArcomageRewardQuest)]);
    EXPECT_TRUE(arcomageChampionshipJournalEntries().empty());

    // Reopen after the actual championship hand-in, keeping the native quest and award state intact.
    const std::string questTitle = localization->str(LSTR_CURRENT_QUESTS);
    auto completed = tapes.allGUIWindowsText();
    test.startTaping();
    game.pressAndReleaseKey(PlatformKey::KEY_Q);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_BOOKS);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_QUEST_BOOK);
    EXPECT_TRUE(completed.back().contains(questTitle));
    for (const std::string &entry : entries)
        EXPECT_FALSE(completed.back().contains([&](const std::string &text) { return text.find(entry) != std::string::npos; })) << entry;
    game.pressGuiButton("QuestBook_Close");
    game.tick(2);
    test.stopTaping();
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_TRUE(pParty->_questBits[static_cast<QuestBit>(mm8::kArcomageRewardQuest)]);

    // Independently declare the native quest view empty; this is not a claim that unrelated campaign quests were completed.
    // Only text-bearing bits change. The title's completed championship reward bit and awards remain intact.
    ASSERT_TRUE(pQuestTable[static_cast<QuestBit>(mm8::kArcomageRewardQuest)].empty());
    for (QuestBit bit : pQuestTable.indices())
        if (!pQuestTable[bit].empty())
            pParty->_questBits.reset(bit);
    auto emptyText = completed;
    auto emptyDrawn = initial;
    auto emptySounds = tapes.sounds();
    test.startTaping();
    game.pressAndReleaseKey(PlatformKey::KEY_Q);
    game.tick(2);
    const auto expectEmpty = [&] {
        ASSERT_EQ(current_screen_type, SCREEN_BOOKS);
        ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_QUEST_BOOK);
        EXPECT_TRUE(emptyText.back().contains(questTitle));
        EXPECT_FALSE(emptyDrawn.back().contains([](const DrawnText &text) { return text.position == Pointi(1, 0); }));
        for (const std::string &entry : entries)
            EXPECT_FALSE(emptyText.back().contains([&](const std::string &text) { return text.find(entry) != std::string::npos; })) << entry;
    };
    expectEmpty();
    game.pressGuiButton("QuestBook_PreviousPage");
    game.tick(4);
    expectEmpty();
    game.pressGuiButton("QuestBook_NextPage");
    game.tick(4);
    expectEmpty();
    game.pressGuiButton("QuestBook_Close");
    game.tick(2);
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(mm8::kArcomageRewardQuest)]);
    EXPECT_TRUE(arcomageChampionshipJournalEntries().empty());
    const auto bookSoundIds = emptySounds.flatten().filter([](SoundId id) {
        return id == static_cast<SoundId>(163) || id == static_cast<SoundId>(164);
    });
    EXPECT_EQ(bookSoundIds, tape(static_cast<SoundId>(163), static_cast<SoundId>(164)));
}

enum class MatchOutcome {
    LOSS,
    WIN
};

static void finishArcomageMatch(EngineController &game, MatchOutcome outcome) {
    if (outcome == MatchOutcome::WIN) {
        // Declared closing position, finished by one ordinary card click.
        max_tower_height = 100;
        am_Players[0].tower_height = 40;
        am_Players[1].tower_height = 5;
        am_Players[1].wall_height = 30;
        am_Players[0].resource_gems = 30;
        am_Players[0].cards_at_hand[0] = 95; // Hits the tower for eight while the player's tower tops the enemy wall.
        ASSERT_NO_FATAL_FAILURE(clickArcomageCard(game, 0));
        for (int frame = 0; frame < 256 && !pArcomageGame->_gameOver; ++frame)
            game.tick();
        ASSERT_TRUE(pArcomageGame->_gameOver);
        ASSERT_EQ(pArcomageGame->_gameWinner, 1);
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE); // Leaves the victory screen.
    } else {
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE); // Confirms the resignation.
    }
    for (int frame = 0; frame < 60 && pArcomageGame->_gameInProgress; ++frame)
        game.tick();
    ASSERT_FALSE(pArcomageGame->_gameInProgress);
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
}

static void playFirstTavernMatch(EngineController &game, MatchOutcome outcome) {
    ASSERT_NO_FATAL_FAILURE(enterFirstArcomageTavern(game));
    ASSERT_NO_FATAL_FAILURE(startArcomageMatch(game));
    ASSERT_NO_FATAL_FAILURE(finishArcomageMatch(game, outcome));
    ASSERT_NO_FATAL_FAILURE(leaveArcomageTavern(game));
}

static constexpr int kRewardChest = 18;
static constexpr int kTonk = 410;

static void goToRavenshore(EngineController &game) {
    game.teleportTo(pMapTable->GetMapInfo("out02.odm"), Vec3f(8609, -15609, 265), 0);
    game.goToGame();
}

static void goToDaggerWound(EngineController &game) {
    game.teleportTo(pMapTable->GetMapInfo("out01.odm"), Vec3f(2648, 11200, 736), 0);
    game.goToGame();
}

static void winEveryInnByDeclaration() {
    for (int house = mm8::kFirstArcomageTavern; house <= mm8::kLastArcomageTavern; ++house)
        recordArcomageGameResult(static_cast<HouseId>(house), true);
}

static void useOutdoorFace(EngineController &game, int eventId) {
    ASSERT_EQ(uCurrentlyLoadedLevelType, LEVEL_OUTDOOR);
    for (const auto &face : pOutdoor->faces) {
        if (face.eventId != eventId || !face.Visible() || !face.Clickable() ||
            (face.attributes & FACE_EVENT_IS_HINT) || face.facePlane.normal.xy().length() < 0.5f)
            continue;
        const Vec3f center = face.boundingBox.center();
        const Vec2f normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
        float floor = center.z;
        for (int vertex : face.vertexIds)
            floor = std::min(floor, pOutdoor->vertices[vertex].z);
        const int distance = eventId == 99 ? 320 : 150; // The low reward chest sits below the party's level gaze.
        const Vec3f stand(center.x + normal.x * distance, center.y + normal.y * distance, floor + 1);
        const int yaw = std::lround(std::atan2(-normal.y, -normal.x) * 180 / std::numbers::pi);
        const int pitch = std::clamp<int>(std::lround(std::atan2(center.z - stand.z - pParty->eyeLevel, distance) *
            180 / std::numbers::pi), -40, 40);
        pParty->velocity = Vec3f();
        game.teleportTo(engine->_currentLoadedMapId, stand, yaw, pitch);
        pParty->velocity = Vec3f();
        game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
        game.tick(2);
        return;
    }
    FAIL() << "No clickable outdoor face runs event " << eventId;
}

static std::string tonkTopic() {
    if (!pDialogueWindow)
        return {};
    const auto button = std::ranges::find_if(pDialogueWindow->vButtons, [](const GUIButton *candidate) {
        return candidate->msg == UIMSG_SelectHouseNPCDialogueOption &&
            candidate->msg_param == std::to_underlying(DIALOGUE_SCRIPTED_LINE_2);
    });
    return button == pDialogueWindow->vButtons.end() ? std::string() : (*button)->id;
}

static void talkToTonk(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(useOutdoorFace(game, 47)); // Event 48's house instruction is an unreachable tail after Exit.
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    ASSERT_EQ(window_SpeakInHouse->houseId(), static_cast<HouseId>(262));
    const auto npc = std::ranges::find(houseNpcs, &pNPCStats->pNPCData[kTonk], &HouseNpcDesc::npc);
    ASSERT_NE(npc, houseNpcs.end());
    const int index = static_cast<int>(npc - houseNpcs.begin());
    if (currentHouseNpc != index) {
        game.pressGuiButton(fmt::format("House_Npc{}", index));
        game.tick(2);
    }
    ASSERT_EQ(houseNpcs.at(currentHouseNpc).npc, &pNPCStats->pNPCData[kTonk]);
}

static void chooseTonkTopic(EngineController &game) {
    const std::string topic = tonkTopic();
    ASSERT_FALSE(topic.empty());
    game.pressGuiButton(topic);
    game.tick(2);
}

static void openRewardChest(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(useOutdoorFace(game, 99));
    ASSERT_EQ(current_screen_type, SCREEN_CHEST);
    ASSERT_EQ(pGUIWindow_CurrentChest->chestId(), kRewardChest);
}

static Pointi rewardChestPoint(const InventoryEntry &entry) {
    return mm8ChestScreenPoint(chestTable[vChests[kRewardChest].chestTypeId].inventoryOffset +
        entry.geometry().topLeft() * 32 + Pointi(16, 16));
}

static void closeChest(EngineController &game) {
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

static void askTonk(EngineController &game) {
    // Walks into Tonk's house, picks his championship topic and leaves.
    ASSERT_NO_FATAL_FAILURE(talkToTonk(game));
    ASSERT_NO_FATAL_FAILURE(chooseTonkTopic(game));
    game.goToGame();
}

static void takeRewardRing(EngineController &game) {
    // Clicks the Warlord's Ring out of the open reward chest and stows it with the first portrait.
    const InventoryEntry ring = vChests[kRewardChest].inventory.find(ITEM_MM8_WARLORDS_RING);
    ASSERT_TRUE(ring);
    game.pressAndReleaseButton(BUTTON_LEFT, rewardChestPoint(ring));
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_MM8_WARLORDS_RING);
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
    game.tick();
}

static void leaveAndReturnToRavenshore(EngineController &game) {
    // Goes through the Ravenshore door into d09 and takes d09's exit back.
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 503, pMapTable->GetMapInfo("d09.blv")));
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 501, pMapTable->GetMapInfo("out02.odm")));
}

static std::optional<int> rewardChestRings() {
    // Warlord's Rings in the reward chest, or nothing away from Ravenshore.
    if (engine->_currentLoadedMapId != pMapTable->GetMapInfo("out02.odm") || std::ssize(vChests) <= kRewardChest)
        return std::nullopt;
    return static_cast<int>(std::ranges::distance(vChests[kRewardChest].inventory.entries(ITEM_MM8_WARLORDS_RING)));
}

static std::optional<bool> rewardChestPlaced() {
    // Whether the reward chest has laid out its items, or nothing away from Ravenshore.
    if (engine->_currentLoadedMapId != pMapTable->GetMapInfo("out02.odm") || std::ssize(vChests) <= kRewardChest)
        return std::nullopt;
    return vChests[kRewardChest].Initialized();
}

static std::vector<int> partyAutonotes() {
    std::vector<int> result;
    for (int note : pParty->autonoteIndices())
        if (pParty->hasAutonote(note))
            result.push_back(note);
    return result;
}

static bool chestOffersReroll() {
    return pGUIWindow_CurrentChest &&
        std::ranges::find(pGUIWindow_CurrentChest->vButtons, "Chest_Reroll", &GUIButton::id) != pGUIWindow_CurrentChest->vButtons.end();
}

static void openDaggerWoundRerollChest(EngineController &game) {
    // Opens the first Dagger Wound chest, whose random loot Fortune's Turn can reroll.
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
    game.teleportTo(engine->_currentLoadedMapId, Vec3f(-19212, 4872, 640), 180);
    game.pointMouseAtFace(3391);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    ASSERT_EQ(chestWindow(), 0);
}

struct RewardChestModsOn {
    std::unique_ptr<Environment> environment = Environment::createStandardEnvironment();
    std::string reroll = std::getenv("ENROTH_MM8_CHEST_REROLL") ? std::getenv("ENROTH_MM8_CHEST_REROLL") : "";
    std::string artifacts = std::getenv("ENROTH_MM8_ALL_ARTIFACTS") ? std::getenv("ENROTH_MM8_ALL_ARTIFACTS") : "";
    RewardChestModsOn() {
        environment->setenv("ENROTH_MM8_CHEST_REROLL", "1");
        environment->setenv("ENROTH_MM8_ALL_ARTIFACTS", "1");
    }
    ~RewardChestModsOn() {
        environment->setenv("ENROTH_MM8_CHEST_REROLL", reroll);
        environment->setenv("ENROTH_MM8_ALL_ARTIFACTS", artifacts);
    }
};

GAME_TEST(MM8Arcomage, PlayedMatchesUpdateNativeVenueLedgerTotalsAndAwards) {
    // A played loss counts only as a loss. The first played win at an inn pays its fee and records the inn, and a
    // repeat win there only adds to the totals.
    createArcomageHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    pParty->SetGold(0);
    auto gold = tapes.gold();
    auto wins = tapes.custom([] { return pParty->uNumArcomageWins; });
    auto losses = tapes.custom([] { return pParty->uNumArcomageLoses; });
    auto inns = tapes.custom([] { return static_cast<int>(std::ranges::count(pParty->mm8ArcomageWins, true)); });
    auto champion = tapes.questBit(static_cast<QuestBit>(mm8::kArcomageChampionQuest));
    auto innAward = charTapes.custom(0, [](const Character &character) {
        return !!character._achievedAwardsBits[static_cast<AwardId>(64)]; // Won at the first inn.
    });
    auto winsAward = charTapes.custom(0, [](const Character &character) {
        return !!character._achievedAwardsBits[static_cast<AwardId>(36)];
    });
    auto lossesAward = charTapes.custom(0, [](const Character &character) {
        return !!character._achievedAwardsBits[static_cast<AwardId>(37)];
    });
    auto sounds = tapes.sounds();
    test.startTaping();
    game.tick();
    for (MatchOutcome outcome : {MatchOutcome::LOSS, MatchOutcome::WIN, MatchOutcome::WIN})
        ASSERT_NO_FATAL_FAILURE(playFirstTavernMatch(game, outcome));
    test.stopTaping();
    EXPECT_CONTAINS(sounds.flatten(), mm8::nativeArcomageSound(SOUND_deal));
    EXPECT_EQ(gold, tape(0, 600)); // The first inn's native fee.
    EXPECT_EQ(wins, tape(0, 1, 2));
    EXPECT_EQ(losses, tape(0, 1));
    EXPECT_EQ(inns, tape(0, 1));
    EXPECT_EQ(champion, tape(false));
    EXPECT_EQ(innAward, tape(false, true));
    EXPECT_EQ(winsAward, tape(false, true));
    EXPECT_EQ(lossesAward, tape(false, true));
}

GAME_TEST(MM8Arcomage, RewardChestRefusesThenRetriesAFullChestAndClaimsTheRingOnce) {
    // The reward chest stays shut until Tonk's hand-in. A chest too full for the ring gets it on the first open after
    // room is made, and once taken it never comes back.
    createArcomageHero(game);
    goToRavenshore(game);
    auto rings = tapes.custom([] {
        return static_cast<int>(std::ranges::distance(vChests[kRewardChest].inventory.entries(ITEM_MM8_WARLORDS_RING)));
    });
    auto claimed = tapes.custom([] { return pParty->warlordRingClaimed; });
    auto carried = charTapes.hasItem(0, ITEM_MM8_WARLORDS_RING);
    test.startTaping();
    ASSERT_NO_FATAL_FAILURE(useOutdoorFace(game, 99));
    EXPECT_EQ(current_screen_type, SCREEN_GAME); // The chest's event wants the championship award.
    winEveryInnByDeclaration(); // Declared fixture standing in for eleven played inn wins.
    ASSERT_NO_FATAL_FAILURE(talkToTonk(game));
    ASSERT_NO_FATAL_FAILURE(chooseTonkTopic(game));
    game.goToGame();
    ASSERT_TRUE(pParty->pCharacters[0]._achievedAwardsBits[static_cast<AwardId>(mm8::kArcomageChampionAward)]);
    vChests[kRewardChest].inventory.clear(); // Declared full chest, as in a save from before the ring existed.
    Item amber;
    mm8::setItemIdIntoNull(&amber, static_cast<ItemId>(180)); // One native inventory cell.
    while (vChests[kRewardChest].inventory.tryAdd(amber)) {}
    ASSERT_NO_FATAL_FAILURE(openRewardChest(game));
    game.pressAndReleaseButton(BUTTON_LEFT, rewardChestPoint(*vChests[kRewardChest].inventory.entries().begin()));
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, static_cast<ItemId>(180));
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1); // The portrait takes the held amber.
    game.tick();
    ASSERT_NO_FATAL_FAILURE(closeChest(game));
    ASSERT_NO_FATAL_FAILURE(openRewardChest(game));
    const InventoryEntry ring = vChests[kRewardChest].inventory.find(ITEM_MM8_WARLORDS_RING);
    ASSERT_TRUE(ring);
    game.pressAndReleaseButton(BUTTON_LEFT, rewardChestPoint(ring));
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_MM8_WARLORDS_RING);
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
    game.tick();
    ASSERT_NO_FATAL_FAILURE(closeChest(game));
    ASSERT_NO_FATAL_FAILURE(openRewardChest(game));
    ASSERT_NO_FATAL_FAILURE(closeChest(game));
    EXPECT_EQ(rings, tape(0, 1, 0));
    EXPECT_EQ(claimed, tape(false, true));
    EXPECT_EQ(carried, tape(false, true));
}

GAME_TEST(MM8Arcomage, WinsAfterTheHandInAddToTotalsButPayNoSecondReward) {
    // After Tonk's hand-in another played win only adds to the totals. It pays no inn fee, experience or award again,
    // and Tonk offers no second hand-in.
    createArcomageHero(game);
    winEveryInnByDeclaration(); // Declared fixture standing in for eleven played inn wins.
    goToRavenshore(game);
    ASSERT_NO_FATAL_FAILURE(talkToTonk(game));
    ASSERT_NO_FATAL_FAILURE(chooseTonkTopic(game));
    game.goToGame();
    ASSERT_TRUE(pParty->_questBits[static_cast<QuestBit>(mm8::kArcomageRewardQuest)]);
    goToDaggerWound(game);
    auto gold = tapes.gold();
    auto wins = tapes.custom([] { return pParty->uNumArcomageWins; });
    auto experience = charTapes.experience(0);
    auto champion = tapes.questBit(static_cast<QuestBit>(mm8::kArcomageChampionQuest));
    auto handedIn = tapes.questBit(static_cast<QuestBit>(mm8::kArcomageRewardQuest));
    auto award = charTapes.custom(0, [](const Character &character) {
        return !!character._achievedAwardsBits[static_cast<AwardId>(mm8::kArcomageChampionAward)];
    });
    auto topic = tapes.custom([] { return pNPCStats->pNPCData[kTonk].dialogue_2_evt_id; });
    test.startTaping();
    ASSERT_NO_FATAL_FAILURE(playFirstTavernMatch(game, MatchOutcome::WIN));
    test.stopTaping();
    EXPECT_EQ(gold.size(), 1u);
    EXPECT_EQ(wins, tape(11, 12));
    EXPECT_EQ(experience.size(), 1u);
    EXPECT_EQ(champion, tape(false, true)); // MM8-Rel.exe 0x40ED4C raises it on every win once all eleven inns are won.
    EXPECT_EQ(handedIn, tape(true));
    EXPECT_EQ(award, tape(true));
    EXPECT_EQ(topic, tape(0u));
    goToRavenshore(game);
    ASSERT_NO_FATAL_FAILURE(talkToTonk(game));
    EXPECT_TRUE(tonkTopic().empty());
}

GAME_TEST(MM8Arcomage, TonkHandsInOnlyAfterThePlayedLastInnWin) {
    // Tonk's hand-in and the reward chest wait for the eleventh inn. Before it Tonk only offers the championship and
    // then says it isn't won, and the chest stays shut. A played win at the last inn raises the native champion bit,
    // and the hand-in then sets the native quest bits, award and experience, adds no autonote and opens the chest.
    createArcomageHero(game);
    for (int house = mm8::kFirstArcomageTavern + 1; house <= mm8::kLastArcomageTavern; ++house)
        recordArcomageGameResult(static_cast<HouseId>(house), true); // Declared fixture standing in for ten played inn wins.
    auto wins = tapes.custom([] { return pParty->uNumArcomageWins; });
    auto gold = tapes.gold();
    auto experience = charTapes.experience(0);
    auto active = tapes.questBit(static_cast<QuestBit>(mm8::kArcomageActiveQuest));
    auto champion = tapes.questBit(static_cast<QuestBit>(mm8::kArcomageChampionQuest));
    auto handedIn = tapes.questBit(static_cast<QuestBit>(mm8::kArcomageRewardQuest));
    auto award = charTapes.custom(0, [](const Character &character) {
        return !!character._achievedAwardsBits[static_cast<AwardId>(mm8::kArcomageChampionAward)];
    });
    auto autonotes = tapes.custom([] { return partyAutonotes(); });
    auto topic = tapes.custom([] { return pNPCStats->pNPCData[kTonk].dialogue_2_evt_id; });
    auto owned = tapes.totalItemCount(ITEM_MM8_WARLORDS_RING);
    auto claimed = tapes.custom([] { return pParty->warlordRingClaimed; });
    test.startTaping();
    goToRavenshore(game);
    ASSERT_NO_FATAL_FAILURE(useOutdoorFace(game, 99));
    EXPECT_EQ(current_screen_type, SCREEN_GAME); // The chest's event wants the championship award.
    ASSERT_NO_FATAL_FAILURE(askTonk(game)); // He offers the championship.
    ASSERT_NO_FATAL_FAILURE(askTonk(game)); // He says it isn't won yet.
    ASSERT_NO_FATAL_FAILURE(useOutdoorFace(game, 99));
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_NO_FATAL_FAILURE(playFirstTavernMatch(game, MatchOutcome::WIN));
    goToRavenshore(game);
    ASSERT_NO_FATAL_FAILURE(askTonk(game));
    ASSERT_NO_FATAL_FAILURE(openRewardChest(game));
    ASSERT_NO_FATAL_FAILURE(takeRewardRing(game));
    ASSERT_NO_FATAL_FAILURE(closeChest(game));
    EXPECT_EQ(wins, tape(10, 11));
    EXPECT_EQ(gold.size(), 2u);
    EXPECT_EQ(gold.delta(), 600); // The first inn's native fee.
    EXPECT_EQ(experience.size(), 2u);
    EXPECT_EQ(experience.delta(), 50000);
    EXPECT_EQ(active, tape(false, true, false));
    EXPECT_EQ(champion, tape(false, true, false));
    EXPECT_EQ(handedIn, tape(false, true));
    EXPECT_EQ(award, tape(false, true));
    EXPECT_EQ(autonotes.size(), 1u);
    EXPECT_EQ(topic, tape(597u, 0u));
    EXPECT_EQ(owned, tape(0, 1));
    EXPECT_EQ(claimed, tape(false, true));
}

static void enterArcomageInn(EngineController &game, HouseId inn) {
    // Walks up to the inn's door on its own map and turns to the barkeep.
    constexpr std::array<std::string_view, 11> maps = {"out01.odm", "out02.odm", "out03.odm", "out04.odm", "out05.odm",
        "out06.odm", "out07.odm", "out08.odm", "out13.odm", "out02.odm", "out03.odm"};
    pack_test::enterOutdoorHouse(game, maps[std::to_underlying(inn) - mm8::kFirstArcomageTavern], inn);
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    if (currentHouseNpc == -1 || houseNpcs[currentHouseNpc].type != HOUSE_PROPRIETOR) {
        const auto barkeep = std::ranges::find(houseNpcs, HOUSE_PROPRIETOR, &HouseNpcDesc::type);
        ASSERT_NE(barkeep, houseNpcs.end());
        game.pressGuiButton(fmt::format("House_Npc{}", barkeep - houseNpcs.begin()));
        game.tick();
    }
    ASSERT_EQ(houseNpcs[currentHouseNpc].type, HOUSE_PROPRIETOR);
}

static std::array<int, 11> liveArcomageRules() {
    // Victory goals, opening position and opponent skill of the match in progress.
    return {max_tower_height, max_resources_amount, start_tower_height, start_wall_height, start_quarry_level + 1,
        start_magic_level + 1, start_zoo_level + 1, start_bricks_amount, start_gems_amount, start_beasts_amount,
        opponent_mastery};
}

static std::array<int, 11> innArcomageRules(HouseId inn) {
    const ArcomageStartConditions &rules = mm8::arcomageStartConditions(inn);
    return {rules.max_tower, rules.max_resources, rules.tower_height, rules.wall_height, rules.quarry_level,
        rules.magic_level, rules.zoo_level, rules.bricks_amount, rules.gems_amount, rules.beasts_amount, rules.mastery_lvl};
}

GAME_TEST(MM8Arcomage, EveryInnPlaysByItsOwnRulesPaysOnceAndLeadsToTheRing) {
    // Each of the eleven inns deals a match under its own victory goals, opening position and opponent. A played loss
    // there only counts as a loss, the first played win pays the inn's fee and award and a second win pays nothing.
    // The first win at the last inn makes the party champion, and Tonk then hands over the Warlord's Ring.
    createArcomageHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    engine->config->debug.NoDamage.setValue(true); // Keeps monsters near the late inns from interrupting the walk-ups.
    pParty->SetGold(0);
    auto gold = tapes.gold();
    auto wins = tapes.custom([] { return pParty->uNumArcomageWins; });
    auto losses = tapes.custom([] { return pParty->uNumArcomageLoses; });
    auto wonInns = tapes.custom([] {
        std::vector<int> result;
        for (int inn = mm8::kFirstArcomageTavern; inn <= mm8::kLastArcomageTavern; ++inn)
            if (pParty->mm8ArcomageWins[inn - mm8::kFirstArcomageTavern])
                result.push_back(inn);
        return result;
    });
    auto innAwards = charTapes.custom(0, [](const Character &character) {
        int result = 0;
        for (int inn = mm8::kFirstArcomageTavern; inn <= mm8::kLastArcomageTavern; ++inn)
            result += !!character._achievedAwardsBits[static_cast<AwardId>(inn - 43)];
        return result;
    });
    auto champion = tapes.questBit(static_cast<QuestBit>(mm8::kArcomageChampionQuest));
    auto handedIn = tapes.questBit(static_cast<QuestBit>(mm8::kArcomageRewardQuest));
    auto experience = charTapes.experience(0);
    auto ring = tapes.totalItemCount(ITEM_MM8_WARLORDS_RING);
    std::set<std::array<int, 11>> rulesSeen;
    test.startTaping();
    for (int id = mm8::kFirstArcomageTavern; id <= mm8::kLastArcomageTavern; ++id) {
        const HouseId inn = static_cast<HouseId>(id);
        SCOPED_TRACE(id);
        for (MatchOutcome outcome : {MatchOutcome::LOSS, MatchOutcome::WIN, MatchOutcome::WIN}) {
            ASSERT_NO_FATAL_FAILURE(enterArcomageInn(game, inn));
            ASSERT_NO_FATAL_FAILURE(startArcomageMatch(game));
            EXPECT_EQ(liveArcomageRules(), innArcomageRules(inn));
            rulesSeen.insert(liveArcomageRules());
            ASSERT_NO_FATAL_FAILURE(finishArcomageMatch(game, outcome));
            ASSERT_NO_FATAL_FAILURE(leaveArcomageTavern(game));
        }
    }
    goToRavenshore(game);
    ASSERT_NO_FATAL_FAILURE(askTonk(game));
    ASSERT_NO_FATAL_FAILURE(openRewardChest(game));
    ASSERT_NO_FATAL_FAILURE(takeRewardRing(game));
    ASSERT_NO_FATAL_FAILURE(closeChest(game));
    EXPECT_EQ(rulesSeen.size(), 11u); // No two MM8 inns share their rules.
    // The native fees of the inns in house order, added up.
    EXPECT_EQ(gold, tape(0, 600, 1600, 3100, 4600, 7100, 12100, 15600, 19600, 25600, 27300, 29300));
    AccessibleVector<int> expectedWins;
    for (int count = 0; count <= 22; ++count)
        expectedWins.push_back(count);
    EXPECT_EQ(wins, expectedWins);
    AccessibleVector<int> expectedLosses;
    AccessibleVector<int> expectedAwards;
    AccessibleVector<std::vector<int>> expectedInns;
    expectedInns.push_back({});
    for (int count = 0; count <= 11; ++count) {
        expectedLosses.push_back(count);
        expectedAwards.push_back(count);
        if (count) {
            std::vector<int> inns = expectedInns.back();
            inns.push_back(mm8::kFirstArcomageTavern + count - 1);
            expectedInns.push_back(std::move(inns));
        }
    }
    EXPECT_EQ(losses, expectedLosses);
    EXPECT_EQ(wonInns, expectedInns);
    EXPECT_EQ(innAwards, expectedAwards);
    EXPECT_EQ(champion, tape(false, true, false));
    EXPECT_EQ(handedIn, tape(false, true));
    EXPECT_EQ(experience.delta(), 50000);
    EXPECT_EQ(ring, tape(0, 1));
}

GAME_TEST(MM8Arcomage, RavenshoreRefillPutsBackAnUntakenRingButNeverATakenOne) {
    // A Ravenshore refill restocks the reward chest. A Warlord's Ring the party left in it is put back once, and one
    // the party took never comes back.
    for (bool taken : {false, true}) {
        SCOPED_TRACE(taken);
        test.prepareForNextTest();
        createArcomageHero(game);
        engine->config->debug.NoActors.setValue(true);
        pParty->_questBits.set(static_cast<QuestBit>(59)); // The out02 door into d09 lets a party in only once the Alvar council's reward has set this bit.
        winEveryInnByDeclaration(); // Declared fixture standing in for eleven played inn wins.
        goToRavenshore(game);
        ASSERT_NO_FATAL_FAILURE(askTonk(game));
        const MapId ravenshore = pMapTable->GetMapInfo("out02.odm");
        ScopedRollback refill(&pMapTable->pInfos[ravenshore].respawnIntervalDays, 0u); // Ravenshore refills on every visit.
        auto map = tapes.map();
        auto placed = tapes.custom([] { return rewardChestPlaced(); });
        auto rings = tapes.custom([] { return rewardChestRings(); });
        auto owned = tapes.totalItemCount(ITEM_MM8_WARLORDS_RING);
        auto claimed = tapes.custom([] { return pParty->warlordRingClaimed; });
        test.startTaping();
        ASSERT_NO_FATAL_FAILURE(openRewardChest(game));
        if (taken)
            ASSERT_NO_FATAL_FAILURE(takeRewardRing(game));
        ASSERT_NO_FATAL_FAILURE(closeChest(game));
        ASSERT_NO_FATAL_FAILURE(leaveAndReturnToRavenshore(game));
        ASSERT_NO_FATAL_FAILURE(openRewardChest(game));
        ASSERT_NO_FATAL_FAILURE(closeChest(game));
        test.stopTaping();
        EXPECT_EQ(map, tape(ravenshore, pMapTable->GetMapInfo("d09.blv"), ravenshore));
        EXPECT_EQ(placed, tape<std::optional<bool>>(false, true, std::nullopt, false, true));
        if (taken) {
            EXPECT_EQ(rings, tape<std::optional<int>>(0, 1, 0, std::nullopt, 0));
            EXPECT_EQ(owned, tape(0, 1));
            EXPECT_EQ(claimed, tape(false, true));
        } else {
            EXPECT_EQ(rings, tape<std::optional<int>>(0, 1, std::nullopt, 0, 1));
            EXPECT_EQ(owned, tape(0));
            EXPECT_EQ(claimed, tape(false));
        }
    }
}

GAME_TEST(MM8Arcomage, RavenshoreRefillKeepsARingThePartyPutBack) {
    // A Ravenshore refill threw away a Warlord's Ring that the party had taken and put back into the reward chest, and
    // a taken ring never comes back, so it was gone for good. The refilled chest should still hold it, once.
    createArcomageHero(game);
    engine->config->debug.NoActors.setValue(true);
    pParty->_questBits.set(static_cast<QuestBit>(59)); // The out02 door into d09 lets a party in only once the Alvar council's reward has set this bit.
    winEveryInnByDeclaration(); // Declared fixture standing in for eleven played inn wins.
    goToRavenshore(game);
    ASSERT_NO_FATAL_FAILURE(askTonk(game));
    const MapId ravenshore = pMapTable->GetMapInfo("out02.odm");
    ScopedRollback refill(&pMapTable->pInfos[ravenshore].respawnIntervalDays, 0u); // Ravenshore refills on every visit.
    auto map = tapes.map();
    auto placed = tapes.custom([] { return rewardChestPlaced(); });
    auto rings = tapes.custom([] { return rewardChestRings(); });
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto claimed = tapes.custom([] { return pParty->warlordRingClaimed; });
    test.startTaping();
    ASSERT_NO_FATAL_FAILURE(openRewardChest(game));
    const InventoryEntry ring = vChests[kRewardChest].inventory.find(ITEM_MM8_WARLORDS_RING);
    ASSERT_TRUE(ring);
    const Pointi point = rewardChestPoint(ring);
    game.pressAndReleaseButton(BUTTON_LEFT, point);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, point); // The ring goes back where it lay.
    game.tick();
    ASSERT_NO_FATAL_FAILURE(closeChest(game));
    ASSERT_NO_FATAL_FAILURE(leaveAndReturnToRavenshore(game));
    ASSERT_NO_FATAL_FAILURE(openRewardChest(game));
    ASSERT_NO_FATAL_FAILURE(closeChest(game));
    test.stopTaping();
    EXPECT_EQ(map, tape(ravenshore, pMapTable->GetMapInfo("d09.blv"), ravenshore));
    EXPECT_EQ(placed, tape<std::optional<bool>>(false, true, std::nullopt, false, true));
    EXPECT_EQ(rings, tape<std::optional<int>>(0, 1, 0, 1, std::nullopt, 1));
    EXPECT_EQ(held, tape(ITEM_NULL, ITEM_MM8_WARLORDS_RING, ITEM_NULL));
    EXPECT_EQ(claimed, tape(false, true));
}

GAME_TEST(MM8Arcomage, RewardChestKeepsOneRingWithFortunesTurnAndAllArtifactsOn) {
    // With Fortune's Turn chest reroll and All Artifacts on, the reward chest offers no Reroll and holds one Warlord's
    // Ring. Taking it leaves the artifact collection alone, and a Ravenshore refill brings no ring back.
    RewardChestModsOn mods;
    createArcomageHero(game);
    engine->config->debug.NoActors.setValue(true);
    pParty->_questBits.set(static_cast<QuestBit>(59)); // The out02 door into d09 lets a party in only once the Alvar council's reward has set this bit.
    auto window = tapes.custom([] { return chestWindow(); });
    auto reroll = tapes.custom([] { return chestOffersReroll(); });
    auto rings = tapes.custom([] { return rewardChestRings(); });
    auto owned = tapes.totalItemCount(ITEM_MM8_WARLORDS_RING);
    auto claimed = tapes.custom([] { return pParty->warlordRingClaimed; });
    auto collected = tapes.custom([] { return static_cast<int>(std::ranges::count(pParty->mm8ArtifactCollection.collected, true)); });
    test.startTaping();
    ASSERT_NO_FATAL_FAILURE(openDaggerWoundRerollChest(game));
    ASSERT_NO_FATAL_FAILURE(closeChest(game));
    winEveryInnByDeclaration(); // Declared fixture standing in for eleven played inn wins.
    goToRavenshore(game);
    ASSERT_NO_FATAL_FAILURE(askTonk(game));
    const MapId ravenshore = pMapTable->GetMapInfo("out02.odm");
    ScopedRollback refill(&pMapTable->pInfos[ravenshore].respawnIntervalDays, 0u); // Ravenshore refills on every visit.
    ASSERT_NO_FATAL_FAILURE(openRewardChest(game));
    ASSERT_NO_FATAL_FAILURE(takeRewardRing(game));
    ASSERT_NO_FATAL_FAILURE(closeChest(game));
    ASSERT_NO_FATAL_FAILURE(leaveAndReturnToRavenshore(game));
    ASSERT_NO_FATAL_FAILURE(openRewardChest(game));
    ASSERT_NO_FATAL_FAILURE(closeChest(game));
    EXPECT_EQ(window, tape(-1, 0, -1, kRewardChest, -1, kRewardChest, -1));
    EXPECT_EQ(reroll, tape(false, true, false)); // Only the Dagger Wound chest offers it.
    EXPECT_EQ(rings, tape<std::optional<int>>(std::nullopt, 0, 1, 0, std::nullopt, 0));
    EXPECT_EQ(owned, tape(0, 1));
    EXPECT_EQ(claimed, tape(false, true));
    EXPECT_EQ(collected, tape(0));
}

GAME_TEST(MM8WarlordRingProfile, DISABLED_WriteProfile) {
    // A party that took the Warlord's Ring and then refilled Ravenshore must reach an ordinary Save menu save with the
    // ring claimed and in its pack, and the reward chest without it.
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    engine->config->debug.NoActors.setValue(false); // An MM8 save or load refuses a world without its actors.
    engine->config->debug.NoDamage.setValue(true);
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    pParty->pCharacters[0].architectAlchemyTraining = true; // Declared legacy MM7 trait, which an MM8 save keeps per character.
    pParty->_questBits.set(static_cast<QuestBit>(59)); // The out02 door into d09 lets a party in only once the Alvar council's reward has set this bit.
    winEveryInnByDeclaration(); // Declared fixture standing in for eleven played inn wins.
    goToRavenshore(game);
    ASSERT_NO_FATAL_FAILURE(askTonk(game));
    const MapId ravenshore = pMapTable->GetMapInfo("out02.odm");
    ScopedRollback refill(&pMapTable->pInfos[ravenshore].respawnIntervalDays, 0u); // Ravenshore refills on every visit.
    auto map = tapes.map();
    auto placed = tapes.custom([] { return rewardChestPlaced(); });
    auto rings = tapes.custom([] { return rewardChestRings(); });
    auto owned = tapes.totalItemCount(ITEM_MM8_WARLORDS_RING);
    auto claimed = tapes.custom([] { return pParty->warlordRingClaimed; });
    test.startTaping();
    ASSERT_NO_FATAL_FAILURE(openRewardChest(game));
    ASSERT_NO_FATAL_FAILURE(takeRewardRing(game));
    ASSERT_NO_FATAL_FAILURE(closeChest(game));
    ASSERT_NO_FATAL_FAILURE(leaveAndReturnToRavenshore(game));
    ASSERT_NO_FATAL_FAILURE(openRewardChest(game));
    ASSERT_NO_FATAL_FAILURE(closeChest(game));
    test.stopTaping();
    EXPECT_EQ(map, tape(ravenshore, pMapTable->GetMapInfo("d09.blv"), ravenshore));
    EXPECT_EQ(placed, tape<std::optional<bool>>(false, true, std::nullopt, false, true));
    EXPECT_EQ(rings, tape<std::optional<int>>(0, 1, 0, std::nullopt, 0));
    EXPECT_EQ(owned, tape(0, 1));
    EXPECT_EQ(claimed, tape(false, true));
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true));
    const auto saved = fortune_test::saved("save000.mm8");
    EXPECT_TRUE(saved->party().warlordRingClaimed);
    EXPECT_EQ(ore_test::countItem(saved->party(), ITEM_MM8_WARLORDS_RING), 1);
    EXPECT_TRUE(saved->party().pCharacters[0].architectAlchemyTraining);
}

GAME_TEST(MM8WarlordRingProfile, DISABLED_VerifyProfile) {
    // A fresh process loads that save. The ring is still claimed and in the pack, and the trait is kept. Tonk has no
    // second hand-in, and neither the saved reward chest nor the one a refill restocks holds another ring. The save
    // doesn't change.
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    engine->config->debug.NoActors.setValue(false); // An MM8 save or load refuses a world without its actors.
    engine->config->debug.NoDamage.setValue(true);
    const MapId ravenshore = pMapTable->GetMapInfo("out02.odm");
    ScopedRollback refill(&pMapTable->pInfos[ravenshore].respawnIntervalDays, 0u); // Ravenshore refills on every visit.
    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, "save000.mm8"));
    ASSERT_EQ(engine->_currentLoadedMapId, ravenshore);
    auto map = tapes.map();
    auto rings = tapes.custom([] { return rewardChestRings(); });
    auto owned = tapes.totalItemCount(ITEM_MM8_WARLORDS_RING);
    auto claimed = tapes.custom([] { return pParty->warlordRingClaimed; });
    auto trait = charTapes.custom(0, [](const Character &character) { return character.architectAlchemyTraining; });
    auto topic = tapes.custom([] { return pNPCStats->pNPCData[kTonk].dialogue_2_evt_id; });
    test.startTaping();
    ASSERT_NO_FATAL_FAILURE(talkToTonk(game));
    EXPECT_TRUE(tonkTopic().empty());
    game.goToGame();
    ASSERT_NO_FATAL_FAILURE(openRewardChest(game));
    ASSERT_NO_FATAL_FAILURE(closeChest(game));
    ASSERT_NO_FATAL_FAILURE(leaveAndReturnToRavenshore(game));
    ASSERT_NO_FATAL_FAILURE(openRewardChest(game));
    ASSERT_NO_FATAL_FAILURE(closeChest(game));
    test.stopTaping();
    EXPECT_EQ(map, tape(ravenshore, pMapTable->GetMapInfo("d09.blv"), ravenshore));
    EXPECT_EQ(rings, tape<std::optional<int>>(0, std::nullopt, 0));
    EXPECT_EQ(owned, tape(1));
    EXPECT_EQ(claimed, tape(true));
    EXPECT_EQ(trait, tape(true));
    EXPECT_EQ(topic, tape(0u));
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
}
