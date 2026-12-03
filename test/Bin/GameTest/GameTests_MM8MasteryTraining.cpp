#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <string>
#include <utility>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8MasteryTraining.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Snapshots/MM8CharacterRecord.h"
#include "Engine/Snapshots/MM8CharacterSnapshot.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/NPCTopics.h"
#include "GUI/UI/UIDialogue.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UIGame.h"

#include "Utility/Exception.h"

static void createHero(EngineController &game) {
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (int i = 0; i < 30 && pParty->pCharacters[0].classType != CLASS_MM8_NECROMANCER; ++i) {
        game.pressGuiButton("PartyCreation_FaceNext");
        game.tick();
    }
    ASSERT_EQ(pParty->pCharacters[0].classType, CLASS_MM8_NECROMANCER);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_A);
    game.tick();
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
    game.goToGame(); // Close the ordinary introductory dialogue if it has appeared.
}

static std::array<unsigned int, 6> events(const NPCData &npc) {
    return {npc.dialogue_1_evt_id, npc.dialogue_2_evt_id, npc.dialogue_3_evt_id,
            npc.dialogue_4_evt_id, npc.dialogue_5_evt_id, npc.dialogue_6_evt_id};
}

static int teacher(int event) {
    for (size_t i = 1; i < pNPCStats->pNPCData.size(); ++i)
        if (std::ranges::contains(events(pNPCStats->pNPCData[i]), event))
            return static_cast<int>(i);
    throw Exception("The owned NPC table has no teacher for native topic {}", event);
}

static void pressTopic(EngineController &game, DialogueId topic) {
    ASSERT_NE(pDialogueWindow, nullptr);
    std::string id;
    for (const GUIButton *button : pDialogueWindow->vButtons)
        if ((button->msg == UIMSG_SelectNPCDialogueOption || button->msg == UIMSG_SelectHouseNPCDialogueOption) &&
            button->msg_param == std::to_underlying(topic))
            id = button->id;
    ASSERT_FALSE(id.empty());
    game.pressGuiButton(id);
    game.tick();
}

static void openTopic(EngineController &game, int npcId, int event) {
    const auto fields = events(pNPCStats->pNPCData[npcId]);
    const auto found = std::ranges::find(fields, event);
    ASSERT_NE(found, fields.end());
    pressTopic(game, static_cast<DialogueId>(std::to_underlying(DIALOGUE_SCRIPTED_LINE_1) + (found - fields.begin())));
    ASSERT_NE(pDialogueWindow, nullptr);
}

static void authoredFireTeacher(EngineController &game) {
    // This is the actual placed NPC, house, map EVT and door, with no NPC/geometry or route substitution.
    const int npcId = teacher(336);
    const HouseId house = pNPCStats->pNPCData[npcId].house;
    game.teleportTo(pMapTable->GetMapInfo("out02.odm"), Vec3f(0, 0, 1000), 0);
    game.tick();
    game.goToGame();
    int event = -1;
    // Hint-only entries can contain an unreachable SpeakInHouse after Exit. Use a real interactive entry.
    for (auto trigger : engine->_localEventMap.enumerateTriggers(EVENT_SpeakInHouse))
        if (engine->_localEventMap.isInteractive(trigger.eventId) &&
            engine->_localEventMap.instruction(trigger.eventId, trigger.eventStep).data.house_id == house)
            event = trigger.eventId;
    ASSERT_GE(event, 0);
    bool entered = false;
    const auto correctHouse = [&] {
        return current_screen_type == SCREEN_HOUSE && window_SpeakInHouse && window_SpeakInHouse->houseId() == house;
    };
    for (size_t faceId = 0; faceId < pOutdoor->faces.size() && !entered; ++faceId) {
        const BLVFace face = pOutdoor->faces[faceId];
        if (face.eventId != event || !face.Clickable() || (face.attributes & FACE_EVENT_IS_HINT) || face.facePlane.normal.xy().length() < 0.5f)
            continue;
        const Vec3f center = face.boundingBox.center();
        const Vec2f normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
        for (int side : {1, -1}) {
            const Vec3f stand(center.x + side * normal.x * 180, center.y + side * normal.y * 180, face.boundingBox.z1 + 1);
            const Vec2f delta = center.xy() - stand.xy();
            const int yaw = std::lround(std::atan2(delta.y, delta.x) * 180 / std::numbers::pi);
            const int aimedPitch = std::clamp<int>(std::lround(std::atan2(center.z - stand.z - pParty->eyeLevel, delta.length()) * 180 / std::numbers::pi), -40, 40);
            for (int pitch : {aimedPitch, 0, -20, 20}) {
                game.teleportTo(engine->_currentLoadedMapId, stand, yaw, pitch);
                game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
                game.tick();
                if (correctHouse()) {
                    entered = true;
                    break;
                }
                if (current_screen_type != SCREEN_GAME)
                    game.goToGame();
                try {
                    game.pointMouseAtFace(faceId);
                    game.pressAndReleaseButton(BUTTON_LEFT);
                    game.tick();
                } catch (const Exception &) {
                    // A face center can be occluded from one side. Try another bounded real-input approach.
                }
                if (correctHouse()) {
                    entered = true;
                    break;
                }
                if (current_screen_type != SCREEN_GAME)
                    game.goToGame();
            }
            if (entered)
                break;
        }
    }
    ASSERT_TRUE(entered) << "No clickable authored teacher face opened native house " << std::to_underlying(house);
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    ASSERT_NE(window_SpeakInHouse, nullptr);
    ASSERT_EQ(window_SpeakInHouse->houseId(), house);
    if (currentHouseNpc < 0) {
        auto npc = std::ranges::find(houseNpcs, &pNPCStats->pNPCData[npcId], &HouseNpcDesc::npc);
        ASSERT_NE(npc, houseNpcs.end());
        game.pressGuiButton(fmt::format("House_Npc{}", npc - houseNpcs.begin()));
        game.tick();
    }
    ASSERT_EQ(houseNpcs.at(currentHouseNpc).npc, &pNPCStats->pNPCData[npcId]);
    openTopic(game, npcId, 336);
    ASSERT_EQ(window_SpeakInHouse->currentDialogue(), DIALOGUE_OTHER);
}

static void fixtureTeacher(EngineController &game, int npcId, int event) {
    // Surface fixture only: bind an existing friendly actor to the authored teacher NPC. Its NPC data, topic,
    // native rule decoder, rendered confirmation and transaction are unchanged. No house/travel parity claim.
    auto actor = std::ranges::find_if(pActors, [](const Actor &candidate) {
        return candidate.monsterInfo.hostilityType == HOSTILITY_FRIENDLY && candidate.aiState == Standing;
    });
    ASSERT_NE(actor, pActors.end());
    actor->npcId = npcId;
    game.teleportTo(engine->_currentLoadedMapId, actor->pos - Vec3f(180, 0, 0), 0);
    game.pointMouseAtActor(actor->id);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_NPC_DIALOGUE);
    ASSERT_EQ(speakingNpcId, npcId);
    openTopic(game, npcId, event);
    ASSERT_EQ(static_cast<GUIWindow_Dialogue *>(pDialogueWindow.get())->displayedDialogueType(), DIALOGUE_MASTERY_TEACHER_OFFER);
}

GAME_TEST(MM8MasteryTraining, AuthoredFireExpertChargesOnceWithoutTimeOrSkillPoints) {
    createHero(game);
    pParty->activeCharacter().setSkillValue(SKILL_FIRE, CombinedSkillValue::novice(4));
    pParty->SetGold(10000, true);
    authoredFireTeacher(game);
    const auto beforeTime = pParty->GetPlayingTime();
    const auto points = pParty->activeCharacter().uSkillPoints;
    const auto experience = pParty->activeCharacter().experience;
    const int fee = mm8::masteryTrainingRules().fees[12][0];
    pressTopic(game, DIALOGUE_MASTERY_TEACHER_LEARN);
    EXPECT_EQ(pParty->activeCharacter().getSkillValue(SKILL_FIRE), CombinedSkillValue(4, MASTERY_EXPERT));
    EXPECT_EQ(pParty->uNumGold, 10000 - fee);
    EXPECT_EQ(pParty->GetPlayingTime(), beforeTime);
    EXPECT_EQ(pParty->activeCharacter().uSkillPoints, points);
    EXPECT_EQ(pParty->activeCharacter().experience, experience);
    EXPECT_FALSE(completeMM8MasteryTraining(&pNPCStats->pNPCData[teacher(336)]));
    EXPECT_EQ(pParty->uNumGold, 10000 - fee);
}

GAME_TEST(MM8MasteryTraining, RacialPurchasesUnlockOnlyTheirNativeSpellAndRoundTrip) {
    createHero(game);
    for (int school = 0; school < 3; ++school) {
        // Fixture progression supplies a promoted native class with the native racial skill, not a new class.
        pParty->activeCharacter().classType = *mm8::engineClass(11 + school * 2);
        const Skill skill = *mm8::engineSkill(21 + school);
        pParty->activeCharacter().setSkillValue(skill, CombinedSkillValue::novice(10));
        pParty->activeCharacter().setSpellKnown(*mm8::engineSpell(100 + school * 11), true);
        for (int mastery = 2; mastery <= 4; ++mastery) {
            const int event = 300 + (21 + school) * 3 + mastery - 2;
            const auto spell = *mm8::engineSpell(100 + school * 11 + mastery - 1);
            ASSERT_FALSE(pParty->activeCharacter().knowsSpell(spell));
            pParty->SetGold(10000, true);
            fixtureTeacher(game, teacher(event), event);
            const auto beforeTime = pParty->GetPlayingTime();
            const auto points = pParty->activeCharacter().uSkillPoints;
            pressTopic(game, DIALOGUE_MASTERY_TEACHER_LEARN);
            EXPECT_EQ(pParty->activeCharacter().getSkillValue(skill), CombinedSkillValue(10, static_cast<Mastery>(mastery)));
            EXPECT_TRUE(pParty->activeCharacter().knowsSpell(spell));
            EXPECT_EQ(pParty->uNumGold, 10000 - mm8::masteryTrainingRules().fees[21 + school][mastery - 2]);
            EXPECT_EQ(pParty->GetPlayingTime(), beforeTime);
            EXPECT_EQ(pParty->activeCharacter().uSkillPoints, points);
            MM8CharacterRecord raw;
            captureMM8CharacterProgression(pParty->activeCharacter(), raw, &raw);
            EXPECT_TRUE(raw.knowsSpell(spell));
            Character restored;
            applyMM8CharacterProgression(raw, &restored);
            EXPECT_EQ(restored.getSkillValue(skill), pParty->activeCharacter().getSkillValue(skill));
            EXPECT_TRUE(restored.knowsSpell(spell));
            game.goToGame();
        }
    }
}

GAME_TEST(MM8MasteryTraining, CurrentGoldRequirementsTopicAndSessionAreRechecked) {
    createHero(game);
    const int npcId = teacher(336);
    for (int failure = 0; failure < 6; ++failure) {
        pParty->activeCharacter().setSkillValue(SKILL_FIRE, CombinedSkillValue::novice(4));
        pParty->SetGold(10000, true);
        fixtureTeacher(game, npcId, 336);
        auto &npc = pNPCStats->pNPCData[npcId];
        const auto oldEvent = npc.dialogue_1_evt_id;
        if (failure == 0)
            pParty->uNumGold = 0;
        else if (failure == 1)
            pParty->activeCharacter().setSkillValue(SKILL_FIRE, CombinedSkillValue::novice(3));
        else if (failure == 2)
            npc.dialogue_1_evt_id = 0;
        else if (failure == 3)
            cancelMM8MasteryTrainingOffer(); // Simulate a queued confirmation after the closing/speaker hook.
        else if (failure == 4)
            pParty->pCharacters.setActiveRosterIds(std::array<size_t, 1>{2}); // Same occupied slot, different retained identity.
        else
            clearMM8SessionBacking(); // Simulate a load/new-session epoch without a pointer-address change.
        const auto before = pParty->activeCharacter().getSkillValue(SKILL_FIRE);
        const int gold = pParty->uNumGold;
        pressTopic(game, DIALOGUE_MASTERY_TEACHER_LEARN);
        EXPECT_EQ(pParty->activeCharacter().getSkillValue(SKILL_FIRE), before);
        EXPECT_EQ(pParty->uNumGold, gold);
        npc.dialogue_1_evt_id = oldEvent;
        if (failure == 4) {
            // The refused frame drew a fresh quote for the Cleric now in the slot, and Clerics never learn Fire.
            ASSERT_EQ(pParty->activeCharacter().classType, CLASS_MM8_CLERIC);
            const auto learn = std::ranges::find(pDialogueWindow->vButtons, static_cast<unsigned int>(DIALOGUE_MASTERY_TEACHER_LEARN), &GUIButton::msg_param);
            ASSERT_NE(learn, pDialogueWindow->vButtons.end());
            EXPECT_EQ((*learn)->label, localization->format(LSTR_THIS_SKILL_LEVEL_CAN_NOT_BE_LEARNED_BY, localization->className(CLASS_MM8_CLERIC)));
            pressTopic(game, DIALOGUE_MASTERY_TEACHER_LEARN);
            EXPECT_EQ(pParty->activeCharacter().getSkillValue(SKILL_FIRE), before);
            EXPECT_EQ(pParty->uNumGold, gold);
            pParty->pCharacters.setActiveRosterIds(std::array<size_t, 1>{0});
        }
        game.goToGame();
        // Actual stale payload dispatch after close must refuse before street casts or house resident indexing.
        const auto after = pParty->activeCharacter().getSkillValue(SKILL_FIRE);
        engine->_messageQueue->addMessageCurrentFrame(UIMSG_SelectNPCDialogueOption,
            std::to_underlying(DIALOGUE_MASTERY_TEACHER_LEARN), 0);
        engine->_messageQueue->addMessageCurrentFrame(UIMSG_SelectHouseNPCDialogueOption,
            std::to_underlying(DIALOGUE_MASTERY_TEACHER_LEARN), 0);
        game.tick();
        EXPECT_EQ(current_screen_type, SCREEN_GAME);
        EXPECT_EQ(pParty->activeCharacter().getSkillValue(SKILL_FIRE), after);
        EXPECT_EQ(pParty->uNumGold, gold);
    }
}

GAME_TEST(MM8MasteryTraining, HighBitCarriedBalancePaysAuthoredTeacherWithoutNarrowing) {
    createHero(game);
    pParty->activeCharacter().setSkillValue(SKILL_FIRE, CombinedSkillValue::novice(4));
    pParty->SetGold(0x80000000, true);
    authoredFireTeacher(game);
    const int fee = mm8::masteryTrainingRules().fees[12][0];
    pressTopic(game, DIALOGUE_MASTERY_TEACHER_LEARN);
    EXPECT_EQ(pParty->activeCharacter().getSkillValue(SKILL_FIRE), CombinedSkillValue(4, MASTERY_EXPERT));
    EXPECT_EQ(pParty->GetGold(), int64_t{0x80000000} - fee);
    EXPECT_FALSE(completeMM8MasteryTraining(&pNPCStats->pNPCData[teacher(336)]));
    EXPECT_EQ(pParty->GetGold(), int64_t{0x80000000} - fee);
}
