#include <algorithm>
#include <array>
#include <cstdlib>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ClassPackTestHelpers.h"
#include "MM8MinotaurConsumerTestHelpers.h"
#include "OffscreenCaptureForTest.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Library/Platform/Application/PlatformApplication.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/MM8/MM8Executable.h"
#include "Engine/MM8/MM8MasteryTraining.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/SaveLoad.h"

#include "Engine/Data/HouseEnums.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/Graphics/Indoor.h"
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
#include "Utility/String/Split.h"
#include "Utility/String/Transformations.h"
#include "Library/Serialization/Serialization.h"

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

static bool tryIndoorTeacherHouse(EngineController &game, std::string_view map, HouseId house) {
    game.goToGame();
    Vec3f arrival;
    int yaw = 0;
    if (map == "d24.blv") {
        arrival = {-4458, -1472, -3007}; // Native door225, sector16, above the floor.
        yaw = 180;
    } else if (map == "eleme.blv") {
        arrival = {0, 0, 49}; // Native out01.event505 incoming placement.
        yaw = 90;
    } else if (map == "d17.blv") {
        arrival = {223, -8, 170}; // Native Dragon cave arrival.
        yaw = 191;
    } else {
        throw Exception("No verified native arrival for teacher map {}", map);
    }
    game.teleportTo(pMapTable->GetMapInfo(map), arrival, yaw);
    game.goToGame();
    const auto correct = [&] {
        return current_screen_type == SCREEN_HOUSE && window_SpeakInHouse && window_SpeakInHouse->houseId() == house;
    };
    for (size_t index = 0; index < pIndoor->faces.size(); ++index) {
        const BLVFace face = pIndoor->faces[index];
        if (!face.Clickable() || (face.attributes & FACE_EVENT_IS_HINT) || !engine->_localEventMap.isInteractive(face.eventId) ||
            face.facePlane.normal.xy().length() < 0.5f)
            continue;
        if (!std::ranges::any_of(engine->_localEventMap.function(face.eventId), [house](const EvtInstruction &instruction) {
                return instruction.opcode == EVENT_SpeakInHouse && instruction.data.house_id == house;
            }))
            continue;
        const auto center = face.boundingBox.center();
        const auto normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
        float floor = center.z;
        for (int vertex : face.vertexIds)
            floor = std::min(floor, pIndoor->vertices[vertex].z);
        for (int side : {1, -1}) {
            Vec3f stand(center.x + side * normal.x * 150, center.y + side * normal.y * 150, floor + 1);
            int sector = pIndoor->GetSector(stand);
            int floorFace = -1;
            const float floorZ = GetIndoorFloorZ(stand + Vec3f(0, 0, pParty->radius), &sector, &floorFace);
            if (!sector || floorFace < 0 || floorZ == -30000)
                continue;
            stand.z = floorZ + 1;
            const auto delta = center.xy() - stand.xy();
            const int yaw = std::lround(std::atan2(delta.y, delta.x) * 180 / std::numbers::pi);
            const int aim = std::clamp<int>(std::lround(std::atan2(center.z - stand.z - pParty->eyeLevel, delta.length()) *
                180 / std::numbers::pi), -40, 40);
            for (int pitch : {aim, 0, -20, 20}) {
                game.teleportTo(engine->_currentLoadedMapId, stand, yaw, pitch);
                game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
                game.tick();
                if (correct())
                    return true;
                game.goToGame();
                try {
                    game.pointMouseAtFace(index);
                    game.pressAndReleaseButton(BUTTON_LEFT);
                    game.tick();
                } catch (const Exception &) {
                    // A face can be occluded from one side.
                }
                if (correct())
                    return true;
                game.goToGame();
            }
        }
    }
    return false;
}

static void talkToTeacher(EngineController &game, std::string_view map, int topic) {
    // Enters the house of the NPC that owns the topic and picks that resident.
    NPCData &teacher = teacherFor(topic);
    if (map.ends_with(".blv")) {
        ASSERT_TRUE(tryIndoorTeacherHouse(game, map, teacher.house));
    } else {
        pack_test::enterOutdoorHouse(game, map, teacher.house);
    }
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

static MapId teacherHouseLocation(HouseId house) {
    const Blob text = engine->resources()->eventsData("2devents.txt");
    for (std::string_view line : split(text.str()).by("\r\n").drop(2).skip("")) {
        const std::array<std::string_view, 24> fields = split(line).by('\t').resize(24, "");
        if (fromString<int>(fields[0]) == std::to_underlying(house))
            return static_cast<MapId>(fromString<int>(trim(fields[3]))); // Native building location, not its exit-map column.
    }
    throw Exception("Native teacher house has no building location");
}

static std::array<int, 3> nativeTeacherFees(int skill) {
    // Fee families are pinned against the original instruction immediates.
    if (skill < 8 || skill == 25 || skill == 35 || skill == 38)
        return {2000, 5000, 8000};
    if (skill <= 11)
        return {1000, 3000, 7000};
    if (skill <= 23)
        return {1000, 4000, 8000};
    if (skill == 30)
        return {500, 5000, 8000};
    return {500, 2500, 6000};
}

static std::vector<uint64_t> teacherOwnerState(const Character &body) {
    std::vector<uint64_t> result = {static_cast<uint64_t>(body.classType), body.experience,
        static_cast<uint64_t>(body.uLevel), static_cast<uint64_t>(body.uSkillPoints)};
    for (int native = 0; native < 39; ++native)
        result.push_back(body.getSkillValue(*mm8::engineSkill(native)).joined());
    const auto packBits = [&](const auto &bits) {
        uint64_t word = 0;
        int shift = 0;
        for (auto index : bits.indices()) {
            word |= static_cast<uint64_t>(bits[index]) << shift;
            if (++shift == 64) {
                result.push_back(word);
                word = 0;
                shift = 0;
            }
        }
        if (shift)
            result.push_back(word);
    };
    packBits(body.bHaveSpell);
    packBits(body.mm8KnownSpells);
    packBits(body._achievedAwardsBits);
    packBits(body._characterEventBits);
    return result;
}

static std::vector<std::vector<uint64_t>> teacherRetainedState() {
    std::vector<std::vector<uint64_t>> result;
    for (size_t owner = 0; owner < 50; ++owner)
        result.push_back(teacherOwnerState(pParty->pCharacters.rosterAt(owner)));
    return result;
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

GAME_TEST(MM8MasteryTeachers, LegacyArchitectTrainingTraitGrantsNoAlchemyPermission) {
    // A legacy Architect training trait leaves the Alchemy Grandmaster refusing a Knight, and the trait stays as saved.
    for (bool trait : {false, true}) {
        SCOPED_TRACE(trait);
        test.prepareForNextTest();
        createHero(game, CLASS_MM8_KNIGHT);
        auto &hero = pParty->pCharacters[0];
        hero.architectAlchemyTraining = trait; // Legacy MM7 save state that MM8 profiles preserve.
        hero.setSkillValue(SKILL_ALCHEMY, CombinedSkillValue());
        pParty->SetGold(10000, true);
        auto goldTape = tapes.gold();
        auto alchemyTape = charTapes.custom(0, [](const Character &character) { return character.getSkillValue(SKILL_ALCHEMY); });
        auto traitTape = charTapes.custom(0, [](const Character &character) { return character.architectAlchemyTraining; });
        auto labelTape = tapes.custom(learnLabel);
        test.startTaping();
        game.tick(); // Record the initial state.
        askTeacher(game, "out01.odm", 413);
        pack_test::pressHouseDialogue(game, DIALOGUE_MASTERY_TEACHER_LEARN);
        game.goToGame();
        test.stopTaping();
        EXPECT_EQ(goldTape, tape(10000));
        EXPECT_EQ(alchemyTape, tape(CombinedSkillValue()));
        EXPECT_EQ(traitTape, tape(trait));
        EXPECT_EQ(labelTape, tape(std::string(),
                                  localization->format(LSTR_THIS_SKILL_LEVEL_CAN_NOT_BE_LEARNED_BY, localization->className(CLASS_MM8_KNIGHT)),
                                  std::string()));
    }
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

GAME_TEST(MM8MasteryTeachers, EveryAuthoredTeacherEnforcesPrerequisitesAndSettlesExactlyOnceWithoutMembership) {
    ASSERT_NO_FATAL_FAILURE(createHero(game, CLASS_MM8_KNIGHT));
    const bool damage = engine->config->debug.NoDamage.value();
    ScopeGuard restoreDamage([&] { engine->config->debug.NoDamage.setValue(damage); });
    engine->config->debug.NoDamage.setValue(true); // Late-map damage protection fixture.
    ::testing::Test::RecordProperty("initialized_games", 1);
    std::map<HouseId, std::set<std::string>> doors;
    for (MapId map : pMapTable->pInfos.indices()) {
        const auto &file = pMapTable->pInfos[map].fileName;
        if (!file.ends_with(".odm") && !file.ends_with(".blv"))
            continue;
        auto events = EvtProgram::load(engine->resources()->eventsData(file.substr(0, file.size() - 4) + ".evt"), GameTitle::MM8);
        for (auto trigger : events.enumerateTriggers(EVENT_SpeakInHouse))
            doors[events.instruction(trigger.eventId, trigger.eventStep).data.house_id].insert(file);
    }
    struct Route {
        int event;
        std::string map;
    };
    std::vector<Route> routes;
    std::set<int> owned;
    const auto &rules = mm8::masteryTrainingRules();
    for (const auto &npc : pNPCStats->pNPCData) {
        for (unsigned event : topics(npc)) {
            if (!mm8::decodeMasteryTrainingTopic(rules, event))
                continue;
            ASSERT_TRUE(owned.insert(event).second);
            ASSERT_FALSE(doors[npc.house].empty());
            const auto &map = pMapTable->pInfos[teacherHouseLocation(npc.house)].fileName;
            ASSERT_TRUE(doors[npc.house].contains(map));
            routes.push_back({static_cast<int>(event), map});
        }
    }
    ASSERT_EQ(owned.size(), 105);
    ASSERT_EQ(routes.size(), 105);
    for (int event = 300; event <= 416; ++event)
        EXPECT_EQ(owned.contains(event), mm8::decodeMasteryTrainingTopic(rules, event).has_value());
    std::ranges::sort(routes, {}, &Route::map);
    auto &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    hero._stats.fill(50);
    hero._statBonuses.fill(0);
    hero._achievedAwardsBits.reset();
    hero._characterEventBits.reset();
    hero.conditions.resetAll();
    hero.mm8ClassForm.reset();
    const auto &exe = mm8::executable();
    constexpr std::array<int, 3> minimumRanks = {4, 7, 10};
    auto owners = tapes.custom(teacherRetainedState);
    auto purse = tapes.gold();
    auto clock = tapes.time();
    auto quests = tapes.custom([] { return pParty->_questBits; });
    auto label = tapes.custom(learnLabel);
    std::vector<decltype(teacherRetainedState())> expectedOwners;
    std::vector<int> expectedGold;
    std::vector<Time> expectedTime;
    std::vector<decltype(pParty->_questBits)> expectedQuests;
    std::vector<std::string> expectedLabels;
    const auto append = [](auto &values, const auto &value) {
        if (values.empty() || values.back() != value)
            values.push_back(value);
    };
    int paid = 0;
    int refused = 0;
    for (const Route &route : routes) {
        SCOPED_TRACE(route.event);
        const auto topic = *mm8::decodeMasteryTrainingTopic(rules, route.event);
        const int mastery = std::to_underlying(topic.mastery);
        const int rank = minimumRanks[mastery - 2];
        const int fee = nativeTeacherFees(topic.nativeSkill)[mastery - 2];
        int allowed = -1;
        int forbidden = -1;
        for (int cls = 0; cls < 16; ++cls) {
            const int cap = exe.u8(0x4FFD24 + cls * 39 + topic.nativeSkill);
            if (cap >= mastery && allowed < 0)
                allowed = cls;
            if (cap < mastery && forbidden < 0)
                forbidden = cls;
        }
        ASSERT_GE(allowed, 0);
        const auto previous = static_cast<Mastery>(mastery - 1);
        // Unlearned, low rank, skipped mastery, poor, exact, repeat and class/promotion refusal.
        for (int scenario = 0; scenario < 7; ++scenario) {
            if ((scenario == 2 && mastery == 2) || (scenario == 6 && forbidden < 0))
                continue;
            SCOPED_TRACE(scenario);
            game.goToGame();
            hero.classType = *mm8::engineClass(scenario == 6 ? forbidden : allowed);
            hero.conditions.resetAll();
            pParty->setActiveCharacterIndex(0);
            hero.health = hero.GetMaxHealth();
            hero.mana = hero.GetMaxMana();
            hero.timeToRecovery = Duration();
            CombinedSkillValue value(rank, previous);
            if (scenario == 0)
                value = CombinedSkillValue::none();
            if (scenario == 1)
                value = CombinedSkillValue(rank - 1, previous);
            if (scenario == 2)
                value = CombinedSkillValue(rank, static_cast<Mastery>(mastery - 2));
            if (scenario == 5)
                value = CombinedSkillValue(rank, topic.mastery);
            hero.setSkillValue(topic.skill, value);
            if (topic.nativeSkill >= 21 && topic.nativeSkill <= 23)
                hero.setSpellKnown(*mm8::engineSpell(100 + (topic.nativeSkill - 21) * 11 + mastery - 1), false);
            const int gold = scenario == 3 ? fee - 1 : fee;
            pParty->SetGold(gold, true);
            if (route.map == "d24.blv")
                pParty->_questBits.set(static_cast<QuestBit>(23)); // The drained lair is open.
            autoSave(); // Preserve production parking before each explicit map placement.
            ASSERT_NO_FATAL_FAILURE(askTeacher(game, route.map, route.event));
            const bool success = scenario == 4;
            auto initial = teacherRetainedState();
            auto final = initial;
            if (success) {
                Character changed = hero;
                changed.setSkillValue(topic.skill, CombinedSkillValue(rank, topic.mastery));
                if (topic.nativeSkill >= 21 && topic.nativeSkill <= 23)
                    changed.setSpellKnown(*mm8::engineSpell(100 + (topic.nativeSkill - 21) * 11 + mastery - 1));
                final[0] = teacherOwnerState(changed);
            }
            std::string expected;
            if (scenario == 0)
                expected = reply(unlearnedReply);
            if (scenario == 1 || scenario == 2)
                expected = reply(requirementsReply);
            if (scenario == 3)
                expected = reply(poorReply);
            if (scenario == 4)
                expected = offer(topic.mastery, topic.skill, fee);
            if (scenario == 5)
                expected = reply(128 + mastery - 2);
            if (scenario == 6) {
                const int promoted = forbidden / 2 * 2 + 1;
                if (exe.u8(0x4FFD24 + promoted * 39 + topic.nativeSkill) >= mastery)
                    expected = localization->format(LSTR_YOU_HAVE_TO_BE_PROMOTED_TO_S_TO_LEARN,
                        localization->className(*mm8::engineClass(promoted)));
                else
                    expected = localization->format(LSTR_THIS_SKILL_LEVEL_CAN_NOT_BE_LEARNED_BY, localization->className(hero.classType));
            }
            append(expectedOwners, initial);
            append(expectedGold, gold);
            append(expectedTime, pParty->GetPlayingTime());
            append(expectedQuests, pParty->_questBits);
            append(expectedLabels, expected);
            if (success) {
                append(expectedOwners, final);
                append(expectedGold, 0);
                append(expectedLabels, std::string());
            }
            test.startTaping();
            game.tick();
            ASSERT_NO_FATAL_FAILURE(pack_test::pressHouseDialogue(game, DIALOGUE_MASTERY_TEACHER_LEARN));
            test.stopTaping();
            if (success)
                ++paid;
            else
                ++refused;
        }
    }
    EXPECT_EQ(std::vector(owners.begin(), owners.end()), expectedOwners);
    EXPECT_EQ(std::vector(purse.begin(), purse.end()), expectedGold);
    EXPECT_EQ(std::vector(clock.begin(), clock.end()), expectedTime);
    EXPECT_EQ(std::vector(quests.begin(), quests.end()), expectedQuests);
    EXPECT_EQ(std::vector(label.begin(), label.end()), expectedLabels);
    EXPECT_EQ(paid, 105);
    EXPECT_EQ(refused, 595);
    ::testing::Test::RecordProperty("native_paid_teacher_routes", paid);
    ::testing::Test::RecordProperty("native_refused_teacher_routes", refused);
}

GAME_TEST(MM8MasteryTeachers, DISABLED_CaptureNativeTeacherOffer) {
    const char *path = std::getenv("MM8_SYSTEMS_CAPTURE_PATH");
    ASSERT_NE(path, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(path));
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    ASSERT_FALSE(application->window()->isVisible());
    ASSERT_NO_FATAL_FAILURE(createHero(game, CLASS_MM8_KNIGHT));
    pParty->pCharacters[0].setSkillValue(SKILL_MERCHANT, CombinedSkillValue::novice(4));
    pParty->SetGold(2000, true);
    ASSERT_NO_FATAL_FAILURE(askTeacher(game, "out01.odm", 375));
    ASSERT_EQ(learnLabel(), offer(MASTERY_EXPERT, SKILL_MERCHANT, 2000));
    writeOffscreenCapture(path, drawOffscreenGameFrame(game, true));
}

GAME_TEST(MM8MasteryTeachers, DrainedLairQuestFlagGatesEveryNativeTeacherDoorWithoutChargingOrTeaching) {
    ASSERT_NO_FATAL_FAILURE(createHero(game, CLASS_MM8_KNIGHT));
    const bool damage = engine->config->debug.NoDamage.value();
    ScopeGuard restoreDamage([&] { engine->config->debug.NoDamage.setValue(damage); });
    engine->config->debug.NoDamage.setValue(true);
    ::testing::Test::RecordProperty("initialized_games", 1);
    std::set<HouseId> houses;
    for (const auto &npc : pNPCStats->pNPCData)
        if (std::ranges::any_of(topics(npc), [](unsigned event) {
                return mm8::decodeMasteryTrainingTopic(mm8::masteryTrainingRules(), event).has_value();
            }) && pMapTable->pInfos[teacherHouseLocation(npc.house)].fileName == "d24.blv")
            houses.insert(npc.house);
    ASSERT_EQ(houses.size(), 5);
    for (HouseId house : houses) {
        SCOPED_TRACE(std::to_underlying(house));
        game.goToGame();
        pParty->_questBits.reset(static_cast<QuestBit>(23));
        autoSave();
        auto owners = tapes.custom(teacherRetainedState);
        auto gold = tapes.gold();
        auto entered = tapes.custom([house] {
            return current_screen_type == SCREEN_HOUSE && window_SpeakInHouse && window_SpeakInHouse->houseId() == house;
        });
        test.startTaping();
        const bool opened = tryIndoorTeacherHouse(game, "d24.blv", house);
        test.stopTaping();
        EXPECT_FALSE(opened);
        EXPECT_EQ(entered, tape(false));
        EXPECT_EQ(owners.size(), 1);
        EXPECT_EQ(gold.size(), 1);
    }
}

GAME_TEST(MM8MasteryTeachers, EnhancedMinotaurTrainsEverySchoolRankAndNeedsTheLordOnlyForGrandmaster) {
    // An enhanced Minotaur trains Self magic and its chosen school to Master and is sent to its Lord for Grandmaster.
    // The Lord learns and trains all four ranks again. The other of Light and Dark refuses every step on both forms.
    if (!mm8::mods::enhancedMinotaurEnabled(GameTitle::MM8)) {
        EXPECT_FALSE(engine->_mm8SessionResources->view().enhancedMinotaurDefaultPath);
        GTEST_SKIP() << "Requires ENROTH_MM8_ENHANCED_MINOTAUR=1 at startup";
    }
    const auto topicFor = [](Skill skill, Mastery mastery) {
        for (int event = 300; event <= 416; ++event) {
            const auto topic = mm8::decodeMasteryTrainingTopic(mm8::masteryTrainingRules(), event);
            if (topic && topic->skill == skill && topic->mastery == mastery)
                return event;
        }
        throw Exception("No native teacher topic for skill {}", std::to_underlying(skill));
    };
    for (mm8::EnhancedMinotaurPath path : minotaur_consumer_test::paths) {
        SCOPED_TRACE(std::to_underlying(path));
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(minotaur_consumer_test::create(game, path));
        const Skill chosen = minotaur_consumer_test::pathSkill(path);
        const std::array<Skill, 5> schools = {SKILL_SPIRIT, SKILL_MIND, SKILL_BODY, chosen, chosen == SKILL_LIGHT ? SKILL_DARK : SKILL_LIGHT};
        constexpr size_t opposite = 4;
        const auto lord = mm8::enhancedMinotaurClass(path, true);
        const std::string lordName = engine->_mm8SessionResources->view().classForms->resolve(lord.nativeShadow, lord.form).rules.name;
        std::array<CombinedSkillValue, 5> learned;
        learned.fill(CombinedSkillValue::novice(4));
        learned[opposite] = CombinedSkillValue::none();
        for (size_t school = 0; school < schools.size(); ++school)
            pParty->pCharacters[0].setSkillValue(schools[school], learned[school]);
        int gold = 200000;
        pParty->SetGold(gold, true);
        auto identityTape = tapes.custom([] { return mm8::characterClassIdentity(pParty->pCharacters[0]); });
        auto goldTape = tapes.gold();
        auto labelTape = tapes.custom(learnLabel);
        auto skillTape = tapes.custom([schools] {
            std::array<CombinedSkillValue, 5> result;
            for (size_t school = 0; school < schools.size(); ++school)
                result[school] = pParty->pCharacters[0].getSkillValue(schools[school]);
            return result;
        });
        std::vector<int> expectedGold = {gold};
        std::vector<std::string> expectedLabels = {std::string()};
        std::vector<std::array<CombinedSkillValue, 5>> expectedSkills = {learned};
        const auto append = [](auto &values, const auto &value) {
            if (values.back() != value)
                values.push_back(value);
        };
        const auto setRank = [&](size_t school, CombinedSkillValue value) {
            pParty->pCharacters[0].setSkillValue(schools[school], value);
            learned[school] = value;
            append(expectedSkills, learned);
        };
        const auto ask = [&](size_t school, Mastery mastery, const std::string &label) {
            const int event = topicFor(schools[school], mastery);
            const std::string map = pMapTable->pInfos[teacherHouseLocation(teacherFor(event).house)].fileName;
            if (map == "d24.blv")
                pParty->_questBits.set(static_cast<QuestBit>(23)); // The drained lair is open.
            autoSave();
            askTeacher(game, map, event);
            pack_test::pressHouseDialogue(game, DIALOGUE_MASTERY_TEACHER_LEARN);
            game.goToGame();
            append(expectedLabels, label);
            append(expectedLabels, std::string());
        };
        const auto teach = [&](size_t school, Mastery mastery) {
            const int fee = nativeTeacherFees(*mm8::nativeSkill(schools[school]))[std::to_underlying(mastery) - 2];
            ask(school, mastery, offer(mastery, schools[school], fee));
            learned[school] = CombinedSkillValue(learned[school].level(), mastery);
            append(expectedSkills, learned);
            gold -= fee;
            append(expectedGold, gold);
        };
        const auto refuse = [&](size_t school, Mastery mastery) {
            ask(school, mastery, localization->format(LSTR_THIS_SKILL_LEVEL_CAN_NOT_BE_LEARNED_BY, localization->className(pParty->pCharacters[0])));
        };
        const auto openGuildSkills = [&](size_t school) {
            enterGuild(game, minotaur_consumer_test::guildMap(schools[school]), minotaur_consumer_test::guildHouse(schools[school]));
            pressGuildOption(game, DIALOGUE_LEARN_SKILLS);
        };
        test.startTaping();
        game.tick(); // Record the initial state.
        for (size_t school = 0; school < opposite; ++school) {
            teach(school, MASTERY_EXPERT);
            setRank(school, CombinedSkillValue(7, MASTERY_EXPERT));
            teach(school, MASTERY_MASTER);
            setRank(school, CombinedSkillValue(10, MASTERY_MASTER));
            ask(school, MASTERY_GRANDMASTER, localization->format(LSTR_YOU_HAVE_TO_BE_PROMOTED_TO_S_TO_LEARN, lordName));
        }
        for (Mastery mastery : {MASTERY_EXPERT, MASTERY_MASTER, MASTERY_GRANDMASTER})
            refuse(opposite, mastery);
        ASSERT_NO_FATAL_FAILURE(minotaur_consumer_test::promoteFixture(game, path));
        learned.fill(CombinedSkillValue::none());
        for (size_t school = 0; school < schools.size(); ++school)
            pParty->pCharacters[0].setSkillValue(schools[school], learned[school]); // The Lord starts every school unlearned.
        append(expectedSkills, learned);
        for (size_t school = 0; school < opposite; ++school) {
            openGuildSkills(school);
            const DialogueId option = minotaur_consumer_test::learnOption(schools[school]);
            ASSERT_TRUE(minotaur_consumer_test::hasOption(option));
            const int fee = PriceCalculator::skillLearningCostForPlayer(&pParty->pCharacters[0],
                houseTable[minotaur_consumer_test::guildHouse(schools[school])]);
            pressGuildOption(game, option);
            game.goToGame();
            learned[school] = CombinedSkillValue::novice();
            append(expectedSkills, learned);
            gold -= fee;
            append(expectedGold, gold);
            setRank(school, CombinedSkillValue::novice(4));
            teach(school, MASTERY_EXPERT);
            setRank(school, CombinedSkillValue(7, MASTERY_EXPERT));
            teach(school, MASTERY_MASTER);
            setRank(school, CombinedSkillValue(10, MASTERY_MASTER));
            teach(school, MASTERY_GRANDMASTER);
        }
        openGuildSkills(opposite);
        EXPECT_FALSE(minotaur_consumer_test::hasOption(minotaur_consumer_test::learnOption(schools[opposite])));
        game.goToGame();
        for (Mastery mastery : {MASTERY_EXPERT, MASTERY_MASTER, MASTERY_GRANDMASTER})
            refuse(opposite, mastery);
        test.stopTaping();
        EXPECT_EQ(identityTape, tape(mm8::enhancedMinotaurClass(path, false), lord));
        EXPECT_EQ(std::vector(goldTape.begin(), goldTape.end()), expectedGold);
        EXPECT_EQ(std::vector(labelTape.begin(), labelTape.end()), expectedLabels);
        EXPECT_EQ(std::vector(skillTape.begin(), skillTape.end()), expectedSkills);
    }
}
