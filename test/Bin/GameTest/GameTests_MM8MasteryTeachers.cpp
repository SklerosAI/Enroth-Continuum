#include <algorithm>
#include <array>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ClassPackTestHelpers.h"

#include "Engine/Data/HouseEnums.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/CombinedSkillValue.h"
#include "Engine/Objects/Monsters.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Tables/HostilityTable.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"
#include "Engine/Tables/ObjectTable.h"
#include "Engine/Tables/OverlayTable.h"
#include "Engine/Tables/PortraitFrameTable.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIDialogues.h"
#include "GUI/GUIEnums.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIHouses.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

static constexpr int poorReply = 124; // Indexes into pNPCTopics.
static constexpr int requirementsReply = 127; // Rank, mastery or stat below the step's prerequisite.
static constexpr int alreadyExpertReply = 128;
static constexpr int alreadyMasterReply = 129;
static constexpr int unlearnedReply = 131;

static void createHero(EngineController &game, Class classType) {
    // Creates a one-member MM8 party of the given starting class and enters Dagger Wound Island.
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (int face = 0; face < 30 && pParty->pCharacters[0].classType != classType; face++) {
        game.pressGuiButton("PartyCreation_FaceNext");
        game.tick();
    }
    ASSERT_EQ(pParty->pCharacters[0].classType, classType);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_T, PlatformKey::KEY_E, PlatformKey::KEY_A}) {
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
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

static std::array<unsigned int, 6> topics(const NPCData &npc) {
    return {npc.dialogue_1_evt_id, npc.dialogue_2_evt_id, npc.dialogue_3_evt_id,
            npc.dialogue_4_evt_id, npc.dialogue_5_evt_id, npc.dialogue_6_evt_id};
}

static NPCData &teacherFor(int topic) {
    const auto teacher = std::ranges::find_if(pNPCStats->pNPCData, [topic](const NPCData &npc) {
        return std::ranges::contains(topics(npc), static_cast<unsigned int>(topic));
    });
    if (teacher == pNPCStats->pNPCData.end())
        throw Exception("No NPC owns teacher topic {}", topic);
    return *teacher;
}

static void talkToTeacher(EngineController &game, std::string_view map, int topic) {
    // Enters the house of the NPC that owns the topic and picks that resident.
    NPCData &teacher = teacherFor(topic);
    pack_test::enterOutdoorHouse(game, map, teacher.house);
    const auto resident = std::ranges::find(houseNpcs, &teacher, &HouseNpcDesc::npc);
    ASSERT_NE(resident, houseNpcs.end());
    if (currentHouseNpc != resident - houseNpcs.begin()) {
        game.pressGuiButton(fmt::format("House_Npc{}", resident - houseNpcs.begin()));
        game.tick();
    }
}

static void askTeacher(EngineController &game, std::string_view map, int topic) {
    // Talks to the NPC that owns the topic and asks about the topic.
    talkToTeacher(game, map, topic);
    const auto fields = topics(teacherFor(topic));
    const auto slot = std::ranges::find(fields, static_cast<unsigned int>(topic)) - fields.begin();
    pack_test::pressHouseDialogue(game, static_cast<DialogueId>(std::to_underlying(DIALOGUE_SCRIPTED_LINE_1) + slot));
}

static std::string learnLabel() {
    // The text of the teacher's learn option as the house window last drew it.
    if (!pDialogueWindow)
        return {};
    for (const GUIButton *button : pDialogueWindow->vButtons)
        if (button->msg == UIMSG_SelectHouseNPCDialogueOption && button->msg_param == std::to_underlying(DIALOGUE_MASTERY_TEACHER_LEARN))
            return button->label;
    return {};
}

static std::string reply(int row) {
    return pNPCTopics[row].pText;
}

static std::string offer(Mastery mastery, Skill skill, int fee) {
    return localization->format(LSTR_BECOME_S_IN_S_FOR_LU_GOLD, localization->masteryNameLong(mastery), localization->skillName(skill), fee);
}

static std::unique_ptr<MM8SessionResourceBundle> replaceSessionResources() {
    // Publishes a copy of the selected resources as a new generation and hands back the bundle it replaced.
    const auto &view = engine->_mm8SessionResources->view();
    const Blob games = dfs->read("data/games.lod");
    MM8SessionResourceInputs inputs{games, view.portraits, *pItemTable, *pMapTable, *pPortraitFrameTable, *pNPCStats,
        *pOverlayTable, *pMonsterStats, *pMonsterList, *pObjectTable, *pSpriteFrameTable, *pSpellStats, *pHostilityTable};
    inputs.additionalNpcDomains = view.additionalNpcDomains;
    inputs.forkContext = view.forkContext;
    inputs.customRecruits = view.customRecruits;
    inputs.classForms = view.classForms;
    inputs.appearances = view.appearances;
    auto copy = std::make_unique<MM8SessionResourceBundle>(GameTitle::MM8, inputs);
    return std::exchange(engine->_mm8SessionResources, std::move(copy));
}

static void checkStatGate(EngineController &game, TestController &test, CommonTapeRecorder &tapes, CharacterTapeRecorder &charTapes,
                          Class classType, std::string_view map, int topic, Skill skill, Attribute gate, int fee) {
    // Only the gating base stat decides, so each pass sets it on one side of 50 and the other two on the opposite side.
    createHero(game, classType);
    auto &hero = pParty->pCharacters[0];
    hero.setSkillValue(skill, CombinedSkillValue(7, MASTERY_EXPERT));
    pParty->SetGold(10000, true);
    auto goldTape = tapes.gold();
    auto skillTape = charTapes.custom(0, [skill](const Character &character) { return character.getSkillValue(skill); });
    auto labelTape = tapes.custom(learnLabel);
    test.startTaping();
    game.tick();
    for (int gateValue : {49, 50}) {
        for (Attribute stat : {ATTRIBUTE_INTELLIGENCE, ATTRIBUTE_PERSONALITY, ATTRIBUTE_ENDURANCE}) {
            hero._stats[stat] = stat == gate ? gateValue : 99 - gateValue;
            hero._statBonuses[stat] = 100;
        }
        ASSERT_EQ(hero.GetBaseStat(gate), gateValue);
        askTeacher(game, map, topic);
        pack_test::pressHouseDialogue(game, DIALOGUE_MASTERY_TEACHER_LEARN);
        game.goToGame();
    }
    EXPECT_EQ(goldTape, tape(10000, 10000 - fee));
    EXPECT_EQ(skillTape, tape(CombinedSkillValue(7, MASTERY_EXPERT), CombinedSkillValue(7, MASTERY_MASTER)));
    EXPECT_EQ(labelTape, tape(std::string(), reply(requirementsReply), std::string(), offer(MASTERY_MASTER, skill, fee), std::string()));
}

GAME_TEST(MM8MasteryTeachers, MerchantExpertRefusesOneGoldShortAndTakesTheExactFee) {
    // A Merchant teacher refuses a purse one gold short of the fee and teaches when the purse holds exactly the fee.
    createHero(game, CLASS_MM8_KNIGHT);
    pParty->pCharacters[0].setSkillValue(SKILL_MERCHANT, CombinedSkillValue::novice(4));
    pParty->SetGold(1999, true);
    auto goldTape = tapes.gold();
    auto merchantTape = charTapes.custom(0, [](const Character &character) { return character.getSkillValue(SKILL_MERCHANT); });
    auto labelTape = tapes.custom(learnLabel);
    test.startTaping();
    game.tick();
    for (int gold : {1999, 2000}) {
        pParty->SetGold(gold, true);
        askTeacher(game, "out01.odm", 375);
        pack_test::pressHouseDialogue(game, DIALOGUE_MASTERY_TEACHER_LEARN);
        game.goToGame();
    }
    EXPECT_EQ(goldTape, tape(1999, 2000, 0));
    EXPECT_EQ(merchantTape, tape(CombinedSkillValue::novice(4), CombinedSkillValue(4, MASTERY_EXPERT)));
    EXPECT_EQ(labelTape, tape(std::string(), reply(poorReply), std::string(), offer(MASTERY_EXPERT, SKILL_MERCHANT, 2000), std::string()));
}

GAME_TEST(MM8MasteryTeachers, PlateExpertNeedsALearnedRankFourSkillAndNamesTheTaughtStep) {
    // An Expert teacher refuses an unlearned skill, then rank 3, then a Master, whom it calls already an Expert.
    createHero(game, CLASS_MM8_KNIGHT);
    auto &hero = pParty->pCharacters[0];
    hero.setSkillValue(SKILL_PLATE, CombinedSkillValue());
    pParty->SetGold(10000, true);
    auto goldTape = tapes.gold();
    auto plateTape = charTapes.custom(0, [](const Character &character) { return character.getSkillValue(SKILL_PLATE); });
    auto labelTape = tapes.custom(learnLabel);
    test.startTaping();
    game.tick();
    for (CombinedSkillValue plate : {CombinedSkillValue(), CombinedSkillValue::novice(3), CombinedSkillValue(4, MASTERY_MASTER),
                                     CombinedSkillValue::novice(4)}) {
        hero.setSkillValue(SKILL_PLATE, plate);
        askTeacher(game, "out01.odm", 333);
        pack_test::pressHouseDialogue(game, DIALOGUE_MASTERY_TEACHER_LEARN);
        game.goToGame();
    }
    EXPECT_EQ(goldTape, tape(10000, 9000));
    EXPECT_EQ(plateTape, tape(CombinedSkillValue(), CombinedSkillValue::novice(3), CombinedSkillValue(4, MASTERY_MASTER),
                              CombinedSkillValue::novice(4), CombinedSkillValue(4, MASTERY_EXPERT)));
    EXPECT_EQ(labelTape, tape(std::string(), reply(unlearnedReply), std::string(), reply(requirementsReply), std::string(),
                              reply(alreadyExpertReply), std::string(), offer(MASTERY_EXPERT, SKILL_PLATE, 1000), std::string()));
}

GAME_TEST(MM8MasteryTeachers, ArmsmasterMasterNeedsExpertRankSeven) {
    // A Master teacher refuses a rank 7 Novice and a rank 6 Expert, and tells a Master he already is one.
    createHero(game, CLASS_MM8_KNIGHT);
    auto &hero = pParty->pCharacters[0];
    hero.setSkillValue(SKILL_ARMSMASTER, CombinedSkillValue::novice(7));
    pParty->SetGold(10000, true);
    auto goldTape = tapes.gold();
    auto armsmasterTape = charTapes.custom(0, [](const Character &character) { return character.getSkillValue(SKILL_ARMSMASTER); });
    auto labelTape = tapes.custom(learnLabel);
    test.startTaping();
    game.tick();
    for (CombinedSkillValue armsmaster : {CombinedSkillValue::novice(7), CombinedSkillValue(6, MASTERY_EXPERT),
                                          CombinedSkillValue(7, MASTERY_MASTER), CombinedSkillValue(7, MASTERY_EXPERT)}) {
        hero.setSkillValue(SKILL_ARMSMASTER, armsmaster);
        askTeacher(game, "out01.odm", 406);
        pack_test::pressHouseDialogue(game, DIALOGUE_MASTERY_TEACHER_LEARN);
        game.goToGame();
    }
    EXPECT_EQ(goldTape, tape(10000, 5000));
    EXPECT_EQ(armsmasterTape, tape(CombinedSkillValue::novice(7), CombinedSkillValue(6, MASTERY_EXPERT), CombinedSkillValue(7, MASTERY_MASTER),
                                   CombinedSkillValue(7, MASTERY_EXPERT), CombinedSkillValue(7, MASTERY_MASTER)));
    EXPECT_EQ(labelTape, tape(std::string(), reply(requirementsReply), std::string(), reply(requirementsReply), std::string(),
                              reply(alreadyMasterReply), std::string(), offer(MASTERY_MASTER, SKILL_ARMSMASTER, 5000), std::string()));
}

GAME_TEST(MM8MasteryTeachers, KnightIsSentToBecomeAChampionForGrandmasterSpear) {
    // The Spear Grandmaster names the Champion promotion to a Knight and teaches the same skill once he is a Champion.
    createHero(game, CLASS_MM8_KNIGHT);
    auto &hero = pParty->pCharacters[0];
    hero.setSkillValue(SKILL_SPEAR, CombinedSkillValue(10, MASTERY_MASTER));
    pParty->SetGold(10000, true);
    auto goldTape = tapes.gold();
    auto classTape = charTapes.clazz(0);
    auto spearTape = charTapes.custom(0, [](const Character &character) { return character.getSkillValue(SKILL_SPEAR); });
    auto labelTape = tapes.custom(learnLabel);
    test.startTaping();
    game.tick();
    for (Class classType : {CLASS_MM8_KNIGHT, CLASS_MM8_CHAMPION}) {
        hero.classType = classType; // Stands in for the Champion promotion quest.
        askTeacher(game, "out01.odm", 314);
        pack_test::pressHouseDialogue(game, DIALOGUE_MASTERY_TEACHER_LEARN);
        game.goToGame();
    }
    EXPECT_EQ(goldTape, tape(10000, 2000));
    EXPECT_EQ(classTape, tape(CLASS_MM8_KNIGHT, CLASS_MM8_CHAMPION));
    EXPECT_EQ(spearTape, tape(CombinedSkillValue(10, MASTERY_MASTER), CombinedSkillValue(10, MASTERY_GRANDMASTER)));
    EXPECT_EQ(labelTape, tape(std::string(),
                              localization->format(LSTR_YOU_HAVE_TO_BE_PROMOTED_TO_S_TO_LEARN, localization->className(CLASS_MM8_CHAMPION)),
                              std::string(), offer(MASTERY_GRANDMASTER, SKILL_SPEAR, 8000), std::string()));
}

GAME_TEST(MM8MasteryTeachers, SpearGrandmasterNeedsMasterRankTen) {
    // A Grandmaster teacher refuses a rank 9 Master and a rank 10 Expert, and teaches a rank 10 Master.
    createHero(game, CLASS_MM8_KNIGHT);
    auto &hero = pParty->pCharacters[0];
    hero.classType = CLASS_MM8_CHAMPION; // Stands in for the Champion promotion quest.
    hero.setSkillValue(SKILL_SPEAR, CombinedSkillValue(9, MASTERY_MASTER));
    pParty->SetGold(10000, true);
    auto goldTape = tapes.gold();
    auto spearTape = charTapes.custom(0, [](const Character &character) { return character.getSkillValue(SKILL_SPEAR); });
    auto labelTape = tapes.custom(learnLabel);
    test.startTaping();
    game.tick();
    for (CombinedSkillValue spear : {CombinedSkillValue(9, MASTERY_MASTER), CombinedSkillValue(10, MASTERY_EXPERT),
                                     CombinedSkillValue(10, MASTERY_MASTER)}) {
        hero.setSkillValue(SKILL_SPEAR, spear);
        askTeacher(game, "out01.odm", 314);
        pack_test::pressHouseDialogue(game, DIALOGUE_MASTERY_TEACHER_LEARN);
        game.goToGame();
    }
    EXPECT_EQ(goldTape, tape(10000, 2000));
    EXPECT_EQ(spearTape, tape(CombinedSkillValue(9, MASTERY_MASTER), CombinedSkillValue(10, MASTERY_EXPERT),
                              CombinedSkillValue(10, MASTERY_MASTER), CombinedSkillValue(10, MASTERY_GRANDMASTER)));
    EXPECT_EQ(labelTape, tape(std::string(), reply(requirementsReply), std::string(), reply(requirementsReply), std::string(),
                              offer(MASTERY_GRANDMASTER, SKILL_SPEAR, 8000), std::string()));
}

GAME_TEST(MM8MasteryTeachers, SharedHouseRefusesAClassCeilingBeforeAnUnlearnedSkill) {
    // Of the two teachers in one house, the Alchemy Grandmaster names the Knight's class ceiling although the Knight
    // never learned Alchemy, and the Disarm Traps Expert teaches him.
    createHero(game, CLASS_MM8_KNIGHT);
    auto &hero = pParty->pCharacters[0];
    hero.setSkillValue(SKILL_ALCHEMY, CombinedSkillValue());
    hero.setSkillValue(SKILL_TRAP_DISARM, CombinedSkillValue::novice(4));
    pParty->SetGold(10000, true);
    auto goldTape = tapes.gold();
    auto alchemyTape = charTapes.custom(0, [](const Character &character) { return character.getSkillValue(SKILL_ALCHEMY); });
    auto disarmTape = charTapes.custom(0, [](const Character &character) { return character.getSkillValue(SKILL_TRAP_DISARM); });
    auto labelTape = tapes.custom(learnLabel);
    test.startTaping();
    game.tick();
    for (int topic : {413, 393}) {
        askTeacher(game, "out01.odm", topic);
        pack_test::pressHouseDialogue(game, DIALOGUE_MASTERY_TEACHER_LEARN);
        game.goToGame();
    }
    EXPECT_EQ(goldTape, tape(10000, 9500));
    EXPECT_EQ(alchemyTape, tape(CombinedSkillValue()));
    EXPECT_EQ(disarmTape, tape(CombinedSkillValue::novice(4), CombinedSkillValue(4, MASTERY_EXPERT)));
    EXPECT_EQ(labelTape, tape(std::string(),
                              localization->format(LSTR_THIS_SKILL_LEVEL_CAN_NOT_BE_LEARNED_BY, localization->className(CLASS_MM8_KNIGHT)),
                              std::string(), offer(MASTERY_EXPERT, SKILL_TRAP_DISARM, 500), std::string()));
}

GAME_TEST(MM8MasteryTeachers, MerchantMasterNeedsFiftyPersonality) {
    // The Merchant Master teaches only from 50 base Personality, whatever the Intellect and Endurance.
    checkStatGate(game, test, tapes, charTapes, CLASS_MM8_DARK_ELF, "out03.odm", 376, SKILL_MERCHANT, ATTRIBUTE_PERSONALITY, 5000);
}

GAME_TEST(MM8MasteryTeachers, BodybuildingMasterNeedsFiftyEndurance) {
    // The Bodybuilding Master teaches only from 50 base Endurance, whatever the Intellect and Personality.
    checkStatGate(game, test, tapes, charTapes, CLASS_MM8_KNIGHT, "out05.odm", 382, SKILL_BODYBUILDING, ATTRIBUTE_ENDURANCE, 2500);
}

GAME_TEST(MM8MasteryTeachers, LearningMasterNeedsFiftyIntellect) {
    // The Learning Master teaches only from 50 base Intellect, whatever the Personality and Endurance.
    checkStatGate(game, test, tapes, charTapes, CLASS_MM8_NECROMANCER, "out06.odm", 415, SKILL_LEARNING, ATTRIBUTE_INTELLIGENCE, 5000);
}

GAME_TEST(MM8MasteryTeachers, SwitchingMembersRequotesTheOfferAndTeachesOnlyTheSelectedMember) {
    // An open Merchant Expert offer kept refusing every member selected after it opened, instead of quoting and
    // teaching the selected one.
    createHero(game, CLASS_MM8_KNIGHT);
    pack_test::setOrder(std::array<size_t, 3>{0, 2, 3}, 0);
    ASSERT_EQ(pParty->pCharacters[1].classType, CLASS_MM8_CLERIC);
    ASSERT_EQ(pParty->pCharacters[2].classType, CLASS_MM8_KNIGHT);
    pParty->pCharacters[0].setSkillValue(SKILL_MERCHANT, CombinedSkillValue::novice(4));
    pParty->pCharacters[1].setSkillValue(SKILL_MERCHANT, CombinedSkillValue::novice(4));
    pParty->pCharacters[2].setSkillValue(SKILL_MERCHANT, CombinedSkillValue::novice(3));
    pParty->SetGold(10000, true);
    auto goldTape = tapes.gold();
    auto activeTape = tapes.custom([] { return pParty->activeCharacterIndex(); });
    const auto merchant = [](const Character &character) { return character.getSkillValue(SKILL_MERCHANT); };
    auto heroTape = charTapes.custom(0, merchant);
    auto clericTape = charTapes.custom(1, merchant);
    auto knightTape = charTapes.custom(2, merchant);
    auto labelTape = tapes.custom(learnLabel);
    test.startTaping();
    game.tick();
    askTeacher(game, "out01.odm", 375);
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_3);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_2);
    game.tick();
    pack_test::pressHouseDialogue(game, DIALOGUE_MASTERY_TEACHER_LEARN);
    EXPECT_EQ(goldTape, tape(10000, 8000));
    EXPECT_EQ(activeTape, tape(0, 2, 1));
    EXPECT_EQ(heroTape, tape(CombinedSkillValue::novice(4)));
    EXPECT_EQ(clericTape, tape(CombinedSkillValue::novice(4), CombinedSkillValue(4, MASTERY_EXPERT)));
    EXPECT_EQ(knightTape, tape(CombinedSkillValue::novice(3)));
    EXPECT_EQ(labelTape, tape(std::string(), offer(MASTERY_EXPERT, SKILL_MERCHANT, 2000), reply(requirementsReply),
                              offer(MASTERY_EXPERT, SKILL_MERCHANT, 2000), std::string()));
}

GAME_TEST(MM8MasteryTeachers, SwitchingToAMemberPastTheirClassCeilingShowsTheirRefusal) {
    // Selecting a Cleric under an open Plate Expert offer showed a generic refusal instead of the Cleric's class ceiling.
    createHero(game, CLASS_MM8_KNIGHT);
    pack_test::setOrder(std::array<size_t, 2>{0, 2}, 0);
    ASSERT_EQ(pParty->pCharacters[1].classType, CLASS_MM8_CLERIC);
    for (Character &member : pParty->pCharacters)
        member.setSkillValue(SKILL_PLATE, CombinedSkillValue::novice(4));
    pParty->SetGold(10000, true);
    auto goldTape = tapes.gold();
    const auto plate = [](const Character &character) { return character.getSkillValue(SKILL_PLATE); };
    auto knightTape = charTapes.custom(0, plate);
    auto clericTape = charTapes.custom(1, plate);
    auto labelTape = tapes.custom(learnLabel);
    test.startTaping();
    game.tick();
    askTeacher(game, "out01.odm", 333);
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_2);
    game.tick();
    pack_test::pressHouseDialogue(game, DIALOGUE_MASTERY_TEACHER_LEARN);
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
    game.tick();
    pack_test::pressHouseDialogue(game, DIALOGUE_MASTERY_TEACHER_LEARN);
    EXPECT_EQ(goldTape, tape(10000, 9000));
    EXPECT_EQ(knightTape, tape(CombinedSkillValue::novice(4), CombinedSkillValue(4, MASTERY_EXPERT)));
    EXPECT_EQ(clericTape, tape(CombinedSkillValue::novice(4)));
    EXPECT_EQ(labelTape, tape(std::string(), offer(MASTERY_EXPERT, SKILL_PLATE, 1000),
                              localization->format(LSTR_THIS_SKILL_LEVEL_CAN_NOT_BE_LEARNED_BY, localization->className(CLASS_MM8_CLERIC)),
                              offer(MASTERY_EXPERT, SKILL_PLATE, 1000), std::string()));
}

GAME_TEST(MM8MasteryTeachers, LearnPastAReplacedMemberTeachesNobodyUntilTheOfferIsRequoted) {
    // A Learn that lands after the quoted member left the slot teaches nobody, and the next one teaches the member
    // the offer was requoted for.
    createHero(game, CLASS_MM8_KNIGHT);
    auto goldTape = tapes.gold();
    const auto merchant = [](size_t roster) { return pParty->pCharacters.rosterAt(roster).getSkillValue(SKILL_MERCHANT); };
    auto heroTape = tapes.custom([&] { return merchant(0); });
    auto clericTape = tapes.custom([&] { return merchant(2); });
    auto knightTape = tapes.custom([&] { return merchant(3); });
    auto labelTape = tapes.custom(learnLabel);
    const auto reset = [] {
        pack_test::setOrder(std::array<size_t, 2>{0, 2}, 0);
        for (size_t roster : {0, 2, 3})
            pParty->pCharacters.rosterAt(roster).setSkillValue(SKILL_MERCHANT, CombinedSkillValue::novice(4));
        pParty->SetGold(10000, true);
    };
    reset();
    test.startTaping();
    game.tick();
    // A retained Knight takes the quoted slot, the quoted member moves down a slot, or the quoted member is dismissed.
    for (const auto &order : {std::vector<size_t>{3, 2}, std::vector<size_t>{2, 0}, std::vector<size_t>{2}}) {
        reset();
        askTeacher(game, "out01.odm", 375);
        pack_test::setOrder(order, 0); // Lands between the drawn quote and a Learn already queued for this frame.
        pack_test::pressHouseDialogue(game, DIALOGUE_MASTERY_TEACHER_LEARN);
        EXPECT_EQ(pParty->GetGold(), 10000); // The stale action must refuse before a newly drawn quote can be used.
        for (size_t roster : {0, 2, 3})
            EXPECT_EQ(merchant(roster), CombinedSkillValue::novice(4));
        pack_test::pressHouseDialogue(game, DIALOGUE_MASTERY_TEACHER_LEARN);
        game.goToGame();
    }
    const CombinedSkillValue novice = CombinedSkillValue::novice(4);
    const CombinedSkillValue expert(4, MASTERY_EXPERT);
    EXPECT_EQ(goldTape, tape(10000, 8000, 10000, 8000, 10000, 8000));
    EXPECT_EQ(heroTape, tape(novice));
    EXPECT_EQ(knightTape, tape(novice, expert, novice));
    EXPECT_EQ(clericTape, tape(novice, expert, novice, expert));
    EXPECT_EQ(labelTape, tape(std::string(), offer(MASTERY_EXPERT, SKILL_MERCHANT, 2000), std::string(),
                              offer(MASTERY_EXPERT, SKILL_MERCHANT, 2000), std::string(),
                              offer(MASTERY_EXPERT, SKILL_MERCHANT, 2000), std::string()));
}

GAME_TEST(MM8MasteryTeachers, RequotedOfferRefusesAfterACloseAMovedTeacherOrNewResources) {
    // A Learn for the member an offer was requoted for teaches nobody once the offer was closed, the teacher moved
    // out of the house or the session resources were replaced.
    createHero(game, CLASS_MM8_KNIGHT);
    NPCData &teacher = teacherFor(375);
    const HouseId house = teacher.house;
    auto goldTape = tapes.gold();
    const auto merchant = [](const Character &character) { return character.getSkillValue(SKILL_MERCHANT); };
    auto heroTape = charTapes.custom(0, merchant);
    auto clericTape = charTapes.custom(1, merchant);
    auto labelTape = tapes.custom(learnLabel);
    pack_test::setOrder(std::array<size_t, 2>{0, 2}, 0);
    for (Character &member : pParty->pCharacters)
        member.setSkillValue(SKILL_MERCHANT, CombinedSkillValue::novice(4));
    pParty->SetGold(10000, true);
    test.startTaping();
    game.tick();
    for (int stale = 0; stale < 3; ++stale) {
        SCOPED_TRACE(stale);
        pack_test::setOrder(std::array<size_t, 2>{0, 2}, 0);
        askTeacher(game, "out01.odm", 375);
        game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_2);
        game.tick();
        std::unique_ptr<MM8SessionResourceBundle> previous;
        if (stale == 0) {
            game.goToGame();
            talkToTeacher(game, "out01.odm", 375);
            engine->_messageQueue->addMessageCurrentFrame(UIMSG_SelectHouseNPCDialogueOption,
                std::to_underlying(DIALOGUE_MASTERY_TEACHER_LEARN), 0);
            game.tick();
        } else if (stale == 1) {
            teacher.house = HOUSE_INVALID; // What a MoveNPC event to no house does.
            pack_test::pressHouseDialogue(game, DIALOGUE_MASTERY_TEACHER_LEARN);
        } else {
            previous = replaceSessionResources();
            pack_test::pressHouseDialogue(game, DIALOGUE_MASTERY_TEACHER_LEARN);
        }
        game.goToGame();
        teacher.house = house;
        if (previous)
            engine->_mm8SessionResources = std::move(previous);
    }
    EXPECT_EQ(goldTape, tape(10000));
    EXPECT_EQ(heroTape, tape(CombinedSkillValue::novice(4)));
    EXPECT_EQ(clericTape, tape(CombinedSkillValue::novice(4)));
    EXPECT_EQ(labelTape, tape(std::string(), offer(MASTERY_EXPERT, SKILL_MERCHANT, 2000), std::string(),
                              offer(MASTERY_EXPERT, SKILL_MERCHANT, 2000), reply(requirementsReply), std::string(),
                              offer(MASTERY_EXPERT, SKILL_MERCHANT, 2000), reply(requirementsReply), std::string()));
}
