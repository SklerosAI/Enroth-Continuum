#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <numbers>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8DungeonFaceTestHelpers.h"
#include "MM8EnvironmentTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8FortuneTestHelpers.h"
#include "MM8NpcScriptTestHelpers.h"
#include "MM8ProfileTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/EvtEnums.h"
#include "Engine/Graphics/FaceEnums.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/LocationFunctions.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/MM8/MM8EventFeedback.h"
#include "Engine/Localization.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Objects/Item.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/Spells/SpellBuff.h"
#include "Engine/Spells/SpellEnums.h"
#include "Engine/Tables/AutonoteTable.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/Books/AutonotesBook.h"
#include "GUI/UI/UIStatusBar.h"

#include "Library/Config/AnyConfigEntry.h"

#include "Utility/Exception.h"
#include "Utility/ScopeGuard.h"

static void createHero(EngineController &game) {
    // Creates the MM8 hero with the default class and enters Dagger Wound Island.
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_A, PlatformKey::KEY_R, PlatformKey::KEY_I}) {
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
    game.tick(12);
    game.goToGame();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

static void useEventFace(EngineController &game, int eventId) {
    // Stands the party in front of a side face that runs the event, facing it, and presses Space.
    const bool indoor = uCurrentlyLoadedLevelType == LEVEL_INDOOR;
    const std::vector<BLVFace> &faces = indoor ? pIndoor->faces : pOutdoor->faces;
    for (const BLVFace &face : faces) {
        if (face.eventId != eventId || face.facePlane.normal.xy().length() < 0.5f)
            continue;
        const Vec3f center = face.boundingBox.center();
        const Vec2f normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
        const auto &vertices = indoor ? pIndoor->vertices : pOutdoor->vertices;
        float floor = center.z;
        for (int vertex : face.vertexIds)
            floor = std::min(floor, vertices[vertex].z);
        const Vec3f stand(center.x + normal.x * 150, center.y + normal.y * 150, floor + 1);
        if (indoor && pIndoor->GetSector(stand) == 0)
            continue; // The face stands against a wall on this side.
        pParty->velocity = Vec3f();
        game.teleportTo(engine->_currentLoadedMapId, stand, std::lround(std::atan2(-normal.y, -normal.x) * 180 / std::numbers::pi));
        pParty->velocity = Vec3f();
        game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
        game.tick();
        return;
    }
    throw Exception("No face to stand in front of runs event {}", eventId);
}

static void travel(EngineController &game, int eventId) {
    // Uses the map exit that runs the event and confirms the trip.
    useEventFace(game, eventId);
    if (current_screen_type == SCREEN_INPUT_BLV || current_screen_type == SCREEN_CHANGE_LOCATION) {
        game.pressGuiButton("Transition_Yes");
        game.tick();
    }
    game.skipLoadingScreen();
    game.tick();
    if (current_screen_type == SCREEN_NPC_DIALOGUE) { // The Abandoned Temple's priest greets the party.
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
    }
}

static void arrive(EngineController &game, std::string_view map, Vec3f position) {
    // Teleports the party onto the map and takes its actors out, so no monster or townsperson walks between the party
    // and what it uses.
    game.teleportTo(pMapTable->GetMapInfo(map), position, 0);
    game.goToGame();
    for (Actor &actor : pActors)
        actor.aiState = Removed;
}

static bool clickIndoorFaceFrom(EngineController &game, int faceId, Vec3f stand) {
    // Stands the party at the spot, points at the face and clicks it once. Returns false if the face can't be clicked
    // from there.
    const Vec3f center = pIndoor->faces[faceId].boundingBox.center();
    const Vec2f delta = center.xy() - stand.xy();
    const int yaw = std::lround(std::atan2(delta.y, delta.x) * 180 / std::numbers::pi);
    const int pitch = std::clamp<int>(std::lround(std::atan2(center.z - stand.z - pParty->eyeLevel, delta.length()) *
        180 / std::numbers::pi), -40, 40);
    pParty->velocity = Vec3f();
    game.teleportTo(engine->_currentLoadedMapId, stand, yaw, pitch);
    pParty->velocity = Vec3f();
    try {
        game.pointMouseAtFace(faceId);
    } catch (const Exception &) {
        return false; // Something stands between the party and the face.
    }
    if (engine->PickMouseForInteraction().pid != Pid::face(faceId))
        return false; // The face is visible but out of reach.
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick(2); // Observe settled interaction feedback before the caller reads its tapes.
    return true;
}

static void clickIndoorEventFace(EngineController &game, int eventId, Vec2f approach) {
    // Stands the party on a plain floor in front of an indoor face that runs the event and faces the approach
    // direction, points at the face and clicks it once.
    for (int i = 0; i < std::ssize(pIndoor->faces); i++) {
        const BLVFace &face = pIndoor->faces[i];
        const Vec2f normal = face.facePlane.normal.xy();
        if (face.eventId != eventId || !face.Clickable() || normal.length() < 0.5f || dot(normal / normal.length(), approach) < 0.9f)
            continue;
        const Vec3f center = face.boundingBox.center();
        for (int distance : {100, 180, 250}) {
            Vec3f stand(center.x + approach.x * distance, center.y + approach.y * distance, center.z);
            int sector = pIndoor->GetSector(stand);
            if (sector == 0)
                continue; // This spot is outside the level.
            int floorFace = -1;
            const float floor = GetIndoorFloorZ(stand, &sector, &floorFace);
            if (floor <= -29000 || floorFace < 0 || pIndoor->faces[floorFace].eventId != 0 ||
                (pIndoor->faces[floorFace].attributes & FACE_IsFluid))
                continue; // The party would stand on another object, in water or in the air.
            stand.z = floor + 1;
            if (!clickIndoorFaceFrom(game, i, stand))
                continue;
            ASSERT_FALSE(engine->_messageQueue->hasPendingForSave());
            return;
        }
    }
    throw Exception("No face of event {} can be clicked", eventId);
}

static void clickIndoorEventFaceFrom(EngineController &game, int eventId, Vec3f stand) {
    // Clicks a face that runs the event once, from where the party stands.
    for (int i = 0; i < std::ssize(pIndoor->faces); i++) {
        if (pIndoor->faces[i].eventId != eventId || !pIndoor->faces[i].Clickable() || !clickIndoorFaceFrom(game, i, stand))
            continue;
        ASSERT_FALSE(engine->_messageQueue->hasPendingForSave());
        return;
    }
    throw Exception("No face of event {} can be clicked from ({}, {}, {})", eventId, stand.x, stand.y, stand.z);
}

static int castSprites(SpellId spell) {
    // The spell's projectiles that are flying or bursting on the map.
    return std::ranges::count_if(pSpriteObjects, [=](const SpriteObject &object) {
        return object.uObjectDescID != 0 && object.uSpellID == spell;
    });
}

static AccessibleVector<Vec3i> fireballBursts() {
    // Where the bursting Fireballs on the map are, rounded and sorted.
    AccessibleVector<Vec3i> result;
    for (const SpriteObject &object : pSpriteObjects)
        if (object.uObjectDescID != 0 && object.spriteId == SPRITE_SPELL_FIRE_FIREBALL_IMPACT)
            result.push_back(Vec3i(std::lround(object.vPosition.x), std::lround(object.vPosition.y), std::lround(object.vPosition.z)));
    std::ranges::sort(result, [](const Vec3i &l, const Vec3i &r) { return std::tie(l.x, l.y, l.z) < std::tie(r.x, r.y, r.z); });
    return result;
}

static DoorState doorState(int doorId) {
    // The state of the door on the indoor map the party is in.
    return std::ranges::find(pIndoor->doors, doorId, &BLVDoor::doorId)->state;
}

static void waitForRecovery(EngineController &game) {
    // Ticks until the only hero has recovered and can use an object again.
    for (int frame = 0; frame < 100 && !pParty->hasActiveCharacter(); ++frame)
        game.tick();
    ASSERT_TRUE(pParty->hasActiveCharacter());
}

static int unicornKing() {
    // The Unicorn King's actor while the party is in Murmurwoods, or -1.
    if (engine->_currentLoadedMapId != pMapTable->GetMapInfo("out07.odm"))
        return -1;
    for (const Actor &actor : pActors)
        if (actor.uniqueNameIndex == 7) // placemon.txt's Unicorn King.
            return actor.id;
    return -1;
}

static bool unicornKingIsThere() {
    // Whether the Unicorn King stands alive in Murmurwoods.
    const int king = unicornKing();
    return king >= 0 && !(pActors[king].attributes & ACTOR_UNKNOW11) && !pActors[king].IsNotAlive();
}

static void isolateUnicornKing() {
    // Takes every other actor out of the map, so no attack keeps the party recovering.
    const int king = unicornKing();
    for (Actor &actor : pActors)
        if (actor.id != king)
            actor.aiState = Removed;
}

static void setActualStats(Character &character, int value) {
    for (Attribute stat : allStatAttributes())
        character._stats[stat] += value - character.GetActualStat(stat);
    for (Attribute stat : allStatAttributes())
        ASSERT_EQ(character.GetActualStat(stat), value);
}

static void arriveAtSideInteraction(EngineController &game, std::string_view map) {
    if (engine->_currentLoadedMapId != pMapTable->GetMapInfo(map))
        ASSERT_NO_FATAL_FAILURE(npc_script_test::arriveOn(game, std::string(map)));
    game.goToGame();
    for (Actor &actor : pActors)
        actor.aiState = Removed;
}

GAME_TEST(MM8EnvironmentEvents, CauldronRaisesOneResistanceOnceThenStaysEmpty) {
    // A full cauldron adds 2 to one base resistance of the active character, notes it in the autonotes and turns into
    // an empty cauldron that changes nothing on the next click.
    createHero(game);
    constexpr DecorationId cauldronType = static_cast<DecorationId>(194);
    constexpr int emptyCauldron = 276;
    int cauldron = -1;
    for (std::string_view map : {"out03.odm", "out04.odm", "out05.odm", "out08.odm"}) {
        game.teleportTo(pMapTable->GetMapInfo(map), Vec3f(0, 0, 1000), 0);
        game.goToGame();
        for (size_t i = 0; i < pLevelDecorations.size() && cauldron == -1; i++)
            if (pLevelDecorations[i].uDecorationDescID == cauldronType && decorationEvent(i) != emptyCauldron)
                cauldron = i;
        if (cauldron != -1)
            break;
    }
    ASSERT_NE(cauldron, -1);
    const int fullCauldron = decorationEvent(cauldron);
    ASSERT_GE(fullCauldron, 277);
    ASSERT_LE(fullCauldron, 280);

    // Events 277 to 280 raise fire, water, air and earth resistance, in this order, and set autonotes 40 to 43.
    const int autonote = 40 + (fullCauldron - 277);
    const std::array resistanceTapes = {charTapes.resistance(0, ATTRIBUTE_RESIST_FIRE), charTapes.resistance(0, ATTRIBUTE_RESIST_WATER),
                                        charTapes.resistance(0, ATTRIBUTE_RESIST_AIR), charTapes.resistance(0, ATTRIBUTE_RESIST_EARTH)};
    auto cauldronTape = tapes.custom([=] { return decorationEvent(cauldron); });
    auto autonoteTape = tapes.custom([=] { return pParty->hasAutonote(autonote); });
    auto statusTape = tapes.statusBar();
    test.startTaping();
    game.tick();
    clickDecoration(game, cauldron);
    clickDecoration(game, cauldron);
    test.stopTaping();

    for (int i = 0; i < std::ssize(resistanceTapes); i++) {
        if (277 + i == fullCauldron) {
            EXPECT_EQ(resistanceTapes[i].size(), 2);
            EXPECT_EQ(resistanceTapes[i].delta(), 2);
        } else {
            EXPECT_EQ(resistanceTapes[i].size(), 1);
        }
    }
    EXPECT_EQ(cauldronTape, tape(fullCauldron, emptyCauldron));
    EXPECT_EQ(autonoteTape, tape(false, true));
    const std::string fullCauldronText = statusTexts(EVT_SOURCE_GLOBAL, fullCauldron).at(0);
    EXPECT_CONTAINS(statusTape, fullCauldronText);
    EXPECT_EQ(statusTape.back(), statusTexts(EVT_SOURCE_GLOBAL, emptyCauldron).at(0));
}

GAME_TEST(MM8EnvironmentEvents, EmptiedBarrelIsGoneAfterTheMapIsLeftAndEnteredAgain) {
    // An emptied barrel stays on the map and refuses a second drink until the party walks into the Abandoned Temple
    // and back out to Dagger Wound Island. MM8 stores an empty barrel as the zero byte that also marks a removed
    // decoration, so the map load hides it and there is nothing left to click.
    createHero(game);
    const MapId island = pMapTable->GetMapInfo("out01.odm");
    const MapId temple = pMapTable->GetMapInfo("d05.blv");
    constexpr int emptyBarrel = 268;
    const int barrel = decorationAt(Vec3f(3744, 14632, 544));
    const int fullBarrel = decorationEvent(barrel);
    ASSERT_GE(fullBarrel, 269);
    ASSERT_LE(fullBarrel, 275);

    // Events 269 to 275 raise these base stats and set these autonotes, in this order.
    constexpr std::array barrelStats = {ATTRIBUTE_MIGHT, ATTRIBUTE_ACCURACY, ATTRIBUTE_PERSONALITY, ATTRIBUTE_INTELLIGENCE,
                                        ATTRIBUTE_ENDURANCE, ATTRIBUTE_SPEED, ATTRIBUTE_LUCK};
    constexpr std::array barrelAutonotes = {33, 37, 35, 34, 36, 38, 39};
    const int autonote = barrelAutonotes[fullBarrel - 269];
    std::vector<TestTape<int>> statTapes;
    for (Attribute stat : barrelStats)
        statTapes.push_back(charTapes.custom(0, [=](const Character &character) { return character._stats[stat]; }));
    auto mapTape = tapes.map();
    auto hiddenTape = tapes.custom([=] {
        return engine->_currentLoadedMapId == island && barrel < std::ssize(pLevelDecorations) &&
            (pLevelDecorations[barrel].uFlags & LEVEL_DECORATION_INVISIBLE);
    });
    auto autonoteTape = tapes.custom([=] { return pParty->hasAutonote(autonote); });
    auto statusTape = tapes.statusBar();
    test.startTaping();
    game.tick();
    clickDecoration(game, barrel);
    clickDecoration(game, barrel);
    travel(game, 501); // The temple entrance on the island.
    travel(game, 501); // The temple's exit back to the island.
    EXPECT_THROW(clickDecoration(game, barrel), Exception);
    test.stopTaping();

    EXPECT_EQ(mapTape, tape(island, temple, island));
    EXPECT_EQ(hiddenTape, tape(false, true));
    for (int i = 0; i < std::ssize(statTapes); i++) {
        if (269 + i == fullBarrel) {
            EXPECT_EQ(statTapes[i].size(), 2);
            EXPECT_EQ(statTapes[i].delta(), 2);
        } else {
            EXPECT_EQ(statTapes[i].size(), 1);
        }
    }
    EXPECT_EQ(autonoteTape, tape(false, true));
    const std::string fullBarrelText = statusTexts(EVT_SOURCE_GLOBAL, fullBarrel).at(0);
    const std::string emptyBarrelText = statusTexts(EVT_SOURCE_GLOBAL, emptyBarrel).at(0);
    EXPECT_CONTAINS(statusTape, fullBarrelText);
    EXPECT_CONTAINS(statusTape, emptyBarrelText);
    EXPECT_EQ(decorationEvent(barrel), emptyBarrel);
}

GAME_TEST(MM8EnvironmentEvents, CampfireGivesOneToThreeFoodAndGoesOut) {
    // The Dagger Wound campfire gives the party 1 to 3 food, says so on the status line and goes out, so there is
    // nothing left to click.
    createHero(game);
    constexpr int campfireEvent = 285;
    const int campfire = decorationOfType(static_cast<DecorationId>(193));
    ASSERT_EQ(decorationEvent(campfire), campfireEvent);

    auto foodTape = tapes.food();
    auto goneTape = tapes.custom([=] { return static_cast<bool>(pLevelDecorations[campfire].uFlags & LEVEL_DECORATION_INVISIBLE); });
    auto statusTape = tapes.statusBar();
    test.startTaping();
    game.tick();
    clickDecoration(game, campfire);
    EXPECT_THROW(clickDecoration(game, campfire), Exception);
    test.stopTaping();

    ASSERT_EQ(foodTape.size(), 2);
    EXPECT_GE(foodTape.delta(), 1);
    EXPECT_LE(foodTape.delta(), 3);
    EXPECT_EQ(goneTape, tape(false, true));
    EXPECT_CONTAINS(statusTape, localization->format(LSTR_YOU_FIND_LU_FOOD, foodTape.delta()));
}

GAME_TEST(MM8EnvironmentEvents, RavenshoreCampfireGivesTwoToFourFoodAndGoesOut) {
    // Ravenshore's second kind of campfire gives the party 2 to 4 food, says so on the status line and goes out.
    createHero(game);
    arrive(game, "out02.odm", Vec3f(4670, 16224, 544));
    constexpr int campfireEvent = 286;
    const int campfire = decorationAt(Vec3f(4920, 16224, 534));
    ASSERT_EQ(decorationEvent(campfire), campfireEvent);

    auto foodTape = tapes.food();
    auto goneTape = tapes.custom([=] { return static_cast<bool>(pLevelDecorations[campfire].uFlags & LEVEL_DECORATION_INVISIBLE); });
    auto statusTape = tapes.statusBar();
    test.startTaping();
    game.tick();
    clickDecoration(game, campfire);
    EXPECT_THROW(clickDecoration(game, campfire), Exception);
    test.stopTaping();

    ASSERT_EQ(foodTape.size(), 2);
    EXPECT_GE(foodTape.delta(), 2);
    EXPECT_LE(foodTape.delta(), 4);
    EXPECT_EQ(goneTape, tape(false, true));
    EXPECT_CONTAINS(statusTape, localization->format(LSTR_YOU_FIND_LU_FOOD, foodTape.delta()));
}

GAME_TEST(MM8EnvironmentEvents, LuckWellAddsTwoUntilBaseLuckReachesSixteen) {
    // The Dagger Wound well that adds 2 base luck works while the drinker's base luck is below 16, then only refreshes.
    createHero(game);
    constexpr int luckWell = 102;
    constexpr int autonote = 246;
    pParty->pCharacters[0]._stats[ATTRIBUTE_LUCK] = 14;

    auto luckTape = charTapes.custom(0, [](const Character &character) { return character._stats[ATTRIBUTE_LUCK]; });
    auto autonoteTape = tapes.custom([=] { return pParty->hasAutonote(autonote); });
    auto statusTape = tapes.statusBar();
    auto messages = tapes.uiMessages();
    test.startTaping();
    game.tick();
    clickEventFace(game, luckWell);
    clickEventFace(game, luckWell);
    test.stopTaping();

    const std::vector<std::string> texts = statusTexts(EVT_SOURCE_MAP, luckWell);
    ASSERT_EQ(texts.size(), 2); // The gain, then the refusal.
    EXPECT_EQ(std::ranges::count(messages.flatten(), UIMSG_MouseLeftClickInScreen), 2);
    EXPECT_EQ(luckTape, tape(14, 16));
    EXPECT_EQ(autonoteTape, tape(false, true));
    EXPECT_CONTAINS(statusTape, texts[0]);
    EXPECT_EQ(statusTape.back(), texts[1]);
}

GAME_TEST(MM8EnvironmentEvents, IntellectWellGivesFifteenTemporaryIntellectOnce) {
    // The Dagger Wound well that gives temporary intellect adds 15 to the bonus, not the base stat, and only refreshes
    // while that bonus is 15 or more.
    createHero(game);
    constexpr int intellectWell = 101;
    constexpr int autonote = 245;

    auto bonusTape = charTapes.custom(0, [](const Character &character) { return character._statBonuses[ATTRIBUTE_INTELLIGENCE]; });
    auto baseTape = charTapes.custom(0, [](const Character &character) { return character._stats[ATTRIBUTE_INTELLIGENCE]; });
    auto autonoteTape = tapes.custom([=] { return pParty->hasAutonote(autonote); });
    auto statusTape = tapes.statusBar();
    test.startTaping();
    game.tick();
    clickEventFace(game, intellectWell);
    clickEventFace(game, intellectWell);
    test.stopTaping();

    const std::vector<std::string> texts = statusTexts(EVT_SOURCE_MAP, intellectWell);
    ASSERT_EQ(texts.size(), 2); // The gain, then the refusal.
    EXPECT_EQ(bonusTape, tape(0, 15));
    EXPECT_EQ(baseTape.size(), 1);
    EXPECT_EQ(autonoteTape, tape(false, true));
    EXPECT_CONTAINS(statusTape, texts[0]);
    EXPECT_EQ(statusTape.back(), texts[1]);
}

GAME_TEST(MM8EnvironmentEvents, OtherStatWellsRaiseOnlyTheirAuthoredStatAndThenRefresh) {
    // Each well changes its own base stat, bonus or resistance and refuses another gain at its threshold.
    createHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    struct Well {
        std::string_view map;
        int event;
        Attribute attribute;
        int before;
        int after;
        int autonote;
    };
    constexpr std::array<Well, 8> wells = {{
        {"out02.odm", 101, ATTRIBUTE_MIGHT, 0, 25, 249},
        {"out03.odm", 101, ATTRIBUTE_PERSONALITY, 0, 25, 251},
        {"out03.odm", 102, ATTRIBUTE_MIGHT, 14, 16, 252},
        {"out05.odm", 102, ATTRIBUTE_RESIST_FIRE, 8, 10, 257},
        {"out05.odm", 103, ATTRIBUTE_ACCURACY, 14, 16, 258},
        {"out06.odm", 101, ATTRIBUTE_INTELLIGENCE, 14, 16, 259},
        {"out07.odm", 102, ATTRIBUTE_PERSONALITY, 14, 16, 265},
        {"out13.odm", 101, ATTRIBUTE_SPEED, 14, 16, 271},
    }};
    Character &hero = pParty->pCharacters[0];
    for (const Well &well : wells) {
        SCOPED_TRACE(fmt::format("{}:{}", well.map, well.event));
        ASSERT_NO_FATAL_FAILURE(arriveAtSideInteraction(game, well.map));
        const auto texts = statusTexts(EVT_SOURCE_MAP, well.event);
        ASSERT_EQ(texts.size(), 2);
        const bool temporary = well.before == 0;
        const auto value = [well, temporary](const Character &character) -> int {
            if (well.attribute == ATTRIBUTE_RESIST_FIRE)
                return character.sResFireBase;
            return temporary ? character._statBonuses[well.attribute] : character._stats[well.attribute];
        };
        if (well.attribute == ATTRIBUTE_RESIST_FIRE) {
            hero.sResFireBase = well.before;
        } else {
            (temporary ? hero._statBonuses : hero._stats)[well.attribute] = well.before;
        }
        const auto otherStats = charTapes.custom(0, [well, temporary](const Character &character) {
            auto base = character._stats;
            auto bonus = character._statBonuses;
            if (well.attribute != ATTRIBUTE_RESIST_FIRE)
                (temporary ? bonus : base)[well.attribute] = 0;
            return std::tuple(base, bonus, well.attribute == ATTRIBUTE_RESIST_FIRE ? 0 : character.sResFireBase);
        });
        auto stat = charTapes.custom(0, value);
        auto note = tapes.custom([=] { return pParty->hasAutonote(well.autonote); });
        auto status = tapes.statusBar();
        test.startTaping();
        game.tick();
        clickEventFace(game, well.event);
        clickEventFace(game, well.event);
        test.stopTaping();
        EXPECT_EQ(stat, tape(well.before, well.after));
        EXPECT_EQ(otherStats.size(), 1);
        EXPECT_EQ(note, tape(false, true));
        EXPECT_CONTAINS(status, texts[0]);
        EXPECT_EQ(status.back(), texts[1]);
    }
}

GAME_TEST(MM8EnvironmentEvents, PlainWellsOnlyRefresh) {
    // Four wells, two outdoors and two in dungeons, only say that the water refreshes. A wounded drinker stays wounded
    // and in good health.
    createHero(game);
    struct Well {
        std::string_view map;
        Vec3f arrival;
        int event;
        Vec2f approach; // From where an indoor well is clicked.
    };
    const std::array<Well, 4> wells = {{
        {"out03.odm", Vec3f(15728, 11872, 128), 103, Vec2f()},
        {"out13.odm", Vec3f(-2824, -16152, 1120), 102, Vec2f()},
        {"d20.blv", Vec3f(-600, 704, 1), 451, Vec2f(1, 0)},
        {"d35.blv", Vec3f(-2160, 2860, 1), 451, Vec2f(0, 1)},
    }};
    Character &hero = pParty->pCharacters[0];
    const int wounded = hero.GetMaxHealth() - 10;
    hero.health = wounded; // Wound fixture, so a well that heals would show.

    auto hpTape = charTapes.hp(0);
    auto conditionTape = charTapes.condition(0);
    auto statusTape = tapes.statusBar();
    std::vector<std::string> texts;
    test.startTaping();
    for (const Well &well : wells) {
        SCOPED_TRACE(well.map);
        arrive(game, well.map, well.arrival);
        const std::vector<std::string> wellTexts = statusTexts(EVT_SOURCE_MAP, well.event);
        ASSERT_EQ(wellTexts.size(), 1);
        texts.push_back(wellTexts[0]);
        engine->_statusBar->clearEvent();
        if (uCurrentlyLoadedLevelType == LEVEL_INDOOR)
            clickIndoorEventFace(game, well.event, well.approach);
        else
            clickEventFace(game, well.event);
    }
    test.stopTaping();

    EXPECT_EQ(hpTape, tape(wounded));
    EXPECT_EQ(conditionTape, tape(CONDITION_GOOD));
    for (const std::string &text : texts)
        EXPECT_EQ(std::ranges::count(statusTape, text), std::ranges::count(texts, text)) << text;
}

GAME_TEST(MM8EnvironmentEvents, FountainHealsTwentyFiveUntilHealthIsFull) {
    // The Dagger Wound fountain heals the wounded drinker by 25 and only refreshes once health is full.
    createHero(game);
    constexpr int fountain = 104;
    constexpr int autonote = 248;
    Character &hero = pParty->pCharacters[0];
    const int fullHealth = hero.GetMaxHealth();
    hero.health = fullHealth - 25;

    auto hpTape = charTapes.hp(0);
    auto autonoteTape = tapes.custom([=] { return pParty->hasAutonote(autonote); });
    auto statusTape = tapes.statusBar();
    test.startTaping();
    game.tick();
    clickEventFace(game, fountain);
    clickEventFace(game, fountain);
    test.stopTaping();

    const std::vector<std::string> texts = statusTexts(EVT_SOURCE_MAP, fountain);
    ASSERT_EQ(texts.size(), 2); // The healing, then the refusal.
    EXPECT_EQ(hpTape, tape(fullHealth - 25, fullHealth));
    EXPECT_EQ(autonoteTape, tape(false, true));
    EXPECT_CONTAINS(statusTape, texts[0]);
    EXPECT_EQ(statusTape.back(), texts[1]);
}

GAME_TEST(MM8EnvironmentEvents, ManaFountainRestoresTwentyFiveUntilManaIsFull) {
    // The Alvar fountain gives the drinker up to 25 spell points, notes it in the autonotes and sets its quest bit, and
    // only refreshes once spell points are full.
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game, CLASS_MM8_NECROMANCER));
    arrive(game, "out03.odm", Vec3f(0, 15152, 448));
    constexpr int fountain = 104;
    constexpr int autonote = 253;
    constexpr QuestBit bit = static_cast<QuestBit>(181);
    Character &hero = pParty->pCharacters[0];
    const int fullMana = hero.GetMaxMana();
    ASSERT_GT(fullMana, 0);
    hero.mana = std::max(0, fullMana - 25);

    auto manaTape = charTapes.mp(0);
    auto bitTape = tapes.questBit(bit);
    auto autonoteTape = tapes.custom([=] { return pParty->hasAutonote(autonote); });
    auto statusTape = tapes.statusBar();
    test.startTaping();
    game.tick();
    clickEventFace(game, fountain);
    clickEventFace(game, fountain);
    test.stopTaping();

    const std::vector<std::string> texts = statusTexts(EVT_SOURCE_MAP, fountain);
    ASSERT_EQ(texts.size(), 2); // The mana, then the refusal.
    EXPECT_EQ(manaTape, tape(std::max(0, fullMana - 25), fullMana));
    EXPECT_EQ(bitTape, tape(false, true));
    EXPECT_EQ(autonoteTape, tape(false, true));
    EXPECT_CONTAINS(statusTape, texts[0]);
    EXPECT_EQ(statusTape.back(), texts[1]);
}

GAME_TEST(MM8EnvironmentEvents, GarroteGorgeManaFountainRestoresManaAndRecordsItsOwnVisit) {
    // Garrote Gorge's fountain restores spell points, records its own note and visit, and refuses at full mana.
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game, CLASS_MM8_NECROMANCER));
    ASSERT_NO_FATAL_FAILURE(arriveAtSideInteraction(game, "out06.odm"));
    constexpr int fountain = 104;
    constexpr QuestBit alvarVisit = static_cast<QuestBit>(181);
    constexpr QuestBit gorgeVisit = static_cast<QuestBit>(182);
    constexpr int gorgeNote = 261;
    Character &hero = pParty->pCharacters[0];
    const int fullMana = hero.GetMaxMana();
    ASSERT_GT(fullMana, 0);
    const int initialMana = std::max(0, fullMana - 25);
    hero.mana = initialMana;
    const auto texts = statusTexts(EVT_SOURCE_MAP, fountain);
    ASSERT_EQ(texts.size(), 2);
    auto mana = charTapes.mp(0);
    auto health = charTapes.hp(0);
    auto ownVisit = tapes.questBit(gorgeVisit);
    auto otherVisit = tapes.questBit(alvarVisit);
    auto note = tapes.custom([] { return pParty->hasAutonote(gorgeNote); });
    auto status = tapes.statusBar();
    test.startTaping();
    game.tick();
    clickEventFace(game, fountain);
    clickEventFace(game, fountain);
    test.stopTaping();
    EXPECT_EQ(mana, tape(initialMana, fullMana));
    EXPECT_EQ(health.size(), 1);
    EXPECT_EQ(ownVisit, tape(false, true));
    EXPECT_EQ(otherVisit, tape(false));
    EXPECT_EQ(note, tape(false, true));
    EXPECT_CONTAINS(status, texts[0]);
    EXPECT_EQ(status.back(), texts[1]);
}

GAME_TEST(MM8EnvironmentEvents, PoisonedWellPoisonsTheDrinkerOnEveryDrink) {
    // One Ravenshore well poisons whoever drinks from it. Nothing wears it out, a cured drinker is poisoned again on the
    // next drink.
    createHero(game);
    arrive(game, "out02.odm", Vec3f(8304, 2048, 160));
    constexpr int poisonedWell = 102;
    const std::vector<std::string> texts = statusTexts(EVT_SOURCE_MAP, poisonedWell);
    ASSERT_EQ(texts.size(), 1);

    auto conditionTape = charTapes.condition(0);
    auto statusTape = tapes.statusBar();
    test.startTaping();
    game.tick();
    clickEventFace(game, poisonedWell);
    pParty->pCharacters[0].conditions.reset(CONDITION_POISON_MEDIUM); // Cure fixture, the test is about the well.
    engine->_statusBar->clearEvent();
    clickEventFace(game, poisonedWell);
    test.stopTaping();

    EXPECT_EQ(conditionTape, tape(CONDITION_GOOD, CONDITION_POISON_MEDIUM, CONDITION_GOOD, CONDITION_POISON_MEDIUM));
    EXPECT_EQ(std::ranges::count(statusTape, texts[0]), 2);
}

GAME_TEST(MM8EnvironmentEvents, MurmurwoodsPoisonedWellNotesItselfOnlyOnTheFirstDrink) {
    // A Murmurwoods well poisons whoever drinks from it on every drink, and notes itself in the autonotes, with the
    // award voice and the reward sound, only on the first drink.
    createHero(game);
    arrive(game, "out07.odm", Vec3f(-1320, 3600, 600));
    constexpr int poisonedWell = 101;
    constexpr int autonote = 263;
    ASSERT_FALSE(pAutonoteTxt[autonote].pText.empty());
    ASSERT_FALSE(pParty->hasAutonote(autonote));
    const std::vector<std::string> texts = statusTexts(EVT_SOURCE_MAP, poisonedWell);
    ASSERT_EQ(texts.size(), 1);
    auto conditionTape = charTapes.condition(0);
    auto autonoteTape = tapes.custom([=] { return pParty->hasAutonote(autonote); });
    auto statusTape = tapes.statusBar();
    auto speeches = tapes.speeches();
    auto sounds = tapes.sounds();
    test.startTaping();
    game.tick();
    clickEventFace(game, poisonedWell);
    test.stopTaping();
    const size_t firstSpeeches = speeches.size();
    const size_t firstSounds = sounds.size();
    pParty->pCharacters[0].conditions.reset(CONDITION_POISON_MEDIUM); // Cure fixture, the test is about the well.
    engine->_statusBar->clearEvent();
    auto secondConditionTape = charTapes.condition(0);
    auto secondAutonoteTape = tapes.custom([=] { return pParty->hasAutonote(autonote); });
    auto secondStatusTape = tapes.statusBar();
    auto text = tapes.allGUIWindowsText();
    test.startTaping();
    game.tick();
    clickEventFace(game, poisonedWell);
    game.pressAndReleaseKey(PlatformKey::KEY_N);
    game.tick(2);
    test.stopTaping();

    EXPECT_EQ(conditionTape, tape(CONDITION_GOOD, CONDITION_POISON_MEDIUM, CONDITION_GOOD, CONDITION_POISON_MEDIUM));
    EXPECT_EQ(secondConditionTape, tape(CONDITION_GOOD, CONDITION_POISON_MEDIUM));
    EXPECT_EQ(autonoteTape, tape(false, true));
    EXPECT_EQ(secondAutonoteTape, tape(true));
    EXPECT_CONTAINS(statusTape, texts[0]);
    EXPECT_CONTAINS(secondStatusTape, texts[0]);
    const auto count = [](const auto &tape, size_t from, size_t to, auto value) {
        size_t result = 0;
        for (auto frame = std::next(tape.begin(), from); frame != std::next(tape.begin(), to); ++frame)
            result += std::ranges::count(*frame, value);
        return result;
    };
    EXPECT_EQ(count(speeches, 0, firstSpeeches, SPEECH_AWARD_GOT), 1);
    EXPECT_EQ(count(speeches, firstSpeeches, speeches.size(), SPEECH_AWARD_GOT), 0);
    EXPECT_EQ(count(sounds, 0, firstSounds, mm8::kEventRewardSound),
              count(sounds, firstSounds, sounds.size(), mm8::kEventRewardSound) + 1);
    EXPECT_EQ(autonoteBookDisplayType, pAutonoteTxt[autonote].eType);
    EXPECT_TRUE(text.back().contains(pAutonoteTxt[autonote].pText));
}

GAME_TEST(MM8EnvironmentEvents, DungeonFountainHealsButSaysNothingAtFullHealth) {
    // The fountain in d24 heals the wounded drinker by 25, notes it in the autonotes and sets its quest bit. Its script
    // jumps past its own refreshing line, so a drinker at full health sees nothing.
    createHero(game);
    arrive(game, "d24.blv", Vec3f(-2000, -1472, -2239));
    constexpr int fountain = 451;
    constexpr int autonote = 266;
    constexpr QuestBit bit = static_cast<QuestBit>(184);
    Character &hero = pParty->pCharacters[0];
    const int fullHealth = hero.GetMaxHealth();
    hero.health = fullHealth - 25;
    const std::vector<std::string> texts = statusTexts(EVT_SOURCE_MAP, fountain);
    ASSERT_EQ(texts.size(), 2); // The healing, then the refreshing line.

    auto hpTape = charTapes.hp(0);
    auto bitTape = tapes.questBit(bit);
    auto autonoteTape = tapes.custom([=] { return pParty->hasAutonote(autonote); });
    auto statusTape = tapes.statusBar();
    auto messages = tapes.uiMessages();
    test.startTaping();
    game.tick();
    clickIndoorEventFace(game, fountain, Vec2f(-1, 0));
    engine->_statusBar->clearEvent();
    clickIndoorEventFace(game, fountain, Vec2f(-1, 0));
    test.stopTaping();

    EXPECT_EQ(std::ranges::count(messages.flatten(), UIMSG_MouseLeftClickInScreen), 2);
    EXPECT_EQ(hpTape, tape(fullHealth - 25, fullHealth));
    EXPECT_EQ(bitTape, tape(false, true));
    EXPECT_EQ(autonoteTape, tape(false, true));
    EXPECT_EQ(std::ranges::count(statusTape, texts[0]), 1);
    EXPECT_MISSES(statusTape, texts[1]);
}

GAME_TEST(MM8EnvironmentEvents, FountainOnlyRefreshesAndSetsItsQuestBit) {
    // The fountain on out13 only says that the water refreshes and heals nobody. Its first drink sets its quest bit.
    createHero(game);
    arrive(game, "out13.odm", Vec3f(2560, -2768, 432));
    constexpr int fountain = 104;
    constexpr QuestBit bit = static_cast<QuestBit>(183);
    Character &hero = pParty->pCharacters[0];
    const int wounded = hero.GetMaxHealth() - 25;
    hero.health = wounded; // Wound fixture, so healing would show.
    const std::vector<std::string> texts = statusTexts(EVT_SOURCE_MAP, fountain);
    ASSERT_EQ(texts.size(), 1);

    auto hpTape = charTapes.hp(0);
    auto bitTape = tapes.questBit(bit);
    auto statusTape = tapes.statusBar();
    test.startTaping();
    game.tick();
    clickEventFace(game, fountain);
    engine->_statusBar->clearEvent();
    clickEventFace(game, fountain);
    test.stopTaping();

    EXPECT_EQ(hpTape, tape(wounded));
    EXPECT_EQ(bitTape, tape(false, true));
    EXPECT_EQ(std::ranges::count(statusTape, texts[0]), 2);
}

GAME_TEST(MM8EnvironmentEvents, BeaconContestRefusesBelowTwentyFiveAndPaysOnce) {
    // The beacon fire on Dagger Wound Island is a contest of 25 in one stat. A character one point short fails and
    // keeps everything, at 25 the character wins 3 skill points and a character bit, and a winner can't win again.
    createHero(game);
    const int beacon = decorationOfType(static_cast<DecorationId>(201));
    const int contest = decorationEvent(beacon);
    ASSERT_GE(contest, 543); // 543 to 549 test one of the seven stats against 25 each.
    ASSERT_LE(contest, 549);
    const int wonBit = 31 + (contest - 543); // The contests keep their wins in character bits 31 to 37.
    Character &hero = pParty->pCharacters[0];
    setActualStats(hero, 24);

    auto pointsTape = charTapes.custom(0, [](const Character &character) { return static_cast<int>(character.uSkillPoints); });
    auto wonTape = charTapes.custom(0, [=](const Character &character) { return character._characterEventBits.test(wonBit); });
    auto statusTape = tapes.statusBar();
    test.startTaping();
    game.tick();
    clickDecoration(game, beacon);
    setActualStats(hero, 25);
    clickDecoration(game, beacon);
    clickDecoration(game, beacon);
    test.stopTaping();

    const std::vector<std::string> texts = statusTexts(EVT_SOURCE_GLOBAL, contest);
    ASSERT_EQ(texts.size(), 3); // The failure, the win, then the refusal of a second win.
    EXPECT_EQ(pointsTape.size(), 2);
    EXPECT_EQ(pointsTape.delta(), 3);
    EXPECT_EQ(wonTape, tape(false, true));
    EXPECT_CONTAINS(statusTape, texts[0]);
    EXPECT_CONTAINS(statusTape, texts[1]);
    EXPECT_EQ(statusTape.back(), texts[2]);
}

GAME_TEST(MM8EnvironmentEvents, RavenshoreBeaconsAskForFiftyAndTwoHundred) {
    // The two Ravenshore beacon fires are contests of 50 and of 200 in one stat that pay 5 and 10 skill points. A
    // character short of a beacon's mark fails it and keeps everything, and a winner can't win the same beacon again.
    createHero(game);
    arrive(game, "out02.odm", Vec3f(8182, -7432, 128));
    const int lowBeacon = decorationOfType(static_cast<DecorationId>(202));
    const int highBeacon = decorationOfType(static_cast<DecorationId>(204));
    const int lowContest = decorationEvent(lowBeacon);
    const int highContest = decorationEvent(highBeacon);
    ASSERT_GE(lowContest, 550); // 550 to 556 test one of the seven stats against 50 each.
    ASSERT_LE(lowContest, 556);
    ASSERT_GE(highContest, 564); // 564 to 570 test one of the seven stats against 200 each.
    ASSERT_LE(highContest, 570);
    const int lowWonBit = 38 + (lowContest - 550); // The two contests keep their wins in character bits 38 to 44 and 52 to 58.
    const int highWonBit = 52 + (highContest - 564);
    Character &hero = pParty->pCharacters[0];
    setActualStats(hero, 49);

    auto pointsTape = charTapes.custom(0, [](const Character &character) { return static_cast<int>(character.uSkillPoints); });
    auto lowWonTape = charTapes.custom(0, [=](const Character &character) { return character._characterEventBits.test(lowWonBit); });
    auto highWonTape = charTapes.custom(0, [=](const Character &character) { return character._characterEventBits.test(highWonBit); });
    auto statusTape = tapes.statusBar();
    test.startTaping();
    game.tick();
    clickDecoration(game, lowBeacon);
    setActualStats(hero, 50);
    clickDecoration(game, lowBeacon);
    clickDecoration(game, highBeacon);
    setActualStats(hero, 200);
    clickDecoration(game, highBeacon);
    clickDecoration(game, highBeacon);
    clickDecoration(game, lowBeacon);
    test.stopTaping();

    const std::vector<std::string> lowTexts = statusTexts(EVT_SOURCE_GLOBAL, lowContest);
    const std::vector<std::string> highTexts = statusTexts(EVT_SOURCE_GLOBAL, highContest);
    ASSERT_EQ(lowTexts.size(), 3); // The failure, the win, then the refusal of a second win.
    ASSERT_EQ(highTexts.size(), 3);
    ASSERT_EQ(pointsTape.size(), 3);
    EXPECT_EQ(pointsTape[1] - pointsTape[0], 5);
    EXPECT_EQ(pointsTape[2] - pointsTape[1], 10);
    EXPECT_EQ(lowWonTape, tape(false, true));
    EXPECT_EQ(highWonTape, tape(false, true));
    EXPECT_CONTAINS(statusTape, lowTexts[0]);
    EXPECT_CONTAINS(statusTape, lowTexts[1]);
    EXPECT_CONTAINS(statusTape, highTexts[0]);
    EXPECT_CONTAINS(statusTape, highTexts[1]);
    EXPECT_CONTAINS(statusTape, highTexts[2]);
    EXPECT_EQ(statusTape.back(), lowTexts[2]);
}

GAME_TEST(MM8EnvironmentEvents, AlvarBeaconAsksForOneHundredAndPaysSeven) {
    // The Alvar beacon fire is a contest of 100 in one stat that pays 7 skill points and a character bit. A character
    // one point short fails it and keeps everything, and a winner can't win again.
    createHero(game);
    arrive(game, "out03.odm", Vec3f(262, 256, 448));
    const int beacon = decorationOfType(static_cast<DecorationId>(203));
    const int contest = decorationEvent(beacon);
    ASSERT_GE(contest, 557); // 557 to 563 test one of the seven stats against 100 each.
    ASSERT_LE(contest, 563);
    const int wonBit = 45 + (contest - 557); // The contests keep their wins in character bits 45 to 51.
    Character &hero = pParty->pCharacters[0];
    setActualStats(hero, 99);

    auto pointsTape = charTapes.custom(0, [](const Character &character) { return static_cast<int>(character.uSkillPoints); });
    auto wonTape = charTapes.custom(0, [=](const Character &character) { return character._characterEventBits.test(wonBit); });
    auto statusTape = tapes.statusBar();
    test.startTaping();
    game.tick();
    clickDecoration(game, beacon);
    setActualStats(hero, 100);
    clickDecoration(game, beacon);
    clickDecoration(game, beacon);
    test.stopTaping();

    const std::vector<std::string> texts = statusTexts(EVT_SOURCE_GLOBAL, contest);
    ASSERT_EQ(texts.size(), 3); // The failure, the win, then the refusal of a second win.
    EXPECT_EQ(pointsTape.size(), 2);
    EXPECT_EQ(pointsTape.delta(), 7);
    EXPECT_EQ(wonTape, tape(false, true));
    EXPECT_CONTAINS(statusTape, texts[0]);
    EXPECT_CONTAINS(statusTape, texts[1]);
    EXPECT_EQ(statusTape.back(), texts[2]);
}

GAME_TEST(MM8EnvironmentEvents, OtherBeaconPlacementsAndEveryStatVariantPayTheirOwnPrizeOnlyOnce) {
    // A beacon refuses one point short and pays its own tier's prize only when the requested stat reaches the mark.
    createHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    struct Beacon {
        std::string_view map;
        int decorationType;
        int firstEvent;
        int firstWonBit;
        int threshold;
        int payout;
    };
    constexpr std::array<Beacon, 6> beacons = {{
        {"out01.odm", 201, 543, 31, 25, 3},
        {"out04.odm", 203, 557, 45, 100, 7},
        {"out06.odm", 204, 564, 52, 200, 10},
        {"out07.odm", 202, 550, 38, 50, 5},
        {"out08.odm", 203, 557, 45, 100, 7},
        {"out13.odm", 204, 564, 52, 200, 10},
    }};
    constexpr std::array contestStats = {
        ATTRIBUTE_MIGHT, ATTRIBUTE_ENDURANCE, ATTRIBUTE_INTELLIGENCE, ATTRIBUTE_PERSONALITY,
        ATTRIBUTE_ACCURACY, ATTRIBUTE_SPEED, ATTRIBUTE_LUCK,
    };
    std::set<int> exercised;
    Character &hero = pParty->pCharacters[0];
    for (const Beacon &row : beacons) {
        SCOPED_TRACE(row.map);
        ASSERT_NO_FATAL_FAILURE(arriveAtSideInteraction(game, row.map));
        const int beacon = decorationOfType(static_cast<DecorationId>(row.decorationType));
        const int selectedEvent = decorationEvent(beacon);
        ASSERT_GE(selectedEvent, row.firstEvent);
        ASSERT_LT(selectedEvent, row.firstEvent + std::ssize(contestStats));
        auto &state = engine->_persistentVariables.decorVars[pLevelDecorations[beacon].eventVarId];
        const auto selectedState = state;
        MM_AT_SCOPE_EXIT(state = selectedState);
        for (int i = 0; i < std::ssize(contestStats); ++i) {
            const int event = row.firstEvent + i;
            if (!exercised.insert(event).second && event != selectedEvent)
                continue;
            SCOPED_TRACE(event);
            const int bit = row.firstWonBit + i;
            const auto texts = statusTexts(EVT_SOURCE_GLOBAL, event);
            ASSERT_EQ(texts.size(), 3);
            state = decorationEventState(event); // Fixture for the contest the beacon can roll.
            hero._characterEventBits.reset(bit);
            ASSERT_NO_FATAL_FAILURE(setActualStats(hero, row.threshold - 1));
            const int initialPoints = hero.uSkillPoints;
            auto points = charTapes.custom(0, [](const Character &character) { return character.uSkillPoints; });
            auto won = charTapes.custom(0, [bit](const Character &character) { return character._characterEventBits.test(bit); });
            auto status = tapes.statusBar();
            test.startTaping();
            game.tick();
            clickDecoration(game, beacon);
            ++hero._stats[contestStats[i]];
            ASSERT_EQ(hero.GetActualStat(contestStats[i]), row.threshold);
            clickDecoration(game, beacon);
            clickDecoration(game, beacon);
            test.stopTaping();
            EXPECT_EQ(points, tape(initialPoints, initialPoints + row.payout));
            EXPECT_EQ(won, tape(false, true));
            EXPECT_CONTAINS(status, texts[0]);
            EXPECT_CONTAINS(status, texts[1]);
            EXPECT_EQ(status.back(), texts[2]);
        }
    }
}

GAME_TEST(MM8EnvironmentEvents, BuoyGivesTwoSkillPointsOnceToALuckyCharacter) {
    // The Dagger Wound buoy out at sea gives 2 skill points to a character with 13 base luck and sets its quest bit,
    // after which it pays nobody. A character one point short gets nothing and leaves the bit clear.
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game, CLASS_MM8_NECROMANCER));
    constexpr int buoyEvent = 497;
    constexpr QuestBit bit = static_cast<QuestBit>(268);
    const auto found = std::ranges::find(pLevelDecorations, buoyEvent, &LevelDecoration::uEventID);
    ASSERT_NE(found, pLevelDecorations.end());
    const int buoy = found - pLevelDecorations.begin();
    Character &hero = pParty->pCharacters[0];
    hero.setSkillValue(SKILL_WATER, CombinedSkillValue(1, MASTERY_NOVICE));
    hero.setSpellKnown(SPELL_WATER_WATER_WALK);
    hero.mana = 100; // Water Walk carries the party only while its caster has mana left.
    hero._stats[ATTRIBUTE_LUCK] = 12;

    auto waterWalkTape = tapes.custom([] { return pParty->WaterWalkActive(); });
    auto pointsTape = charTapes.custom(0, [](const Character &character) { return static_cast<int>(character.uSkillPoints); });
    auto bitTape = tapes.questBit(bit);
    test.startTaping();
    game.tick();
    game.castSpell(0, SPELL_WATER_WATER_WALK);
    game.tick(); // The cast lands.
    waitForRecovery(game);
    clickDecoration(game, buoy);
    hero._stats[ATTRIBUTE_LUCK] = 13;
    clickDecoration(game, buoy);
    clickDecoration(game, buoy);
    test.stopTaping();

    EXPECT_EQ(waterWalkTape, tape(false, true));
    ASSERT_EQ(pointsTape.size(), 2);
    EXPECT_EQ(pointsTape.delta(), 2);
    EXPECT_EQ(bitTape, tape(false, true));
}

GAME_TEST(MM8EnvironmentEvents, FarBuoysGiveFiveSkillPointsOnceToAVeryLuckyCharacter) {
    // The buoys further out off Dagger Wound Island and off Ravenshore give 5 skill points to a character with 20 base
    // luck and set their own quest bits, after which they pay nobody. A character one point short gets nothing.
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game, CLASS_MM8_NECROMANCER));
    struct Buoy {
        std::string_view map;
        Vec3f position;
        int event;
        QuestBit bit;
    };
    const std::array<Buoy, 2> buoys = {{
        {"out01.odm", Vec3f(10608, -3144, 0), 498, static_cast<QuestBit>(269)},
        {"out02.odm", Vec3f(-4992, -15264, 0), 499, static_cast<QuestBit>(274)},
    }};
    Character &hero = pParty->pCharacters[0];
    hero.setSkillValue(SKILL_WATER, CombinedSkillValue(1, MASTERY_NOVICE));
    hero.setSpellKnown(SPELL_WATER_WATER_WALK);
    hero.mana = 100; // Water Walk carries the party only while its caster has mana left.

    auto waterWalkTape = tapes.custom([] { return pParty->WaterWalkActive(); });
    auto pointsTape = charTapes.custom(0, [](const Character &character) { return static_cast<int>(character.uSkillPoints); });
    auto daggerWoundBitTape = tapes.questBit(buoys[0].bit);
    auto ravenshoreBitTape = tapes.questBit(buoys[1].bit);
    test.startTaping();
    game.tick();
    game.castSpell(0, SPELL_WATER_WATER_WALK);
    game.tick(); // The cast lands.
    waitForRecovery(game);
    for (const Buoy &buoy : buoys) {
        SCOPED_TRACE(buoy.event);
        if (engine->_currentLoadedMapId != pMapTable->GetMapInfo(buoy.map))
            arrive(game, buoy.map, buoy.position - Vec3f(250, 0, 0));
        const int decoration = decorationAt(buoy.position);
        ASSERT_EQ(pLevelDecorations[decoration].uEventID, buoy.event);
        hero._stats[ATTRIBUTE_LUCK] = 19;
        clickDecoration(game, decoration);
        hero._stats[ATTRIBUTE_LUCK] = 20;
        clickDecoration(game, decoration);
        clickDecoration(game, decoration);
    }
    test.stopTaping();

    EXPECT_EQ(waterWalkTape, tape(false, true));
    ASSERT_EQ(pointsTape.size(), 3);
    EXPECT_EQ(pointsTape[1] - pointsTape[0], 5);
    EXPECT_EQ(pointsTape[2] - pointsTape[1], 5);
    EXPECT_EQ(daggerWoundBitTape, tape(false, true));
    EXPECT_EQ(ravenshoreBitTape, tape(false, true));
}

GAME_TEST(MM8EnvironmentEvents, DISABLED_CaptureFireResistancePedestal) {
    // The party's Fire Resistance buff after a click on the Dagger Wound Island pedestal, with the pedestal still hovered.
    ASSERT_FALSE(window->isVisible());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *path = std::getenv("MM8_SYSTEMS_CAPTURE_PATH");
    ASSERT_TRUE(isOffscreenCapturePath(path));
    createHero(game);
    const int pedestal = decorationOfType(static_cast<DecorationId>(210));
    clickDecoration(game, pedestal);
    game.tick();
    ASSERT_TRUE(pParty->pPartyBuffs[PARTY_BUFF_RESIST_FIRE].Active());
    writeOffscreenCapture(path, drawOffscreenGameFrame(game, true));
}

GAME_TEST(MM8EnvironmentEvents, PedestalCastsFireResistanceOnEveryClick) {
    // The magic pedestal on Dagger Wound Island casts Fire Resistance on the party at Grandmaster level five, and it isn't used
    // up, a second click casts it again.
    createHero(game);
    constexpr int fireResistancePedestal = 536;
    const int pedestal = decorationOfType(static_cast<DecorationId>(210));
    ASSERT_EQ(decorationEvent(pedestal), fireResistancePedestal);

    auto activeTape = tapes.custom([] { return pParty->pPartyBuffs[PARTY_BUFF_RESIST_FIRE].Active(); });
    auto expiryTape = tapes.custom([] { return pParty->pPartyBuffs[PARTY_BUFF_RESIST_FIRE].expireTime.ticks(); });
    auto resistanceTape = charTapes.resistance(0, ATTRIBUTE_RESIST_FIRE);
    auto pedestalTape = tapes.custom([=] { return decorationEvent(pedestal); });
    test.startTaping();
    game.tick();
    const Time beforeFirst = pParty->GetPlayingTime();
    clickDecoration(game, pedestal);
    const Time afterFirst = pParty->GetPlayingTime();
    const Time firstExpiry = pParty->pPartyBuffs[PARTY_BUFF_RESIST_FIRE].expireTime;
    const Time beforeSecond = pParty->GetPlayingTime();
    clickDecoration(game, pedestal);
    const Time afterSecond = pParty->GetPlayingTime();
    test.stopTaping();

    const SpellBuff &buff = pParty->pPartyBuffs[PARTY_BUFF_RESIST_FIRE];
    EXPECT_EQ(activeTape, tape(false, true));
    EXPECT_EQ(expiryTape.size(), 3); // None, the first cast, the later second cast.
    EXPECT_EQ(buff.skillMastery, MASTERY_GRANDMASTER);
    EXPECT_EQ(buff.power, 20);
    EXPECT_EQ(resistanceTape.delta(), 20);
    EXPECT_GE(firstExpiry, beforeFirst + Duration::fromHours(5));
    EXPECT_LE(firstExpiry, afterFirst + Duration::fromHours(5));
    EXPECT_GE(buff.expireTime, beforeSecond + Duration::fromHours(5));
    EXPECT_LE(buff.expireTime, afterSecond + Duration::fromHours(5));
    EXPECT_GT(buff.expireTime, firstExpiry);
    EXPECT_EQ(resistanceTape.delta(), buff.power);
    EXPECT_EQ(pedestalTape, tape(fireResistancePedestal));
}

GAME_TEST(MM8EnvironmentEvents, OtherPedestalsCastTheirSpellsAtGrandmasterLevelFive) {
    // The other magic pedestals cast Stone Skin, Day of the Gods, Immolation and Protection from Air, Earth, Fire, Water
    // and Mind on the party at Grandmaster level five. Each spell shows on the hero's armor class, stats or resistance.
    createHero(game);
    struct Pedestal {
        std::string_view map;
        Vec3f position;
        int row;
        int event;
        PartyBuff buff;
        int power;
        Duration duration;
    };
    const std::array<Pedestal, 8> pedestals = {{
        {"out13.odm", Vec3f(-16640, 232, 768), 215, 541, PARTY_BUFF_STONE_SKIN, 10, Duration::fromHours(6)},
        {"out13.odm", Vec3f(504, -2368, 384), 216, 542, PARTY_BUFF_RESIST_AIR, 20, Duration::fromHours(5)},
        {"out02.odm", Vec3f(9448, 14440, 1332), 206, 532, PARTY_BUFF_RESIST_EARTH, 20, Duration::fromHours(5)},
        {"out03.odm", Vec3f(4360, 19864, 371), 207, 533, PARTY_BUFF_DAY_OF_GODS, 35, Duration::fromHours(25)},
        {"out04.odm", Vec3f(-10976, -16624, 0), 210, 536, PARTY_BUFF_RESIST_FIRE, 20, Duration::fromHours(5)},
        {"out06.odm", Vec3f(20216, 13544, 960), 209, 535, PARTY_BUFF_RESIST_WATER, 20, Duration::fromHours(5)},
        {"out07.odm", Vec3f(15632, -9312, 873), 212, 538, PARTY_BUFF_IMMOLATION, 5, Duration::fromMinutes(50)},
        {"out08.odm", Vec3f(760, 20200, 2880), 213, 539, PARTY_BUFF_RESIST_MIND, 20, Duration::fromHours(5)},
    }};
    Character &hero = pParty->pCharacters[0];
    hero._stats[ATTRIBUTE_SPEED] += 13 - hero.GetActualSpeed(); // Speed fixture. Low speed takes armor class away, and armor class stops at zero.

    auto powerTape = tapes.custom([&] {
        AccessibleVector<int> result;
        for (const Pedestal &pedestal : pedestals)
            result.push_back(pParty->pPartyBuffs[pedestal.buff].power);
        return result;
    });
    auto acTape = charTapes.ac(0);
    auto mightTape = charTapes.stat(0, ATTRIBUTE_MIGHT);
    const std::array resistanceTapes = {charTapes.resistance(0, ATTRIBUTE_RESIST_AIR), charTapes.resistance(0, ATTRIBUTE_RESIST_EARTH),
                                        charTapes.resistance(0, ATTRIBUTE_RESIST_FIRE), charTapes.resistance(0, ATTRIBUTE_RESIST_WATER),
                                        charTapes.resistance(0, ATTRIBUTE_RESIST_MIND)};
    std::vector<std::pair<Time, Time>> clickTimes;
    test.startTaping();
    for (const Pedestal &pedestal : pedestals) {
        SCOPED_TRACE(pedestal.event);
        if (engine->_currentLoadedMapId != pMapTable->GetMapInfo(pedestal.map))
            arrive(game, pedestal.map, pedestal.position - Vec3f(250, 0, 0));
        const int decoration = decorationAt(pedestal.position);
        ASSERT_EQ(std::to_underlying(pLevelDecorations[decoration].uDecorationDescID), pedestal.row);
        ASSERT_EQ(decorationEvent(decoration), pedestal.event);
        const Time before = pParty->GetPlayingTime();
        clickDecoration(game, decoration);
        clickTimes.emplace_back(before, pParty->GetPlayingTime());
    }
    test.stopTaping();

    std::vector<int> row(pedestals.size(), 0);
    AccessibleVector<AccessibleVector<int>> powers = {AccessibleVector<int>(row.begin(), row.end())};
    for (size_t i = 0; i < pedestals.size(); i++) {
        row[i] = pedestals[i].power;
        powers.push_back(AccessibleVector<int>(row.begin(), row.end()));
    }
    EXPECT_EQ(powerTape, powers);
    for (size_t i = 0; i < pedestals.size(); i++) {
        SCOPED_TRACE(pedestals[i].event);
        const SpellBuff &buff = pParty->pPartyBuffs[pedestals[i].buff];
        EXPECT_EQ(buff.skillMastery, MASTERY_GRANDMASTER);
        EXPECT_GE(buff.expireTime, clickTimes[i].first + pedestals[i].duration);
        EXPECT_LE(buff.expireTime, clickTimes[i].second + pedestals[i].duration);
    }
    ASSERT_GE(acTape.size(), 2);
    EXPECT_EQ(acTape[1] - acTape[0], 10); // Stone Skin comes first. Day of the Gods raises speed later, and speed adds armor class.
    EXPECT_EQ(mightTape.size(), 2);
    EXPECT_EQ(mightTape.delta(), 35);
    for (const TestTape<int> &resistanceTape : resistanceTapes) {
        EXPECT_EQ(resistanceTape.size(), 2);
        EXPECT_EQ(resistanceTape.delta(), 20);
    }
}

GAME_TEST(MM8EnvironmentEvents, MurmurwoodsPedestalImmolationBurnsInsideTheTempleOfTheSun) {
    // An Immolation aura with no party caster could crash when it hit a monster inside the temple.
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    engine->config->debug.NoDamage.setValue(true);
    const Vec3f pedestal(15632, -9312, 873);
    arrive(game, "out07.odm", pedestal - Vec3f(250, 0, 0));
    const MapId temple = pMapTable->GetMapInfo("d22.blv");
    const auto buff = [] { return pParty->pPartyBuffs[PARTY_BUFF_IMMOLATION]; };
    auto source = tapes.custom([=] { return std::pair(buff().Active(), buff().caster); });
    auto maps = tapes.map();
    test.startTaping();
    game.tick();
    const int decoration = decorationAt(pedestal);
    ASSERT_EQ(decorationEvent(decoration), 538);
    clickDecoration(game, decoration);
    ASSERT_EQ(source, tape(std::pair(false, -1), std::pair(true, -1)));
    ASSERT_NO_FATAL_FAILURE(walkThroughTempleDoor(game, temple));
    test.stopTaping();
    ASSERT_EQ(maps, tape(pMapTable->GetMapInfo("out07.odm"), temple));
    ASSERT_EQ(source.back(), std::pair(true, -1));

    const auto guard = std::ranges::find_if(pActors, [](const Actor &actor) { return actor.group == 39 || actor.group == 40; });
    ASSERT_NE(guard, pActors.end());
    const MonsterId guardKind = guard->monsterInfo.id;
    for (Actor &actor : pActors)
        actor.aiState = Removed;
    const std::array<Vec3f, 4> offsets = {Vec3f(150, 0, 0), Vec3f(-150, 0, 0), Vec3f(0, 150, 0), Vec3f(0, -150, 0)};
    const auto placement = std::ranges::find_if(offsets, [](Vec3f offset) { return hasIndoorFloor(pParty->pos + offset); });
    ASSERT_NE(placement, offsets.end());
    Actor *target = game.spawnMonster(pParty->pos + *placement, guardKind, SPAWN_DUMMY | SPAWN_FRIENDLY);
    target->hp = target->monsterInfo.hp = 1000;
    const auto health = actorTapes.hp(target->id);
    const auto mana = charTapes.mp(0);
    const auto screen = tapes.screen();
    const auto time = tapes.time();
    test.startTaping();
    game.tick();
    const Time deadline = time.front() + Duration::fromMinutes(5);
    for (int frame = 0; frame < 120 && health.back() == 1000 && time.back() <= deadline && screen.back() == SCREEN_GAME; ++frame)
        game.tick();
    ASSERT_LT(health.back(), 1000);
    ASSERT_EQ(screen, tape(SCREEN_GAME));
    game.pressAndReleaseKey(engine->config->keybindings.QuickReference.value());
    game.tick();
    test.stopTaping();
    EXPECT_EQ(maps, tape(pMapTable->GetMapInfo("out07.odm"), temple));
    EXPECT_EQ(mana.delta(), 0);
    EXPECT_EQ(screen, tape(SCREEN_GAME, SCREEN_QUICK_REFERENCE));
    EXPECT_EQ(source, tape(std::pair(false, -1), std::pair(true, -1)));
}

GAME_TEST(MM8EnvironmentEvents, ObeliskGivesItsClueOnce) {
    // The Dagger Wound obelisk shows its clue, notes it in the autonotes and sets its quest bit on the first click.
    // Later clicks do nothing.
    createHero(game);
    constexpr int obelisk = 150;
    constexpr int autonote = 25;
    constexpr QuestBit bit = static_cast<QuestBit>(186);

    auto bitTape = tapes.questBit(bit);
    auto autonoteTape = tapes.custom([=] { return pParty->hasAutonote(autonote); });
    auto statusTape = tapes.statusBar();
    test.startTaping();
    game.tick();
    clickEventFace(game, obelisk);
    engine->_statusBar->clearEvent();
    game.tick();
    clickEventFace(game, obelisk);
    test.stopTaping();

    const std::string clue = statusTexts(EVT_SOURCE_MAP, obelisk).at(0);
    EXPECT_EQ(bitTape, tape(false, true));
    EXPECT_EQ(autonoteTape, tape(false, true));
    EXPECT_EQ(std::ranges::count(statusTape, clue), 1);
}

GAME_TEST(MM8EnvironmentEvents, OtherObelisksRecordDistinctCluesOnlyOnce) {
    // Each region's obelisk records its own clue on the first click and stays silent on the second.
    createHero(game);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    struct Obelisk {
        std::string_view map;
        int questBit;
        int autonote;
    };
    constexpr std::array<Obelisk, 8> obelisks = {{
        {"out02.odm", 187, 23},
        {"out03.odm", 188, 21},
        {"out04.odm", 189, 19},
        {"out05.odm", 190, 17},
        {"out06.odm", 191, 24},
        {"out07.odm", 192, 22},
        {"out08.odm", 193, 20},
        {"out13.odm", 194, 18},
    }};
    constexpr int event = 150;
    for (const Obelisk &row : obelisks) {
        SCOPED_TRACE(row.map);
        ASSERT_NO_FATAL_FAILURE(arriveAtSideInteraction(game, row.map));
        const auto texts = statusTexts(EVT_SOURCE_MAP, event);
        ASSERT_EQ(texts.size(), 1);
        auto bit = tapes.questBit(static_cast<QuestBit>(row.questBit));
        auto note = tapes.custom([row] { return pParty->hasAutonote(row.autonote); });
        auto status = tapes.statusBar();
        test.startTaping();
        game.tick();
        clickEventFace(game, event);
        engine->_statusBar->clearEvent();
        game.tick();
        clickEventFace(game, event);
        test.stopTaping();
        EXPECT_EQ(bit, tape(false, true));
        EXPECT_EQ(note, tape(false, true));
        EXPECT_EQ(std::ranges::count(status, texts[0]), 1);
        EXPECT_NE(status.back(), texts[0]);
    }
}

GAME_TEST(MM8EnvironmentEvents, UnicornKingWaitsForTheLastObelisk) {
    // The Unicorn King came to Murmurwoods on midsummer day before the party had visited every obelisk.
    createHero(game);
    AnyConfigEntry *option = engine->config->gameplay.entry("fix_mm8_obelisks");
    const std::string initial = option ? option->string() : "";
    const bool noDamage = engine->config->debug.NoDamage.value();
    MM_AT_SCOPE_EXIT(engine->config->debug.NoDamage.setValue(noDamage));
    MM_AT_SCOPE_EXIT(if (option) option->setString(initial));
    engine->config->debug.NoDamage.setValue(true); // The King attacks the party.
    constexpr int obelisk = 150;
    constexpr QuestBit woodsObelisk = static_cast<QuestBit>(192);
    for (int bit = 186; bit <= 194; ++bit)
        if (static_cast<QuestBit>(bit) != woodsObelisk)
            pParty->_questBits.set(static_cast<QuestBit>(bit)); // Progression fixture, the eight other obelisks were visited.
    pParty->playing_time = Time::fromDays(5 * 28 + 23) + Duration::fromHours(10); // Calendar fixture only, 10:00 on midsummer day.
    game.teleportTo(pMapTable->GetMapInfo("out07.odm"), Vec3f(-20346, 480, 187), 0); // Where the d43.blv exit arrives.
    game.goToGame();
    ASSERT_GE(unicornKing(), 0);
    isolateUnicornKing();
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        if (option)
            option->setString(fixed ? "true" : "false");
        pParty->_questBits.reset(woodsObelisk);
        auto kingTape = tapes.custom([] { return unicornKingIsThere(); });
        auto bitTape = tapes.questBit(woodsObelisk);
        test.startTaping();
        game.tick(); // The draw list hides or shows the King.
        ASSERT_TRUE(pParty->hasActiveCharacter());
        clickEventFace(game, obelisk);
        test.stopTaping();
        EXPECT_EQ(bitTape, tape(false, true));
        EXPECT_EQ(kingTape, fixed ? tape(false, true) : tape(true));
    }
}

GAME_TEST(MM8EnvironmentEvents, LootedUnicornKingStaysGone) {
    // The Unicorn King came back on midsummer day a year after the party looted his corpse, once Murmurwoods refilled.
    createHero(game);
    AnyConfigEntry *option = engine->config->gameplay.entry("fix_mm8_obelisks");
    const std::string initial = option ? option->string() : "";
    const bool noDamage = engine->config->debug.NoDamage.value();
    const bool noActors = engine->config->debug.NoActors.value();
    MM_AT_SCOPE_EXIT(engine->config->debug.NoDamage.setValue(noDamage));
    MM_AT_SCOPE_EXIT(engine->config->debug.NoActors.setValue(noActors));
    MM_AT_SCOPE_EXIT(if (option) option->setString(initial));
    engine->config->debug.NoDamage.setValue(true); // The King attacks the party.
    const MapId woods = pMapTable->GetMapInfo("out07.odm");
    const MapId temple = pMapTable->GetMapInfo("d22.blv");
    constexpr int templeDoor = 501; // Murmurwoods' Temple of the Sun door, and the temple's way out.
    constexpr QuestBit kingLooted = static_cast<QuestBit>(195);
    for (int bit = 186; bit <= 194; ++bit)
        pParty->_questBits.set(static_cast<QuestBit>(bit)); // Progression fixture, every obelisk was visited.
    pParty->playing_time = Time::fromDays(5 * 28 + 23) + Duration::fromHours(10); // Calendar fixture only, 10:00 on midsummer day.
    game.teleportTo(woods, Vec3f(-20346, 480, 187), 0); // Where the d43.blv exit arrives.
    game.goToGame();
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        if (option)
            option->setString(fixed ? "true" : "false");
        pParty->_questBits.reset(kingLooted);
        const int king = unicornKing();
        ASSERT_GE(king, 0);
        isolateUnicornKing();
        auto mapTape = tapes.map();
        auto kingTape = tapes.custom([] { return unicornKingIsThere(); });
        auto lootedTape = tapes.questBit(kingLooted);
        test.startTaping();
        game.tick(); // The draw list shows the King.
        ASSERT_TRUE(unicornKingIsThere());
        pActors[king].hp = 0;
        Actor::Die(king); // Kill fixture, the test is about his corpse.
        for (int frame = 0; frame < 100 && pActors[king].aiState != Dead; ++frame)
            game.tick(); // He falls.
        ASSERT_EQ(pActors[king].aiState, Dead);
        game.teleportTo(woods, pActors[king].pos - Vec3f(300, 0, 0), 0);
        game.pointMouseAtActor(king);
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick();
        game.goToGame();
        engine->config->debug.NoActors.setValue(true); // The temple's monsters stay out of the way.
        travel(game, templeDoor);
        ASSERT_EQ(engine->_currentLoadedMapId, temple);
        engine->config->debug.NoActors.setValue(false);
        pParty->playing_time += Duration::fromDays(336); // Calendar fixture only, midsummer day a year later and Murmurwoods refills.
        travel(game, templeDoor);
        ASSERT_EQ(engine->_currentLoadedMapId, woods);
        game.tick(); // The draw list hides or shows the respawned King.
        test.stopTaping();
        EXPECT_EQ(mapTape, tape(woods, temple, woods));
        EXPECT_EQ(lootedTape, fixed ? tape(false, true) : tape(false));
        EXPECT_EQ(kingTape, fixed ? tape(true, false) : tape(true, false, true));
    }
}

GAME_TEST(MM8EnvironmentEvents, SecondGatePlatformNeedsThePowerStone) {
    // The platform of the second Dagger Wound gate shows its map message to a party that walks onto it without the Power
    // Stone and leaves the party where it is. With the stone it takes the stone, sets the gate's quest bit and carries
    // the party over to the next island.
    createHero(game);
    constexpr int gatePlatform = 466;
    constexpr ItemId powerStone = static_cast<ItemId>(618);
    constexpr QuestBit gateOpen = static_cast<QuestBit>(2);
    const Vec3f approach(-18952, 8608, 96); // Where the way back from the next island arrives, south of the ramp.
    const Vec2f arrival(-13912, 14096);
    const std::vector<std::string> texts = statusTexts(EVT_SOURCE_MAP, gatePlatform);
    ASSERT_EQ(texts.size(), 1);
    const auto carried = [&] { return (pParty->pos.xy() - arrival).length() < 180; };

    auto stoneTape = tapes.totalItemCount(powerStone);
    auto bitTape = tapes.questBit(gateOpen);
    auto statusTape = tapes.statusBar();
    auto carriedTape = tapes.custom(carried);
    auto mapTape = tapes.map();
    test.startTaping();
    for (bool stone : {false, true}) {
        SCOPED_TRACE(stone);
        if (stone)
            ASSERT_TRUE(pParty->pCharacters[0].inventory.tryAdd(Item(powerStone))); // Item fixture, the test is about the platform.
        engine->_statusBar->clearEvent();
        game.teleportTo(engine->_currentLoadedMapId, approach, 90);
        game.pressKey(PlatformKey::KEY_UP);
        for (int frame = 0; frame < 30 && engine->_statusBar->get() != texts[0] && !carried(); ++frame)
            game.tick(); // The party walks north up the ramp.
        game.releaseKey(PlatformKey::KEY_UP);
        game.tick();
    }
    test.stopTaping();

    EXPECT_EQ(stoneTape, tape(0, 1, 0));
    EXPECT_EQ(bitTape, tape(false, true));
    EXPECT_EQ(carriedTape, tape(false, true));
    EXPECT_EQ(mapTape.size(), 1);
    EXPECT_EQ(std::ranges::count(statusTape, texts[0]), 1);
}

GAME_TEST(MM8EnvironmentEvents, StashesAskForPerceptionFiveAndSeven) {
    // The secret stashes that ask for Perception 5 drop one of four rings, and the ones that ask for 7 drop one of six
    // stat boosts. A hero one rank short finds nothing, and a found stash stays empty.
    createHero(game);
    struct Stash {
        std::string_view map;
        int event;
        int rank;
        QuestBit bit;
        ItemId firstItem;
        ItemId lastItem;
    };
    constexpr ItemId goldRing = static_cast<ItemId>(138);
    constexpr ItemId amethystRing = static_cast<ItemId>(141);
    constexpr ItemId mightBoost = static_cast<ItemId>(240);
    constexpr ItemId accuracyBoost = static_cast<ItemId>(245);
    const std::array<Stash, 7> stashes = {{
        {"out01.odm", 495, 5, static_cast<QuestBit>(271), goldRing, amethystRing},
        {"out02.odm", 497, 7, static_cast<QuestBit>(273), mightBoost, accuracyBoost},
        {"out03.odm", 495, 5, static_cast<QuestBit>(276), goldRing, amethystRing},
        {"out03.odm", 496, 7, static_cast<QuestBit>(275), mightBoost, accuracyBoost},
        {"out04.odm", 495, 5, static_cast<QuestBit>(277), goldRing, amethystRing},
        {"out06.odm", 495, 5, static_cast<QuestBit>(279), goldRing, amethystRing},
        {"out06.odm", 496, 7, static_cast<QuestBit>(280), mightBoost, accuracyBoost},
    }};
    Character &hero = pParty->pCharacters[0];

    for (const Stash &stash : stashes) {
        SCOPED_TRACE(fmt::format("{} {}", stash.map, stash.event));
        if (engine->_currentLoadedMapId != pMapTable->GetMapInfo(stash.map))
            arrive(game, stash.map, Vec3f(0, 0, 1000));
        const auto found = std::ranges::find(pLevelDecorations, stash.event, &LevelDecoration::uEventID);
        ASSERT_NE(found, pLevelDecorations.end());
        const int decoration = found - pLevelDecorations.begin();

        auto rewardTape = tapes.custom([=] {
            return std::ranges::count_if(pSpriteObjects, [=](const SpriteObject &object) {
                return object.uObjectDescID != 0 && object.containing_item.itemId >= stash.firstItem &&
                    object.containing_item.itemId <= stash.lastItem;
            });
        });
        auto bitTape = tapes.questBit(stash.bit);
        test.startTaping();
        game.tick();
        hero.setSkillValue(SKILL_PERCEPTION, CombinedSkillValue(stash.rank - 1, MASTERY_NOVICE));
        clickDecoration(game, decoration);
        hero.setSkillValue(SKILL_PERCEPTION, CombinedSkillValue(stash.rank, MASTERY_NOVICE));
        clickDecoration(game, decoration);
        clickDecoration(game, decoration);
        test.stopTaping();

        EXPECT_EQ(rewardTape.size(), 2);
        EXPECT_EQ(rewardTape.delta(), 1);
        EXPECT_EQ(bitTape, tape(false, true));
    }
}

GAME_TEST(MM8EnvironmentEvents, TemplePlateShootsFourFireBoltsAtTheParty) {
    // A floor plate in the Abandoned Temple shoots four fire bolts at the party that walks onto it, and they burn.
    createClassProfileHero(game);
    arrive(game, "d05.blv", Vec3f(10940, 2432, -634)); // West of the plate, facing it.
    constexpr int sturdy = 1000;
    pParty->pCharacters[0].health = sturdy; // Health fixture, the hero lives through the bolts.

    auto boltTape = tapes.custom([] { return castSprites(SPELL_FIRE_FIRE_BOLT); });
    auto hpTape = charTapes.hp(0);
    test.startTaping();
    game.tick();
    game.pressKey(PlatformKey::KEY_UP);
    for (int frame = 0; frame < 20 && castSprites(SPELL_FIRE_FIRE_BOLT) == 0; ++frame)
        game.tick(); // The party walks east onto the plate.
    game.releaseKey(PlatformKey::KEY_UP);
    for (int frame = 0; frame < 30 && pParty->pCharacters[0].health == sturdy; ++frame)
        game.tick(); // The bolts fly at the party.
    test.stopTaping();

    EXPECT_EQ(boltTape.front(), 0);
    EXPECT_EQ(boltTape.max(), 4);
    EXPECT_EQ(hpTape.front(), sturdy);
    EXPECT_LT(hpTape.back(), sturdy);
}

GAME_TEST(MM8EnvironmentEvents, LeversShootSevenSparksAndMoveTheirDoors) {
    // Two levers in d06 each slide their own door and shoot sparks at the Master level of the spell, seven of them.
    createClassProfileHero(game);
    arrive(game, "d06.blv", Vec3f(448, -580, 401));
    pParty->pCharacters[0].health = 1000; // Health fixture, the hero lives through sparks that reach the party.
    struct Lever {
        int event;
        int door;
    };
    const std::array<Lever, 2> levers = {{{452, 27}, {454, 29}}};

    auto sparkTape = tapes.custom([] { return castSprites(SPELL_AIR_SPARKS); });
    auto firstDoorTape = tapes.doorState(levers[0].door);
    auto secondDoorTape = tapes.doorState(levers[1].door);
    test.startTaping();
    game.tick();
    for (const Lever &lever : levers) {
        SCOPED_TRACE(lever.event);
        clickIndoorEventFace(game, lever.event, Vec2f(0, 1)); // The levers stick out of the room's south wall.
        for (int frame = 0; frame < 300 && (doorState(lever.door) != DOOR_CLOSED || castSprites(SPELL_AIR_SPARKS) > 0); ++frame)
            game.tick(); // The door slides shut, and the sparks fly until they are gone.
    }
    test.stopTaping();

    EXPECT_EQ(sparkTape.front(), 0);
    EXPECT_EQ(sparkTape.max(), 7);
    EXPECT_EQ(sparkTape.count(7), 2);
    EXPECT_EQ(firstDoorTape, tape(DOOR_OPEN, DOOR_CLOSING, DOOR_CLOSED));
    EXPECT_EQ(secondDoorTape, tape(DOOR_OPEN, DOOR_CLOSING, DOOR_CLOSED));
}

GAME_TEST(MM8EnvironmentEvents, ButtonDropsFourFireballsAndOpensItsDoor) {
    // A button in d18 sinks in, drops four fireballs from the ceiling around it and opens a door. A party that presses
    // it from under one of the four fireballs is hit.
    createClassProfileHero(game);
    arrive(game, "d18.blv", Vec3f(1342, -1461, 761));
    const Vec3f underFireball(1428, -1624, 761); // The last fireball falls here from the ceiling, within reach of the button.
    constexpr int buttonEvent = 76;
    constexpr int button = 77; // The button sinks in as a door of its own.
    constexpr int door = 76;
    constexpr int sturdy = 1000;
    pParty->pCharacters[0].health = sturdy; // Health fixture, the hero lives through the fireballs.

    auto fireballTape = tapes.custom([] { return castSprites(SPELL_FIRE_FIREBALL); });
    auto buttonTape = tapes.doorState(button);
    auto doorTape = tapes.doorState(door);
    auto hpTape = charTapes.hp(0);
    test.startTaping();
    game.tick();
    clickIndoorEventFaceFrom(game, buttonEvent, underFireball);
    for (int frame = 0; frame < 200 && (doorState(door) != DOOR_OPEN || castSprites(SPELL_FIRE_FIREBALL) > 0); ++frame)
        game.tick(); // The fireballs fall and burst, and the door slides open.
    test.stopTaping();

    EXPECT_EQ(fireballTape.front(), 0);
    EXPECT_EQ(fireballTape.max(), 4);
    EXPECT_EQ(buttonTape, tape(DOOR_OPEN, DOOR_CLOSING, DOOR_CLOSED));
    EXPECT_EQ(doorTape, tape(DOOR_CLOSED, DOOR_OPENING, DOOR_OPEN));
    EXPECT_EQ(hpTape.front(), sturdy);
    EXPECT_LT(hpTape.back(), sturdy);
}

GAME_TEST(MM8EnvironmentEvents, FireballsBurstingOnTheFloorHurtThePartyBesideThem) {
    // Fireballs that burst on the floor never hurt the party, the floor hid the burst. The d18 button drops four of
    // them onto the floor around the party that presses it.
    createClassProfileHero(game);
    arrive(game, "d18.blv", Vec3f(1342, -1461, 761));
    constexpr int buttonEvent = 76;
    constexpr int sturdy = 1000;
    pParty->pCharacters[0].health = sturdy; // Health fixture, the hero lives through the fireballs.

    auto burstTape = tapes.custom([] { return fireballBursts(); });
    auto hpTape = charTapes.hp(0);
    test.startTaping();
    game.tick();
    clickIndoorEventFace(game, buttonEvent, Vec2f(-1, 0)); // The party stands between the two western fireballs.
    for (int frame = 0; frame < 200 && castSprites(SPELL_FIRE_FIREBALL) > 0; ++frame)
        game.tick(); // The fireballs fall and burst on the floor.
    test.stopTaping();

    EXPECT_CONTAINS(burstTape, tape(Vec3i(1428, -1624, 760), Vec3i(1428, -1284, 760), Vec3i(1632, -1624, 760),
                                    Vec3i(1632, -1284, 760)));
    EXPECT_EQ(hpTape.front(), sturdy);
    EXPECT_LT(hpTape.back(), sturdy);
}

GAME_TEST(MM8EnvironmentEvents, FireballsBurstingOnTheFloorHurtAMonsterBesideThem) {
    // Fireballs that burst on the floor never hurt a monster, the floor hid the burst. The d18 button drops four of
    // them onto the floor, two of them beside a monster.
    createClassProfileHero(game);
    arrive(game, "d18.blv", Vec3f(1342, -1461, 761));
    constexpr int buttonEvent = 76;
    pParty->pCharacters[0].health = 1000; // Health fixture, the hero lives through the fireballs.
    const int monster = game.spawnMonster(Vec3f(1634, -1461, 761), static_cast<MonsterId>(4), SPAWN_DUMMY)->id; // Between the two eastern fireballs.

    auto burstTape = tapes.custom([] { return fireballBursts(); });
    auto monsterHpTape = actorTapes.hp(monster);
    test.startTaping();
    game.tick();
    clickIndoorEventFace(game, buttonEvent, Vec2f(-1, 0));
    for (int frame = 0; frame < 200 && castSprites(SPELL_FIRE_FIREBALL) > 0; ++frame)
        game.tick(); // The fireballs fall and burst on the floor.
    test.stopTaping();

    EXPECT_CONTAINS(burstTape, tape(Vec3i(1428, -1624, 760), Vec3i(1428, -1284, 760), Vec3i(1632, -1624, 760),
                                    Vec3i(1632, -1284, 760)));
    EXPECT_LT(monsterHpTape.back(), monsterHpTape.front());
}
