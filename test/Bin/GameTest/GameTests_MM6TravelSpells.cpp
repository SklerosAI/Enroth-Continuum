#include <unistd.h>

#include <algorithm>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Application/GameConfig.h"

#include "Engine/Engine.h"
#include "Engine/MM6/MM6FirstMapManualSave.h"
#include "Engine/MM6/MM6TravelSpells.h"
#include "Engine/Party.h"
#include "Engine/Spells/SpellEnumFunctions.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Timer.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/UISaveLoad.h"

#include "Utility/ScopeGuard.h"

static constexpr int SORCERER = 2;
static const Vec3f kJezebelHouseDoor(4688, -17668, 192); // In front of Jezebel's house on the Misty Islands, facing south.
static const Vec3f kCastleIronfistEastEdge(22450, -10000, 164);
static const Vec3f kGuildDoor(-5384, -1276, 700); // New Sorpigal's elemental guild, facing it at yaw 1536.

static void startNewGameThroughInput(EngineController &game) {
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

static void teachSorcerer(SpellId spell, CombinedSkillValue value) {
    Character &sorcerer = pParty->pCharacters[SORCERER];
    sorcerer.pActiveSkills[skillForSpell(spell)] = value;
    sorcerer.bHaveSpell[spell] = true;
    sorcerer.mana = 100;
}

static void castFromSpellbook(EngineController &game, SpellId spell) {
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_3);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_C);
    game.tick();
    game.pressGuiButton(fmt::format("SpellBook_School{}", std::to_underlying(magicSchoolForSpell(spell))));
    game.tick();
    game.pressGuiButton(fmt::format("SpellBook_Spell{}", spellIndexInMagicSchool(spell)));
    game.tick();
    game.pressGuiButton(fmt::format("SpellBook_Spell{}", spellIndexInMagicSchool(spell))); // A second click casts it.
    game.tick(2); // The book closes, the spell takes effect on the next frame.
}

static void visitJezebel(EngineController &game) {
    game.teleportTo(pMapTable->GetMapInfo("oute2.odm"), kJezebelHouseDoor, 270);
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
}

static const mm6::TownPortalDestination &townOn(std::string_view mapName) {
    const MapId map = pMapTable->GetMapInfo(mapName);
    const auto &towns = mm6::townPortalDestinations();
    const auto town = std::ranges::find(towns, map, &mm6::TownPortalDestination::map);
    if (town == towns.end())
        throw std::runtime_error("No Town Portal town on that map");
    return *town;
}

static std::filesystem::path createTempProfile() {
    const std::filesystem::path tempRoot = std::filesystem::canonical(std::filesystem::temp_directory_path());
    std::string created = (tempRoot / "mm6-restart-portal-XXXXXX").string();
    if (!mkdtemp(created.data()))
        throw std::runtime_error("Can't create a temporary MM6 profile");
    return std::filesystem::canonical(created);
}

GAME_TEST(MM6TravelSpells, TownPortalTakesThePartyToTheLastTown) {
    // MM6 Town Portal could not be cast. At Normal it takes the party to the town where it last walked into a house.
    auto mapTape = tapes.map();
    auto positionTape = tapes.custom([] { return pParty->pos; });
    auto lastTownTape = tapes.custom([] { return pParty->mm6LastTown; });
    auto mpTape = charTapes.mp(SORCERER);
    auto recoveringTape = charTapes.areRecovering();
    auto statusTape = tapes.statusBar();
    startNewGameThroughInput(game);
    teachSorcerer(mm6::SPELL_TOWN_PORTAL, CombinedSkillValue(10, MASTERY_NOVICE));
    test.startTaping();

    visitJezebel(game);
    game.teleportTo(pMapTable->GetMapInfo("outd3.odm"), kCastleIronfistEastEdge, 0);
    castFromSpellbook(game, mm6::SPELL_TOWN_PORTAL);
    game.skipLoadingScreen();
    game.tick();

    const MapId oute2 = pMapTable->GetMapInfo("oute2.odm");
    EXPECT_EQ(mapTape, tape(pMapTable->GetMapInfo("oute3.odm"), oute2, pMapTable->GetMapInfo("outd3.odm"), oute2));
    EXPECT_EQ(positionTape.back(), townOn("oute2.odm").position);
    EXPECT_EQ(lastTownTape, tape(MAP_INVALID, oute2));
    EXPECT_EQ(mpTape, tape(100, 80));
    EXPECT_EQ(recoveringTape.back(), std::vector<bool>({false, false, true, false}));
    EXPECT_NE(statusTape.back(), "Spell failed");
}

GAME_TEST(MM6TravelSpells, TownPortalMasterPicksATown) {
    // MM6 Town Portal could not be cast. At Master it opens MM6's town screen, and the town picked there costs the spell
    // points.
    auto mapTape = tapes.map();
    auto positionTape = tapes.custom([] { return pParty->pos; });
    auto windowTape = tapes.custom([] { return pGUIWindow_CurrentMenu ? pGUIWindow_CurrentMenu->eWindowType : WINDOW_NULL; });
    auto mpTape = charTapes.mp(SORCERER);
    auto recoveringTape = charTapes.custom(SORCERER, [](const Character &character) { return character.timeToRecovery > 0_ticks; });
    auto statusTape = tapes.statusBar();
    startNewGameThroughInput(game);
    teachSorcerer(mm6::SPELL_TOWN_PORTAL, CombinedSkillValue(10, MASTERY_MASTER));
    test.startTaping();

    castFromSpellbook(game, mm6::SPELL_TOWN_PORTAL);
    game.tick(); // The town screen opens on the next frame.
    game.hoverGuiButton("TownPortalBook_Marker3");
    game.tick();
    game.pressGuiButton("TownPortalBook_Marker3");
    game.tick();
    game.skipLoadingScreen();
    game.tick();

    EXPECT_EQ(mapTape, tape(pMapTable->GetMapInfo("oute3.odm"), pMapTable->GetMapInfo("outc2.odm")));
    EXPECT_EQ(positionTape.back(), townOn("outc2.odm").position);
    EXPECT_EQ(windowTape, tape(WINDOW_NULL, WINDOW_SPELL_BOOK, WINDOW_NULL, WINDOW_TOWN_PORTAL, WINDOW_NULL));
    EXPECT_EQ(mpTape, tape(100, 80));
    EXPECT_EQ(recoveringTape, tape(false, true));
    EXPECT_CONTAINS(statusTape, "Town Portal to Free Haven");
}

GAME_TEST(MM6TravelSpells, ClosingTheTownScreenCostsNoTurn) {
    // Closing MM6's Master Town Portal screen without picking a town cost the caster a turn. With
    // `gameplay.fix_travel_spells` it costs nothing, as in the GrayFace patch.
    auto windowTape = tapes.custom([] { return pGUIWindow_CurrentMenu ? pGUIWindow_CurrentMenu->eWindowType : WINDOW_NULL; });
    auto mpTape = charTapes.mp(SORCERER);
    auto pausedTape = tapes.custom([] { return gameTimer->isPaused(); });
    auto recoveringTape = charTapes.custom(SORCERER, [](const Character &character) { return character.timeToRecovery > 0_ticks; });
    startNewGameThroughInput(game);
    test.startTaping();

    for (bool fix : {false, true}) {
        engine->config->gameplay.FixTravelSpells.setValue(fix);
        teachSorcerer(mm6::SPELL_TOWN_PORTAL, CombinedSkillValue(10, MASTERY_MASTER));
        castFromSpellbook(game, mm6::SPELL_TOWN_PORTAL);
        game.tick(); // The town screen opens on the next frame.
        EXPECT_EQ(pausedTape.back(), fix);
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
        EXPECT_EQ(windowTape.back(), WINDOW_NULL) << fix;
        EXPECT_EQ(recoveringTape.back(), !fix) << fix;
        game.tick(100); // The caster recovers.
    }

    EXPECT_EQ(mpTape.max(), 100);
    EXPECT_EQ(mpTape.min(), 100);
}

GAME_TEST(MM6TravelSpells, TownPortalNormalFailsIndoors) {
    // MM6 Town Portal at Normal works outdoors only, indoors it fails and costs nothing.
    auto mapTape = tapes.map();
    auto mpTape = charTapes.mp(SORCERER);
    auto statusTape = tapes.statusBar();
    startNewGameThroughInput(game);
    teachSorcerer(mm6::SPELL_TOWN_PORTAL, CombinedSkillValue(10, MASTERY_NOVICE));
    game.teleportTo(pMapTable->GetMapInfo("d02.blv"), Vec3f(16406, -19669, 864.5f), 0);
    test.startTaping();

    castFromSpellbook(game, mm6::SPELL_TOWN_PORTAL);

    EXPECT_EQ(mapTape, tape(pMapTable->GetMapInfo("d02.blv")));
    EXPECT_EQ(mpTape, tape(100));
    EXPECT_EQ(statusTape.back(), "Spell failed");
}

GAME_TEST(MM6TravelSpells, LastTownSurvivesAQuickLoad) {
    // MM6 saves had no room for the town Town Portal goes to.
    const std::filesystem::path profile = createTempProfile();
    MM_AT_SCOPE_EXIT(std::filesystem::remove_all(profile));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });
    auto mapTape = tapes.map();
    auto lastTownTape = tapes.custom([] { return pParty->mm6LastTown; });
    startNewGameThroughInput(game);
    test.startTaping();

    visitJezebel(game);
    game.teleportTo(pMapTable->GetMapInfo("outd3.odm"), kCastleIronfistEastEdge, 0);
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick();
    game.teleportTo(pMapTable->GetMapInfo("oute3.odm"), kGuildDoor, 1536);
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_F9);
    game.skipLoadingScreen();
    game.tick();
    teachSorcerer(mm6::SPELL_TOWN_PORTAL, CombinedSkillValue(10, MASTERY_NOVICE));
    castFromSpellbook(game, mm6::SPELL_TOWN_PORTAL);
    game.skipLoadingScreen();
    game.tick();

    const MapId oute2 = pMapTable->GetMapInfo("oute2.odm");
    const MapId outd3 = pMapTable->GetMapInfo("outd3.odm");
    const MapId oute3 = pMapTable->GetMapInfo("oute3.odm");
    EXPECT_EQ(mapTape, tape(oute3, oute2, outd3, oute3, outd3, oute2));
    EXPECT_EQ(lastTownTape, tape(MAP_INVALID, oute2, oute3, oute2));
    game.runGameRoutine([&] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    });
}

GAME_TEST(MM6TravelSpells, MasterAutosaveKeepsTheUnspentCast) {
    // Master Town Portal's autosave used to keep the recovery already charged for the cast.
    const std::filesystem::path profile = createTempProfile();
    MM_AT_SCOPE_EXIT(std::filesystem::remove_all(profile));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });
    auto mapTape = tapes.map();
    auto mpTape = charTapes.mp(SORCERER);
    auto recoveringTape = charTapes.custom(SORCERER, [](const Character &character) { return character.timeToRecovery > 0_ticks; });
    startNewGameThroughInput(game);
    teachSorcerer(mm6::SPELL_TOWN_PORTAL, CombinedSkillValue(10, MASTERY_MASTER));
    test.startTaping();

    castFromSpellbook(game, mm6::SPELL_TOWN_PORTAL);
    game.tick();
    game.pressGuiButton("TownPortalBook_Marker3");
    game.tick();
    game.skipLoadingScreen();
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_LoadGame");
    game.tick(3);
    const auto &slots = saveLoadMenu()->slots();
    const auto saved = std::ranges::find(slots, std::string("autosave.ec6"), &SavegameSlot::fileName);
    ASSERT_NE(saved, slots.end());
    game.pressGuiButton(fmt::format("LoadMenu_Slot{}", saved - slots.begin()));
    game.tick(2);
    game.pressGuiButton("LoadMenu_Load");
    game.skipLoadingScreen();
    game.tick();

    EXPECT_EQ(mapTape, tape(pMapTable->GetMapInfo("oute3.odm"), pMapTable->GetMapInfo("outc2.odm"), pMapTable->GetMapInfo("oute3.odm")));
    EXPECT_EQ(mpTape, tape(100, 80, 100));
    EXPECT_EQ(recoveringTape, tape(false, true, false));
    game.runGameRoutine([] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    });
}
