#include <unistd.h>

#include <array>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <string_view>

#include "Testing/Game/GameTest.h"

#include "Application/GameConfig.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/MM6/MM6MapTransition.h"
#include "Engine/Graphics/Image.h"
#include "Engine/MM6/MM6FirstMapManualSave.h"
#include "Engine/MM6/MM6TravelSpells.h"
#include "Engine/Party.h"
#include "Engine/Spells/SpellEnumFunctions.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/UIRest.h"

#include "Utility/ScopeGuard.h"
#include "Utility/Sha256.h"

#include "MM6MapEntranceForTest.h"

static constexpr int SORCERER = 2;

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


static std::array<bool, 5> beaconSlots() {
    std::array<bool, 5> result;
    for (int i = 0; i < 5; i++)
        result[i] = pParty->pCharacters[SORCERER].vBeacons[i].has_value();
    return result;
}

static std::filesystem::path createTempProfile() {
    const auto tempRoot = std::filesystem::canonical(std::filesystem::temp_directory_path());
    std::string created = (tempRoot / "mm6-restart-beacon-XXXXXX").string();
    if (!mkdtemp(created.data()))
        throw std::runtime_error("Can't create a temporary MM6 profile");
    return std::filesystem::canonical(created);
}

static void teleportToShippedEntrance(EngineController &game, MapId map) {
    const auto entrance = findShippedMM6Entrance(pMapTable->pInfos[map].fileName);
    game.runGameRoutine([&] {
        engine->_pendingTransition = entrance ? MapDestination(map, entrance->placement) : MapDestination(map, MAP_START_POINT_PARTY);
        engineFlags |= ENGINE_SKIP_NEXT_WORLD_UPDATE;
        uGameState = GAME_STATE_CHANGE_LOCATION;
        onMapLeave();
        mm6::leaveMap(map);
    });
    game.tick();
    game.skipLoadingScreen();
    game.tick();
}

static void waitForCaster(EngineController &game) {
    for (int frame = 0; pParty->pCharacters[SORCERER].timeToRecovery > 0_ticks && frame < 1000; frame++)
        game.tick();
}

static void setBeaconThroughInput(EngineController &game, int slot) {
    castFromSpellbook(game, SPELL_WATER_LLOYDS_BEACON);
    game.tick();
    game.pressGuiButton(fmt::format("LloydsBook_Slot{}", slot));
    game.tick(2); // The set message queues the book's close for the next frame.
}

static void recallThroughInput(EngineController &game, int slot) {
    castFromSpellbook(game, SPELL_WATER_LLOYDS_BEACON);
    game.tick();
    game.pressGuiButton("LloydsBook_Recall");
    game.tick();
    game.pressGuiButton(fmt::format("LloydsBook_Slot{}", slot));
    game.tick();
}

GAME_TEST(MM6Beacons, SetWalkAndRecall) {
    // Lloyd's Beacon was unavailable. A Water novice can mark a place, walk away and recall to it.
    auto positionTape = tapes.custom([] { return pParty->pos; });
    auto beaconPositionTape = tapes.custom([] {
        const auto &beacon = pParty->pCharacters[SORCERER].vBeacons[0];
        return beacon ? beacon->_partyPos : Vec3f();
    });
    auto slotsTape = tapes.custom(beaconSlots);
    auto mpTape = charTapes.mp(SORCERER);
    auto mapTape = tapes.map();
    startNewGameThroughInput(game);
    teachSorcerer(SPELL_WATER_LLOYDS_BEACON, CombinedSkillValue(10, MASTERY_NOVICE));
    test.startTaping();

    setBeaconThroughInput(game, 0);
    game.pressKey(PlatformKey::KEY_UP);
    waitForCaster(game);
    game.releaseKey(PlatformKey::KEY_UP);
    recallThroughInput(game, 0);

    EXPECT_EQ(slotsTape, tape(std::array<bool, 5>{}, std::array<bool, 5>{true, false, false, false, false}));
    EXPECT_EQ(mpTape, tape(100, 70, 40));
    EXPECT_EQ(mapTape, tape(pMapTable->GetMapInfo("oute3.odm")));
    EXPECT_GT(positionTape.size(), 2u);
    EXPECT_EQ(positionTape.back(), beaconPositionTape.back());
}

GAME_TEST(MM6Beacons, SavedBeaconKeepsItsDestinationAndPreview) {
    // Saving with a beacon used to refuse the save. Loading it must restore the preview and a working destination.
    const auto profile = createTempProfile();
    MM_AT_SCOPE_EXIT(mm6::disarmFirstMapManualSave(); mm6::testing::setNativeProfileRootForTest({}); std::filesystem::remove_all(profile));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });
    auto slotsTape = tapes.custom(beaconSlots);
    auto mapTape = tapes.map();
    auto previewTape = tapes.custom([] {
        const auto &beacon = pParty->pCharacters[SORCERER].vBeacons[0];
        return beacon ? sha256(std::string_view(reinterpret_cast<const char *>(beacon->image->rgba().pixels().data()), beacon->image->rgba().pixels().size_bytes())) : std::string();
    });
    auto mpTape = charTapes.mp(SORCERER);
    startNewGameThroughInput(game);
    teachSorcerer(SPELL_WATER_LLOYDS_BEACON, CombinedSkillValue(10, MASTERY_MASTER));
    test.startTaping();

    setBeaconThroughInput(game, 0);
    waitForCaster(game);
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick();
    game.teleportTo(pMapTable->GetMapInfo("oute2.odm"), Vec3f(4688, -17668, 192), 270);
    setBeaconThroughInput(game, 0);
    waitForCaster(game);
    game.pressAndReleaseKey(PlatformKey::KEY_F9);
    game.skipLoadingScreen();
    game.tick();
    game.teleportTo(pMapTable->GetMapInfo("outd3.odm"), Vec3f(22450, -10000, 164), 0);
    recallThroughInput(game, 0);
    game.skipLoadingScreen();
    game.tick();

    const MapId start = pMapTable->GetMapInfo("oute3.odm");
    EXPECT_EQ(mapTape, tape(start, pMapTable->GetMapInfo("oute2.odm"), start, pMapTable->GetMapInfo("outd3.odm"), start));
    EXPECT_EQ(slotsTape, tape(std::array<bool, 5>{}, std::array<bool, 5>{true, false, false, false, false}));
    EXPECT_EQ(previewTape.size(), 2u);
    EXPECT_EQ(mpTape, tape(100, 70, 40, 70, 40));
}

GAME_TEST(MM6Beacons, NormalBeaconExpiresAfterAnHourPerPoint) {
    // Novice beacons must expire after hours, rather than the shared book's weeks.
    auto slotsTape = tapes.custom(beaconSlots);
    auto mpTape = charTapes.mp(SORCERER);
    startNewGameThroughInput(game);
    teachSorcerer(SPELL_WATER_LLOYDS_BEACON, CombinedSkillValue(1, MASTERY_NOVICE));
    test.startTaping();

    setBeaconThroughInput(game, 0);
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    game.pressGuiButton("Rest_Wait1Hour");
    game.tick();
    for (int frame = 0; remainingRestTime > 0_ticks && frame < 1000; frame++)
        game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    castFromSpellbook(game, SPELL_WATER_LLOYDS_BEACON);
    game.tick();

    EXPECT_EQ(slotsTape, tape(std::array<bool, 5>{}, std::array<bool, 5>{true, false, false, false, false}, std::array<bool, 5>{}));
    EXPECT_EQ(mpTape, tape(100, 70));
}

GAME_TEST(MM6Beacons, ForbiddenMapsKeepTheSpellPoints) {
    // Lloyd's Beacon fails on the two maps named by the original cast routine and leaves no beacon or cost.
    for (std::uint32_t address : {0x4BE360u, 0x4BE354u}) {
        test.prepareForNextTest();
        auto mpTape = charTapes.mp(SORCERER);
        auto mapTape = tapes.map();
        auto slotsTape = tapes.custom(beaconSlots);
        auto statusTape = tapes.statusBar();
        startNewGameThroughInput(game);
        teachSorcerer(SPELL_WATER_LLOYDS_BEACON, CombinedSkillValue(10, MASTERY_MASTER));
        engine->config->debug.NoDamage.setValue(true);
        const MapId blocked = pMapTable->GetMapInfo(mm6::executable().string(address).value());
        teleportToShippedEntrance(game, blocked);
        test.startTaping();

        castFromSpellbook(game, SPELL_WATER_LLOYDS_BEACON);

        EXPECT_EQ(mpTape, tape(100));
        EXPECT_EQ(mapTape, tape(blocked));
        EXPECT_EQ(slotsTape, tape(std::array<bool, 5>{}));
        EXPECT_EQ(statusTape.back(), "Spell failed");
    }
}

GAME_TEST(MM6TravelSpells, FirstMapHouseTownSurvivesQuickLoad) {
    // The first-map v5 capture silently omitted the last house town when saving through the quick-save key.
    const auto profile = createTempProfile();
    MM_AT_SCOPE_EXIT(mm6::disarmFirstMapManualSave(); mm6::testing::setNativeProfileRootForTest({}); std::filesystem::remove_all(profile));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });
    auto lastTownTape = tapes.custom([] { return pParty->mm6LastTown; });
    auto mapTape = tapes.map();
    startNewGameThroughInput(game);
    test.startTaping();

    game.teleportTo(pMapTable->GetMapInfo("oute3.odm"), Vec3f(-9744, -1862, 700), 90);
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick();
    game.teleportTo(pMapTable->GetMapInfo("oute2.odm"), Vec3f(4688, -17668, 192), 270);
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    game.pressAndReleaseKey(PlatformKey::KEY_F9);
    game.skipLoadingScreen();
    game.tick();

    const MapId sorpigal = pMapTable->GetMapInfo("oute3.odm");
    const MapId mist = pMapTable->GetMapInfo("oute2.odm");
    EXPECT_EQ(lastTownTape, tape(MAP_INVALID, sorpigal, mist, sorpigal));
    EXPECT_EQ(mapTape, tape(sorpigal, mist, sorpigal));
}
