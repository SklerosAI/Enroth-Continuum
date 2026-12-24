#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <stdexcept>
#include <string>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "ArtifactMinimapTestHelpers.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Viewport.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Localization.h"
#include "Engine/MM6/MM6FirstMapManualSave.h"
#include "Engine/MM6/MM6ArtifactCollection.h"
#include "Engine/MM6/MM6ChestTitleState.h"
#include "Engine/MM6/MM6RandomTreasure.h"
#include "Engine/SaveLoad.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Party.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/UIRest.h"
#include "GUI/UI/UISaveLoad.h"

#include "Library/Environment/Interface/Environment.h"

#include "Utility/Math/TrigLut.h"
#include "Utility/ScopeGuard.h"
#include "Utility/ScopedRollback.h"

#include "MM6CampaignChain.h"
#include "MM6SideQuests.h"

static constexpr std::uint32_t hiveArtifactLuck = 4; // Chest luck that rolls artifact 415 into the hive's chest 4 at tier 6, and no other artifact.
static constexpr ItemId hiveArtifact = static_cast<ItemId>(415);
static constexpr std::uint32_t merlinLuck = 17; // Chest luck that rolls artifact 404, Merlin, at tier 6.
static constexpr ItemId merlin = static_cast<ItemId>(404);

struct ScopedAllArtifacts {
    // Sets the MM6 All Artifacts switch the way Atlas does, and clears it when the test is done with it.
    explicit ScopedAllArtifacts(bool on) {
        environment->setenv("ENROTH_MM6_ALL_ARTIFACTS", on ? "1" : "0");
    }
    ~ScopedAllArtifacts() {
        environment->setenv("ENROTH_MM6_ALL_ARTIFACTS", "");
    }
    std::unique_ptr<Environment> environment = Environment::createStandardEnvironment();
};

static std::filesystem::path ownerOnlyProfile() {
    const char *value = std::getenv("ENROTH_MM6_RESTART_PROFILE");
    if (!value || !*value)
        return {};
    const std::filesystem::path root = std::filesystem::canonical(std::filesystem::path(value));
    if (root.parent_path() != std::filesystem::canonical(std::filesystem::temp_directory_path()) ||
        !root.filename().string().starts_with("mm6-restart-") ||
        (std::filesystem::status(root).permissions() &
         (std::filesystem::perms::group_all | std::filesystem::perms::others_all)) != std::filesystem::perms::none)
        throw std::runtime_error("MM6 artifact ledger test needs an owner-only system-temp profile");
    return root;
}

static bool enabled(std::string_view value) {
    const char *flag = std::getenv("ENROTH_MM6_ALL_ARTIFACTS_SAVE_ENABLE");
    return flag && std::string_view(flag) == value;
}

static void startNewGameThroughInput(EngineController &game) {
    // Each character takes its first three optional skills and up to three points in every attribute, then the party
    // enters the first map.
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

static std::vector<int> chestArtifacts(int chestId) {
    std::vector<int> result;
    for (InventoryEntry entry : vChests[chestId].inventory.entries())
        if (std::to_underlying(entry->itemId) >= 400 && std::to_underlying(entry->itemId) <= 429)
            result.push_back(std::to_underlying(entry->itemId));
    return result;
}

static int generatedArtifacts() {
    return std::ranges::count(mm6::chestTitleState().generatedArtifactFlags, 1);
}

static void restDays(EngineController &game, int days) {
    // Rests and heals once a day in the rest screen, then waits there for the next dawn, that many days.
    for (int day = 0; day < days; day++) {
        for (std::string_view button : {"Rest_RestAndHeal", "Rest_WaitTillDawn"}) {
            game.pressAndReleaseKey(PlatformKey::KEY_R);
            game.tick();
            game.pressGuiButton(button);
            game.tick();
            while (currentRestType != REST_NONE)
                game.tick(); // The hours pass.
            if (current_screen_type == SCREEN_REST) {
                game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
                game.tick();
            }
        }
    }
}

static void openHiveChest4(EngineController &game) {
    // The party arrives next to the hive's chest 4 with the chest luck that rolls artifact 415 there, and opens it.
    const bool defer = engine->config->gameplay.FixPotentialArtifactMinimap.value();
    engine->config->gameplay.FixPotentialArtifactMinimap.setValue(false);
    mm6::chestTitleState().lcgState = hiveArtifactLuck;
    game.teleportTo(pMapTable->GetMapInfo("hive.blv"), Vec3f(-3000, 4182, -1777), 0, -20); // West of chest 4, looking down at it.
    engine->config->gameplay.FixPotentialArtifactMinimap.setValue(defer);
    game.pointMouseAtFace(2960);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
}

static void waitForHiveRespawn(EngineController &game) {
    // The party rests a week in the Oracle, where no random encounters come, for the hive to refill.
    game.teleportTo(pMapTable->GetMapInfo("oracle.blv"), Vec3f(-1408, 900, -512), 90);
    pParty->SetFood(14); // Seven rests at two food each, a new party has seven.
    restDays(game, 7);
}

static void killGreatWyrmAndLoot(EngineController &game) {
    // A Great Wyrm, whose loot is gold and a level-6 item of any kind, stands in front of the party at 1 HP. The party
    // hits it until it dies, waits for it to fall, and clicks the corpse.
    const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    Actor *wyrm = game.spawnMonster(pParty->pos + ahead * 400, static_cast<MonsterId>(39), SPAWN_DUMMY);
    wyrm->hp = 1;
    const int wyrmId = wyrm->id;
    for (int frame = 0; frame < 300 && !pActors[wyrmId].IsNotAlive(); frame++) { // Blows can miss.
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
    }
    for (int frame = 0; frame < 100 && pActors[wyrmId].aiState != Dead; frame++) // The wyrm falls.
        game.tick();
    game.pointMouseAtActor(wyrmId);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
}

static void pickUpArtifacts(int first, int last) {
    // Declared fixture: the party rolled these artifacts elsewhere and picked them up.
    mm6::initializeArtifactCollection();
    for (int index = first; index <= last; index++) {
        mm6::chestTitleState().generatedArtifactFlags[index] = 1;
        mm6::artifactCollection().collected[index] = 1;
    }
}

GAME_TEST(MM6AllArtifacts, ArtifactRollsPastTheCap) {
    // MM6 rolls no random artifact once the party picked up 13. With the All Artifacts mod a tier-6 roll still gives a
    // new one, and without it the cap holds.
    for (bool modOn : {true, false}) {
        SCOPED_TRACE(fmt::format("modOn={}", modOn));
        test.prepareForNextTest();
        ScopedAllArtifacts mod(modOn);
        const MapId hive = pMapTable->GetMapInfo("hive.blv");
        auto artifactTape = tapes.custom([=] { return engine->_currentLoadedMapId == hive ? std::optional(chestArtifacts(4)) : std::nullopt; });
        auto generatedTape = tapes.custom([] { return generatedArtifacts(); });
        auto screenTape = tapes.screen();
        startNewGameThroughInput(game);
        test.startTaping();

        pickUpArtifacts(0, 12);
        openHiveChest4(game);

        EXPECT_EQ(screenTape.back(), SCREEN_CHEST);
        EXPECT_EQ(artifactTape.back(), modOn ? std::vector{415} : std::vector<int>());
        EXPECT_EQ(generatedTape, modOn ? tape(13, 14) : tape(13));
    }
}

GAME_TEST(MM6AllArtifacts, ArtifactsLeftInChestsDontCountTowardTheCap) {
    // Without the All Artifacts mod, 13 artifacts rolled into chests and left there should not stop a tier-6 roll, and
    // 13 the party picked up should.
    for (bool pickedUp : {false, true}) {
        SCOPED_TRACE(fmt::format("pickedUp={}", pickedUp));
        test.prepareForNextTest();
        ScopedAllArtifacts mod(false);
        const MapId hive = pMapTable->GetMapInfo("hive.blv");
        auto artifactTape = tapes.custom([=] { return engine->_currentLoadedMapId == hive ? std::optional(chestArtifacts(4)) : std::nullopt; });
        auto generatedTape = tapes.custom([] { return generatedArtifacts(); });
        startNewGameThroughInput(game);
        test.startTaping();

        if (pickedUp) {
            pickUpArtifacts(0, 12);
        } else {
            for (int index = 0; index < 13; index++)
                mm6::chestTitleState().generatedArtifactFlags[index] = 1; // Declared fixture: artifacts 400 to 412 wait in chests elsewhere.
        }
        openHiveChest4(game);

        EXPECT_EQ(artifactTape.back(), pickedUp ? std::vector<int>() : std::vector{415});
        EXPECT_EQ(generatedTape, pickedUp ? tape(13) : tape(13, 14));
    }
}

GAME_TEST(MM6AllArtifacts, ArtifactInAnotherChestNeverRollsTwice) {
    // With the All Artifacts mod a chest rolled a second copy of an artifact that waited uncollected in another chest.
    // With the mod on or off the hive's chest 4 should roll no artifact while 415 exists elsewhere.
    for (bool modOn : {false, true}) {
        SCOPED_TRACE(fmt::format("modOn={}", modOn));
        test.prepareForNextTest();
        ScopedAllArtifacts mod(modOn);
        const MapId hive = pMapTable->GetMapInfo("hive.blv");
        auto artifactTape = tapes.custom([=] { return engine->_currentLoadedMapId == hive ? std::optional(chestArtifacts(4)) : std::nullopt; });
        auto generatedTape = tapes.custom([] { return generatedArtifacts(); });
        startNewGameThroughInput(game);
        test.startTaping();

        mm6::chestTitleState().generatedArtifactFlags[415 - 400] = 1; // Declared fixture: 415 waits in a chest elsewhere.
        openHiveChest4(game);

        EXPECT_EQ(artifactTape.back(), std::vector<int>());
        EXPECT_EQ(generatedTape, tape(1));
    }
}

GAME_TEST(MM6AllArtifacts, MonsterLootRollsPastTheCap) {
    // With the All Artifacts mod a monster's tier-6 loot still gives a new artifact once the party picked up 13, and
    // without it the cap holds.
    for (bool modOn : {true, false}) {
        SCOPED_TRACE(fmt::format("modOn={}", modOn));
        test.prepareForNextTest();
        ScopedAllArtifacts mod(modOn);
        auto merlinTape = tapes.custom([] { return pParty->hasItem(merlin) || pParty->pPickedItem.itemId == merlin; });
        auto generatedTape = tapes.custom([] { return generatedArtifacts(); });
        startNewGameThroughInput(game);
        engine->config->debug.NoDamage.setValue(true); // The wyrm breathes on the party.
        test.startTaping();

        pickUpArtifacts(13, 25);
        mm6::chestTitleState().lcgState = merlinLuck;
        killGreatWyrmAndLoot(game);

        EXPECT_EQ(merlinTape, modOn ? tape(false, true) : tape(false));
        EXPECT_EQ(generatedTape, modOn ? tape(13, 14) : tape(13));
    }
}

GAME_TEST(MM6AllArtifacts, RefillKeepsAnArtifactLeftInAChest) {
    // An artifact the party saw in a chest and left there was thrown away when the map refilled. With the All Artifacts
    // mod it should still be in the chest after the refill, one the party took should not come back, and without the
    // mod the artifact left in the chest is gone. It stays generated throughout.
    struct Case {
        bool modOn;
        bool take;
        bool kept;
    };
    for (Case c : {Case{true, false, true}, Case{true, true, false}, Case{false, false, false}}) {
        SCOPED_TRACE(fmt::format("modOn={} take={}", c.modOn, c.take));
        test.prepareForNextTest();
        ScopedAllArtifacts mod(c.modOn);
        const MapId hive = pMapTable->GetMapInfo("hive.blv");
        auto artifactTape = tapes.custom([=] { return engine->_currentLoadedMapId == hive ? std::optional(chestArtifacts(4)) : std::nullopt; });
        auto respawnTape = tapes.custom([=] { return engine->_currentLoadedMapId == hive ? std::optional(pIndoor->dlv.respawnCount) : std::nullopt; });
        auto carriedTape = charTapes.hasItem(0, hiveArtifact);
        auto collectedTape = tapes.custom([] { return mm6::artifactCollection().collected[415 - 400]; });
        auto generatedTape = tapes.custom([] { return generatedArtifacts(); });
        startNewGameThroughInput(game);
        test.startTaping();

        openHiveChest4(game);
        if (c.take) {
            takeMM6CampaignChainChestItem(game, 4, hiveArtifact);
        } else {
            game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
            game.tick();
        }
        waitForHiveRespawn(game);
        openHiveChest4(game);

        EXPECT_EQ(respawnTape, tape(std::optional<int>(), 0, std::nullopt, 1));
        EXPECT_EQ(artifactTape.back(), c.kept ? std::vector{415} : std::vector<int>());
        EXPECT_CONTAINS(artifactTape, std::optional(std::vector{415}));
        EXPECT_EQ(carriedTape, c.take ? tape(false, true) : tape(false));
        EXPECT_EQ(collectedTape, c.modOn && c.take ? tape(0, 1) : tape(0));
        EXPECT_EQ(generatedTape, tape(0, 1));
    }
}

GAME_TEST(MM6AllArtifacts, DragoonsKeepRefillDoesNotPutMordredBackInItsChest) {
    // Mordred, which Dragoons' Keep keeps in a chest, was back in the chest after the party had taken it and the keep
    // refilled, a second Mordred.
    constexpr ItemId mordred = static_cast<ItemId>(400);
    constexpr int mordredChest = 10;
    constexpr int mordredChestEvent = 29;
    auto &fix = engine->config->gameplay.FixPersistentArtifactLoot;
    const bool initial = fix.value();
    ScopeGuard restore([&] { fix.setValue(initial); });
    for (const auto &[fixed, modOn] : {std::pair(true, false), std::pair(true, true), std::pair(false, false)}) {
        SCOPED_TRACE(fmt::format("fixed={} modOn={}", fixed, modOn));
        test.prepareForNextTest();
        fix.setValue(fixed);
        ScopedAllArtifacts mod(modOn);
        startNewGameThroughInput(game);
        engine->config->debug.NoActors.setValue(true); // The keep's monsters would get in the way.
        engine->config->debug.NoDamage.setValue(true); // The chest's trap would hurt the party.
        const MapId keep = pMapTable->GetMapInfo("d10.blv");
        const MapId sorpigal = pMapTable->GetMapInfo("oute3.odm");
        game.teleportTo(keep, Vec3f(), 0);
        ScopedRollback refill(&pMapTable->pInfos[keep].respawnIntervalDays, 0u); // The keep refills on every visit.
        auto chestTape = tapes.custom([=] {
            return engine->_currentLoadedMapId == keep ? std::optional(chestArtifacts(mordredChest)) : std::nullopt;
        });
        auto carriedTape = tapes.totalItemCount(mordred);
        auto mapTape = tapes.map();
        test.startTaping();
        game.tick();

        const auto openChest = [&] {
            clickMM6CampaignChainIndoorEventFace(game, mordredChestEvent); // The trap goes off, and the chest stays shut.
            clickMM6CampaignChainIndoorEventFace(game, mordredChestEvent);
            ASSERT_EQ(current_screen_type, SCREEN_CHEST);
        };
        openChest();
        takeMM6CampaignChainChestItem(game, mordredChest, mordred);
        game.teleportTo(sorpigal, Vec3f(), 0);
        game.teleportTo(keep, Vec3f(), 0);
        openChest();

        EXPECT_EQ(mapTape, tape(keep, sorpigal, keep));
        EXPECT_EQ(carriedTape, tape(0, 1));
        EXPECT_EQ(chestTape, tape<std::optional<std::vector<int>>>(std::vector{400}, std::vector<int>(), std::nullopt,
                                                                   fixed ? std::vector<int>() : std::vector{400}));
    }
}

GAME_TEST(MM6AllArtifacts, DragonsLairRefillKeepsArtifactsOnTheGroundAndOnAWyrmCorpse) {
    // A refill used to discard the corpse holding an artifact. The corpse keeps it in either mode, and All
    // Artifacts keeps the separate ground relic.
    constexpr ItemId artifact = static_cast<ItemId>(400);
    constexpr ItemId relic = static_cast<ItemId>(420);
    for (bool modOn : {false, true}) {
        SCOPED_TRACE(fmt::format("modOn={}", modOn));
        test.prepareForNextTest();
        ScopedAllArtifacts mod(modOn);
        startNewGameThroughInput(game);
        engine->config->debug.NoDamage.setValue(true); // The lair's dragons breathe on the party.
        enterMM6SideQuestDungeon(game, "outc3.odm", 93, "zddb01.blv");
        const MapId lair = engine->_currentLoadedMapId;
        ScopedRollback refill(&pMapTable->pInfos[lair].respawnIntervalDays, 0u); // The lair refills on every visit.
        auto corpseTape = tapes.custom([=] {
            return std::ranges::count_if(pActors, [=](const Actor &actor) {
                return actor.aiState == Dead && actor.carriedItemId == artifact;
            });
        });
        auto artifactTape = tapes.mapItemCount(artifact);
        auto relicTape = tapes.mapItemCount(relic);
        auto mapTape = tapes.map();
        test.startTaping();
        game.tick();

        pParty->setHoldingItem(Item(relic)); // Declared fixture: the party holds a relic.
        game.pressAndReleaseButton(BUTTON_LEFT, pViewport.center()); // Throws it.
        game.tick();
        const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
        Actor *wyrm = game.spawnMonster(pParty->pos + ahead * 400, static_cast<MonsterId>(39), SPAWN_DUMMY);
        wyrm->hp = 1;
        wyrm->carriedItemId = artifact; // Declared fixture: the wyrm carries an artifact.
        for (int frame = 0; frame < 300 && wyrm->aiState != Dead; frame++) { // Blows can miss, then the wyrm falls.
            game.pressAndReleaseKey(PlatformKey::KEY_A);
            game.tick();
        }
        enterMM6SideQuestDungeon(game, "outc3.odm", 93, "zddb01.blv"); // Out to the lair's door and back in.

        EXPECT_EQ(mapTape, tape(lair, pMapTable->GetMapInfo("outc3.odm"), lair));
        EXPECT_EQ(corpseTape, tape(0, 1, 0, 1));
        EXPECT_EQ(artifactTape, tape(0));
        EXPECT_EQ(relicTape, modOn ? tape(0, 1, 0, 1) : tape(0, 1, 0));
    }
}

GAME_TEST(MM6AllArtifacts, WizardEyeShowsArtifactsInPurple) {
    // With the All Artifacts mod, Wizard Eye at Normal shows an artifact in a chest, a relic on the ground and an
    // artifact on a corpse as purple dots on the minimap, and none for a monster that still carries its artifact.
    // Without the mod the minimap shows no purple.
    for (bool modOn : {false, true}) {
        SCOPED_TRACE(fmt::format("modOn={}", modOn));
        test.prepareForNextTest();
        ScopedAllArtifacts mod(modOn);
        startNewGameThroughInput(game);
        engine->config->debug.NoDamage.setValue(true); // The hive's monsters attack the party.
        const MapId hive = pMapTable->GetMapInfo("hive.blv");
        const Vec3f nextToChest(-3000, 4182, -1777); // West of chest 4, on a ledge above a ramp that runs south.
        mm6::chestTitleState().lcgState = hiveArtifactLuck;
        engine->config->gameplay.FixPotentialArtifactMinimap.setValue(false);
        game.teleportTo(hive, nextToChest, 0);
        engine->config->gameplay.FixPotentialArtifactMinimap.setValue(true);
        pParty->pPartyBuffs[PARTY_BUFF_WIZARD_EYE].Apply(pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_NOVICE, 0, 0, -1);
        auto segments = tapes.lineSegments();
        auto purple = [&] { // Purple lines in each distinct frame.
            return segments.map([](const AccessibleVector<DrawnSegment> &frame) {
                return static_cast<int>(frame.count([](const DrawnSegment &segment) { return segment.color == ui_game_minimap_artifact_color; }));
            }).unique();
        };
        auto chestTape = tapes.custom([] { return chestArtifacts(4); });
        auto relicTape = tapes.mapItemCount(static_cast<ItemId>(420));
        auto corpseTape = tapes.custom([] {
            return std::ranges::count_if(pActors, [](const Actor &actor) { return actor.aiState == Dead && actor.carriedItemId == static_cast<ItemId>(400); });
        });
        test.startTaping();

        game.teleportTo(hive, nextToChest, 270); // Turns down the ramp.
        pParty->setHoldingItem(Item(static_cast<ItemId>(420))); // Declared fixture: the party holds a relic.
        game.pressAndReleaseButton(BUTTON_LEFT, pViewport.center()); // Throws it.
        game.tick();
        const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
        Actor *wyrm = game.spawnMonster(pParty->pos + ahead * 400, static_cast<MonsterId>(39), SPAWN_DUMMY);
        wyrm->hp = 1;
        wyrm->carriedItemId = static_cast<ItemId>(400); // Declared fixture: the wyrm carries an artifact.
        for (int frame = 0; frame < 300 && wyrm->aiState != Dead; frame++) { // Blows can miss, then the wyrm falls.
            game.pressAndReleaseKey(PlatformKey::KEY_A);
            game.tick();
        }

        EXPECT_EQ(chestTape, tape(std::vector{415}));
        EXPECT_EQ(relicTape, tape(0, 1));
        EXPECT_EQ(corpseTape, tape(0, 1));
        if (modOn) {
            ASSERT_EQ(purple().size(), 3); // The chest, then the ground item, then the corpse add a dot each.
            EXPECT_GT(purple().front(), 0);
            EXPECT_TRUE(std::ranges::all_of(purple().adjacentDeltas(), [](int delta) { return delta > 0; }));
        } else {
            EXPECT_EQ(purple(), tape(0));
        }
    }
}

GAME_TEST(MM6AllArtifacts, WizardEyeShowsPotentialArtifactsInLilac) {
    // Wizard Eye shows the Hive chest's unresolved treasure and tier-six corpses in lilac with All Artifacts enabled.
    using artifact_minimap_test::artifactDotAt;
    using artifact_minimap_test::checkCorpse;
    using artifact_minimap_test::grantWizardEye;
    using artifact_minimap_test::hasArtifact;
    using artifact_minimap_test::hasTierSixMarker;
    for (bool modOn : {false, true}) {
        SCOPED_TRACE(modOn);
        test.prepareForNextTest();
        ScopedAllArtifacts mod(modOn);
        startNewGameThroughInput(game);
        engine->config->debug.NoDamage.setValue(true);
        const auto lines = tapes.lineSegments();
        ASSERT_NO_FATAL_FAILURE(checkCorpse(game, test, tapes, lines, static_cast<MonsterId>(39), static_cast<ItemId>(420), modOn));

        const MapId hive = pMapTable->GetMapInfo("hive.blv");
        game.teleportTo(hive, Vec3f(-3000, 4182, -1777), 0, -20);
        pParty->activeCharacter().setSkillValue(SKILL_TRAP_DISARM, CombinedSkillValue(10, MASTERY_MASTER));
        ASSERT_TRUE(vChests[4].position);
        const Vec3f position = *vChests[4].position;
        grantWizardEye();
        const auto marker = tapes.custom([] { return hasTierSixMarker(vChests[4]); });
        const auto artifact = tapes.custom([] { return hasArtifact(vChests[4]); });
        const auto screen = tapes.screen();
        test.startTaping();
        game.tick();
        EXPECT_EQ(marker.back(), modOn);
        EXPECT_EQ(artifactDotAt(lines.back(), position), modOn ? std::optional(colorTable.Lilac) : std::nullopt);

        game.pointMouseAtFace(2960);
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick();
        ASSERT_EQ(screen.back(), SCREEN_CHEST);
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
        EXPECT_EQ(screen, tape(SCREEN_GAME, SCREEN_CHEST, SCREEN_GAME));
        EXPECT_EQ(marker, modOn ? tape(true, false) : tape(false));
        EXPECT_EQ(artifactDotAt(lines.back(), position), modOn && artifact.back() ? std::optional(ui_game_minimap_artifact_color) : std::nullopt);
    }
}

GAME_TEST(MM6AllArtifactsHeadless, DISABLED_LedgerSavesWithTheParty) {
    // With the All Artifacts mod a party takes artifact 415 from the hive's chest 4, waits a week in the Oracle and saves
    // carrying it, the first half of the ledger round trip.
    if (!enabled("strict-artifact-ledger-write"))
        GTEST_SKIP() << "Run only as the artifact ledger write child of the first-map gate";
    const std::filesystem::path profile = ownerOnlyProfile();
    if (profile.empty())
        GTEST_SKIP() << "Set ENROTH_MM6_RESTART_PROFILE to an owner-only profile";
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);
    ASSERT_NE(dynamic_cast<NullRenderer *>(render), nullptr);
    const std::filesystem::path slot = profile / "saves/save000.ec6";
    ASSERT_FALSE(std::filesystem::exists(slot));
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });
    ScopedAllArtifacts mod(true);
    auto statusTape = tapes.statusBar();
    auto carriedTape = charTapes.hasItem(0, hiveArtifact);
    auto collectedTape = tapes.custom([] { return mm6::artifactCollection().collected[415 - 400]; });
    startNewGameThroughInput(game);
    test.startTaping();

    openHiveChest4(game);
    takeMM6CampaignChainChestItem(game, 4, hiveArtifact);
    waitForHiveRespawn(game);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_SaveGame");
    game.tick(2);
    game.doubleClickGuiButton("SaveMenu_Slot0"); // The new save slot.
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_A);
    game.tick();
    game.pressGuiButton("SaveMenu_Save");
    game.tick(3); // The button animates for a frame, then posts the save for the next one.

    EXPECT_EQ(carriedTape, tape(false, true));
    EXPECT_EQ(collectedTape, tape(0, 1));
    EXPECT_CONTAINS(statusTape, localization->str(LSTR_GAME_SAVED));
    EXPECT_TRUE(std::filesystem::is_regular_file(slot));
    game.runGameRoutine([&] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    });
}

GAME_TEST(MM6AllArtifactsHeadless, DISABLED_LedgerComesBackInFreshProcess) {
    // A fresh MM6 process with the All Artifacts mod loads the slot with artifact 415 in the backpack and still knows the
    // party collected it, so the refilled hive's chest 4 doesn't roll it again with the luck that rolled it the first
    // time.
    if (!enabled("strict-artifact-ledger-reload"))
        GTEST_SKIP() << "Run only after the artifact ledger write child of the first-map gate";
    const std::filesystem::path profile = ownerOnlyProfile();
    if (profile.empty())
        GTEST_SKIP() << "Set ENROTH_MM6_RESTART_PROFILE to an owner-only profile";
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);
    ASSERT_NE(dynamic_cast<NullRenderer *>(render), nullptr);
    game.runGameRoutine([&] { mm6::testing::setNativeProfileRootForTest(profile); });
    ScopedAllArtifacts mod(true);
    const MapId hive = pMapTable->GetMapInfo("hive.blv");
    auto screenTape = tapes.screen();
    auto artifactTape = tapes.custom([=] { return engine->_currentLoadedMapId == hive ? std::optional(chestArtifacts(4)) : std::nullopt; });
    auto respawnTape = tapes.custom([=] { return engine->_currentLoadedMapId == hive ? std::optional(pIndoor->dlv.respawnCount) : std::nullopt; });
    auto carriedTape = charTapes.hasItem(0, hiveArtifact);
    test.startTaping();

    game.pressGuiButton("MainMenu_LoadGame");
    game.tick(4);
    ASSERT_EQ(screenTape.back(), SCREEN_LOADGAME);
    const auto &slots = saveLoadMenu()->slots();
    const auto saved = std::ranges::find(slots, "save000.ec6", [](const auto &entry) { return entry.fileName; });
    ASSERT_NE(saved, slots.end());
    game.pressGuiButton(fmt::format("LoadMenu_Slot{}", saved - slots.begin()));
    game.tick(2);
    game.pressGuiButton("LoadMenu_Load");
    game.skipLoadingScreen();
    game.tick();
    ASSERT_EQ(screenTape.back(), SCREEN_GAME);
    openHiveChest4(game);

    EXPECT_EQ(screenTape.back(), SCREEN_CHEST);
    EXPECT_EQ(respawnTape.back(), 1);
    EXPECT_EQ(artifactTape.back(), std::vector<int>());
    EXPECT_EQ(carriedTape, tape(false, true));
    game.runGameRoutine([&] {
        mm6::disarmFirstMapManualSave();
        mm6::testing::setNativeProfileRootForTest({});
    });
}

GAME_TEST(MM6AllArtifacts, UnvisitedFixedChestExcludesItsArtifactFromRandomLoot) {
    // Random treasure could generate an artifact from an unvisited dungeon's fixed chest.
    ScopedAllArtifacts mod(true);
    startNewGameThroughInput(game);
    auto generated = tapes.custom([] { return mm6::chestTitleState().generatedArtifactFlags[0]; });
    test.startTaping();
    game.tick();

    mm6::chestTitleState().lcgState = 1256; // Tier-six luck that picks item 400 when it is eligible.
    const Item item = mm6::generateTitleItem(ITEM_TREASURE_LEVEL_6, RANDOM_ITEM_ANY);
    game.tick();

    EXPECT_NE(item.itemId, static_cast<ItemId>(400));
    EXPECT_EQ(generated, tape(uint8_t{0}));
}
