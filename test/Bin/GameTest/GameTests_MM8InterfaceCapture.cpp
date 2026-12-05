#include <algorithm>
#include <array>
#include <cstdlib>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/mm7_data.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Spells/CastSpellInfo.h"
#include "Engine/Tables/QuestTable.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/UIInventory.h"
#include "GUI/UI/UISaveLoad.h"
#include "GUI/UI/UISpell.h"

#include "Utility/Math/TrigLut.h"

static void createInterfaceCaster(EngineController &game) {
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (int face = 0; face < 30 && pParty->pCharacters[0].classType != CLASS_MM8_CLERIC; ++face) {
        game.pressGuiButton("PartyCreation_FaceNext");
        game.tick();
    }
    ASSERT_EQ(pParty->pCharacters[0].classType, CLASS_MM8_CLERIC);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_U, PlatformKey::KEY_I}) {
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
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

static void captureInterface(EngineController &game, const char *stem, std::string_view name) {
    const std::string path = fmt::format("{}-{}.png", stem, name);
    ASSERT_TRUE(isOffscreenCapturePath(path.c_str()));
    RgbaImage frame;
    if (name == "main-menu") {
        // A new session has no admitted MM8 character wire yet. Render the actual menu directly,
        // just as the main-menu loop does, without asking the in-game HUD to resolve characters.
        game.runGameRoutine([&] {
            ASSERT_EQ(GetCurrentMenuID(), MENU_MAIN);
            ASSERT_EQ(pGUIWindow_CurrentMenu, nullptr);
            // MainMenuState owns this registered window privately. CurrentMenu is reserved for in-game menus.
            const auto menu = std::ranges::find(lWindowList, WINDOW_MAIN_MENU, &GUIWindow::eWindowType);
            ASSERT_NE(menu, lWindowList.end());
            ASSERT_EQ(std::ranges::count(lWindowList, WINDOW_MAIN_MENU, &GUIWindow::eWindowType), 1);
            render->ClearTarget(Color(0, 0, 0));
            render->BeginScene2D();
            (*menu)->Update(); // No world/HUD drawing or Party/native-character access on the uncreated session.
            render->flushAndScale();
            frame = render->MakeFullScreenshot();
            for (Color &pixel : frame.pixels())
                pixel.a = 255;
        });
    } else {
        frame = drawOffscreenGameFrame(game, true);
    }
    ASSERT_EQ(frame.size(), Sizei(640, 480));
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    writeOffscreenCapture(path.c_str(), frame);
}

static void captureQuestPages(EngineController &game, const char *stem) {
    // Explicit learned journal state; navigation and close use the ordinary book inputs.
    game.runGameRoutine([] {
        for (QuestBit bit : pQuestTable.indices())
            if (!pQuestTable[bit].empty())
                pParty->_questBits.set(bit);
    });
    game.pressAndReleaseKey(PlatformKey::KEY_Q);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_BOOKS);
    ASSERT_NE(pGUIWindow_CurrentMenu, nullptr);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_QUEST_BOOK);
    ASSERT_NO_FATAL_FAILURE(captureInterface(game, stem, "quest-first"));
    game.pressGuiButton("QuestBook_NextPage");
    game.tick();
    ASSERT_NO_FATAL_FAILURE(captureInterface(game, stem, "quest-next"));
    game.hoverGuiButton("QuestBook_Close");
    game.tick();
    ASSERT_NO_FATAL_FAILURE(captureInterface(game, stem, "quest-close-hover"));
    game.pressGuiButton("QuestBook_Close");
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    // MM8 has no calendar page: its calendar key opens the native history book.
    game.pressAndReleaseKey(PlatformKey::KEY_T);
    game.tick();
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_JOURNAL_BOOK);
    ASSERT_NO_FATAL_FAILURE(captureInterface(game, stem, "calendar-key-history"));
    game.pressGuiButton("HistoryBook_Close");
    game.tick();
}

static std::vector<SavegameSlot> interfaceSaveSlots() {
    std::vector<SavegameSlot> slots;
    for (int i = 0; i < 13; ++i) {
        SavegameSlot slot;
        slot.fileName = fmt::format("capture-fixture-{:02}.mm8", i);
        slot.header = {fmt::format("Interface fixture {:02}", i), "out01.odm", pParty->GetPlayingTime()};
        slot.thumbnail = GraphicsImage::Create(RgbaImage::solid(Color(25 + i * 5, 65, 90), 220, 100));
        slots.push_back(std::move(slot));
    }
    return slots;
}

template<class Window>
class InterfaceSaveWindow : public Window {
 public:
    template<class... Args>
    explicit InterfaceSaveWindow(Args &&...args) : Window(std::forward<Args>(args)...) {
        this->_slots = interfaceSaveSlots();
        this->_selectedSlot = 0;
        this->_scrollPosition = 0;
    }

    [[nodiscard]] int scrollPosition() const { return this->_scrollPosition; }
};

static void captureSaveLoad(EngineController &game, const char *stem) {
    // MM8's production slot scanner requires an admitted on-disk profile, and deliberately ignores RAM ufs.
    // The preview refuses the menu request. These test-only subclasses then install declared presentation
    // records; subsequent row, scroll and cancel actions are real input. No save is written or loaded, and
    // these images are not profile admission or persistence evidence.
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_SaveGame");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_MENU);
    InterfaceSaveWindow<GUIWindow_Save> *saveWindow = nullptr;
    game.runGameRoutine([&] {
        current_screen_type = SCREEN_SAVEGAME;
        auto window = std::make_unique<InterfaceSaveWindow<GUIWindow_Save>>();
        saveWindow = window.get();
        pGUIWindow_CurrentMenu = std::move(window);
    });
    ASSERT_EQ(saveLoadMenu()->slots().size(), 13u);
    game.pressGuiButton("SaveMenu_Slot2");
    game.tick(2);
    ASSERT_EQ(saveLoadMenu()->selectedSlot().fileName, "capture-fixture-02.mm8");
    ASSERT_NO_FATAL_FAILURE(captureInterface(game, stem, "save-populated"));
    // Menu::MenuLoop handles queued actions after Present, where EngineController yields. A second tick
    // dispatches the first click before the next click can clear its still-pending GUI message.
    ASSERT_EQ(saveWindow->scrollPosition(), 0);
    game.pressGuiButton("SaveMenu_Down");
    game.tick(2);
    ASSERT_EQ(saveWindow->scrollPosition(), 1);
    ASSERT_EQ(saveLoadMenu()->selectedSlot().fileName, "capture-fixture-02.mm8");
    game.pressGuiButton("SaveMenu_Slot9");
    game.tick(2);
    ASSERT_EQ(saveLoadMenu()->selectedSlot().fileName, "capture-fixture-10.mm8");
    ASSERT_NO_FATAL_FAILURE(captureInterface(game, stem, "save-scrolled"));
    game.pressGuiButton("SaveMenu_Cancel");
    game.tick(3); // The pressed-state window queues Escape on its following draw.
    ASSERT_EQ(current_screen_type, SCREEN_MENU);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_LoadGame");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_MENU);
    InterfaceSaveWindow<GUIWindow_Load> *loadWindow = nullptr;
    game.runGameRoutine([&] {
        auto window = std::make_unique<InterfaceSaveWindow<GUIWindow_Load>>(true);
        loadWindow = window.get();
        pGUIWindow_CurrentMenu = std::move(window);
    });
    ASSERT_EQ(current_screen_type, SCREEN_LOADGAME);
    ASSERT_EQ(saveLoadMenu()->slots().size(), 13u);
    game.pressGuiButton("LoadMenu_Slot3");
    game.tick(2);
    ASSERT_EQ(saveLoadMenu()->selectedSlot().fileName, "capture-fixture-03.mm8");
    ASSERT_NO_FATAL_FAILURE(captureInterface(game, stem, "load-populated"));
    ASSERT_EQ(loadWindow->scrollPosition(), 0);
    game.pressGuiButton("LoadMenu_Down");
    game.tick(2);
    ASSERT_EQ(loadWindow->scrollPosition(), 1);
    ASSERT_EQ(saveLoadMenu()->selectedSlot().fileName, "capture-fixture-03.mm8");
    game.pressGuiButton("LoadMenu_Slot9");
    game.tick(2);
    ASSERT_EQ(saveLoadMenu()->selectedSlot().fileName, "capture-fixture-10.mm8");
    ASSERT_NO_FATAL_FAILURE(captureInterface(game, stem, "load-scrolled"));
    game.pressGuiButton("LoadMenu_Cancel");
    game.tick(3); // The pressed-state window queues Escape on its following draw.
    ASSERT_EQ(current_screen_type, SCREEN_MENU);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

static void openLearnedTargeting(EngineController &game, SpellId spell) {
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    ASSERT_FALSE(engine->config->debug.AllMagic.value());
    const Character &caster = pParty->pCharacters[0];
    ASSERT_TRUE(caster.CanAct());
    ASSERT_EQ(caster.timeToRecovery, 0_ticks);
    ASSERT_TRUE(caster.knowsSpell(spell));
    const Skill skill = skillForSpell(spell);
    ASSERT_TRUE(caster.getActualSkillValue(skill));
    ASSERT_LE(caster.getActualSkillValue(skill).mastery(), caster.maxSkillMastery(skill));
    const int mana = caster.mana;
    ASSERT_GT(mana, 0);
    game.castSpell(0, spell); // Real spellbook selection and confirmation, without bypassing native casting.
    // Confirmation deliberately queues CastSpellFromBook for the next frame, after the book has closed.
    game.tick();
    ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
    ASSERT_EQ(pGUIWindow_CastTargetedSpell->spellInfo()->uSpellID, spell);
    ASSERT_EQ(caster.mana, mana); // Opening a target prompt must not commit a cast or its recovery.
    ASSERT_EQ(caster.timeToRecovery, 0_ticks);
}

static void captureTargeting(EngineController &game, const char *stem) {
    game.runGameRoutine([] {
        // Five occupied, nonadjacent retained identities make the last portrait a meaningful target.
        const Character prototype = pParty->pCharacters[0];
        for (size_t roster : {size_t(7), size_t(12), size_t(28), size_t(49)})
            pParty->pCharacters.rosterAt(roster) = prototype;
        pParty->pCharacters.setActiveRosterIds(std::array<size_t, 5>{0, 7, 12, 28, 49});
        pParty->setActiveCharacterIndex(0);
        GameUI_LoadPlayerPortraitsAndVoices();
        for (Actor &actor : pActors)
            actor.aiState = Removed;
        Character &caster = pParty->pCharacters[0];
        caster.setSkillValue(SKILL_BODY, CombinedSkillValue::novice(5));
        caster.setSkillValue(SKILL_MIND, CombinedSkillValue::novice(5));
        caster.setSkillValue(SKILL_SPIRIT, CombinedSkillValue::novice(5));
        caster.setSpellKnown(SPELL_BODY_FIRST_AID);
        caster.setSpellKnown(SPELL_MIND_MIND_BLAST);
        caster.setSpellKnown(SPELL_SPIRIT_BLESS);
        caster.mana = 100;
        caster.timeToRecovery = 0_ticks;
    });
    const Vec3f forward(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    const int actor = game.spawnMonster(pParty->pos + forward * 450, static_cast<MonsterId>(4), SPAWN_DUMMY)->id;
    game.tick();
    game.pointMouseAtActor(actor);
    game.pressButton(BUTTON_RIGHT);
    game.tick();
    ASSERT_NO_FATAL_FAILURE(captureInterface(game, stem, "monster-help"));
    game.releaseButton(BUTTON_RIGHT);
    game.tick();
    ASSERT_NO_FATAL_FAILURE(openLearnedTargeting(game, SPELL_SPIRIT_BLESS));
    ASSERT_NE(dynamic_cast<TargetedSpellUI_Character *>(pGUIWindow_CastTargetedSpell.get()), nullptr);
    game.hoverGuiButton("CastSpell_Character5");
    game.tick();
    ASSERT_NO_FATAL_FAILURE(captureInterface(game, stem, "target-character-five"));
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
    ASSERT_NO_FATAL_FAILURE(openLearnedTargeting(game, SPELL_BODY_FIRST_AID));
    ASSERT_NE(dynamic_cast<TargetedSpellUI_ActorOrCharacter *>(pGUIWindow_CastTargetedSpell.get()), nullptr);
    game.hoverGuiButton("CastSpell_Character5");
    game.tick();
    ASSERT_NO_FATAL_FAILURE(captureInterface(game, stem, "target-actor-or-character"));
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
    ASSERT_NO_FATAL_FAILURE(openLearnedTargeting(game, SPELL_MIND_MIND_BLAST));
    ASSERT_NE(dynamic_cast<TargetedSpellUI_Actor *>(pGUIWindow_CastTargetedSpell.get()), nullptr);
    game.pointMouseAtActor(actor);
    ASSERT_NO_FATAL_FAILURE(captureInterface(game, stem, "target-actor"));
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
    game.runGameRoutine([] { mm8::setItemIdIntoNull(&pParty->pPickedItem, static_cast<ItemId>(358)); }); // Native Mind Blast scroll.
    game.pressAndReleaseButton(BUTTON_RIGHT, mm8HudPortraitPosition(0) + Pointi(31, 40));
    game.tick(2);
    ASSERT_NE(dynamic_cast<TargetedSpellUI_Actor *>(pGUIWindow_CastTargetedSpell.get()), nullptr);
    ASSERT_EQ(pGUIWindow_CastTargetedSpell->spellInfo()->uSpellID, SPELL_MIND_MIND_BLAST);
    game.pointMouseAtActor(actor);
    ASSERT_NO_FATAL_FAILURE(captureInterface(game, stem, "target-scroll"));
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
    ASSERT_EQ(pParty->pPickedItem.itemId, static_cast<ItemId>(358));
    game.runGameRoutine([] { pParty->pPickedItem.Reset(); });
    for (int item : {341, 303}) { // Native Telekinesis and Fire Aura scrolls exercise the two remaining target windows.
        game.runGameRoutine([item] { mm8::setItemIdIntoNull(&pParty->pPickedItem, static_cast<ItemId>(item)); });
        game.pressAndReleaseButton(BUTTON_RIGHT, mm8HudPortraitPosition(0) + Pointi(31, 40));
        game.tick(2);
        ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
        ASSERT_EQ(pGUIWindow_CastTargetedSpell->spellInfo()->uSpellID, mm8::spellForScroll(static_cast<ItemId>(item)));
        if (item == 341) {
            ASSERT_NE(dynamic_cast<TargetedSpellUI_Telekinesis *>(pGUIWindow_CastTargetedSpell.get()), nullptr);
            game.pointMouseAtActor(actor);
            ASSERT_NO_FATAL_FAILURE(captureInterface(game, stem, "target-telekinesis"));
        } else {
            ASSERT_NE(dynamic_cast<GUIWindow_Inventory_CastSpell *>(pGUIWindow_CastTargetedSpell.get()), nullptr);
            ASSERT_EQ(current_screen_type, SCREEN_CASTING);
            game.hoverGuiButton("CastSpell_Cancel");
            game.tick();
            ASSERT_NO_FATAL_FAILURE(captureInterface(game, stem, "target-inventory-scroll"));
        }
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
        ASSERT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
        ASSERT_EQ(pParty->pPickedItem.itemId, static_cast<ItemId>(item));
        game.runGameRoutine([] { pParty->pPickedItem.Reset(); });
    }
}

static void captureInventoryHelpAndIndoorMap(EngineController &game, const char *stem) {
    game.runGameRoutine([] {
        Character &hero = pParty->pCharacters[0];
        hero.inventory.clear();
        Item scroll;
        mm8::setItemIdIntoNull(&scroll, static_cast<ItemId>(358), std::to_underlying(ITEM_IDENTIFIED));
        ASSERT_TRUE(hero.inventory.tryAdd({0, 0}, scroll));
    });
    // An already-active member's digit opens the character window; only an inactive member needs selection.
    if (!pParty->hasActiveCharacter() || pParty->activeCharacterIndex() != 0) {
        game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
        game.tick();
    }
    ASSERT_TRUE(pParty->hasActiveCharacter());
    ASSERT_EQ(pParty->activeCharacterIndex(), 0);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    game.pressGuiButton("Game_Character1");
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_CHARACTERS);
    game.pressGuiButton("CharacterWindow_Inventory");
    game.tick();
    game.pressButton(BUTTON_RIGHT, {22, 48}); // Native first inventory cell, containing the declared scroll.
    game.tick();
    ASSERT_NO_FATAL_FAILURE(captureInterface(game, stem, "inventory-item-help"));
    game.releaseButton(BUTTON_RIGHT);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    // An explicit map fixture, as distinct from evidence that the campaign reached this dungeon.
    const MapId dungeon = pMapTable->GetMapInfo("d20.blv");
    ASSERT_NE(dungeon, MAP_INVALID);
    game.teleportTo(dungeon, Vec3f(0, 0, 1000), 0);
    game.goToGame();
    ASSERT_EQ(engine->_currentLoadedMapId, dungeon);
    game.pressAndReleaseKey(PlatformKey::KEY_M);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_BOOKS);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_MAPS_BOOK);
    ASSERT_NO_FATAL_FAILURE(captureInterface(game, stem, "map-indoor"));
    game.pressGuiButton("MapBook_ZoomIn");
    game.tick();
    ASSERT_NO_FATAL_FAILURE(captureInterface(game, stem, "map-indoor-zoomed"));
    game.pressGuiButton("MapBook_Close");
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

GAME_TEST(MM8InterfaceCapture, DISABLED_RemainingSurfaceMatrix) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM8);
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    ASSERT_FALSE(mm8::startupSessionProfile()); // Never read or replace an owner's installed saves for UI fixtures.
    const char *stem = std::getenv("MM8_INTERFACE_CAPTURE_STEM");
    ASSERT_NE(stem, nullptr);
    ASSERT_NO_FATAL_FAILURE(captureInterface(game, stem, "main-menu"));
    ASSERT_NO_FATAL_FAILURE(createInterfaceCaster(game));
    ASSERT_NO_FATAL_FAILURE(captureQuestPages(game, stem));
    ASSERT_NO_FATAL_FAILURE(captureSaveLoad(game, stem));
    ASSERT_NO_FATAL_FAILURE(captureTargeting(game, stem));
    ASSERT_NO_FATAL_FAILURE(captureInventoryHelpAndIndoorMap(game, stem));
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_MENU);
    game.pressGuiButton("GameMenu_Controls");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_OPTIONS);
    game.pressGuiButton("Controls_KeyBindings");
    game.tick(2);
    game.pressGuiButton("KeyBinding_Page2");
    game.tick(2);
    ASSERT_EQ(KeyboardPageNum, 2);
    game.pressGuiButton("KeyBinding_Page1");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_KEYBOARD_OPTIONS);
    ASSERT_EQ(KeyboardPageNum, 1);
    ASSERT_NO_FATAL_FAILURE(captureInterface(game, stem, "keys-page1"));
    game.pressGuiButton("KeyBinding_Controls");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_OPTIONS);
    game.pressGuiButton("Controls_Video");
    game.tick(2);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_VIDEO_OPTIONS);
    ASSERT_NO_FATAL_FAILURE(captureInterface(game, stem, "video-options"));
}
