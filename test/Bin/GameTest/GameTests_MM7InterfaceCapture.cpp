#include <algorithm>
#include <array>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <tuple>
#include <utility>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/ItemEnums.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Spells/SpellEnumFunctions.h"
#include "Engine/Tables/AutonoteTable.h"
#include "Engine/mm7_data.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/UICharacter.h"

#include "Utility/String/Format.h"

#include "OffscreenCaptureForTest.h"

namespace {

void requireCaptureSession() {
    const char *path = std::getenv("MM7_INTERFACE_CAPTURE_PATH");
    ASSERT_NE(path, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(path));
    namespace fs = std::filesystem;
    const fs::path destination(path);
    const fs::path parent = destination.parent_path();
    ASSERT_EQ(fs::canonical(parent), parent);
    ASSERT_EQ(parent.parent_path(), fs::path("/private/tmp"));
    ASSERT_TRUE(parent.filename().string().starts_with("mm7-interface-capture-"));
    ASSERT_FALSE(fs::is_symlink(fs::symlink_status(parent)));
    ASSERT_EQ(fs::status(parent).permissions() & fs::perms::mask, fs::perms::owner_all);
    ASSERT_FALSE(fs::exists(destination));
    ASSERT_FALSE(fs::is_symlink(fs::symlink_status(destination)));
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM7);
    ASSERT_EQ(ufs->displayPath(""), "ramfs://");
    ASSERT_NE(window->nativeHandle(), nullptr);
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_FALSE(window->isMouseRelative());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
}

// Unlike drawOffscreenGameFrame, this must not repair the interface's screen or game state.
void captureInterface(EngineController &game, const char *suffix) {
    requireCaptureSession();
    ASSERT_FALSE(::testing::Test::HasFatalFailure());
    const char *base = std::getenv("MM7_INTERFACE_CAPTURE_PATH");
    const std::string path = std::string(base, std::string(base).size() - 4) + "-" + suffix + ".png";
    ASSERT_TRUE(isOffscreenCapturePath(path.c_str()));
    ASSERT_FALSE(std::filesystem::exists(path));
    ASSERT_FALSE(std::filesystem::is_symlink(std::filesystem::symlink_status(path)));
    const ScreenType screen = current_screen_type;
    const GameState state = uGameState;
    GUIWindow *const menu = pGUIWindow_CurrentMenu.get();
    RgbaImage frame;
    game.runGameRoutine([&frame] {
        render->ClearTarget(Color(0, 0, 0));
        engine->drawWorld();
        engine->drawHUD(); // Includes GUI_UpdateWindows, exactly as in the regular frame.
        render->flushAndScale();
        engine->drawOverlay();
        frame = render->MakeFullScreenshot(); // No swap or presentation.
        for (Color &pixel : frame.pixels())
            pixel.a = 255;
    });
    ASSERT_EQ(current_screen_type, screen);
    ASSERT_EQ(uGameState, state);
    ASSERT_EQ(pGUIWindow_CurrentMenu.get(), menu);
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_FALSE(window->isMouseRelative());
    ASSERT_EQ(frame.size(), Sizei(640, 480));
    ASSERT_GT(std::ranges::count_if(frame.pixels(), [first = frame[0][0]](Color pixel) { return pixel != first; }), 10000);
    writeOffscreenCapture(path.c_str(), frame);
    fmt::print("interface capture: {}\n", suffix);
}

void expectCharacterTab(WindowType tab) {
    ASSERT_EQ(current_screen_type, SCREEN_CHARACTERS);
    ASSERT_NE(pGUIWindow_CurrentMenu, nullptr);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_CHARACTER_RECORD);
    ASSERT_EQ(current_character_screen_window, tab);
}

void captureBook(EngineController &game, PlatformKey key, WindowType type, const char *suffix) {
    game.goToGame();
    game.pressAndReleaseKey(key);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_BOOKS);
    ASSERT_NE(pGUIWindow_CurrentMenu, nullptr);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, type);
    captureInterface(game, suffix);
}

void prepareCaster(Character &character, Class classType) {
    character.classType = classType;
    character.bHaveSpell.fill(false);
    for (Skill skill : allMagicSkills())
        character.setSkillValue(skill, CombinedSkillValue());
    for (MagicSchool school : allMagicSchools()) {
        const Skill skill = skillForMagicSchool(school);
        const Mastery cap = skillMaxMasteryPerClass[classType][skill];
        if (cap == MASTERY_NONE)
            continue;
        character.setSkillValue(skill, CombinedSkillValue(10, cap));
        for (SpellId spell : spellsForMagicSchool(school))
            character.bHaveSpell[spell] = spellIndexInMagicSchool(spell) < spellCountForMastery(cap);
    }
}

}  // namespace

GAME_TEST(MM7InterfaceCapture, DISABLED_CharacterScreens) {
    requireCaptureSession();
    ASSERT_FALSE(::testing::Test::HasFatalFailure());
    game.startNewGame();
    engine->config->debug.NoActors.setValue(true);
    Character &character = pParty->pCharacters[0];
    character.classType = CLASS_KNIGHT;
    character.inventory.clear();
    for (Skill skill : {SKILL_SWORD, SKILL_SHIELD, SKILL_LEATHER})
        character.setSkillValue(skill, CombinedSkillValue(1, MASTERY_NOVICE));
    for (const auto &[slot, item] : std::array{std::pair{ITEM_SLOT_MAIN_HAND, ITEM_CRUDE_LONGSWORD},
                                             std::pair{ITEM_SLOT_OFF_HAND, ITEM_GOBLIN_SHIELD},
                                             std::pair{ITEM_SLOT_ARMOUR, ITEM_LEATHER_ARMOR},
                                             std::pair{ITEM_SLOT_CLOAK, ITEM_LEATHER_CLOAK},
                                             std::pair{ITEM_SLOT_BOOTS, ITEM_LEATHER_BOOTS},
                                             std::pair{ITEM_SLOT_RING1, ITEM_BRASS_RING}})
        ASSERT_TRUE(character.inventory.equip(slot, Item(item)));
    for (ItemId item : {ITEM_DAGGER, ITEM_CRUDE_AXE, ITEM_CRUDE_SPEAR})
        ASSERT_TRUE(character.inventory.add(Item(item)));
    character._achievedAwardsBits.set(AWARD_HARMONDALE_CASTLE_CLEARED);
    game.goToInventory(0);
    for (const auto &[key, tab, suffix] : std::array{
             std::tuple{engine->config->keybindings.Stats.value(), WINDOW_CHARACTER_STATS, "stats"},
             std::tuple{engine->config->keybindings.Skills.value(), WINDOW_CHARACTER_SKILLS, "skills"},
             std::tuple{engine->config->keybindings.Awards.value(), WINDOW_CHARACTER_AWARDS, "awards"},
             std::tuple{engine->config->keybindings.Inventory.value(), WINDOW_CHARACTER_INVENTORY, "inventory"}}) {
        game.pressAndReleaseKey(key);
        game.tick(2);
        expectCharacterTab(tab);
        ASSERT_FALSE(::testing::Test::HasFatalFailure());
        captureInterface(game, suffix);
        ASSERT_FALSE(::testing::Test::HasFatalFailure());
    }
    ASSERT_FALSE(ringscreenactive());
    game.pressAndReleaseButton(BUTTON_LEFT, {615, 315});
    game.tick(2);
    expectCharacterTab(WINDOW_CHARACTER_INVENTORY);
    ASSERT_TRUE(ringscreenactive());
    captureInterface(game, "inventory-rings");
}

GAME_TEST(MM7InterfaceCapture, DISABLED_BooksAndSpellbook) {
    requireCaptureSession();
    ASSERT_FALSE(::testing::Test::HasFatalFailure());
    game.startNewGame();
    engine->config->debug.NoActors.setValue(true);
    ASSERT_FALSE(pAutonoteTxt[1].pText.empty());
    pParty->pCharacters[0].giveAutonote(1); // Existing title data, without copying its text into the test.
    pParty->PartyTimes.HistoryEventTimes[0] = pParty->GetPlayingTime();
    ASSERT_TRUE(pParty->PartyTimes.HistoryEventTimes[0].isValid());
    for (const auto &[key, type, suffix] : std::array{
             std::tuple{engine->config->keybindings.Quest.value(), WINDOW_QUEST_BOOK, "quests"},
             std::tuple{engine->config->keybindings.AutoNotes.value(), WINDOW_AUTONOTES_BOOK, "autonotes"},
             std::tuple{engine->config->keybindings.History.value(), WINDOW_JOURNAL_BOOK, "journal"},
             std::tuple{engine->config->keybindings.TimeCalendar.value(), WINDOW_CALENDAR_BOOK, "calendar"},
             std::tuple{engine->config->keybindings.MapBook.value(), WINDOW_MAPS_BOOK, "map-outdoor"}}) {
        captureBook(game, key, type, suffix);
        ASSERT_FALSE(::testing::Test::HasFatalFailure());
    }
    game.goToGame();
    game.teleportTo(MAP_TEMPLE_OF_THE_MOON, Vec3f(-1208, -4225, 366), 90);
    game.tick(2);
    ASSERT_EQ(engine->_currentLoadedMapId, MAP_TEMPLE_OF_THE_MOON);
    ASSERT_EQ(uCurrentlyLoadedLevelType, LEVEL_INDOOR);
    captureBook(game, engine->config->keybindings.MapBook.value(), WINDOW_MAPS_BOOK, "map-indoor");
    ASSERT_FALSE(::testing::Test::HasFatalFailure());

    // Two legal promoted casters cover all nine school backgrounds without AllMagic or invalid class skills.
    prepareCaster(pParty->pCharacters[0], CLASS_ARCHAMGE);
    prepareCaster(pParty->pCharacters[1], CLASS_PRIEST_OF_MOON);
    pParty->pCharacters[0].lastOpenedSpellbookPage = MAGIC_SCHOOL_FIRE;
    pParty->pCharacters[1].lastOpenedSpellbookPage = MAGIC_SCHOOL_SPIRIT;
    for (MagicSchool school : allMagicSchools()) {
        const int caster = school <= MAGIC_SCHOOL_EARTH || school == MAGIC_SCHOOL_LIGHT ? 0 : 1;
        game.goToGame();
        if (pParty->activeCharacterIndex() != caster) {
            game.pressAndReleaseKey(caster == 0 ? PlatformKey::KEY_DIGIT_1 : PlatformKey::KEY_DIGIT_2);
            game.tick();
        }
        ASSERT_EQ(pParty->activeCharacterIndex(), caster);
        ASSERT_TRUE(pParty->activeCharacter().getActualSkillValue(skillForMagicSchool(school)));
        game.pressAndReleaseKey(engine->config->keybindings.Cast.value());
        game.tick(2);
        ASSERT_EQ(current_screen_type, SCREEN_SPELL_BOOK);
        ASSERT_NE(pGUIWindow_CurrentMenu, nullptr);
        ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_SPELL_BOOK);
        game.pressGuiButton(fmt::format("SpellBook_School{}", std::to_underlying(school)));
        game.tick(2);
        ASSERT_EQ(pParty->activeCharacter().lastOpenedSpellbookPage, school);
        const std::string suffix = fmt::format("spellbook-school-{}", std::to_underlying(school));
        captureInterface(game, suffix.c_str());
        ASSERT_FALSE(::testing::Test::HasFatalFailure());
    }
}
