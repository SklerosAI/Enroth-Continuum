#include <algorithm>
#include <array>
#include <cstdlib>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8BankTempleTestHelpers.h"
#include "MM8ClassPackTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8PaperdollAuditHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Engine/AssetsManager.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8ClassRules.h"
#include "Engine/MM8/MM8Portraits.h"
#include "Engine/MM8/MM8RosterRules.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/PortraitFrameTable.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/MM8Paperdoll.h"
#include "GUI/UI/UICharacter.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UISaveLoad.h"
#include "GUI/UI/UIStatusBar.h"

#include "Io/KeyboardActionMapping.h"
#include "Io/KeyboardInputHandler.h"

#include "Library/Json/Json.h"
#include "Library/Platform/Application/PlatformApplication.h"

#include "Utility/ScopeGuard.h"
#include "Utility/String/Ascii.h"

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
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

static void pressActionKey(EngineController &game, InputAction action) {
    game.pressAndReleaseKey(keyboardActionMapping->keyFor(action));
    game.tick();
}

static std::map<PortraitId, std::set<int>> portraitMoods() {
    // Every expression the portrait frame table animates, with the picture numbers each of its frames shows.
    std::map<PortraitId, std::set<int>> result;
    const auto &frames = pPortraitFrameTable->pFrames;
    for (size_t i = 0; i < frames.size(); ++i) {
        const PortraitId portrait = frames[i].portrait;
        if (portrait == PORTRAIT_INVALID || result.contains(portrait))
            continue;
        std::set<int> pictures = {frames[i].textureIndex};
        for (size_t j = i; j + 1 < frames.size() && (frames[j].flags & FRAME_HAS_MORE); ++j)
            pictures.insert(frames[j + 1].textureIndex);
        result.emplace(portrait, std::move(pictures));
    }
    return result;
}

static std::string portraitPicture(int face, int picture) {
    return ascii::toLower(fmt::format("{}{:02}", mm8::portraitRules().stems.at(face), picture));
}

static InventoryEntry equipOnDoll(Character *character, ItemSlot slot, ItemId id) {
    // Puts the identified item straight onto the doll, with the skill it needs.
    Item item;
    mm8::setItemIdIntoNull(&item, id, std::to_underlying(ITEM_IDENTIFIED));
    if (mm8::nativeSkill(item.skill()))
        character->setSkillValue(item.skill(), CombinedSkillValue(10, MASTERY_GRANDMASTER));
    const auto context = mm8::liveInventoryContext();
    return character->inventory.tryEquip(slot, item, {id, context.definition(id).footprint});
}

static bool layersTouch(const MM8PaperdollLayer &a, const MM8PaperdollLayer &b) {
    // Whether an opaque pixel of one drawn layer lies on an opaque pixel of the other.
    const RgbaImage &first = assets->getMM8PaperdollIcon(a.image, false)->rgba();
    const RgbaImage &second = assets->getMM8PaperdollIcon(b.image, false)->rgba();
    const int left = std::max(a.position.x, b.position.x);
    const int top = std::max(a.position.y, b.position.y);
    const int right = std::min(a.position.x + first.width(), b.position.x + second.width());
    const int bottom = std::min(a.position.y + first.height(), b.position.y + second.height());
    for (int y = top; y < bottom; ++y)
        for (int x = left; x < right; ++x)
            if (first[y - a.position.y][x - a.position.x].a && second[y - b.position.y][x - b.position.x].a)
                return true;
    return false;
}

static int visibleDollPixels(const MM8PaperdollLayer &layer) {
    // Opaque pixels of the layer inside the doll's drawing area.
    const RgbaImage &image = assets->getMM8PaperdollIcon(layer.image, false)->rgba();
    int result = 0;
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x)
            if (image[y][x].a && mm8PaperdollViewport.contains(layer.position + Pointi(x, y)))
                ++result;
    return result;
}

static std::string describeButton(const GUIWindow *window, const GUIButton *button) {
    return fmt::format("window {} button '{}' msg {} at {},{} {}x{}", std::to_underlying(window->eWindowType), button->id,
        std::to_underlying(button->msg), button->rect.x, button->rect.y, button->rect.w, button->rect.h);
}

static GUIButton *clickOwner(Pointi point) {
    // The button that the mouse handler gives a left click at this point to, as Io::Mouse dispatches it.
    for (GUIWindow *window : lWindowList) {
        if (!window->Contains(point.x, point.y))
            continue;
        for (GUIButton *button : window->vButtons) {
            if (button->uButtonType == BUTTON_TYPE_CHARACTER && button->containsOval(point))
                return button;
            if ((button->uButtonType == BUTTON_TYPE_NORMAL || button->uButtonType == BUTTON_TYPE_SKILLS) && button->Contains(point))
                return button;
        }
        return nullptr;
    }
    return nullptr;
}

static std::vector<std::string> controlProblems(std::string_view screen) {
    // Controls that lie off the 640x480 frame, and drawn controls whose own middle another control takes the click at.
    std::vector<std::string> problems;
    const Recti frame(0, 0, 640, 480);
    for (GUIWindow *window : lWindowList) {
        for (GUIButton *button : window->vButtons) {
            if (button->rect.w <= 0 || button->rect.h <= 0)
                continue;
            if (!frame.contains(button->rect))
                problems.push_back(fmt::format("{}: {} lies outside the frame", screen, describeButton(window, button)));
            if (button->vTextures.empty() || !button->vTextures.front() || button->msg == UIMSG_0)
                continue;
            const Pointi middle = button->rect.center();
            const auto first = std::ranges::find_if(lWindowList, [&](GUIWindow *other) { return other->Contains(middle.x, middle.y); });
            if (first == lWindowList.end() || *first != window)
                continue; // A window in front covers it.
            if (GUIButton *owner = clickOwner(middle); owner != button)
                problems.push_back(fmt::format("{}: {} loses its middle to {}", screen, describeButton(window, button),
                    owner ? describeButton(window, owner) : std::string("nothing")));
        }
    }
    return problems;
}

static Json controlLedger(std::string_view screen) {
    Json windows = Json::array();
    for (GUIWindow *window : lWindowList) {
        Json buttons = Json::array();
        for (GUIButton *button : window->vButtons)
            buttons.push_back({{"id", button->id}, {"msg", std::to_underlying(button->msg)}, {"type", std::to_underlying(button->uButtonType)},
                {"rect", {button->rect.x, button->rect.y, button->rect.w, button->rect.h}},
                {"textures", button->vTextures.size()}, {"has_label", !button->label.empty()}});
        windows.push_back({{"type", std::to_underlying(window->eWindowType)},
            {"frame", {window->frameRect.x, window->frameRect.y, window->frameRect.w, window->frameRect.h}},
            {"keyboard_group", window->pNumPresenceButton}, {"buttons", std::move(buttons)}});
    }
    return {{"screen", screen}, {"windows", std::move(windows)}};
}

template<class Window>
class Round52SaveWindow : public Window {
 public:
    explicit Round52SaveWindow(int count = 3) {
        this->_slots.clear();
        for (int i = 0; i < count; ++i) {
            SavegameSlot slot;
            slot.header = {"", "out01.odm", pParty->GetPlayingTime()};
            if (i && count > 3) {
                slot.fileName = fmt::format("fixture{}.mm8", i);
                slot.header.name = fmt::format("Slot {}", i);
            }
            this->_slots.push_back(std::move(slot));
        }
        this->_selectedSlot = 0;
        this->_scrollPosition = 0;
    }
};

using ScreenVisitor = std::function<void(std::string_view)>;

static void enterProprietor(EngineController &game, std::string_view map, HouseId house) {
    // Walks into a house through its door and talks to its proprietor.
    pack_test::enterOutdoorHouse(game, map, house);
    if (currentHouseNpc == -1) {
        const auto owner = std::ranges::find(houseNpcs, HOUSE_PROPRIETOR, &HouseNpcDesc::type);
        ASSERT_NE(owner, houseNpcs.end());
        game.pressGuiButton(fmt::format("House_Npc{}", owner - houseNpcs.begin()));
        game.tick();
    }
    ASSERT_EQ(houseNpcs[currentHouseNpc].type, HOUSE_PROPRIETOR);
}

static bool faceClassesLearn(int face, Skill skill) {
    // Whether the native class a face belongs to, or its promotion, can learn the skill an item needs.
    const std::optional<int> native = mm8::nativeSkill(skill);
    if (!native)
        return true;
    const int base = mm8::portraitRules().nativeClasses.at(face) / 2 * 2;
    const auto &caps = mm8::classRules().masteryCaps;
    return caps[base][*native] > 0 || caps[base + 1][*native] > 0;
}

static void walkNativeScreens(EngineController &game, const ScreenVisitor &visit) {
    // Opens each MM8 screen a player reaches from the world with the keys and buttons the player would use.
    createHeroOfClass(game, CLASS_MM8_CLERIC);
    visit("hud");
    pressActionKey(game, INPUT_ACTION_OPEN_INVENTORY);
    game.tick(); // The key queues the record for the next frame.
    ASSERT_EQ(current_screen_type, SCREEN_CHARACTERS);
    for (std::string_view tab : {"Stats", "Skills", "Inventory", "Awards"}) {
        game.pressGuiButton(fmt::format("CharacterWindow_{}", tab));
        game.tick();
        visit(fmt::format("record-{}", ascii::toLower(tab)));
    }
    game.goToGame();
    pressActionKey(game, INPUT_ACTION_OPEN_SPELLBOOK);
    ASSERT_EQ(current_screen_type, SCREEN_SPELL_BOOK);
    visit("spellbook");
    game.goToGame();
    // MM8 has no calendar page. Its calendar key opens the history book.
    for (const auto &[action, name] : {std::pair{INPUT_ACTION_OPEN_QUESTS, "quests"}, std::pair{INPUT_ACTION_OPEN_AUTONOTES, "autonotes"},
                                       std::pair{INPUT_ACTION_OPEN_MAP, "map"}, std::pair{INPUT_ACTION_OPEN_CALENDAR, "history"}}) {
        pressActionKey(game, action);
        ASSERT_EQ(current_screen_type, SCREEN_BOOKS) << name;
        visit(fmt::format("book-{}", name));
        game.goToGame();
    }
    pressActionKey(game, INPUT_ACTION_OPEN_QUICK_REFERENCE);
    visit("quick-reference");
    game.goToGame();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_MENU);
    visit("game-menu");
    game.pressGuiButton("GameMenu_Controls");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_OPTIONS);
    visit("controls");
    game.pressGuiButton("Controls_KeyBindings");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_KEYBOARD_OPTIONS);
    visit("keys-page1");
    game.pressGuiButton("KeyBinding_Page2");
    game.tick(2);
    visit("keys-page2");
    game.pressGuiButton("KeyBinding_Controls");
    game.tick(2);
    game.pressGuiButton("Controls_Video");
    game.tick(2);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_VIDEO_OPTIONS);
    visit("video");
    game.goToGame();
    enterProprietor(game, "out01.odm", static_cast<HouseId>(1));
    visit("weapon-shop");
    game.pressGuiButton("HouseDialogue_Option0");
    game.tick();
    ASSERT_EQ(window_SpeakInHouse->currentDialogue(), DIALOGUE_SHOP_BUY_STANDARD);
    visit("weapon-shop-shelf");
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    game.pressGuiButton("HouseDialogue_Option2");
    game.tick();
    ASSERT_EQ(window_SpeakInHouse->currentDialogue(), DIALOGUE_SHOP_DISPLAY_EQUIPMENT);
    visit("weapon-shop-inventory");
    pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(107));
    game.goToGame();
    pressActionKey(game, INPUT_ACTION_REST);
    ASSERT_EQ(current_screen_type, SCREEN_REST);
    visit("rest");
    game.goToGame();
    pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(185));
    visit("inn");
    game.goToGame();
    enterProprietor(game, "out02.odm", static_cast<HouseId>(90));
    visit("training");
    game.goToGame();
}

GAME_TEST(MM8Round52UI, MainMenuDrawsLocalizedHoverControlsBeforeCreation) {
    // Hovering each title control shows its own state, and clicking New Game opens creation.
    auto quads = tapes.hudQuads();
    auto screens = tapes.screen();
    test.startTaping();
    game.tick();
    for (const auto &[button, art] : {std::pair{"MainMenu_NewGame", "t_new_ht"}, std::pair{"MainMenu_LoadGame", "t_load_ht"},
                                    std::pair{"MainMenu_Credits", "t_cred_ht"}, std::pair{"MainMenu_ExitGame", "t_quit_ht"}}) {
        game.hoverGuiButton(button);
        game.tick();
        EXPECT_CONTAINS(quads.back(), (DrawnQuad{"title.pcx", {0, 0}}));
        EXPECT_CONTAINS(quads.back(), [&](const DrawnQuad &quad) { return quad.texture == art; });
    }
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    EXPECT_EQ(screens, tape(SCREEN_GAME, SCREEN_PARTY_CREATION));
}

GAME_TEST(MM8Round52UI, EverySuppliedFaceShowsEachMoodFromItsOwnPortraitArt) {
    // Each of the 28 supplied faces has its own picture for every frame of every expression, and the HUD draws them.
    createHeroOfClass(game, CLASS_MM8_KNIGHT);
    const auto moods = portraitMoods();
    ASSERT_FALSE(moods.empty());
    for (const auto &[portrait, pictures] : moods)
        for (int picture : pictures)
            ASSERT_TRUE(picture >= 1 && picture <= 56) << std::to_underlying(portrait);
    Character &hero = pParty->pCharacters[0];
    auto quads = tapes.hudQuads();
    test.startTaping();
    for (int face = 0; face < mm8::kPortraitCount; ++face) {
        SCOPED_TRACE(face);
        const Sizei size = engine->resources()->iconSize(portraitPicture(face, 1));
        if (face >= mm8::kClassFaceCount) {
            EXPECT_EQ(size, Sizei()); // The last two face-table slots ship no portraits at all.
            continue;
        }
        ASSERT_NE(size, Sizei());
        for (const auto &[portrait, pictures] : moods)
            for (int picture : pictures)
                EXPECT_EQ(engine->resources()->iconSize(portraitPicture(face, picture)), size) << std::to_underlying(portrait) << " " << picture;
        hero.uCurrentFace = face;
        GameUI_ReloadPlayerPortraits(0, face);
        for (const auto &[portrait, pictures] : moods) {
            if (portrait == PORTRAIT_TALK)
                continue; // Talking draws the frames its own talk animation picks.
            SCOPED_TRACE(std::to_underlying(portrait));
            hero.portrait = PORTRAIT_NORMAL; // Condition and stone moods refuse to give way to the next mood.
            hero.playEmotion(portrait, Duration::fromRealtimeSeconds(60));
            game.tick();
            std::set<std::string> expected;
            for (int picture : pictures)
                expected.insert(portraitPicture(face, picture));
            EXPECT_TRUE(std::ranges::any_of(quads.back(), [&](const DrawnQuad &quad) {
                return quad.position == mm8HudPortraitPosition(0) && expected.contains(quad.texture);
            }));
        }
    }
}

GAME_TEST(MM8Round52UI, EveryWearableItemSitsOnEveryArticulatedBody) {
    // Every item a body can wear draws inside the doll and touches the body part that wears or holds it.
    createHeroOfClass(game, CLASS_MM8_KNIGHT);
    auto storage = std::make_unique<Character>(pParty->pCharacters[0]);
    Character &hero = *storage;
    std::vector<std::string> misfits;
    int fitted = 0;
    for (int face = 0; face < mm8::kPortraitCount; ++face) {
        const MM8PaperdollFace &art = mm8PaperdollFaces()[face];
        if (!art.suppliedBody || art.model == 4)
            continue; // Fallback panels and the dragons' whole-body pictures have no worn layers.
        hero.uCurrentFace = face;
        for (ItemId id : pItemTable->items.indices()) {
            const ItemData &item = pItemTable->items[id];
            const auto slot = mm8::equipSlot(item.type);
            if (!slot || !mm8::canWearByAppearance(face, item.type) || !faceClassesLearn(face, item.skill))
                continue;
            if (*slot == ITEM_SLOT_AMULET || *slot == ITEM_SLOT_GAUNTLETS || *slot == ITEM_SLOT_RING1)
                continue; // Jewelry draws on its own panel, not on the body.
            hero.inventory.clear();
            const auto entry = equipOnDoll(&hero, *slot, id);
            if (!entry) {
                misfits.push_back(fmt::format("face {} item {} ({}) does not go on", face, std::to_underlying(id), item.iconName));
                continue;
            }
            const auto layers = makeMM8PaperdollLayers(hero, false);
            std::vector<const MM8PaperdollLayer *> worn;
            for (const auto &layer : layers)
                if (layer.inventoryIndex == entry.index())
                    worn.push_back(&layer);
            if (worn.empty()) {
                misfits.push_back(fmt::format("face {} item {} ({}) draws nothing", face, std::to_underlying(id), item.iconName));
                continue;
            }
            std::vector<std::string_view> bodyParts = {"body"};
            if (*slot == ITEM_SLOT_MAIN_HAND)
                bodyParts = {"right-holding", "right-fingers"};
            else if (*slot == ITEM_SLOT_OFF_HAND)
                bodyParts = {"left-closed", "body"};
            const bool touches = std::ranges::any_of(worn, [&](const MM8PaperdollLayer *layer) {
                return std::ranges::any_of(layers, [&](const MM8PaperdollLayer &part) {
                    return std::ranges::contains(bodyParts, part.appearancePose) && layersTouch(*layer, part);
                });
            });
            const bool visible = std::ranges::any_of(worn, [](const MM8PaperdollLayer *layer) { return visibleDollPixels(*layer) > 0; });
            if (!touches || !visible)
                misfits.push_back(fmt::format("face {} item {} ({}) {}", face, std::to_underlying(id), item.iconName,
                    !visible ? "is outside the doll" : "floats off its body part"));
            else
                ++fitted;
        }
    }
    EXPECT_GT(fitted, 0);
    EXPECT_TRUE(misfits.empty()) << fmt::format("{} misfits, first ones:\n{}", misfits.size(),
        fmt::join(misfits.begin(), misfits.begin() + std::min<size_t>(misfits.size(), 40), "\n"));
}

GAME_TEST(MM8Round52UI, EveryStartingFamilyShowsItsOwnRecordTabs) {
    // Each starting family's record shows its panels, its skills by name, its own body and the pressed art of the open tab.
    for (Class clazz : {CLASS_MM8_KNIGHT, CLASS_MM8_CLERIC, CLASS_MM8_NECROMANCER, CLASS_MM8_DARK_ELF, CLASS_MM8_VAMPIRE,
                        CLASS_MM8_MINOTAUR, CLASS_MM8_TROLL}) {
        SCOPED_TRACE(std::to_underlying(clazz));
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(createHeroOfClass(game, clazz));
        const Character &hero = pParty->pCharacters[0];
        auto quads = tapes.hudQuads();
        auto text = tapes.drawnTexts();
        test.startTaping();
        pressActionKey(game, INPUT_ACTION_OPEN_INVENTORY);
        game.tick(); // The key queues the record for the next frame.
        ASSERT_EQ(current_screen_type, SCREEN_CHARACTERS);
        const std::array<std::string_view, 4> tabs = {"Stats", "Skills", "Inventory", "Awards"};
        const std::array<std::string_view, 4> panels = {"fr_stats", "fr_skill", "", "fr_award"};
        for (int i = 0; i < 4; ++i) {
            SCOPED_TRACE(tabs[i]);
            game.pressGuiButton(fmt::format("CharacterWindow_{}", tabs[i]));
            game.tick();
            if (!panels[i].empty())
                EXPECT_TRUE(quads.back().contains(DrawnQuad{std::string(panels[i]), {0, 23}}));
            for (int tab = 0; tab < 4; ++tab) {
                const std::string art = fmt::format("but{}{}", 20 + tab, tab == i ? "d" : "u");
                EXPECT_TRUE(std::ranges::any_of(quads.back(), [&](const DrawnQuad &quad) {
                    return quad.position == Pointi(11 + 90 * tab, 340) && ascii::toLower(quad.texture).ends_with(art);
                })) << art;
            }
        }
        game.pressGuiButton("CharacterWindow_Skills");
        game.tick();
        for (Skill skill : allVisibleSkills()) {
            if (!hero.getSkillValue(skill))
                continue;
            EXPECT_TRUE(std::ranges::any_of(text.back(), [&](const DrawnText &line) {
                return line.text == localization->skillName(skill);
            })) << localization->skillName(skill);
        }
        game.pressGuiButton("CharacterWindow_Inventory");
        game.tick();
        const MM8PaperdollFace &art = mm8PaperdollFaces()[hero.uCurrentFace];
        ASSERT_TRUE(art.suppliedBody);
        const std::string body = ascii::toLower(art.model == 4 ? art.background : art.body);
        EXPECT_TRUE(std::ranges::any_of(quads.back(), [&](const DrawnQuad &quad) { return quad.texture.ends_with("/" + body); })) << body;
        EXPECT_FALSE(std::ranges::any_of(text.back(), [](const DrawnText &line) { return line.text == "Paperdoll unavailable"; }));
        game.pressGuiButton("CharacterWindow_Exit");
        game.tick(2); // Exit draws its pressed art and queues Escape, which closes the record on the next frame.
        EXPECT_EQ(current_screen_type, SCREEN_GAME);
    }
}

GAME_TEST(MM8Round52UI, RecordTabsAnswerWindowClicksAtEveryWindowSize) {
    // At every window size the record tabs answer clicks at their drawn place on the scaled 640x480 canvas.
    struct Mode {
        Sizei size;
        Recti canvas;
    };
    createHeroOfClass(game, CLASS_MM8_KNIGHT);
    auto screens = tapes.screen();
    auto tabs = tapes.custom([] { return current_character_screen_window; });
    test.startTaping();
    engine->config->graphics.RenderWidth.setValue(640);
    engine->config->graphics.RenderHeight.setValue(480);
    engine->config->graphics.RenderFilter.setValue(2);
    const auto click = [&](const Mode &mode, Pointi nativePoint) {
        const Pointi point(mode.canvas.x + nativePoint.x * mode.canvas.w / 640, mode.canvas.y + nativePoint.y * mode.canvas.h / 480);
        for (auto type : {EVENT_MOUSE_BUTTON_PRESS, EVENT_MOUSE_BUTTON_RELEASE}) {
            auto event = std::make_unique<PlatformMouseEvent>();
            event->type = type;
            event->window = application->window();
            event->button = BUTTON_LEFT;
            event->buttons = type == EVENT_MOUSE_BUTTON_PRESS ? BUTTON_LEFT : BUTTON_NONE;
            event->pos = point;
            game.postEvent(std::move(event));
        }
        game.tick();
    };
    for (const Mode &mode : {Mode{{640, 480}, {0, 0, 640, 480}}, Mode{{1280, 960}, {0, 0, 1280, 960}},
                             Mode{{1280, 720}, {160, 0, 960, 720}}, Mode{{800, 1000}, {0, 200, 800, 600}}}) {
        SCOPED_TRACE(mode.size.w * 10000 + mode.size.h);
        game.resizeWindow(mode.size.w, mode.size.h);
        game.tick();
        ASSERT_EQ(render->GetPresentDimensions(), mode.size);
        pressActionKey(game, INPUT_ACTION_OPEN_INVENTORY);
        game.tick(); // The key queues the record for the next frame.
        ASSERT_EQ(current_screen_type, SCREEN_CHARACTERS);
        constexpr std::array<WindowType, 4> windows = {WINDOW_CHARACTER_STATS, WINDOW_CHARACTER_SKILLS,
            WINDOW_CHARACTER_INVENTORY, WINDOW_CHARACTER_AWARDS};
        for (int tab : {0, 1, 3, 2}) {
            click(mode, {11 + 90 * tab + 37, 352});
            EXPECT_EQ(tabs.back(), windows[tab]) << tab;
        }
        click(mode, {11 + 90 * 4 + 37, 352});
        game.tick(); // The Escape that Exit queued closes the record.
        EXPECT_EQ(screens.back(), SCREEN_GAME);
    }
    game.resizeWindow(640, 480);
    game.tick();
}

GAME_TEST(MM8Round52UI, EveryReachedScreenKeepsItsControlsOnTheFrameAndClickable) {
    // Every control on each screen lies on the 640x480 frame, and a drawn control answers a click at its own middle.
    auto text = tapes.drawnTexts();
    std::vector<std::string> problems;
    std::string last;
    walkNativeScreens(game, [&](std::string_view screen) {
        if (last.empty())
            test.startTaping();
        std::ranges::move(controlProblems(screen), std::back_inserter(problems));
        if (!last.empty())
            for (const DrawnText &line : text.back())
                if (!line.text.empty() && !Recti(0, 0, 640, 480).contains(line.position))
                    problems.push_back(fmt::format("{}: text '{}' starts off the frame at {},{}", screen, line.text, line.position.x, line.position.y));
        last = screen;
    });
    EXPECT_EQ(last, "training");
    EXPECT_TRUE(problems.empty()) << fmt::format("{}", fmt::join(problems, "\n"));
}

GAME_TEST(MM8Round52UI, SaveNameEntryStopsAtNineteenCharacters) {
    // Typing a save name takes nineteen characters, and Escape leaves the slot unnamed.
    createHeroOfClass(game, CLASS_MM8_KNIGHT);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_SaveGame");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_MENU);
    game.runGameRoutine([] {
        // MM8 lists slots only from an admitted on-disk profile, so the window gets three empty declared slots.
        current_screen_type = SCREEN_SAVEGAME;
        pGUIWindow_CurrentMenu = std::make_unique<Round52SaveWindow<GUIWindow_Save>>();
    });
    auto typed = tapes.custom([] { return keyboardInputHandler->GetTextInput(); });
    auto names = tapes.custom([] {
        return current_screen_type == SCREEN_SAVEGAME ? saveLoadMenu()->slots()[1].header.name : std::string("closed");
    });
    auto focus = tapes.custom([] {
        return current_screen_type == SCREEN_SAVEGAME && saveLoadMenu()->keyboard_input_status == WINDOW_INPUT_IN_PROGRESS;
    });
    test.startTaping();
    game.tick();
    game.doubleClickGuiButton("SaveMenu_Slot1");
    game.tick();
    for (int i = 0; i < 25; ++i) {
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
    }
    EXPECT_EQ(typed.back().size(), 19);
    EXPECT_TRUE(std::ranges::all_of(typed.back(), [](char c) { return c == 'a' || c == 'A'; })) << typed.back();
    EXPECT_EQ(typed.map([](const std::string &name) { return name.size(); }).max(), 19);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    EXPECT_EQ(focus, tape(false, true, false));
    EXPECT_EQ(names.filter([](const std::string &name) { return name != "closed"; }).unique(), tape(std::string()));
    game.goToGame();
}

GAME_TEST(MM8Round52UI, SaveAndLoadPanelsDrawNoHoveredMenuLabel) {
    // The pause menu's hovered Load Game label was drawn over the eighth row of the load panel.
    createHeroOfClass(game, CLASS_MM8_KNIGHT);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_MENU);
    auto status = tapes.custom([] { return engine->_statusBar->get(); });
    auto text = tapes.drawnTexts();
    test.startTaping();
    for (bool saving : {true, false}) {
        const std::string label = localization->str(saving ? LSTR_SAVE_GAME : LSTR_LOAD_GAME);
        game.hoverGuiButton(saving ? "GameMenu_SaveGame" : "GameMenu_LoadGame");
        game.tick();
        game.runGameRoutine([saving] {
            // MM8 opens these panels only from an admitted on-disk profile.
            current_screen_type = saving ? SCREEN_SAVEGAME : SCREEN_LOADGAME;
            if (saving)
                pGUIWindow_CurrentMenu = std::make_unique<Round52SaveWindow<GUIWindow_Save>>();
            else
                pGUIWindow_CurrentMenu = std::make_unique<GUIWindow_Load>(true);
        });
        game.tick();
        EXPECT_EQ(status.back(), label);
        EXPECT_FALSE(std::ranges::any_of(text.back(), [&](const DrawnText &line) { return line.text == label; }));
        game.pressGuiButton(saving ? "SaveMenu_Cancel" : "LoadMenu_Cancel");
        game.tick(3); // The pressed-state control queues Escape on its next draw.
        ASSERT_EQ(current_screen_type, SCREEN_MENU);
    }
}

GAME_TEST(MM8Round52UI, SavePanelDrawsNativeButtonStatesAndScrollsTenRows) {
    // Save panel controls stayed in their normal state under the mouse.
    createHeroOfClass(game, CLASS_MM8_KNIGHT);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_MENU);
    game.runGameRoutine([] {
        current_screen_type = SCREEN_SAVEGAME;
        pGUIWindow_CurrentMenu = std::make_unique<Round52SaveWindow<GUIWindow_Save>>(13);
    });
    auto quads = tapes.hudQuads();
    auto text = tapes.drawnTexts();
    auto selected = tapes.custom([] {
        return current_screen_type == SCREEN_SAVEGAME ? saveLoadMenu()->selectedSlot().header.name : std::string();
    });
    const auto rows = [&](int first) {
        std::vector<std::string> visible;
        for (const auto &line : text.back())
            if (line.position.x == 78 && line.position.y >= 207 && line.position.y <= 419)
                visible.push_back(line.text);
        std::vector<std::string> expected;
        for (int slot = first; slot < first + 10; ++slot)
            expected.push_back(slot ? fmt::format("Slot {}", slot) : localization->str(LSTR_NEW_SAVE));
        EXPECT_EQ(visible, expected);
    };
    game.moveMouse({0, 0});
    test.startTaping();
    game.tick();
    rows(0);
    EXPECT_CONTAINS(quads.back(), (DrawnQuad{"but_thum", {283, 225}}));

    for (const auto &[mousePosition, artPosition, art] : {std::tuple{Pointi(396, 400), Pointi(345, 384), "bt_saveh"},
            std::tuple{Pointi(510, 400), Pointi(459, 384), "bt_cnclh"}, std::tuple{Pointi(291, 216), Pointi(283, 208), "ar_up_ht"},
            std::tuple{Pointi(291, 426), Pointi(283, 418), "ar_dn_ht"}}) {
        game.moveMouse(mousePosition);
        game.tick();
        EXPECT_CONTAINS(quads.back(), (DrawnQuad{art, artPosition}));
    }
    game.pressButton(BUTTON_LEFT);
    game.tick(2); // The pause menu dispatches clicks after presenting the frame.
    EXPECT_CONTAINS(quads.back(), (DrawnQuad{"ar_dn_dn", {283, 418}}));
    rows(1);
    game.releaseButton(BUTTON_LEFT);
    game.pressAndReleaseButton(BUTTON_LEFT, {291, 417});
    game.tick(2);
    rows(3);
    EXPECT_CONTAINS(quads.back(), (DrawnQuad{"but_thum", {283, 401}}));
    game.pressAndReleaseButton(BUTTON_LEFT, {160, 425});
    game.tick(2);
    EXPECT_EQ(selected, tape(std::string(), std::string("Slot 12")));
    game.pressAndReleaseButton(BUTTON_LEFT, {291, 225});
    game.tick(2);
    rows(0);
    EXPECT_CONTAINS(quads.back(), (DrawnQuad{"but_thum", {283, 225}}));
    game.pressButton(BUTTON_LEFT, {510, 400});
    game.tick(2);
    EXPECT_CONTAINS(quads.back(), (DrawnQuad{"bt_cncld", {459, 384}}));
    game.releaseButton(BUTTON_LEFT);
    game.tick();
    EXPECT_EQ(current_screen_type, SCREEN_MENU);
}

GAME_TEST(MM8Round52UI, BankAmountEntryStopsAtTenDigits) {
    // Typing a bank amount takes ten digits, and Escape moves no gold.
    createHeroOfClass(game, CLASS_MM8_KNIGHT);
    enterVenue(game, "out01.odm", static_cast<HouseId>(128));
    auto typed = tapes.custom([] { return keyboardInputHandler->GetTextInput(); });
    auto gold = tapes.gold();
    auto bank = tapes.bankGoldWord();
    test.startTaping();
    pack_test::pressHouseDialogue(game, DIALOGUE_BANK_PUT_GOLD);
    for (int i = 0; i < 12; ++i) {
        game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
        game.tick();
    }
    EXPECT_EQ(typed.back(), std::string(10, '1'));
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    EXPECT_EQ(gold.unique().size(), 1);
    EXPECT_EQ(bank.unique().size(), 1);
}

GAME_TEST(MM8Round52UI, DISABLED_ScreenMatrixCapture) {
    // Draws each screen of the walk to a hidden full frame, and writes the control ledger beside the frames.
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM8);
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const bool noVideo = engine->config->debug.NoVideo.value();
    ScopeGuard restoreVideo([&] { engine->config->debug.NoVideo.setValue(noVideo); });
    engine->config->debug.NoVideo.setValue(false); // Houses draw their room movies.
    Json ledger = Json::array();
    walkNativeScreens(game, [&](std::string_view screen) {
        const std::string path = mm8PaperdollAuditPath(fmt::format("ui-{}.png", screen));
        writeOffscreenCapture(path.c_str(), drawOffscreenGameFrame(game, true));
        ledger.push_back(controlLedger(screen));
    });
    mm8AuditWriteReport("private-ui-controls", {{"screens", std::move(ledger)}});
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
}
