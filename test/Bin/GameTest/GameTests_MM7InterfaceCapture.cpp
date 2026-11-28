#include <algorithm>
#include <array>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "Engine/Mods/MinotaurCleric.h"
#include "GUI/UI/UIGame.h"

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/AssetsManager.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/ItemEnums.h"
#include "Engine/Objects/ItemEnumFunctions.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Spells/SpellEnumFunctions.h"
#include "Engine/Tables/AutonoteTable.h"
#include "Engine/mm7_data.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/UICharacter.h"

#include "Library/Image/ImageFunctions.h"
#include "Library/Lod/LodReader.h"
#include "Library/LodFormats/LodFormats.h"

#include "Utility/String/Format.h"
#include "Utility/Streams/FileOutputStream.h"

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

static void captureMinotaurGear(EngineController &game) {
    requireCaptureSession();
    ASSERT_FALSE(::testing::Test::HasFatalFailure());
    const std::filesystem::path base(std::getenv("MM7_INTERFACE_CAPTURE_PATH"));
    const auto manifest = base.parent_path() / "gear.tsv";
    ASSERT_FALSE(std::filesystem::exists(manifest));
    FileOutputStream output(manifest.string());
    output.write("kind\tface\tid\tname\tfile\tpath\n");
    std::vector<ItemId> armor, weapons, cloaks, belts;
    for (ItemId id : pItemTable->items.indices()) {
        Item item(id);
        if (item.GetIconName().empty())
            continue;
        if (item.type() == ITEM_TYPE_ARMOUR)
            armor.push_back(id);
        else if (item.type() == ITEM_TYPE_CLOAK)
            cloaks.push_back(id);
        else if (item.type() == ITEM_TYPE_BELT)
            belts.push_back(id);
        else if (item.isWeapon() && (item.skill() == SKILL_MISC || item.skill() == SKILL_CLUB ||
                                    minotaur::masteryCap(CLASS_MINOTAUR_LORD, item.skill()) != MASTERY_NONE))
            weapons.push_back(id);
    }
    ASSERT_FALSE(armor.empty());
    ASSERT_FALSE(weapons.empty());
    auto equip = [&](Character &character, ItemId id, ItemSlot slot) {
        Item item(id);
        item.SetIdentified();
        pParty->setHoldingItem(item);
        game.pressAndReleaseButton(BUTTON_LEFT, {slot == ITEM_SLOT_OFF_HAND ? 590 : 550, 200});
        game.tick(2);
        ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL) << static_cast<int>(id);
        ASSERT_TRUE(character.inventory.entry(slot)) << static_cast<int>(id);
        ASSERT_EQ(character.inventory.entry(slot)->itemId, id);
    };
    for (int member = 0; member < 2; ++member) {
        Character &character = pParty->pCharacters[member];
        character.classType = CLASS_MINOTAUR_LORD;
        character.uLevel = 30;
        for (Skill skill : allVisibleSkills()) {
            const Mastery cap = minotaur::masteryCap(character.classType, skill);
            character.setSkillValue(skill, cap == MASTERY_NONE ? CombinedSkillValue() : CombinedSkillValue(10, cap));
        }
        game.goToGame();
        game.goToInventory(member);
        auto prepareItem = [&](ItemId id) {
            const bool evil = id == ITEM_RELIC_ETHRICS_STAFF || id == ITEM_RELIC_OLD_NICK || id == ITEM_RELIC_TWILIGHT;
            pParty->alignment = evil ? PartyAlignment_Evil : PartyAlignment_Good;
            pParty->_questBits.set(evil ? QBIT_DARK_PATH : QBIT_LIGHT_PATH);
            pParty->_questBits.reset(evil ? QBIT_LIGHT_PATH : QBIT_DARK_PATH);
            character.classType = evil ? CLASS_MINOTAUR_DARK_LORD : CLASS_MINOTAUR_LORD;
            if (!character.CanEquip_RaceAndAlignmentCheck(id)) {
                Item item(id);
                item.SetIdentified();
                output.write(fmt::format("unavailable\t{}\t{}\t{}\t\tNative race restriction\n",
                                         character.uCurrentFace, static_cast<int>(id), item.GetDisplayName()));
                return false;
            }
            return true;
        };
        auto sample = [&](std::string_view kind, ItemId id) {
            game.moveMouse(0, 0);
            game.tick();
            const std::string suffix = fmt::format("gear-{}-face{}-item{:03}", kind, character.uCurrentFace, static_cast<int>(id));
            captureInterface(game, suffix.c_str());
            Item item(id);
            item.SetIdentified();
            std::string name = item.GetDisplayName();
            for (char &c : name)
                if (c == '\t' || c == '\n' || c == '\r')
                    c = ' ';
            output.write(fmt::format("{}\t{}\t{}\t{}\t{}-{}.png\t{}\n", kind, character.uCurrentFace,
                                     static_cast<int>(id), name, base.stem().string(), suffix,
                                     pParty->alignment == PartyAlignment_Evil ? "Dark" : "Light"));
        };
        for (ItemId id : armor) {
            character.inventory.clear();
            if (!prepareItem(id))
                continue;
            if (id != ITEM_QUEST_WETSUIT)
                equip(character, ITEM_CRUDE_AXE, ITEM_SLOT_MAIN_HAND);
            equip(character, id, ITEM_SLOT_ARMOUR);
            ASSERT_FALSE(::testing::Test::HasFatalFailure());
            sample("armor", id);
        }
        for (const auto &[items, kind, slot] : std::array{
                 std::tuple{&cloaks, "cloak", ITEM_SLOT_CLOAK}, std::tuple{&belts, "belt", ITEM_SLOT_BELT}}) {
            for (ItemId id : *items) {
                if (!prepareItem(id))
                    continue;
                character.inventory.clear();
                equip(character, ITEM_CHAIN_MAIL, ITEM_SLOT_ARMOUR);
                equip(character, ITEM_CRUDE_AXE, ITEM_SLOT_MAIN_HAND);
                equip(character, id, slot);
                ASSERT_FALSE(::testing::Test::HasFatalFailure());
                sample(kind, id);
            }
        }
        for (ItemId id : weapons) {
            if (!prepareItem(id))
                continue;
            character.inventory.clear();
            equip(character, ITEM_CHAIN_MAIL, ITEM_SLOT_ARMOUR);
            const Item item(id);
            equip(character, id, item.type() == ITEM_TYPE_BOW ? ITEM_SLOT_BOW : ITEM_SLOT_MAIN_HAND);
            ASSERT_FALSE(::testing::Test::HasFatalFailure());
            sample("weapon", id);
        }
        for (ItemId main : {ITEM_CRUDE_AXE, ITEM_CRUDE_SPEAR, ITEM_CRUDE_LONGSWORD}) {
            prepareItem(main);
            character.inventory.clear();
            equip(character, ITEM_CHAIN_MAIL, ITEM_SLOT_ARMOUR);
            equip(character, main, ITEM_SLOT_MAIN_HAND);
            equip(character, ITEM_DAGGER, ITEM_SLOT_OFF_HAND);
            ASSERT_FALSE(::testing::Test::HasFatalFailure());
            sample("dual", main);
        }
    }
    output.close();
}

GAME_TEST(MM7InterfaceCapture, DISABLED_CharacterScreens) {
    requireCaptureSession();
    ASSERT_FALSE(::testing::Test::HasFatalFailure());
    game.startNewGame();
    engine->config->debug.NoActors.setValue(true);
    Character &character = pParty->pCharacters[0];
    const bool minotaurs = std::getenv("MM7_INTERFACE_MINOTAURS") != nullptr;
    character.ChangeClass(minotaurs ? CLASS_MINOTAUR_CLERIC : CLASS_KNIGHT);
    if (minotaurs) {
        ASSERT_TRUE(minotaur::ready(GameTitle::MM7));
        pParty->pCharacters[1].ChangeClass(CLASS_MINOTAUR_CLERIC);
        pParty->pCharacters[1].inventory.clear();
        pParty->pCharacters[1].uCurrentFace = 26;
        pParty->pCharacters[1].uVoiceID = 1;
        game.runGameRoutine([] { GameUI_LoadPlayerPortraitsAndVoices(); });
        const std::filesystem::path base(std::getenv("MM7_INTERFACE_CAPTURE_PATH"));
        for (const auto &[name, suffix] : std::array{std::pair{"pc01-01", "native"},
                                                    std::pair{"mm8-minotaur/pc21-01", "minotaur"}}) {
            const auto path = base.parent_path() / fmt::format("source-portrait-{}.png", suffix);
            writeOffscreenCapture(path.c_str(), assets->getIcon(name)->rgba());
        }
        const LodReader borrowed(std::getenv("ENROTH_MM7_MINOTAUR_ICONS"));
        LodImage raw = lod::decodeImage(borrowed.read("pc21-01"));
        raw.palette.colors[0] = Color();
        const auto rawPath = base.parent_path() / "source-portrait-raw.png";
        writeOffscreenCapture(rawPath.c_str(), makeRgbaImage(raw.image, raw.palette));
        captureInterface(game, "minotaur-hud");
    }
    character.inventory.clear();
    for (Skill skill : minotaurs ? std::array{SKILL_AXE, SKILL_BODY, SKILL_LEATHER} :
                                  std::array{SKILL_SWORD, SKILL_SHIELD, SKILL_LEATHER})
        character.setSkillValue(skill, CombinedSkillValue(1, MASTERY_NOVICE));
    for (const auto &[slot, item] : std::array{std::pair{ITEM_SLOT_MAIN_HAND, ITEM_CRUDE_LONGSWORD},
                                             std::pair{ITEM_SLOT_OFF_HAND, ITEM_GOBLIN_SHIELD},
                                             std::pair{ITEM_SLOT_ARMOUR, ITEM_LEATHER_ARMOR},
                                             std::pair{ITEM_SLOT_CLOAK, ITEM_LEATHER_CLOAK},
                                             std::pair{ITEM_SLOT_BOOTS, ITEM_LEATHER_BOOTS},
                                             std::pair{ITEM_SLOT_RING1, ITEM_BRASS_RING}})
        if (!minotaurs || (slot != ITEM_SLOT_OFF_HAND && slot != ITEM_SLOT_BOOTS)) {
            Item equipped(minotaurs && slot == ITEM_SLOT_MAIN_HAND ? ITEM_CRUDE_AXE : item);
            if (minotaurs)
                equipped.SetIdentified();
            ASSERT_TRUE(character.inventory.equip(slot, equipped));
        }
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
    if (minotaurs)
        ASSERT_TRUE(character.inventory.equip(ITEM_SLOT_GAUNTLETS, Item(ITEM_ARTIFACT_FORGE_GAUNTLETS)));
    game.pressAndReleaseButton(BUTTON_LEFT, {615, 315});
    game.tick(2);
    expectCharacterTab(WINDOW_CHARACTER_INVENTORY);
    ASSERT_TRUE(ringscreenactive());
    captureInterface(game, "inventory-rings");
    if (minotaurs) {
        if (ringscreenactive()) {
            game.pressAndReleaseButton(BUTTON_LEFT, {615, 315});
            game.tick(2);
        }
        game.goToGame();
        game.goToInventory(1);
        captureInterface(game, "minotaur-second");
        if (std::getenv("MM7_INTERFACE_GEAR")) {
            if (ringscreenactive()) {
                game.pressAndReleaseButton(BUTTON_LEFT, {615, 315});
                game.tick(2);
            }
            captureMinotaurGear(game);
            ASSERT_FALSE(::testing::Test::HasFatalFailure());
        }
        game.goToMainMenu();
        game.pressGuiButton("MainMenu_NewGame");
        game.tick(2);
        game.pressGuiButton("PartyCreation_Class56");
        game.tick(2);
        game.pressGuiButton("PartyCreation_Class0"); // Show the race with an ordinary class beside the hybrid.
        game.tick(2);
        game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_2);
        game.tick();
        game.pressGuiButton("PartyCreation_Class56");
        game.tick();
        game.pressAndReleaseButton(BUTTON_LEFT, {237, 38});
        game.tick();
        captureInterface(game, "minotaur-creation");
    }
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
