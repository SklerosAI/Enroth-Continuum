#include <algorithm>
#include <array>
#include <cassert>
#include <climits>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8ClassPackTestHelpers.h"
#include "MM8HorseshoeTestHelpers.h"
#include "MM8SystemsEquipmentHelpers.h"
#include "GUI/UI/UIMessageScroll.h"
#include "OffscreenCaptureForTest.h"
#include "Engine/Snapshots/MM8SessionBacking.h"

#include "Engine/MM8/MM8Classes.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/EngineIocContainer.h"
#include "Engine/Evt/EvtInterpreter.h"
#include "Engine/Localization.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/Item.h"
#include "Engine/Party.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/SpellFxRenderer.h"
#include "Engine/Tables/IconFrameTable.h"

#include "GUI/GUIWindow.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/ItemGrid.h"
#include "GUI/UI/UIRest.h"

#include "Io/KeyboardActionMapping.h"

#include "Utility/ScopeGuard.h"

static constexpr ItemId kFlute = static_cast<ItemId>(634); // MM8's items.txt numbers.
static constexpr ItemId kOgreEar = static_cast<ItemId>(653);
static constexpr ItemId kGreenApple = static_cast<ItemId>(655);
static constexpr ItemId kHorseshoe = static_cast<ItemId>(656);
static constexpr ItemId kEnchantedAmulet = static_cast<ItemId>(657);
static constexpr ItemId kWidowsweepBerries = static_cast<ItemId>(200);
static constexpr ItemId kPhimaRoot = static_cast<ItemId>(205);
static constexpr ItemId kPoppyPod = static_cast<ItemId>(210);
static constexpr ItemId kMushroom = static_cast<ItemId>(215);

static constexpr SoundId kMM8Heal = static_cast<SoundId>(135); // MM8's "heal".
static constexpr SoundId kMM8Eat = static_cast<SoundId>(144); // MM8's "eat".
static constexpr SoundId kMM8Gong = static_cast<SoundId>(148); // MM8's "gong".
static constexpr SoundId kMM8Flute = static_cast<SoundId>(149); // MM8's "flute".
static constexpr SoundId kMM8Chimes = static_cast<SoundId>(152); // MM8's "chimes".
static constexpr SoundId kMM8Quest = static_cast<SoundId>(205); // MM8's "quest".

static void createHero(EngineController &game, Class classType) {
    // Creates a one-member MM8 party of the given starting class and enters Dagger Wound Island.
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (int face = 0; face < 30 && pParty->pCharacters[0].classType != classType; ++face) {
        game.pressGuiButton("PartyCreation_FaceNext");
        game.tick();
    }
    ASSERT_EQ(pParty->pCharacters[0].classType, classType);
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
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
}

static void fillFiveSlots(EngineController &game) {
    // Native roster recruits are a fixture, not an acquisition.
    for (int roster : {2, 3, 4, 5}) {
        EvtInstruction add(EVENT_Add);
        add.data.variable_descr.type = VAR_MM8_Players;
        add.data.variable_descr.value = roster;
        ASSERT_EQ(EvtInterpreter().executeInstruction(add).type, EVT_FLOW_NEXT);
    }
    ASSERT_EQ(pParty->pCharacters.size(), 5);
    // Re-selecting the already active portrait opens its character sheet and pauses the game clock.
    if (!pParty->hasActiveCharacter() || pParty->activeCharacterIndex() != 0) {
        game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
        game.tick();
    }
    ASSERT_EQ(pParty->activeCharacterIndex(), 0);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

static void packFixture(ItemId id) {
    // A granted item in the active member's pack, the party didn't find it.
    Item item;
    mm8::setItemIdIntoNull(&item, id, std::to_underlying(ITEM_IDENTIFIED));
    ASSERT_TRUE(pParty->activeCharacter().inventory.tryAdd(item));
}

static Pointi inventoryPoint(ItemId id) {
    const InventoryEntry entry = pParty->activeCharacter().inventory.find(id);
    assert(entry);
    const Pointi cell = entry.geometry().topLeft();
    return characterInventoryGridOrigin(GameTitle::MM8) + Pointi(cell.x * 32 + 16, cell.y * 32 + 16);
}

static void liftFromInventory(EngineController &game, ItemId id) {
    game.pressAndReleaseKey(keyboardActionMapping->keyFor(INPUT_ACTION_OPEN_INVENTORY));
    game.tick(2); // The key queues the Inventory for the next frame.
    ASSERT_EQ(current_screen_type, SCREEN_CHARACTERS);
    ASSERT_EQ(current_character_screen_window, WINDOW_CHARACTER_INVENTORY);
    game.pressAndReleaseButton(BUTTON_LEFT, inventoryPoint(id));
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, id);
}

static void useOnPortrait(EngineController &game, int slot) {
    game.pressAndReleaseButton(BUTTON_RIGHT, mm8HudPortraitPosition(slot) + Pointi(31, 40));
    game.tick();
}

static void closeInventory(EngineController &game) {
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

static void resetBuffAnimations() {
    // Earlier tests in the process can leave a finished animation's icon behind.
    for (PlayerBuffAnim &anim : EngineIocContainer::ResolveSpellFxRenderer()->pCharacterBuffs)
        anim = {};
}

static TestMultiTape<int> buffAnimationTape(CommonTapeRecorder &tapes) {
    return tapes.custom([] {
        AccessibleVector<int> result;
        for (size_t i = 0; i < pParty->pCharacters.size(); i++)
            result.push_back(EngineIocContainer::ResolveSpellFxRenderer()->pCharacterBuffs[i].uSpellIconID);
        return result;
    });
}

static void setCalendarFixture(EngineController &game, int month, int dayOfMonth) {
    // A declared clock fixture, for amulet dates a short test can't reach by waiting. Its tick also tapes any fixture
    // placed just before the call.
    pParty->GetPlayingTime() = Time(0, 0, 9, dayOfMonth % 7, dayOfMonth / 7, month);
    game.tick();
    ASSERT_EQ(pParty->uCurrentMonth, month);
    ASSERT_EQ(pParty->uCurrentDayOfMonth, dayOfMonth);
}

static AccessibleVector<SoundId> itemUseSounds(const TestMultiTape<SoundId> &sounds) {
    return sounds.flatten().filter([](SoundId id) {
        return id == kMM8Heal || id == kMM8Eat || id == kMM8Gong || id == kMM8Flute || id == kMM8Chimes || id == kMM8Quest || id == SOUND_error;
    });
}

GAME_TEST(MM8ItemUse, HorseshoeGivesTheClickedMemberTwoSkillPoints) {
    horseshoe_test::Setting native("0");
    // Using MM8's Horseshoe on a member was refused. The horseshoe is a granted pack fixture.
    createHero(game, CLASS_MM8_KNIGHT);
    fillFiveSlots(game);
    packFixture(kHorseshoe);
    resetBuffAnimations();
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto count = tapes.totalItemCount(kHorseshoe);
    auto points = charTapes.custom([](const Character &character) { return character.uSkillPoints; });
    auto anims = buffAnimationTape(tapes);
    auto sounds = tapes.sounds();
    auto speeches = tapes.speeches();
    auto status = tapes.statusBar();
    auto recovery = charTapes.areRecovering();
    test.startTaping();
    game.tick();
    liftFromInventory(game, kHorseshoe);
    useOnPortrait(game, 4);
    EXPECT_EQ(held, tape(ITEM_NULL, kHorseshoe, ITEM_NULL));
    EXPECT_EQ(count, tape(1, 0));
    EXPECT_EQ(recovery, tape({false, false, false, false, false}));
    EXPECT_EQ(points.size(), 2);
    EXPECT_EQ(points.delta(), tape(0, 0, 0, 0, 2));
    const int boost = pIconsFrameTable->animationId("spboost2");
    EXPECT_EQ(anims, tape({0, 0, 0, 0, 0}, {0, 0, 0, 0, boost}));
    EXPECT_EQ(itemUseSounds(sounds), tape(kMM8Quest));
    EXPECT_TRUE(speeches.flatten().empty());
    EXPECT_MISSES(status, localization->str(LSTR_2_SKILL_POINTS)); // MM8 shows no text for it.
}

GAME_TEST(MM8ItemUse, HorseshoeStillGivesADeadMemberItsPoints) {
    horseshoe_test::Setting native("0");
    // Using MM8's Horseshoe on a dead member was refused, MM8 refuses nobody and uses each one up once. The
    // horseshoes and the death are fixtures.
    createHero(game, CLASS_MM8_KNIGHT);
    fillFiveSlots(game);
    packFixture(kHorseshoe);
    packFixture(kHorseshoe);
    Character &dead = pParty->pCharacters[2];
    dead.health = 0;
    dead.conditions.set(CONDITION_DEAD, pParty->GetPlayingTime());
    auto count = tapes.totalItemCount(kHorseshoe);
    auto points = charTapes.custom([](const Character &character) { return character.uSkillPoints; });
    auto conditions = charTapes.conditions();
    auto sounds = tapes.sounds();
    test.startTaping();
    game.tick();
    for (int i = 0; i < 2; ++i) {
        liftFromInventory(game, kHorseshoe);
        useOnPortrait(game, 2);
        closeInventory(game);
    }
    EXPECT_EQ(count, tape(2, 1, 0));
    EXPECT_EQ(points.size(), 3);
    EXPECT_EQ(points.delta(), tape(0, 0, 4, 0, 0));
    EXPECT_EQ(conditions.slice(2), tape(CONDITION_DEAD));
    EXPECT_EQ(itemUseSounds(sounds), tape(kMM8Quest, kMM8Quest));
}

GAME_TEST(MM8ItemUse, GreenAppleFeedsThePartyOnce) {
    // Using MM8's Green Apple on a member was refused. The apple is a granted pack fixture.
    createHero(game, CLASS_MM8_KNIGHT);
    fillFiveSlots(game);
    packFixture(kGreenApple);
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto count = tapes.totalItemCount(kGreenApple);
    auto food = tapes.food();
    auto portraits = charTapes.portraits();
    auto sounds = tapes.sounds();
    auto speeches = tapes.speeches();
    test.startTaping();
    game.tick();
    liftFromInventory(game, kGreenApple);
    useOnPortrait(game, 3);
    EXPECT_EQ(held, tape(ITEM_NULL, kGreenApple, ITEM_NULL));
    EXPECT_EQ(count, tape(1, 0));
    EXPECT_EQ(food.adjacentDeltas(), tape(1));
    EXPECT_EQ(speeches.flatten(), tape(SPEECH_SKILL_INCREASE));
    EXPECT_TRUE(portraits.slice(3).containsAny(PORTRAIT_SMILE, PORTRAIT_WIDE_SMILE, PORTRAIT_45));
    for (int slot : {0, 1, 2, 4})
        EXPECT_FALSE(portraits.slice(slot).containsAny(PORTRAIT_SMILE, PORTRAIT_WIDE_SMILE, PORTRAIT_45));
    EXPECT_EQ(itemUseSounds(sounds), tape(kMM8Eat));
}

GAME_TEST(MM8ItemUse, OgreEarFeedsThePartyAndHorrifiesAKnight) {
    // Using MM8's Ogre Ear on a member was refused. The ear is a granted pack fixture.
    createHero(game, CLASS_MM8_KNIGHT);
    packFixture(kOgreEar);
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto count = tapes.totalItemCount(kOgreEar);
    auto food = tapes.food();
    auto sounds = tapes.sounds();
    auto speeches = tapes.speeches();
    auto status = tapes.statusBar();
    test.startTaping();
    game.tick();
    liftFromInventory(game, kOgreEar);
    useOnPortrait(game, 0);
    EXPECT_EQ(held, tape(ITEM_NULL, kOgreEar, ITEM_NULL));
    EXPECT_EQ(count, tape(1, 0));
    EXPECT_EQ(food.adjacentDeltas(), tape(1));
    EXPECT_EQ(speeches.flatten(), tape(SPEECH_SP_DRAINED));
    EXPECT_CONTAINS(status, localization->str(static_cast<LstrId>(31))); // MM8's Ogre Ear line.
    EXPECT_EQ(itemUseSounds(sounds), tape(kMM8Eat));
}

GAME_TEST(MM8ItemUse, OgreEarPleasesATroll) {
    // Using MM8's Ogre Ear was refused. The troll, minotaur, vampire and dragon lines smile at it as at a Green Apple.
    // The ear is a granted pack fixture.
    createHero(game, CLASS_MM8_TROLL);
    packFixture(kOgreEar);
    auto count = tapes.totalItemCount(kOgreEar);
    auto food = tapes.food();
    auto speeches = tapes.speeches();
    test.startTaping();
    game.tick();
    liftFromInventory(game, kOgreEar);
    useOnPortrait(game, 0);
    EXPECT_EQ(count, tape(1, 0));
    EXPECT_EQ(food.adjacentDeltas(), tape(1));
    EXPECT_EQ(speeches.flatten(), tape(SPEECH_SKILL_INCREASE));
}

GAME_TEST(MM8ItemUse, EveryNativeFormConsumesAnOgreEarWithItsOwnReactionWithoutChangingProgression) {
    // Eating an Ogre Ear adds one food and gives each native form its human or monstrous reaction.
    ASSERT_NO_FATAL_FAILURE(createHero(game, CLASS_MM8_KNIGHT));
    ::testing::Test::RecordProperty("initialized_games", 1);
    auto &hero = pParty->pCharacters[0];
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto food = tapes.food();
    auto speeches = tapes.speeches();
    auto sounds = tapes.sounds();
    auto count = tapes.totalItemCount(kOgreEar);
    auto progression = tapes.custom([&] {
        return std::tuple(hero.experience, hero.uLevel, hero.uSkillPoints, hero.health, hero.mana,
            pParty->GetGold(), pParty->pCharacters.mm8BindingForRoster(0).instanceId);
    });
    std::vector<SpeechId> expectedSpeeches;
    std::vector<SoundId> expectedSounds;
    std::vector<ItemId> expectedHeld = {ITEM_NULL};
    std::vector<int> expectedCount;
    for (int cls = 0; cls < 16; ++cls) {
        SCOPED_TRACE(cls);
        hero.classType = *mm8::engineClass(cls);
        packFixture(kOgreEar);
        test.startTaping();
        game.tick();
        ASSERT_NO_FATAL_FAILURE(liftFromInventory(game, kOgreEar));
        ASSERT_NO_FATAL_FAILURE(useOnPortrait(game, 0));
        test.stopTaping();
        expectedSpeeches.push_back((0xF3C0u & (1u << cls)) ? SPEECH_SKILL_INCREASE : SPEECH_SP_DRAINED);
        expectedSounds.push_back(kMM8Eat);
        expectedHeld.insert(expectedHeld.end(), {kOgreEar, ITEM_NULL});
        expectedCount.insert(expectedCount.end(), {1, 0});
        ASSERT_NO_FATAL_FAILURE(closeInventory(game));
    }
    const auto spoken = speeches.flatten();
    EXPECT_EQ(std::vector(spoken.begin(), spoken.end()), expectedSpeeches);
    const auto played = itemUseSounds(sounds);
    EXPECT_EQ(std::vector(played.begin(), played.end()), expectedSounds);
    EXPECT_EQ(std::vector(held.begin(), held.end()), expectedHeld);
    EXPECT_EQ(std::vector(count.begin(), count.end()), expectedCount);
    EXPECT_EQ(food.adjacentDeltas(), tape(1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1));
    EXPECT_EQ(progression.size(), 1);
    ::testing::Test::RecordProperty("native_ogre_ear_input_cases", 16);
}

GAME_TEST(MM8ItemUse, FlutePlaysWithoutBeingUsedUp) {
    // Using MM8's Flute was refused. Vanilla MM8 plays the Heal sound for it, the GrayFace correction plays its own.
    // The flute is a granted pack fixture.
    createHero(game, CLASS_MM8_KNIGHT);
    packFixture(kFlute);
    const bool oldFix = engine->config->gameplay.FixMM8FluteSound.value();
    EXPECT_TRUE(oldFix); // The GrayFace correction is on in an unconfigured session.
    ScopeGuard restore([&] { engine->config->gameplay.FixMM8FluteSound.setValue(oldFix); });
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto count = tapes.totalItemCount(kFlute);
    auto sounds = tapes.sounds();
    test.startTaping();
    game.tick();
    liftFromInventory(game, kFlute);
    for (bool fixed : {false, true}) {
        engine->config->gameplay.FixMM8FluteSound.setValue(fixed);
        useOnPortrait(game, 0);
    }
    EXPECT_EQ(held, tape(ITEM_NULL, kFlute));
    EXPECT_EQ(count, tape(1));
    EXPECT_EQ(itemUseSounds(sounds), tape(kMM8Heal, kMM8Flute));
}

GAME_TEST(MM8ItemUse, EnchantedAmuletOnTheNewGameDate) {
    // Using MM8's Enchanted Amulet was refused. On the first week of January it adds a permanent point of Might. The
    // amulet is a granted pack fixture.
    createHero(game, CLASS_MM8_KNIGHT);
    fillFiveSlots(game);
    ASSERT_EQ(pParty->uCurrentMonth, 0);
    ASSERT_EQ(pParty->uCurrentMonthWeek, 0);
    ASSERT_EQ(pParty->uCurrentDayOfMonth, 0);
    packFixture(kEnchantedAmulet);
    resetBuffAnimations();
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto count = tapes.totalItemCount(kEnchantedAmulet);
    auto might = charTapes.custom([](const Character &character) { return character._stats[ATTRIBUTE_MIGHT]; });
    auto conditions = charTapes.conditions();
    auto anims = buffAnimationTape(tapes);
    auto sounds = tapes.sounds();
    auto speeches = tapes.speeches();
    auto status = tapes.statusBar();
    test.startTaping();
    game.tick();
    liftFromInventory(game, kEnchantedAmulet);
    useOnPortrait(game, 4);
    EXPECT_EQ(held, tape(ITEM_NULL, kEnchantedAmulet, ITEM_NULL));
    EXPECT_EQ(count, tape(1, 0));
    EXPECT_EQ(might.size(), 2);
    EXPECT_EQ(might.delta(), tape(0, 0, 0, 0, 1));
    EXPECT_EQ(conditions.size(), 1);
    const int boost = pIconsFrameTable->animationId("spboost2");
    EXPECT_EQ(anims, tape({0, 0, 0, 0, 0}, {0, 0, 0, 0, boost}));
    EXPECT_EQ(speeches.flatten(), tape(SPEECH_QUEST_GOT));
    EXPECT_EQ(itemUseSounds(sounds), tape(kMM8Chimes));
    EXPECT_CONTAINS(status, fmt::format("+1 {} {}", localization->attributeName(ATTRIBUTE_MIGHT), localization->str(LSTR_PERMANENT)));
}

GAME_TEST(MM8ItemUse, EnchantedAmuletRewardFollowsTheMonthAndWeek) {
    // Using MM8's Enchanted Amulet was refused, its reward depends on the month and grows with the week. The dates are
    // declared clock fixtures and the amulets granted pack fixtures.
    createHero(game, CLASS_MM8_KNIGHT);
    fillFiveSlots(game);
    auto stat = [&](Attribute attribute) {
        return charTapes.custom(4, [attribute](const Character &character) { return character._stats[attribute]; });
    };
    auto intellect = stat(ATTRIBUTE_INTELLIGENCE);
    auto accuracy = stat(ATTRIBUTE_ACCURACY);
    auto speed = stat(ATTRIBUTE_SPEED);
    auto gold = tapes.gold();
    auto food = tapes.food();
    auto points = charTapes.custom(4, [](const Character &character) { return character.uSkillPoints; });
    auto experience = charTapes.experience(4);
    auto resistances = charTapes.custom(4, [](const Character &character) {
        return AccessibleVector<int>({character.sResFireBase, character.sResAirBase, character.sResWaterBase,
                                      character.sResEarthBase, character.sResMindBase, character.sResBodyBase});
    });
    auto count = tapes.totalItemCount(kEnchantedAmulet);
    auto sounds = tapes.sounds();
    test.startTaping();
    game.tick();
    const std::array<std::pair<int, int>, 8> dates = {{{1, 8}, {4, 1}, {5, 1}, {7, 15}, {8, 22}, {9, 8}, {10, 1}, {11, 1}}};
    for (auto [month, day] : dates) {
        SCOPED_TRACE(month);
        packFixture(kEnchantedAmulet);
        setCalendarFixture(game, month, day);
        liftFromInventory(game, kEnchantedAmulet);
        useOnPortrait(game, 4);
        closeInventory(game);
    }
    EXPECT_EQ(intellect.adjacentDeltas(), tape(2)); // February, second week.
    EXPECT_EQ(accuracy.adjacentDeltas(), tape(1)); // May.
    EXPECT_EQ(speed.adjacentDeltas(), tape(1)); // June.
    EXPECT_EQ(gold.adjacentDeltas(), tape(3000)); // August, third week.
    EXPECT_EQ(food.adjacentDeltas(), tape(20)); // September, fourth week.
    EXPECT_EQ(points.adjacentDeltas(), tape(4)); // October, second week.
    EXPECT_EQ(experience.adjacentDeltas(), tape(2500)); // November.
    ASSERT_EQ(resistances.size(), 2); // December raises one of six base resistances.
    const AccessibleVector<int> raised = resistances.delta();
    EXPECT_EQ(std::ranges::count(raised, 1), 1);
    EXPECT_EQ(std::ranges::count(raised, 0), 5);
    AccessibleVector<int> packedAndUsed = {0};
    for (size_t i = 0; i < dates.size(); ++i) {
        packedAndUsed.push_back(1);
        packedAndUsed.push_back(0);
    }
    EXPECT_EQ(count, packedAndUsed);
    EXPECT_EQ(itemUseSounds(sounds), tape(kMM8Chimes, kMM8Chimes, kMM8Chimes, kMM8Chimes, kMM8Chimes, kMM8Chimes, kMM8Chimes, kMM8Chimes));
}

GAME_TEST(MM8ItemUse, EnchantedAmuletCurseFollowsTheDay) {
    // Using MM8's Enchanted Amulet was refused, on some days it petrifies, eradicates or kills the member it's used on.
    // The dates are declared clock fixtures and the amulets granted pack fixtures.
    createHero(game, CLASS_MM8_KNIGHT);
    fillFiveSlots(game);
    auto conditions = charTapes.conditions();
    auto might = charTapes.custom([](const Character &character) { return character._stats[ATTRIBUTE_MIGHT]; });
    auto sounds = tapes.sounds();
    test.startTaping();
    game.tick();
    for (auto [day, slot] : {std::pair{4, 1}, std::pair{6, 2}, std::pair{12, 3}}) {
        SCOPED_TRACE(day);
        packFixture(kEnchantedAmulet);
        setCalendarFixture(game, 0, day);
        liftFromInventory(game, kEnchantedAmulet);
        useOnPortrait(game, slot);
        closeInventory(game);
    }
    EXPECT_EQ(conditions.slice(0).unique(), tape(CONDITION_GOOD));
    EXPECT_EQ(conditions.slice(1).unique(), tape(CONDITION_GOOD, CONDITION_PETRIFIED));
    EXPECT_EQ(conditions.slice(2).unique(), tape(CONDITION_GOOD, CONDITION_ERADICATED));
    EXPECT_EQ(conditions.slice(3).unique(), tape(CONDITION_GOOD, CONDITION_DEAD));
    EXPECT_EQ(conditions.slice(4).unique(), tape(CONDITION_GOOD));
    EXPECT_EQ(might.delta(), tape(0, 1, 1, 2, 0)); // The third date is in the second week.
    EXPECT_EQ(itemUseSounds(sounds), tape(kMM8Chimes, kMM8Gong, kMM8Chimes, kMM8Gong, kMM8Chimes, kMM8Gong));
}

GAME_TEST(MM8ItemUse, EnchantedAmuletPetrifiesAfterWaitingFourDawns) {
    // Using MM8's Enchanted Amulet was refused, and waiting through the days moves it onto its petrifying day. The
    // amulet is a granted pack fixture.
    createHero(game, CLASS_MM8_KNIGHT);
    pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(107));
    game.goToGame();
    const bool noActors = engine->config->debug.NoActors.value();
    ScopeGuard restore([&] { engine->config->debug.NoActors.setValue(noActors); });
    engine->config->debug.NoActors.setValue(true); // No rest encounter cuts a wait short.
    packFixture(kEnchantedAmulet);
    auto day = tapes.custom([] { return pParty->uCurrentDayOfMonth; });
    auto conditions = charTapes.conditions();
    auto might = charTapes.custom(0, [](const Character &character) { return character._stats[ATTRIBUTE_MIGHT]; });
    auto sounds = tapes.sounds();
    test.startTaping();
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_REST);
    for (int i = 0; i < 4; ++i) {
        // Isolate the calendar from ordinary sleep-deprivation death/insanity rolls. Waiting still advances the clock.
        pParty->days_played_without_rest = 0;
        game.pressGuiButton("Rest_WaitTillDawn");
        game.tick();
        for (int frame = 0; frame < 200 && remainingRestTime; ++frame)
            game.tick();
        ASSERT_EQ(remainingRestTime, 0_ticks);
        ASSERT_EQ(current_screen_type, SCREEN_REST);
        ASSERT_FALSE(pParty->pCharacters[0].IsDead());
        ASSERT_GT(pParty->pCharacters[0].health, 0);
    }
    game.pressGuiButton("Rest_Exit");
    game.tick(2); // ExitRest queues Escape for the following frame.
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_EQ(pParty->uCurrentDayOfMonth, 4);
    liftFromInventory(game, kEnchantedAmulet);
    useOnPortrait(game, 0);
    EXPECT_EQ(day, tape(0, 1, 2, 3, 4));
    EXPECT_EQ(conditions.slice(0).back(), CONDITION_PETRIFIED);
    EXPECT_EQ(might.adjacentDeltas(), tape(1));
    EXPECT_EQ(itemUseSounds(sounds), tape(kMM8Chimes, kMM8Gong));
}

GAME_TEST(MM8ItemUse, MM7UseIdsNoLongerConsumeMM8QuestItems) {
    // MM7's use-item ids hit unrelated MM8 quest items, consuming them for food or skill points, playing instrument
    // sounds or teleporting the party to MM7's Strange Temple. The quest items are granted pack fixtures.
    createHero(game, CLASS_MM8_KNIGHT);
    const std::array<ItemId, 6> legacy = {ITEM_GENIE_LAMP, ITEM_RED_APPLE, ITEM_QUEST_LUTE, ITEM_QUEST_FAERIE_PIPES,
                                          ITEM_HORSESHOE, ITEM_TEMPLE_IN_A_BOTTLE};
    for (ItemId id : legacy)
        packFixture(id);
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto count = tapes.totalItemCount();
    auto food = tapes.food();
    auto gold = tapes.gold();
    auto map = tapes.map();
    auto points = charTapes.custom(0, [](const Character &character) { return character.uSkillPoints; });
    auto might = charTapes.custom(0, [](const Character &character) { return character._stats[ATTRIBUTE_MIGHT]; });
    auto conditions = charTapes.conditions();
    auto sounds = tapes.sounds();
    auto status = tapes.statusBar();
    test.startTaping();
    game.tick();
    Pointi from = inventoryPoint(legacy[0]);
    liftFromInventory(game, legacy[0]);
    for (size_t i = 0; i < legacy.size(); ++i) {
        SCOPED_TRACE(std::to_underlying(legacy[i]));
        if (i > 0) {
            game.pressAndReleaseButton(BUTTON_LEFT, from); // The refused item goes back where it came from.
            game.tick();
            ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
            from = inventoryPoint(legacy[i]);
            game.pressAndReleaseButton(BUTTON_LEFT, from);
            game.tick();
            ASSERT_EQ(pParty->pPickedItem.itemId, legacy[i]);
        }
        useOnPortrait(game, 0);
        EXPECT_CONTAINS(status, localization->format(LSTR_S_CAN_NOT_BE_USED_THAT_WAY, pParty->pPickedItem.GetDisplayName()));
    }
    EXPECT_EQ(held, tape(ITEM_NULL, legacy[0], ITEM_NULL, legacy[1], ITEM_NULL, legacy[2], ITEM_NULL, legacy[3], ITEM_NULL, legacy[4],
                         ITEM_NULL, legacy[5]));
    EXPECT_EQ(count.size(), 1);
    EXPECT_EQ(food.size(), 1);
    EXPECT_EQ(gold.size(), 1);
    EXPECT_EQ(map.size(), 1);
    EXPECT_EQ(points.size(), 1);
    EXPECT_EQ(might.size(), 1);
    EXPECT_EQ(conditions.size(), 1);
    EXPECT_EQ(itemUseSounds(sounds), tape(SOUND_error, SOUND_error, SOUND_error, SOUND_error, SOUND_error, SOUND_error));
    for (SoundId legacySound : {SOUND_luteguitar, SOUND_panflute, SOUND_chimes, SOUND_gong})
        EXPECT_MISSES(sounds.flatten(), legacySound);
}

GAME_TEST(MM8ItemUse, WidowsweepBerriesHealTheClickedMember) {
    // Eating MM8's Widowsweep Berries was refused. The berries and the wounds are fixtures.
    createHero(game, CLASS_MM8_KNIGHT);
    fillFiveSlots(game);
    packFixture(kWidowsweepBerries);
    for (Character &member : pParty->pCharacters)
        member.health = 1;
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto count = tapes.totalItemCount(kWidowsweepBerries);
    auto health = charTapes.hps();
    auto conditions = charTapes.conditions();
    auto recovery = charTapes.areRecovering();
    auto sounds = tapes.sounds();
    auto speeches = tapes.speeches();
    test.startTaping();
    game.tick();
    liftFromInventory(game, kWidowsweepBerries);
    useOnPortrait(game, 4);
    game.tick(); // Process the inventory Escape queued by the edible-reagent tail.
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_EQ(held, tape(ITEM_NULL, kWidowsweepBerries, ITEM_NULL));
    EXPECT_EQ(count, tape(1, 0));
    EXPECT_EQ(health, tape({1, 1, 1, 1, 1}, {1, 1, 1, 1, 3}));
    EXPECT_EQ(conditions.size(), 1);
    EXPECT_EQ(recovery, tape({false, false, false, false, false}, {true, false, false, false, false}));
    EXPECT_EQ(speeches.flatten(), tape(SPEECH_DRINK_POTION));
    EXPECT_EQ(itemUseSounds(sounds), tape(kMM8Eat));
}

GAME_TEST(MM8ItemUse, PhimaRootRestoresTwoSpellPoints) {
    // Eating MM8's Phima Root was refused. The root and the spent spell points are fixtures.
    createHero(game, CLASS_MM8_NECROMANCER);
    packFixture(kPhimaRoot);
    ASSERT_GE(pParty->pCharacters[0].GetMaxMana(), 2);
    pParty->pCharacters[0].mana = 0;
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto count = tapes.totalItemCount(kPhimaRoot);
    auto mana = charTapes.mp(0);
    auto sounds = tapes.sounds();
    auto speeches = tapes.speeches();
    test.startTaping();
    game.tick();
    liftFromInventory(game, kPhimaRoot);
    useOnPortrait(game, 0);
    EXPECT_EQ(held, tape(ITEM_NULL, kPhimaRoot, ITEM_NULL));
    EXPECT_EQ(count, tape(1, 0));
    EXPECT_EQ(mana, tape(0, 2));
    EXPECT_EQ(speeches.flatten(), tape(SPEECH_DRINK_POTION));
    EXPECT_EQ(itemUseSounds(sounds), tape(kMM8Eat));
}

GAME_TEST(MM8ItemUse, PhimaRootStopsAtMaximumSpellPoints) {
    // Eating MM8's Phima Root was refused, it restores no more than the member's maximum. The root and the spent
    // spell point are fixtures.
    createHero(game, CLASS_MM8_NECROMANCER);
    packFixture(kPhimaRoot);
    const int maxMana = pParty->pCharacters[0].GetMaxMana();
    ASSERT_GE(maxMana, 1);
    pParty->pCharacters[0].mana = maxMana - 1;
    auto count = tapes.totalItemCount(kPhimaRoot);
    auto mana = charTapes.mp(0);
    auto sounds = tapes.sounds();
    test.startTaping();
    game.tick();
    liftFromInventory(game, kPhimaRoot);
    useOnPortrait(game, 0);
    EXPECT_EQ(count, tape(1, 0));
    EXPECT_EQ(mana, tape(maxMana - 1, maxMana));
    EXPECT_EQ(itemUseSounds(sounds), tape(kMM8Eat));
}

GAME_TEST(MM8ItemUse, PoppyPodPoisonsTheClickedMember) {
    // Eating MM8's Poppy Pod was refused. The pod is a granted pack fixture.
    createHero(game, CLASS_MM8_KNIGHT);
    fillFiveSlots(game);
    packFixture(kPoppyPod);
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto count = tapes.totalItemCount(kPoppyPod);
    auto conditions = charTapes.conditions();
    auto health = charTapes.hps();
    auto sounds = tapes.sounds();
    auto speeches = tapes.speeches();
    test.startTaping();
    game.tick();
    liftFromInventory(game, kPoppyPod);
    useOnPortrait(game, 1);
    EXPECT_EQ(held, tape(ITEM_NULL, kPoppyPod, ITEM_NULL));
    EXPECT_EQ(count, tape(1, 0));
    EXPECT_EQ(conditions.slice(1).unique(), tape(CONDITION_GOOD, CONDITION_POISON_WEAK));
    for (int slot : {0, 2, 3, 4})
        EXPECT_EQ(conditions.slice(slot).unique(), tape(CONDITION_GOOD));
    EXPECT_EQ(health.size(), 1);
    EXPECT_EQ(speeches.flatten(), tape(SPEECH_POISONED)); // The poisoning itself, the pod has no reaction of its own.
    EXPECT_EQ(itemUseSounds(sounds), tape(kMM8Eat));
}

GAME_TEST(MM8ItemUse, OtherReagentsAreRefusedAndKept) {
    // MM8 eats only three reagents and refuses the rest. The mushroom is a granted pack fixture.
    createHero(game, CLASS_MM8_NECROMANCER);
    packFixture(kMushroom);
    pParty->pCharacters[0].health = 1;
    pParty->pCharacters[0].mana = 0;
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto count = tapes.totalItemCount(kMushroom);
    auto food = tapes.food();
    auto health = charTapes.hp(0);
    auto mana = charTapes.mp(0);
    auto conditions = charTapes.conditions();
    auto sounds = tapes.sounds();
    auto speeches = tapes.speeches();
    auto status = tapes.statusBar();
    test.startTaping();
    game.tick();
    liftFromInventory(game, kMushroom);
    useOnPortrait(game, 0);
    EXPECT_EQ(held, tape(ITEM_NULL, kMushroom));
    EXPECT_EQ(count, tape(1));
    EXPECT_EQ(food.size(), 1);
    EXPECT_EQ(health, tape(1));
    EXPECT_EQ(mana, tape(0));
    EXPECT_EQ(conditions.size(), 1);
    EXPECT_TRUE(speeches.flatten().empty());
    EXPECT_CONTAINS(status, localization->format(LSTR_S_CAN_NOT_BE_USED_THAT_WAY, pParty->pPickedItem.GetDisplayName()));
    EXPECT_EQ(itemUseSounds(sounds), tape(SOUND_error));
}

GAME_TEST(MM8ItemUse, RepeatedPureMightPotionStaysInTheHand) {
    // A second Pure Might potion was used up although it did nothing. The earlier drink and the potion are fixtures.
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        createHero(game, CLASS_MM8_KNIGHT);
        engine->config->gameplay.FixWastedBlackPotion.setValue(fixed);
        pParty->pCharacters[0]._pureStatPotionUsed[ATTRIBUTE_MIGHT] = true;
        packFixture(ITEM_POTION_PURE_MIGHT);
        auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
        auto count = tapes.totalItemCount(ITEM_POTION_PURE_MIGHT);
        auto might = charTapes.stat(0, ATTRIBUTE_MIGHT);
        auto recovery = charTapes.isRecovering(0);
        auto speeches = tapes.speeches();
        test.startTaping();
        game.tick();
        liftFromInventory(game, ITEM_POTION_PURE_MIGHT);
        useOnPortrait(game, 0);
        EXPECT_EQ(might.size(), 1);
        if (fixed) {
            EXPECT_EQ(held, tape(ITEM_NULL, ITEM_POTION_PURE_MIGHT));
            EXPECT_EQ(count, tape(1));
            EXPECT_EQ(recovery, tape(false));
            EXPECT_TRUE(speeches.flatten().empty());
        } else {
            EXPECT_EQ(held, tape(ITEM_NULL, ITEM_POTION_PURE_MIGHT, ITEM_NULL));
            EXPECT_EQ(count, tape(1, 0));
            EXPECT_EQ(recovery, tape(false, true));
            EXPECT_EQ(speeches.flatten(), tape(SPEECH_DRINK_POTION));
        }
    }
}

GAME_TEST(MM8Horseshoe, DefaultChoiceAcceptsEveryValueOnTheBodyOrFifthPortraitOnce) {
    horseshoe_test::Setting choice(nullptr);
    createHero(game, CLASS_MM8_KNIGHT);
    fillFiveSlots(game);
    std::array<int, 5> expected;
    for (size_t i = 0; i < expected.size(); ++i)
        expected[i] = pParty->pCharacters[i].uSkillPoints;
    // Dead members retain the original game's eligibility. Their condition is a declared fixture.
    pParty->pCharacters[4].health = 0;
    pParty->pCharacters[4].conditions.set(CONDITION_DEAD, pParty->GetPlayingTime());
    for (int points = 2; points <= 10; ++points) {
        SCOPED_TRACE(points);
        packFixture(kHorseshoe);
        liftFromInventory(game, kHorseshoe);
        const int slot = points % 2 ? 4 : 0;
        if (slot)
            useOnPortrait(game, slot);
        else
            horseshoe_test::onBody(game);
        ASSERT_TRUE(monsterLootPopupOpen());
        ASSERT_EQ(current_screen_type, SCREEN_MONSTER_LOOT);
        EXPECT_EQ(pParty->pCharacters[slot].uSkillPoints, expected[slot]);
        EXPECT_EQ(pParty->pPickedItem.itemId, kHorseshoe);
        game.pressAndReleaseKey(PlatformKey::KEY_F5);
        game.tick();
        EXPECT_TRUE(monsterLootPopupOpen());
        game.pressGuiButton(fmt::format("Horseshoe_Points{}", points));
        game.tick();
        expected[slot] += points;
        EXPECT_FALSE(monsterLootPopupOpen());
        EXPECT_EQ(current_screen_type, SCREEN_CHARACTERS);
        EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        for (size_t i = 0; i < expected.size(); ++i)
            EXPECT_EQ(pParty->pCharacters[i].uSkillPoints, expected[i]);
        chooseMM8HorseshoeSkillPoints(points); // A retired message cannot pay again.
        EXPECT_EQ(pParty->pCharacters[slot].uSkillPoints, expected[slot]);
        closeInventory(game);
    }
    EXPECT_EQ(horseshoe_test::count(*pParty), 0);
    EXPECT_TRUE(pParty->pCharacters[4].conditions.has(CONDITION_DEAD));
}

GAME_TEST(MM8Horseshoe, CancelRetainsCursorAndReorderedRecipientsKeepTheirOwnReward) {
    horseshoe_test::Setting choice("1");
    createHero(game, CLASS_MM8_KNIGHT);
    fillFiveSlots(game);
    packFixture(kHorseshoe);
    liftFromInventory(game, kHorseshoe);
    const auto held = captureMM8ItemFields(pParty->pPickedItem, mm8::liveItemDefinition(kHorseshoe));
    Character &recipient = pParty->pCharacters[4];
    const int points = recipient.uSkillPoints;
    useOnPortrait(game, 4);
    ASSERT_TRUE(monsterLootPopupOpen());
    game.pressGuiButton("Horseshoe_Cancel");
    game.tick();
    EXPECT_FALSE(monsterLootPopupOpen());
    EXPECT_EQ(recipient.uSkillPoints, points);
    EXPECT_EQ(captureMM8ItemFields(pParty->pPickedItem, mm8::liveItemDefinition(kHorseshoe)), held);
    useOnPortrait(game, 4);
    ASSERT_TRUE(monsterLootPopupOpen());
    // Reorder is a membership fixture. The pending recipient remains retained body 5 rather than active slot 4.
    pParty->pCharacters.setActiveRosterIds(std::array<size_t, 5>{5, 0, 2, 3, 4});
    game.pressGuiButton("Horseshoe_Points7");
    game.tick();
    EXPECT_FALSE(monsterLootPopupOpen());
    EXPECT_EQ(recipient.uSkillPoints, points + 7);
    EXPECT_EQ(pParty->pCharacters.rosterIdAt(0), 5u);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    closeInventory(game);

    packFixture(kHorseshoe);
    liftFromInventory(game, kHorseshoe);
    const int inactivePoints = pParty->pCharacters[4].uSkillPoints;
    useOnPortrait(game, 4);
    pParty->pCharacters.setActiveRosterIds(std::array<size_t, 4>{5, 0, 2, 3});
    game.pressGuiButton("Horseshoe_Points8");
    game.tick();
    EXPECT_FALSE(monsterLootPopupOpen());
    EXPECT_EQ(pParty->pCharacters.rosterAt(4).uSkillPoints, inactivePoints);
    EXPECT_EQ(pParty->pPickedItem.itemId, kHorseshoe);
}

GAME_TEST(MM8Horseshoe, ChangedCursorAndRetiredSessionCannotSpendThePendingChoice) {
    horseshoe_test::Setting choice("1");
    createHero(game, CLASS_MM8_KNIGHT);
    packFixture(kHorseshoe);
    liftFromInventory(game, kHorseshoe);
    const Item original = pParty->pPickedItem;
    const int points = pParty->pCharacters[0].uSkillPoints;
    useOnPortrait(game, 0);
    ASSERT_TRUE(monsterLootPopupOpen());
    pParty->pPickedItem.flags &= ~ITEM_IDENTIFIED; // Changed same-ID cursor owner is a declared stale-message fixture.
    game.pressGuiButton("Horseshoe_Points6");
    game.tick();
    EXPECT_FALSE(monsterLootPopupOpen());
    EXPECT_EQ(pParty->pCharacters[0].uSkillPoints, points);
    EXPECT_EQ(pParty->pPickedItem.itemId, kHorseshoe);
    EXPECT_NE(pParty->pPickedItem.flags, original.flags);
    pParty->pPickedItem = original;
    useOnPortrait(game, 0);
    ASSERT_TRUE(monsterLootPopupOpen());
    beginMM8NewSessionBacking(*pParty); // Explicit session replacement fixture, not gameplay progression.
    game.pressGuiButton("Horseshoe_Points6");
    game.tick();
    EXPECT_FALSE(monsterLootPopupOpen());
    EXPECT_EQ(pParty->pCharacters[0].uSkillPoints, points);
    EXPECT_EQ(captureMM8ItemFields(pParty->pPickedItem, mm8::liveItemDefinition(kHorseshoe)),
              captureMM8ItemFields(original, mm8::liveItemDefinition(kHorseshoe)));
}

GAME_TEST(MM8Horseshoe, InvalidChoicesAndSkillPointOverflowLeaveTheShoeUnspent) {
    horseshoe_test::Setting choice("1");
    createHero(game, CLASS_MM8_KNIGHT);
    packFixture(kHorseshoe);
    liftFromInventory(game, kHorseshoe);
    pParty->pCharacters[0].uSkillPoints = INT_MAX; // Exact arithmetic boundary fixture.
    useOnPortrait(game, 0);
    ASSERT_TRUE(monsterLootPopupOpen());
    for (int points : {1, 11, 2, 10}) {
        chooseMM8HorseshoeSkillPoints(points);
        EXPECT_TRUE(monsterLootPopupOpen());
        EXPECT_EQ(pParty->pCharacters[0].uSkillPoints, INT_MAX);
        EXPECT_EQ(pParty->pPickedItem.itemId, kHorseshoe);
    }
    pParty->pCharacters[0].uSkillPoints = INT_MAX - 2;
    game.pressGuiButton("Horseshoe_Points2");
    game.tick();
    EXPECT_FALSE(monsterLootPopupOpen());
    EXPECT_EQ(pParty->pCharacters[0].uSkillPoints, INT_MAX);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
}

GAME_TEST(MM8Horseshoe, DISABLED_CaptureChoice) {
    horseshoe_test::Setting choice(nullptr);
    const char *path = std::getenv("ENROTH_MM8_HORSESHOE_CAPTURE_PATH");
    ASSERT_TRUE(isOffscreenCapturePath(path));
    createHero(game, CLASS_MM8_KNIGHT);
    fillFiveSlots(game);
    packFixture(kHorseshoe);
    liftFromInventory(game, kHorseshoe);
    useOnPortrait(game, 4);
    ASSERT_TRUE(monsterLootPopupOpen());
    const auto frame = drawOffscreenGameFrame(game, true);
    ASSERT_EQ(frame.size(), Sizei(640, 480));
    writeOffscreenCapture(path, frame);
    game.pressGuiButton("Horseshoe_Cancel");
    game.tick();
    EXPECT_EQ(pParty->pPickedItem.itemId, kHorseshoe);
}


GAME_TEST(MM8ItemUseCatalogue, EveryNonconsumableAndEmptyBottleRefusesActualPortraitUseWithoutChangingAnyOwner) {
    namespace se = mm8_systems_equipment;
    ASSERT_NO_FATAL_FAILURE(se::initialize(game));
    const auto context = mm8::liveInventoryContext();
    int definitions = 0;
    int excluded = 0;
    int rows = 0;
    for (int native = 1; native <= 802; ++native) {
        const ItemId id = static_cast<ItemId>(native);
        Item item;
        mm8::setItemIdIntoNull(&item, id, 0x80000005u);
        const auto &definition = pItemTable->items[id];
        if (native >= 800 || definition.iconName.empty() || definition.iconName == "0" || definition.iconName == "null" || definition.name == "0") {
            ++excluded; // Raw positive placeholders are not playable item-use fixtures. Live ring overlays retain their own definitions.
            continue;
        }
        const bool itemTargetPotion = native == 233 || native == 236 || (native >= 246 && native <= 250) || native == 263;
        if (item.isReagent() || item.isBook() || item.isSpellScroll() || item.isMessageScroll() ||
            (item.isPotion() && id != ITEM_POTION_BOTTLE && !itemTargetPotion) || native == 634 || native == 653 ||
            native == 655 || native == 656 || native == 657)
            continue;
        ++definitions;
        item.mm8RawRecord->setRawByte(MM8ItemByte::OWNER, 13);
        item.mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 0xB7);
        for (int target : {0, 4}) {
            for (bool dead : {false, true}) {
                SCOPED_TRACE(fmt::format("native{} target{} dead{}", native, target, dead));
                game.goToInventory(0);
                auto &recipient = pParty->pCharacters[target];
                recipient.conditions.resetAll();
                recipient.health = dead ? 0 : recipient.GetMaxHealth();
                if (dead)
                    recipient.conditions.set(CONDITION_DEAD, pParty->GetPlayingTime());
                pParty->setHoldingItem(item); // Declared physical acquisition, actual portrait use below.
                const auto source = captureMM8WorldItem(pParty->pPickedItem, context);
                const auto bodies = se::bodies();
                const auto gold = pParty->GetGold();
                const auto food = pParty->GetFood();
                useOnPortrait(game, target);
                EXPECT_EQ(captureMM8WorldItem(pParty->pPickedItem, context), source);
                EXPECT_EQ(se::bodies(), bodies);
                EXPECT_EQ(pParty->GetGold(), gold);
                EXPECT_EQ(pParty->GetFood(), food);
                pParty->takeHoldingItem();
                recipient.conditions.resetAll();
                recipient.health = recipient.GetMaxHealth();
                ++rows;
            }
        }
    }
    EXPECT_EQ(definitions, 303);
    EXPECT_EQ(excluded, 182);
    EXPECT_EQ(rows, definitions * 4);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("native_refused_use_definitions", definitions);
    testing::Test::RecordProperty("excluded_nonvisual_or_unused_definitions", excluded);
    testing::Test::RecordProperty("actual_portrait_refusal_rows", rows);
}

GAME_TEST(MM8ItemUseCatalogue, EveryNativeReagentUsesItsOriginalEdibleOrRefusalActionOnEveryOccupiedRecipient) {
    namespace se = mm8_systems_equipment;
    ASSERT_NO_FATAL_FAILURE(se::initialize(game));
    const auto context = mm8::liveInventoryContext();
    int definitions = 0;
    int rows = 0;
    for (int native = 1; native <= 802; ++native) {
        const ItemId id = static_cast<ItemId>(native);
        Item item;
        mm8::setItemIdIntoNull(&item, id, 0x80000005u);
        if (!item.isReagent())
            continue;
        ++definitions;
        item.mm8RawRecord->setRawByte(MM8ItemByte::OWNER, 13);
        item.mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 0xC7);
        for (int target = 0; target < 5; ++target) {
            SCOPED_TRACE(fmt::format("native{} target{}", native, target));
            game.goToInventory(0);
            auto &recipient = pParty->pCharacters[target];
            recipient.conditions.resetAll();
            recipient.health = 10;
            recipient.mana = 1;
            ASSERT_GT(recipient.GetMaxHealth(), 12);
            ASSERT_GT(recipient.GetMaxMana(), 3);
            pParty->setHoldingItem(item);
            const auto source = captureMM8WorldItem(pParty->pPickedItem, context);
            const int food = pParty->GetFood();
            const int gold = pParty->GetGold();
            useOnPortrait(game, target);
            const bool edible = native == 200 || native == 205 || native == 210;
            EXPECT_EQ(pParty->pPickedItem.itemId, edible ? ITEM_NULL : id);
            if (!edible)
                EXPECT_EQ(captureMM8WorldItem(pParty->pPickedItem, context), source);
            EXPECT_EQ(recipient.health, native == 200 ? 12 : 10);
            EXPECT_EQ(recipient.mana, native == 205 ? 3 : 1);
            EXPECT_EQ(recipient.conditions.has(CONDITION_POISON_WEAK), native == 210);
            EXPECT_EQ(pParty->GetFood(), food);
            EXPECT_EQ(pParty->GetGold(), gold);
            pParty->takeHoldingItem();
            ++rows;
        }
    }
    EXPECT_EQ(definitions, 20);
    EXPECT_EQ(rows, 100);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_reagent_recipient_rows", rows);
}

GAME_TEST(MM8ItemUseCatalogue, EveryNativeMessageScrollReadsWithoutConsumptionAndUnavailableRecipientsRefuseTheSameRecord) {
    namespace se = mm8_systems_equipment;
    ASSERT_NO_FATAL_FAILURE(se::initialize(game));
    const auto context = mm8::liveInventoryContext();
    int definitions = 0;
    int rows = 0;
    for (int native = 1; native <= 802; ++native) {
        const ItemId id = static_cast<ItemId>(native);
        Item item;
        mm8::setItemIdIntoNull(&item, id, 0x80000005u);
        if (!item.isMessageScroll())
            continue;
        ++definitions;
        item.mm8RawRecord->setRawByte(MM8ItemByte::OWNER, 13);
        item.mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 0xD7);
        for (bool dead : {false, true}) {
            SCOPED_TRACE(fmt::format("native{} dead{}", native, dead));
            game.goToInventory(0);
            auto &recipient = pParty->pCharacters[4];
            recipient.conditions.resetAll();
            recipient.health = dead ? 0 : recipient.GetMaxHealth();
            if (dead)
                recipient.conditions.set(CONDITION_DEAD, pParty->GetPlayingTime());
            pParty->setHoldingItem(item);
            const auto source = captureMM8WorldItem(pParty->pPickedItem, context);
            game.pressButton(BUTTON_RIGHT, mm8HudPortraitPosition(4) + Pointi(31, 40));
            game.tick();
            EXPECT_EQ(static_cast<bool>(pGUIWindow_ScrollWindow), !dead);
            if (pGUIWindow_ScrollWindow)
                EXPECT_EQ(pGUIWindow_ScrollWindow->scroll_type, id);
            EXPECT_EQ(captureMM8WorldItem(pParty->pPickedItem, context), source);
            game.releaseButton(BUTTON_RIGHT);
            game.tick();
            if (pGUIWindow_ScrollWindow) {
                game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
                game.tick();
            }
            ASSERT_EQ(pGUIWindow_ScrollWindow, nullptr);
            pParty->takeHoldingItem();
            recipient.conditions.resetAll();
            recipient.health = recipient.GetMaxHealth();
            ++rows;
        }
    }
    EXPECT_EQ(definitions, 51);
    EXPECT_EQ(rows, 102);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_message_scroll_read_refusal_rows", rows);
}


GAME_TEST(MM8ItemUseCatalogue, AllSixInstantPotionSourcesReachBothPortraitOwnersAndResourceCapsOrNativeAgeRecovery) {
    namespace se = mm8_systems_equipment;
    ASSERT_NO_FATAL_FAILURE(se::initialize(game));
    int rows = 0;
    for (int native : {221, 222, 223, 253, 254, 271}) {
        for (int target : {0, 4}) {
            for (bool nearCap : {false, true}) {
                SCOPED_TRACE(fmt::format("native{} target{} nearCap{}", native, target, nearCap));
                game.goToInventory(0);
                for (auto &body : pParty->pCharacters)
                    body.conditions.resetAll();
                auto &recipient = pParty->pCharacters[target];
                recipient.sAgeModifier = 17; // Explicit rejuvenation prerequisite, still below the first age-stat threshold.
                ASSERT_GT(recipient.GetMaxHealth(), 30);
                ASSERT_GT(recipient.GetMaxMana(), 21);
                recipient.health = nearCap ? recipient.GetMaxHealth() - 1 : 10;
                recipient.mana = nearCap ? recipient.GetMaxMana() - 1 : 1;
                const int health = recipient.health;
                const int mana = recipient.mana;
                const int maximumHealth = recipient.GetMaxHealth();
                const int maximumMana = recipient.GetMaxMana();
                const int food = pParty->GetFood();
                const int gold = pParty->GetGold();
                Item potion;
                mm8::setItemIdIntoNull(&potion, static_cast<ItemId>(native), 0x80000005u);
                potion.potionPower = 4; // Physical potency fixture, native drinking code owns the resulting effect.
                potion.mm8RawRecord->setRawByte(MM8ItemByte::OWNER, 13);
                potion.mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 0xF7);
                pParty->setHoldingItem(potion);
                useOnPortrait(game, target);
                EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
                const int healing = native == 222 ? 14 : native == 253 ? 20 : 0;
                const int restoration = native == 223 ? 14 : native == 254 ? 20 : 0;
                EXPECT_EQ(recipient.health, std::min(maximumHealth, health + healing));
                EXPECT_EQ(recipient.mana, std::min(maximumMana, mana + restoration));
                EXPECT_EQ(recipient.sAgeModifier, native == 271 ? 0 : 17);
                EXPECT_EQ(recipient.conditions.has(CONDITION_POISON_WEAK), native == 221);
                EXPECT_EQ(pParty->GetFood(), food);
                EXPECT_EQ(pParty->GetGold(), gold);
                ++rows;
            }
        }
    }
    EXPECT_EQ(rows, 24);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("instant_potion_owner_resource_endpoint_rows", rows);
}
