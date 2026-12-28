#include <algorithm>
#include <cassert>
#include <charconv>
#include <cstdint>
#include <cstdlib>
#include <iterator>
#include <limits>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Engine/Data/TileData.h"
#include "Engine/Engine.h"
#include "Engine/EngineCallObserver.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Localization.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/MessageScrollTable.h"
#include "Engine/TurnEngine/TurnEngine.h"

#include "GUI/GUIWindow.h"
#include "GUI/MM6HudLayout.h"
#include "GUI/UI/UIRest.h"
#include "GUI/UI/UIMessageScroll.h"
#include "GUI/UI/UIStatusBar.h"

#include "Library/Config/AnyConfigEntry.h"
#include "Library/Image/Png.h"

#include "Utility/Math/TrigLut.h"
#include "Utility/Streams/FileOutputStream.h"
#include "Utility/System/Path.h"

#include "OffscreenCaptureForTest.h"

static void startNewGameThroughInput(EngineController &game) {
    // Each character takes its first three optional skills and up to three points in every attribute, then the party
    // enters the first map.
    constexpr PlatformKey characterKeys[] = {PlatformKey::KEY_DIGIT_1, PlatformKey::KEY_DIGIT_2, PlatformKey::KEY_DIGIT_3,
                                             PlatformKey::KEY_DIGIT_4};
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (PlatformKey key : characterKeys) {
        game.pressAndReleaseKey(key);
        game.tick();
        for (int skill = 0; skill < 3; skill++) {
            game.pressGuiButton(fmt::format("PartyCreation_Skill{}", skill));
            game.tick();
        }
        for (int attribute = 0; attribute < 7; attribute++) {
            for (int point = 0; point < 3; point++) {
                game.pressAndReleaseKey(PlatformKey::KEY_ADD);
                game.tick();
            }
            game.pressAndReleaseKey(PlatformKey::KEY_DOWN);
            game.tick();
        }
    }
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.tick();
}

static Pointi giveToBackpack(int characterIndex, ItemId item) {
    return pParty->pCharacters[characterIndex].inventory.add(Item(item)).geometry().topLeft();
}

static void drinkFromBackpack(EngineController &game, PlatformKey characterKey, Pointi cell) {
    // The character picks the potion up in the backpack and drops it on the paperdoll.
    game.pressAndReleaseKey(characterKey);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_I);
    game.tick(2); // The key queues the character screen for the next frame.
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(14, 17) + cell * 32 + Pointi(16, 16));
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 200}); // The paperdoll.
    game.tick();
}

static void mixInBackpack(EngineController &game, Pointi held, Pointi target) {
    // The knight opens the backpack, picks one item up and right-clicks the other with it.
    game.pressAndReleaseKey(PlatformKey::KEY_I);
    game.tick(2); // The key queues the character screen for the next frame.
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(14, 17) + held * 32 + Pointi(16, 16));
    game.tick();
    game.pressButton(BUTTON_RIGHT, Pointi(14, 17) + target * 32 + Pointi(16, 16));
    game.tick();
    game.releaseButton(BUTTON_RIGHT);
    game.tick();
}

static Vec3f nearestGround(int sourceTileset, float minDistance = 0) {
    // Center of the nearest tile of the given MM6 tileset at least minDistance away from the party.
    Vec3f result;
    float bestDistance = std::numeric_limits<float>::max();
    for (int y = 0; y < 128; y++) {
        for (int x = 0; x < 128; x++) {
            if (pOutdoor->pTerrain.tileDataByGrid(Pointi(x, y)).sourceTileset != sourceTileset)
                continue;
            const Vec3f center((x - 64) * 512 + 256, (63 - y) * 512 + 256, 0);
            const float distance = (center - pParty->pos).xy().length();
            if (distance >= minDistance && distance < bestDistance) {
                bestDistance = distance;
                result = center;
            }
        }
    }
    result.z = pOutdoor->pTerrain.heightByPos(result);
    return result;
}

static int64_t committedRecovery(const TestTape<std::pair<int64_t, Time>> &shot) {
    // Recovery the attack set, adding back the recovery pass that runs in the attack's own frame.
    const auto first = std::ranges::find_if(shot, [](const auto &entry) { return entry.first > 0; });
    assert(first != shot.begin() && first != shot.end());
    return first->first + (first->second - std::prev(first)->second).ticks();
}

GAME_TEST(MM6Melee, KillGoblinAndLootIt) {
    // A goblin dies to blows from the A key and from clicking it, gives experience and leaves gold on its body.
    startNewGameThroughInput(game);
    const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    const int goblin = game.spawnMonster(pParty->pos + ahead * 150, static_cast<MonsterId>(76), SPAWN_STATIONARY)->id; // Stationary, a wounded goblin runs.
    auto hpTape = actorTapes.hp(goblin);
    auto stateTape = actorTapes.aiState(goblin);
    auto experienceTape = tapes.totalExperience();
    auto statusTape = tapes.statusBar();
    auto goldTape = tapes.gold();
    test.startTaping();

    for (int i = 0; i < 200 && !pActors[goblin].IsNotAlive(); i++) { // Blows can miss.
        game.pointMouseAtActor(goblin);
        if (i % 2) {
            game.pressAndReleaseKey(PlatformKey::KEY_A);
        } else {
            game.pressAndReleaseButton(BUTTON_LEFT);
        }
        game.tick();
    }
    while (pActors[goblin].aiState != Dead)
        game.tick(); // The goblin falls.
    game.pointMouseAtActor(goblin);
    game.pressAndReleaseButton(BUTTON_LEFT); // Search the body.
    game.tick();

    EXPECT_EQ(hpTape.front(), 13);
    EXPECT_LE(hpTape.back(), 0);
    EXPECT_CONTAINS(stateTape, Dying);
    EXPECT_CONTAINS(stateTape, Dead);
    EXPECT_EQ(stateTape.back(), Removed); // The searched body is gone.
    EXPECT_TRUE(std::ranges::any_of(statusTape, [](const std::string &status) { return status.contains("hits Goblin for"); }));
    EXPECT_TRUE(std::ranges::any_of(statusTape, [](const std::string &status) { return status.contains("killing Goblin"); }));
    EXPECT_EQ(experienceTape.delta(), 56); // The goblin's experience, split between the four.
    EXPECT_CONTAINS(statusTape, "You found 8 gold!");
    EXPECT_EQ(goldTape.delta(), 8);
}

GAME_TEST(MM6Melee, CheapHirelingsTakeAShareInWholeHundreds) {
    // A Jester and a Scribe, 10 gold each, took a fiftieth of a gold find, their share was worked out from their full
    // fees. MM6 counts the fees in whole hundreds, here none, and takes at least 1.
    startNewGameThroughInput(game);
    game.runGameRoutine([] {
        pParty->pHirelings[0].name = "Jester";
        pParty->pHirelings[0].profession = static_cast<NpcProfession>(65);
        pParty->pHirelings[1].name = "Scribe";
        pParty->pHirelings[1].profession = static_cast<NpcProfession>(70);
        pParty->CountHirelings();
    });
    const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    Actor *goblin = game.spawnMonster(pParty->pos + ahead * 300, static_cast<MonsterId>(76), SPAWN_DUMMY);
    goblin->hp = 1;
    goblin->monsterInfo.goldDiceRolls = 250; // Two thousand gold or so.
    goblin->monsterInfo.goldDiceSides = 16;
    auto goldTape = tapes.gold();
    auto statusTape = tapes.statusBar();
    test.startTaping();

    for (int i = 0; i < 200 && !goblin->IsNotAlive(); i++) { // Blows can miss.
        game.pointMouseAtActor(goblin->id);
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
    }
    while (goblin->aiState != Dead)
        game.tick(); // The goblin falls.
    game.pointMouseAtActor(goblin->id);
    game.pressAndReleaseButton(BUTTON_LEFT); // Search the body.
    game.tick();

    constexpr std::string_view prefix = "You found ";
    std::string_view amount = statusTape.back();
    ASSERT_TRUE(amount.starts_with(prefix));
    amount.remove_prefix(prefix.size());
    int found = 0;
    ASSERT_EQ(std::from_chars(amount.data(), amount.data() + amount.size(), found).ec, std::errc{});
    EXPECT_GE(found, 1000);
    EXPECT_EQ(statusTape.back(), localization->format(LSTR_YOU_FOUND_LU_GOLD_FOLLOWERS_TAKE_LU, found, 1));
    EXPECT_EQ(goldTape, tape(200, 200 + found - 1));
}

GAME_TEST(MM6Melee, ClubAndEmptyHandSwingLikeAMace) {
    // A club swung in silence and an empty hand swung with the staff's sound. MM6 plays the mace swing for both.
    startNewGameThroughInput(game);
    const ItemId mainHands[] = {static_cast<ItemId>(58), static_cast<ItemId>(50), ITEM_NULL}; // Club, Mace, nothing.
    for (int i = 0; i < 3; i++) {
        auto &inventory = pParty->pCharacters[i].inventory;
        if (InventoryEntry mainHand = inventory.entry(ITEM_SLOT_MAIN_HAND))
            inventory.take(mainHand);
        if (mainHands[i] != ITEM_NULL)
            inventory.equip(ITEM_SLOT_MAIN_HAND, Item(mainHands[i]));
    }
    const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    const int goblin = game.spawnMonster(pParty->pos + ahead * 150, static_cast<MonsterId>(76), SPAWN_DUMMY)->id;
    auto soundsTape = tapes.sounds();
    auto recoveringTape = charTapes.areRecovering();
    test.startTaping();

    game.pointMouseAtActor(goblin);
    for (int i = 0; i < 3; i++) { // Each swing hands the turn to the next member.
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
        game.tick(); // A silent frame keeps two equal swings apart on the tape.
    }

    auto swings = soundsTape.flatten().filter([](SoundId sound) {
        return sound >= SOUND_shoot_blaster01 && sound <= SOUND_swing_with_sword02;
    });
    EXPECT_EQ(swings, tape(SOUND_swing_with_blunt_weapon03, SOUND_swing_with_blunt_weapon03, SOUND_swing_with_blunt_weapon03));
    EXPECT_EQ(recoveringTape.back(), std::vector<bool>({true, true, true, false}));
}

GAME_TEST(MM6Melee, RecoveryEnchantShortensRecoveryByTenPercent) {
    // The "Increases rate of Recovery" enchantment ran recovery 50% faster, MM7's rate. GrayFace's MM6 patch makes it
    // shorten every recovery by 10%.
    for (bool enchanted : {false, true}) {
        SCOPED_TRACE(fmt::format("enchanted={}", enchanted));
        test.prepareForNextTest();
        startNewGameThroughInput(game);
        if (enchanted) {
            Item helm(static_cast<ItemId>(89)); // Helm.
            helm.specialEnchantment = ITEM_ENCHANTMENT_OF_RECOVERY;
            auto &inventory = pParty->pCharacters[0].inventory;
            if (InventoryEntry oldHelm = inventory.entry(ITEM_SLOT_HELMET))
                inventory.take(oldHelm);
            inventory.equip(ITEM_SLOT_HELMET, helm);
        }
        const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
        const int goblin = game.spawnMonster(pParty->pos + ahead * 150, static_cast<MonsterId>(76), SPAWN_DUMMY)->id;
        auto recoveryTape = charTapes.custom(0, [](const Character &character) { return character.timeToRecovery.ticks(); });
        auto shotTape = tapes.custom([] { return std::pair(pParty->pCharacters[0].timeToRecovery.ticks(), pParty->GetPlayingTime()); });
        test.startTaping();
        game.tick(); // Record the initial state.

        game.pointMouseAtActor(goblin);
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
        while (pParty->pCharacters[0].timeToRecovery > 0_ticks)
            game.tick(); // The knight recovers.

        EXPECT_EQ(committedRecovery(shotTape), enchanted ? 194 : 213); // 213 / 1.1, rounded.
        EXPECT_EQ(recoveryTape.size(), enchanted ? 17 : 18);
        EXPECT_EQ(recoveryTape.back(), 0);
    }
}

GAME_TEST(MM6Melee, ArmorRecoveryPenaltyFollowsMastery) {
    // Armor and shields slowed recovery by MM7's table, Expert leather and shields lost all of their penalty and Master
    // plate kept half. MM6 halves the penalty of every armor kind at Expert and removes it at Master.
    struct Case {
        ItemSlot slot;
        int item;
        Skill skill;
        Mastery mastery;
        int recovery;
        int frames;
    };
    const Case cases[] = {
        {ITEM_SLOT_ARMOUR, 0, SKILL_LEATHER, MASTERY_NOVICE, 192, 16}, // Nothing worn.
        {ITEM_SLOT_ARMOUR, 66, SKILL_LEATHER, MASTERY_NOVICE, 213, 18}, // Leather Armor.
        {ITEM_SLOT_ARMOUR, 66, SKILL_LEATHER, MASTERY_EXPERT, 202, 17},
        {ITEM_SLOT_ARMOUR, 66, SKILL_LEATHER, MASTERY_MASTER, 192, 16},
        {ITEM_SLOT_ARMOUR, 71, SKILL_CHAIN, MASTERY_NOVICE, 234, 20}, // Chain Mail.
        {ITEM_SLOT_ARMOUR, 71, SKILL_CHAIN, MASTERY_EXPERT, 213, 18},
        {ITEM_SLOT_ARMOUR, 71, SKILL_CHAIN, MASTERY_MASTER, 192, 16},
        {ITEM_SLOT_ARMOUR, 76, SKILL_PLATE, MASTERY_NOVICE, 256, 21}, // Plate Armor.
        {ITEM_SLOT_ARMOUR, 76, SKILL_PLATE, MASTERY_EXPERT, 224, 19},
        {ITEM_SLOT_ARMOUR, 76, SKILL_PLATE, MASTERY_MASTER, 192, 16},
        {ITEM_SLOT_OFF_HAND, 79, SKILL_SHIELD, MASTERY_NOVICE, 213, 18}, // Kite Shield.
        {ITEM_SLOT_OFF_HAND, 79, SKILL_SHIELD, MASTERY_EXPERT, 202, 17},
        {ITEM_SLOT_OFF_HAND, 79, SKILL_SHIELD, MASTERY_MASTER, 192, 16},
    };
    for (const auto &[slot, item, skill, mastery, recovery, frames] : cases) {
        SCOPED_TRACE(fmt::format("item={} mastery={}", item, std::to_underlying(mastery)));
        test.prepareForNextTest();
        startNewGameThroughInput(game);
        Character &knight = pParty->pCharacters[0];
        for (ItemSlot worn : {ITEM_SLOT_MAIN_HAND, ITEM_SLOT_OFF_HAND, ITEM_SLOT_ARMOUR})
            if (InventoryEntry old = knight.inventory.entry(worn))
                knight.inventory.take(old);
        knight.inventory.equip(ITEM_SLOT_MAIN_HAND, Item(static_cast<ItemId>(1))); // Longsword.
        if (item) {
            knight.inventory.equip(slot, Item(static_cast<ItemId>(item)));
            knight.pActiveSkills[skill] = CombinedSkillValue(1, mastery);
        }
        const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
        const int goblin = game.spawnMonster(pParty->pos + ahead * 150, static_cast<MonsterId>(76), SPAWN_DUMMY)->id;
        auto recoveryTape = charTapes.custom(0, [](const Character &character) { return character.timeToRecovery.ticks(); });
        auto shotTape = tapes.custom([] { return std::pair(pParty->pCharacters[0].timeToRecovery.ticks(), pParty->GetPlayingTime()); });
        test.startTaping();
        game.tick(); // Record the initial state.

        game.pointMouseAtActor(goblin);
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
        while (pParty->pCharacters[0].timeToRecovery > 0_ticks)
            game.tick(); // The knight recovers.

        EXPECT_EQ(committedRecovery(shotTape), recovery);
        EXPECT_EQ(recoveryTape.size(), frames);
        EXPECT_EQ(recoveryTape.back(), 0);
    }
}

GAME_TEST(MM6Melee, StandingPartyRecoversAtFullSpeedWithRunOn) {
    // A party standing still with always run on recovered at half speed.
    AnyConfigEntry *option = engine->config->gameplay.entry("fix_standing_run_recovery");
    startNewGameThroughInput(game);
    engine->config->settings.AlwaysRun.setValue(true);
    Character &knight = pParty->pCharacters[0];
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fmt::format("fixed={}", fixed));
        if (option)
            option->setString(fixed ? "true" : "false");
        knight.timeToRecovery = Duration::fromMinutes(10); // Longer than the wait.
        auto time = tapes.time();
        auto timer = charTapes.custom(0, [](const Character &character) { return character.timeToRecovery; });
        test.startTaping();
        game.tick(); // Record the initial state.
        pParty->_roundingDt = 0_ticks; // Halving carries an odd tick into the next frame.
        game.tick();
        test.stopTaping();
        EXPECT_EQ(timer.front() - timer.back(), fixed ? time.delta() : time.delta() / 2);
    }
}

GAME_TEST(MM6Potion, DrinkCureWoundsAndMagicPotion) {
    // MM6 potions could not be drunk, every herb and potion was "can not be used that way".
    startNewGameThroughInput(game);
    pParty->pCharacters[1].health = 5;
    pParty->pCharacters[2].mana = 0;
    const Pointi cureWounds = giveToBackpack(1, static_cast<ItemId>(164));
    const Pointi magicPotion = giveToBackpack(2, static_cast<ItemId>(165));
    auto hpTape = charTapes.hps();
    auto mpTape = charTapes.mps();
    auto cureWoundsTape = tapes.totalItemCount(static_cast<ItemId>(164));
    auto magicPotionTape = tapes.totalItemCount(static_cast<ItemId>(165));
    auto bottleTape = tapes.totalItemCount(static_cast<ItemId>(163));
    auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto soundsTape = tapes.sounds();
    auto screenTape = tapes.screen();
    test.startTaping();

    drinkFromBackpack(game, PlatformKey::KEY_DIGIT_2, cureWounds);
    drinkFromBackpack(game, PlatformKey::KEY_DIGIT_3, magicPotion);

    EXPECT_EQ(hpTape.frontBack(), tape({42, 5, 20, 20}, {42, 15, 20, 20})); // MM6 potions have no power, Cure Wounds heals 10.
    EXPECT_EQ(mpTape.frontBack(), tape({0, 19, 0, 13}, {0, 19, 10, 13}));
    EXPECT_EQ(cureWoundsTape, tape(1, 0));
    EXPECT_EQ(magicPotionTape, tape(1, 0));
    EXPECT_EQ(bottleTape, tape(0)); // No empty bottle comes back.
    EXPECT_EQ(heldTape.back(), ITEM_NULL);
    EXPECT_EQ(soundsTape.flatten().count(SOUND_drink), 2);
    EXPECT_EQ(screenTape, tape(SCREEN_GAME, SCREEN_CHARACTERS, SCREEN_GAME, SCREEN_CHARACTERS, SCREEN_GAME)); // Drinking closes the screen.
}

GAME_TEST(MM6Potion, CurePoisonCuresPoison) {
    // Cure Poison clears every poison and nothing else, a diseased character stays diseased.
    startNewGameThroughInput(game);
    for (Condition condition : {CONDITION_POISON_WEAK, CONDITION_POISON_MEDIUM, CONDITION_POISON_SEVERE, CONDITION_DISEASE_WEAK})
        pParty->pCharacters[0].conditions.set(condition, pParty->GetPlayingTime());
    auto conditionsTape = charTapes.custom(0, [](const Character &character) {
        return std::vector<bool>{character.conditions.has(CONDITION_POISON_WEAK), character.conditions.has(CONDITION_POISON_MEDIUM),
                                 character.conditions.has(CONDITION_POISON_SEVERE), character.conditions.has(CONDITION_DISEASE_WEAK)};
    });
    const Pointi curePoison = giveToBackpack(0, static_cast<ItemId>(169));
    auto potionTape = tapes.totalItemCount(static_cast<ItemId>(169));
    test.startTaping();

    drinkFromBackpack(game, PlatformKey::KEY_DIGIT_1, curePoison);

    EXPECT_EQ(conditionsTape.frontBack(), tape(std::vector{true, true, true, true}, std::vector{false, false, false, true}));
    EXPECT_EQ(potionTape, tape(1, 0));
}

GAME_TEST(MM6Potion, EmptyBottleStaysInHand) {
    // An empty MM6 bottle can't be drunk, it stays in the hand with the "can not be used that way" message.
    startNewGameThroughInput(game);
    const Pointi bottle = giveToBackpack(0, static_cast<ItemId>(163));
    auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto statusTape = tapes.statusBar();
    auto soundsTape = tapes.sounds();
    test.startTaping();

    drinkFromBackpack(game, PlatformKey::KEY_DIGIT_1, bottle);

    EXPECT_EQ(heldTape, tape(ITEM_NULL, static_cast<ItemId>(163)));
    EXPECT_CONTAINS(statusTape, "Potion Bottle can not be used that way");
    EXPECT_CONTAINS(soundsTape.flatten(), SOUND_error);
    EXPECT_MISSES(soundsTape.flatten(), SOUND_drink);
}

GAME_TEST(MM6Potion, RepeatedEssenceIsNotWasted) {
    // A second Essence of Might did nothing and was used up anyway.
    startNewGameThroughInput(game);
    const Pointi first = giveToBackpack(0, static_cast<ItemId>(181));
    const Pointi second = giveToBackpack(0, static_cast<ItemId>(181));
    auto mightTape = charTapes.stat(0, ATTRIBUTE_MIGHT);
    auto intellectTape = charTapes.stat(0, ATTRIBUTE_INTELLIGENCE);
    auto essenceTape = tapes.totalItemCount(static_cast<ItemId>(181));
    auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto statusTape = tapes.statusBar();
    auto soundsTape = tapes.sounds();
    test.startTaping();

    drinkFromBackpack(game, PlatformKey::KEY_DIGIT_1, first);
    while (pParty->pCharacters[0].timeToRecovery)
        game.tick(); // A recovering character can't be selected.
    drinkFromBackpack(game, PlatformKey::KEY_DIGIT_1, second);

    EXPECT_EQ(mightTape.delta(), 15);
    EXPECT_EQ(mightTape.size(), 2);
    EXPECT_EQ(intellectTape.delta(), -5);
    EXPECT_EQ(intellectTape.size(), 2);
    EXPECT_EQ(essenceTape, tape(2, 1));
    EXPECT_EQ(heldTape, tape(ITEM_NULL, static_cast<ItemId>(181), ITEM_NULL, static_cast<ItemId>(181)));
    EXPECT_EQ(soundsTape.flatten().count(SOUND_drink), 1);
    EXPECT_EQ(soundsTape.flatten().count(SOUND_error), 1);
    EXPECT_EQ(statusTape, tape(""));
}

GAME_TEST(MM6MessageScroll, ReadsNativeLettersFromBackpack) {
    // Using the held MM6 letter on a portrait failed to open its message.
    startNewGameThroughInput(game);
    const auto firstId = static_cast<ItemId>(505);
    const auto secondId = static_cast<ItemId>(540); // Cavern code scroll.
    const Pointi firstCell = giveToBackpack(0, firstId);
    const Pointi secondCell = giveToBackpack(0, secondId);
    auto scrollTape = tapes.custom([] { return pGUIWindow_ScrollWindow ? pGUIWindow_ScrollWindow->scroll_type : ITEM_NULL; });
    auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto firstCount = tapes.totalItemCount(firstId);
    auto secondCount = tapes.totalItemCount(secondId);
    auto shownText = tapes.allGUIWindowsText();
    test.startTaping();

    game.goToInventory(0);
    for (Pointi cell : {firstCell, secondCell}) {
        const Pointi itemPosition = Pointi(14, 17) + cell * 32 + Pointi(16, 16);
        game.pressAndReleaseButton(BUTTON_LEFT, itemPosition);
        game.tick();
        game.pressButton(BUTTON_RIGHT, mm6HudPortraitCenters[0]);
        game.tick();
        game.releaseButton(BUTTON_RIGHT);
        game.tick();
        game.pressAndReleaseButton(BUTTON_LEFT, itemPosition);
        game.tick();
    }

    EXPECT_EQ(scrollTape, tape(ITEM_NULL, firstId, ITEM_NULL, secondId, ITEM_NULL));
    EXPECT_EQ(heldTape, tape(ITEM_NULL, firstId, ITEM_NULL, secondId, ITEM_NULL));
    EXPECT_EQ(firstCount, tape(2));
    EXPECT_EQ(secondCount, tape(1));
    ASSERT_FALSE(pMessageScrolls[firstId].empty());
    ASSERT_FALSE(pMessageScrolls[secondId].empty());
    EXPECT_TRUE(shownText.flatten().contains(pMessageScrolls[firstId]));
    EXPECT_TRUE(shownText.flatten().contains(pMessageScrolls[secondId]));
}

GAME_TEST(MM6TurnBased, PartyAndMonstersTakeTurns) {
    // MM6 drew no turn-based indicator, the party had MM7's movement phase between the rounds, and every monster waited
    // for the party's first turn.
    startNewGameThroughInput(game);
    const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    const int goblin = game.spawnMonster(pParty->pos + ahead * 150, static_cast<MonsterId>(76), SPAWN_DUMMY)->id;
    auto turnBasedTape = tapes.turnBasedMode();
    auto indicatorTape = tapes.hudQuads();
    auto positionTape = tapes.custom([] { return pParty->pos; });
    auto timeTape = tapes.custom([] { return pParty->GetPlayingTime().ticks(); });
    auto goblinHpTape = actorTapes.hp(goblin);
    auto soundsTape = tapes.sounds();
    auto queueTape = tapes.custom([] {
        std::vector<std::pair<ObjectType, int>> queue;
        for (const TurnBased_QueueElem &element : pTurnEngine->pQueue)
            queue.emplace_back(element.uPackedID.type(), element.actor_initiative);
        return queue;
    });
    test.startTaping();

    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    while (!(pTurnEngine->turn_stage == TE_ATTACK && pTurnEngine->flags & TE_PLAYER_TURN))
        game.tick(); // The monsters finish their opening move.
    game.pressKey(PlatformKey::KEY_UP);
    game.tick();
    game.releaseKey(PlatformKey::KEY_UP);
    game.pointMouseAtActor(goblin);
    for (int i = 0; i < 4; i++) { // Two attacks, then the other two characters pass.
        game.pressAndReleaseKey(i < 2 ? PlatformKey::KEY_A : PlatformKey::KEY_B);
        game.tick();
    }
    while (pTurnEngine->turn_stage != TE_WAIT) { // The monsters strike, and the party passes until the round ends.
        game.pressAndReleaseKey(PlatformKey::KEY_B);
        game.tick();
    }
    while (!(pTurnEngine->turn_stage == TE_ATTACK && pTurnEngine->flags & TE_PLAYER_TURN))
        game.tick(); // The monsters move.
    // Native goblins now attack instead of fleeing at full health, changing the combat RNG sequence. Keep the
    // actual damage assertion while allowing real attacks to miss.
    for (int attempt = 0; attempt < 8 && pActors[goblin].hp == 13; ++attempt) {
        game.pointMouseAtActor(goblin);
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
        for (int frame = 0; frame < 256 && !(pTurnEngine->turn_stage == TE_ATTACK && pTurnEngine->flags & TE_PLAYER_TURN); ++frame)
            game.tick();
    }
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();

    auto indicator = indicatorTape.flatten().filter([](const DrawnQuad &quad) { return quad.texture.starts_with("new"); });
    auto hand = indicator.filter([](const DrawnQuad &quad) { return quad.texture.starts_with("newhand"); });
    auto hourglass = indicator.filter([](const DrawnQuad &quad) { return quad.texture.starts_with("newglas"); });
    EXPECT_EQ(turnBasedTape, tape(true, false));
    EXPECT_FALSE(hand.empty());
    EXPECT_FALSE(hourglass.empty());
    EXPECT_EQ(hand.size() + hourglass.size(), indicator.size());
    for (const DrawnQuad &quad : hand)
        EXPECT_EQ(quad.position, Pointi(432, 305)); // Centered on (444, 326).
    for (const DrawnQuad &quad : hourglass)
        EXPECT_EQ(quad.position, Pointi(433, 306));
    EXPECT_EQ(positionTape.size(), 1); // The party can't walk in turn-based mode.
    EXPECT_CONTAINS(timeTape.adjacentDeltas(), 213); // A round is 50 game seconds.
    EXPECT_MISSES(timeTape.adjacentDeltas(), 426);
    EXPECT_LT(goblinHpTape.min(), 13);
    const std::vector<std::pair<ObjectType, int>> &startQueue = *std::ranges::find_if(queueTape, [](const auto &queue) { return !queue.empty(); });
    const auto firstCharacter = std::ranges::find(startQueue, OBJECT_Character, &std::pair<ObjectType, int>::first);
    EXPECT_EQ(firstCharacter - startQueue.begin(), 6); // The monsters that rolled initiative 1 of 1, 3 and 5 act first.
    for (const auto &[type, initiative] : startQueue)
        EXPECT_LE(initiative, 5);
    EXPECT_CONTAINS(soundsTape.flatten(), static_cast<SoundId>(207)); // Entering turn-based mode.
    EXPECT_CONTAINS(soundsTape.flatten(), static_cast<SoundId>(206)); // Leaving it.
}

GAME_TEST(MM6TurnBased, RoundTakesFiftyGameSeconds) {
    // A turn-based round moved the clock by 100 game seconds, twice what the GrayFace patch does, while the monsters
    // only got one round's worth of moving.
    std::vector<std::vector<Vec3f>> goblinPaths;
    for (bool fix : {true, false}) {
        SCOPED_TRACE(fmt::format("fix={}", fix));
        test.prepareForNextTest();
        engine->config->gameplay.FixTurnBasedTurnTime.setValue(fix);
        startNewGameThroughInput(game);
        const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
        const int goblin = game.spawnMonster(pParty->pos + ahead * 3000, static_cast<MonsterId>(76))->id;
        auto turnBasedTape = tapes.turnBasedMode();
        auto timeTape = tapes.custom([] { return pParty->GetPlayingTime().ticks(); });
        auto goblinTape = actorTapes.custom(goblin, [](const Actor &actor) { return actor.pos; });
        test.startTaping();

        game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
        game.tick();
        for (int round = 0; round < 3; round++) {
            while (!(pTurnEngine->turn_stage == TE_ATTACK && pTurnEngine->flags & TE_PLAYER_TURN))
                game.tick(); // The goblin walks towards the party.
            while (pTurnEngine->turn_stage != TE_WAIT) {
                game.pressAndReleaseKey(PlatformKey::KEY_B);
                game.tick();
            }
        }

        EXPECT_EQ(turnBasedTape, tape(true));
        EXPECT_EQ(timeTape.adjacentDeltas().count(fix ? 213 : 426), 3);
        EXPECT_EQ(timeTape.adjacentDeltas().count(fix ? 426 : 213), 0);
        EXPECT_GT(goblinTape.size(), 1);
        goblinPaths.emplace_back(goblinTape.begin(), goblinTape.end());
    }
    EXPECT_EQ(goblinPaths[0], goblinPaths[1]); // The clock is all that changes.
}

GAME_TEST(MM6TurnBased, RecoveryEnchantShortensWaitForNextTurn) {
    // In turn-based mode the "Increases rate of Recovery" enchantment did nothing. GrayFace's MM6 patch shortens the
    // wait for the next turn by 10%.
    for (bool enchanted : {false, true}) {
        SCOPED_TRACE(fmt::format("enchanted={}", enchanted));
        test.prepareForNextTest();
        startNewGameThroughInput(game);
        if (enchanted) {
            for (Character &character : pParty->pCharacters) {
                Item helm(static_cast<ItemId>(89)); // Helm.
                helm.specialEnchantment = ITEM_ENCHANTMENT_OF_RECOVERY;
                if (InventoryEntry oldHelm = character.inventory.entry(ITEM_SLOT_HELMET))
                    character.inventory.take(oldHelm);
                character.inventory.equip(ITEM_SLOT_HELMET, helm);
            }
        }
        const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
        const int goblin = game.spawnMonster(pParty->pos + ahead * 150, static_cast<MonsterId>(76), SPAWN_DUMMY)->id;
        auto initiativeTape = tapes.custom([] {
            std::vector<int> initiatives;
            for (const TurnBased_QueueElem &element : pTurnEngine->pQueue)
                if (element.uPackedID.type() == OBJECT_Character)
                    initiatives.push_back(element.actor_initiative);
            return initiatives;
        });
        auto activeTape = tapes.activeCharacterIndex();
        test.startTaping();

        game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
        game.tick();
        while (!(pTurnEngine->turn_stage == TE_ATTACK && pTurnEngine->flags & TE_PLAYER_TURN))
            game.tick(); // The monsters finish their opening move.
        game.pointMouseAtActor(goblin);
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();

        EXPECT_EQ(activeTape, tape(-1, 0, 2)); // The knight swings, then the turn passes on.
        EXPECT_EQ(initiativeTape.back(), std::vector<int>({0, 1, 2, enchanted ? 90 : 99})); // The knight waits 99 / 1.1, rounded.
    }
}

GAME_TEST(MM6Rest, RestAndHealOnGrass) {
    // Rest and heal by the New Sorpigal fountain, on grass, costs one food and brings everyone back to full.
    startNewGameThroughInput(game);
    for (Character &character : pParty->pCharacters) {
        character.health = 1;
        character.mana = 0;
    }
    auto hpTape = charTapes.hps();
    auto mpTape = charTapes.mps();
    auto foodTape = tapes.food();
    auto screenTape = tapes.screen();
    auto timeTape = tapes.time();
    test.startTaping();

    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    game.pressGuiButton("Rest_RestAndHeal");
    game.tick();
    while (current_screen_type == SCREEN_REST)
        game.tick(); // The party sleeps eight hours.

    EXPECT_EQ(hpTape.frontBack(), tape({1, 1, 1, 1}, {42, 22, 20, 20}));
    EXPECT_EQ(mpTape.frontBack(), tape({0, 0, 0, 0}, {0, 19, 19, 13}));
    EXPECT_EQ(foodTape, tape(7, 6));
    EXPECT_EQ(screenTape, tape(SCREEN_REST, SCREEN_GAME));
    EXPECT_GE(timeTape.back() - timeTape.front(), Duration::fromHours(8));
}

GAME_TEST(MM6Rest, VolcanicGroundCostsFourFood) {
    // Resting on New Sorpigal's volcanic ground cost two food, MM6 asks four there.
    startNewGameThroughInput(game);
    game.teleportTo(engine->_currentLoadedMapId, nearestGround(3), 0);
    auto foodTape = tapes.food();
    test.startTaping();

    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    game.pressGuiButton("Rest_RestAndHeal");
    game.tick();

    EXPECT_EQ(foodTape, tape(7, 3));
}

GAME_TEST(MM6Rest, NotEnoughFood) {
    // Without enough food the party doesn't rest, the original plays the error sound and no speech.
    startNewGameThroughInput(game);
    pParty->SetFood(0);
    pParty->pCharacters[0].health = 1;
    auto hpTape = charTapes.hp(0);
    auto statusTape = tapes.statusBar();
    auto soundsTape = tapes.sounds();
    auto screenTape = tapes.screen();
    test.startTaping();

    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    game.pressGuiButton("Rest_RestAndHeal");
    game.tick();

    EXPECT_EQ(hpTape, tape(1));
    EXPECT_CONTAINS(statusTape, "You don't have enough food to rest");
    EXPECT_CONTAINS(soundsTape.flatten(), SOUND_error);
    EXPECT_EQ(screenTape, tape(SCREEN_REST));
}

GAME_TEST(MM6Rest, HostileMonsterNearby) {
    // A hostile monster in sight keeps the party from resting.
    startNewGameThroughInput(game);
    const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    game.spawnMonster(pParty->pos + ahead * 3000, static_cast<MonsterId>(76), SPAWN_STATIONARY);
    auto screenTape = tapes.screen();
    auto statusTape = tapes.statusBar();
    test.startTaping();

    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();

    EXPECT_EQ(screenTape, tape(SCREEN_GAME));
    EXPECT_CONTAINS(statusTape, "There are hostile enemies near!");
}

GAME_TEST(MM6Rest, WaitAnHourNeitherEatsNorHeals) {
    // Waiting an hour passes the time without food and without healing.
    startNewGameThroughInput(game);
    pParty->pCharacters[0].health = 1;
    auto hpTape = charTapes.hp(0);
    auto foodTape = tapes.food();
    auto timeTape = tapes.time();
    test.startTaping();

    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    game.pressGuiButton("Rest_Wait1Hour");
    game.tick();
    while (timeTape.back() < timeTape.front() + Duration::fromHours(1))
        game.tick(); // The hour passes.

    EXPECT_EQ(hpTape, tape(1));
    EXPECT_EQ(foodTape, tape(7));
}

GAME_TEST(MM6Rest, FirstNightWithoutRestWeakens) {
    // A new party has already gone a day without rest, so waiting until dawn on the first night weakens everyone and
    // eats a food.
    startNewGameThroughInput(game);
    const int actorCount = pActors.size();
    auto weakTape = charTapes.custom([](const Character &character) { return character.conditions.has(CONDITION_WEAK); });
    auto foodTape = tapes.food();
    auto clockTape = tapes.custom([] { return std::pair(pParty->uCurrentHour, pParty->uCurrentMinute); });
    auto restTape = tapes.custom([] { return currentRestType; });
    test.startTaping();

    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    game.pressGuiButton("Rest_WaitTillDawn");
    game.tick();
    while (currentRestType != REST_NONE)
        game.tick(); // The night passes.

    EXPECT_EQ(weakTape.frontBack(), tape({false, false, false, false}, {true, true, true, true}));
    EXPECT_EQ(foodTape, tape(7, 6));
    EXPECT_EQ(clockTape.front(), std::pair(9, 0));
    EXPECT_EQ(clockTape.back(), std::pair(5, 0));
    EXPECT_EQ(restTape, tape(REST_NONE, REST_WAIT, REST_NONE));
    EXPECT_EQ(pActors.size(), actorCount); // Waiting rolls no encounter.
}

GAME_TEST(MM6Rest, FinishedWaitWakesSleeper) {
    // A character a monster put to sleep slept on after a wait, MM6 wakes everyone when any wait ends.
    startNewGameThroughInput(game);
    for (Character &character : pParty->pCharacters)
        character.health = 200; // The beholder's bolts would knock a new character out.
    const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    Actor *beholder = game.spawnMonster(pParty->pos + ahead * 400, static_cast<MonsterId>(10), SPAWN_STATIONARY);
    beholder->monsterInfo.specialAttackLevel = 10; // Level 10 times the beholder's 30 makes every bolt try.
    auto sleepTape = charTapes.custom([](const Character &character) { return character.conditions.has(CONDITION_SLEEP); });
    auto restTape = tapes.custom([] { return currentRestType; });
    auto screenTape = tapes.screen();
    test.startTaping();

    auto asleep = [] { return std::ranges::any_of(pParty->pCharacters, [](const Character &character) { return character.IsAsleep(); }); };
    for (int frame = 0; frame < 300 && !asleep(); frame++)
        game.tick(); // The beholder shoots, a bolt can miss and a character can resist.
    ASSERT_TRUE(asleep());
    for (Actor &actor : pActors)
        actor.aiState = Removed; // A hostile monster within 5120 units refuses the wait, and the town's monsters hunt the party.
    game.teleportTo(engine->_currentLoadedMapId, nearestGround(0, 8000), 0); // Grass out of the beholder's sight.
    game.tick();
    while (pParty->uFlags & PARTY_FLAG_AIRBORNE)
        game.tick(); // The party lands.
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    game.pressGuiButton("Rest_Wait1Hour");
    game.tick();
    while (currentRestType != REST_NONE)
        game.tick(); // The hour passes.

    EXPECT_EQ(sleepTape.back(), std::vector({false, false, false, false}));
    EXPECT_EQ(restTape.back(), REST_NONE);
    EXPECT_EQ(screenTape.back(), SCREEN_REST); // The party woke before the rest screen closed.
}

GAME_TEST(MM6Rest, NightWithAndWithoutRest) {
    // Reputation didn't fade at 3 am. A party that rested first stays strong through the night, one that didn't turns
    // weak.
    for (bool rested : {false, true}) {
        game.goToMainMenu();
        startNewGameThroughInput(game);
        pParty->mm6Reputation = 500;
        auto weakTape = charTapes.custom([](const Character &character) { return character.conditions.has(CONDITION_WEAK); });
        auto foodTape = tapes.food();
        auto reputationTape = tapes.custom([] { return pParty->mm6Reputation; });
        test.startTaping();

        game.pressAndReleaseKey(PlatformKey::KEY_R);
        game.tick();
        if (rested) {
            game.pressGuiButton("Rest_RestAndHeal");
            game.tick();
            while (current_screen_type == SCREEN_REST)
                game.tick(); // The party sleeps eight hours.
            game.pressAndReleaseKey(PlatformKey::KEY_R);
            game.tick();
        }
        game.pressGuiButton("Rest_WaitTillDawn");
        game.tick();
        while (currentRestType != REST_NONE)
            game.tick(); // The night passes.
        test.stopTaping();

        EXPECT_EQ(weakTape.back(), std::vector({!rested, !rested, !rested, !rested}));
        EXPECT_EQ(foodTape, tape(7, 6)); // Rest and Heal on grass eats one food, so does a night without rest.
        EXPECT_EQ(reputationTape, tape(500, 495));
    }
}

GAME_TEST(MM6Rest, DeathWithoutRestSkipsInsanity) {
    // A character who died after nights without rest could go insane on the same night too, MM6 rolls no insanity for
    // him and zeroes his HP and SP.
    startNewGameThroughInput(game);
    auto deadInsaneTape = charTapes.custom([](const Character &character) {
        return std::pair(character.conditions.has(CONDITION_DEAD), character.conditions.has(CONDITION_INSANE));
    });
    auto hpTape = charTapes.hps();
    auto mpTape = charTapes.mps();
    test.startTaping();

    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    auto died = [] { return std::ranges::any_of(pParty->pCharacters, [](const Character &character) { return character.IsDead(); }); };
    for (int night = 0; night < 10 && !died(); night++) {
        game.pressGuiButton("Rest_WaitTillDawn");
        game.tick();
        while (currentRestType != REST_NONE)
            game.tick(); // A night passes.
    }
    ASSERT_TRUE(died());

    const int dead = std::ranges::find_if(pParty->pCharacters, [](const Character &character) { return character.IsDead(); }) - pParty->pCharacters.begin();
    const int death = std::ranges::find_if(deadInsaneTape, [dead](const auto &frame) { return frame[dead].first; }) - deadInsaneTape.begin();
    EXPECT_EQ(deadInsaneTape[death][dead].second, deadInsaneTape[death - 1][dead].second);
    EXPECT_EQ(hpTape.back()[dead], 0);
    EXPECT_EQ(mpTape.back()[dead], 0);
}

GAME_TEST(MM6Rest, EncounterWakesOneSleeper) {
    // A rest encounter brings monsters, wakes one character, takes an hour and no food.
    startNewGameThroughInput(game);
    pMapTable->pInfos[engine->_currentLoadedMapId].encounterChance = 100;
    auto actorCountTape = tapes.custom([] { return static_cast<int>(pActors.size()); });
    auto sleepTape = charTapes.custom([](const Character &character) { return character.conditions.has(CONDITION_SLEEP); });
    auto foodTape = tapes.food();
    auto timeTape = tapes.time();
    auto statusTape = tapes.statusBar();
    auto soundsTape = tapes.sounds();
    auto screenTape = tapes.screen();
    test.startTaping();

    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    game.pressGuiButton("Rest_RestAndHeal");
    game.tick();
    game.tick(); // The rest screen closes.

    const std::vector<bool> asleep = sleepTape.back();
    EXPECT_EQ(std::ranges::count(asleep, true), 3);
    EXPECT_EQ(screenTape, tape(SCREEN_REST, SCREEN_GAME));
    EXPECT_EQ(foodTape, tape(7));
    EXPECT_CONTAINS(statusTape, "Encounter!");
    EXPECT_CONTAINS(soundsTape.flatten(), SOUND_encounter);
    EXPECT_GE(timeTape.back() - timeTape.front(), Duration::fromMinutes(60));
    EXPECT_LT(timeTape.back() - timeTape.front(), Duration::fromMinutes(66));
    EXPECT_GE(actorCountTape.delta(), 3); // New Sorpigal's goblins and apprentice mages come three to five.
    EXPECT_LE(actorCountTape.delta(), 5);
}

GAME_TEST(MM6Rest, NoEncounterOnClearedMap) {
    // A rest on a map with only peasants left could still bring an encounter, MM6 needs a living monster on the map.
    startNewGameThroughInput(game);
    pMapTable->pInfos[engine->_currentLoadedMapId].encounterChance = 100;
    for (Actor &actor : pActors) {
        const int family = (std::to_underlying(actor.monsterInfo.id) - 1) / 3;
        if (family != 40 && family != 41 && family != 44)
            actor.aiState = Dead; // The party cleared the map, the Peasant F1, F2 and M1 families are left.
    }
    auto actorCountTape = tapes.custom([] { return static_cast<int>(pActors.size()); });
    auto foodTape = tapes.food();
    auto statusTape = tapes.statusBar();
    auto screenTape = tapes.screen();
    test.startTaping();

    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    game.pressGuiButton("Rest_RestAndHeal");
    game.tick();
    while (current_screen_type == SCREEN_REST)
        game.tick(); // The party sleeps eight hours.

    EXPECT_EQ(actorCountTape.size(), 1);
    EXPECT_EQ(foodTape, tape(7, 6));
    EXPECT_MISSES(statusTape, "Encounter!");
    EXPECT_EQ(screenTape, tape(SCREEN_REST, SCREEN_GAME));
}

GAME_TEST(MM6Conditions, SpiderPoisonsAndRatDiseases) {
    // A spider's bite poisons and a rat's bite diseases, and the condition lowers the victim's might.
    startNewGameThroughInput(game);
    for (Character &character : pParty->pCharacters)
        character.health = 200; // The bites would knock a new character out before the conditions show.
    const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    const Vec3f side(-ahead.y, ahead.x, 0);
    for (auto [monster, offset] : {std::pair(160, 100.0f), std::pair(146, -100.0f)}) { // Spider, Large Rat.
        Actor *biter = game.spawnMonster(pParty->pos + ahead * 200 + side * offset, static_cast<MonsterId>(monster), SPAWN_STATIONARY);
        biter->monsterInfo.specialAttackLevel = 10; // Level 10 times 10 makes every bite try.
    }
    auto conditionTape = charTapes.conditions();
    auto mightTape = charTapes.custom([](const Character &character) { return character.GetActualMight(); });
    auto poisonedTape = tapes.custom([] { return std::ranges::any_of(pParty->pCharacters, [](const Character &character) { return character.conditions.has(CONDITION_POISON_WEAK); }); });
    auto diseasedTape = tapes.custom([] { return std::ranges::any_of(pParty->pCharacters, [](const Character &character) { return character.conditions.has(CONDITION_DISEASE_WEAK); }); });
    test.startTaping();

    game.tick();
    for (int frame = 0; frame < 300 && !(poisonedTape.back() && diseasedTape.back()); frame++)
        game.tick(); // The monsters walk up and bite, a bite can miss and a character can resist.

    EXPECT_EQ(poisonedTape.frontBack(), tape(false, true));
    EXPECT_EQ(diseasedTape.frontBack(), tape(false, true));
    for (int i = 0; i < 4; i++) {
        const Condition condition = conditionTape.back()[i];
        if (condition == CONDITION_POISON_WEAK || condition == CONDITION_DISEASE_WEAK)
            EXPECT_LT(mightTape.back()[i], mightTape.front()[i]) << i;
        else
            EXPECT_EQ(mightTape.back()[i], mightTape.front()[i]) << i;
    }
}

GAME_TEST(MM6Conditions, KnockedToMinusMaxHpDies) {
    // A character bitten down to minus his max HP stayed unconscious as long as his endurance kept him above MM7's
    // death line, MM6 kills him on the next frame.
    for (int margin : {0, 1}) {
        game.goToMainMenu();
        startNewGameThroughInput(game);
        std::vector<int> maxHps;
        for (Character &character : pParty->pCharacters) {
            character._stats[ATTRIBUTE_ENDURANCE] = 100; // More endurance than max HP, so the blow itself only knocks out.
            maxHps.push_back(character.GetMaxHealth());
            character.health = 100 - maxHps.back() + margin;
        }
        const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
        Actor *rat = game.spawnMonster(pParty->pos + ahead * 200, static_cast<MonsterId>(146), SPAWN_STATIONARY);
        rat->monsterInfo.attack1DamageDiceRolls = 1;
        rat->monsterInfo.attack1DamageDiceSides = 1;
        rat->monsterInfo.attack1DamageBonus = 99; // Every bite deals 100.
        rat->monsterInfo.specialAttackType = SPECIAL_ATTACK_NONE;
        auto hpTape = charTapes.hps();
        auto conditionTape = charTapes.conditions();
        test.startTaping();

        auto hit = [&] { return std::ranges::any_of(pParty->pCharacters, [](const Character &character) { return character.health <= 0; }); };
        for (int frame = 0; frame < 300 && !hit(); frame++)
            game.tick(); // The rat walks up and bites, a bite can miss.
        ASSERT_TRUE(hit());
        game.tick();
        test.stopTaping();

        for (int i = 0; i < 4; i++) {
            if (hpTape.back()[i] > 0)
                continue;
            EXPECT_EQ(hpTape.back()[i], -maxHps[i] + margin) << i;
            EXPECT_EQ(conditionTape.back()[i], margin == 0 ? CONDITION_DEAD : CONDITION_UNCONSCIOUS) << i;
        }
    }
}

GAME_TEST(MM6OffscreenFrame, DISABLED_TurnBasedCapture) {
    // Hidden capture of the party's turn in turn-based mode, for checking how the MM6 turn indicator looks.
    ASSERT_FALSE(window->isVisible());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *capturePath = std::getenv("MM6_OFFSCREEN_CAPTURE_PATH");
    ASSERT_NE(capturePath, nullptr);
    ASSERT_TRUE(std::string_view(capturePath).starts_with("/tmp/") || std::string_view(capturePath).starts_with("/private/tmp/"));
    ASSERT_EQ(Path(capturePath).extension(), ".png");

    startNewGameThroughInput(game);
    const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    game.spawnMonster(pParty->pos + ahead * 400, static_cast<MonsterId>(76), SPAWN_DUMMY);
    auto quads = tapes.hudQuads();
    test.startTaping();
    const auto capture = [&](const char *path, std::string_view spritePrefix, Pointi expectedOrigin) {
        writeOffscreenCapture(path, drawOffscreenGameFrame(game));

        const auto indicator = quads.flatten().filter([spritePrefix](const DrawnQuad &quad) {
            return quad.texture.starts_with(spritePrefix);
        });
        ASSERT_FALSE(indicator.empty());
        const Pointi origin = indicator.back().position;
        fmt::println("{} indicator origin {} {}", spritePrefix, origin.x, origin.y);
        EXPECT_EQ(origin, expectedOrigin);
    };

    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    ASSERT_FALSE(pTurnEngine->flags & TE_PLAYER_TURN);
    const std::string monsterPath = std::string(capturePath).substr(0, std::string_view(capturePath).size() - 4) + "-monster.png";
    capture(monsterPath.c_str(), "newglas", {433, 306});
    for (int frame = 0; frame < 256 && !(pTurnEngine->turn_stage == TE_ATTACK && pTurnEngine->flags & TE_PLAYER_TURN); ++frame)
        game.tick();
    ASSERT_TRUE(pTurnEngine->flags & TE_PLAYER_TURN);
    capture(capturePath, "newhand", {432, 305});
}

GAME_TEST(MM6OffscreenFrame, DISABLED_MessageScrollCapture) {
    // Hidden capture of a native letter in the inventory screen.
    ASSERT_FALSE(window->isVisible());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *capturePath = std::getenv("MM6_OFFSCREEN_CAPTURE_PATH");
    ASSERT_NE(capturePath, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(capturePath));

    startNewGameThroughInput(game);
    const auto id = static_cast<ItemId>(505);
    const Pointi cell = giveToBackpack(0, id);
    game.goToInventory(0);
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(14, 17) + cell * 32 + Pointi(16, 16));
    game.tick();
    game.pressButton(BUTTON_RIGHT, mm6HudPortraitCenters[0]);
    game.tick();
    ASSERT_NE(pGUIWindow_ScrollWindow, nullptr);
    ASSERT_EQ(pGUIWindow_ScrollWindow->scroll_type, id);
    writeOffscreenCapture(capturePath, drawOffscreenGameFrame(game, true));
    game.releaseButton(BUTTON_RIGHT);
}

GAME_TEST(MM6Potion, MixPotionsInTheBackpack) {
    // Right-clicking a potion with another in hand said it couldn't be used that way. In MM6 the two mix by the
    // useitems.txt table: Cure Wounds into Magic Potion makes Cure Poison and leaves an empty bottle, a herb into an
    // empty bottle makes a potion and leaves no bottle.
    for (bool herb : {false, true}) {
        SCOPED_TRACE(herb);
        test.prepareForNextTest();
        startNewGameThroughInput(game);
        const ItemId heldId = static_cast<ItemId>(herb ? 162 : 164); // Widoweeps Berries or Cure Wounds.
        const ItemId targetId = static_cast<ItemId>(herb ? 163 : 165); // Empty bottle or Magic Potion.
        const Pointi held = giveToBackpack(0, heldId);
        const Pointi target = giveToBackpack(0, targetId);
        auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
        auto targetTape = tapes.custom([target] { return pParty->pCharacters[0].inventory.entry(target)->itemId; });
        auto bottleTape = tapes.totalItemCount(static_cast<ItemId>(163));
        auto speechTape = tapes.speeches();
        test.startTaping();

        mixInBackpack(game, held, target);

        EXPECT_EQ(heldTape, tape(ITEM_NULL, heldId, ITEM_NULL));
        EXPECT_CONTAINS(speechTape.flatten(), SPEECH_POTION_SUCCESS);
        if (herb) {
            EXPECT_EQ(targetTape, tape(targetId, static_cast<ItemId>(164))); // Cure Wounds.
            EXPECT_EQ(bottleTape, tape(1, 0));
        } else {
            EXPECT_EQ(targetTape, tape(targetId, static_cast<ItemId>(169))); // Cure Poison.
            EXPECT_EQ(bottleTape, tape(0, 1));
        }
    }
}

GAME_TEST(MM6Potion, MixThatDoesNotGoTogetherExplodes) {
    // Right-clicking a potion with another in hand said it couldn't be used that way. Cure Wounds and Resistance don't
    // go together, both are lost and the mix blows up in the knight's face for 10 to 20 fire damage.
    startNewGameThroughInput(game);
    const Pointi held = giveToBackpack(0, static_cast<ItemId>(164)); // Cure Wounds.
    const Pointi target = giveToBackpack(0, static_cast<ItemId>(168)); // Resistance.
    auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto cureWoundsTape = tapes.totalItemCount(static_cast<ItemId>(164));
    auto resistanceTape = tapes.totalItemCount(static_cast<ItemId>(168));
    auto hpTape = charTapes.hp(0);
    auto statusTape = tapes.statusBar();
    auto speechTape = tapes.speeches();
    auto screenTape = tapes.screen();
    test.startTaping();

    mixInBackpack(game, held, target);

    EXPECT_EQ(heldTape, tape(ITEM_NULL, static_cast<ItemId>(164), ITEM_NULL));
    EXPECT_EQ(cureWoundsTape, tape(1, 0));
    EXPECT_EQ(resistanceTape, tape(1, 0));
    EXPECT_LT(hpTape.delta(), 0);
    EXPECT_GE(hpTape.delta(), -20);
    EXPECT_CONTAINS(statusTape, localization->str(LSTR_OOOPS));
    EXPECT_CONTAINS(speechTape.flatten(), SPEECH_POTION_EXPLODE);
    EXPECT_EQ(screenTape.back(), SCREEN_GAME); // The explosion closes the character screen.
}
