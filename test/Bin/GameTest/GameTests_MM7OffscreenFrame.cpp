#include <algorithm>
#include <array>
#include <cstdlib>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Core/Time/Time.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Party.h"
#include "Engine/PartyPlacement.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/ChestTable.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/UIChest.h"
#include "GUI/UI/UIMonsterLoot.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UIStatusBar.h"

#include "Utility/Exception.h"
#include "Utility/String/Format.h"
#include "Utility/String/Ascii.h"
#include "Utility/Math/TrigLut.h"

#include "MM7CombatHarness.h"
#include "MM7GameplayHarness.h"
#include "OffscreenCaptureForTest.h"
#include "WorldTextureStateForTest.h"

namespace {

struct CaptureStart {
    std::optional<MapStartPoint> point;
    PartyPlacement placement;
    std::string source;
};

const std::unordered_map<std::string, std::vector<CaptureStart>> &shippedCaptureEntrances() {
    // Read-only diagnostic placements: no event is executed and no campaign state is changed.
    static const auto entrances = [] {
        std::unordered_map<std::string, std::vector<CaptureStart>> result;
        for (MapId map : pMapTable->pInfos.indices()) {
            const std::string &name = pMapTable->pInfos[map].fileName;
            if (name.size() < 4)
                continue;
            const std::string file = name.substr(0, name.size() - 4) + ".evt";
            const Blob data = Blob::copy(engine->resources()->eventsData(file));
            if (data.size() == 0)
                continue;
            const EvtProgram program = EvtProgram::load(data, GameTitle::MM7);
            for (int eventId = 0; eventId <= 0xffff; ++eventId) {
                if (!program.hasEvent(eventId))
                    continue;
                for (const EvtInstruction &instruction : program.function(eventId)) {
                    if (instruction.opcode != EVENT_MoveToMap || instruction.str.empty() || instruction.str == "0")
                        continue;
                    const auto &move = instruction.data.move_map_descr;
                    if (!(move.x || move.y || move.z))
                        continue;
                    const int yaw = move.yaw == -1 ? 0 : move.yaw & TrigTableLookup::uDoublePiMask;
                    result[ascii::toLower(instruction.str)].push_back({std::nullopt,
                        PartyPlacement(Vec3f(move.x, move.y, move.z), yaw, move.pitch, move.zspeed),
                        fmt::format("{} event {}", file, eventId)});
                }
            }
        }
        return result;
    }();
    return entrances;
}

std::optional<CaptureStart> firstAvailableCaptureStart(MapId map) {
    if (uCurrentlyLoadedLevelType == LEVEL_INDOOR) {
        const auto &entrances = shippedCaptureEntrances();
        const auto found = entrances.find(ascii::toLower(pMapTable->pInfos[map].fileName));
        if (found != entrances.end())
            for (const CaptureStart &start : found->second)
                if (pIndoor->GetSector(start.placement.pos))
                    return start;
    }
    for (MapStartPoint point : std::array{MAP_START_POINT_PARTY, MAP_START_POINT_NORTH, MAP_START_POINT_SOUTH,
                                         MAP_START_POINT_EAST, MAP_START_POINT_WEST}) {
        if (std::optional<PartyPlacement> placement = MapDestination(map, point).resolvePlacement())
            return CaptureStart{point, *placement, "named map start"};
    }
    return std::nullopt;
}

void loadCaptureMap(EngineController &game, MapId map) {
    if (map == engine->_currentLoadedMapId)
        return;
    game.runGameRoutine([map] {
        engine->_pendingTransition = MapDestination(map, MAP_START_POINT_PARTY);
        engineFlags |= ENGINE_SKIP_NEXT_WORLD_UPDATE;
        uGameState = GAME_STATE_CHANGE_LOCATION;
        onMapLeave();
    });
    game.tick();
    game.skipLoadingScreen();
    ASSERT_EQ(engine->_currentLoadedMapId, map);
}

CaptureStart placeAtCaptureStart(MapId map) {
    const std::optional<CaptureStart> start = firstAvailableCaptureStart(map);
    EXPECT_TRUE(start);
    if (!start)
        return {};
    placeParty(start->placement);
    EXPECT_EQ(pParty->pos.xy(), start->placement.pos.xy());
    EXPECT_GE(pParty->pos.z, start->placement.pos.z); // An indoor entrance authored under the floor stands on it.
    fmt::print("offscreen capture placement: {}\n", start->source);
    return *start;
}

void toughenCaptureParty() {
    for (Character &character : pParty->pCharacters) {
        character._stats[ATTRIBUTE_SPEED] = 200;
        character._stats[ATTRIBUTE_ENDURANCE] = 200;
        character.uLevel = 200;
        character._melee_dmg_bonus = 100;
        character.sResFireBase = 1000;
        character.sResAirBase = 1000;
        character.sResWaterBase = 1000;
        character.sResEarthBase = 1000;
        character.sResPhysicalBase = 1000;
        character.sResMagicBase = 1000;
        character.sResSpiritBase = 1000;
        character.sResMindBase = 1000;
        character.sResBodyBase = 1000;
        character.sResLightBase = 1000;
        character.sResDarkBase = 1000;
        character.health = 100000;
    }
}

bool placeNearActorForInputApproach(EngineController &game, MapId map, int actorId) {
    for (const auto &[offset, yaw] : std::array{
             std::pair{Vec3f(0, -250, 0), 90}, std::pair{Vec3f(-250, 0, 0), 0},
             std::pair{Vec3f(0, 250, 0), 270}, std::pair{Vec3f(250, 0, 0), 180}}) {
        game.teleportTo(map, pActors[actorId].pos + offset, yaw);
        try {
            game.pointMouseAtActor(actorId);
            return true;
        } catch (const Exception &) {
        }
    }
    return false;
}

float horizontalDistance(const Vec3f &left, const Vec3f &right) {
    return (left - right).xy().length();
}

void runWineCellarMovementCombatScene(EngineController &game) {
    toughenCaptureParty();
    pParty->_questBits.set(QBIT_WINE_CELLAR_ACTIVE);
    game.teleportTo(MAP_WINE_CELLAR, Vec3f(601, -512, 1), 0);

    ASSERT_FALSE(pActors.empty());
    ASSERT_EQ(pActors[0].monsterInfo.id, MONSTER_VAMPIRE_C);
    ASSERT_EQ(pActors[0].uniqueNameIndex, 5);
    ASSERT_EQ(pActors[0].aiState, Standing);
    ASSERT_TRUE(placeNearActorForInputApproach(game, MAP_WINE_CELLAR, 0));

    // All setup teleporting ends here. The measured approach, targeting and attack sequence are input-only.
    const float initialDistance = horizontalDistance(pParty->pos, pActors[0].pos);
    mm7::testing::MM7MovementResult movement = mm7::testing::driveMovementInput(game, {
        .key = PlatformKey::KEY_UP,
        .heldTicks = 8,
        .minimumHorizontalDistance = 15,
    });
    const float postMovementDistance = horizontalDistance(pParty->pos, pActors[0].pos);
    mm7::testing::CombatResult combat = mm7::testing::fightActorWithAttackInput(
        game, 0, [&] {
            try {
                game.pointMouseAtActor(0);
                return true;
            } catch (const Exception &) {
                return false;
            }
        }, 400, 1, 5);
    const float finalDistance = horizontalDistance(pParty->pos, pActors[0].pos);
    const std::string diagnostics = fmt::format(
        "distance={:.1f}->{:.1f}->{:.1f}; movement=[{}]; combat=[{}]",
        initialDistance, postMovementDistance, finalDistance, movement.diagnostic(),
        mm7::testing::describeCombatResult(combat));

    ASSERT_TRUE(movement.pressPosted) << diagnostics;
    ASSERT_TRUE(movement.releasePosted) << diagnostics;
    ASSERT_TRUE(movement.releaseProcessed) << diagnostics;
    ASSERT_LT(postMovementDistance, initialDistance) << diagnostics;
    ASSERT_EQ(movement.startMap, MAP_WINE_CELLAR) << diagnostics;
    ASSERT_EQ(movement.endMap, MAP_WINE_CELLAR) << diagnostics;
    ASSERT_TRUE(combat.targetAcquired) << diagnostics;
    ASSERT_FALSE(combat.targetingFailed) << diagnostics;
    ASSERT_TRUE(combat.observedHpDecrease) << diagnostics;
    ASSERT_TRUE(combat.reachedTerminalDeath) << diagnostics;
    ASSERT_TRUE(combat.reachedDeadState) << diagnostics;
    ASSERT_EQ(combat.gameTitle, GameTitle::MM7) << diagnostics;
    ASSERT_EQ(combat.initialMap, MAP_WINE_CELLAR) << diagnostics;
    ASSERT_EQ(combat.finalMap, MAP_WINE_CELLAR) << diagnostics;
    ASSERT_EQ(combat.initialScreen, SCREEN_GAME) << diagnostics;
    ASSERT_EQ(combat.finalScreen, SCREEN_GAME) << diagnostics;
    fmt::print("offscreen wine cellar composition: {}\n", diagnostics);
}

bool stoneCityTroglodyteIsAlive(const Actor &actor) {
    return actor.monsterInfo.id == MONSTER_TROGLODYTE_C && actor.aiState != Dead && actor.aiState != Dying &&
           actor.aiState != Removed && actor.aiState != Disabled;
}

int lowestStoneCityTroglodyte() {
    int result = -1;
    for (const Actor &actor : pActors) {
        if (stoneCityTroglodyteIsAlive(actor) && (result == -1 || actor.pos.z < pActors[result].pos.z))
            result = actor.id;
    }
    return result;
}

bool placeNearStoneCityTroglodyte(EngineController &game, int actorId) {
    for (int distance : {400, 250, 150}) {
        for (const auto &[offset, yaw] : std::array{
                 std::pair{Vec3f(0, -distance, 0), 90}, std::pair{Vec3f(-distance, 0, 0), 0},
                 std::pair{Vec3f(0, distance, 0), 270}, std::pair{Vec3f(distance, 0, 0), 180}}) {
            Vec3f position = pActors[actorId].pos + offset;
            const int sectorId = pIndoor->GetSector(position);
            int floorFaceId = -1;
            const float floor = sectorId ? BLV_GetFloorLevel(position + Vec3f(0, 0, pParty->radius),
                                                              sectorId, &floorFaceId) : -30000;
            if (floor == -30000 || floorFaceId == -1)
                continue;
            position.z = floor;
            game.teleportTo(MAP_STONE_CITY, position, yaw);
            try {
                game.pointMouseAtActor(actorId);
                return true;
            } catch (const Exception &) {
            }
        }
    }
    return false;
}

void runStoneCityTroglodyteCombatScene(EngineController &game) {
    toughenCaptureParty();
    game.teleportTo(MAP_STONE_CITY, Vec3f(), 0);

    const int targetId = lowestStoneCityTroglodyte();
    ASSERT_GE(targetId, 0);
    ASSERT_TRUE(placeNearStoneCityTroglodyte(game, targetId));
    Actor &target = pActors[targetId];
    for (Actor &actor : pActors) {
        if (actor.id != targetId)
            actor.aiState = Disabled;
    }
    target.hp = 1;
    target.moveSpeed = 1;
    target.buffs[ACTOR_BUFF_PARALYZED].Apply(
        pParty->GetPlayingTime() + Duration::fromDays(1), MASTERY_GRANDMASTER, 0, 0, 0);
    target.aiState = Paralyzed;
    target.attributes &= ~ACTOR_FLEEING;
    game.tick(5); // Let the authored placement settle on its floor before measuring immobilization.
    ASSERT_TRUE(target.buffs[ACTOR_BUFF_PARALYZED].Active());
    const Vec3f targetPosition = target.pos;

    // All setup teleporting ends here. The measured approach, targeting and attack sequence are input-only.
    const float initialDistance = horizontalDistance(pParty->pos, target.pos);
    mm7::testing::MM7MovementResult movement = mm7::testing::driveMovementInput(game, {
        .key = PlatformKey::KEY_UP,
        .heldTicks = 2,
        .minimumHorizontalDistance = 15,
    });
    const float postMovementDistance = horizontalDistance(pParty->pos, target.pos);
    const Vec3f releasedPosition = pParty->pos;
    game.tick(3);
    const float afterReleaseDrift = horizontalDistance(releasedPosition, pParty->pos);
    ASSERT_EQ(target.pos, targetPosition);
    mm7::testing::CombatResult combat = mm7::testing::fightActorWithAttackInput(
        game, targetId, [&] {
            try {
                game.pointMouseAtActor(targetId);
                return true;
            } catch (const Exception &) {
                return false;
            }
        }, 20, 1, 2);
    game.tick(5);
    const float finalDistance = horizontalDistance(pParty->pos, target.pos);
    const std::string diagnostics = fmt::format(
        "actor={}, distance={:.1f}->{:.1f}->{:.1f}, release_drift={:.1f}; movement=[{}]; combat=[{}]",
        targetId, initialDistance, postMovementDistance, finalDistance, afterReleaseDrift,
        movement.diagnostic(), mm7::testing::describeCombatResult(combat));

    ASSERT_TRUE(movement.pressPosted) << diagnostics;
    ASSERT_TRUE(movement.releasePosted) << diagnostics;
    ASSERT_TRUE(movement.releaseProcessed) << diagnostics;
    ASSERT_LT(postMovementDistance, initialDistance) << diagnostics;
    ASSERT_LT(movement.postReleaseHorizontalDistance(), 1) << diagnostics;
    ASSERT_LT(afterReleaseDrift, 5) << diagnostics;
    ASSERT_EQ(movement.startMap, MAP_STONE_CITY) << diagnostics;
    ASSERT_EQ(movement.endMap, MAP_STONE_CITY) << diagnostics;
    ASSERT_TRUE(combat.targetAcquired) << diagnostics;
    ASSERT_FALSE(combat.targetingFailed) << diagnostics;
    ASSERT_TRUE(combat.observedHpDecrease) << diagnostics;
    ASSERT_TRUE(combat.reachedTerminalDeath) << diagnostics;
    ASSERT_TRUE(combat.reachedDeadState) << diagnostics;
    ASSERT_EQ(target.aiState, Dead) << diagnostics;
    ASSERT_EQ(combat.initialMap, MAP_STONE_CITY) << diagnostics;
    ASSERT_EQ(combat.finalMap, MAP_STONE_CITY) << diagnostics;
    fmt::print("offscreen Stone City troglodyte composition: {}\n", diagnostics);
}

} // namespace

// A fresh-process, explicit macOS diagnostic. --offscreen-gl installs the
// hidden SDL OpenGL input/focus guard before GameStarter configures its window.
GAME_TEST(MM7OffscreenFrame, DISABLED_FirstOutdoorCapture) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM7);
    ASSERT_NE(window->nativeHandle(), nullptr);
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);

    const char *capturePath = std::getenv("MM7_OFFSCREEN_CAPTURE_PATH");
    ASSERT_NE(capturePath, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(capturePath));

    const char *scene = std::getenv("MM7_OFFSCREEN_CAPTURE_SCENE");
    if (scene && std::string_view(scene) == "original-scenery") {
        // The listener rebuilds GL terrain, so change this disposable capture option on the game/context thread.
        game.runGameRoutine([] { engine->config->graphics.SeasonsChange.setValue(false); });
    }
    if (scene && (std::string_view(scene) == "weapon-shop" || std::string_view(scene) == "shop-stock"))
        engine->config->debug.NoMargaret.setValue(true); // Keep the opening conversation from intercepting the shop door.
    const bool zombieScene = scene && (std::string_view(scene) == "zombie-before-cure" ||
                                       std::string_view(scene) == "zombie-after-cure");
    if (zombieScene)
        engine->config->debug.NoActors.setValue(true);
    game.startNewGame();
    ASSERT_EQ(engine->_currentLoadedMapId, MAP_EMERALD_ISLAND);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    if (zombieScene) {
        std::array<std::pair<int, int>, 4> originalAppearance;
        for (int index = 0; index < 4; ++index) {
            Character &character = pParty->pCharacters[index];
            originalAppearance[index] = {character.uCurrentFace, character.uVoiceID};
            character.SetCondition(CONDITION_ZOMBIE, false);
            ASSERT_TRUE(character.IsZombie());
            ASSERT_NE(character.uCurrentFace, originalAppearance[index].first);
        }
        if (std::string_view(scene) == "zombie-after-cure") {
            for (int index = 0; index < 4; ++index) {
                pParty->setActiveCharacterIndex((index + 1) % 4);
                pParty->setHoldingItem(Item(ITEM_POTION_DIVINE_RESTORATION));
                pParty->activeCharacter().useItem(index, true);
                ASSERT_FALSE(pParty->pCharacters[index].IsZombie());
                ASSERT_EQ(pParty->pCharacters[index].uCurrentFace, originalAppearance[index].first);
                ASSERT_EQ(pParty->pCharacters[index].uVoiceID, originalAppearance[index].second);
                ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
            }
        }
    } else if (scene && (std::string_view(scene) == "pause-menu" || std::string_view(scene) == "session-mods")) {
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick(2);
        ASSERT_EQ(current_screen_type, SCREEN_MENU);
        if (std::string_view(scene) == "session-mods") {
            game.pressGuiButton("GameMenu_SessionMods");
            game.tick(2);
            ASSERT_EQ(current_screen_type, SCREEN_OPTIONS);
        }
    } else if (scene && std::string_view(scene) == "breeding-zone") {
        game.teleportTo(MAP_BREEDING_ZONE, Vec3f(), 0);
        ASSERT_EQ(engine->_currentLoadedMapId, MAP_BREEDING_ZONE);
        ASSERT_EQ(current_screen_type, SCREEN_GAME);
        placeAtCaptureStart(MAP_BREEDING_ZONE);
        ASSERT_FALSE(::testing::Test::HasFailure());
    } else if (scene && std::string_view(scene) == "wine-cellar-combat") {
        runWineCellarMovementCombatScene(game);
        ASSERT_FALSE(::testing::Test::HasFatalFailure());
    } else if (scene && std::string_view(scene) == "stone-city-troglodyte") {
        runStoneCityTroglodyteCombatScene(game);
        ASSERT_FALSE(::testing::Test::HasFatalFailure());
    } else if (scene && (std::string_view(scene) == "weapon-shop" || std::string_view(scene) == "shop-stock")) {
        engine->config->debug.NoVideo.setValue(false); // Decode the real room movie in the hidden, null-audio capture.
        game.teleportTo(MAP_EMERALD_ISLAND, Vec3f(13510, 4480, 128), 0);
        game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
        game.tick();
        ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
        ASSERT_TRUE(window_SpeakInHouse);
        ASSERT_EQ(window_SpeakInHouse->houseId(), HOUSE_WEAPON_SHOP_EMERALD_ISLAND);
        if (std::string_view(scene) == "shop-stock") {
            game.pressGuiButton("HouseDialogue_Option0");
            game.tick();
        }
    } else if (scene && std::string_view(scene) == "chest-reroll") {
        ASSERT_FALSE(vChests.empty());
        Chest &chest = vChests[0];
        chest.chestTypeId = 0;
        chest.inventory = ChestInventory(chestTable[0].size);
        chest.inventory.stash(Item(ITEM_RANDOM_LEVEL_4));
        GenerateItemsInChest();
        Chest::PlaceItems(0);
        ASSERT_TRUE(Chest::canReroll(0));
        pGUIWindow_CurrentChest = std::make_unique<GUIWindow_Chest>(0);
        ASSERT_EQ(current_screen_type, SCREEN_CHEST);
    } else if (scene && std::string_view(scene) == "click-loot-popup") {
        ASSERT_FALSE(pActors.empty());
        Actor &actor = pActors[0];
        actor.aiState = Dead;
        actor.attributes &= ~ACTOR_HAS_ITEM;
        actor.carriedItemId = ITEM_NULL;
        for (Item &item : actor.items)
            item.Reset();
        actor.monsterInfo.treasureDropChance = 100;
        actor.monsterInfo.treasureLevel = ITEM_TREASURE_LEVEL_1;
        actor.monsterInfo.treasureType = RANDOM_ITEM_ANY;
        ASSERT_TRUE(actor.canRerollLoot());
        engine->_statusBar->clearAll();
        engine->_statusBar->setPermanent("Game Options");
        openMonsterLootPopup(actor.id);
        ASSERT_EQ(current_screen_type, SCREEN_MONSTER_LOOT);
    }
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());

    const RgbaImage frame = drawOffscreenGameFrame(game, scene && (std::string_view(scene) == "chest-reroll" ||
                                                                  std::string_view(scene) == "click-loot-popup" ||
                                                                  std::string_view(scene) == "weapon-shop" ||
                                                                  std::string_view(scene) == "pause-menu" ||
                                                                  std::string_view(scene) == "session-mods" ||
                                                                  std::string_view(scene) == "shop-stock"));

    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(frame.size(), Sizei(640, 480));
    const Color first = frame[0][0];
    size_t changed = 0;
    size_t nonblackWorld = 0;
    size_t nonblackHud = 0;
    size_t visibleWorldBesidePopup = 0;
    for (int y = 0; y < frame.height(); ++y) {
        for (int x = 0; x < frame.width(); ++x) {
            const Color pixel = frame[y][x];
            changed += pixel != first;
            if (pixel.r || pixel.g || pixel.b) {
                if (x < 460 && y < 350)
                    ++nonblackWorld;
                if (y >= 350)
                    ++nonblackHud;
                if (x < 100 && y < 340)
                    ++visibleWorldBesidePopup;
            }
        }
    }
    EXPECT_GT(changed, 10000u);
    EXPECT_GT(nonblackWorld, 10000u);
    if (!scene || std::string_view(scene) != "click-loot-popup")
        EXPECT_GT(nonblackHud, 10000u);
    else
        EXPECT_GT(visibleWorldBesidePopup, 10000u);

    writeOffscreenCapture(capturePath, frame);
}

GAME_TEST(MM7OffscreenFrame, DISABLED_MapCapture) {
    // Progress capture from a shipped indoor entrance or a named map start, for enroth-capture.
    // MM7_OFFSCREEN_CAPTURE_MAP is a map file name or an index into the map table that wraps around,
    // MM7_OFFSCREEN_CAPTURE_PATH the PNG to write.
    // MM7_OFFSCREEN_CAPTURE_DISMISS_DIALOGUE=1 sends normal Escape before drawing; absent/0 preserves the screen.
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM7);
    ASSERT_NE(window->nativeHandle(), nullptr);
    ASSERT_FALSE(window->isVisible());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);

    const char *capturePath = std::getenv("MM7_OFFSCREEN_CAPTURE_PATH");
    const char *mapValue = std::getenv("MM7_OFFSCREEN_CAPTURE_MAP");
    ASSERT_NE(capturePath, nullptr);
    ASSERT_NE(mapValue, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(capturePath));

    const char *dismissValue = std::getenv("MM7_OFFSCREEN_CAPTURE_DISMISS_DIALOGUE");
    ASSERT_TRUE(!dismissValue || std::string_view(dismissValue) == "0" || std::string_view(dismissValue) == "1");
    const bool dismissDialogue = dismissValue && std::string_view(dismissValue) == "1";

    std::vector<MapId> maps;
    for (MapId id : pMapTable->pInfos.indices())
        if (!pMapTable->pInfos[id].fileName.empty())
            maps.push_back(id);
    const MapId map = offscreenCaptureMap(mapValue, maps);
    ASSERT_NE(map, MAP_INVALID) << mapValue;
    fmt::print("offscreen capture map: {}\n", pMapTable->pInfos[map].fileName);

    game.startNewGame();
    loadCaptureMap(game, map);
    ASSERT_FALSE(::testing::Test::HasFatalFailure());
    placeAtCaptureStart(map);
    ASSERT_FALSE(::testing::Test::HasFailure());
    ASSERT_FALSE(window->isVisible());

    if (dismissDialogue) {
        ASSERT_TRUE(current_screen_type == SCREEN_GAME || current_screen_type == SCREEN_NPC_DIALOGUE);
        const bool hadDialogue = current_screen_type == SCREEN_NPC_DIALOGUE;
        if (hadDialogue) {
            ASSERT_NE(pDialogueWindow, nullptr);
            game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
            game.tick(2);
        }
        // Check real input effects before the draw helper can force SCREEN_GAME.
        ASSERT_EQ(uGameState, GAME_STATE_PLAYING);
        ASSERT_EQ(current_screen_type, SCREEN_GAME);
        ASSERT_EQ(GetCurrentMenuID(), MENU_NONE);
        ASSERT_EQ(pDialogueWindow, nullptr);
        fmt::print("offscreen capture dialogue: {} -> released; actual game screen confirmed\n", hadDialogue);
    }

    const RgbaImage frame = drawOffscreenGameFrame(game);
    ASSERT_FALSE(window->isVisible());
    ASSERT_EQ(frame.size(), Sizei(640, 480));
    EXPECT_TRUE(std::ranges::all_of(frame.pixels(), [](Color pixel) { return pixel.a == 255; }));
    writeOffscreenCapture(capturePath, frame);
}

GAME_TEST(MM7OffscreenFrame, MapCaptureUsesTargetMapStart) {
    game.startNewGame();
    for (MapId map : {MAP_TATALIA, MAP_AVLEE, MAP_SHOALS}) {
        loadCaptureMap(game, map);
        ASSERT_FALSE(::testing::Test::HasFatalFailure());
        const CaptureStart start = placeAtCaptureStart(map);
        ASSERT_FALSE(::testing::Test::HasFailure());
        EXPECT_EQ(pParty->pos, start.placement.pos);
        if (map == MAP_TATALIA || map == MAP_AVLEE)
            EXPECT_NE(start.point, MAP_START_POINT_PARTY);
    }
}

GAME_TEST(MM7OffscreenFrame, IndoorCapturesUseShippedEntrances) {
    game.startNewGame();
    for (std::string_view file : {"d01.blv", "mdt10.blv", "mdt09.blv", "mdt02.blv"}) {
        SCOPED_TRACE(file);
        const MapId map = pMapTable->GetMapInfo(file);
        ASSERT_NE(map, MAP_INVALID);
        loadCaptureMap(game, map);
        ASSERT_FALSE(::testing::Test::HasFatalFailure());
        ASSERT_EQ(uCurrentlyLoadedLevelType, LEVEL_INDOOR);
        const CaptureStart start = placeAtCaptureStart(map);
        ASSERT_FALSE(::testing::Test::HasFailure());
        EXPECT_FALSE(start.point.has_value());
        EXPECT_NE(start.source, "named map start");
        EXPECT_NE(pIndoor->GetSector(pParty->pos), 0);
    }
}

GAME_TEST(MM7Rendering, SharedRendererSettingsDefaultsAndValidation) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM7);
    checkRendererSettingsDefaultsForTest();
}

GAME_TEST(MM7Rendering, CompactSpriteStorageIsDefaultAndOptOut) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM7);
    checkCompactSpriteStorageForTest();
}

GAME_TEST(MM7Rendering, DISABLED_RealGpuIndexedAndWorldTextureState) {
    // Indexed sprite storage, then exact world array state on Emerald Island and in a dungeon under the default, a
    // lower anisotropy request and the legacy opt-out. Hidden OpenGL window, see docs/renderer-settings.md.
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM7);
    ASSERT_NE(window->nativeHandle(), nullptr);
    ASSERT_FALSE(window->isVisible());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);

    game.runGameRoutine([] { checkIndexedSpriteGpuStorageForTest(); });
    ASSERT_FALSE(::testing::Test::HasFatalFailure());

    game.startNewGame();
    ASSERT_EQ(engine->_currentLoadedMapId, MAP_EMERALD_ISLAND);
    ASSERT_EQ(uCurrentlyLoadedLevelType, LEVEL_OUTDOOR);
    checkWorldTextureProfilesForTest(game, true);
    ASSERT_FALSE(::testing::Test::HasFatalFailure());

    const MapId dungeon = pMapTable->GetMapInfo("d01.blv");
    ASSERT_NE(dungeon, MAP_INVALID);
    loadCaptureMap(game, dungeon);
    ASSERT_FALSE(::testing::Test::HasFatalFailure());
    ASSERT_EQ(uCurrentlyLoadedLevelType, LEVEL_INDOOR);
    placeAtCaptureStart(dungeon);
    ASSERT_FALSE(::testing::Test::HasFailure());
    checkWorldTextureProfilesForTest(game, false);
    ASSERT_FALSE(window->isVisible());
}
