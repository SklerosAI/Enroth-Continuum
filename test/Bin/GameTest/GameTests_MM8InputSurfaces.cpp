#include <algorithm>
#include <array>
#include <cstdlib>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Application/GameConfig.h"

#include "Testing/Game/GameTest.h"
#include "MM6SideQuests.h"
#include "MM8ClassPackTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8ProfileTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Engine/AssetsManager.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Spells/MM8RacialSpells.h"
#include "Engine/Spells/SpellEnums.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Tables/ItemTable.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/Houses/Shops.h"
#include "GUI/UI/ItemGrid.h"
#include "GUI/UI/UICharacter.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UISpellbook.h"
#include "GUI/UI/UIStatusBar.h"

#include "Io/KeyboardActionMapping.h"

#include "Utility/ScopeGuard.h"

static void createHeroOfClass(EngineController &game, Class clazz) {
    // Creates the MM8 hero of the given class through the creation screen, and enters the first map.
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (int face = 0; face < 28 && pParty->pCharacters[0].classType != clazz; face++) {
        game.pressGuiButton("PartyCreation_FaceNext");
        game.tick();
    }
    ASSERT_EQ(pParty->pCharacters[0].classType, clazz);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_H, PlatformKey::KEY_E, PlatformKey::KEY_R, PlatformKey::KEY_O}) {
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

static void enterWeaponShop(EngineController &game) {
    // Walks into a weapon shop on the starting island and talks to its proprietor.
    pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(1));
    if (currentHouseNpc == -1) {
        const auto owner = std::ranges::find(houseNpcs, HOUSE_PROPRIETOR, &HouseNpcDesc::type);
        ASSERT_NE(owner, houseNpcs.end());
        game.pressGuiButton(fmt::format("House_Npc{}", owner - houseNpcs.begin()));
        game.tick();
    }
    ASSERT_EQ(houseNpcs[currentHouseNpc].type, HOUSE_PROPRIETOR);
}

static void openInventory(EngineController &game) {
    // Opens the active member's inventory with its key.
    game.pressAndReleaseKey(keyboardActionMapping->keyFor(INPUT_ACTION_OPEN_INVENTORY));
    game.tick(2); // The key queues the inventory for the next frame.
    ASSERT_EQ(current_screen_type, SCREEN_CHARACTERS);
    ASSERT_EQ(current_character_screen_window, WINDOW_CHARACTER_INVENTORY);
}

static Pointi backpackPixel(InventoryEntry entry) {
    return mapFromInventoryGrid(entry.geometry().topLeft(), characterInventoryGridOrigin(GameTitle::MM8)) + Pointi(16, 16);
}

static Pointi backpackCellPixel(Pointi cell) {
    return mapFromInventoryGrid(cell, characterInventoryGridOrigin(GameTitle::MM8)) + Pointi(16, 16);
}

static Pointi dollPixel(int inventoryIndex) {
    for (int y = 24; y < 345; ++y)
        for (int x = 476; x < 640; ++x)
            if (equipmentHitMap.query({x, y}, -1) == inventoryIndex)
                return {x, y};
    throw Exception("Equipped item {} has no paperdoll pixels", inventoryIndex);
}

static ItemId describedWeaponFor(const Character &character) {
    // First ordinary one-handed weapon that the character has the skill for and that has a description to show.
    for (ItemId id : pItemTable->items.indices()) {
        const auto &data = pItemTable->items[id];
        if (data.type == ITEM_TYPE_SINGLE_HANDED && data.rarity == RARITY_COMMON && !data.description.empty() &&
            character.HasSkill(data.skill))
            return id;
    }
    return ITEM_NULL;
}

static constexpr Pointi kDollBody = {540, 180}; // Left of the doll's middle, where a held weapon goes to the main hand.
static constexpr Pointi kBackpackMiddle = {6, 4};

static bool anyLineHas(const std::vector<std::string> &lines, std::initializer_list<std::string_view> parts) {
    return std::ranges::any_of(lines, [&](const std::string &line) {
        return std::ranges::all_of(parts, [&](std::string_view part) { return line.contains(part); });
    });
}

static void checkTimedStatusDuringRightClick(EngineController &game, TestController &test, CommonTapeRecorder &tapes) {
    auto &option = engine->config->gameplay.FixRightClickHints;
    const bool previous = option.value();
    MM_AT_SCOPE_EXIT(option.setValue(previous));
    option.setValue(true);
    auto status = tapes.statusBar();
    auto held = tapes.custom([] { return isHoldingMouseRightButton(); });
    const std::string rest = localization->str(LSTR_REST);
    const std::string event = "Timed status fixture";
    game.hoverGuiButton("Game_Rest");
    test.startTaping();
    game.tick();
    ASSERT_EQ(status.back(), rest);
    engine->_statusBar->setEvent(event);
    game.tick();
    game.pressButton(BUTTON_RIGHT);
    game.tick();
    game.releaseButton(BUTTON_RIGHT);
    game.tick();
    EXPECT_EQ(status, tape(rest, event));
    EXPECT_EQ(held, tape(false, true, false));
}

static void checkInventoryTintDuringRightClick(EngineController &game, TestController &test, CommonTapeRecorder &tapes) {
    auto &persistent = engine->config->gameplay.ShowUndentifiedItem;
    auto &heldTint = engine->config->gameplay.FixRightClickInventoryTint;
    const bool oldPersistent = persistent.value();
    const bool oldHeldTint = heldTint.value();
    MM_AT_SCOPE_EXIT(persistent.setValue(oldPersistent); heldTint.setValue(oldHeldTint));
    persistent.setValue(false);
    heldTint.setValue(true);

    Character &member = pParty->pCharacters[0];
    member.inventory.clear();
    const InventoryEntry item = member.inventory.add({0, 0}, Item(ITEM_CRUDE_LONGSWORD));
    ASSERT_TRUE(item);
    ASSERT_FALSE(item->IsIdentified());
    const std::string icon = assets->getIcon(item->GetIconName())->name();
    const Pointi empty = mapFromInventoryGrid(kBackpackMiddle, characterInventoryGridOrigin(engine->gameTitle())) + Pointi(16, 16);
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
    game.tick();
    ASSERT_NO_FATAL_FAILURE(openInventory(game));

    auto draws = tapes.hudQuads();
    auto held = tapes.custom([] { return isHoldingMouseRightButton(); });
    game.moveMouse(empty);
    test.startTaping();
    game.tick();
    game.pressButton(BUTTON_RIGHT, empty);
    game.tick();
    game.releaseButton(BUTTON_RIGHT, empty);
    game.tick();

    const auto colors = draws.flatten().filter([&](const DrawnQuad &quad) { return quad.texture == icon; })
        .map([](const DrawnQuad &quad) { return quad.tint; }).unique();
    EXPECT_EQ(colors, tape(colorTable.White));
    EXPECT_EQ(held, tape(false, true, false));
}

static void checkHouseStaysOpenOnRightClick(EngineController &game, TestController &test, CommonTapeRecorder &tapes, Vec3f door) {
    auto &fix = engine->config->gameplay.FixRightClickDialogExit;
    auto &option = engine->config->gameplay.ExitDialogsWithRightButton;
    const bool oldFix = fix.value();
    const bool oldOption = option.value();
    MM_AT_SCOPE_EXIT(fix.setValue(oldFix); option.setValue(oldOption));
    fix.setValue(true);
    option.setValue(true);
    game.teleportTo(engine->_currentLoadedMapId, door, 0);
    auto screen = tapes.screen();
    auto held = tapes.custom([] { return isHoldingMouseRightButton(); });
    test.startTaping();
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    ASSERT_EQ(screen.back(), SCREEN_HOUSE);
    game.pressButton(BUTTON_RIGHT, {100, 100});
    game.tick();
    EXPECT_EQ(screen.back(), SCREEN_HOUSE);
    game.releaseButton(BUTTON_RIGHT, {100, 100});
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    EXPECT_EQ(screen, tape(SCREEN_GAME, SCREEN_HOUSE, SCREEN_GAME));
    EXPECT_EQ(held, tape(false, true, false));
}

GAME_TEST(MM6B80, TimedStatusKeepsPriorityDuringRightClick) {
    // A held right click should leave the unexpired status message visible.
    startMM6SideQuestGame(game);
    checkTimedStatusDuringRightClick(game, test, tapes);
}

GAME_TEST(MM7B80, TimedStatusKeepsPriorityDuringRightClick) {
    // A held right click should leave the unexpired status message visible.
    game.startNewGame();
    checkTimedStatusDuringRightClick(game, test, tapes);
}

GAME_TEST(MM6B80, RightClickKeepsTheBackpackItemUntinted) {
    // A held right click should leave the backpack icon white.
    startMM6SideQuestGame(game);
    checkInventoryTintDuringRightClick(game, test, tapes);
}

GAME_TEST(MM7B80, RightClickKeepsTheBackpackItemUntinted) {
    // A held right click should leave the backpack icon white.
    game.startNewGame();
    checkInventoryTintDuringRightClick(game, test, tapes);
}

GAME_TEST(MM6B80, RightClickKeepsTheWeaponShopOpen) {
    // The shop should stay open until Escape.
    startMM6SideQuestGame(game);
    checkHouseStaysOpenOnRightClick(game, test, tapes, {-8422, -7392, 300});
}

GAME_TEST(MM7B80, RightClickKeepsTheWeaponShopOpen) {
    // The shop should stay open until Escape.
    engine->config->debug.NoMargaret.setValue(true); // Her tour would stop the party at the door.
    game.startNewGame();
    checkHouseStaysOpenOnRightClick(game, test, tapes, {13510, 4480, 128});
}

GAME_TEST(MM8InputSurfaces, TopBarAndMapButtonsNameThemselvesUnderTheMouse) {
    // The top bar and map zoom buttons put their names into the status bar while the mouse is over them.
    createClassProfileHero(game);
    auto status = tapes.statusBar();
    engine->_statusBar->clearEvent();
    test.startTaping();
    for (std::string_view id : {"Game_MapBook", "Game_Rest", "Game_QuickReference", "Game_Options", "Game_ZoomIn", "Game_ZoomOut"}) {
        game.hoverGuiButton(id);
        game.tick();
    }
    EXPECT_EQ(status, tape(localization->str(LSTR_MAPS), localization->str(LSTR_REST), localization->str(LSTR_QUICK_REFERENCE),
                           localization->str(LSTR_GAME_OPTIONS), localization->str(LSTR_ZOOM_IN), localization->str(LSTR_ZOOM_OUT)));
}

GAME_TEST(MM8InputSurfaces, HeldRightClickShowsLiveHintsAndRestoresAnUnexpiredMessage) {
    // A timed status message covered the current hover hint even while the right mouse button was held.
    test.prepareForNextTest(16, RANDOM_ENGINE_MERSENNE_TWISTER);
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    auto &option = engine->config->gameplay.FixRightClickHints;
    const bool previous = option.value();
    MM_AT_SCOPE_EXIT(option.setValue(previous));
    const std::string event = "Timed status fixture";
    const std::string maps = localization->str(LSTR_MAPS);
    const std::string rest = localization->str(LSTR_REST);
    auto status = tapes.statusBar();
    auto held = tapes.custom([] { return isHoldingMouseRightButton(); });

    test.startTaping();
    for (bool fixed : {false, true}) {
        option.setValue(fixed);
        game.hoverGuiButton("Game_MapBook");
        engine->_statusBar->setEvent(event);
        game.tick();
        EXPECT_EQ(status.back(), event);
        game.pressButton(BUTTON_RIGHT);
        game.tick();
        EXPECT_TRUE(held.back());
        EXPECT_EQ(status.back(), fixed ? maps : event);
        game.hoverGuiButton("Game_Rest");
        game.tick();
        EXPECT_TRUE(held.back());
        EXPECT_EQ(status.back(), fixed ? rest : event);
        game.releaseButton(BUTTON_RIGHT);
        game.tick();
        EXPECT_FALSE(held.back());
        EXPECT_EQ(status.back(), event);
    }
    engine->_statusBar->setEventShort(event);
    game.tick();
    EXPECT_EQ(status.back(), event);
    game.pressButton(BUTTON_RIGHT);
    game.tick();
    EXPECT_EQ(status.back(), rest);
    game.tick(32); // A short status message expires after 500 ms.
    game.releaseButton(BUTTON_RIGHT);
    game.tick();
    EXPECT_EQ(status.back(), rest);
    EXPECT_EQ(held, tape(false, true, false, true, false, true, false));
}

GAME_TEST(MM8InputSurfaces, HeldRightClickTintsAnUnidentifiedBackpackItem) {
    // With persistent highlighting disabled, holding the right mouse button did not reveal unidentified items.
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    Character &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    const ItemId weapon = describedWeaponFor(hero);
    ASSERT_NE(weapon, ITEM_NULL);
    const InventoryEntry carried = mm8::addItemById(&hero.inventory, weapon, 0);
    ASSERT_TRUE(carried);
    ASSERT_FALSE(carried->IsIdentified());
    ASSERT_FALSE(carried.geometry().contains(kBackpackMiddle));
    const std::string icon = assets->getIcon(carried->GetIconName())->name();
    auto &persistent = engine->config->gameplay.ShowUndentifiedItem;
    auto &heldTint = engine->config->gameplay.FixRightClickInventoryTint;
    const bool oldPersistent = persistent.value();
    const bool oldHeldTint = heldTint.value();
    MM_AT_SCOPE_EXIT(persistent.setValue(oldPersistent); heldTint.setValue(oldHeldTint));
    persistent.setValue(false);
    ASSERT_NO_FATAL_FAILURE(openInventory(game));
    auto draws = tapes.hudQuads();
    auto identification = charTapes.custom(0, [weapon](const Character &member) { return member.inventory.find(weapon)->IsIdentified(); });
    const auto expectTint = [&](Color tint) {
        const auto frame = draws.back();
        const auto quad = std::ranges::find(frame, icon, &DrawnQuad::texture);
        ASSERT_NE(quad, frame.end());
        EXPECT_EQ(quad->tint, tint);
    };
    const Pointi empty = backpackCellPixel(kBackpackMiddle);
    test.startTaping();
    game.moveMouse(empty);
    game.tick();
    for (bool fixed : {false, true}) {
        heldTint.setValue(fixed);
        EXPECT_NO_FATAL_FAILURE(expectTint(colorTable.White));
        game.pressButton(BUTTON_RIGHT, empty);
        game.tick();
        EXPECT_NO_FATAL_FAILURE(expectTint(fixed ? colorTable.Green : colorTable.White));
        game.releaseButton(BUTTON_RIGHT, empty);
        game.tick();
        EXPECT_NO_FATAL_FAILURE(expectTint(colorTable.White));
    }
    EXPECT_EQ(identification, tape(false));
}

GAME_TEST(MM8InputSurfaces, OptionalRightClickExitUsesTheHouseEscapeAction) {
    // Right click kept the conversation open even when the player wanted it to act as Escape.
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    auto &option = engine->config->gameplay.ExitDialogsWithRightButton;
    auto &fix = engine->config->gameplay.FixRightClickDialogExit;
    const bool previous = option.value();
    const bool previousFix = fix.value();
    MM_AT_SCOPE_EXIT(option.setValue(previous); fix.setValue(previousFix));
    auto screen = tapes.screen();
    const Pointi interior(100, 100);
    for (const auto &[fixed, enabled] : {std::pair{true, false}, std::pair{false, true}, std::pair{true, true}}) {
        fix.setValue(fixed);
        option.setValue(enabled);
        ASSERT_NO_FATAL_FAILURE(enterWeaponShop(game));
        ASSERT_EQ(houseNpcs.size(), 1);
        test.startTaping();
        game.tick();
        ASSERT_EQ(screen.back(), SCREEN_HOUSE);
        game.pressAndReleaseButton(BUTTON_RIGHT, interior);
        game.tick();
        EXPECT_EQ(screen.back(), fixed && enabled ? SCREEN_GAME : SCREEN_HOUSE);
        if (!fixed || !enabled) {
            game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
            game.tick();
            EXPECT_EQ(screen.back(), SCREEN_GAME);
        }
        test.stopTaping();
    }
    EXPECT_EQ(screen, tape(SCREEN_HOUSE, SCREEN_GAME, SCREEN_HOUSE, SCREEN_GAME, SCREEN_HOUSE, SCREEN_GAME));
}

GAME_TEST(MM8InputSurfaces, PortraitHoverNamesTheMemberAndTheirCondition) {
    // A portrait under the mouse names its member and their condition, and follows the condition when it changes.
    createClassProfileHero(game);
    Character &hero = pParty->pCharacters[0];
    ASSERT_EQ(pParty->pCharacters.size(), 1);
    auto status = tapes.statusBar();
    auto condition = charTapes.custom(0, [](const Character &character) { return character.GetMajorConditionIdx(); });
    engine->_statusBar->clearEvent();
    game.moveMouse(mm8HudPortraitPosition(0) + Pointi(31, 40));
    test.startTaping();
    game.tick();
    hero.conditions.set(CONDITION_WEAK, pParty->GetPlayingTime());
    game.tick();
    game.moveMouse(mm8HudPortraitPosition(1) + Pointi(31, 40)); // The second slot is empty.
    game.tick();
    EXPECT_EQ(condition, tape(CONDITION_GOOD, CONDITION_WEAK));
    EXPECT_EQ(status, tape(fmt::format("{}: {}", NameAndTitle(hero), localization->characterConditionName(CONDITION_GOOD)),
                           fmt::format("{}: {}", NameAndTitle(hero), localization->characterConditionName(CONDITION_WEAK)),
                           std::string()));
}

GAME_TEST(MM8InputSurfaces, BackpackItemHoverNamesItAndRightClickDescribesIt) {
    // A backpack item under the mouse names itself in the status bar until the mouse leaves it, and holding the right
    // button over it shows its name and description.
    createClassProfileHero(game);
    Character &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    const ItemId weapon = describedWeaponFor(hero);
    ASSERT_NE(weapon, ITEM_NULL);
    const InventoryEntry carried = mm8::addItemById(&hero.inventory, weapon, std::to_underlying(ITEM_IDENTIFIED));
    ASSERT_TRUE(carried);
    ASSERT_FALSE(carried.geometry().contains(kBackpackMiddle));
    const Pointi point = backpackPixel(carried);
    const std::string name = carried->GetDisplayName();
    const std::string title = carried->GetIdentifiedName();
    ASSERT_NO_FATAL_FAILURE(openInventory(game));
    auto status = tapes.statusBar();
    auto text = tapes.allGUIWindowsText();
    auto items = charTapes.custom(0, [](const Character &character) { return static_cast<int>(std::ranges::distance(character.inventory.entries())); });
    engine->_statusBar->clearEvent();
    test.startTaping();
    game.moveMouse(point);
    game.tick();
    game.moveMouse(backpackCellPixel(kBackpackMiddle));
    game.tick();
    EXPECT_EQ(status, tape(name, std::string()));
    game.pressButton(BUTTON_RIGHT, point);
    game.tick();
    EXPECT_CONTAINS(text.back(), title);
    EXPECT_CONTAINS(text.back(), pItemTable->items[weapon].description);
    game.releaseButton(BUTTON_RIGHT, point);
    game.tick();
    EXPECT_MISSES(text.back(), pItemTable->items[weapon].description);
    EXPECT_EQ(items, tape(1));
}

GAME_TEST(MM8InputSurfaces, BackpackItemGoesOnTheDollAndBackByClicks) {
    // A click picks a backpack item up, a click on the doll equips it, a click on it on the doll picks it up again and
    // a click in the backpack puts it back.
    createClassProfileHero(game);
    Character &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    const ItemId weapon = describedWeaponFor(hero);
    ASSERT_NE(weapon, ITEM_NULL);
    const InventoryEntry carried = mm8::addItemById(&hero.inventory, weapon, std::to_underlying(ITEM_IDENTIFIED));
    ASSERT_TRUE(carried);
    const Pointi cell = backpackPixel(carried);
    ASSERT_NO_FATAL_FAILURE(openInventory(game));
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto mainHand = charTapes.custom(0, [](const Character &character) {
        const InventoryConstEntry entry = character.inventory.entry(ITEM_SLOT_MAIN_HAND);
        return entry ? entry->itemId : ITEM_NULL;
    });
    auto backpack = charTapes.custom(0, [weapon](const Character &character) {
        const InventoryConstEntry entry = character.inventory.find(weapon);
        return entry && entry.zone() == INVENTORY_ZONE_GRID;
    });
    test.startTaping();
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, cell);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, kDollBody);
    game.tick();
    const InventoryEntry equipped = hero.inventory.entry(ITEM_SLOT_MAIN_HAND);
    ASSERT_TRUE(equipped);
    game.pressAndReleaseButton(BUTTON_LEFT, dollPixel(equipped.index()));
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, backpackCellPixel(kBackpackMiddle));
    game.tick();
    EXPECT_EQ(held, tape(ITEM_NULL, weapon, ITEM_NULL, weapon, ITEM_NULL));
    EXPECT_EQ(mainHand, tape(ITEM_NULL, weapon, ITEM_NULL));
    EXPECT_EQ(backpack, tape(true, false, true));
}

GAME_TEST(MM8InputSurfaces, ReleasingADraggedItemOverTheDollKeepsItOnTheCursor) {
    // MM8 carries items on the cursor, so a drag that lets go over the doll leaves the item held, and the next click
    // equips it.
    createClassProfileHero(game);
    Character &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    const ItemId weapon = describedWeaponFor(hero);
    ASSERT_NE(weapon, ITEM_NULL);
    const InventoryEntry carried = mm8::addItemById(&hero.inventory, weapon, std::to_underlying(ITEM_IDENTIFIED));
    ASSERT_TRUE(carried);
    const Pointi cell = backpackPixel(carried);
    ASSERT_NO_FATAL_FAILURE(openInventory(game));
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto mainHand = charTapes.custom(0, [](const Character &character) {
        const InventoryConstEntry entry = character.inventory.entry(ITEM_SLOT_MAIN_HAND);
        return entry ? entry->itemId : ITEM_NULL;
    });
    test.startTaping();
    game.tick();
    game.pressButton(BUTTON_LEFT, cell);
    game.tick();
    game.moveMouse(kDollBody);
    game.releaseButton(BUTTON_LEFT, kDollBody);
    game.tick();
    EXPECT_EQ(held, tape(ITEM_NULL, weapon));
    EXPECT_EQ(mainHand, tape(ITEM_NULL));
    game.pressAndReleaseButton(BUTTON_LEFT, kDollBody);
    game.tick();
    EXPECT_EQ(held, tape(ITEM_NULL, weapon, ITEM_NULL));
    EXPECT_EQ(mainHand, tape(ITEM_NULL, weapon));
}

GAME_TEST(MM8InputSurfaces, SpellHoverNamesTheSpellAndADoubleClickCastsIt) {
    // A spell under the mouse offered to select it and then to cast it, where MM8 names the spell alone. A double click
    // casts it.
    createHeroOfClass(game, CLASS_MM8_VAMPIRE);
    Character &hero = pParty->pCharacters[0];
    hero.setSkillValue(SKILL_VAMPIRE_ABILITY, CombinedSkillValue(2, MASTERY_EXPERT)); // A mastery teacher's job.
    hero.setSpellKnown(SPELL_VAMPIRE_LEVITATE, true);
    hero.mana = 100;
    const std::optional<int> native = mm8::nativeSpellNumber(SPELL_VAMPIRE_LEVITATE);
    ASSERT_TRUE(native);
    const std::string spellButton = fmt::format("SpellBook_Spell{}", (*native - 1) % 11);
    game.pressGuiButton("Game_CastSpell");
    game.tick();
    game.pressGuiButton(fmt::format("SpellBook_School{}", (*native - 1) / 11));
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_SPELL_BOOK);
    auto status = tapes.statusBar();
    auto screen = tapes.screen();
    auto levitates = tapes.custom([] { return mm8::partyLevitates(); });
    auto mp = charTapes.mp(0);
    engine->_statusBar->clearEvent();
    test.startTaping();
    game.hoverGuiButton(spellButton);
    game.tick();
    game.doubleClickGuiButton(spellButton);
    const std::string &name = pSpellStats->pInfos[SPELL_VAMPIRE_LEVITATE].name;
    EXPECT_EQ(status, tape(name));
    game.tick(2); // The second click closes the book, and the spell goes out on the next frame.
    EXPECT_EQ(screen, tape(SCREEN_SPELL_BOOK, SCREEN_GAME));
    EXPECT_EQ(levitates, tape(false, true));
    EXPECT_EQ(mp, tape(100, 90));
}

GAME_TEST(MM8InputSurfaces, RightPressOnASpellOffersToSelectIt) {
    // A right press on a spell in the open spellbook offers to select it, while a plain hover names the spell alone.
    createHeroOfClass(game, CLASS_MM8_VAMPIRE);
    Character &hero = pParty->pCharacters[0];
    hero.setSkillValue(SKILL_VAMPIRE_ABILITY, CombinedSkillValue(2, MASTERY_EXPERT)); // A mastery teacher's job.
    hero.setSpellKnown(SPELL_VAMPIRE_LEVITATE, true);
    const std::optional<int> native = mm8::nativeSpellNumber(SPELL_VAMPIRE_LEVITATE);
    ASSERT_TRUE(native);
    game.pressGuiButton("Game_CastSpell");
    game.tick();
    game.pressGuiButton(fmt::format("SpellBook_School{}", (*native - 1) / 11));
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_SPELL_BOOK);
    auto status = tapes.statusBar();
    engine->_statusBar->clearEvent();
    test.startTaping();
    game.hoverGuiButton(fmt::format("SpellBook_Spell{}", (*native - 1) % 11));
    game.tick();
    game.pressButton(BUTTON_RIGHT);
    game.tick();
    test.stopTaping();
    game.releaseButton(BUTTON_RIGHT);
    game.tick();
    const std::string &name = pSpellStats->pInfos[SPELL_VAMPIRE_LEVITATE].name;
    EXPECT_EQ(status, tape(name, localization->format(LSTR_SELECT_S, name)));
}

GAME_TEST(MM8InputSurfaces, RightPressOfferLastsUntilTheMouseLeavesTheSpell) {
    // The offer to select a spell went back to the bare name when the right button came up, where MM8 keeps the line of
    // the last right press until the mouse leaves the spell.
    createHeroOfClass(game, CLASS_MM8_VAMPIRE);
    Character &hero = pParty->pCharacters[0];
    hero.setSkillValue(SKILL_VAMPIRE_ABILITY, CombinedSkillValue(2, MASTERY_EXPERT)); // A mastery teacher's job.
    hero.setSpellKnown(SPELL_VAMPIRE_LEVITATE, true);
    const std::optional<int> native = mm8::nativeSpellNumber(SPELL_VAMPIRE_LEVITATE);
    ASSERT_TRUE(native);
    game.pressGuiButton("Game_CastSpell");
    game.tick();
    game.pressGuiButton(fmt::format("SpellBook_School{}", (*native - 1) / 11));
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_SPELL_BOOK);
    const std::string spellButton = fmt::format("SpellBook_Spell{}", (*native - 1) % 11);
    auto status = tapes.statusBar();
    auto selected = tapes.custom([] { return spellbookSelectedSpell; });
    engine->_statusBar->clearEvent();
    test.startTaping();
    game.hoverGuiButton(spellButton);
    game.tick();
    game.pressButton(BUTTON_RIGHT);
    game.tick();
    game.releaseButton(BUTTON_RIGHT);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    game.pressButton(BUTTON_RIGHT);
    game.tick();
    game.releaseButton(BUTTON_RIGHT);
    game.tick();
    game.moveMouse(5, 5);
    game.tick();
    game.hoverGuiButton(spellButton);
    game.tick();
    const std::string &name = pSpellStats->pInfos[SPELL_VAMPIRE_LEVITATE].name;
    EXPECT_EQ(status, tape<std::string>(name, localization->format(LSTR_SELECT_S, name), localization->format(LSTR_CAST_S, name), "", name));
    EXPECT_EQ(selected, tape(SPELL_NONE, SPELL_VAMPIRE_LEVITATE));
    EXPECT_EQ(current_screen_type, SCREEN_SPELL_BOOK);
}

GAME_TEST(MM8InputSurfaces, ShopQuotesUnderTheMouseNameThePriceTheClickPays) {
    // A shelf item under the mouse gets a quote with its name and the price a click then takes, and a backpack item on
    // the sell screen gets a quote with the price a click then pays, which goes away with the mouse.
    createClassProfileHero(game);
    Character &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    pParty->SetGold(100000);
    enterWeaponShop(game);
    game.pressGuiButton("HouseDialogue_Option0");
    game.tick();
    const HouseId house = window_SpeakInHouse->houseId();
    const Item shelved = pParty->standartItemsInShops[house][0];
    ASSERT_NE(shelved.itemId, ITEM_NULL);
    const std::string name = shelved.GetDisplayName();
    const Pointi shelf = {60, weaponYPos[0] + 30 + shop_ui_items_in_store[0]->height() / 2};
    auto text = tapes.allGUIWindowsText();
    auto quads = tapes.hudQuads();
    auto gold = tapes.gold();
    auto bought = charTapes.custom(0, [id = shelved.itemId](const Character &character) {
        return static_cast<bool>(character.inventory.find(id));
    });
    test.startTaping();
    game.tick();
    const std::string shelfIcon = shop_ui_items_in_store[0]->name();
    EXPECT_CONTAINS(quads.back(), [&](const DrawnQuad &quad) { return quad.texture == shelfIcon && quad.position.y < shelf.y; });
    game.moveMouse(shelf);
    game.tick();
    const std::vector<std::string> quoted(text.back().begin(), text.back().end());
    game.pressAndReleaseButton(BUTTON_LEFT, shelf);
    game.tick();
    ASSERT_EQ(gold.size(), 2);
    const int price = gold.front() - gold.back();
    EXPECT_GT(price, 0);
    EXPECT_TRUE(anyLineHas(quoted, {name, std::to_string(price)}));

    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    game.pressGuiButton("HouseDialogue_Option2");
    game.tick();
    game.pressGuiButton("HouseDialogue_Option0");
    game.tick();
    const InventoryEntry owned = hero.inventory.find(shelved.itemId);
    ASSERT_TRUE(owned);
    ASSERT_FALSE(owned.geometry().contains(kBackpackMiddle));
    const Pointi pack = backpackPixel(owned);
    game.moveMouse(pack);
    game.tick();
    const std::vector<std::string> hovered(text.back().begin(), text.back().end());
    game.moveMouse(backpackCellPixel(kBackpackMiddle));
    game.tick();
    const std::vector<std::string> away(text.back().begin(), text.back().end());
    game.pressAndReleaseButton(BUTTON_LEFT, pack);
    game.tick();
    ASSERT_EQ(gold.size(), 3);
    const int sale = gold.back() - gold[1];
    EXPECT_GT(sale, 0);
    std::vector<std::string> quote;
    for (const std::string &line : hovered)
        if (!std::ranges::contains(away, line))
            quote.push_back(line);
    EXPECT_TRUE(anyLineHas(quote, {std::to_string(sale)}));
    EXPECT_EQ(bought, tape(false, true, false));
}

GAME_TEST(MM8InputSurfaces, ArrowKeysAndReturnChooseShopOptions) {
    // The arrow keys move through a proprietor's options, wrapping at the ends, and Return takes the chosen one.
    createClassProfileHero(game);
    enterWeaponShop(game);
    game.moveMouse({100, 100}); // The shop picture, so that the mouse is over none of the options.
    game.tick();
    auto dialogue = tapes.dialogueType();
    auto screen = tapes.screen();
    test.startTaping();
    game.pressAndReleaseKey(PlatformKey::KEY_DOWN);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_DOWN);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_UP); // From the first option to the last one.
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    EXPECT_EQ(dialogue, tape(DIALOGUE_MAIN, DIALOGUE_SHOP_DISPLAY_EQUIPMENT, DIALOGUE_SHOP_REPAIR));
    EXPECT_EQ(screen, tape(SCREEN_HOUSE));
}

GAME_TEST(MM8InputSurfaces, TitleButtonsHoverAndNewGameDrawsPressedArt) {
    // The title buttons used shifted hit boxes and omitted their normal art.
    auto &fix = engine->config->gameplay.FixMM8TitleMenuButtons;
    const bool initial = fix.value();
    ScopeGuard restoreFix([&] { fix.setValue(initial); });
    const auto art = [](std::string_view name) { return assets->getLocalizedIcon(name)->name(); };
    constexpr std::array nativeRows = {202, 241, 279, 317};
    constexpr std::array legacyRows = {205, 243, 281, 319};
    constexpr std::array stems = {"t_new", "t_load", "t_cred", "t_quit"};
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        fix.setValue(fixed);
        const auto &rows = fixed ? nativeRows : legacyRows;
        auto quads = tapes.hudQuads();
        auto screen = tapes.screen();
        game.moveMouse({0, 0});
        test.startTaping();
        game.tick();
        for (int i = 0; i < std::ssize(rows); ++i)
            EXPECT_EQ(quads.back().contains(DrawnQuad{art(fmt::format("{}_up", stems[i])), {515, rows[i]}}), fixed);
        for (int i = 0; i < std::ssize(rows); ++i) {
            game.moveMouse({515, rows[i]});
            game.tick();
            EXPECT_CONTAINS(quads.back(), (DrawnQuad{art(fmt::format("{}_ht", stems[i])), {515, rows[i]}}));
        }
        game.pressButton(BUTTON_LEFT, {515, rows[0]});
        game.tick();
        EXPECT_CONTAINS(quads.flatten(), (DrawnQuad{art("t_new_dn"), {515, rows[0]}}));
        game.releaseButton(BUTTON_LEFT);
        game.tick();
        EXPECT_EQ(screen, tape(SCREEN_GAME, SCREEN_PARTY_CREATION));
        test.stopTaping();
    }
}

GAME_TEST(MM8InputSurfaces, CreationButtonsLightUpUnderTheMouse) {
    // The party creation buttons draw their highlighted art while the mouse is over them.
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_PARTY_CREATION);
    const auto art = [](std::string_view name) { return assets->getLocalizedIcon(name)->name(); };
    auto quads = tapes.hudQuads();
    test.startTaping();
    game.tick();
    game.hoverGuiButton("PartyCreation_OK");
    game.tick();
    EXPECT_CONTAINS(quads.back(), (DrawnQuad{art("c_ok_ht"), {546, 440}}));
    EXPECT_CONTAINS(quads.back(), (DrawnQuad{art("c_clr_up"), {373, 440}}));
    game.hoverGuiButton("PartyCreation_Clear");
    game.tick();
    EXPECT_CONTAINS(quads.back(), (DrawnQuad{art("c_ok_up"), {546, 440}}));
    EXPECT_CONTAINS(quads.back(), (DrawnQuad{art("c_clr_ht"), {373, 440}}));
    game.pressButton(BUTTON_LEFT);
    game.tick();
    EXPECT_CONTAINS(quads.back(), (DrawnQuad{art("c_clr_dn"), {373, 440}}));
    game.releaseButton(BUTTON_LEFT);
    EXPECT_EQ(current_screen_type, SCREEN_PARTY_CREATION);
}

GAME_TEST(MM8InputSurfaces, RestExitShowsNormalHoverAndPressedArt) {
    // Rest Exit lights up under the pointer and draws its pressed frame before returning to the game.
    createClassProfileHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(107)); // Its doorstep is quiet enough to rest on.
    game.goToGame();
    const auto art = [](std::string_view name) { return assets->getLocalizedIcon(name)->name(); };
    auto quads = tapes.hudQuads();
    auto screen = tapes.screen();
    game.moveMouse({0, 0});
    test.startTaping();
    game.tick();
    game.pressAndReleaseKey(keyboardActionMapping->keyFor(INPUT_ACTION_REST));
    game.tick();
    ASSERT_EQ(screen.back(), SCREEN_REST);
    EXPECT_CONTAINS(quads.back(), (DrawnQuad{art("RexitU"), {362, 300}}));
    game.hoverGuiButton("Rest_Exit");
    game.tick();
    EXPECT_CONTAINS(quads.back(), (DrawnQuad{art("RexitH"), {362, 300}}));
    game.pressButton(BUTTON_LEFT);
    game.tick();
    EXPECT_CONTAINS(quads.back(), (DrawnQuad{art("RexitD"), {362, 300}}));
    game.releaseButton(BUTTON_LEFT);
    game.tick();
    EXPECT_EQ(screen, tape(SCREEN_GAME, SCREEN_REST, SCREEN_GAME));
}

GAME_TEST(MM8InputSurfaces, DISABLED_CaptureHoverQuotesAndPopups) {
    // Frames for review: a portrait hover, a backpack item hover and its held popup, a shop quote under the mouse and a
    // proprietor option chosen with the arrow keys.
    ASSERT_FALSE(window->isVisible());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *path = std::getenv("MM8_SYSTEMS_CAPTURE_PATH");
    ASSERT_NE(path, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(path));
    const std::string base = std::string(path).substr(0, std::string_view(path).size() - 4);
    const auto capture = [&](std::string_view suffix, bool preserveScreen) {
        writeOffscreenCapture(fmt::format("{}-{}.png", base, suffix).c_str(), drawOffscreenGameFrame(game, preserveScreen));
    };
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    Character &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    const ItemId weapon = describedWeaponFor(hero);
    ASSERT_NE(weapon, ITEM_NULL);
    const InventoryEntry carried = mm8::addItemById(&hero.inventory, weapon, std::to_underlying(ITEM_IDENTIFIED));
    ASSERT_TRUE(carried);
    const Pointi point = backpackPixel(carried);
    game.moveMouse(mm8HudPortraitPosition(0) + Pointi(31, 40));
    game.tick();
    capture("portrait-hover", false);
    ASSERT_NO_FATAL_FAILURE(openInventory(game));
    game.moveMouse(point);
    game.tick();
    capture("backpack-hover", true);
    game.pressButton(BUTTON_RIGHT, point);
    game.tick();
    capture("backpack-popup", true);
    game.releaseButton(BUTTON_RIGHT, point);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    pParty->SetGold(100000);
    ASSERT_NO_FATAL_FAILURE(enterWeaponShop(game));
    game.moveMouse({100, 100});
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_DOWN);
    game.tick();
    capture("option-keys", true);
    game.pressGuiButton("HouseDialogue_Option0");
    game.tick();
    game.moveMouse({60, weaponYPos[0] + 30 + shop_ui_items_in_store[0]->height() / 2});
    game.tick();
    capture("shop-quote", true);
}
