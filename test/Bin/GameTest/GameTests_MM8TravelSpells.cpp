#include <algorithm>
#include <array>
#include <string>
#include <utility>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8TravelRules.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Spells/SpellEnums.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIWindow.h"

static constexpr SoundId MM8_SOUND_SPELL_FAIL = static_cast<SoundId>(142);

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
    const mm8::TransportRoute &arenaArrival = mm8::travelRules().routes[15];
    ASSERT_EQ(arenaArrival.map, std::to_underlying(arena));
    const std::array<std::pair<MapId, Vec3f>, 2> sites = {{{start, pParty->pos}, {arena, arenaArrival.pos.toFloat()}}};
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
    const mm8::TownPortalTown &ravenshore = mm8::travelRules().townPortal[1];
    const MapId destination = static_cast<MapId>(ravenshore.map);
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
    const mm8::TownPortalTown &daggerWound = mm8::travelRules().townPortal[5];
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
