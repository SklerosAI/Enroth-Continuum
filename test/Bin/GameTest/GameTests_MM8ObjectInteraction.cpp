#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <initializer_list>
#include <numbers>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "BookshelfForTest.h"
#include "MM8ChestTestHelpers.h"
#include "MM8EnvironmentTestHelpers.h"
#include "MM8LatchTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Camera.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Localization.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/Pid.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/UIDialogue.h"
#include "GUI/UI/UIStatusBar.h"

#include "Utility/Exception.h"

constexpr int kReach = 512; // View depth that Space and a click reach, MM8-Rel.exe's 512 for both.
constexpr int kInside = kReach - 24;
constexpr int kOutside = kReach + 24;
constexpr int kGuard = 40; // An NPC named Guard, with no profession.
constexpr int kEmptyShelf = 5; // The shelf choice of d20 event 452 that gives nothing.
constexpr int kBarrelRadius = 16; // Of dec03, the barrel by the Dagger Wound start.
constexpr int kEmptyBarrel = 268; // The global event of an emptied barrel.
constexpr int kFortressExit = 1494; // A d25 exit door, its event offers to leave for out08.

/** Something the party uses in place, the line it walks up to it along, and what a use of it changes. */
struct Usable {
    std::string_view map;
    Vec2f plane;                        // The point of that line at the target's view depth.
    float floor;
    int yaw;                            // In degrees, facing the target.
    std::function<Pid(EngineController &)> place; // Returns the target, spawning it first if it's an actor.
    std::string_view outsideLabel;      // Status bar text while pointing at it from just out of reach.
    std::string_view insideLabel;
    std::function<std::vector<int>()> state;
    std::vector<int> before;
    std::vector<int> after;
    bool readsShelf = false;            // Its event draws a shelf choice, taken to be the empty one.
};

static void beginInteraction(EngineController &game) {
    // A new hero on Dagger Wound, with no monsters on any map and Fortune's Turn off.
    engine->config->debug.NoActors.setValue(true);
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    engine->config->gameplay.MM8MonsterLootRerollInGame.setValue(false);
    engine->config->gameplay.MM8OtherLootRerollInGame.setValue(false);
    ASSERT_EQ(engine->config->gameplay.KeyboardInteractionDepth.value(), kReach);
    ASSERT_EQ(engine->config->gameplay.MouseInteractionDepth.value(), kReach);
}

static void standAt(EngineController &game, const Usable &usable, int depth) {
    // Stands the party so that the camera, which trails it, sees the target at the given view depth.
    const MapId map = pMapTable->GetMapInfo(usable.map);
    const float yaw = usable.yaw * std::numbers::pi_v<float> / 180;
    const Vec2f stand = usable.plane - Vec2f(std::cos(yaw), std::sin(yaw)) * static_cast<float>(depth - pParty->_yawGranularity);
    const Vec3f position(stand.x, stand.y, usable.floor + 1);
    if (engine->_currentLoadedMapId != map) {
        game.teleportTo(map, position, usable.yaw);
        game.goToGame();
    }
    pParty->velocity = Vec3f();
    game.teleportTo(map, position, usable.yaw);
    pParty->velocity = Vec3f();
}

static std::function<Pid(EngineController &)> existing(Pid target) {
    return [target](EngineController &) { return target; };
}

static Pid spawnGuard(EngineController &game, Vec3f position) {
    // A friendly monster that talks as the Guard NPC.
    Actor *guard = game.spawnMonster(position, static_cast<MonsterId>(4), SPAWN_DUMMY | SPAWN_FRIENDLY);
    guard->npcId = kGuard;
    return Pid::actor(guard->id);
}

static void pointAt(EngineController &game, Pid target) {
    switch (target.type()) {
    case OBJECT_Actor: game.pointMouseAtActor(target.id()); return;
    case OBJECT_Decoration: game.pointMouseAtDecoration(target.id()); return;
    case OBJECT_Sprite: game.pointMouseAtSprite(target.id()); return;
    default: game.pointMouseAtFace(target.id()); return;
    }
}

static void pointMouseAtHiddenFace(EngineController &game, int faceId) {
    // Moves the mouse to where the middle of the face would show if nothing stood in front of it.
    const Vec3f center = pIndoor->faces[faceId].boundingBox.center();
    game.moveMouse(pCamera3D->Project(pCamera3D->ViewTransform(&center)).toInt());
    game.tick();
}

static bool showsNothingHere() {
    return engine->_statusBar->get() == localization->str(LSTR_NOTHING_HERE);
}

static void waitForNothingHereToFade(EngineController &game) {
    // The status bar keeps an event line for two seconds, and a second "Nothing here" doesn't replace a showing one.
    for (int frame = 0; frame < 40 && showsNothingHere(); ++frame)
        game.tick();
}

static bool spriteLiesAt(Vec2f position) {
    return std::ranges::any_of(pSpriteObjects, [=](const SpriteObject &object) {
        return object.uObjectDescID && object.vPosition.xy() == position;
    });
}

static int spriteAt(Vec2f position) {
    for (int i = 0; i < std::ssize(pSpriteObjects); i++)
        if (pSpriteObjects[i].uObjectDescID && pSpriteObjects[i].vPosition.xy() == position)
            return i;
    throw Exception("No sprite at ({}, {})", position.x, position.y);
}

static std::function<std::vector<int>()> doorStates(MapId map, std::vector<int> doorIds) {
    return [map, doorIds] {
        std::vector<int> result;
        if (engine->_currentLoadedMapId != map)
            return result;
        for (int doorId : doorIds) {
            auto door = std::ranges::find(pIndoor->doors, doorId, &BLVDoor::doorId);
            result.push_back(door == pIndoor->doors.end() ? -1 : std::to_underlying(door->state));
        }
        return result;
    };
}

static std::vector<int> states(std::initializer_list<DoorState> doors) {
    std::vector<int> result;
    for (DoorState door : doors)
        result.push_back(std::to_underlying(door));
    return result;
}

static std::vector<Usable> usables() {
    // A door, a shelf, a button, an item and a friendly actor in the Mad Necromancer's Lab, and a chest in the
    // Abandoned Pirate Keep. Nothing else that Space or a click would pick lies within reach of their stands.
    const MapId lab = pMapTable->GetMapInfo("d20.blv");
    const Vec2f bottle(-1818, 294); // On a shelf. A resting item is lifted one unit above what it lies on.
    return {
        {"d20.blv", Vec2f(-1688, 640), 0, 0, existing(Pid::face(65)), "", "Door",
            doorStates(lab, {51, 52}), states({DOOR_CLOSED, DOOR_CLOSED}), states({DOOR_OPENING, DOOR_OPENING})},
        {"d20.blv", Vec2f(-2016, 1088), 0, 90, existing(Pid::face(582)), "", "Bookshelf",
            [=] { return std::vector<int>{mapVariable(lab, 39).value_or(-1)}; }, {0}, {1}, true},
        {"d20.blv", Vec2f(-1136, 1432), 0, 90, existing(Pid::face(1353)), "", "Button",
            doorStates(lab, {1}), states({DOOR_OPEN}), states({DOOR_CLOSING})},
        {"d20.blv", Vec2f(-1930, bottle.y), 0, 270, [=](EngineController &) { return Pid::sprite(spriteAt(bottle)); },
            "Potion Bottle", "Get Potion Bottle",
            [=] { return std::vector<int>{engine->_currentLoadedMapId == lab && spriteLiesAt(bottle)}; }, {1}, {0}},
        {"d20.blv", Vec2f(-2100, 700), 0, 0, [](EngineController &game) { return spawnGuard(game, Vec3f(-2100, 700, 0)); },
            "Guard", "Guard", [] { return std::vector<int>{std::to_underlying(current_screen_type)}; },
            {std::to_underlying(SCREEN_GAME)}, {std::to_underlying(SCREEN_NPC_DIALOGUE)}},
        {"d32.blv", Vec2f(-2621, -3188), 64, 180, existing(Pid::face(2115)), "", "Chest",
            [] { return std::vector<int>{chestWindow()}; }, {-1}, {4}},
    };
}

enum class Input {
    INPUT_SPACE,
    INPUT_CLICK,
};
using enum Input;

static void use(EngineController &game, Input input) {
    // Presses Space, or clicks where the mouse points.
    if (input == INPUT_SPACE) {
        pressSpace(game);
    } else {
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick(2); // The click reaches the world on the frame after it.
    }
}

static void useOnlyInReach(EngineController &game, TestController &test, CommonTapeRecorder &tapes, Input input) {
    // Uses each target from just out of reach and then from just within it.
    for (const Usable &usable : usables()) {
        SCOPED_TRACE(std::string(usable.insideLabel));
        standAt(game, usable, kOutside);
        const Pid target = usable.place(game);
        for (bool inReach : {false, true}) {
            standAt(game, usable, inReach ? kInside : kOutside);
            if (input == INPUT_CLICK)
                pointAt(game, target);
            auto state = tapes.custom(usable.state);
            test.startTaping();
            game.tick();
            std::optional<bookshelf_test::ScopedBookshelfRng> shelf;
            if (usable.readsShelf && inReach)
                shelf.emplace(std::initializer_list<int>{kEmptyShelf});
            use(game, input);
            if (shelf)
                EXPECT_TRUE(shelf->consumed());
            shelf.reset();
            test.stopTaping();
            EXPECT_EQ(state, inReach ? tape(usable.before, usable.after) : tape(usable.before));
            game.goToGame(); // Closes the chest or the dialogue.
        }
    }
}

static int statTotal(const Character &character) {
    int total = 0;
    for (Attribute stat : allStatAttributes())
        total += character._stats[stat];
    return total;
}

static Usable barrel() {
    const int decoration = decorationAt(Vec3f(3744, 14632, 544));
    return {"out01.odm", Vec2f(3744, 14632), 544, 0, existing(Pid::decoration(decoration)), "", "", {}, {}, {}};
}

GAME_TEST(MM8ObjectInteraction, PointingNamesWhatIsInReach) {
    // Pointing at a door, a shelf, a button or a chest names it only within reach. An item on the floor is named from
    // anywhere and offered to take within reach, and a friendly actor is named from anywhere.
    ASSERT_NO_FATAL_FAILURE(beginInteraction(game));
    for (const Usable &usable : usables()) {
        SCOPED_TRACE(std::string(usable.insideLabel));
        standAt(game, usable, kOutside);
        const Pid target = usable.place(game);
        for (bool inReach : {false, true}) {
            standAt(game, usable, inReach ? kInside : kOutside);
            pointAt(game, target);
            auto status = tapes.statusBar();
            test.startTaping();
            game.tick();
            test.stopTaping();
            EXPECT_EQ(status, tape<std::string>(std::string(inReach ? usable.insideLabel : usable.outsideLabel)));
        }
    }
}

GAME_TEST(MM8ObjectInteraction, SpaceUsesOnlyWhatIsInReach) {
    // Space opens a door, reads a shelf, presses a button, takes an item, talks to a friendly actor and opens a chest
    // when the party stands within reach, and does nothing from a step farther away.
    ASSERT_NO_FATAL_FAILURE(beginInteraction(game));
    useOnlyInReach(game, test, tapes, INPUT_SPACE);
}

GAME_TEST(MM8ObjectInteraction, ClickUsesOnlyWhatIsInReach) {
    // A click opens a door, reads a shelf, presses a button, takes an item, talks to a friendly actor and opens a chest
    // when the party stands within reach, and does nothing from a step farther away.
    ASSERT_NO_FATAL_FAILURE(beginInteraction(game));
    useOnlyInReach(game, test, tapes, INPUT_CLICK);
}

GAME_TEST(MM8ObjectInteraction, NearerActorTakesTheSpaceMeantForAShelf) {
    // Space uses the nearest thing within reach. A friendly actor standing between the party and a shelf answers it, and
    // the shelf behind the actor isn't read.
    ASSERT_NO_FATAL_FAILURE(beginInteraction(game));
    const Usable shelf = usables()[1];
    standAt(game, shelf, kInside);
    spawnGuard(game, Vec3f(shelf.plane.x, shelf.plane.y - 200, 0));
    auto read = tapes.custom(shelf.state);
    auto screen = tapes.screen();
    auto speaker = tapes.custom([] { return speakingNpcId; });
    test.startTaping();
    game.tick();
    pressSpace(game);
    test.stopTaping();
    EXPECT_EQ(read, tape(shelf.before));
    EXPECT_EQ(screen, tape(SCREEN_GAME, SCREEN_NPC_DIALOGUE));
    EXPECT_EQ(speaker.back(), kGuard);
}

GAME_TEST(MM8ObjectInteraction, ClickReachesADecorationByItsNearEdge) {
    // A click uses a decoration whose near edge is within reach. The barrel by the Dagger Wound start stays full when
    // its edge is just out of reach and is drunk from once the edge comes within reach.
    ASSERT_NO_FATAL_FAILURE(beginInteraction(game));
    const Usable usable = barrel();
    const Pid target = usable.place(game);
    const int decoration = target.id();
    for (bool inReach : {false, true}) {
        standAt(game, usable, kReach + kBarrelRadius + (inReach ? -8 : 8));
        pointAt(game, target);
        auto stats = charTapes.custom(0, statTotal);
        auto empty = tapes.custom([=] { return decorationEvent(decoration) == kEmptyBarrel; });
        test.startTaping();
        game.tick();
        use(game, INPUT_CLICK);
        test.stopTaping();
        EXPECT_EQ(stats.delta(), inReach ? 2 : 0);
        EXPECT_EQ(empty, inReach ? tape(false, true) : tape(false));
    }
}

GAME_TEST(MM8ObjectInteraction, SpaceReachesADecorationByItsMiddle) {
    // Space uses a decoration whose middle is within reach, wherever its edge is. The barrel by the Dagger Wound start
    // stays full from a depth that a click would reach, and is drunk from once its middle comes within reach.
    ASSERT_NO_FATAL_FAILURE(beginInteraction(game));
    const Usable usable = barrel();
    const int decoration = usable.place(game).id();
    for (bool inReach : {false, true}) {
        standAt(game, usable, inReach ? kInside : kReach + kBarrelRadius - 8);
        auto stats = charTapes.custom(0, statTotal);
        auto empty = tapes.custom([=] { return decorationEvent(decoration) == kEmptyBarrel; });
        test.startTaping();
        game.tick();
        pressSpace(game);
        test.stopTaping();
        EXPECT_EQ(stats.delta(), inReach ? 2 : 0);
        EXPECT_EQ(empty, inReach ? tape(false, true) : tape(false));
    }
}

GAME_TEST(MM8ObjectInteraction, WallBetweenThePartyAndAnExitDoorBlocksSpaceAndClick) {
    // A wall between the party and a door within reach keeps Space and a click from using the door. Both land on the
    // wall, which says "Nothing here", and Space from the door's own room offers to leave.
    ASSERT_NO_FATAL_FAILURE(beginInteraction(game));
    const MapId fortress = pMapTable->GetMapInfo("d25.blv");
    const Vec3f behindTheWall(-2596, -964, 1); // In the hall north of the exit's room, the door's middle behind the hall's east wall.
    const Vec3f beforeTheDoor(-2515, -1216, 1);
    game.teleportTo(fortress, behindTheWall, 306);
    game.goToGame();
    pParty->velocity = Vec3f();
    game.teleportTo(fortress, behindTheWall, 306);
    ASSERT_EQ(pParty->pos.xy(), behindTheWall.xy());
    pointMouseAtHiddenFace(game, kFortressExit);
    auto screen = tapes.screen();
    auto nothingHere = tapes.custom(showsNothingHere);
    test.startTaping();
    game.tick();
    pressSpace(game);
    waitForNothingHereToFade(game);
    use(game, INPUT_CLICK);
    waitForNothingHereToFade(game);
    test.stopTaping();
    pParty->velocity = Vec3f();
    game.teleportTo(fortress, beforeTheDoor, 0);
    test.startTaping();
    game.tick();
    pressSpace(game);
    test.stopTaping();
    EXPECT_EQ(nothingHere, tape(false, true, false, true, false));
    EXPECT_EQ(screen, tape(SCREEN_GAME, SCREEN_INPUT_BLV));
}

GAME_TEST(MM8ObjectInteraction, DISABLED_CaptureWallHidesTheExitDoor) {
    // Frames for review: the fortress hall with the exit door behind its east wall, the "Nothing here" that Space
    // shows there, and the door seen from its own room.
    ASSERT_FALSE(window->isVisible());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *path = std::getenv("MM8_SYSTEMS_CAPTURE_PATH");
    ASSERT_NE(path, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(path));
    const std::string base = std::string(path).substr(0, std::string_view(path).size() - 4);
    const auto capture = [&](std::string_view suffix) {
        writeOffscreenCapture(fmt::format("{}-{}.png", base, suffix).c_str(), drawOffscreenGameFrame(game));
    };
    ASSERT_NO_FATAL_FAILURE(beginInteraction(game));
    const MapId fortress = pMapTable->GetMapInfo("d25.blv");
    const Vec3f behindTheWall(-2596, -964, 1);
    const Vec3f beforeTheDoor(-2515, -1216, 1);
    game.teleportTo(fortress, behindTheWall, 306);
    game.goToGame();
    pParty->velocity = Vec3f();
    game.teleportTo(fortress, behindTheWall, 306);
    game.tick();
    capture("hall");
    pressSpace(game);
    ASSERT_TRUE(showsNothingHere());
    capture("nothing-here");
    pParty->velocity = Vec3f();
    game.teleportTo(fortress, beforeTheDoor, 0);
    game.tick();
    capture("door-room");
}
