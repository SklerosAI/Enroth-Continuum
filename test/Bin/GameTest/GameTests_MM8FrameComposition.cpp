#include <algorithm>
#include <array>
#include <cstdlib>
#include <ranges>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ClassPackTestHelpers.h"
#include "MM8DungeonFaceTestHelpers.h"
#include "MM8FortuneTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Engine/AssetsManager.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Interaction.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8PcNames.h"
#include "Engine/MM8/MM8Roster.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/NPCTable.h"
#include "Engine/Tables/QuestTable.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIFont.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/Houses/Shops.h"
#include "GUI/UI/UISaveLoad.h"

#include "Utility/String/Ascii.h"
#include "Utility/String/Transformations.h"
#include "Utility/ScopeGuard.h"

static constexpr Recti nativeCanvas(0, 0, 640, 480);
static constexpr Recti nativeQuestPaper(90, 90, 360, 300);
static constexpr Recti nativeHouseOptions(484, 138, 144, 230);
static constexpr Recti nativeStatusField(11, 369, 450, 17);

/**
 * Control pairs whose hit areas MM8-Rel.exe overlaps too. The 64x64 right buff panel (576,0) sits over the full-width
 * 3D view. butn3u is 60 pixels wide at 470 and butn4u starts at 525 (0x4C9D3C). The map book buttons in column 483
 * hit through 483 plus their art width, which reaches the book tabs at 556 (0x4CE92E, 0x4CF3F9, inclusive test 0x4C3980).
 */
static constexpr std::array<std::pair<std::string_view, std::string_view>, 6> nativeOverlaps = {{
    {"Game_CastSpell", "Game_Viewport"}, {"Game_QuickReference", "Game_Options"},
    {"MM8Book_Maps", "MapBook_ZoomOut"}, {"MM8Book_Quests", "MapBook_ZoomOut"},
    {"MM8Book_Quests", "MapBook_WorldMap"}, {"MM8Book_History", "MapBook_WorldMap"}
}};

struct FrameControl {
    std::string id;
    Recti rect;

    bool operator==(const FrameControl &) const = default;
};

static std::vector<FrameControl> frameControls() {
    std::vector<FrameControl> result;
    const GUIWindow *owner = pGUIWindow_CurrentMenu.get();
    if (current_screen_type == SCREEN_GAME)
        owner = pPrimaryWindow.get();
    if (current_screen_type == SCREEN_HOUSE)
        owner = pDialogueWindow.get();
    if (!owner)
        return result;
    for (const GUIButton *button : owner->vButtons) {
        // The map note canvas and key-only hot spots cover other UI without being drawn controls.
        if (button->rect.w <= 1 || button->rect.h <= 1 || button->id == "MapBook_NotesCanvas")
            continue;
        if (!button->id.empty() || !button->vTextures.empty() || button->uButtonType == BUTTON_TYPE_SKILLS)
            result.push_back({button->id.empty() ? fmt::format("{} {}", toString(button->msg), button->msg_param) : button->id, button->rect});
    }
    if (current_screen_type == SCREEN_HOUSE && !std::ranges::contains(result, "House_Exit", &FrameControl::id)) {
        for (const GUIButton *button : window_SpeakInHouse->vButtons)
            if (button->id == "House_Exit")
                result.push_back({button->id, button->rect});
    }
    return result;
}

class CompositionCapture {
 public:
    explicit CompositionCapture(CommonTapeRecorder &tapes)
        : _text(tapes.textBounds()), _quads(tapes.hudQuads()), _screen(tapes.screen()),
          _controls(tapes.custom(frameControls)) {
        (void)tapes.custom([this] {
            if (_readFrame) {
                _frame = render->MakeFullScreenshot();
                _readFrame = false;
            }
            return _frame.size();
        });
    }

    void begin(TestController &test, EngineController &game) {
        ASSERT_EQ(engine->gameTitle(), GameTitle::MM8);
        ASSERT_NE(window->nativeHandle(), nullptr);
        ASSERT_FALSE(window->isVisible());
        ASSERT_FALSE(window->grabsMouse());
        ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
        const char *path = std::getenv("MM8_SYSTEMS_CAPTURE_PATH");
        ASSERT_NE(path, nullptr);
        ASSERT_TRUE(isOffscreenCapturePath(path));
        _path = path;
        test.startTaping();
        game.tick();
    }

    void take(EngineController &game, ScreenType screen, std::string_view suffix, DrawnQuad anchor, size_t minimumControls, bool expectsText = true) {
        SCOPED_TRACE(suffix);
        _readFrame = true;
        game.tick(); // Read the ordinary composed frame at the same swap that samples the tapes.
        ASSERT_FALSE(_readFrame);
        ASSERT_EQ(_screen.back(), screen);
        ASSERT_EQ(_frame.size(), nativeCanvas.size());
        ASSERT_FALSE(window->isVisible());
        ASSERT_FALSE(window->grabsMouse());
        expectQuad(anchor);
        EXPECT_TRUE(std::ranges::any_of(_frame.pixels(), [first = _frame[0][0]](Color pixel) {
            return pixel.r != first.r || pixel.g != first.g || pixel.b != first.b;
        }));
        for (Color &pixel : _frame.pixels())
            pixel.a = 255;
        const std::string path = suffix.empty() ? _path : _path.substr(0, _path.size() - 4) + "-" + std::string(suffix) + ".png";
        ASSERT_TRUE(isOffscreenCapturePath(path.c_str()));
        writeOffscreenCapture(path.c_str(), _frame);

        if (expectsText)
            EXPECT_FALSE(_text.back().empty());
        for (const DrawnTextBounds &entry : _text.back()) {
            Recti clip = nativeCanvas & entry.frame;
            if (screen == SCREEN_BOOKS && entry.frame.x == 90 && entry.frame.w == 360)
                clip &= nativeQuestPaper;
            if (screen == SCREEN_HOUSE && entry.frame.x == 484 && entry.frame.w == 144 && entry.bounds.y >= 138)
                clip &= nativeHouseOptions;
            if (entry.bounds.y == nativeStatusField.y && (screen == SCREEN_GAME || screen == SCREEN_HOUSE || screen == SCREEN_CHARACTERS))
                clip &= nativeStatusField;
            EXPECT_TRUE(clip.contains(entry.bounds)) << fmt::format("glyph box {},{} {}x{} outside {},{} {}x{}",
                entry.bounds.x, entry.bounds.y, entry.bounds.w, entry.bounds.h, clip.x, clip.y, clip.w, clip.h);
        }
        const auto &controls = _controls.back();
        EXPECT_GE(controls.size(), minimumControls);
        for (size_t i = 0; i < controls.size(); ++i) {
            EXPECT_TRUE(nativeCanvas.contains(controls[i].rect)) << controls[i].id;
            for (size_t j = i + 1; j < controls.size(); ++j)
                if (!std::ranges::contains(nativeOverlaps, std::pair<std::string_view, std::string_view>(controls[i].id, controls[j].id)) &&
                    !std::ranges::contains(nativeOverlaps, std::pair<std::string_view, std::string_view>(controls[j].id, controls[i].id)))
                    EXPECT_FALSE(controls[i].rect.intersects(controls[j].rect)) << controls[i].id << " and " << controls[j].id;
        }
    }

    void expectQuad(const DrawnQuad &anchor) {
        EXPECT_TRUE(_quads.back().contains([&](const DrawnQuad &quad) {
            return ascii::noCaseEquals(quad.texture, anchor.texture) && quad.position == anchor.position;
        })) << anchor.texture;
    }

 private:
    TestMultiTape<DrawnTextBounds> _text;
    TestMultiTape<DrawnQuad> _quads;
    TestTape<ScreenType> _screen;
    TestTape<std::vector<FrameControl>> _controls;
    std::string _path;
    bool _readFrame = false;
    RgbaImage _frame;
};

static void enterHouseNpc(EngineController &game, std::string_view map, HouseId house, int npcId = 0) {
    ASSERT_NO_FATAL_FAILURE(pack_test::enterOutdoorHouse(game, map, house));
    if (currentHouseNpc == -1) {
        const auto npc = std::ranges::find_if(houseNpcs, [=](const HouseNpcDesc &entry) {
            return npcId ? entry.npc == &pNPCStats->pNPCData[npcId] : entry.type == HOUSE_PROPRIETOR;
        });
        ASSERT_NE(npc, houseNpcs.end());
        game.pressGuiButton(fmt::format("House_Npc{}", npc - houseNpcs.begin()));
        game.tick();
    }
    ASSERT_GE(currentHouseNpc, 0);
    if (npcId)
        ASSERT_EQ(houseNpcs[currentHouseNpc].npc, &pNPCStats->pNPCData[npcId]);
}

GAME_TEST(MM8FrameComposition, DISABLED_CaptureHud) {
    // The full outdoor frame includes the top bar, portrait panel and minimap.
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    CompositionCapture capture(tapes);
    ASSERT_NO_FATAL_FAILURE(capture.begin(test, game));
    game.hoverGuiButton("Game_Options");
    ASSERT_NO_FATAL_FAILURE(capture.take(game, SCREEN_GAME, "", {"basebar", {0, 367}}, 8));
    capture.expectQuad({"topbar", {0, 0}});
    capture.expectQuad({"mapframe", {482, 367}});
}

GAME_TEST(MM8FrameComposition, DISABLED_CaptureCharacterScreens) {
    // The four tabs keep their content clear of the localized footer controls.
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    CompositionCapture capture(tapes);
    ASSERT_NO_FATAL_FAILURE(capture.begin(test, game));
    game.goToInventory(0);
    for (const auto &[tab, texture] : std::array{
             std::pair{"Stats", "fr_stats"}, std::pair{"Skills", "fr_skill"},
             std::pair{"Inventory", "fr_inven"}, std::pair{"Awards", "fr_award"}}) {
        game.pressGuiButton(fmt::format("CharacterWindow_{}", tab));
        capture.take(game, SCREEN_CHARACTERS, ascii::toLower(tab), {texture, {0, 23}}, 5, std::string_view(tab) != "Inventory");
    }
}

GAME_TEST(MM8FrameComposition, DISABLED_CaptureHouseDialogue) {
    // The Ravenshore resident draws the portrait, name and native topic options in the dialogue panel.
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    CompositionCapture capture(tapes);
    ASSERT_NO_FATAL_FAILURE(capture.begin(test, game));
    engine->config->debug.NoVideo.setValue(false); // The house movie fills the view left of the dialogue panel.
    ASSERT_NO_FATAL_FAILURE(enterHouseNpc(game, "out02.odm", static_cast<HouseId>(274), 293));
    capture.take(game, SCREEN_HOUSE, "", {"ib-mb-a", {468, 0}}, 2);
}

GAME_TEST(MM8FrameComposition, DISABLED_CaptureShop) {
    // The weapons merchant's option panel and stock shelf both leave the exit available.
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    CompositionCapture capture(tapes);
    ASSERT_NO_FATAL_FAILURE(capture.begin(test, game));
    engine->config->debug.NoVideo.setValue(false); // The house movie fills the view left of the dialogue panel.
    ASSERT_NO_FATAL_FAILURE(enterHouseNpc(game, "out01.odm", static_cast<HouseId>(1)));
    ASSERT_NO_FATAL_FAILURE(capture.take(game, SCREEN_HOUSE, "options", {"ib-mb-a", {468, 0}}, 4));
    game.pressGuiButton("HouseDialogue_Option0");
    game.tick();
    ASSERT_EQ(window_SpeakInHouse->currentDialogue(), DIALOGUE_SHOP_BUY_STANDARD);
    capture.take(game, SCREEN_HOUSE, "shelf", {"wepntabl", {8, 23}}, 1);
}

GAME_TEST(MM8FrameComposition, DISABLED_CaptureSpellbook) {
    // A known Spirit spell, its school tab, and the ready-spell and close controls share the native page.
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game, CLASS_MM8_CLERIC));
    auto &hero = pParty->activeCharacter();
    hero.setSkillValue(SKILL_SPIRIT, CombinedSkillValue(1, MASTERY_NOVICE));
    hero.setSpellKnown(SPELL_SPIRIT_DETECT_LIFE);
    hero.mm8SpellbookPage = 4;
    CompositionCapture capture(tapes);
    ASSERT_NO_FATAL_FAILURE(capture.begin(test, game));
    game.pressAndReleaseKey(PlatformKey::KEY_C);
    game.tick();
    game.hoverGuiButton("SpellBook_Spell0");
    ASSERT_NO_FATAL_FAILURE(capture.take(game, SCREEN_SPELL_BOOK, "page", {"sbs000", {0, 0}}, 4, false));
    capture.expectQuad({"sbs01a", {327, 37}});
    game.pressButton(BUTTON_RIGHT, {389, 97});
    ASSERT_NO_FATAL_FAILURE(capture.take(game, SCREEN_SPELL_BOOK, "help", {"sbs000", {0, 0}}, 4));
    game.releaseButton(BUTTON_RIGHT);
}

GAME_TEST(MM8FrameComposition, DISABLED_CaptureMap) {
    // The local map keeps its book tabs, zoom controls and compass controls on the frame.
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    CompositionCapture capture(tapes);
    ASSERT_NO_FATAL_FAILURE(capture.begin(test, game));
    game.pressAndReleaseKey(PlatformKey::KEY_M);
    game.tick();
    game.hoverGuiButton("MapBook_ZoomIn");
    capture.take(game, SCREEN_BOOKS, "", {"irb-1", {0, 0}}, 11);
}

GAME_TEST(MM8FrameComposition, DISABLED_CaptureQuestBook) {
    // Populated first and next quest pages keep glyphs inside the paper and controls outside one another.
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    for (QuestBit bit : pQuestTable.indices())
        if (!pQuestTable[bit].empty())
            pParty->_questBits.set(bit); // Declared journal visibility.
    CompositionCapture capture(tapes);
    ASSERT_NO_FATAL_FAILURE(capture.begin(test, game));
    game.pressAndReleaseKey(PlatformKey::KEY_Q);
    ASSERT_NO_FATAL_FAILURE(capture.take(game, SCREEN_BOOKS, "first", {"irb-2", {0, 0}}, 7));
    game.pressGuiButton("QuestBook_NextPage");
    capture.take(game, SCREEN_BOOKS, "next", {"irb-2", {0, 0}}, 7);
}

GAME_TEST(MM8FrameComposition, DISABLED_CaptureSaveLoad) {
    // Save and Load show the selected ordinary save and its thumbnail inside the native panels.
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true));
    CompositionCapture capture(tapes);
    ASSERT_NO_FATAL_FAILURE(capture.begin(test, game));
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    for (bool saving : {true, false}) {
        const auto prefix = saving ? "SaveMenu" : "LoadMenu";
        game.pressGuiButton(saving ? "GameMenu_SaveGame" : "GameMenu_LoadGame");
        game.tick(3); // The menu dispatches clicks after presenting the current frame.
        const auto &slots = saveLoadMenu()->slots();
        const auto found = std::ranges::find(slots, "save000.mm8", &SavegameSlot::fileName);
        ASSERT_NE(found, slots.end());
        ASSERT_NE(found->thumbnail, nullptr);
        game.pressGuiButton(fmt::format("{}_Slot{}", prefix, found - slots.begin()));
        game.tick(2);
        ASSERT_NO_FATAL_FAILURE(capture.take(game, saving ? SCREEN_SAVEGAME : SCREEN_LOADGAME, saving ? "save" : "load", {"lsave640", {0, 0}}, 15));
        capture.expectQuad({"", {324, 200}});
        game.pressGuiButton(fmt::format("{}_Cancel", prefix));
        game.tick(3); // The pressed-state control queues Escape on its next draw.
    }
}

GAME_TEST(MM8FrameComposition, DISABLED_CaptureGameMenuConfirmations) {
    // The game menu after one click on New Game and after one click on Quit, each asking to click again.
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    CompositionCapture capture(tapes);
    ASSERT_NO_FATAL_FAILURE(capture.begin(test, game));
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    for (auto [button, suffix] : {std::pair("GameMenu_NewGame", "new-game"), std::pair("GameMenu_Quit", "quit")}) {
        game.pressGuiButton(button);
        game.tick();
        ASSERT_NO_FATAL_FAILURE(capture.take(game, SCREEN_MENU, suffix, {"options", {0, 0}}, 6));
    }
}

GAME_TEST(MM8FrameComposition, GameMenuConfirmationSitsInTheStripBelowTheButtons) {
    // The game menu's "click again" confirmations were drawn at the HUD status line, across the Load Game and Return buttons.
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    auto text = tapes.textBounds();
    test.startTaping();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    for (auto [button, message] : {std::pair("GameMenu_NewGame", LSTR_ARE_YOU_SURE_CLICK_AGAIN_TO_START_A_NEW),
                                   std::pair("GameMenu_Quit", LSTR_ARE_YOU_SURE_CLICK_AGAIN_TO_QUIT)}) {
        SCOPED_TRACE(button);
        game.pressGuiButton(button);
        game.tick(2); // The menu dispatches clicks after presenting the current frame.
        const std::string wanted(localization->str(message));
        const auto &frame = text.back();
        const auto line = std::ranges::find(frame, wanted, &DrawnTextBounds::text);
        ASSERT_NE(line, frame.end());
        EXPECT_EQ(line->frame, Recti(0, 0, 640, 480));
        EXPECT_EQ(line->bounds.y, 444);
        EXPECT_NEAR(line->bounds.x + line->bounds.w / 2, 320, 1); // Centered across the screen.
        EXPECT_FALSE(std::ranges::contains(frame, std::string("Session mods"), &DrawnTextBounds::text));
    }
}

GAME_TEST(MM8FrameComposition, ClickOnTheGameMenuConfirmationKeepsTheMenuOpen) {
    // A click on the game menu's "click again" confirmation opened Session mods, whose undrawn button lay under the text.
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    auto screen = tapes.screen();
    auto status = tapes.statusBar();
    test.startTaping();
    for (bool confirming : {false, true}) {
        SCOPED_TRACE(confirming);
        if (confirming) {
            game.pressGuiButton("GameMenu_Quit");
            game.tick(2); // The menu dispatches clicks after presenting the current frame.
        }
        game.pressAndReleaseButton(BUTTON_LEFT, {320, 450});
        game.tick(2);
        if (!confirming) {
            game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
            game.tick(2);
        }
    }
    EXPECT_EQ(screen, tape(SCREEN_MENU, SCREEN_OPTIONS, SCREEN_MENU));
    EXPECT_EQ(status.back(), localization->str(LSTR_ARE_YOU_SURE_CLICK_AGAIN_TO_QUIT));
}

GAME_TEST(MM8FrameComposition, GameMenuOpensWithAnEmptyStatusLine) {
    // A world message up when the game menu opened stayed in the menu's status strip and hid the Session mods label.
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    auto status = tapes.statusBar();
    auto text = tapes.textBounds();
    const auto sessionModsShown = [&] { return std::ranges::contains(text.back(), std::string("Session mods"), &DrawnTextBounds::text); };
    test.startTaping();
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_MENU);
    EXPECT_EQ(status.back(), "");
    EXPECT_TRUE(sessionModsShown());
    EXPECT_CONTAINS(status, std::string(localization->str(LSTR_YOU_CANT_REST_IN_TURN_BASED_MODE)));

    // A confirmation left behind for Controls is gone on the way back.
    game.pressGuiButton("GameMenu_Quit");
    game.tick(2);
    game.pressGuiButton("GameMenu_Controls");
    game.tick(2);
    game.moveMouse({320, 50});
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_MENU);
    EXPECT_EQ(status.back(), "");
    EXPECT_TRUE(sessionModsShown());
}

GAME_TEST(MM8FrameComposition, GameMenuConfirmationRunsOut) {
    // The game menu never expired its status messages, so a "click again" confirmation hid the Session mods label for good.
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    auto status = tapes.statusBar();
    auto text = tapes.textBounds();
    test.startTaping();
    game.pressGuiButton("GameMenu_NewGame");
    game.tick(2); // The menu dispatches clicks after presenting the current frame.
    game.moveMouse({320, 50});
    game.tick(20); // The confirmation's two seconds run out.
    EXPECT_EQ(status, tape(std::string(localization->str(LSTR_NEW_GAME)), std::string(localization->str(LSTR_ARE_YOU_SURE_CLICK_AGAIN_TO_START_A_NEW)),
                           std::string()));
    EXPECT_TRUE(std::ranges::contains(text.back(), std::string("Session mods"), &DrawnTextBounds::text));
}

GAME_TEST(MM8FrameComposition, SpellbookHoverTextSitsAtTheTopLeftOfTheBook) {
    // Hovering a spell picture in the open spellbook drew no status text anywhere, the book covered the HUD status line.
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game, CLASS_MM8_CLERIC));
    auto texts = tapes.drawnTexts();
    auto status = tapes.statusBar();
    test.startTaping();
    game.pressAndReleaseKey(PlatformKey::KEY_C);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_SPELL_BOOK);
    game.hoverGuiButton("SpellBook_Spell0");
    game.tick();
    const std::string &wanted = pSpellStats->pInfos[SPELL_BODY_CURE_WEAKNESS].name;
    EXPECT_EQ(status, tape(std::string(), wanted));
    EXPECT_CONTAINS(texts.back(), (DrawnText{wanted, Color::fromC16(1), {52, 13}}));
}

GAME_TEST(MM8FrameComposition, SpellbookNamesItsOwnerAtTheTopRight) {
    // The open spellbook didn't name the character whose spells it shows.
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game, CLASS_MM8_CLERIC));
    auto texts = tapes.drawnTexts();
    test.startTaping();
    game.pressAndReleaseKey(PlatformKey::KEY_C);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_SPELL_BOOK);
    EXPECT_CONTAINS(texts.back(), (DrawnText{pParty->pCharacters[0].name, Color::fromC16(1), {442, 13}}));
}

GAME_TEST(MM8FrameComposition, TurnBasedHandSitsAboveTheMinimap) {
    // The turn-based hand was drawn at MM7's spot, low in the middle of MM8's wider 3D view.
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    auto quads = tapes.hudQuads();
    auto turnBased = tapes.custom([] { return pParty->bTurnBasedModeOn; });
    test.startTaping();
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    EXPECT_EQ(turnBased, tape(false, true));
    EXPECT_TRUE(quads.back().contains([](const DrawnQuad &quad) { return quad.position == Pointi(574, 298); }));
    EXPECT_FALSE(quads.back().contains([](const DrawnQuad &quad) { return quad.position == Pointi(394, 288); }));
}

GAME_TEST(MM8FrameComposition, StreetTalkCoversTheStripLeftOfTheView) {
    // The 3D world showed in the strip left of the view while the party talked to a street NPC.
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    const auto npc = std::ranges::find_if(pActors, [](Actor &actor) {
        return actor.npcId > 0 && actor.monsterInfo.hostilityType == HOSTILITY_FRIENDLY && actor.CanAct() && CanInteractWithActor(actor.id);
    });
    ASSERT_NE(npc, pActors.end());
    auto quads = tapes.hudQuads();
    auto screen = tapes.screen();
    test.startTaping();
    game.teleportTo(engine->_currentLoadedMapId, npc->pos - Vec3f(180, 0, 0), 0);
    game.pointMouseAtActor(npc->id);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    EXPECT_EQ(screen, tape(SCREEN_GAME, SCREEN_NPC_DIALOGUE));
    EXPECT_FALSE(quads.front().contains([](const DrawnQuad &quad) { return quad.texture == "ib-8pxbar"; }));
    const auto &frame = quads.back();
    const auto bar = std::ranges::find(frame, DrawnQuad("ib-8pxbar", {0, 21}));
    ASSERT_NE(bar, frame.end());
    EXPECT_NE(std::find(bar, frame.end(), DrawnQuad("topbar", {0, 0})), frame.end()); // The top bar covers the side bar's first rows.
}

GAME_TEST(MM8FrameComposition, DISABLED_CapturePlaytestLayouts) {
    // A vampire's stats page, the turn-based hand and the alchemist's, armorer's and magic shop's shelves on their native MM8 positions.
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game, CLASS_MM8_VAMPIRE));
    CompositionCapture capture(tapes);
    ASSERT_NO_FATAL_FAILURE(capture.begin(test, game));
    game.goToInventory(0);
    game.pressGuiButton("CharacterWindow_Stats");
    ASSERT_NO_FATAL_FAILURE(capture.take(game, SCREEN_CHARACTERS, "vampire-stats", {"fr_stats", {0, 23}}, 5));
    game.goToGame();
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    ASSERT_TRUE(pParty->bTurnBasedModeOn);
    ASSERT_NO_FATAL_FAILURE(capture.take(game, SCREEN_GAME, "turn-based", {"basebar", {0, 367}}, 8));
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    engine->config->debug.NoVideo.setValue(false); // The house movie fills the view left of the dialogue panel.
    const HouseId alchemist = static_cast<HouseId>(42);
    ASSERT_NO_FATAL_FAILURE(enterHouseNpc(game, "out01.odm", alchemist));
    game.pressGuiButton("HouseDialogue_Option0");
    game.tick();
    ASSERT_EQ(window_SpeakInHouse->currentDialogue(), DIALOGUE_SHOP_BUY_STANDARD);
    GraphicsImage *ware = shop_ui_items_in_store[0];
    ASSERT_NE(ware, nullptr);
    capture.take(game, SCREEN_HOUSE, "alchemist", {ware->name(), mm8ShopWareRect(HOUSE_TYPE_ALCHEMY_SHOP, 0, ware).topLeft()}, 1);
    const HouseId armorer = static_cast<HouseId>(15);
    ASSERT_NO_FATAL_FAILURE(enterHouseNpc(game, "out01.odm", armorer));
    game.pressGuiButton("HouseDialogue_Option0");
    game.tick();
    ASSERT_EQ(window_SpeakInHouse->currentDialogue(), DIALOGUE_SHOP_BUY_STANDARD);
    GraphicsImage *armor = shop_ui_items_in_store[0];
    ASSERT_NE(armor, nullptr);
    capture.take(game, SCREEN_HOUSE, "armorer", {armor->name(), mm8ShopWareRect(HOUSE_TYPE_ARMOR_SHOP, 0, armor).topLeft()}, 1);
    const HouseId magicShop = static_cast<HouseId>(29);
    ASSERT_NO_FATAL_FAILURE(enterHouseNpc(game, "out01.odm", magicShop));
    game.pressGuiButton("HouseDialogue_Option0");
    game.tick();
    ASSERT_EQ(window_SpeakInHouse->currentDialogue(), DIALOGUE_SHOP_BUY_STANDARD);
    GraphicsImage *magic = shop_ui_items_in_store[0];
    ASSERT_NE(magic, nullptr);
    capture.take(game, SCREEN_HOUSE, "magic", {magic->name(), mm8ShopWareRect(HOUSE_TYPE_MAGIC_SHOP, 0, magic).topLeft()}, 1);
}

GAME_TEST(MM8LocalizedLayout, LanguageArtAndWorldArtUseSeparateArchiveRoles) {
    // Localized button lettering and spellbook pages come from EnglishD, while world HUD and book frames come from icons.
    auto *resources = engine->resources();
    for (std::string_view name : {"but20u", "c_close_up", "bt_saveu", "bt_loadu", "sbs000"}) {
        SCOPED_TRACE(name);
        EXPECT_FALSE(resources->localizedIconSize(name).isEmpty());
        EXPECT_TRUE(resources->iconSize(name).isEmpty());
    }
    for (std::string_view name : {"basebar", "topbar", "irbgrnd", "irt09r", "wepntabl"}) {
        SCOPED_TRACE(name);
        EXPECT_FALSE(resources->iconSize(name).isEmpty());
        EXPECT_TRUE(resources->localizedIconSize(name).isEmpty());
    }
    for (std::string_view name : {"pcnames.txt", "roster.txt", "items.txt", "npctopic.txt", "d43.str"})
        EXPECT_FALSE(resources->eventsData(name).str().empty()) << name;
}

GAME_TEST(MM8LocalizedLayout, WidestShippedNamesAndWindows1252BytesFitTheSkillsHeader) {
    // The Skills header preserves native single-byte glyphs and leaves the skill counter clear.
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    const auto names = mm8::parsePcNames(engine->resources()->eventsData("pcnames.txt"));
    const auto roster = mm8::parseRoster(engine->resources()->eventsData("roster.txt"));
    auto width = [](std::string_view name) { return assets->pFontArrus->GetLineWidth(name); };
    std::string widestSuggested;
    for (const auto &column : names.columns)
        for (const std::string &name : column)
            if (width(name) > width(widestSuggested))
                widestSuggested = name;
    const auto widestRecruit = std::ranges::max_element(roster, {}, [&](const auto &character) { return width(character.name); });
    ASSERT_NE(widestRecruit, roster.end());
    EXPECT_EQ(widestRecruit - roster.begin(), 4);
    EXPECT_EQ(width(widestRecruit->name), 185);
    EXPECT_EQ(width(widestSuggested), 121);
    const std::string accented = "A\xE9\x80\x92Z"; // Test name with a Windows-1252 accent, euro and right apostrophe.
    const Recti nameField(106, 34, 220, assets->pFontArrus->GetHeight());
    auto drawn = tapes.textBounds();
    test.startTaping();
    game.tick();
    for (const std::string &name : {widestSuggested, widestRecruit->name, accented}) {
        if (current_screen_type != SCREEN_GAME)
            game.goToGame();
        pParty->activeCharacter().name = name; // Declared roster name bytes.
        game.goToInventory(0);
        game.pressGuiButton("CharacterWindow_Skills");
        game.tick();
        const auto line = std::ranges::find(drawn.back(), name, &DrawnTextBounds::text);
        EXPECT_TRUE(line != drawn.back().end());
        if (line != drawn.back().end()) {
            EXPECT_TRUE(nameField.contains(line->bounds));
            EXPECT_EQ(line->bounds.x, nameField.x);
            if (name == accented)
                EXPECT_EQ(line->bounds.w, 53);
        }
    }
}

GAME_TEST(MM8FrameComposition, NewGameSelectsMM8InterfaceResources) {
    // MM8's shared interface inherited exit and NPC scroll art absent from its archives.
    ASSERT_TRUE(engine->config->gameplay.FixMM8InterfaceResources.value());
    const auto icons = tapes.custom([] {
        const auto name = [](GraphicsImage *image) { return image ? image->name() : std::string(); };
        return std::array{name(ui_exit_cancel_button_background), name(ui_btn_npc_left), name(ui_btn_npc_right)};
    });
    auto screens = tapes.screen();
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    EXPECT_EQ(icons, tape(std::array<std::string, 3>{"but24u", "", ""}));
    EXPECT_CONTAINS(screens, SCREEN_PARTY_CREATION);
}

GAME_TEST(MM8LocalizedLayout, WidestShippedItemNamesFitTheHoverAndItemTitle) {
    // The widest identified and unidentified table fields fit their HUD hints, and the identified title also fits its popup.
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    constexpr ItemId identified = static_cast<ItemId>(176);
    constexpr ItemId unidentified = static_cast<ItemId>(722);
    const auto &names = pItemTable->items;
    const auto &knownName = names[identified].name;
    const auto &unknownName = names[unidentified].unidentifiedName;
    for (ItemId id : names.indices()) {
        EXPECT_LE(assets->pFontLucida->GetLineWidth(names[id].name), 227) << std::to_underlying(id);
        EXPECT_LE(assets->pFontLucida->GetLineWidth(names[id].unidentifiedName), 192) << std::to_underlying(id);
    }
    auto bounds = tapes.textBounds();
    test.startTaping();
    game.tick();
    auto &fix = engine->config->gameplay.FixMM8ItemPopupBounds;
    const bool initial = fix.value();
    ScopeGuard restoreFix([&] { fix.setValue(initial); });
    constexpr Pointi cell(10, 0);
    constexpr Pointi cursor(342, 48);
    for (const auto &[id, expected, pixels] : {std::tuple(identified, std::string_view(knownName), 227),
                                               std::tuple(unidentified, std::string_view(unknownName), 192)}) {
        game.goToGame();
        pParty->activeCharacter().inventory.clear();
        Item item;
        mm8::setItemIdIntoNull(&item, id, id == identified ? std::to_underlying(ITEM_IDENTIFIED) : 0);
        ASSERT_TRUE(pParty->activeCharacter().inventory.tryAdd(cell, item));
        game.goToInventory(0);
        game.moveMouse(cursor);
        game.tick();
        const auto hover = std::ranges::find(bounds.back(), expected, &DrawnTextBounds::text);
        ASSERT_TRUE(hover != bounds.back().end());
        EXPECT_EQ(hover->bounds.w, pixels);
        EXPECT_TRUE(nativeStatusField.contains(hover->bounds));
        if (id == identified) {
            for (bool fixed : {true, false}) {
                SCOPED_TRACE(fixed);
                fix.setValue(fixed);
                game.pressButton(BUTTON_RIGHT, cursor);
                game.tick();
                const auto title = std::ranges::find_if(bounds.back(), [expected](const DrawnTextBounds &entry) {
                    return entry.text == expected && entry.frame.w == 348;
                });
                EXPECT_TRUE(title != bounds.back().end());
                if (title != bounds.back().end()) {
                    EXPECT_EQ(title->bounds.w, 257);
                    EXPECT_EQ(title->frame.topLeft(), fixed ? Pointi(12, 40) : Pointi(12, 78)); // The message box moves a popup it clamps below the cursor.
                    EXPECT_TRUE(title->frame.contains(title->bounds));
                    EXPECT_TRUE(nativeCanvas.contains(title->frame));
                }
                game.releaseButton(BUTTON_RIGHT);
                game.tick();
            }
        }
    }
}

GAME_TEST(MM8LocalizedLayout, WidestShippedTopicTitleWrapsInsideTheHousePanel) {
    // The native Ravenshore topic contains too much text for one line of the house side panel.
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    const std::string &topic = pNPCTopics[264].pTopic;
    ASSERT_FALSE(topic.empty());
    for (const auto &entry : pNPCTopics)
        EXPECT_LE(assets->pFontArrus->GetLineWidth(entry.pTopic), 367);
    EXPECT_EQ(assets->pFontArrus->GetLineWidth(topic), 367);
    auto text = tapes.textBounds();
    auto controls = tapes.custom(frameControls);
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(enterHouseNpc(game, "out02.odm", static_cast<HouseId>(274), 293));
    const auto option = std::ranges::find(controls.back(), "HouseNpcDialogue_Option0", &FrameControl::id);
    ASSERT_TRUE(option != controls.back().end());
    std::string joined;
    int lines = 0;
    for (const DrawnTextBounds &entry : text.back()) {
        if (entry.frame.x != nativeHouseOptions.x || entry.frame.w != nativeHouseOptions.w ||
            entry.bounds.y < option->rect.y || entry.bounds.y >= option->rect.y + option->rect.h)
            continue;
        EXPECT_TRUE(nativeHouseOptions.contains(entry.bounds));
        ++lines;
        for (char c : entry.text)
            if (c != ' ')
                joined += c;
    }
    std::string expected = topic;
    std::erase(expected, ' ');
    EXPECT_GE(lines, 2);
    EXPECT_TRUE(joined == expected);
}

GAME_TEST(MM8LocalizedLayout, WidestShippedStatusEventFitsItsNativeSingleLine) {
    // The Ancient Troll Home's status line is wider than the native field when the full string is drawn.
    auto &fix = engine->config->gameplay.FixMM8StatusTextWidth;
    const bool initial = fix.value();
    ScopeGuard restoreFix([&] { fix.setValue(initial); });
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        fix.setValue(fixed);
        ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
        auto *resources = engine->resources();
        const auto events = EvtProgram::load(resources->eventsData("d43.evt"), GameTitle::MM8);
        const auto &instruction = events.instruction(10, 11);
        ASSERT_EQ(instruction.opcode, EVENT_StatusText);
        ASSERT_EQ(instruction.data.text_id, 30u);
        const Blob strings = resources->eventsData("d43.str");
        auto message = strings.str();
        for (unsigned int i = 0; i < instruction.data.text_id; ++i) {
            const size_t separator = message.find('\0');
            ASSERT_NE(separator, std::string_view::npos);
            message.remove_prefix(separator + 1);
        }
        message = message.substr(0, message.find('\0'));
        const std::string shipped = trimRemoveQuotes(std::string(message));
        ASSERT_EQ(shipped.size(), 63u);
        ASSERT_EQ(assets->pFontLucida->GetLineWidth(shipped), 456);

        const MapId woods = pMapTable->GetMapInfo("out07.odm");
        const MapId home = pMapTable->GetMapInfo("d43.blv");
        game.teleportTo(woods, Vec3f(-20346, 480, 187), 0); // Shipped arrival from the d43 exit.
        game.goToGame();
        pParty->_questBits.set(static_cast<QuestBit>(68)); // Declared homeland search offer.
        auto found = tapes.questBit(static_cast<QuestBit>(69));
        auto text = tapes.textBounds();
        test.startTaping();
        game.tick();
        useDungeonFace(game, 504);
        game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
        finishDungeonTransition(game, home);
        int defeated = 0;
        for (Actor &actor : pActors) {
            const int id = std::to_underlying(actor.monsterInfo.id);
            if (88 <= id && id <= 90 && !actor.IsNotAlive()) {
                actor.hp = 0;
                Actor::Die(actor.id); // Declared Thunder Lizard deaths.
                ++defeated;
            }
        }
        ASSERT_GT(defeated, 0);
        useDungeonFace(game, 501);
        game.pressAndReleaseButton(BUTTON_LEFT, {550, 405});
        finishDungeonTransition(game, woods);
        EXPECT_EQ(found, tape(false, true));
        const auto line = std::ranges::find_if(text.back(), [&](const DrawnTextBounds &entry) {
            return entry.bounds.y == 369 && shipped.starts_with(entry.text);
        });
        ASSERT_TRUE(line != text.back().end());
        EXPECT_EQ(line->text, fixed ? shipped.substr(0, 62) : shipped);
        EXPECT_EQ(line->bounds.w, fixed ? 447 : 456);
        EXPECT_EQ(nativeStatusField.contains(line->bounds), fixed);
        test.stopTaping();
    }
}
