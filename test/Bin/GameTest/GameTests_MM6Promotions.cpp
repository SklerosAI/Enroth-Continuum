#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <numbers>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "Engine/Mods/MinotaurCleric.h"

#include "Testing/Game/GameTest.h"

#include "Application/GameConfig.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/MM6HirelingEvent.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/Localization.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Objects/NPC.h"
#include "Engine/Party.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIRest.h"

#include "MM6CampaignChain.h"

static void startNewGameAs(EngineController &game, int classId) {
    // The first character takes the class. Each character then takes its first three optional skills and up to three
    // points in every attribute, and the party enters the first map.
    constexpr PlatformKey characterKeys[] = {PlatformKey::KEY_DIGIT_1, PlatformKey::KEY_DIGIT_2, PlatformKey::KEY_DIGIT_3,
                                             PlatformKey::KEY_DIGIT_4};
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (PlatformKey key : characterKeys) {
        game.pressAndReleaseKey(key);
        game.tick();
        if (key == PlatformKey::KEY_DIGIT_1) {
            auto button = std::ranges::find_if(pGUIWindow_CurrentMenu->vButtons, [classId](const GUIButton *button) {
                return button->msg == UIMSG_PlayerCreationSelectClass && button->msg_param == classId;
            });
            ASSERT_NE(button, pGUIWindow_CurrentMenu->vButtons.end());
            game.pressAndReleaseButton(BUTTON_LEFT, (*button)->rect.center());
            game.tick();
        }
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

static void useOutdoorEvent(EngineController &game, std::string_view mapName, int eventId) {
    // Space at a wall of the map event, from the first place in front of one where Space reaches it. A click when the
    // event belongs to a decoration.
    const MapId map = pMapTable->GetMapInfo(mapName);
    if (engine->_currentLoadedMapId != map)
        game.teleportTo(map, Vec3f(0, 0, 0), 0);
    for (const BLVFace &face : pOutdoor->faces) {
        if (face.eventId != eventId || std::abs(face.facePlane.normal.z) > 0.1f)
            continue;
        for (int distance : {150, 100, 250}) {
            Vec3f position = face.boundingBox.center() + distance * face.facePlane.normal;
            position.z = face.boundingBox.z1;
            game.teleportTo(map, position, std::lround(std::atan2(-face.facePlane.normal.y, -face.facePlane.normal.x) * 180 / std::numbers::pi));
            game.tick();
            const Pid target = engine->PickKeyboard(engine->config->gameplay.KeyboardInteractionDepth.value(), &vis_decoration_noevent_filter, &vis_door_filter).pid;
            if (target.type() != OBJECT_Face || pOutdoor->face(target).eventId != eventId)
                continue;
            game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
            game.tick();
            return;
        }
    }
    for (const BLVFace &face : pOutdoor->faces) { // A basin has no wall, the party looks down at it from one of its sides.
        if (face.eventId != eventId)
            continue;
        const std::pair<Vec3f, int> sides[] = {{Vec3f(0, -1, 0), 90}, {Vec3f(0, 1, 0), 270}, {Vec3f(-1, 0, 0), 0}, {Vec3f(1, 0, 0), 180}};
        for (auto [side, yaw] : sides) {
            Vec3f position = face.boundingBox.center() + 150 * side;
            position.z = pOutdoor->pTerrain.heightByPos(position);
            game.teleportTo(map, position, yaw, -20);
            game.tick();
            const Pid target = engine->PickKeyboard(engine->config->gameplay.KeyboardInteractionDepth.value(), &vis_decoration_noevent_filter, &vis_door_filter).pid;
            if (target.type() != OBJECT_Face || pOutdoor->face(target).eventId != eventId)
                continue;
            game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
            game.tick();
            return;
        }
    }
    for (size_t i = 0; i < pLevelDecorations.size(); i++) {
        if (pLevelDecorations[i].uEventID != eventId)
            continue;
        game.teleportTo(map, pLevelDecorations[i].vPosition - Vec3f(0, 200, 0), 90, -20);
        game.tick(); // The party lands, and the decoration gets drawn.
        game.pointMouseAtDecoration(i);
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick();
        return;
    }
    FAIL() << "Nothing of event " << eventId << " on " << mapName << " that Space or a click reaches";
}

static void enterHouse(EngineController &game, std::string_view mapName, int eventId) {
    // Space at the door of a map event. A castle asks before it lets the party in.
    useOutdoorEvent(game, mapName, eventId);
    if (current_screen_type == SCREEN_INPUT_BLV) {
        game.pressGuiButton("Transition_Yes");
        game.tick();
    }
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE) << mapName << " event " << eventId;
}

static void ask(EngineController &game, std::string_view mapName, int doorEvent, int npcId, int topicEvent) {
    // The party enters the house, takes one topic of one person and leaves.
    enterHouse(game, mapName, doorEvent);
    talkToMM6CampaignChainNpc(game, npcId);
    ASSERT_TRUE(selectMM6CampaignChainTopic(game, topicEvent)) << "NPC " << npcId << " has no topic " << topicEvent;
    leaveMM6CampaignChainHouse(game);
}

static void putInBackpack(ItemId itemId) {
    // Fixture, the quest item the party would bring back from a dungeon.
    Item item;
    item.itemId = itemId;
    ASSERT_TRUE(pParty->pCharacters[0].inventory.tryAdd(item));
}

static std::string className() {
    return localization->className(pParty->pCharacters[0].classType);
}

static constexpr int kKnight = 0;
static constexpr int kCleric = 3;
static constexpr int kSorcerer = 6;
static constexpr int kPaladin = 9;
static constexpr int kArcher = 12;
static constexpr int kDruid = 15;

using Vitals = std::tuple<int, int, int, int>; // Maximum hit points, maximum spell points, hit points, spell points.

static Vitals vitals() {
    const Character &character = pParty->pCharacters[0];
    return {character.GetMaxHealth(), character.GetMaxMana(), character.health, character.mana};
}

using Ids = std::vector<int>;

static Ids awards(int characterIndex, std::initializer_list<int> ids) {
    // Which of the awards the character has.
    Ids result;
    for (int id : ids)
        if (pParty->pCharacters[characterIndex]._achievedAwardsBits[static_cast<AwardId>(id)])
            result.push_back(id);
    return result;
}

static Ids questBits(std::initializer_list<int> ids) {
    // Which of the quest bits are set.
    Ids result;
    for (int id : ids)
        if (pParty->_questBits[static_cast<QuestBit>(id)])
            result.push_back(id);
    return result;
}

static int honoraryMember(int baseClass) {
    // A member outside the class line, who gets the honorary award.
    for (int i = 1; i < 4; i++)
        if (std::to_underlying(pParty->pCharacters[i].classType) / 3 != baseClass / 3)
            return i;
    return -1;
}

GAME_TEST(MM6Promotions, KnightToCavalierToChampion) {
    // How the Knight promotions work. Osric Temper in Castle Temper asks for a nomination, Chadwick Blackpoole in Free
    // Haven gives it, and Osric makes the Knight a Cavalier. For the Champion he wants the party to bring an item back.
    startNewGameAs(game, kKnight);
    const int other = honoraryMember(kKnight);
    ASSERT_NE(other, -1);
    auto classTape = tapes.custom(className);
    auto vitalsTape = tapes.custom(vitals);
    auto awardsTape = tapes.custom([] { return awards(0, {16, 17, 18, 19}); });
    auto honoraryTape = tapes.custom([=] { return awards(other, {16, 17, 18, 19}); });
    auto questTape = tapes.custom([] { return questBits({114, 115}); });
    auto experienceTape = charTapes.experience(0);
    auto itemTape = tapes.hasItem(static_cast<ItemId>(508));
    test.startTaping();

    ask(game, "outc2.odm", 211, 6, 65); // Osric Temper, the nomination quest.
    ask(game, "outc2.odm", 26, 7, 66); // Chadwick Blackpoole nominates the party.
    ask(game, "outc2.odm", 211, 6, 69); // Cavalier.
    ask(game, "outc2.odm", 211, 6, 70); // The Champion quest.
    putInBackpack(static_cast<ItemId>(508));
    game.tick();
    ask(game, "outc2.odm", 211, 6, 71); // Champion.

    EXPECT_EQ(classTape, tape<std::string>("Knight", "Cavalier", "Champion"));
    EXPECT_EQ(awardsTape, tape(Ids{}, Ids{16}, Ids{16, 18}));
    EXPECT_EQ(honoraryTape, tape(Ids{}, Ids{17}, Ids{17, 19}));
    EXPECT_EQ(questTape, tape(Ids{}, Ids{114}, Ids{}, Ids{115}, Ids{}));
    EXPECT_EQ(experienceTape.delta(), 55000);
    EXPECT_EQ(itemTape, tape(false, true, false));
    EXPECT_EQ(vitalsTape, tape(Vitals(42, 0, 42, 0), Vitals(48, 0, 42, 0), Vitals(54, 0, 42, 0))); // The maximums grow, a promotion heals nobody.
}

GAME_TEST(MM6Promotions, PaladinToCrusaderToHero) {
    // How the Paladin promotions work. Wilbur Humphrey in Castle Ironfist makes the Paladin a Crusader once the party
    // travels with the damsel it rescued, and a Hero for an item the party brings back.
    startNewGameAs(game, kPaladin);
    const int other = honoraryMember(kPaladin);
    ASSERT_NE(other, -1);
    auto classTape = tapes.custom(className);
    auto vitalsTape = tapes.custom(vitals);
    auto awardsTape = tapes.custom([] { return awards(0, {8, 9, 10, 11}); });
    auto honoraryTape = tapes.custom([=] { return awards(other, {8, 9, 10, 11}); });
    auto questTape = tapes.custom([] { return questBits({88, 89}); });
    auto damselTape = tapes.custom([] { return mm6::isEventNpcHired(*pNPCStats, 11); });
    auto goldTape = tapes.gold();
    auto experienceTape = charTapes.experience(0);
    auto itemTape = tapes.hasItem(static_cast<ItemId>(455));
    test.startTaping();

    ask(game, "outd3.odm", 43, 4, 13); // Wilbur Humphrey, the Crusader quest.
    mm6::setEventNpcHired(*pNPCStats, 11, true); // Fixture, the damsel the party would rescue from a dungeon travels with it.
    game.tick();
    ask(game, "outd3.odm", 43, 4, 14); // Crusader.
    ask(game, "outd3.odm", 43, 4, 15); // The Hero quest.
    putInBackpack(static_cast<ItemId>(455));
    game.tick();
    ask(game, "outd3.odm", 43, 4, 16); // Hero.

    EXPECT_EQ(classTape, tape<std::string>("Paladin", "Crusader", "Hero"));
    EXPECT_EQ(awardsTape, tape(Ids{}, Ids{8}, Ids{8, 10}));
    EXPECT_EQ(honoraryTape, tape(Ids{}, Ids{9}, Ids{9, 11}));
    EXPECT_EQ(questTape, tape(Ids{}, Ids{88}, Ids{}, Ids{89}, Ids{}));
    EXPECT_EQ(damselTape, tape(false, true, false));
    EXPECT_EQ(goldTape.delta(), 5000);
    EXPECT_EQ(experienceTape.delta(), 45000);
    EXPECT_EQ(itemTape, tape(false, true, false));
    EXPECT_EQ(vitalsTape, tape(Vitals(28, 8, 28, 8), Vitals(29, 11, 28, 8), Vitals(30, 14, 28, 8))); // The maximums grow, a promotion heals nobody.
}

GAME_TEST(MM6Promotions, ArcherToBattleMageToWarriorMage) {
    // How the Archer promotions work. Erik Von Stromgard in Castle Stromgard makes the Archer a Battle Mage for an item
    // the party brings back, and a Warrior Mage once that item has been used on six fountains.
    startNewGameAs(game, kArcher);
    const int other = honoraryMember(kArcher);
    ASSERT_NE(other, -1);
    auto classTape = tapes.custom(className);
    auto vitalsTape = tapes.custom(vitals);
    auto awardsTape = tapes.custom([] { return awards(0, {28, 29, 30, 31}); });
    auto honoraryTape = tapes.custom([=] { return awards(other, {28, 29, 30, 31}); });
    auto questTape = tapes.custom([] { return questBits({121, 122}); });
    auto fountainsTape = tapes.custom([] { return questBits({156, 157, 158, 159, 160, 161}); });
    auto experienceTape = charTapes.experience(0);
    test.startTaping();

    ask(game, "outc1.odm", 34, 15, 91); // Erik Von Stromgard, the Battle Mage quest.
    putInBackpack(static_cast<ItemId>(486));
    ask(game, "outc1.odm", 34, 15, 92); // Battle Mage.
    ask(game, "outc1.odm", 34, 15, 93); // The Warrior Mage quest.
    useOutdoorEvent(game, "oute3.odm", 231);
    useOutdoorEvent(game, "oute2.odm", 211);
    useOutdoorEvent(game, "outd1.odm", 210);
    useOutdoorEvent(game, "outc2.odm", 210);
    useOutdoorEvent(game, "outb2.odm", 211);
    useOutdoorEvent(game, "outc1.odm", 210);
    ask(game, "outc1.odm", 34, 15, 100); // Warrior Mage.

    EXPECT_EQ(classTape, tape<std::string>("Archer", "Battle Mage", "Warrior Mage"));
    EXPECT_EQ(awardsTape, tape(Ids{}, Ids{28}, Ids{28, 30}));
    EXPECT_EQ(honoraryTape, tape(Ids{}, Ids{29}, Ids{29, 31}));
    EXPECT_EQ(questTape, tape(Ids{}, Ids{121}, Ids{}, Ids{122}, Ids{}));
    EXPECT_EQ(fountainsTape, tape(Ids{}, Ids{156}, Ids{156, 157}, Ids{156, 157, 158}, Ids{156, 157, 158, 159}, Ids{156, 157, 158, 159, 160},
                                                    Ids{156, 157, 158, 159, 160, 161}));
    EXPECT_EQ(experienceTape.delta(), 55000);
    EXPECT_EQ(vitalsTape, tape(Vitals(28, 8, 28, 8), Vitals(29, 11, 28, 8), Vitals(30, 14, 28, 8))); // The maximums grow, a promotion heals nobody.
}

GAME_TEST(MM6Promotions, ClericToPriestToHighPriest) {
    // How the Cleric promotions work. Anthony Stone in Castle Stone makes the Cleric a Priest once a stonecutter and a
    // carpenter the party hired have rebuilt the temple in Free Haven, and a High Priest once the party has brought an
    // item to that temple.
    startNewGameAs(game, kCleric);
    const int other = honoraryMember(kCleric);
    ASSERT_NE(other, -1);
    auto classTape = tapes.custom(className);
    auto vitalsTape = tapes.custom(vitals);
    auto awardsTape = tapes.custom([] { return awards(0, {20, 21, 22, 23}); });
    auto honoraryTape = tapes.custom([=] { return awards(other, {20, 21, 22, 23}); });
    auto questTape = tapes.custom([] { return questBits({105, 106, 107, 108}); });
    auto hirelingsTape = tapes.totalHirelings();
    auto experienceTape = charTapes.experience(0);
    auto itemTape = tapes.hasItem(static_cast<ItemId>(434));
    test.startTaping();

    ask(game, "outc1.odm", 33, 16, 35); // Anthony Stone, the Priest quest.
    pParty->pHirelings[0].name = "Stonecutter"; // Fixture, the two craftsmen the party would hire on the street.
    pParty->pHirelings[0].profession = static_cast<NpcProfession>(63);
    pParty->pHirelings[1].name = "Carpenter";
    pParty->pHirelings[1].profession = static_cast<NpcProfession>(64);
    pParty->CountHirelings();
    game.tick();
    useOutdoorEvent(game, "outc2.odm", 19); // The temple in Free Haven.
    leaveMM6CampaignChainHouse(game);
    ask(game, "outc1.odm", 33, 16, 36); // Priest.
    ask(game, "outc1.odm", 33, 16, 37); // The High Priest quest.
    putInBackpack(static_cast<ItemId>(434));
    game.tick();
    useOutdoorEvent(game, "outc2.odm", 19);
    leaveMM6CampaignChainHouse(game);
    ask(game, "outc1.odm", 33, 16, 38); // High Priest.

    EXPECT_EQ(classTape, tape<std::string>("Cleric", "Priest", "High Priest"));
    EXPECT_EQ(awardsTape, tape(Ids{}, Ids{20}, Ids{20, 22}));
    EXPECT_EQ(honoraryTape, tape(Ids{}, Ids{21}, Ids{21, 23}));
    EXPECT_EQ(questTape, tape(Ids{}, Ids{105}, Ids{105, 106}, Ids{106}, Ids{106, 107}, Ids{106, 107, 108}, Ids{106, 108}));
    EXPECT_EQ(hirelingsTape, tape(0, 2, 0));
    EXPECT_EQ(experienceTape.delta(), 45000);
    EXPECT_EQ(itemTape, tape(false, true, false));
    EXPECT_EQ(vitalsTape, tape(Vitals(23, 19, 23, 19), Vitals(24, 22, 23, 19), Vitals(25, 25, 23, 19))); // The maximums grow, a promotion heals nobody.
}

GAME_TEST(MM6Promotions, SorcererToWizardToArchMage) {
    // How the Sorcerer promotions work. Albert Newton in Castle Newton makes the Sorcerer a Wizard once the party has
    // drunk from a fountain on the Mire of the Damned, and an Arch Mage for an item the party brings back.
    startNewGameAs(game, kSorcerer);
    const int other = honoraryMember(kSorcerer);
    ASSERT_NE(other, -1);
    auto classTape = tapes.custom(className);
    auto vitalsTape = tapes.custom(vitals);
    auto awardsTape = tapes.custom([] { return awards(0, {12, 13, 14, 15}); });
    auto honoraryTape = tapes.custom([=] { return awards(other, {12, 13, 14, 15}); });
    auto questTape = tapes.custom([] { return questBits({111, 112}); });
    auto experienceTape = charTapes.experience(0);
    auto itemTape = tapes.hasItem(static_cast<ItemId>(457));
    test.startTaping();

    ask(game, "oute2.odm", 30, 5, 55); // Albert Newton, the Wizard quest.
    useOutdoorEvent(game, "outd2.odm", 220); // The fountain.
    ask(game, "oute2.odm", 30, 5, 58); // Wizard.
    ask(game, "oute2.odm", 30, 5, 59); // The Arch Mage quest.
    putInBackpack(static_cast<ItemId>(457));
    game.tick();
    ask(game, "oute2.odm", 30, 5, 60); // Arch Mage.

    EXPECT_EQ(classTape, tape<std::string>("Sorcerer", "Wizard", "Arch Mage"));
    EXPECT_EQ(awardsTape, tape(Ids{}, Ids{12}, Ids{12, 14}));
    EXPECT_EQ(honoraryTape, tape(Ids{}, Ids{13}, Ids{13, 15}));
    EXPECT_EQ(questTape, tape(Ids{}, Ids{111}, Ids{}, Ids{112}, Ids{}));
    EXPECT_EQ(experienceTape.delta(), 45000);
    EXPECT_EQ(itemTape, tape(false, true, false));
    EXPECT_EQ(vitalsTape, tape(Vitals(23, 19, 23, 19), Vitals(24, 22, 23, 19), Vitals(25, 25, 23, 19))); // The maximums grow, a promotion heals nobody.
}

static void closeRestScreen(EngineController &game) {
    while (currentRestType != REST_NONE)
        game.tick(); // The wait passes.
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
}

static int dayOfYear() {
    const CivilTime time = pParty->GetPlayingTime().toCivilTime();
    return (time.month - 1) * 28 + time.day;
}

static void takeOnlyTopic(EngineController &game) {
    // Clicks the one topic of the person an event brought up, then closes the conversation.
    ASSERT_NE(pDialogueWindow, nullptr);
    auto button = std::ranges::find_if(pDialogueWindow->vButtons, [](const GUIButton *button) { return button->id.starts_with("NpcDialogue_Option"); });
    ASSERT_NE(button, pDialogueWindow->vButtons.end());
    game.pressAndReleaseButton(BUTTON_LEFT, (*button)->rect.center());
    game.tick();
    for (int i = 0; i < 5 && current_screen_type != SCREEN_GAME; i++) {
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
    }
}

GAME_TEST(MM6Promotions, DruidToGreatDruidToArchDruid) {
    // How the Druid promotions work. Loretta Fleise in Castle Fleise sends the party to the circle of stones on an
    // equinox or a solstice, where she makes the Druid a Great Druid, and then to the altar in the Temple of the Moon
    // at midnight, where she makes the Great Druid an Arch Druid.
    startNewGameAs(game, kDruid);
    const int other = honoraryMember(kDruid);
    ASSERT_NE(other, -1);
    const MapId oute3 = pMapTable->GetMapInfo("oute3.odm");
    const Vec3f newSorpigal = pParty->pos;
    auto classTape = tapes.custom(className);
    auto vitalsTape = tapes.custom(vitals);
    auto awardsTape = tapes.custom([] { return awards(0, {24, 25, 26, 27}); });
    auto honoraryTape = tapes.custom([=] { return awards(other, {24, 25, 26, 27}); });
    auto questTape = tapes.custom([] { return questBits({118, 119, 173, 174}); });
    auto experienceTape = charTapes.experience(0);
    test.startTaping();

    ask(game, "outd1.odm", 34, 14, 82); // Loretta Fleise, the Great Druid quest.
    game.teleportTo(oute3, newSorpigal, 0);
    pParty->SetFood(1000); // Fixture, food for the nights until the spring equinox.
    engine->config->debug.NoActors.setValue(true); // No encounter breaks a night's rest.
    for (int night = 0; night < 300 && dayOfYear() != 76; night++) {
        game.pressAndReleaseKey(PlatformKey::KEY_R);
        game.tick();
        game.pressGuiButton("Rest_RestAndHeal");
        game.tick();
        while (current_screen_type == SCREEN_REST)
            game.tick(); // The party sleeps eight hours, and the rest screen closes.
    }
    ASSERT_EQ(dayOfYear(), 76);
    useOutdoorEvent(game, "outd1.odm", 211); // The circle of stones.
    takeOnlyTopic(game); // Great Druid.
    ask(game, "outd1.odm", 34, 14, 84); // The Arch Druid quest.
    game.teleportTo(oute3, newSorpigal, 0);
    for (int hour = 0; hour < 24 && pParty->GetPlayingTime().toCivilTime().hour != 0; hour++) {
        game.pressAndReleaseKey(PlatformKey::KEY_R);
        game.tick();
        game.pressGuiButton("Rest_Wait1Hour");
        game.tick();
        closeRestScreen(game);
    }
    ASSERT_EQ(pParty->GetPlayingTime().toCivilTime().hour, 0);
    game.teleportTo(pMapTable->GetMapInfo("t5.blv"), Vec3f(0, 0, 0), 0);
    useMM6CampaignChainIndoorEventFace(game, 27); // The altar of the Temple of the Moon.
    takeOnlyTopic(game); // Arch Druid.

    EXPECT_EQ(classTape, tape<std::string>("Druid", "Great Druid", "Arch Druid"));
    EXPECT_EQ(awardsTape, tape(Ids{}, Ids{24}, Ids{24, 26}));
    EXPECT_EQ(honoraryTape, tape(Ids{}, Ids{25}, Ids{25, 27}));
    EXPECT_EQ(questTape, tape(Ids{}, Ids{118}, Ids{173}, Ids{119, 173}, Ids{173, 174}));
    EXPECT_EQ(experienceTape.delta(), 55000);
    EXPECT_EQ(vitalsTape, tape(Vitals(22, 25, 22, 25), Vitals(23, 30, 22, 25), Vitals(24, 35, 22, 25))); // The maximums grow, a promotion heals nobody.
}

GAME_TEST(MM6MinotaurCleric, UsesNativeClericPromotionQuests) {
    if (!minotaur::ready(engine->gameTitle()))
        GTEST_SKIP() << "Requires ENROTH_MM6_MINOTAUR_CLERIC=1";
    // How the Cleric promotions work. Anthony Stone in Castle Stone makes the Cleric a Priest once a stonecutter and a
    // carpenter the party hired have rebuilt the temple in Free Haven, and a High Priest once the party has brought an
    // item to that temple.
    startNewGameAs(game, 18);
    const int other = honoraryMember(kCleric);
    ASSERT_NE(other, -1);
    auto classTape = tapes.custom(className);
    auto vitalsTape = tapes.custom(vitals);
    auto awardsTape = tapes.custom([] { return awards(0, {20, 21, 22, 23}); });
    auto honoraryTape = tapes.custom([=] { return awards(other, {20, 21, 22, 23}); });
    auto questTape = tapes.custom([] { return questBits({105, 106, 107, 108}); });
    auto hirelingsTape = tapes.totalHirelings();
    auto experienceTape = charTapes.experience(0);
    auto itemTape = tapes.hasItem(static_cast<ItemId>(434));
    test.startTaping();

    ask(game, "outc1.odm", 33, 16, 35); // Anthony Stone, the Priest quest.
    pParty->pHirelings[0].name = "Stonecutter"; // Fixture, the two craftsmen the party would hire on the street.
    pParty->pHirelings[0].profession = static_cast<NpcProfession>(63);
    pParty->pHirelings[1].name = "Carpenter";
    pParty->pHirelings[1].profession = static_cast<NpcProfession>(64);
    pParty->CountHirelings();
    game.tick();
    useOutdoorEvent(game, "outc2.odm", 19); // The temple in Free Haven.
    leaveMM6CampaignChainHouse(game);
    ask(game, "outc1.odm", 33, 16, 36); // Priest.
    ask(game, "outc1.odm", 33, 16, 37); // The High Priest quest.
    putInBackpack(static_cast<ItemId>(434));
    game.tick();
    useOutdoorEvent(game, "outc2.odm", 19);
    leaveMM6CampaignChainHouse(game);
    ask(game, "outc1.odm", 33, 16, 38); // High Priest.

    EXPECT_EQ(classTape, tape<std::string>("Minotaur", "Minotaur Priest", "Minotaur Lord"));
    EXPECT_EQ(awardsTape, tape(Ids{}, Ids{20}, Ids{20, 22}));
    EXPECT_EQ(honoraryTape, tape(Ids{}, Ids{21}, Ids{21, 23}));
    EXPECT_EQ(questTape, tape(Ids{}, Ids{105}, Ids{105, 106}, Ids{106}, Ids{106, 107}, Ids{106, 107, 108}, Ids{106, 108}));
    EXPECT_EQ(hirelingsTape, tape(0, 2, 0));
    EXPECT_EQ(experienceTape.delta(), 45000);
    EXPECT_EQ(itemTape, tape(false, true, false));
    EXPECT_EQ(vitalsTape, tape(Vitals(23, 19, 23, 19), Vitals(24, 22, 23, 19), Vitals(25, 25, 23, 19))); // The maximums grow, a promotion heals nobody.
}
