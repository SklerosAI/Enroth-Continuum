#include <algorithm>
#include <array>
#include <string>
#include <utility>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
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
        game.tick(); // The book opens on the next frame.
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
