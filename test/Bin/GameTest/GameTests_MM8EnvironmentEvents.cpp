#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/EvtEnums.h"
#include "Engine/Evt/EvtInstruction.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/LocationFunctions.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Party.h"
#include "Engine/Pid.h"
#include "Engine/Spells/SpellBuff.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/UIStatusBar.h"

#include "Utility/Exception.h"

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
    game.tick(2);
}

static std::vector<std::string> statusTexts(EvtSource source, int eventId) {
    // Texts of the event's StatusText steps, in step order.
    const EvtProgram &program = source == EVT_SOURCE_GLOBAL ? engine->_globalEventMap : engine->_localEventMap;
    std::vector<std::string> result;
    for (const EvtInstruction &instruction : program.function(eventId))
        if (instruction.opcode == EVENT_StatusText)
            result.push_back(source == EVT_SOURCE_GLOBAL ? pNPCTopics[instruction.data.text_id - 1].pText
                                                         : engine->_levelStrings.at(instruction.data.text_id));
    return result;
}

static int decorationAt(Vec3f position) {
    for (size_t i = 0; i < pLevelDecorations.size(); i++)
        if (pLevelDecorations[i].vPosition == position)
            return i;
    throw Exception("No decoration at ({}, {}, {})", position.x, position.y, position.z);
}

static int decorationOfType(DecorationId type) {
    const auto decoration = std::ranges::find(pLevelDecorations, type, &LevelDecoration::uDecorationDescID);
    if (decoration == pLevelDecorations.end())
        throw Exception("No decoration of type {}", std::to_underlying(type));
    return decoration - pLevelDecorations.begin();
}

static int decorationEvent(int decoration) {
    return decorationGlobalEvent(engine->_persistentVariables.decorVars[pLevelDecorations[decoration].eventVarId]);
}

static void clickDecoration(EngineController &game, int decoration) {
    // Stands the party a few steps from the decoration on the first side it can be seen from, and clicks it once.
    const Vec3f position = pLevelDecorations[decoration].vPosition;
    for (Vec2f side : {Vec2f(-1, 0), Vec2f(1, 0), Vec2f(0, -1), Vec2f(0, 1)}) {
        const Vec3f stand(position.x + side.x * 250, position.y + side.y * 250, position.z);
        game.teleportTo(engine->_currentLoadedMapId, stand, std::lround(std::atan2(-side.y, -side.x) * 180 / std::numbers::pi));
        try {
            game.pointMouseAtDecoration(decoration);
        } catch (const Exception &) {
            continue; // Something stands between the party and the decoration on this side.
        }
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick();
        return;
    }
    throw Exception("Decoration {} can't be clicked from any side", decoration);
}

static void clickEventFace(EngineController &game, int eventId) {
    // Stands the party just outside the outdoor object whose faces run the event, points at a face of it within reach
    // and clicks it once.
    std::vector<int> faceIds;
    Vec3f low, high;
    for (int i = 0; i < std::ssize(pOutdoor->faces); i++) {
        const BLVFace &face = pOutdoor->faces[i];
        if (face.eventId != eventId || !face.Clickable())
            continue;
        const Vec3f faceLow(face.boundingBox.x1, face.boundingBox.y1, face.boundingBox.z1);
        const Vec3f faceHigh(face.boundingBox.x2, face.boundingBox.y2, face.boundingBox.z2);
        low = faceIds.empty() ? faceLow : Vec3f(std::min(low.x, faceLow.x), std::min(low.y, faceLow.y), std::min(low.z, faceLow.z));
        high = faceIds.empty() ? faceHigh : Vec3f(std::max(high.x, faceHigh.x), std::max(high.y, faceHigh.y), std::max(high.z, faceHigh.z));
        faceIds.push_back(i);
    }
    for (int faceId : faceIds) {
        const Vec3f target = pOutdoor->faces[faceId].boundingBox.center();
        for (Vec2f side : {Vec2f(-1, 0), Vec2f(1, 0), Vec2f(0, -1), Vec2f(0, 1)}) {
            Vec3f stand(target.x, target.y, low.z + 1);
            if (side.x != 0)
                stand.x = (side.x < 0 ? low.x : high.x) + side.x * 100;
            else
                stand.y = (side.y < 0 ? low.y : high.y) + side.y * 100;
            const Vec2f delta = target.xy() - stand.xy();
            const int yaw = std::lround(std::atan2(delta.y, delta.x) * 180 / std::numbers::pi);
            const int pitch = std::clamp<int>(std::lround(std::atan2(target.z - stand.z - pParty->eyeLevel, delta.length()) *
                180 / std::numbers::pi), -40, 40);
            game.teleportTo(engine->_currentLoadedMapId, stand, yaw, pitch);
            try {
                game.pointMouseAtFace(faceId);
            } catch (const Exception &) {
                continue; // The face is hidden from this side.
            }
            if (engine->PickMouseForInteraction().pid != Pid::face(faceId))
                continue; // The face is visible but out of reach.
            game.pressAndReleaseButton(BUTTON_LEFT);
            game.tick();
            return;
        }
    }
    throw Exception("No face of event {} can be clicked", eventId);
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
        const Vec3f stand(center.x + normal.x * 150, center.y + normal.y * 150, face.boundingBox.z1 + 1);
        if (indoor && pIndoor->GetSector(stand) == 0)
            continue; // The face stands against a wall on this side.
        game.teleportTo(engine->_currentLoadedMapId, stand, std::lround(std::atan2(-normal.y, -normal.x) * 180 / std::numbers::pi));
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

static void setActualStats(Character &character, int value) {
    for (Attribute stat : allStatAttributes())
        character._stats[stat] += value - character.GetActualStat(stat);
    for (Attribute stat : allStatAttributes())
        ASSERT_EQ(character.GetActualStat(stat), value);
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
    EXPECT_CONTAINS(statusTape, statusTexts(EVT_SOURCE_GLOBAL, fullCauldron).at(0));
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
    EXPECT_CONTAINS(statusTape, statusTexts(EVT_SOURCE_GLOBAL, fullBarrel).at(0));
    EXPECT_CONTAINS(statusTape, statusTexts(EVT_SOURCE_GLOBAL, emptyBarrel).at(0));
    EXPECT_EQ(decorationEvent(barrel), emptyBarrel);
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
    test.startTaping();
    game.tick();
    clickEventFace(game, luckWell);
    clickEventFace(game, luckWell);
    test.stopTaping();

    const std::vector<std::string> texts = statusTexts(EVT_SOURCE_MAP, luckWell);
    ASSERT_EQ(texts.size(), 2); // The gain, then the refusal.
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

GAME_TEST(MM8EnvironmentEvents, PedestalCastsFireResistanceOnEveryClick) {
    // The magic pedestal on Dagger Wound Island casts Fire Resistance on the party at master rank, and it isn't used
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
    clickDecoration(game, pedestal);
    clickDecoration(game, pedestal);
    test.stopTaping();

    const SpellBuff &buff = pParty->pPartyBuffs[PARTY_BUFF_RESIST_FIRE];
    EXPECT_EQ(activeTape, tape(false, true));
    EXPECT_EQ(expiryTape.size(), 3); // None, the first cast, the later second cast.
    EXPECT_EQ(buff.skillMastery, MASTERY_MASTER);
    EXPECT_GT(buff.power, 0);
    EXPECT_EQ(resistanceTape.delta(), buff.power);
    EXPECT_EQ(pedestalTape, tape(fireResistancePedestal));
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
