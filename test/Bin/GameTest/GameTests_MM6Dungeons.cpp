#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <numbers>
#include <optional>
#include <ranges>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Application/GameConfig.h"

#include "Engine/Engine.h"
#include "Engine/Evt/MM6MapByteState.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Viewport.h"
#include "Engine/MM6/MM6GameArchives.h"
#include "Engine/MM6/MM6ChestMapLoadRoute.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Resources/LOD.h"
#include "Engine/Localization.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Objects/Monsters.h"
#include "Engine/Party.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Tables/ChestTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UIRest.h"

#include "Library/Color/ColorTable.h"
#include "Library/FileSystem/Memory/MemoryFileSystem.h"
#include "Library/Lod/LodWriter.h"

#include "Utility/Exception.h"
#include "Utility/ScopeGuard.h"
#include "Utility/String/Ascii.h"
#include "Utility/Streams/BlobOutputStream.h"
#include "Utility/System/Path.h"

#include "MM6CampaignChain.h"
#include "MM6MapEntranceForTest.h"

static Blob referenceMapArchive(std::string_view name = {}) {
    const char *reference = std::getenv("ENROTH_MM6_PATCH_REFERENCE");
    assert(reference);
    Blob result;
    BlobOutputStream stream(&result, "reference.games.lod");
    LodWriter writer(&stream, {LOD_VERSION_MM6_GAME, "owner reference", "maps"});
    int count = 0;
    for (const auto &entry : std::filesystem::directory_iterator(std::filesystem::path(reference) / "games")) {
        if (!entry.is_regular_file())
            continue;
        const std::string filename = ascii::toLower(entry.path().filename().string());
        if (!name.empty() && filename != name)
            continue;
        if (!(filename.ends_with(".blv") || filename.ends_with(".dlv") || filename.ends_with(".odm") || filename.ends_with(".ddm")))
            continue;
        writer.write(filename, Blob::fromFile(Path(entry.path().string())));
        ++count;
    }
    if (!count)
        throw Exception("Local map reference is missing '{}'", name);
    writer.close();
    stream.close();
    return result;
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

static void confirmTransition(EngineController &game) {
    ASSERT_EQ(current_screen_type, SCREEN_INPUT_BLV);
    game.pressGuiButton("Transition_Yes");
    game.tick();
    game.skipLoadingScreen();
    game.tick();
}

static void enterD02(EngineController &game) {
    game.teleportTo(pMapTable->GetMapInfo("oute3.odm"), Vec3f(-21456, -286, 193), 90); // In front of the d02 door, facing it.
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    confirmTransition(game);
}

static void strengthenParty() {
    // Fixture for the dungeon walks, a new party can't clear a dungeon whose monsters all come for it.
    for (Character &character : pParty->pCharacters) {
        character.health = 2000;
        character._stats[ATTRIBUTE_MIGHT] = 200;
        character._stats[ATTRIBUTE_ACCURACY] = 200;
    }
}

static std::vector<int> monstersNearParty(float range) {
    std::vector<int> result;
    for (Actor &actor : pActors)
        if (!actor.IsNotAlive() && (actor.pos - pParty->pos).length() < range)
            result.push_back(actor.id);
    return result;
}

static bool partyUnhurtAt(int health) {
    return std::ranges::all_of(pParty->pCharacters, [health](const Character &character) { return character.health == health; });
}

static bool partyHurt() {
    return std::ranges::any_of(pParty->pCharacters, [](const Character &character) { return character.health < character.GetMaxHealth(); });
}

static bool standAwayFrom(EngineController &game, Vec3f target, float distance) {
    // On the floor of the target's sector, the given distance away from it and facing it. False when there's no floor.
    int targetSector = 0;
    GetIndoorFloorZ(target + Vec3f(0, 0, 40), &targetSector);
    for (Vec3f direction : {Vec3f(0, -1, 0), Vec3f(-1, 0, 0), Vec3f(0, 1, 0), Vec3f(1, 0, 0)}) {
        Vec3f position = target + distance * direction;
        int sectorId = 0;
        position.z = GetIndoorFloorZ(position + Vec3f(0, 0, 40), &sectorId);
        if (position.z == -30000 || sectorId != targetSector)
            continue;
        game.teleportTo(engine->_currentLoadedMapId, position, std::lround(std::atan2(-direction.y, -direction.x) * 180 / std::numbers::pi));
        return true;
    }
    return false;
}

static void fightUntilDead(EngineController &game, const std::vector<int> &actorIds) {
    // The party attacks the nearest of the monsters until all of them are dead, and steps up to one out of reach.
    for (int attack = 0; attack < 8000; attack++) {
        auto alive = actorIds | std::views::filter([](int id) { return !pActors[id].IsNotAlive(); });
        auto nearest = std::ranges::min_element(alive, {}, [](int id) { return (pActors[id].pos - pParty->pos).length(); });
        if (nearest == alive.end())
            return;
        if (attack % 20 == 0 && (pActors[*nearest].pos - pParty->pos).length() > 300)
            standAwayFrom(game, pActors[*nearest].pos, 150); // A flying monster can hang over no floor of its own sector.
        try {
            game.pointMouseAtActor(*nearest);
        } catch (const Exception &) {
            // The monster can be out of view for a frame, A still attacks then.
        }
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
    }
    FAIL() << "The monsters outlived eight thousand attacks";
}

static void restAndHeal(EngineController &game) {
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_REST);
    game.pressGuiButton("Rest_RestAndHeal");
    game.tick();
    while (currentRestType != REST_NONE)
        game.tick();
}

struct FacePlace {
    int faceId;
    Vec3f position;
    int yaw;
};

static std::vector<FacePlace> placesNearIndoorEventFace(int eventId) {
    // Floor spots in front of the wall faces of the event, then around all its faces, with the yaws that face them.
    std::vector<FacePlace> result;
    auto tryPlace = [&](int faceId, Vec2f offset) {
        const BLVFace &face = pIndoor->faces[faceId];
        Vec3f position = face.boundingBox.center() + Vec3f(offset.x, offset.y, 0);
        int sectorId = 0;
        position.z = GetIndoorFloorZ(position + Vec3f(0, 0, 40), &sectorId);
        if (position.z > -29000 && position.z <= face.boundingBox.z2 + 50 && position.z + 400 >= face.boundingBox.z1)
            result.push_back({faceId, position, static_cast<int>(std::lround(std::atan2(-offset.y, -offset.x) * 180 / std::numbers::pi))});
    };
    for (float distance : {150.0f, 250.0f, 100.0f, 350.0f}) {
        for (int faceId = 0; faceId < std::ssize(pIndoor->faces); faceId++) {
            const Vec2f normal = pIndoor->faces[faceId].facePlane.normal.xy();
            if (pIndoor->faces[faceId].eventId == eventId && normal.length() > 0.5f)
                tryPlace(faceId, normal / normal.length() * distance);
        }
    }
    for (float distance : {150.0f, 250.0f, 350.0f}) {
        for (int faceId = 0; faceId < std::ssize(pIndoor->faces); faceId++) {
            if (pIndoor->faces[faceId].eventId != eventId)
                continue;
            for (int angle = 0; angle < 360; angle += 45)
                tryPlace(faceId, Vec2f(std::cos(angle * std::numbers::pi / 180), std::sin(angle * std::numbers::pi / 180)) * distance);
        }
    }
    return result;
}

static void waitForActiveCharacter(EngineController &game) {
    for (int frame = 0; frame < 100 && !pParty->hasActiveCharacter(); frame++)
        game.tick(); // Nobody acts while recovering from the last blow.
}

static void useIndoorEventFace(EngineController &game, int eventId) {
    // Stands on the floor in front of a face of the event, faces it and presses Space.
    const auto places = placesNearIndoorEventFace(eventId);
    ASSERT_FALSE(places.empty()) << "No floor near a face of event " << eventId;
    game.teleportTo(engine->_currentLoadedMapId, places.front().position, places.front().yaw);
    waitForActiveCharacter(game);
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
}

static void clickIndoorEventFace(EngineController &game, int eventId) {
    // Stands on the floor near a face of the event, faces it and clicks it.
    const auto places = placesNearIndoorEventFace(eventId);
    ASSERT_FALSE(places.empty()) << "No floor near a face of event " << eventId;
    for (const FacePlace &place : places) {
        for (int pitch : {0, -25, 25}) {
            game.teleportTo(engine->_currentLoadedMapId, place.position, place.yaw, pitch);
            waitForActiveCharacter(game);
            try {
                game.pointMouseAtFace(place.faceId);
            } catch (const Exception &) {
                continue; // The face is off screen from here.
            }
            game.pressAndReleaseButton(BUTTON_LEFT);
            game.tick();
            return;
        }
    }
    useIndoorEventFace(game, eventId); // Space reaches a face the mouse can't point at from anywhere near.
}

static void stepOntoIndoorEventPlate(EngineController &game, int eventId) {
    // Drops the party onto the middle of the first floor face of the event.
    auto plate = std::ranges::find_if(pIndoor->faces, [&](const BLVFace &face) {
        return face.eventId == eventId && face.Pressure_Plate() && face.facePlane.normal.z > 0.9f;
    });
    ASSERT_NE(plate, pIndoor->faces.end());
    game.teleportTo(engine->_currentLoadedMapId, plate->boundingBox.center() + Vec3f(0, 0, 50), 0);
    game.tick();
}

static void killActor(EngineController &game, int actorId) {
    // Stands next to the monster and attacks it until it dies.
    for (int attack = 0; attack < 8000 && !pActors[actorId].IsNotAlive(); attack++) {
        if (attack % 20 == 0)
            standAwayFrom(game, pActors[actorId].pos, 150); // A flying monster can hang over no floor of its own sector.
        try {
            game.pointMouseAtActor(actorId);
        } catch (const Exception &) {
            // The monster can be out of view for a frame, A still attacks then.
        }
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
    }
    ASSERT_TRUE(pActors[actorId].IsNotAlive());
}

static std::vector<int> d02QuestBits() {
    // Potbello's candelabra, the spider queen, Angela and her rescue, and the candelabra chest's first opening.
    std::vector<int> result;
    for (int bit : {32, 34, 126, 130, 139})
        if (pParty->_questBits[static_cast<QuestBit>(bit)])
            result.push_back(bit);
    return result;
}

static void takeTownQuest(EngineController &game, int doorEvent, int npcId, int topicEvent) {
    useMM6CampaignChainEventFace(game, pMapTable->GetMapInfo("oute3.odm"), doorEvent);
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    talkToMM6CampaignChainNpc(game, npcId);
    ASSERT_TRUE(selectMM6CampaignChainTopic(game, topicEvent));
    leaveMM6CampaignChainHouse(game);
}

static void openChest(EngineController &game, int eventId) {
    // Clicks the chest. A failed disarm sets the trap off and leaves it shut, the next click opens it.
    SCOPED_TRACE(eventId);
    for (int attempt = 0; attempt < 3 && current_screen_type != SCREEN_CHEST; attempt++)
        clickIndoorEventFace(game, eventId);
    ASSERT_EQ(current_screen_type, SCREEN_CHEST);
}

static void takeChestItem(EngineController &game, int chestId, ItemId itemId) {
    // Picks the item up from the open chest, closes the chest and puts the item into the first backpack with room.
    ASSERT_EQ(current_screen_type, SCREEN_CHEST);
    InventoryEntry item = vChests[chestId].inventory.find(itemId);
    ASSERT_TRUE(item);
    game.pressAndReleaseButton(BUTTON_LEFT, chestTable[vChests[chestId].chestTypeId].inventoryOffset + item.geometry().topLeft() * 32 + Pointi(16, 16));
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    for (int character = 1; character <= 4 && pParty->pPickedItem.itemId != ITEM_NULL; character++) {
        game.pressGuiButton(fmt::format("Game_Character{}", character));
        game.tick();
    }
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
}

static ItemId firstNonGoldItem(int chestId) {
    for (InventoryEntry entry : vChests[chestId].inventory.entries())
        if (!entry->isGold())
            return entry->itemId;
    return ITEM_NULL;
}

static void waitUntilHour(EngineController &game, int hour) {
    // The party stands still while game time passes. A frame is 3 game seconds, so a day is 28800 frames.
    for (int frame = 0; frame < 28800; ++frame) {
        if (pParty->GetPlayingTime().toCivilTime().hour == hour)
            return;
        game.tick();
    }
    FAIL() << "Game time didn't reach " << hour << ":00 within a day";
}

static std::vector<int> d01QuestBits() {
    // Janice's Goblinwatch quest, and the keep unlocked.
    std::vector<int> result;
    for (int bit : {83, 300})
        if (pParty->_questBits[static_cast<QuestBit>(bit)])
            result.push_back(bit);
    return result;
}

GAME_TEST(MM6Dungeons, TempleBatsBiteTheParty) {
    // The Abandoned Temple's monsters never noticed the party. The bats of the entrance hall fly up and bite.
    startNewGameThroughInput(game);
    enterD02(game);
    auto hpTape = tapes.totalHp();
    auto huntersTape = tapes.custom([] {
        return std::ranges::count_if(pActors, [](const Actor &actor) { return actor.monsterInfo.hostilityType == HOSTILITY_LONG; });
    });
    test.startTaping();

    game.tick(100); // The bats fly up and bite.

    EXPECT_LT(hpTape.delta(), 0);
    EXPECT_GT(huntersTape.back(), 0);
}

GAME_TEST(MM6Dungeons, TempleEntranceRaisesTheAlert) {
    // The alert gems stayed green with the Abandoned Temple's bats in sight of the entrance.
    startNewGameThroughInput(game);
    enterD02(game);
    auto yellowTape = tapes.custom([] { return pParty->GetYellowAlert(); });
    test.startTaping();

    game.tick();

    EXPECT_EQ(yellowTape, tape(true));
}

GAME_TEST(MM6Dungeons, HittingAnUnawareMonsterCostsNoReputation) {
    // Hitting the Abandoned Temple's spider queen before she had moved cost 50 reputation. The monsters a map places
    // entered it friendly, until they set off on a walk.
    startNewGameThroughInput(game);
    enterD02(game);
    const int queen = 0;
    ASSERT_EQ(pActors[queen].monsterInfo.id, static_cast<MonsterId>(162)); // Huge Spider.
    ASSERT_TRUE(standAwayFrom(game, pActors[queen].pos, 300));
    auto hpTape = actorTapes.hp(queen);
    auto hostilityTape = actorTapes.custom(queen, [](const Actor &actor) { return actor.monsterInfo.hostilityType; });
    auto reputationTape = tapes.custom([] { return pParty->mm6Reputation; });
    test.startTaping();

    game.pointMouseAtActor(queen);
    for (int attack = 0; attack < 100 && hpTape.size() == 1; attack++) { // Blows can miss.
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
    }

    EXPECT_LT(hpTape.delta(), 0);
    EXPECT_EQ(hostilityTape, tape(HOSTILITY_LONG));
    EXPECT_EQ(reputationTape, tape(0));
}

GAME_TEST(MM6Dungeons, AngelaGreeting) {
    // Angela's conversation, which the plate under her opens, had no greeting. MM6 greets in every conversation.
    startNewGameThroughInput(game);
    enterD02(game);
    auto speechTape = tapes.speeches();
    auto screenTape = tapes.screen();
    test.startTaping();

    walkOntoMM6CampaignChainIndoorEventPlate(game, 14);

    EXPECT_EQ(screenTape, tape(SCREEN_GAME, SCREEN_NPC_DIALOGUE));
    EXPECT_EQ(speechTape.flatten(), tape(SPEECH_GOOD_DAY));
}

GAME_TEST(MM6Dungeons, LairOfTheWolfCorridorWallBlocksWalking) {
    // The party walked through a corridor wall in the Lair of the Wolf.
    // Fixture: no actors. The party walks along the corridor into its west wall, once in front of the panel it couldn't
    // pass and once in front of the panel it walked through.
    std::vector<float> stops;
    for (float y : {-12736.0f, -12864.0f}) {
        SCOPED_TRACE(y);
        test.prepareForNextTest();
        engine->config->debug.NoActors.setValue(true);
        startNewGameThroughInput(game);
        game.teleportTo(pMapTable->GetMapInfo("d17.blv"), Vec3f(1920, y, 1568), 180); // In the corridor, facing the wall.
        auto xTape = tapes.custom([] { return pParty->pos.x; });
        auto sectorTape = tapes.custom([] { return pIndoor->GetSector(pParty->pos); });
        test.startTaping();
        game.pressKey(PlatformKey::KEY_UP);
        game.tick(10); // The party walks up to the wall.
        game.releaseKey(PlatformKey::KEY_UP);
        EXPECT_EQ(sectorTape.size(), 1);
        EXPECT_GT(xTape.min(), 1792 + pParty->radius / 2); // Collision keeps the party a radius away from the wall.
        stops.push_back(xTape.back());
    }
    EXPECT_EQ(stops[0], stops[1]);
}

GAME_TEST(MM6Dungeons, WalkAndJumpUpTheSecretDoorRamp) {
    // Fixture: remove actors to isolate movement, then start below the real ramp behind Angela. The former dungeon
    // checks teleported directly to door faces and never crossed this 53-degree approach.
    for (bool jump : {false, true}) {
        SCOPED_TRACE(jump);
        test.prepareForNextTest();
        engine->config->debug.NoActors.setValue(true);
        startNewGameThroughInput(game);
        game.teleportTo(pMapTable->GetMapInfo("d02.blv"), Vec3f(3330, 7100, -1100), 90);
        game.tick(4);
        ASSERT_LT(pParty->pos.y, 7277);
        auto height = tapes.custom([] { return pParty->pos.z; });
        auto position = tapes.custom([] { return pParty->pos.y; });
        test.startTaping();
        game.pressKey(PlatformKey::KEY_UP);
        if (jump)
            game.pressAndReleaseKey(PlatformKey::KEY_X);
        for (int frame = 0; frame < 80 && pParty->pos.y < 7370; ++frame)
            game.tick();
        game.releaseKey(PlatformKey::KEY_UP);
        game.tick();
        EXPECT_GT(pParty->pos.y, 7370);
        EXPECT_GT(pParty->pos.z, -1020);
        game.tick(4);
        game.pressKey(PlatformKey::KEY_UP);
        game.tick(4);
        game.releaseKey(PlatformKey::KEY_UP);
        game.tick();
        EXPECT_LT(pParty->pos.y, 7462); // The closed door still blocks ordinary forward input.
        game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
        game.tick(30); // The actual secret door opens, without moving the party to the interaction point.
        game.pressKey(PlatformKey::KEY_UP);
        game.tick(12);
        game.releaseKey(PlatformKey::KEY_UP);
        EXPECT_GT(pParty->pos.y, 7550);
        EXPECT_GT(pParty->pos.z, -900);
        EXPECT_GT(position.back(), position.front());
        EXPECT_GT(height.back(), height.front());
    }
}

GAME_TEST(MM6Dungeons, SteepRockBesideTheSecretDoorStillBlocksWalking) {
    // Fixture: no actors, on the actual steeper rock beside the secret-door ramp, facing uphill.
    engine->config->debug.NoActors.setValue(true);
    startNewGameThroughInput(game);
    game.teleportTo(pMapTable->GetMapInfo("d02.blv"), Vec3f(3837, 7095, -978), 45);
    game.tick(2);
    ASSERT_EQ(pParty->floor_face_id, 1848);
    ASSERT_LT(pIndoor->faces[1848].facePlane.normal.z, 0.5f);
    const float before = pParty->pos.z;
    game.pressKey(PlatformKey::KEY_UP);
    game.tick(2);
    game.releaseKey(PlatformKey::KEY_UP);
    game.tick();
    EXPECT_LE(pParty->pos.z, before + 5);
}

GAME_TEST(MM6Dungeons, WallBesideTheSecretDoorStillBlocksWalking) {
    // Fixture: no actors, below the solid wall immediately beside the secret door, facing that wall.
    engine->config->debug.NoActors.setValue(true);
    startNewGameThroughInput(game);
    game.teleportTo(pMapTable->GetMapInfo("d02.blv"), Vec3f(3100, 7380, -850), 90);
    game.tick(8);
    ASSERT_LT(pParty->pos.y, 7462);
    game.pressKey(PlatformKey::KEY_UP);
    game.tick(12);
    game.releaseKey(PlatformKey::KEY_UP);
    game.tick();
    EXPECT_LT(pParty->pos.y, 7462);
    EXPECT_GT(pParty->pos.z, -1000); // Reaches the raised threshold, but cannot pass the wall beside it.
}

GAME_TEST(MM6Dungeons, LairOfTheWolfCorridorWallBlocksWalking) {
    // The party walked through a corridor wall in the Lair of the Wolf.
    // Fixture: no actors. The party walks along the corridor into its west wall, once in front of the panel it couldn't
    // pass and once in front of the panel it walked through.
    std::vector<float> stops;
    for (float y : {-12736.0f, -12864.0f}) {
        SCOPED_TRACE(y);
        test.prepareForNextTest();
        engine->config->debug.NoActors.setValue(true);
        startNewGameThroughInput(game);
        game.teleportTo(pMapTable->GetMapInfo("d17.blv"), Vec3f(1920, y, 1568), 180); // In the corridor, facing the wall.
        auto xTape = tapes.custom([] { return pParty->pos.x; });
        auto sectorTape = tapes.custom([] { return pIndoor->GetSector(pParty->pos); });
        test.startTaping();
        game.pressKey(PlatformKey::KEY_UP);
        game.tick(10); // The party walks up to the wall.
        game.releaseKey(PlatformKey::KEY_UP);
        EXPECT_EQ(sectorTape.size(), 1);
        EXPECT_GT(xTape.min(), 1792 + pParty->radius / 2); // Collision keeps the party a radius away from the wall.
        stops.push_back(xTape.back());
    }
    EXPECT_EQ(stops[0], stops[1]);
}

GAME_TEST(MM6Dungeons, RestNearAndFarFromMonsters) {
    // The Abandoned Temple's monsters never noticed the party, and the party could rest next to them. Now the bats of
    // the entrance hall bite and the party can't rest there. In the cage room, far from every monster, it rests and
    // heals.
    startNewGameThroughInput(game);
    enterD02(game);
    auto screenTape = tapes.screen();
    auto statusTape = tapes.statusBar();
    auto timeTape = tapes.time();
    auto hpTape = charTapes.hps();
    auto conditionTape = charTapes.conditions();
    test.startTaping();

    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    EXPECT_EQ(statusTape.back(), localization->str(LSTR_THERE_ARE_HOSTILE_ENEMIES_NEAR));
    EXPECT_EQ(screenTape.back(), SCREEN_GAME);
    for (int frame = 0; frame < 300 && !partyHurt(); frame++)
        game.tick(); // The bats fly up and bite.
    ASSERT_TRUE(partyHurt());

    ASSERT_TRUE(standAwayFrom(game, pLevelDecorations[106].vPosition, 150)); // In the cage room, by the first cage.
    ASSERT_TRUE(monstersNearParty(2560).empty());
    {
        // This subcase checks uninterrupted healing, not the map's independent random rest-encounter roll.
        // EncounterWakesOneSleeper separately verifies the native ambush route with encounters forced on.
        MapData &map = pMapTable->pInfos[engine->_currentLoadedMapId];
        const auto encounterChance = map.encounterChance;
        MM_AT_SCOPE_EXIT(map.encounterChance = encounterChance);
        map.encounterChance = 0;
        restAndHeal(game);
    }

    EXPECT_MISSES(statusTape, localization->str(LSTR_ENCOUNTER));
    EXPECT_CONTAINS(screenTape, SCREEN_REST);
    EXPECT_TRUE(std::ranges::any_of(hpTape, [&](const auto &hps) { return hps != hpTape.front(); })); // The bats hurt somebody.
    EXPECT_EQ(hpTape.back(), hpTape.front()); // And the rest healed everyone.
    EXPECT_EQ(conditionTape.back(), tape(CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD));
    EXPECT_GE(timeTape.back() - timeTape.front(), Duration::fromHours(8));
}

GAME_TEST(MM6Dungeons, RestInDragoonsCavernsCostsFood) {
    // Resting in the Dragoons' Caverns cost no food while the party had one particular quest open.
    // Fixture: no actors and no rest encounters, so that the rest runs its full eight hours.
    for (bool quest : {false, true}) {
        SCOPED_TRACE(quest);
        test.prepareForNextTest();
        engine->config->debug.NoActors.setValue(true);
        startNewGameThroughInput(game);
        pParty->_questBits[static_cast<QuestBit>(98)] = quest; // The quest whose bit is MM7's rebuilt Castle Harmondale.
        const std::optional<MM6ShippedEntrance> entrance = findShippedMM6Entrance("d06.blv");
        ASSERT_TRUE(entrance);
        game.teleportTo(pMapTable->GetMapInfo("d06.blv"), entrance->placement.pos, 0); // Where the cavern door puts the party.
        MapData &map = pMapTable->pInfos[engine->_currentLoadedMapId];
        const auto encounterChance = map.encounterChance;
        MM_AT_SCOPE_EXIT(map.encounterChance = encounterChance);
        map.encounterChance = 0;
        auto foodTape = tapes.food();
        auto timeTape = tapes.time();
        test.startTaping();

        restAndHeal(game);

        EXPECT_EQ(foodTape, tape(7, 5)); // A dungeon rest costs two food.
        EXPECT_GE(timeTape.back() - timeTape.front(), Duration::fromHours(8));
    }
}

GAME_TEST(MM6Dungeons, AbandonedTemplePartlyLootedChestReopensWithoutTakingAnotherItem) {
    for (const auto &[eventId, chestId] : {std::pair(12, 1), std::pair(26, 2), std::pair(27, 3), std::pair(28, 5), std::pair(29, 6)}) {
        SCOPED_TRACE(eventId);
        test.prepareForNextTest();
        engine->config->debug.NoActors.setValue(true);
        startNewGameThroughInput(game);
        pParty->activeCharacter().setSkillValue(SKILL_TRAP_DISARM, CombinedSkillValue(10, MASTERY_MASTER));
        enterD02(game);
        clickIndoorEventFace(game, eventId);
        ASSERT_EQ(current_screen_type, SCREEN_CHEST);
        const ItemId taken = firstNonGoldItem(chestId);
        ASSERT_NE(taken, ITEM_NULL);
        const int originalCount = vChests[chestId].inventory.size();
        takeChestItem(game, chestId, taken);
        ASSERT_EQ(current_screen_type, SCREEN_GAME);
        ASSERT_EQ(vChests[chestId].inventory.size(), originalCount - 1);
        ASSERT_GT(vChests[chestId].inventory.size(), 0);
        auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
        auto contents = tapes.custom([] {
            std::vector<int> result;
            for (const Chest &chest : vChests)
                result.push_back(chest.inventory.size());
            return result;
        });
        test.startTaping();
        for (int reopen = 0; reopen < 3; ++reopen) {
            if (reopen == 0) {
                clickIndoorEventFace(game, eventId);
            } else {
                // Establish the normal Space interaction position, close it, then hold the reopening press long
                // enough for keyrepeat. A slow frame while opening must not turn that same press into a loot action.
                useMM6CampaignChainIndoorEventFace(game, eventId);
                ASSERT_EQ(current_screen_type, SCREEN_CHEST);
                game.pressGuiButton("Chest_Exit");
                game.tick();
                game.pressKey(PlatformKey::KEY_SPACE);
                game.tick(40);
                game.releaseKey(PlatformKey::KEY_SPACE);
                game.tick();
            }
            ASSERT_EQ(current_screen_type, SCREEN_CHEST);
            EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
            game.pressGuiButton("Chest_Exit");
            game.tick();
            ASSERT_EQ(current_screen_type, SCREEN_GAME);
        }
        EXPECT_EQ(held, tape(ITEM_NULL));
        EXPECT_EQ(contents.size(), 1); // Includes event 26's native switch from chest 2 to chest 4.
    }
}

GAME_TEST(MM6Dungeons, AbandonedTemple) {
    // The New Sorpigal side quests of the Abandoned Temple play through: Potbello's candelabra, Buford's spider queen
    // heart and Violet's daughter Angela, every chest and door of the temple on the way, and the rewards back in town.
    // Fixture: the party gets 2000 HP, 200 might and 200 accuracy, a new party doesn't survive the temple's cobras and
    // traps.
    startNewGameThroughInput(game);
    const MapId oute3 = pMapTable->GetMapInfo("oute3.odm");
    const MapId d02 = pMapTable->GetMapInfo("d02.blv");
    auto mapTape = tapes.map();
    auto bitsTape = tapes.custom([] { return d02QuestBits(); });
    auto goldTape = tapes.gold();
    auto hirelingsTape = tapes.totalHirelings();
    auto candelabraTape = tapes.hasItem(static_cast<ItemId>(449));
    auto heartTape = tapes.hasItem(static_cast<ItemId>(481));
    auto textTape = tapes.custom([] { return current_npc_text; });
    auto doorsTape = tapes.custom([d02] {
        std::vector<int> result;
        if (engine->_currentLoadedMapId == d02)
            for (const BLVDoor &door : pIndoor->doors)
                if (door.doorId >= 1 && door.doorId <= 9)
                    result.push_back(std::to_underlying(door.state));
        return result;
    });
    test.startTaping();

    takeTownQuest(game, 11, 1, 296); // Andover Potbello.
    takeTownQuest(game, 65, 207, 308); // Buford T. Allman.
    takeTownQuest(game, 66, 154, 328); // Violet Dawson.

    enterD02(game);
    ASSERT_EQ(engine->_currentLoadedMapId, d02);
    strengthenParty();
    for (int frame = 0; frame < 300 && partyUnhurtAt(2000); frame++)
        game.tick(); // The bats fly up and bite.
    const std::vector<int> bats = monstersNearParty(1000);
    auto batHpTape = tapes.custom([&] {
        int total = 0;
        for (int id : bats)
            total += pActors[id].hp;
        return total;
    });
    fightUntilDead(game, bats); // The entrance hall, a real fight.

    for (int eventId = 1; eventId <= 9; eventId++)
        clickIndoorEventFace(game, eventId);

    const std::pair<int, int> chests[] = {{26, 2}, {27, 3}, {28, 5}, {29, 6}, {12, 1}};
    for (auto [eventId, chestId] : chests) {
        openChest(game, eventId);
        const ItemId item = chestId == 2 ? static_cast<ItemId>(449) : firstNonGoldItem(chestId);
        if (item != ITEM_NULL)
            takeChestItem(game, chestId, item);
        else
            leaveMM6CampaignChainHouse(game);
    }

    walkOntoMM6CampaignChainIndoorEventPlate(game, 14); // Angela.
    leaveMM6CampaignChainHouse(game);

    const int queen = std::ranges::find(pActors, static_cast<ItemId>(481), &Actor::carriedItemId)->id;
    killActor(game, queen);
    lootMM6CampaignChainCorpse(game, queen);
    for (int character = 1; character <= 4 && pParty->pPickedItem.itemId != ITEM_NULL; character++) {
        game.pressGuiButton(fmt::format("Game_Character{}", character)); // The heart can come in hand.
        game.tick();
    }

    useIndoorEventFace(game, 31); // The teleporter by the queen leads back to the entrance.
    useIndoorEventFace(game, 50); // The way out.
    confirmTransition(game);
    ASSERT_EQ(engine->_currentLoadedMapId, oute3);

    takeTownQuest(game, 11, 1, 297);
    takeTownQuest(game, 65, 207, 309);
    takeTownQuest(game, 66, 154, 329);

    EXPECT_EQ(mapTape, tape(oute3, d02, oute3));
    EXPECT_EQ(bitsTape.front(), std::vector<int>());
    EXPECT_EQ(bitsTape.back(), std::vector<int>({32, 34}));
    EXPECT_CONTAINS(bitsTape, std::vector<int>({32, 34, 126, 130, 139}));
    EXPECT_EQ(candelabraTape, tape(false, true, false));
    EXPECT_EQ(heartTape, tape(false, true, false));
    EXPECT_EQ(hirelingsTape, tape(0, 1, 0));
    EXPECT_CONTAINS(batHpTape, 0);
    const auto closed = std::ranges::find_if(doorsTape, [](const std::vector<int> &states) { return states.size() == 9; });
    ASSERT_NE(closed, doorsTape.end());
    for (int door = 0; door < 9; door++) // Every door moved.
        EXPECT_TRUE(std::ranges::any_of(doorsTape, [&](const std::vector<int> &states) { return states.size() == 9 && states[door] != (*closed)[door]; })) << door + 1;
    const auto gains = goldTape.adjacentDeltas();
    EXPECT_CONTAINS(gains, 1000); // Potbello's and Buford's rewards.
    EXPECT_CONTAINS(gains, 500); // Violet's.
    for (int text : {307, 323, 351}) // Potbello's, Buford's and Violet's thanks.
        EXPECT_CONTAINS(textTape, pNPCTopics[text - 1].pText);
}

GAME_TEST(MM6Dungeons, Goblinwatch) {
    // Janice's Goblinwatch quest plays through: her key opens the keep, the code scroll lies in its first chest, the
    // combination panel opens the vault doors, every chest opens, and Janice pays for the scroll.
    // Fixture: the party gets 2000 HP, 200 might and 200 accuracy, a new party doesn't survive the keep's goblins and
    // traps.
    startNewGameThroughInput(game);
    const MapId oute3 = pMapTable->GetMapInfo("oute3.odm");
    const MapId d01 = pMapTable->GetMapInfo("d01.blv");
    auto mapTape = tapes.map();
    auto bitsTape = tapes.custom([] { return d01QuestBits(); });
    auto goldTape = tapes.gold();
    auto keyTape = tapes.custom([] { return pParty->hasItem(static_cast<ItemId>(489)) || pParty->pPickedItem.itemId == static_cast<ItemId>(489); }); // Janice puts it in hand.
    auto codeTape = tapes.hasItem(static_cast<ItemId>(543));
    auto vaultTape = tapes.custom([d01] {
        std::vector<int> result;
        if (engine->_currentLoadedMapId == d01)
            for (const BLVDoor &door : pIndoor->doors)
                if (door.doorId == 59 || door.doorId == 60)
                    result.push_back(std::to_underlying(door.state));
        return result;
    });
    test.startTaping();

    waitUntilHour(game, 10); // The Town Hall opens at 10 am.
    takeTownQuest(game, 28, 291, 3); // Janice gives the key.
    useMM6CampaignChainEventFace(game, oute3, 101); // Goblinwatch.
    confirmTransition(game);
    ASSERT_EQ(engine->_currentLoadedMapId, d01);
    strengthenParty();
    for (int frame = 0; frame < 300 && partyUnhurtAt(2000); frame++)
        game.tick(); // The goblins of the gate hall come for the party.
    const std::vector<int> goblins = monstersNearParty(1000);
    auto goblinsHpTape = tapes.custom([&] {
        int total = 0;
        for (int id : goblins)
            total += pActors[id].hp;
        return total;
    });
    fightUntilDead(game, goblins); // A real fight.

    openChest(game, 41);
    takeChestItem(game, 1, static_cast<ItemId>(543));

    clickIndoorEventFace(game, 25); // G on the combination panel opens the vault.
    auto vaultReachedAlternateEndpoint = [] {
        return std::ranges::count_if(pIndoor->doors, [](const BLVDoor &door) {
            return (door.doorId == 59 || door.doorId == 60) && door.state == DOOR_CLOSED;
        }) == 2;
    };
    for (int frame = 0; frame < 1024 && !vaultReachedAlternateEndpoint(); ++frame)
        game.tick(); // These reversed door meshes must finish moving before the vault chests are exposed.
    ASSERT_TRUE(vaultReachedAlternateEndpoint());
    clickIndoorEventFace(game, 64); // The dais, its Wizard Eye does nothing.

    for (int eventId = 42; eventId <= 50; eventId++) {
        openChest(game, eventId);
        const int chestId = eventId - 40;
        const ItemId item = firstNonGoldItem(chestId);
        if (item != ITEM_NULL)
            takeChestItem(game, chestId, item);
        else
            leaveMM6CampaignChainHouse(game);
    }

    useIndoorEventFace(game, 51); // The exit door.
    confirmTransition(game);
    ASSERT_EQ(engine->_currentLoadedMapId, oute3);
    takeTownQuest(game, 28, 291, 4); // Janice pays.

    EXPECT_EQ(mapTape, tape(oute3, d01, oute3));
    EXPECT_EQ(bitsTape, tape(std::vector<int>(), std::vector<int>{83}, std::vector<int>{83, 300}, std::vector<int>{300}));
    EXPECT_EQ(keyTape, tape(false, true, false));
    EXPECT_EQ(codeTape, tape(false, true));
    EXPECT_EQ(goldTape.delta(), 2000);
    EXPECT_EQ(goblinsHpTape.back(), 0);
    const std::vector<int> vaultInitial = {std::to_underlying(DOOR_OPEN), std::to_underlying(DOOR_OPEN)};
    EXPECT_CONTAINS(vaultTape, vaultInitial);
    EXPECT_CONTAINS(vaultTape, (std::vector<int>{std::to_underlying(DOOR_CLOSED), std::to_underlying(DOOR_CLOSED)}));
}

GAME_TEST(MM6Dungeons, GharikForgeFloorAndChests) {
    // Gharik's Forge beyond the key lever: the hot floor plate starts the burn timer and the cool plate stops it, the
    // bookcase hands out an item, every chest opens, and the way out leads back to New Sorpigal.
    // Fixture: the party gets 2000 HP, 200 might and 200 accuracy, a new party doesn't survive the forge's burns and
    // fireball vents.
    startNewGameThroughInput(game);
    const MapId oute3 = pMapTable->GetMapInfo("oute3.odm");
    const MapId d18 = pMapTable->GetMapInfo("d18.blv");
    useMM6CampaignChainEventFace(game, oute3, 103); // Gharik's Forge, on its island.
    confirmTransition(game);
    ASSERT_EQ(engine->_currentLoadedMapId, d18);
    strengthenParty();
    auto mapTape = tapes.map();
    auto hpTape = charTapes.hps();
    auto burningTape = tapes.custom([d18] { return engine->_currentLoadedMapId == d18 && !pIndoor->mm6DeltaBytes.empty() && MM6MapByteState(pIndoor->mm6DeltaBytes).compare(105, 1); });
    auto statusTape = tapes.statusBar();
    auto itemCountTape = tapes.totalItemCount();
    auto letterTape = tapes.hasItem(static_cast<ItemId>(528));
    auto journalTape = tapes.hasItem(static_cast<ItemId>(529));
    test.startTaping();

    stepOntoIndoorEventPlate(game, 51); // The hot floor.
    game.tick(40); // Two game minutes, the burn timer fires every minute.
    stepOntoIndoorEventPlate(game, 53); // The cool floor.
    game.tick(40);

    clickIndoorEventFace(game, 62); // The bookcase.

    const std::pair<int, int> chests[] = {{44, 1}, {45, 2}, {46, 3}, {47, 4}, {49, 6}, {50, 7}};
    for (auto [eventId, chestId] : chests) {
        openChest(game, eventId);
        const ItemId item = chestId == 2 ? static_cast<ItemId>(528) : chestId == 3 ? static_cast<ItemId>(529) : firstNonGoldItem(chestId);
        if (item != ITEM_NULL)
            takeChestItem(game, chestId, item);
        else
            leaveMM6CampaignChainHouse(game);
    }

    useIndoorEventFace(game, 90); // The way out.
    confirmTransition(game);

    EXPECT_EQ(mapTape, tape(d18, oute3));
    EXPECT_EQ(burningTape, tape(false, true, false));
    EXPECT_CONTAINS(statusTape, "Found something!");
    EXPECT_EQ(letterTape, tape(false, true));
    EXPECT_EQ(journalTape, tape(false, true));
    EXPECT_EQ(itemCountTape.delta(), 6); // The bookcase's item, the letter, the journal scrap and three more chest items.
    // Every character takes the timer's 25 fire damage at least once while the party stands on the hot floor.
    for (int i = 0; i < 4; i++)
        EXPECT_LT(std::ranges::min(hpTape, {}, [i](const auto &hps) { return hps[i]; })[i], 2000) << i;
}

GAME_TEST(MM6Dungeons, GharikForgeMonstersGiveExperienceAndGold) {
    // Monsters in Gharik's Forge gave no experience when killed and no gold when looted.
    // Fixture: the party gets 2000 HP, 200 might and 200 accuracy, a new party doesn't survive the forge.
    startNewGameThroughInput(game);
    useMM6CampaignChainEventFace(game, pMapTable->GetMapInfo("oute3.odm"), 103); // Gharik's Forge, on its island.
    confirmTransition(game);
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("d18.blv"));
    strengthenParty();
    int target = -1; // The nearest monster whose race carries gold.
    for (Actor &actor : pActors)
        if (!actor.IsNotAlive() && pMonsterStats->infos[actor.monsterInfo.id].goldDiceRolls > 0 &&
            (target < 0 || (actor.pos - pParty->pos).length() < (pActors[target].pos - pParty->pos).length()))
            target = actor.id;
    ASSERT_GE(target, 0);
    auto stateTape = actorTapes.aiState(target);
    auto expTape = tapes.totalExperience();
    auto goldTape = tapes.gold();
    test.startTaping();

    killActor(game, target);
    lootMM6CampaignChainCorpse(game, target);
    if (current_screen_type == SCREEN_MONSTER_LOOT) {
        game.pressGuiButton("MonsterLoot_Take");
        game.tick();
    }

    EXPECT_CONTAINS(stateTape, Dead);
    EXPECT_GT(expTape.delta(), 0);
    EXPECT_GT(goldTape.delta(), 0);
}

GAME_TEST(MM6Dungeons, TempleDoorDialogArt) {
    // The MM6 dungeon door dialogue drew its Yes and No buttons over the HUD menu buttons, left a gap between the view
    // and its panel while the door's movie played, and titled the exit dialogue with the map outside the dungeon.
    startNewGameThroughInput(game);
    engine->config->debug.NoVideo.setValue(false); // The HUD leaves the top panel out while the temple's movie plays.
    const MapId oute3 = pMapTable->GetMapInfo("oute3.odm");
    const MapId d02 = pMapTable->GetMapInfo("d02.blv");
    auto mapTape = tapes.map();
    auto screenTape = tapes.screen();
    auto quadsTape = tapes.hudQuads();
    auto linesTape = tapes.titleLines();
    test.startTaping();

    for (bool confirm : {false, true}) {
        game.teleportTo(oute3, Vec3f(-21456, -286, 193), 90); // In front of the d02 door, facing it.
        game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
        game.tick();
        ASSERT_EQ(screenTape.back(), SCREEN_INPUT_BLV) << confirm;
        game.pressAndReleaseButton(BUTTON_LEFT, confirm ? Pointi(516, 327) : Pointi(596, 327)); // The middle of the Yes or the No art.
        game.tick();
        if (!confirm)
            ASSERT_EQ(screenTape.back(), SCREEN_GAME);
    }
    game.skipLoadingScreen();
    game.tick();
    ASSERT_EQ(engine->_currentLoadedMapId, d02);

    useIndoorEventFace(game, 50); // The way out.
    ASSERT_EQ(screenTape.back(), SCREEN_INPUT_BLV);
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(516, 327)); // The middle of the Yes art.
    game.tick();
    game.skipLoadingScreen();
    game.tick();

    auto art = quadsTape.flatten();
    auto missing = art.filter([](const DrawnQuad &quad) { return !quad.texture.empty() && !engine->resources()->iconSize(quad.texture); });
    EXPECT_EQ(mapTape, tape(oute3, d02, oute3));
    EXPECT_EQ(screenTape.back(), SCREEN_GAME);
    EXPECT_CONTAINS(art, (DrawnQuad{"evpan020", {481, 0}})); // The panel of the temple's room.
    EXPECT_CONTAINS(art, (DrawnQuad{"castle", {525, 34}}));
    EXPECT_CONTAINS(art, (DrawnQuad{"evpan004", {481, 0}}));
    EXPECT_CONTAINS(art, (DrawnQuad{"istairup", {525, 34}}));
    EXPECT_CONTAINS(art, (DrawnQuad{"buttyes1", {486, 313}}));
    EXPECT_CONTAINS(art, (DrawnQuad{"buttesc1", {566, 313}}));
    EXPECT_EQ(missing, AccessibleVector<DrawnQuad>());
    auto isPanel = [](const DrawnQuad &quad) { return quad.texture.starts_with("evpan"); };
    auto isTopPanel = [](const DrawnQuad &quad) { return quad.texture.starts_with("tap") && quad.position == Pointi(468, 0); };
    for (const AccessibleVector<DrawnQuad> &frame : quadsTape) // The hour's top panel fills the gap between the view and the dialogue panel.
        if (frame.contains(isPanel))
            EXPECT_TRUE(frame.contains(isTopPanel));
    auto lines = linesTape.flatten();
    EXPECT_CONTAINS(lines, (DrawnLine{"Abandoned", {514, 2}, colorTable.White}));
    EXPECT_CONTAINS(lines, (DrawnLine{"Strange squeaking", {490, 147}, colorTable.White}));
    EXPECT_CONTAINS(lines, (DrawnLine{"Do you wish to", {501, 184}, colorTable.White}));
    EXPECT_CONTAINS(lines, (DrawnLine{"leave Abandoned", {494, 199}, colorTable.White}));
}

GAME_TEST(MM6Dungeons, DragonsLairDoorText) {
    // The Dragon's Lair door asked "Do you wish to leave Dragon's Lair?" instead of showing the cave's trans.txt line.
    // MM6 picks that line by the map's name, the door's event has no house.
    startNewGameThroughInput(game);
    auto screenTape = tapes.screen();
    auto linesTape = tapes.titleLines();
    test.startTaping();

    useMM6CampaignChainEventFace(game, pMapTable->GetMapInfo("outc3.odm"), 93); // The Dragon's Lair.
    ASSERT_EQ(screenTape.back(), SCREEN_INPUT_BLV);

    auto lines = linesTape.flatten();
    EXPECT_CONTAINS(lines, (DrawnLine{"Dragon's Lair", {509, 2}, colorTable.White}));
    EXPECT_CONTAINS(lines, (DrawnLine{"A large dragon", {504, 139}, colorTable.White}));
    EXPECT_CONTAINS(lines, (DrawnLine{"dragon's treasure.", {493, 259}, colorTable.White}));
}

GAME_TEST(MM6Dungeons, DoorDialogSound) {
    // The dungeon door dialogue played no sound. The Castle Ironfist door plays its room's greeting, the Abandoned
    // Temple door's room has none.
    auto screenTape = tapes.screen();
    auto soundsTape = tapes.sounds();
    auto speechTape = tapes.speeches();
    startNewGameThroughInput(game);
    test.startTaping();
    for (const auto &[map, eventId] : {std::pair("outd3.odm", 43), std::pair("oute3.odm", 102)}) {
        useMM6CampaignChainEventFace(game, pMapTable->GetMapInfo(map), eventId);
        ASSERT_EQ(screenTape.back(), SCREEN_INPUT_BLV) << map;
        game.pressGuiButton("Transition_No");
        game.tick();
    }

    auto isRoomSound = [](SoundId sound) { return std::to_underlying(sound) >= 30000; }; // 30000 + 100 * the room's sound group + the line.
    EXPECT_EQ(soundsTape.flatten().filter(isRoomSound), tape(static_cast<SoundId>(30901)));
    EXPECT_TRUE(speechTape.flatten().empty());
}

GAME_TEST(MM6Dungeons, LeaveTempleUnderAlert) {
    // Nobody spoke at the dungeon door dialogue. Leaving the Abandoned Temple with its bats about, the active character
    // says so. The way in, under the open sky, is silent.
    auto screenTape = tapes.screen();
    auto speechTape = tapes.speeches();
    auto alertTape = tapes.custom([] { return pParty->GetRedOrYellowAlert(); });
    startNewGameThroughInput(game);
    test.startTaping();
    enterD02(game);
    useIndoorEventFace(game, 50); // The way out.

    EXPECT_EQ(screenTape.back(), SCREEN_INPUT_BLV);
    EXPECT_EQ(alertTape.back(), true);
    EXPECT_EQ(speechTape.flatten(), tape(SPEECH_LEAVE_DUNGEON));
}

GAME_TEST(MM6Dungeons, TempleMinimapStartsAtTheIndoorZoomOnEveryVisit) {
    // The minimap opened the Abandoned Temple at the zoom the party had last used in a dungeon. Every visit starts at
    // the indoor default, and the outdoor map keeps the zoom the party left it with.
    auto zoomTape = tapes.custom([] { return viewparams->uMinimapZoom; });
    startNewGameThroughInput(game);
    test.startTaping();
    for (int press = 0; press < 2; press++) {
        game.pressAndReleaseButton(BUTTON_LEFT, 595, 42); // Plus.
        game.tick();
    }
    enterD02(game);
    game.pressAndReleaseButton(BUTTON_LEFT, 595, 42);
    game.tick();
    useIndoorEventFace(game, 50); // The way out.
    confirmTransition(game);
    enterD02(game);

    EXPECT_EQ(zoomTape, tape(1024, 2048, 1024, 2048, 1024));
}

GAME_TEST(MM6Dungeons, MonsterFallsOffRetractingLavaBridge) {
    // A monster on one of the Supreme Temple of Baa's lava bridges hung in the air when the bridge slid back from under
    // it, the floor lookup took a face above it over the lava below.
    startNewGameThroughInput(game);
    game.teleportTo(pMapTable->GetMapInfo("t6.blv"), Vec3f(0, 0, 0), 0); // The platform between the four bridges.
    const int monster = game.spawnMonster(Vec3f(-400, 0, 0), static_cast<MonsterId>(18), SPAWN_DUMMY)->id; // On the west bridge.
    auto zTape = actorTapes.custom(monster, [](const Actor &actor) { return actor.pos.z; });
    auto westBridgeTape = tapes.custom([] { return pIndoor->doors[12].state; });
    test.startTaping();

    useIndoorEventFace(game, 14); // The south lever pulls the west bridge back and runs the east one out.
    game.tick(28); // The bridge slides from under the monster and it falls.

    EXPECT_EQ(westBridgeTape, tape(DOOR_CLOSED, DOOR_OPENING));
    EXPECT_EQ(zTape.front(), 0.5f);
    EXPECT_EQ(zTape.back(), -1023.5f); // On the lava.
}

GAME_TEST(MM6Dungeons, MoonAltarTouchedPast255Times) {
    // The 86th touch of the Altar of Might in the Temple of the Moon threw. Once its trap is sprung, each touch hurts
    // the party and adds 3 to a map byte, which MM6 stops at 255.
    // Fixture: the party gets 2000 HP, as for the other dungeon walks.
    startNewGameThroughInput(game);
    const MapId t5 = pMapTable->GetMapInfo("t5.blv");
    useMM6CampaignChainEventFace(game, pMapTable->GetMapInfo("outc2.odm"), 152); // The Temple of the Moon.
    confirmTransition(game);
    ASSERT_EQ(engine->_currentLoadedMapId, t5);
    strengthenParty();
    auto pointsTape = tapes.custom([] {
        int points = 0;
        while (points < 255 && MM6MapByteState(pIndoor->mm6DeltaBytes).compare(111, points + 1))
            points++;
        return points;
    });
    auto hpTape = tapes.totalHp();
    auto statusTape = tapes.statusBar();
    test.startTaping();

    clickIndoorEventFace(game, 16);
    for (int touch = 1; touch < 86; touch++) {
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick();
    }

    AccessibleVector<int> points;
    for (int value = 0; value <= 255; value += 3)
        points.push_back(value);
    EXPECT_EQ(pointsTape, points);
    EXPECT_EQ(hpTape.size(), 87); // Every touch hurts, the 86th too.
    EXPECT_CONTAINS(statusTape, "Ouch!");
}

GAME_TEST(MM6DataFixes, PromotedPersonalityAltar) {
    // The Monolith's Personality altar skipped promoted Clerics and Druids.
    for (bool enabled : {false, true}) {
        game.goToMainMenu();
        engine->config->gameplay.FixDataFiles.setValue(enabled);
        engine->resources()->open(engine->config->graphics.Saturation.value(), engine->config->graphics.Lightness.value(),
                                  GameTitle::MM6, enabled);
        startNewGameThroughInput(game);
        useMM6CampaignChainEventFace(game, pMapTable->GetMapInfo("outd1.odm"), 151);
        confirmTransition(game);
        ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("d13.blv"));
        constexpr int classes[] = {4, 17, 3, 0};
        for (int i = 0; i < 4; ++i) {
            pParty->pCharacters[i].classType = static_cast<Class>(classes[i]);
            pParty->pCharacters[i]._stats[ATTRIBUTE_PERSONALITY] = 20;
            pParty->pCharacters[i].health = 2000;
        }
        auto personality = charTapes.stats(ATTRIBUTE_PERSONALITY);
        auto gold = tapes.gold();
        auto screen = tapes.screen();
        test.startTaping();
        clickIndoorEventFace(game, 24);
        clickIndoorEventFace(game, 24);
        EXPECT_EQ(personality, enabled ? tape({20, 20, 20, 20}, {25, 25, 25, 20}) : tape({20, 20, 20, 20}, {20, 20, 25, 20}));
        EXPECT_EQ(gold, tape(200));
        EXPECT_EQ(screen, tape(SCREEN_GAME));
        test.stopTaping();
    }
    engine->config->gameplay.FixDataFiles.setValue(true);
    engine->resources()->open(engine->config->graphics.Saturation.value(), engine->config->graphics.Lightness.value(), GameTitle::MM6, true);
}

GAME_TEST(MM6DataFixes, GoldHintIncludesTotal) {
    // The MM6 gold hint omitted the word total.
    for (bool enabled : {false, true}) {
        game.goToMainMenu();
        engine->resources()->open(engine->config->graphics.Saturation.value(), engine->config->graphics.Lightness.value(),
                                  GameTitle::MM6, enabled);
        ASSERT_TRUE(localization->initialize());
        startNewGameThroughInput(game);
        auto status = tapes.statusBar();
        auto gold = tapes.gold();
        auto screen = tapes.screen();
        test.startTaping();
        game.moveMouse(616, 369);
        game.tick();
        EXPECT_EQ(status.back().contains("total gold"), enabled);
        EXPECT_EQ(gold, tape(200));
        EXPECT_EQ(screen, tape(SCREEN_GAME));
        test.stopTaping();
    }
    engine->resources()->open(engine->config->graphics.Saturation.value(), engine->config->graphics.Lightness.value(), GameTitle::MM6, true);
    ASSERT_TRUE(localization->initialize());
}

GAME_TEST(MM6DataFixes, MapOverrideOpensSmugglersGuildDoor) {
    const char *reference = std::getenv("ENROTH_MM6_PATCH_REFERENCE");
    if (!reference || !*reference)
        GTEST_SKIP() << "Set ENROTH_MM6_PATCH_REFERENCE to the local decoded patch reference";
    MemoryFileSystem data("map-overrides");
    data.write("data/10 reference.games.lod", referenceMapArchive("outc2.odm"));
    auto restore = ScopeGuard([&] { pGames_LOD->open(dfs->read("data/games.lod")); });
    for (bool enabled : {false, true}) {
        SCOPED_TRACE(fmt::format("enabled={}", enabled));
        game.goToMainMenu();
        pGames_LOD->open(dfs->read("data/games.lod"));
        mm6::applyGameArchives(pGames_LOD.get(), data, GameTitle::MM6, enabled);
        startNewGameThroughInput(game);
        strengthenParty();
        pParty->GetPlayingTime() += Duration::fromHours(10);
        game.teleportTo(pMapTable->GetMapInfo("outc2.odm"), Vec3f(10928, 16632, 416), 0);
        game.tick();
        ASSERT_EQ(pParty->uCurrentHour, 19);
        auto screen = tapes.screen();
        auto gold = tapes.gold();
        test.startTaping();
        game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
        game.tick();
        if (enabled) {
            ASSERT_EQ(screen.back(), SCREEN_HOUSE);
            ASSERT_NE(window_SpeakInHouse, nullptr);
            EXPECT_EQ(std::to_underlying(window_SpeakInHouse->houseId()), 151);
        } else if (window_SpeakInHouse) {
            EXPECT_NE(std::to_underlying(window_SpeakInHouse->houseId()), 151);
        } else {
            EXPECT_EQ(screen, tape(SCREEN_GAME));
        }
        EXPECT_EQ(gold, tape(200));
        test.stopTaping();
    }
    game.goToMainMenu();
}

GAME_TEST(MM6DataFixes, AllMapOverridesLoadInOneSession) {
    const char *reference = std::getenv("ENROTH_MM6_PATCH_REFERENCE");
    if (!reference || !*reference)
        GTEST_SKIP() << "Set ENROTH_MM6_PATCH_REFERENCE to the local decoded patch reference";
    const Blob archive = referenceMapArchive();
    LodReader overrides(Blob::share(archive));
    std::vector<std::string> maps;
    for (const std::string &name : overrides.ls())
        if (name.ends_with(".blv") || name.ends_with(".odm"))
            maps.push_back(name);
    ASSERT_EQ(maps.size(), 24);
    MemoryFileSystem data("map-overrides");
    data.write("data/10 reference.games.lod", archive);
    auto restore = ScopeGuard([&] { pGames_LOD->open(dfs->read("data/games.lod")); });
    pGames_LOD->open(dfs->read("data/games.lod"));
    mm6::applyGameArchives(pGames_LOD.get(), data, GameTitle::MM6, true);
    startNewGameThroughInput(game);
    strengthenParty();
    for (const std::string &name : maps) {
        SCOPED_TRACE(name);
        const MapId map = pMapTable->GetMapInfo(name);
        ASSERT_NE(map, MAP_INVALID);
        const std::optional<MM6ShippedEntrance> entrance = findShippedMM6Entrance(name);
        bool loaded = false;
        game.runGameRoutine([&] {
            for (Chest &chest : vChests)
                chest.position.reset();
            engine->_pendingTransition = entrance ? MapDestination(map, entrance->placement) : MapDestination(map, MAP_START_POINT_PARTY);
            mm6::ScopedChestMapLoadOptIn chestOptIn;
            PrepareWorld(0);
            loaded = true;
        });
        while (!loaded)
            game.tick();
        ASSERT_EQ(engine->_currentLoadedMapId, map);
        EXPECT_EQ(uCurrentlyLoadedLevelType, name.ends_with(".blv") ? LEVEL_INDOOR : LEVEL_OUTDOOR);
    }
    game.goToMainMenu();
}
