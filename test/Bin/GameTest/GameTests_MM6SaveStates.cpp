#include <unistd.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Localization.h"
#include "Engine/MM6/MM6FirstMapManualSave.h"
#include "Engine/MM6/MM6SessionSave.h"
#include "Engine/MM6/MM6PlayerSpell.h"
#include "Engine/MM6/MM6PostWorldAdmissionForTest.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Monsters.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/Spells/SpellEnumFunctions.h"
#include "Engine/Timer.h"
#include "Engine/TurnEngine/TurnEngine.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/UIRest.h"

#include "Utility/ScopeGuard.h"
#include "Utility/Math/TrigLut.h"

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

static std::filesystem::path createTempProfile() {
    // An owner-only mm6-restart- folder in the system temp folder, the only kind of profile a test saves into.
    const std::filesystem::path tempRoot = std::filesystem::canonical(std::filesystem::temp_directory_path());
    std::string created = (tempRoot / "mm6-restart-states-XXXXXX").string();
    if (!mkdtemp(created.data()))
        throw std::runtime_error("Can't create a temporary MM6 profile");
    return std::filesystem::canonical(created);
}

static void saveFromMenu(EngineController &game) {
    // Saves into the new slot from the Escape menu.
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_SaveGame");
    game.tick(2);
    game.doubleClickGuiButton("SaveMenu_Slot0"); // The new save slot.
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_C);
    game.tick();
    game.pressGuiButton("SaveMenu_Save");
    game.tick(3); // The button animates for a frame, then posts the save for the next one.
}

static void loadFromEscapeMenu(EngineController &game, int slot) {
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_LoadGame");
    game.tick(3);
    game.pressGuiButton(fmt::format("LoadMenu_Slot{}", slot));
    game.tick(2);
    game.pressGuiButton("LoadMenu_Load");
    game.skipLoadingScreen();
    game.tick();
}

static std::string heldRecord() {
    // The item in hand with its native record, empty with free hands.
    const Item &item = pParty->pPickedItem;
    if (item.itemId == ITEM_NULL)
        return {};
    return fmt::format("{}:{:02x}", std::to_underlying(item.itemId), fmt::join(*item.mm6RawRecord, ""));
}

static int carriedItems() {
    int count = 0;
    for (const Character &character : pParty->pCharacters)
        count += character.inventory.size();
    return count;
}

GAME_TEST(MM6SaveStates, InFlightBoltResumesWithoutAnotherManaCharge) {
    // A bolt saved in flight resumes ordinary damage once, without another mana charge.
    const std::filesystem::path profile = createTempProfile();
    MM_AT_SCOPE_EXIT(mm6::disarmFirstMapManualSave(); mm6::testing::setNativeProfileRootForTest({}); std::filesystem::remove_all(profile));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });
    startNewGameThroughInput(game);
    constexpr int caster = 2;
    constexpr SpellId spell = mm6::SPELL_COLD_BEAM;
    pParty->pCharacters[caster].pActiveSkills[SKILL_WATER] = CombinedSkillValue(10, MASTERY_NOVICE);
    pParty->pCharacters[caster].bHaveSpell[spell] = true;
    pParty->pCharacters[caster].mana = 100;
    MonsterId monster = MONSTER_FIRST;
    for (MonsterId id : pMonsterStats->infos.indices()) {
        if (pMonsterStats->infos[id].hp >= 100 && pMonsterStats->infos[id].ac <= 20) {
            monster = id;
            break;
        }
    }
    const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    const int target = game.spawnMonster(pParty->pos + ahead * 1000, monster, SPAWN_NO_RESISTANCES | SPAWN_LEVEL_1)->id;
    const int initialHp = pActors[target].hp;
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_3);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_C);
    game.tick();
    game.pressGuiButton(fmt::format("SpellBook_School{}", std::to_underlying(magicSchoolForSpell(spell))));
    game.tick();
    for (int click = 0; click < 2; ++click) {
        game.pressGuiButton(fmt::format("SpellBook_Spell{}", spellIndexInMagicSchool(spell)));
        game.tick();
    }
    game.tick();
    const auto bolt = std::ranges::find_if(pSpriteObjects, [](const SpriteObject &sprite) {
        return sprite.uObjectDescID != 0 && sprite.uSpellID == spell;
    });
    ASSERT_NE(bolt, pSpriteObjects.end());
    const std::size_t slot = bolt - pSpriteObjects.begin();
    const int spentMana = pParty->pCharacters[caster].mana;
    ASSERT_LT(spentMana, 100);
    ASSERT_EQ(pActors[target].hp, initialHp);
    saveFromMenu(game);

    std::ifstream input(profile / "saves/save000.ec6", std::ios::binary);
    const std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
    ASSERT_EQ(mm6::decodeSaveContainer(bytes).version, 7);
    const auto saved = std::unique_ptr<mm6::SessionSaveFields>(new mm6::SessionSaveFields(mm6::decodeSessionSave(bytes, GameTitle::MM6)));
    const auto active = std::ranges::find(saved->maps, saved->raw.metadata.header.mapFileName, &mm6::ParkedMapRuntime::mapName);
    ASSERT_NE(active, saved->maps.end());
    ASSERT_LT(slot, active->sprites.size());
    const SpriteObject expected = active->sprites[slot];
    const Actor expectedTarget = active->actors[target];
    ASSERT_EQ(expected.uSpellID, spell);
    ASSERT_NE(expected.uObjectDescID, 0);
    for (int frame = 0; frame < 100 && pActors[target].hp == initialHp; ++frame)
        game.tick();
    const int damage = initialHp - pActors[target].hp;
    ASSERT_GE(damage, 2);
    ASSERT_LE(damage, 6);

    game.goToMainMenu();
    startNewGameThroughInput(game);
    std::optional<SpriteObject> admittedBolt;
    std::optional<Actor> admittedTarget;
    std::unique_ptr<mm6::testing::ScopedPostWorldAdmissionForTest> admission;
    MM_AT_SCOPE_EXIT(game.runGameRoutine([&] { admission.reset(); }));
    game.runGameRoutine([&] {
        admission = std::make_unique<mm6::testing::ScopedPostWorldAdmissionForTest>(GameTitle::MM6, [&] {
            admittedBolt = pSpriteObjects.at(slot);
            admittedTarget = pActors.at(target);
        });
    });
    loadFromEscapeMenu(game, 1);
    game.runGameRoutine([&] { admission.reset(); });
    ASSERT_TRUE(admittedBolt);
    ASSERT_TRUE(admittedTarget);
    EXPECT_EQ(admittedBolt->uObjectDescID, expected.uObjectDescID);
    EXPECT_EQ(admittedBolt->uAttributes, expected.uAttributes);
    EXPECT_EQ(admittedBolt->timeSinceCreated, expected.timeSinceCreated);
    EXPECT_EQ(admittedBolt->vPosition, expected.vPosition);
    EXPECT_EQ(admittedTarget->pos, expectedTarget.pos);
    EXPECT_EQ(admittedTarget->attributes, expectedTarget.attributes);
    EXPECT_EQ(admittedTarget->aiState, expectedTarget.aiState);
    EXPECT_EQ(admittedTarget->moveSpeed, expectedTarget.moveSpeed);
    EXPECT_EQ(admittedTarget->monsterInfo.level, expectedTarget.monsterInfo.level);
    EXPECT_EQ(admittedTarget->monsterInfo.hostilityType, expectedTarget.monsterInfo.hostilityType);
    EXPECT_EQ(admittedTarget->radius, expectedTarget.radius);
    EXPECT_EQ(admittedTarget->height, expectedTarget.height);
    ASSERT_TRUE(admittedTarget->monsterInfo.mm6Resistances);
    ASSERT_TRUE(expectedTarget.monsterInfo.mm6Resistances);
    EXPECT_EQ(admittedTarget->monsterInfo.mm6Resistances->cold, expectedTarget.monsterInfo.mm6Resistances->cold);
    ASSERT_LT(slot, pSpriteObjects.size());
    EXPECT_EQ(pSpriteObjects[slot].uObjectDescID, expected.uObjectDescID);
    EXPECT_EQ(pSpriteObjects[slot].uSpellID, expected.uSpellID);
    EXPECT_EQ(pSpriteObjects[slot].spell_caster_pid, expected.spell_caster_pid);
    EXPECT_EQ(pSpriteObjects[slot].spell_target_pid, expected.spell_target_pid);
    EXPECT_EQ(pSpriteObjects[slot].spell_level, expected.spell_level);
    EXPECT_EQ(pSpriteObjects[slot].spell_skill, expected.spell_skill);
    EXPECT_EQ(pSpriteObjects[slot].vVelocity, expected.vVelocity);
    EXPECT_GE(pSpriteObjects[slot].timeSinceCreated, expected.timeSinceCreated);
    EXPECT_EQ(pParty->pCharacters[caster].mana, spentMana);
    ASSERT_EQ(pActors[target].hp, initialHp);
    for (int frame = 0; frame < 100 && pActors[target].hp == initialHp; ++frame)
        game.tick();
    const int resumedDamage = initialHp - pActors[target].hp;
    EXPECT_GE(resumedDamage, 2);
    EXPECT_LE(resumedDamage, 6);
    game.tick(20);
    EXPECT_EQ(initialHp - pActors[target].hp, resumedDamage);
    EXPECT_EQ(pParty->pCharacters[caster].mana, spentMana);
}

GAME_TEST(MM6SaveStates, SavesAndLoadsInTurnBasedMode) {
    // The game couldn't be saved in turn-based mode, from the menu, with the quick save key or by an autosave. A load
    // from turn-based mode comes back in real time, as every load does.
    const std::filesystem::path profile = createTempProfile();
    MM_AT_SCOPE_EXIT(std::filesystem::remove_all(profile));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });

    startNewGameThroughInput(game);
    auto turnBasedTape = tapes.custom([] { return pParty->bTurnBasedModeOn; });
    auto timerTape = tapes.custom([] { return gameTimer->isTurnBased(); });
    auto queueTape = tapes.custom([] { return !pTurnEngine->pQueue.empty(); });
    auto statusTape = tapes.statusBar();
    auto slotTape = tapes.custom([&] { return std::filesystem::exists(profile / "saves/save000.ec6"); });
    auto screenTape = tapes.screen();
    test.startTaping();

    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    saveFromMenu(game);
    loadFromEscapeMenu(game, 1);

    EXPECT_EQ(turnBasedTape, tape(false, true, false));
    EXPECT_EQ(timerTape, tape(false, true, false));
    EXPECT_EQ(queueTape, tape(false, true, false));
    EXPECT_CONTAINS(statusTape, localization->str(LSTR_GAME_SAVED));
    EXPECT_EQ(slotTape, tape(false, true));
    EXPECT_EQ(screenTape.back(), SCREEN_GAME);
    game.runGameRoutine([&] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    });
}

GAME_TEST(MM6SaveStates, SavesWithAnItemInHand) {
    // The game couldn't be saved while the party held an item on the cursor. The save keeps it, and a load puts it
    // back in hand.
    const std::filesystem::path profile = createTempProfile();
    MM_AT_SCOPE_EXIT(std::filesystem::remove_all(profile));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });

    startNewGameThroughInput(game);
    auto heldTape = tapes.custom(heldRecord);
    auto carriedTape = tapes.custom(carriedItems);
    auto statusTape = tapes.statusBar();
    auto slotTape = tapes.custom([&] { return std::filesystem::exists(profile / "saves/save000.ec6"); });
    test.startTaping();

    game.goToInventory(0);
    InventoryEntry first;
    for (InventoryEntry entry : pParty->pCharacters[0].inventory.entries())
        if (entry.zone() == INVENTORY_ZONE_GRID && !first)
            first = entry;
    ASSERT_TRUE(first);
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(14, 17) + first.geometry().topLeft() * 32 + Pointi(16, 16)); // The item comes in hand.
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    saveFromMenu(game);
    game.goToMainMenu();
    startNewGameThroughInput(game);
    loadFromEscapeMenu(game, 1);

    ASSERT_EQ(heldTape.size(), 4); // Free hands, the item, a new game, the load.
    EXPECT_EQ(heldTape, tape(std::string(), heldTape[1], std::string(), heldTape[1]));
    EXPECT_NE(heldTape[1], std::string());
    ASSERT_EQ(carriedTape.size(), 5); // With the item in a backpack, in hand, the main menu, a new game, the load.
    EXPECT_EQ(carriedTape, tape(carriedTape[0], carriedTape[0] - 1, 0, carriedTape[0], carriedTape[0] - 1));
    EXPECT_CONTAINS(statusTape, localization->str(LSTR_GAME_SAVED));
    EXPECT_EQ(slotTape, tape(false, true));
    game.runGameRoutine([&] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    });
}

GAME_TEST(MM6SaveStates, QuickLoadEndsARest) {
    // A quick load while the party waited in the rest screen was refused. It loads, and the wait is over.
    const std::filesystem::path profile = createTempProfile();
    MM_AT_SCOPE_EXIT(std::filesystem::remove_all(profile));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });

    startNewGameThroughInput(game);
    auto restTape = tapes.custom([] { return currentRestType; });
    auto screenTape = tapes.screen();
    auto dayTape = tapes.custom([] { return pParty->GetPlayingTime().toCivilTime().day; });
    test.startTaping();

    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    game.pressGuiButton("Rest_WaitTillDawn");
    game.tick(30); // The party waits into the next day.
    game.pressAndReleaseKey(PlatformKey::KEY_F9);
    game.tick();
    game.skipLoadingScreen();
    game.tick();

    EXPECT_EQ(restTape, tape(REST_NONE, REST_WAIT, REST_NONE));
    EXPECT_EQ(screenTape, tape(SCREEN_GAME, SCREEN_REST, SCREEN_GAME));
    EXPECT_EQ(dayTape, tape(1, 2, 1));
    game.runGameRoutine([&] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    });
}
