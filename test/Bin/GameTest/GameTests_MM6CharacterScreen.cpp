#include <algorithm>
#include <array>
#include <cstdlib>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Application/GameConfig.h"

#include "Engine/Engine.h"
#include "Engine/Mods/MinotaurCleric.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/EvtEnums.h"
#include "Engine/Evt/MM6MapByteState.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Localization.h"
#include "Engine/MM6/MM6ChestMapLoadRoute.h"
#include "Engine/MM6/MM6ScopedNewGameSave.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/SaveLoad.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/MM6PaperdollArt.h"
#include "GUI/UI/UICharacter.h"

#include "Library/Color/ColorTable.h"

#include "Library/Image/Png.h"

#include "Utility/ScopeGuard.h"
#include "Utility/String/Ascii.h"
#include "Utility/Streams/FileOutputStream.h"
#include "Utility/System/Path.h"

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

static void completeEditableMM6Party() {
    for (Character &character : pParty->pCharacters) {
        for (int order = 4; order <= 12 && character.GetSkillIdxByOrder(3) == SKILL_INVALID; ++order) {
            const Skill skill = character.GetSkillIdxByOrder(order);
            if (skill != SKILL_INVALID && !character.pActiveSkills[skill])
                character.pActiveSkills[skill] = CombinedSkillValue::novice();
        }
        if (character.GetSkillIdxByOrder(3) == SKILL_INVALID)
            throw std::runtime_error("MM6 creation party lacks four skills");
    }
    for (int pass = 0; pass < 100 && CharacterCreation_GetUnspentAttributePointCount() > 0; ++pass)
        for (Character &character : pParty->pCharacters)
            for (Attribute stat : allStatAttributes())
                character.IncreaseAttribute(stat);
    if (CharacterCreation_GetUnspentAttributePointCount() != 0)
        throw std::runtime_error("MM6 creation party could not spend attribute points");
}

static void enterFirstMapFromNewGame(EngineController &game) {
    // Default party through the creation screen, then the first map in the real game loop. The test-only new-game
    // callback seeds the map cache from the loaded archives and writes no save.
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);
    std::unique_ptr<mm6::ScopedChestMapLoadOptIn> chestOptIn;
    mm6::testing::setNewGameSaveOverride([] {
        auto firstMap = mm6::prepareNewGameMM6FromLoadedMaps();
        pMapDeltas.swap(firstMap.session.staged.worldAndVisuals.world.mapDeltas);
        mm6::chestTitleState() = firstMap.session.staged.worldAndVisuals.chestTitle;
    });
    game.runGameRoutine([&] { chestOptIn = std::make_unique<mm6::ScopedChestMapLoadOptIn>(); });
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    ASSERT_NE(pGUIWindow_CurrentMenu, nullptr);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_PARTY_CREATION);
    game.runGameRoutine(completeEditableMM6Party);
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.tick();
    game.runGameRoutine([&] { chestOptIn.reset(); });
    mm6::testing::setNewGameSaveOverride({});
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("oute3.odm"));
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

static void clickCharacterScreenButton(EngineController &game, GUIButton *button) {
    game.pressAndReleaseButton(BUTTON_LEFT, button->rect.topLeft() + Pointi(56, 16)); // The right side of the proposed button rectangle.
    game.tick();
}

GAME_TEST(MM6CharacterScreenHeadless, ButtonArtExistsInMM6Archive) {
    for (std::string_view name : std::array<std::string_view, 14>{
             "buttsta1", "buttsta2", "stat_hot", "buttski1", "buttski2", "skil_hot",
             "buttinv1", "buttinv2", "equi_hot", "buttawa1", "buttawa2", "awar_hot",
             "buttexi1", "buttexi2"}) {
        SCOPED_TRACE(name);
        Sizei size = engine->resources()->iconSize(name);
        EXPECT_GT(size.w, 0);
        EXPECT_GT(size.h, 0);
    }
}

GAME_TEST(MM6CharacterScreenHeadless, IconBackgroundsAreTransparent) {
    // The paperdoll hands, the magnifier and the party creation art were drawn on a cyan box.
    for (std::string_view name : {"lefthand", "rthand", "magnif-a", "buttyes2", "ic_knig"}) {
        SCOPED_TRACE(name);
        RgbaImage image = engine->resources()->icon(name);
        EXPECT_EQ(image[0][0].a, 0);
        EXPECT_EQ(image[image.height() / 2][image.width() / 2].a, 255);
    }
}

GAME_TEST(MM6CharacterScreenHeadless, PaperdollBaseArtExistsInMM6Archive) {
    const Sizei background = engine->resources()->iconSize("BACKDOLL");
    ASSERT_GT(background.w, 0);
    ASSERT_GT(background.h, 0);
    for (int face = 0; face < mm6::kNativePortraitFaceCount; ++face) {
        SCOPED_TRACE(face);
        const auto art = mm6::paperdollBaseArt(face);
        ASSERT_TRUE(art.has_value());
        for (const auto &[name, offset] : {std::pair{art->body, art->bodyOffset},
                                          std::pair{art->arm1, art->arm1Offset},
                                          std::pair{art->arm2, art->arm2Offset}}) {
            const Sizei size = engine->resources()->iconSize(name);
            EXPECT_GT(size.w, 0) << name;
            EXPECT_GT(size.h, 0) << name;
            EXPECT_GE(offset.x, 0);
            EXPECT_GE(offset.y, 0);
            EXPECT_LE(offset.x + size.w, background.w) << name;
            EXPECT_LE(offset.y + size.h, background.h) << name;
        }
    }
    for (std::string_view name : {"LEFTHAND", "RTHAND"}) {
        const Sizei size = engine->resources()->iconSize(name);
        EXPECT_GT(size.w, 0);
        EXPECT_GT(size.h, 0);
    }
}

GAME_TEST(MM6CharacterScreenHeadless, ArmorLayersCoverMM6ItemsAndArchive) {
    const Sizei background = engine->resources()->iconSize("BACKDOLL");
    for (const mm6::PaperdollArmorArt &art : mm6::kPaperdollArmorArt) {
        SCOPED_TRACE(art.itemPicture);
        for (const mm6::PaperdollLayer &layer : {art.body, art.arm1, art.arm2}) {
            const Sizei size = engine->resources()->iconSize(layer.image);
            EXPECT_GT(size.w, 0);
            EXPECT_GT(size.h, 0);
            EXPECT_GE(layer.offset.x, 0);
            EXPECT_GE(layer.offset.y, 0);
            EXPECT_LE(layer.offset.x + size.w, background.w);
            EXPECT_LE(layer.offset.y + size.h, background.h);
        }
    }

    int armorCount = 0;
    for (ItemId id : pItemTable->items.indices()) {
        const ItemData &item = pItemTable->items[id];
        if (item.type != ITEM_TYPE_ARMOUR || item.iconName.empty())
            continue;
        ++armorCount;
        EXPECT_NE(mm6::paperdollArmorArt(item.iconName), nullptr) << std::to_underlying(id);
    }
    EXPECT_GT(armorCount, 0);
}

GAME_TEST(MM6CharacterScreenHeadless, WeaponPositionsFitMM6Paperdoll) {
    int itemCount = 0;
    for (ItemId id : pItemTable->items.indices()) {
        const ItemData &item = pItemTable->items[id];
        if (item.iconName.empty() ||
            (item.type != ITEM_TYPE_SINGLE_HANDED && item.type != ITEM_TYPE_TWO_HANDED &&
             item.type != ITEM_TYPE_BOW && item.type != ITEM_TYPE_SHIELD && item.type != ITEM_TYPE_WAND))
            continue;
        ++itemCount;
        SCOPED_TRACE(std::to_underlying(id));
        EXPECT_GE(item.paperdollAnchorOffset.x, 468);
        EXPECT_LT(item.paperdollAnchorOffset.x, 640);
        EXPECT_GE(item.paperdollAnchorOffset.y, 0);
        EXPECT_LT(item.paperdollAnchorOffset.y, 345);
        const Sizei size = engine->resources()->iconSize(item.iconName);
        EXPECT_GT(size.w, 0);
        EXPECT_GT(size.h, 0);
        if (item.type == ITEM_TYPE_SINGLE_HANDED && (item.skill == SKILL_DAGGER || item.skill == SKILL_SWORD)) {
            bool hasPublicOffhandOffset = false;
            for (const mm6::PaperdollOffhandArt &art : mm6::kPaperdollOffhandArt)
                hasPublicOffhandOffset |= ascii::noCaseEquals(art.itemPicture, item.iconName);
            EXPECT_TRUE(hasPublicOffhandOffset || ascii::noCaseEquals(item.iconName, "dagger1") ||
                        ascii::noCaseEquals(item.iconName, "dagger2"));
            const Pointi offhand = mm6::paperdollOffhandPosition(item.iconName, item.paperdollAnchorOffset);
            EXPECT_GE(offhand.x, 468);
            EXPECT_LT(offhand.x, 640);
            EXPECT_GE(offhand.y, 0);
            EXPECT_LT(offhand.y, 345);
        }
    }
    EXPECT_GT(itemCount, 0);
    EXPECT_EQ(mm6::paperdollOffhandPosition("ldagger3", {504, 60}), Pointi(596, 86));
    EXPECT_EQ(mm6::paperdollOffhandPosition("brsword3", {503, 1}), Pointi(596, 28));
    EXPECT_EQ(mm6::paperdollOffhandPosition("lsword5", {502, 8}), Pointi(595, 33));
    EXPECT_EQ(mm6::paperdollOffhandPosition("dagger1", {504, 81}), Pointi(595, 107));
}

GAME_TEST(MM6CharacterScreenHeadless, WearableImagesCoverMM6ItemsAndArchive) {
    int bootsCount = 0;
    int helmsCount = 0;
    int beltsCount = 0;
    for (ItemId id : pItemTable->items.indices()) {
        const ItemData &item = pItemTable->items[id];
        if (item.iconName.empty())
            continue;
        std::string_view image;
        if (item.type == ITEM_TYPE_BOOTS) {
            ++bootsCount;
            image = item.iconName;
        } else if (item.type == ITEM_TYPE_HELMET) {
            ++helmsCount;
            image = mm6::paperdollEquippedImage(item.iconName, mm6::kPaperdollHelmArt);
        } else if (item.type == ITEM_TYPE_BELT) {
            ++beltsCount;
            image = mm6::paperdollEquippedImage(item.iconName, mm6::kPaperdollBeltArt);
        } else {
            continue;
        }
        SCOPED_TRACE(std::to_underlying(id));
        ASSERT_FALSE(image.empty());
        const Sizei size = engine->resources()->iconSize(image);
        EXPECT_GT(size.w, 0);
        EXPECT_GT(size.h, 0);
        EXPECT_GE(item.paperdollAnchorOffset.x, 468);
        EXPECT_LT(item.paperdollAnchorOffset.x, 640);
        EXPECT_GE(item.paperdollAnchorOffset.y, 0);
        EXPECT_LT(item.paperdollAnchorOffset.y, 345);
    }
    EXPECT_GT(bootsCount, 0);
    EXPECT_GT(helmsCount, 0);
    EXPECT_GT(beltsCount, 0);
}

GAME_TEST(MM6CharacterScreenHeadless, CloakImagesCoverMM6ItemsAndArchive) {
    for (const mm6::PaperdollPicture &picture : mm6::kPaperdollCloakArt) {
        SCOPED_TRACE(picture.itemPicture);
        const Sizei size = engine->resources()->iconSize(picture.equippedImage);
        EXPECT_GT(size.w, 0);
        EXPECT_GT(size.h, 0);
    }
    const Sizei genericSize = engine->resources()->iconSize("nwcapeb");
    EXPECT_GT(genericSize.w, 0);
    EXPECT_GT(genericSize.h, 0);

    int cloakCount = 0;
    for (ItemId id : pItemTable->items.indices()) {
        const ItemData &item = pItemTable->items[id];
        if (item.type != ITEM_TYPE_CLOAK || item.iconName.empty())
            continue;
        ++cloakCount;
        SCOPED_TRACE(std::to_underlying(id));
        const std::string_view image = mm6::paperdollCloakImage(item.iconName);
        const Sizei size = engine->resources()->iconSize(image);
        EXPECT_GT(size.w, 0);
        EXPECT_GT(size.h, 0);
        EXPECT_GE(item.paperdollAnchorOffset.x, 468);
        EXPECT_LT(item.paperdollAnchorOffset.x, 640);
        EXPECT_GE(item.paperdollAnchorOffset.y, 0);
        EXPECT_LT(item.paperdollAnchorOffset.y, 345);
    }
    EXPECT_GT(cloakCount, 0);
    EXPECT_EQ(mm6::paperdollCloakImage("nwcapea"), "nwcapeb");
}

GAME_TEST(MM6CharacterScreenHeadless, InventoryKeyDrawsInventoryDirectly) {
    startNewGameThroughInput(game);
    auto quadsTape = tapes.hudQuads();
    auto screenTape = tapes.screen();
    test.startTaping();

    game.pressAndReleaseKey(PlatformKey::KEY_I);
    game.tick(2); // The key queues the character screen for the next frame.

    auto backgrounds = quadsTape.flatten().filter([](const DrawnQuad &quad) {
        return quad.texture == "fr_stats" || quad.texture == "fr_inven";
    });
    EXPECT_EQ(backgrounds, tape(DrawnQuad{"fr_inven", {14, 17}}));
    EXPECT_EQ(screenTape, tape(SCREEN_GAME, SCREEN_CHARACTERS));
}

GAME_TEST(MM6CharacterScreenHeadless, TabCyclesHealthyMembers) {
    startNewGameThroughInput(game);
    game.pressAndReleaseKey(PlatformKey::KEY_I);
    game.tick(2);
    auto activeTape = tapes.activeCharacterIndex();
    auto screenTape = tapes.screen();
    auto tabTape = tapes.custom([] { return current_character_screen_window; });
    test.startTaping();

    game.pressAndReleaseKey(PlatformKey::KEY_TAB);
    game.tick(2); // Character cycling is queued for the next frame.

    EXPECT_EQ(activeTape, tape(0, 1));
    EXPECT_EQ(screenTape, tape(SCREEN_CHARACTERS));
    EXPECT_EQ(tabTape, tape(WINDOW_CHARACTER_INVENTORY));
}

GAME_TEST(MM6CharacterScreenHeadless, TabCyclesRecoveringMembers) {
    auto activeTape = tapes.activeCharacterIndex();
    auto recoveryTape = tapes.custom([] {
        std::vector<int> result;
        for (const Character &character : pParty->pCharacters)
            result.push_back(character.timeToRecovery.ticks());
        return result;
    });
    auto screenTape = tapes.screen();
    auto tabTape = tapes.custom([] { return current_character_screen_window; });
    auto goldTape = tapes.gold();
    for (bool fixed : {false, true}) {
        SCOPED_TRACE(fixed);
        game.goToMainMenu();
        startNewGameThroughInput(game);
        game.pressAndReleaseKey(PlatformKey::KEY_I);
        game.tick(2);
        engine->config->gameplay.FixInventoryCharacterCycle.setValue(fixed);
        for (Character &character : pParty->pCharacters)
            character.timeToRecovery = 100_ticks;
        test.startTaping();

        game.pressAndReleaseKey(PlatformKey::KEY_TAB);
        game.tick(2); // Character cycling is queued for the next frame.
        test.stopTaping();
        EXPECT_EQ(activeTape, fixed ? tape(0, 1) : tape(0));
        EXPECT_EQ(recoveryTape, tape({100, 100, 100, 100}));
        EXPECT_EQ(screenTape, tape(SCREEN_CHARACTERS));
        EXPECT_EQ(tabTape, tape(WINDOW_CHARACTER_INVENTORY));
        EXPECT_EQ(goldTape, tape(200));
    }
}

GAME_TEST(MM6CharacterScreenHeadless, TabOutsideCharacterScreenRequiresRecovery) {
    startNewGameThroughInput(game);
    for (Character &character : pParty->pCharacters)
        character.timeToRecovery = 100_ticks;
    auto activeTape = tapes.activeCharacterIndex();
    test.startTaping();
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_TAB);
    game.tick(2);
    EXPECT_EQ(activeTape, tape(0));
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
}

GAME_TEST(MM6CharacterScreenHeadless, SpaceDrinksFromWell) {
    for (bool mouse : {false, true}) {
        SCOPED_TRACE(mouse);
        game.goToMainMenu();
        startNewGameThroughInput(game);
        pParty->pCharacters[0]._stats[ATTRIBUTE_LUCK] = 13;
        game.teleportTo(engine->_currentLoadedMapId, Vec3f(-13820, -5832, 161), 180);
        game.tick(10);
        game.pointMouseAtFace(921);
        auto luckTape = tapes.custom([] { return pParty->pCharacters[0]._stats[ATTRIBUTE_LUCK]; });
        auto statusTape = tapes.statusBar();
        auto waterTape = tapes.custom([] {
            int water = 0;
            const int variable = std::to_underlying(VAR_MapPersistentVariable_0) + 52;
            while (MM6MapByteState(pOutdoor->mm6DeltaBytes).compare(variable, water + 1))
                water++;
            return water;
        });
        test.startTaping();
        game.tick();
        if (mouse) {
            game.pressAndReleaseButton(BUTTON_LEFT);
        } else {
            game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
        }
        game.tick();
        test.stopTaping();
        EXPECT_EQ(luckTape, tape(13, 15));
        EXPECT_EQ(waterTape, tape(8, 7));
        EXPECT_CONTAINS(statusTape, "+2 Luck permanent");
    }
}

GAME_TEST(MM6CharacterScreenHeadless, SpaceCannotDrinkThroughWellWall) {
    startNewGameThroughInput(game);
    pParty->eyeLevel = 120;
    pParty->pCharacters[0]._stats[ATTRIBUTE_LUCK] = 13;
    game.teleportTo(engine->_currentLoadedMapId, Vec3f(-13820, -5832, 161), 180);
    game.tick(10);
    auto luckTape = tapes.custom([] { return pParty->pCharacters[0]._stats[ATTRIBUTE_LUCK]; });
    auto waterTape = tapes.custom([] { return MM6MapByteState(pOutdoor->mm6DeltaBytes).compare(
        std::to_underlying(VAR_MapPersistentVariable_0) + 52, 8); });
    test.startTaping();
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    EXPECT_EQ(luckTape, tape(13));
    EXPECT_EQ(waterTape, tape(true));
}

GAME_TEST(MM6CharacterScreenHeadless, TabsOpenByKeyAndButton) {
    // The character screen buttons had MM7 positions and placeholder-sized hit boxes, so clicking the right end of an MM6
    // button picture did nothing.
    // Run alone in a fresh MM6 headless process.
    auto screenTape = tapes.screen();
    auto tabTape = tapes.custom([] { return current_character_screen_window; });
    enterFirstMapFromNewGame(game);
    test.startTaping();

    game.pressAndReleaseKey(PlatformKey::KEY_I);
    game.tick(2); // The key queues the character screen for the next frame.
    for (PlatformKey key : {PlatformKey::KEY_S, PlatformKey::KEY_K, PlatformKey::KEY_A, PlatformKey::KEY_I}) {
        game.pressAndReleaseKey(key);
        game.tick();
    }
    for (GUIButton *button : {pCharacterScreen_StatsBtn, pCharacterScreen_SkillsBtn, pCharacterScreen_AwardsBtn, pCharacterScreen_InventoryBtn})
        clickCharacterScreenButton(game, button);
    clickCharacterScreenButton(game, pCharacterScreen_ExitBtn);
    game.tick(); // The exit button press draws its pressed picture, then closes the screen on the next frame.

    EXPECT_EQ(screenTape, tape(SCREEN_GAME, SCREEN_CHARACTERS, SCREEN_GAME));
    EXPECT_EQ(tabTape, tape(WINDOW_CHARACTER_STATS, WINDOW_CHARACTER_INVENTORY,
                            WINDOW_CHARACTER_STATS, WINDOW_CHARACTER_SKILLS, WINDOW_CHARACTER_AWARDS, WINDOW_CHARACTER_INVENTORY,
                            WINDOW_CHARACTER_STATS, WINDOW_CHARACTER_SKILLS, WINDOW_CHARACTER_AWARDS, WINDOW_CHARACTER_INVENTORY));
}

GAME_TEST(MM6CharacterScreenHeadless, DetailToggleClosesFromItsPicture) {
    // In detail mode the toggle's hit box sat on the portrait bar, so clicking its picture next to the hand didn't
    // leave detail mode.
    auto screenTape = tapes.screen();
    auto detailTape = tapes.custom([] { return ringscreenactive(); });
    enterFirstMapFromNewGame(game);
    test.startTaping();

    game.pressAndReleaseKey(PlatformKey::KEY_I);
    game.tick(2); // The key queues the character screen for the next frame.
    game.pressAndReleaseButton(BUTTON_LEFT, {615, 315}); // The magnifier.
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, {558, 315}); // The toggle picture in detail mode.
    game.tick();

    EXPECT_EQ(screenTape, tape(SCREEN_GAME, SCREEN_CHARACTERS));
    EXPECT_EQ(detailTape, tape(false, true, false));
}

GAME_TEST(MM6CharacterScreenHeadless, RestButtonsAnswerAtTheirPictures) {
    // The rest screen used MM7's button positions, so the bottom rows of the Wait 5 Minutes and Exit Rest pictures
    // did nothing.
    auto screenTape = tapes.screen();
    auto timeTape = tapes.time();
    enterFirstMapFromNewGame(game);
    test.startTaping();

    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, {140, 331}); // Bottom of the Wait 5 Minutes picture.
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, {360, 342}); // Bottom of the Exit Rest picture.
    game.tick(2); // The press draws its pressed picture, then closes the screen on the next frame.

    EXPECT_EQ(screenTape, tape(SCREEN_REST, SCREEN_GAME));
    EXPECT_EQ(timeTape.frontBack(), tape(timeTape.front(), timeTape.front() + Duration::fromMinutes(5)));
}

GAME_TEST(MM6CharacterScreenHeadless, QuickReferenceShowsMM6Reputation) {
    // Quick reference looked MM6 reputation up with MM7's string ids and showed "Tip Barkeep".
    auto &numeric = engine->config->gameplay.FixNumericReputation;
    const bool previous = numeric.value();
    MM_AT_SCOPE_EXIT(numeric.setValue(previous));
    numeric.setValue(true);
    auto textTape = tapes.drawnTexts();
    auto screenTape = tapes.screen();
    enterFirstMapFromNewGame(game);
    test.startTaping();
    game.tick();

    for (int reputation : {0, -300}) {
        game.runGameRoutine([reputation] { pParty->mm6Reputation = reputation; });
        game.pressAndReleaseKey(PlatformKey::KEY_Z);
        game.tick();
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
    }

    const std::string label = localization->str(LSTR_REPUTATION);
    const auto lines = textTape.flatten().filter([&](const DrawnText &part) { return part.text.starts_with(label); })
        .map([](const DrawnText &part) { return part.text; }).unique();
    EXPECT_EQ(lines, tape(fmt::format("{}: {::}{}\f00000", label, colorTable.White.tag(), localization->str(LSTR_AVERAGE)),
                          fmt::format("{}: {::}{}\f00000", label, colorTable.Red.tag(), localization->str(LSTR_VILE))));
    EXPECT_EQ(screenTape, tape(SCREEN_GAME, SCREEN_QUICK_REFERENCE, SCREEN_GAME, SCREEN_QUICK_REFERENCE, SCREEN_GAME));
}

GAME_TEST(MM6CharacterScreenHeadless, EquippedArmorHasPaperdollHitArea) {
    enterFirstMapFromNewGame(game);
    ItemId armorId = ITEM_NULL;
    for (ItemId id : pItemTable->items.indices()) {
        const ItemData &item = pItemTable->items[id];
        if (item.type == ITEM_TYPE_ARMOUR && ascii::noCaseEquals(item.iconName, "lr1icon")) {
            armorId = id;
            break;
        }
    }
    ASSERT_NE(armorId, ITEM_NULL);
    game.runGameRoutine([&] {
        pParty->pCharacters[0].inventory.equip(ITEM_SLOT_ARMOUR, Item(armorId));
    });
    const InventoryEntry armor = pParty->pCharacters[0].inventory.entry(ITEM_SLOT_ARMOUR);
    ASSERT_TRUE(armor);

    game.goToInventory(0);
    game.tick();
    size_t clickablePixels = 0;
    for (int y = 0; y < 300; ++y)
        for (int x = 468; x < 640; ++x)
            clickablePixels += equipmentHitMap.query({x, y}, -1) == armor.index();
    EXPECT_GT(clickablePixels, 100u);
}

GAME_TEST(MM6CharacterScreenHeadless, EquippedArtifactOffhandHasPaperdollHitArea) {
    enterFirstMapFromNewGame(game);
    constexpr ItemId swordId = static_cast<ItemId>(1);
    constexpr ItemId artifactId = static_cast<ItemId>(400);
    ASSERT_TRUE(ascii::noCaseEquals(pItemTable->items[swordId].iconName, "lsword1"));
    ASSERT_TRUE(ascii::noCaseEquals(pItemTable->items[artifactId].iconName, "ldagger3"));
    ASSERT_EQ(pItemTable->items[artifactId].skill, SKILL_DAGGER);
    game.runGameRoutine([&] {
        auto &inventory = pParty->pCharacters[0].inventory;
        for (ItemSlot slot : {ITEM_SLOT_MAIN_HAND, ITEM_SLOT_OFF_HAND})
            if (InventoryEntry old = inventory.entry(slot))
                inventory.take(old);
        inventory.equip(ITEM_SLOT_MAIN_HAND, Item(swordId));
        inventory.equip(ITEM_SLOT_OFF_HAND, Item(artifactId));
    });
    auto &inventory = pParty->pCharacters[0].inventory;
    const InventoryEntry sword = inventory.entry(ITEM_SLOT_MAIN_HAND);
    const InventoryEntry artifact = inventory.entry(ITEM_SLOT_OFF_HAND);
    ASSERT_TRUE(sword);
    ASSERT_TRUE(artifact);

    game.goToInventory(0);
    game.tick();
    size_t swordPixels = 0;
    size_t artifactPixels = 0;
    for (int y = 0; y < 300; ++y)
        for (int x = 468; x < 640; ++x) {
            const int hit = equipmentHitMap.query({x, y}, -1);
            swordPixels += hit == sword.index();
            artifactPixels += hit == artifact.index();
        }
    EXPECT_GT(swordPixels, 100u);
    EXPECT_GT(artifactPixels, 100u);
}

GAME_TEST(MM6CharacterScreenHeadless, EquippedBowAndShieldHavePaperdollHitAreas) {
    enterFirstMapFromNewGame(game);
    constexpr ItemId bowId = static_cast<ItemId>(42);
    constexpr ItemId shieldId = static_cast<ItemId>(79);
    ASSERT_TRUE(ascii::noCaseEquals(pItemTable->items[bowId].iconName, "bow1"));
    ASSERT_TRUE(ascii::noCaseEquals(pItemTable->items[shieldId].iconName, "lshield1"));
    game.runGameRoutine([&] {
        auto &inventory = pParty->pCharacters[0].inventory;
        for (ItemSlot slot : {ITEM_SLOT_BOW, ITEM_SLOT_OFF_HAND})
            if (InventoryEntry old = inventory.entry(slot))
                inventory.take(old);
        inventory.equip(ITEM_SLOT_BOW, Item(bowId));
        inventory.equip(ITEM_SLOT_OFF_HAND, Item(shieldId));
    });
    auto &inventory = pParty->pCharacters[0].inventory;
    const InventoryEntry bow = inventory.entry(ITEM_SLOT_BOW);
    const InventoryEntry shield = inventory.entry(ITEM_SLOT_OFF_HAND);
    ASSERT_TRUE(bow);
    ASSERT_TRUE(shield);

    game.goToInventory(0);
    game.tick();
    size_t bowPixels = 0;
    size_t shieldPixels = 0;
    for (int y = 0; y < 300; ++y)
        for (int x = 468; x < 640; ++x) {
            const int hit = equipmentHitMap.query({x, y}, -1);
            bowPixels += hit == bow.index();
            shieldPixels += hit == shield.index();
        }
    EXPECT_GT(bowPixels, 100u);
    EXPECT_GT(shieldPixels, 100u);
}

GAME_TEST(MM6CharacterScreenHeadless, EquippedBootsHelmAndBeltHavePaperdollHitAreas) {
    enterFirstMapFromNewGame(game);
    constexpr ItemId helmId = static_cast<ItemId>(89);
    constexpr ItemId beltId = static_cast<ItemId>(100);
    constexpr ItemId bootsId = static_cast<ItemId>(115);
    ASSERT_TRUE(ascii::noCaseEquals(pItemTable->items[helmId].iconName, "helm1"));
    ASSERT_TRUE(ascii::noCaseEquals(pItemTable->items[beltId].iconName, "belt1a"));
    ASSERT_TRUE(ascii::noCaseEquals(pItemTable->items[bootsId].iconName, "boots1"));
    game.runGameRoutine([&] {
        auto &inventory = pParty->pCharacters[0].inventory;
        for (ItemSlot slot : {ITEM_SLOT_HELMET, ITEM_SLOT_BELT, ITEM_SLOT_BOOTS})
            if (InventoryEntry old = inventory.entry(slot))
                inventory.take(old);
        inventory.equip(ITEM_SLOT_HELMET, Item(helmId));
        inventory.equip(ITEM_SLOT_BELT, Item(beltId));
        inventory.equip(ITEM_SLOT_BOOTS, Item(bootsId));
    });
    auto &inventory = pParty->pCharacters[0].inventory;
    const InventoryEntry helm = inventory.entry(ITEM_SLOT_HELMET);
    const InventoryEntry belt = inventory.entry(ITEM_SLOT_BELT);
    const InventoryEntry boots = inventory.entry(ITEM_SLOT_BOOTS);
    ASSERT_TRUE(helm);
    ASSERT_TRUE(belt);
    ASSERT_TRUE(boots);

    game.goToInventory(0);
    game.tick();
    size_t helmPixels = 0;
    size_t beltPixels = 0;
    size_t bootsPixels = 0;
    for (int y = 0; y < 345; ++y)
        for (int x = 468; x < 640; ++x) {
            const int hit = equipmentHitMap.query({x, y}, -1);
            helmPixels += hit == helm.index();
            beltPixels += hit == belt.index();
            bootsPixels += hit == boots.index();
        }
    EXPECT_GT(helmPixels, 100u);
    EXPECT_GT(beltPixels, 100u);
    EXPECT_GT(bootsPixels, 100u);
}

GAME_TEST(MM6CharacterScreenHeadless, EquippedCloaksHavePaperdollHitAreas) {
    enterFirstMapFromNewGame(game);
    game.goToInventory(0);
    for (std::string_view icon : {"cape1a", "nwcapea"}) {
        ItemId cloakId = ITEM_NULL;
        for (ItemId id : pItemTable->items.indices()) {
            const ItemData &item = pItemTable->items[id];
            if (item.type == ITEM_TYPE_CLOAK && ascii::noCaseEquals(item.iconName, icon)) {
                cloakId = id;
                break;
            }
        }
        SCOPED_TRACE(icon);
        ASSERT_NE(cloakId, ITEM_NULL);
        game.runGameRoutine([&] {
            auto &inventory = pParty->pCharacters[0].inventory;
            if (InventoryEntry old = inventory.entry(ITEM_SLOT_CLOAK))
                inventory.take(old);
            inventory.equip(ITEM_SLOT_CLOAK, Item(cloakId));
        });
        const InventoryEntry cloak = pParty->pCharacters[0].inventory.entry(ITEM_SLOT_CLOAK);
        ASSERT_TRUE(cloak);
        game.tick();
        size_t clickablePixels = 0;
        for (int y = 0; y < 345; ++y)
            for (int x = 468; x < 640; ++x)
                clickablePixels += equipmentHitMap.query({x, y}, -1) == cloak.index();
        EXPECT_GT(clickablePixels, 100u);
    }
}

GAME_TEST(MM6CharacterScreenHeadless, TabKeyRightAfterInventoryKey) {
    // Pressing C on the frame after I, before the character screen opened, crashed on a freed tab button.
    // Run alone in a fresh MM6 headless process.
    auto screenTape = tapes.screen();
    enterFirstMapFromNewGame(game);
    test.startTaping();

    game.pressAndReleaseKey(PlatformKey::KEY_I);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_C);
    game.tick();

    EXPECT_EQ(screenTape, tape(SCREEN_GAME, SCREEN_SPELL_BOOK));
}

GAME_TEST(MM6CharacterScreenHeadless, TabKeysAreMM6s) {
    // The character screen used MM7's tab keys, so S opened the skills tab instead of the stats tab and K did nothing.
    auto screenTape = tapes.screen();
    auto tabTape = tapes.custom([] { return current_character_screen_window; });
    enterFirstMapFromNewGame(game);
    test.startTaping();

    game.pressAndReleaseKey(PlatformKey::KEY_I);
    game.tick(2); // The key queues the character screen for the next frame.
    game.pressAndReleaseKey(PlatformKey::KEY_K);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_S);
    game.tick();

    EXPECT_EQ(screenTape, tape(SCREEN_GAME, SCREEN_CHARACTERS));
    EXPECT_EQ(tabTape, tape(WINDOW_CHARACTER_STATS, WINDOW_CHARACTER_INVENTORY, WINDOW_CHARACTER_SKILLS, WINDOW_CHARACTER_STATS));
}

GAME_TEST(MM6CharacterScreenHeadless, SkillRowFocusStaysOnLastHoveredRow) {
    // The skills tab highlighted only the row under the mouse. MM6 highlights the focused row, the first one when the
    // tab opens and then the last one the mouse was over.
    auto textTape = tapes.drawnTexts();
    enterFirstMapFromNewGame(game);
    test.startTaping();

    game.pressAndReleaseKey(PlatformKey::KEY_I);
    game.tick(2); // The key queues the character screen for the next frame.
    game.pressAndReleaseKey(PlatformKey::KEY_K);
    game.tick();
    std::vector<GUIButton *> rows;
    for (GUIButton *button : pGUIWindow_CurrentMenu->vButtons)
        if (button->msg == UIMSG_SkillUp)
            rows.push_back(button);
    ASSERT_GE(rows.size(), 2u);
    game.moveMouse(rows[1]->rect.center());
    game.tick();
    game.moveMouse({600, 200}); // The paperdoll.
    game.tick();

    std::vector<std::string> names;
    for (GUIButton *row : rows)
        names.push_back(localization->skillName(static_cast<Skill>(row->msg_param)));
    auto highlighted = textTape.map([&](const AccessibleVector<DrawnText> &frame) {
        std::string result;
        for (const DrawnText &text : frame)
            if (text.color == ui_character_bonus_text_color || text.color == ui_character_skill_default_color)
                for (const std::string &name : names)
                    if (text.text.starts_with(name))
                        result += name;
        return result;
    }).unique();
    EXPECT_EQ(highlighted, tape(std::string(), names[0], names[1]));
}

GAME_TEST(MM6CharacterScreenHeadless, SkillMasteryColorsUseNativeMM6Rules) {
    // MM6 Cleric IDs were interpreted as MM7 class IDs, falsely limiting learned utility skills and suggesting GM.
    enterFirstMapFromNewGame(game);
    Character &cleric = pParty->pCharacters[1];
    ASSERT_EQ(static_cast<int>(cleric.classType), 3);
    EXPECT_EQ(GetSkillColor(cleric, SKILL_MERCHANT, MASTERY_MASTER), ui_character_skillinfo_can_learn);
    EXPECT_EQ(GetSkillColor(cleric, SKILL_REPAIR, MASTERY_MASTER), ui_character_skillinfo_can_learn);
    EXPECT_EQ(GetSkillColor(cleric, SKILL_MERCHANT, MASTERY_GRANDMASTER), ui_character_skillinfo_cant_learn);

    cleric.setSkillValue(SKILL_FIRE, CombinedSkillValue::none());
    EXPECT_EQ(GetSkillColor(cleric, SKILL_FIRE, MASTERY_MASTER), ui_character_skillinfo_cant_learn);
    // An existing learned skill remains masterable, including skills retained after a class-changing mod.
    cleric.setSkillValue(SKILL_FIRE, CombinedSkillValue::novice());
    EXPECT_EQ(GetSkillColor(cleric, SKILL_FIRE, MASTERY_MASTER), ui_character_skillinfo_can_learn);
    EXPECT_EQ(GetSkillColor(cleric, SKILL_FIRE, MASTERY_GRANDMASTER), ui_character_skillinfo_cant_learn);
}

GAME_TEST(MM6CharacterScreenHeadless, SkillTooltipStopsAtMaster) {
    // The native MM6 skill table has three mastery descriptions. The shared popup added an empty Grandmaster row.
    auto textTape = tapes.drawnTexts();
    enterFirstMapFromNewGame(game);
    pParty->pCharacters[1].setSkillValue(SKILL_MERCHANT, CombinedSkillValue::novice());
    test.startTaping();
    game.goToInventory(1);
    game.pressAndReleaseKey(PlatformKey::KEY_K);
    game.tick();
    GUIButton *merchant = nullptr;
    for (GUIButton *button : pGUIWindow_CurrentMenu->vButtons)
        if (button->msg == UIMSG_SkillUp && static_cast<Skill>(button->msg_param) == SKILL_MERCHANT)
            merchant = button;
    ASSERT_NE(merchant, nullptr);
    game.pressButton(BUTTON_RIGHT, merchant->rect.center());
    game.tick();
    std::string drawn;
    for (const DrawnText &text : textTape.back())
        drawn += text.text;
    for (Mastery mastery : {MASTERY_NOVICE, MASTERY_EXPERT, MASTERY_MASTER})
        EXPECT_NE(drawn.find(localization->masteryName(mastery) + "\t"), std::string::npos);
    EXPECT_EQ(drawn.find(localization->masteryName(MASTERY_GRANDMASTER) + "\t"), std::string::npos);
    game.releaseButton(BUTTON_RIGHT);
    game.tick();
}

GAME_TEST(MM6OffscreenFrame, DISABLED_CharacterScreenCapture) {
    // Hidden capture of the four MM6 character screen tabs, with an optional dump of their hit boxes.
    ASSERT_FALSE(window->isVisible());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *capturePrefix = std::getenv("MM6_OFFSCREEN_CAPTURE_PATH");
    ASSERT_NE(capturePrefix, nullptr);
    ASSERT_TRUE(std::string_view(capturePrefix).starts_with("/private/tmp/"));
    const char *buttonsPrefix = std::getenv("MM6_OFFSCREEN_BUTTONS_PATH");

    enterFirstMapFromNewGame(game);
    game.pressAndReleaseKey(PlatformKey::KEY_I);
    game.tick(2); // The key queues the character screen for the next frame.
    for (auto [key, name] : std::array<std::pair<PlatformKey, std::string_view>, 4>{
             {{PlatformKey::KEY_S, "stats"}, {PlatformKey::KEY_K, "skills"}, {PlatformKey::KEY_A, "awards"}, {PlatformKey::KEY_I, "inventory"}}}) {
        game.pressAndReleaseKey(key);
        game.tick();
        RgbaImage frame;
        game.runGameRoutine([&frame] {
            render->ClearTarget(Color(0, 0, 0));
            engine->drawWorld();
            engine->drawHUD();
            render->flushAndScale();
            engine->drawOverlay();
            frame = render->MakeFullScreenshot();
        });
        FileOutputStream output{Path(fmt::format("{}-{}.png", capturePrefix, name))};
        output.write(png::encode(frame));
        output.close();
        if (buttonsPrefix) {
            std::string lines;
            for (const GUIButton *button : pGUIWindow_CurrentMenu->vButtons)
                lines += fmt::format("{} {} {} {} {} {} {}\n", button->rect.x, button->rect.y, button->rect.w, button->rect.h,
                                     std::to_underlying(button->msg), button->msg_param, button->id);
            FileOutputStream buttons{Path(fmt::format("{}-{}.txt", buttonsPrefix, name))};
            buttons.write(lines);
            buttons.close();
        }
    }
}

GAME_TEST(MM6OffscreenFrame, DISABLED_ScreensCapture) {
    // Hidden capture of the in-game screens that open by key: spellbook, rest, the books, quick reference and options.
    ASSERT_FALSE(window->isVisible());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *capturePrefix = std::getenv("MM6_OFFSCREEN_CAPTURE_PATH");
    ASSERT_NE(capturePrefix, nullptr);
    ASSERT_TRUE(std::string_view(capturePrefix).starts_with("/private/tmp/"));

    enterFirstMapFromNewGame(game);
    for (auto [key, name] : std::array<std::pair<PlatformKey, std::string_view>, 8>{{
             {PlatformKey::KEY_C, "spellbook"}, {PlatformKey::KEY_R, "rest"}, {PlatformKey::KEY_Q, "quests"},
             {PlatformKey::KEY_N, "autonotes"}, {PlatformKey::KEY_M, "map"}, {PlatformKey::KEY_T, "calendar"},
             {PlatformKey::KEY_Z, "reference"}, {PlatformKey::KEY_ESCAPE, "options"}}}) {
        game.pressAndReleaseKey(key);
        game.tick(3); // Books open over a couple of frames.
        RgbaImage frame;
        game.runGameRoutine([&frame] {
            render->ClearTarget(Color(0, 0, 0));
            engine->drawWorld();
            engine->drawHUD();
            render->flushAndScale();
            engine->drawOverlay();
            frame = render->MakeFullScreenshot();
        });
        FileOutputStream output{Path(fmt::format("{}-{}.png", capturePrefix, name))};
        output.write(png::encode(frame));
        output.close();
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick(3);
        ASSERT_EQ(current_screen_type, SCREEN_GAME) << name;
    }
}

GAME_TEST(MM6CharacterScreenHeadless, ArmorKeepsTheForearmUnderItsSleeveOverlay) {
    // The bare forearm should remain visible under both armor sleeve poses.
    enterFirstMapFromNewGame(game);
    ItemId armor = ITEM_NULL;
    ItemId twoHanded = ITEM_NULL;
    for (ItemId id : pItemTable->items.indices()) {
        if (ascii::noCaseEquals(pItemTable->items[id].iconName, "lr1icon"))
            armor = id;
        if (pItemTable->items[id].type == ITEM_TYPE_TWO_HANDED && twoHanded == ITEM_NULL)
            twoHanded = id;
    }
    ASSERT_NE(armor, ITEM_NULL);
    ASSERT_NE(twoHanded, ITEM_NULL);
    Item equippedArmor(armor);
    equippedArmor.SetIdentified();
    game.runGameRoutine([&] { pParty->pCharacters[0].inventory.equip(ITEM_SLOT_ARMOUR, equippedArmor); });
    game.goToInventory(0);
    auto quads = tapes.hudQuads();
    test.startTaping();
    game.tick();
    EXPECT_CONTAINS(quads.back(), (DrawnQuad{"mlaarm1", {587, 106}}));
    EXPECT_CONTAINS(quads.back(), (DrawnQuad{"lr1arm1", {569, 98}}));
    game.runGameRoutine([&] { pParty->pCharacters[0].inventory.equip(ITEM_SLOT_MAIN_HAND, Item(twoHanded)); });
    game.tick();
    EXPECT_CONTAINS(quads.back(), (DrawnQuad{"mlaarm2", {513, 104}}));
    EXPECT_CONTAINS(quads.back(), (DrawnQuad{"lr1arm2", {563, 98}}));
}

static ItemId mm6GripWeapon(Skill skill, bool twoHanded) {
    for (ItemId id : pItemTable->items.indices()) {
        const ItemData &item = pItemTable->items[id];
        if (item.skill == skill && !item.iconName.empty() &&
            item.type == (twoHanded ? ITEM_TYPE_TWO_HANDED : ITEM_TYPE_SINGLE_HANDED))
            return id;
    }
    return ITEM_NULL;
}

static ItemId mm6GripArmor(std::string_view icon) {
    for (ItemId id : pItemTable->items.indices())
        if (ascii::noCaseEquals(pItemTable->items[id].iconName, icon))
            return id;
    return ITEM_NULL;
}

static void wearMM6GripItem(EngineController &game, ItemId item) {
    game.runGameRoutine([&] { pParty->pCharacters[0].inventory.add(Item(item)); });
    InventoryEntry entry = pParty->pCharacters[0].inventory.find(item);
    ASSERT_TRUE(entry);
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(14, 17) + entry.geometry().topLeft() * 32 + Pointi(16, 16));
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, {520, 150});
    game.tick();
}

static void prepareMM6Grip(EngineController &game, int face, ItemId weapon, ItemId armor) {
    game.runGameRoutine([&] {
        Character &character = pParty->pCharacters[0];
        character.inventory.clear();
        character.uCurrentFace = face;
        for (Skill skill : {SKILL_STAFF, SKILL_SWORD, SKILL_AXE, SKILL_SPEAR, SKILL_LEATHER, SKILL_PLATE})
            character.setSkillValue(skill, CombinedSkillValue::novice());
    });
    game.goToInventory(0);
    if (armor != ITEM_NULL)
        wearMM6GripItem(game, armor);
    wearMM6GripItem(game, weapon);
}

GAME_TEST(MM6CharacterScreenHeadless, TwoHandedGripCoversTheWeaponAfterEquippingThroughInput) {
    // The folded lower arm and its sleeve were behind two-handed weapons instead of gripping their front.
    enterFirstMapFromNewGame(game);
    auto quads = tapes.hudQuads();
    auto equipment = tapes.custom([] {
        const Character &character = pParty->pCharacters[0];
        const auto main = character.inventory.entry(ITEM_SLOT_MAIN_HAND);
        const auto armor = character.inventory.entry(ITEM_SLOT_ARMOUR);
        return std::array{main ? main->itemId : ITEM_NULL, armor ? armor->itemId : ITEM_NULL, pParty->pPickedItem.itemId};
    });
    test.startTaping();
    for (int face : {0, 8}) {
        const auto art = mm6::paperdollBaseArt(face);
        ASSERT_TRUE(art);
        for (Skill skill : {SKILL_STAFF, SKILL_SWORD, SKILL_AXE, SKILL_SPEAR}) {
            const ItemId weapon = mm6GripWeapon(skill, skill != SKILL_SPEAR);
            ASSERT_NE(weapon, ITEM_NULL);
            for (ItemId armor : {ITEM_NULL, mm6GripArmor("lr1icon"), mm6GripArmor("pl1icon")}) {
                SCOPED_TRACE(fmt::format("face={} weapon={} armor={}", face, std::to_underlying(weapon), std::to_underlying(armor)));
                prepareMM6Grip(game, face, weapon, armor);
                EXPECT_EQ(equipment.back(), (std::array{weapon, armor, ITEM_NULL}));
                const auto &frame = quads.back();
                auto drawIndex = [&](std::string_view texture) {
                    return std::ranges::find_if(frame, [&](const DrawnQuad &quad) { return ascii::noCaseEquals(quad.texture, texture); }) - frame.begin();
                };
                const auto weaponIndex = drawIndex(pItemTable->items[weapon].iconName);
                const auto handIndex = drawIndex(art->arm2);
                ASSERT_LT(weaponIndex, frame.size());
                ASSERT_LT(handIndex, frame.size());
                EXPECT_LT(weaponIndex, handIndex);
                EXPECT_LT(drawIndex("lefthand"), handIndex);
                EXPECT_EQ(frame[handIndex].position, Pointi(481, 0) + art->arm2Offset);
                if (armor != ITEM_NULL) {
                    const auto *layers = mm6::paperdollArmorArt(pItemTable->items[armor].iconName);
                    ASSERT_NE(layers, nullptr);
                    const auto sleeveIndex = drawIndex(layers->arm2.image);
                    ASSERT_LT(sleeveIndex, frame.size());
                    EXPECT_LT(handIndex, sleeveIndex);
                    EXPECT_EQ(frame[sleeveIndex].position, Pointi(481, 0) + layers->arm2.offset);
                }
                game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
                game.tick();
            }
        }
        const ItemId sword = mm6GripWeapon(SKILL_SWORD, false);
        ASSERT_NE(sword, ITEM_NULL);
        prepareMM6Grip(game, face, sword, ITEM_NULL);
        const auto &frame = quads.back();
        auto arm = std::ranges::find(frame, art->arm1, &DrawnQuad::texture);
        auto weapon = std::ranges::find(frame, pItemTable->items[sword].iconName, &DrawnQuad::texture);
        ASSERT_NE(arm, frame.end());
        ASSERT_NE(weapon, frame.end());
        EXPECT_LT(arm - frame.begin(), weapon - frame.begin());
        EXPECT_EQ(std::ranges::find(frame, art->arm2, &DrawnQuad::texture), frame.end());
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
    }
}

GAME_TEST(MM6OffscreenFrame, DISABLED_TwoHandedGripCapture) {
    // Capture the reported lower-hand overlap on male/female native bodies with bare, leather and plate arms.
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *prefix = std::getenv("MM6_HAND_LAYER_CAPTURE_PATH");
    ASSERT_NE(prefix, nullptr);
    ASSERT_TRUE(std::string_view(prefix).starts_with("/private/tmp/"));
    enterFirstMapFromNewGame(game);
    const ItemId weapon = mm6GripWeapon(SKILL_STAFF, true);
    ASSERT_NE(weapon, ITEM_NULL);
    for (int face : {0, 8}) {
        for (const auto &[name, armor] : std::array{
                 std::pair{"bare", ITEM_NULL}, std::pair{"leather", mm6GripArmor("lr1icon")},
                 std::pair{"plate", mm6GripArmor("pl1icon")}}) {
            prepareMM6Grip(game, face, weapon, armor);
            RgbaImage frame;
            game.runGameRoutine([&] {
                render->ClearTarget(Color(0, 0, 0));
                engine->drawWorld();
                engine->drawHUD();
                render->flushAndScale();
                engine->drawOverlay();
                frame = render->MakeFullScreenshot();
            });
            FileOutputStream output{Path(fmt::format("{}-face{}-{}.png", prefix, face, name))};
            output.write(png::encode(frame));
            output.close();
            game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
            game.tick();
        }
    }
}

GAME_TEST(MM6MinotaurCleric, BodyArmorAllowedButHelmetsBootsAndShieldsStayHeld) {
    // Minotaur bodies accept armor while helmet, boot and shield clicks leave the item on the cursor.
    if (!minotaur::ready(engine->gameTitle()))
        GTEST_SKIP() << "Requires ENROTH_MM6_MINOTAUR_CLERIC=1";
    ASSERT_TRUE(engine->resources()->hasMinotaurArt()) << "Set ENROTH_MM6_MINOTAUR_ICONS to the original MM8 icons.lod";
    startNewGameThroughInput(game);
    Character &character = pParty->pCharacters[0];
    character.ChangeClass(static_cast<Class>(18));
    for (Skill skill : {SKILL_LEATHER, SKILL_CHAIN, SKILL_PLATE, SKILL_SHIELD})
        character.setSkillValue(skill, CombinedSkillValue::novice());
    game.goToInventory(0);
    auto findItem = [&](ItemType type, Skill skill = SKILL_INVALID) {
        for (ItemId id : pItemTable->items.indices()) {
            const ItemData &data = pItemTable->items[id];
            if (!data.iconName.empty() && data.type == type && (skill == SKILL_INVALID || data.skill == skill))
                return id;
        }
        return ITEM_NULL;
    };
    auto quads = tapes.hudQuads();
    test.startTaping();
    for (int face : {12, 13}) {
        SCOPED_TRACE(face);
        character.uCurrentFace = face;
        game.tick();
        const std::string body = fmt::format("minotaur-fitted/mm8-minotaur/pc{}bod", face + 9);
        EXPECT_TRUE(std::ranges::any_of(quads.back(), [&](const auto &quad) { return quad.texture == body; }));
        for (const auto &[type, slot] : std::array{std::pair{ITEM_TYPE_BOOTS, ITEM_SLOT_BOOTS},
                                                 std::pair{ITEM_TYPE_HELMET, ITEM_SLOT_HELMET},
                                                 std::pair{ITEM_TYPE_SHIELD, ITEM_SLOT_OFF_HAND}}) {
            const ItemId item = findItem(type);
            ASSERT_NE(item, ITEM_NULL);
            character.inventory.clear();
            pParty->setHoldingItem(Item(item));
            game.pressAndReleaseButton(BUTTON_LEFT, {550, 200});
            game.tick(2);
            EXPECT_EQ(pParty->pPickedItem.itemId, item);
            EXPECT_FALSE(character.CanEquip_RaceAndAlignmentCheck(item));
            EXPECT_FALSE(character.inventory.entry(slot));
            pParty->takeHoldingItem();
        }
        for (Skill skill : {SKILL_LEATHER, SKILL_CHAIN, SKILL_PLATE}) {
            const ItemId item = findItem(ITEM_TYPE_ARMOUR, skill);
            ASSERT_NE(item, ITEM_NULL);
            character.inventory.clear();
            pParty->setHoldingItem(Item(item));
            game.pressAndReleaseButton(BUTTON_LEFT, {550, 200});
            game.tick(2);
            EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
            ASSERT_TRUE(character.inventory.entry(ITEM_SLOT_ARMOUR));
            EXPECT_EQ(character.inventory.entry(ITEM_SLOT_ARMOUR)->itemId, item);
        }
    }
}

GAME_TEST(MM6MinotaurCleric, BreakWeaponHandlesUnarmedAndBrokenBowAndKeepsNativeWeaponBehavior) {
    if (!minotaur::ready(engine->gameTitle()))
        GTEST_SKIP() << "Requires ENROTH_MM6_MINOTAUR_CLERIC=1";
    enterFirstMapFromNewGame(game);
    Character &character = pParty->pCharacters[0];
    ItemId axe = ITEM_NULL;
    ItemId bow = ITEM_NULL;
    for (ItemId id : pItemTable->items.indices()) {
        const ItemData &data = pItemTable->items[id];
        if (axe == ITEM_NULL && data.skill == SKILL_AXE && data.type == ITEM_TYPE_SINGLE_HANDED)
            axe = id;
        if (bow == ITEM_NULL && data.type == ITEM_TYPE_BOW)
            bow = id;
    }
    ASSERT_NE(axe, ITEM_NULL);
    ASSERT_NE(bow, ITEM_NULL);
    // Exercise the public dispatch, including the native class control, rather than the inherited MM7 routine.
    for (int classId : {0, 18, 19, 20}) {
        SCOPED_TRACE(classId);
        character.classType = static_cast<Class>(classId);
        character.inventory.clear();
        EXPECT_EQ(character.ReceiveSpecialAttackEffect(SPECIAL_ATTACK_BREAK_WEAPON, nullptr), 0);
        Item brokenBow(bow);
        brokenBow.SetBroken();
        ASSERT_TRUE(character.inventory.equip(ITEM_SLOT_BOW, brokenBow));
        EXPECT_EQ(character.ReceiveSpecialAttackEffect(SPECIAL_ATTACK_BREAK_WEAPON, nullptr), 0);
        ASSERT_TRUE(character.inventory.entry(ITEM_SLOT_BOW));
        EXPECT_TRUE(character.inventory.entry(ITEM_SLOT_BOW)->IsBroken());
        character.inventory.clear();
        ASSERT_TRUE(character.inventory.equip(ITEM_SLOT_MAIN_HAND, Item(axe)));
        for (int attempt = 0; attempt < 128 && !character.inventory.entry(ITEM_SLOT_MAIN_HAND)->IsBroken(); ++attempt)
            character.ReceiveSpecialAttackEffect(SPECIAL_ATTACK_BREAK_WEAPON, nullptr);
        EXPECT_TRUE(character.inventory.entry(ITEM_SLOT_MAIN_HAND)->IsBroken());
    }
}
