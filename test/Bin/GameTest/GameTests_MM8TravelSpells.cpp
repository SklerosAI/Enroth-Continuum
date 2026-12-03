#include <algorithm>
#include <array>
#include <cstdlib>
#include <string>
#include <string_view>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "OffscreenCaptureForTest.h"

#include "Engine/Engine.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8TravelRules.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Spells/SpellEnums.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"

static constexpr SoundId MM8_SOUND_SPELL_FAIL = static_cast<SoundId>(142);

// Independent native rows at 0x4FEA98, quest-bit code at 0x431BD2/0x431BBA, icon tables at 0x503B48/0x503B54.
static const mm8::TownPortalTown nativeRavenshore = {{10296, -12283, 1}, 0, 0, 2, 180, {274, 174}};
static const mm8::TownPortalTown nativeDaggerWound = {{7924, 5335, 737}, 897, 0, 1, 185, {460, 303}};

static void expectNativeTown(const mm8::TownPortalTown &actual, const mm8::TownPortalTown &expected) {
    EXPECT_EQ(actual.pos, expected.pos);
    EXPECT_EQ(actual.yaw, expected.yaw);
    EXPECT_EQ(actual.pitch, expected.pitch);
    EXPECT_EQ(actual.map, expected.map);
    EXPECT_EQ(actual.questBit, expected.questBit);
    EXPECT_EQ(actual.iconPos, expected.iconPos);
}

static void createWaterCaster(EngineController &game, SpellId spell) {
    // Creates the MM8 hero as a Vampire, who has spell points, and gives it Grandmaster Water Magic and the spell.
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (int face = 0; face < 28 && pParty->pCharacters[0].classType != CLASS_MM8_VAMPIRE; face++) {
        game.pressGuiButton("PartyCreation_FaceNext");
        game.tick();
    }
    ASSERT_EQ(pParty->pCharacters[0].classType, CLASS_MM8_VAMPIRE);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_V, PlatformKey::KEY_L, PlatformKey::KEY_A, PlatformKey::KEY_D}) {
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
    for (int i = 0; i < 30 && current_screen_type != SCREEN_NPC_DIALOGUE; i++) // The first map greets the party.
        game.tick();
    game.goToGame();
    Character &hero = pParty->pCharacters[0];
    hero.setSkillValue(SKILL_WATER, CombinedSkillValue(10, MASTERY_GRANDMASTER)); // Grandmaster Town Portal never rolls.
    hero.setSpellKnown(spell, true);
    hero.mana = 100;
}

static TestTape<WindowType> windowTape(CommonTapeRecorder &tapes) {
    return tapes.custom([] { return pGUIWindow_CurrentMenu ? pGUIWindow_CurrentMenu->eWindowType : WINDOW_NULL; });
}

static void openTownPortalBook(EngineController &game) {
    game.castSpell(0, SPELL_WATER_TOWN_PORTAL);
    game.tick(); // The cast takes effect.
    game.tick(); // The book opens on the next frame.
}

static void clickTown(EngineController &game, const mm8::TownPortalTown &town) {
    const Pointi click = town.iconPos + Pointi(10, 10); // Inside the smallest town icon.
    game.moveMouse(click);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, click);
    game.tick();
}

static TestTape<int> beaconCountTape(CommonTapeRecorder &tapes) {
    return tapes.custom([] {
        return static_cast<int>(std::ranges::count_if(pParty->pCharacters[0].vBeacons, [](const auto &beacon) { return beacon.has_value(); }));
    });
}

GAME_TEST(MM8TravelSpells, LloydsBeaconFailsInTheArena) {
    // Lloyd's Beacon opened its book in MM8's Arena, where the original fails the cast and spends nothing.
    createWaterCaster(game, SPELL_WATER_LLOYDS_BEACON);
    const MapId start = engine->_currentLoadedMapId;
    const MapId arena = pMapTable->GetMapInfo("d42.blv");
    ASSERT_EQ(std::to_underlying(arena), 53);
    // Native route 15 lands in d42 at (3840, 2880, 193), independently pinned by MM8TravelRules.OwnedExecutable.
    const std::array<std::pair<MapId, Vec3f>, 2> sites = {{{start, pParty->pos}, {arena, Vec3f(3840, 2880, 193)}}};
    auto windows = windowTape(tapes);
    auto mapTape = tapes.map();
    auto mpTape = charTapes.mp(0);
    auto recoveringTape = charTapes.isRecovering(0);
    auto beaconsTape = beaconCountTape(tapes);
    auto statusTape = tapes.statusBar();
    auto soundsTape = tapes.sounds();
    test.startTaping();
    game.tick(); // Record the initial state before the input changes it.

    for (const auto &[map, position] : sites) {
        game.teleportTo(map, position, 0);
        game.goToGame();
        game.castSpell(0, SPELL_WATER_LLOYDS_BEACON);
        game.tick(); // The cast takes effect.
        game.tick(); // A book that the cast opens appears on the next frame.
        game.goToGame();
    }

    EXPECT_EQ(windows, tape(WINDOW_NULL, WINDOW_SPELL_BOOK, WINDOW_NULL, WINDOW_LLOYDS_BEACON, WINDOW_NULL, WINDOW_SPELL_BOOK, WINDOW_NULL));
    EXPECT_EQ(mapTape, tape(start, arena));
    EXPECT_EQ(mpTape, tape(100));
    EXPECT_EQ(recoveringTape, tape(false));
    EXPECT_EQ(beaconsTape, tape(0));
    EXPECT_CONTAINS(statusTape, std::string("Spell failed"));
    EXPECT_CONTAINS(soundsTape.flatten(), MM8_SOUND_SPELL_FAIL);
}

GAME_TEST(MM8TravelSpells, TownPortalOffersOnlyTheNativeTownsWhoseFountainsWereDrunk) {
    // MM8's Town Portal book offered MM7's towns behind MM7's quest bits, so a town unlocked at its MM8 fountain
    // couldn't be picked.
    createWaterCaster(game, SPELL_WATER_TOWN_PORTAL);
    const MapId start = engine->_currentLoadedMapId;
    const mm8::TownPortalTown &ravenshore = nativeRavenshore;
    expectNativeTown(mm8::travelRules().townPortal[1], ravenshore);
    const MapId destination = pMapTable->GetMapInfo("out02.odm");
    ASSERT_EQ(std::to_underlying(destination), ravenshore.map);
    ASSERT_NE(destination, start);
    auto windows = windowTape(tapes);
    auto mapTape = tapes.map();
    auto positionTape = tapes.custom([] { return pParty->pos.xy(); });
    auto yawTape = tapes.custom([] { return pParty->_viewYaw; });
    auto mpTape = charTapes.mp(0);
    auto statusTape = tapes.statusBar();
    test.startTaping();
    game.tick(); // Record the initial state before the input changes it.

    openTownPortalBook(game);
    clickTown(game, ravenshore);
    EXPECT_EQ(windows.back(), WINDOW_TOWN_PORTAL); // Its fountain is still undrunk.
    game.goToGame();
    pParty->_questBits.set(static_cast<QuestBit>(ravenshore.questBit)); // Its fountain.
    openTownPortalBook(game);
    clickTown(game, ravenshore);
    game.skipLoadingScreen();
    game.tick();

    EXPECT_EQ(windows, tape(WINDOW_NULL, WINDOW_SPELL_BOOK, WINDOW_NULL, WINDOW_TOWN_PORTAL, WINDOW_NULL, WINDOW_SPELL_BOOK, WINDOW_NULL,
                            WINDOW_TOWN_PORTAL, WINDOW_NULL));
    EXPECT_EQ(mapTape, tape(start, destination));
    EXPECT_EQ(positionTape.back(), ravenshore.pos.toFloat().xy());
    EXPECT_EQ(yawTape.back(), ravenshore.yaw);
    EXPECT_EQ(mpTape, tape(100, 80));
    EXPECT_CONTAINS(statusTape, localization->format(LSTR_TOWN_PORTAL_TO_S, pMapTable->pInfos[destination].name));
}

GAME_TEST(MM8TravelSpells, TownPortalPlacesThePartyAtTheTownOnItsOwnMap) {
    // MM8's Town Portal book had no native town on the party's own map, so the Dagger Wound town couldn't be picked
    // from Dagger Wound.
    createWaterCaster(game, SPELL_WATER_TOWN_PORTAL);
    const mm8::TownPortalTown &daggerWound = nativeDaggerWound;
    expectNativeTown(mm8::travelRules().townPortal[5], daggerWound);
    const MapId start = engine->_currentLoadedMapId;
    ASSERT_EQ(static_cast<MapId>(daggerWound.map), start);
    pParty->_questBits.set(static_cast<QuestBit>(daggerWound.questBit)); // Its fountain.
    auto windows = windowTape(tapes);
    auto mapTape = tapes.map();
    auto positionTape = tapes.custom([] { return pParty->pos.xy(); });
    auto yawTape = tapes.custom([] { return pParty->_viewYaw; });
    auto mpTape = charTapes.mp(0);
    test.startTaping();
    game.tick(); // Record the initial state before the input changes it.

    openTownPortalBook(game);
    clickTown(game, daggerWound);

    EXPECT_EQ(windows, tape(WINDOW_NULL, WINDOW_SPELL_BOOK, WINDOW_NULL, WINDOW_TOWN_PORTAL, WINDOW_NULL));
    EXPECT_EQ(mapTape, tape(start));
    EXPECT_EQ(positionTape.back(), daggerWound.pos.toFloat().xy());
    EXPECT_EQ(yawTape.back(), daggerWound.yaw);
    EXPECT_EQ(mpTape, tape(100, 80));
}

GAME_TEST(MM8TravelSpells, LloydsBeaconBookAnswersAtItsNativeTabsAndSlots) {
    // MM8's Lloyd's Beacon book kept MM7's tab and slot hit boxes, so clicks on the native book's tabs and slots missed.
    createWaterCaster(game, SPELL_WATER_LLOYDS_BEACON);
    const Pointi setTab = {493, 49}; // Inside the native Set Beacon tab at (483, 39).
    const Pointi recallTab = {493, 101}; // Inside the native Recall Beacon tab at (483, 91).
    const Pointi centerSlot = {266, 239}; // Middle of native slot 2 at (220, 205).
    auto windows = windowTape(tapes);
    auto beaconTape = charTapes.hasBeacon(0, 2);
    auto beaconsTape = beaconCountTape(tapes);
    auto mpTape = charTapes.mp(0);
    auto titlesTape = tapes.titleLines();
    auto quadsTape = tapes.hudQuads();
    test.startTaping();
    game.tick(); // Record the initial state before the input changes it.

    game.castSpell(0, SPELL_WATER_LLOYDS_BEACON);
    game.tick(); // The cast takes effect.
    game.tick(); // The book opens on the next frame.
    game.pressAndReleaseButton(BUTTON_LEFT, recallTab);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, centerSlot); // An empty slot recalls nothing.
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, setTab);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, centerSlot);
    game.tick();
    game.tick(); // The book closes on the frame after the beacon is set.

    EXPECT_EQ(windows, tape(WINDOW_NULL, WINDOW_SPELL_BOOK, WINDOW_NULL, WINDOW_LLOYDS_BEACON, WINDOW_NULL));
    EXPECT_EQ(beaconTape, tape(false, true));
    EXPECT_EQ(beaconsTape, tape(0, 1));
    EXPECT_EQ(mpTape, tape(100, 70));
    const auto titles = titlesTape.flatten();
    for (LstrId title : {LSTR_SET_BEACON, LSTR_RECALL_BEACON})
        EXPECT_TRUE(std::ranges::any_of(titles, [&](const DrawnLine &line) { return line.text == localization->str(title); })) << localization->str(title);
    const auto quads = quadsTape.flatten();
    EXPECT_TRUE(std::ranges::any_of(quads, [](const DrawnQuad &quad) { return quad.texture == "irbgrnd" && quad.position == Pointi(0, 0); }));
}

GAME_TEST(MM8TravelSpells, DISABLED_CaptureNativeTravel) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *stem = std::getenv("MM8_TRAVEL_CAPTURE_STEM");
    ASSERT_NE(stem, nullptr);
    const auto capture = [&](std::string_view name, bool preserveScreen = true) {
        const std::string path = fmt::format("{}-{}.png", stem, name);
        ASSERT_TRUE(isOffscreenCapturePath(path.c_str()));
        test.stopTaping(); // Explicit offscreen redraw must not accumulate in the next input frame's tapes.
        writeOffscreenCapture(path.c_str(), drawOffscreenGameFrame(game, preserveScreen));
        test.startTaping();
    };
    createWaterCaster(game, SPELL_WATER_LLOYDS_BEACON); // Existing explicit GM Water/spell/mana fixture.
    Character &hero = pParty->pCharacters[0];
    auto titlesTape = tapes.titleLines();
    auto quadsTape = tapes.hudQuads();
    test.startTaping();
    game.tick();
    const auto expectLloydTitle = [&](bool recalling) {
        const auto &lines = titlesTape.back();
        EXPECT_TRUE(std::ranges::any_of(lines, [&](const DrawnLine &line) {
            return line.text == localization->str(recalling ? LSTR_RECALL_BEACON : LSTR_SET_BEACON);
        }));
        EXPECT_EQ(std::ranges::count_if(lines, [](const DrawnLine &line) {
            return line.text == localization->str(LSTR_AVAILABLE);
        }), recalling ? 0 : 5);
    };
    game.castSpell(0, SPELL_WATER_LLOYDS_BEACON);
    game.tick(2);
    ASSERT_TRUE(pGUIWindow_CurrentMenu);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_LLOYDS_BEACON);
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(493, 49)); // Select Set through its native tab before labelling the frame.
    game.tick();
    game.moveMouse({620, 460});
    game.tick();
    expectLloydTitle(false);
    capture("lloyd-set-empty");
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(493, 101)); // Native Recall tab.
    game.tick();
    expectLloydTitle(true);
    capture("lloyd-recall-empty");
    const int manaBeforeEmptyRecall = hero.mana;
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(266, 239)); // Empty native slot 2 recalls nothing.
    game.tick();
    ASSERT_TRUE(pGUIWindow_CurrentMenu);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_LLOYDS_BEACON);
    EXPECT_EQ(hero.mana, manaBeforeEmptyRecall);
    EXPECT_EQ(std::ranges::count_if(hero.vBeacons, [](const auto &value) { return value.has_value(); }), 0);
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(493, 49)); // Native Set tab.
    game.tick();
    const int manaBeforeSet = hero.mana;
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(266, 239));
    game.tick(2);
    ASSERT_TRUE(hero.vBeacons[2].has_value());
    EXPECT_EQ(hero.mana, manaBeforeSet - 30);
    for (int frame = 0; frame < 600 && hero.timeToRecovery > 0_ticks; ++frame)
        game.tick();
    ASSERT_EQ(hero.timeToRecovery, 0_ticks);
    game.castSpell(0, SPELL_WATER_LLOYDS_BEACON);
    game.tick(2);
    ASSERT_TRUE(pGUIWindow_CurrentMenu);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_LLOYDS_BEACON);
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(493, 101));
    game.tick();
    game.moveMouse({620, 460});
    game.tick();
    expectLloydTitle(true);
    EXPECT_TRUE(std::ranges::any_of(titlesTape.back(), [&](const DrawnLine &line) {
        return line.text == pMapTable->pInfos[engine->_currentLoadedMapId].name;
    }));
    capture("lloyd-recall-stored");
    game.goToGame();
    hero.setSpellKnown(SPELL_WATER_TOWN_PORTAL, true); // The same explicit spell fixture as the regular provider tests.
    // Independent owned-MM8-Rel.exe oracle: rows 0x4FEA98, icons 0x503B48/0x503B54,
    // and quest-bit immediates 0x431BBA..0x431BD8. These are not copied from the live UI state.
    const std::array<Vec3i, 6> nativePositions = {{{-8, 15447, 448}, {10296, -12283, 1}, {-1632, -1630, -2239},
                                                {2579, -1597, 384}, {-7088, -15860, 97}, {7924, 5335, 737}}};
    constexpr std::array<int, 6> nativeYaws = {512, 0, 776, 512, 0, 897};
    constexpr std::array<int, 6> nativeMaps = {3, 2, 35, 13, 6, 1};
    constexpr std::array<int, 6> nativeQuestBits = {181, 180, 184, 183, 182, 185};
    const std::array<Pointi, 6> nativeIcons = {{{269, 36}, {274, 174}, {14, 298}, {204, 348}, {444, 127}, {460, 303}}};
    constexpr std::array<std::string_view, 6> nativeTextures = {"tpharmndy", "tpelf", "tpwarlock", "tpisland", "tpheaven", "tphell"};
    ASSERT_EQ(mm8::travelRules().townPortal.size(), nativeMaps.size());
    for (size_t i = 0; i < nativeMaps.size(); ++i) {
        SCOPED_TRACE(i);
        const auto &row = mm8::travelRules().townPortal[i];
        EXPECT_EQ(row.pos, nativePositions[i]);
        EXPECT_EQ(row.yaw, nativeYaws[i]);
        EXPECT_EQ(row.pitch, 0);
        EXPECT_EQ(row.map, nativeMaps[i]);
        EXPECT_EQ(row.questBit, nativeQuestBits[i]);
        EXPECT_EQ(row.iconPos, nativeIcons[i]);
    }
    const auto &town = mm8::travelRules().townPortal[1];
    const MapId destination = pMapTable->GetMapInfo("out02.odm"); // Native row 1: Ravenshore.
    ASSERT_EQ(std::to_underlying(destination), 2);
    ASSERT_FALSE(pParty->_questBits.test(static_cast<QuestBit>(nativeQuestBits[1])));
    const int manaBeforePortal = hero.mana;
    openTownPortalBook(game);
    ASSERT_TRUE(pGUIWindow_CurrentMenu);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_TOWN_PORTAL);
    for (size_t i = 0; i < nativeMaps.size(); ++i) {
        const auto marker = std::ranges::find(pGUIWindow_CurrentMenu->vButtons, fmt::format("TownPortalBook_Marker{}", i), &GUIButton::id);
        EXPECT_EQ(marker != pGUIWindow_CurrentMenu->vButtons.end(), pParty->_questBits.test(static_cast<QuestBit>(nativeQuestBits[i])));
    }
    capture("town-portal-locked");
    clickTown(game, town);
    ASSERT_TRUE(pGUIWindow_CurrentMenu);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_TOWN_PORTAL);
    EXPECT_EQ(hero.mana, manaBeforePortal);
    game.goToGame();
    for (int bit : nativeQuestBits)
        pParty->_questBits.set(static_cast<QuestBit>(bit)); // Explicit six-fountain permissions, not walked acquisition.
    openTownPortalBook(game);
    ASSERT_TRUE(pGUIWindow_CurrentMenu);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_TOWN_PORTAL);
    for (size_t i = 0; i < nativeMaps.size(); ++i) {
        SCOPED_TRACE(i);
        const auto marker = std::ranges::find(pGUIWindow_CurrentMenu->vButtons, fmt::format("TownPortalBook_Marker{}", i), &GUIButton::id);
        ASSERT_NE(marker, pGUIWindow_CurrentMenu->vButtons.end());
        EXPECT_EQ((*marker)->rect.topLeft(), nativeIcons[i]);
        EXPECT_EQ((*marker)->msg_param, i);
        game.moveMouse(nativeIcons[i] + Pointi(10, 10));
        game.tick();
        EXPECT_TRUE(std::ranges::any_of(quadsTape.back(), [&](const DrawnQuad &quad) {
            return quad.texture == nativeTextures[i] && quad.position == nativeIcons[i];
        }));
    }
    game.moveMouse(nativeIcons[1] + Pointi(10, 10));
    game.tick();
    capture("town-portal-unlocked");
    clickTown(game, town);
    game.skipLoadingScreen();
    game.tick();
    EXPECT_EQ(engine->_currentLoadedMapId, destination);
    EXPECT_EQ(pParty->pos.xy(), Vec3f(10296, -12283, 1).xy());
    EXPECT_EQ(pParty->_viewYaw, 0);
    EXPECT_EQ(pParty->_viewPitch, 0);
    EXPECT_EQ(pParty->pCharacters[0].mana, manaBeforePortal - 20);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    capture("town-portal-arrival", false);
}
