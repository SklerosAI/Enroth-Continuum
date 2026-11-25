#include <algorithm>
#include <array>
#include <string>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Party.h"
#include "Engine/Spells/CastSpellInfo.h"
#include "Engine/Spells/Spells.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/UIStatusBar.h"

namespace {

std::array<int, 4> resistanceTotals() {
    std::array<int, 4> result;
    for (int i = 0; i < 4; ++i) {
        const Character &character = pParty->pCharacters[i];
        result[i] = character.sResFireBase + character.sResAirBase + character.sResWaterBase +
                    character.sResEarthBase + character.sResSpiritBase + character.sResMindBase +
                    character.sResBodyBase + character.sResLightBase + character.sResDarkBase;
    }
    return result;
}

void prepareCaster(int caster, bool othersRecover) {
    engine->config->debug.AllMagic.setValue(false);
    for (int i = 0; i < 4; ++i) {
        Character &character = pParty->pCharacters[i];
        character.conditions.resetAll();
        character.health = 1000;
        character.mana = 1000;
        character.timeToRecovery = othersRecover && i != caster ? 500_ticks : 0_ticks;
        character.portrait = PORTRAIT_NORMAL;
    }
    pParty->pCharacters[caster].classType = CLASS_SORCERER;
    pParty->pCharacters[caster].bHaveSpell[SPELL_EARTH_TELEKINESIS] = true;
    pParty->pCharacters[caster].setSkillValue(SKILL_EARTH, CombinedSkillValue(10, MASTERY_MASTER));
    pParty->setActiveCharacterIndex(caster);
}

void castTelekinesis(Pid target, int caster, bool othersRecover) {
    prepareCaster(caster, othersRecover);
    ASSERT_TRUE(pushSpellOrRangedAttack(SPELL_EARTH_TELEKINESIS, caster, CombinedSkillValue::none(), 0));
    ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
    spellTargetPicked(target, -1);
    EXPECT_EQ(pParty->pCharacters[caster].timeToRecovery, 300_ticks);
    if (othersRecover) {
        EXPECT_FALSE(pParty->hasActiveCharacter());
    } else {
        ASSERT_TRUE(pParty->hasActiveCharacter());
        EXPECT_NE(pParty->activeCharacterIndex(), caster);
    }
    CastSpellInfoHelpers::castSpell();
    EXPECT_GE(pParty->pCharacters[caster].timeToRecovery, 300_ticks);
    EXPECT_EQ(pParty->pCharacters[caster].mana,
              1000 - pSpellDatas[SPELL_EARTH_TELEKINESIS].mana_per_skill[MASTERY_MASTER]);
}

Pid lockedDoor(std::string *message) {
    for (int i = 0; i < pOutdoor->faces.size(); ++i) {
        int event = pOutdoor->faces[i].eventId;
        if (!engine->_localEventMap.hasEvent(event))
            continue;
        const auto &instructions = engine->_localEventMap.function(event);
        if (!std::ranges::any_of(instructions, [](const EvtInstruction &instruction) {
                return instruction.opcode == EVENT_CharacterAnimation && instruction.who == CHOOSE_ACTIVE &&
                       instruction.data.speech_id == SPEECH_DOOR_LOCKED;
            }))
            continue;
        for (const EvtInstruction &gate : instructions) {
            if (gate.opcode != EVENT_Compare || gate.data.variable_descr.type != VAR_QBits_QuestsDone)
                continue;
            auto text = std::ranges::find_if(instructions, [&](const EvtInstruction &instruction) {
                return instruction.step == gate.target_step && instruction.opcode == EVENT_StatusText;
            });
            if (text == instructions.end())
                continue;
            // Select the existing authored locked branch, rather than opening the shop.
            pParty->_questBits.set(static_cast<QuestBit>(gate.data.variable_descr.value));
            *message = engine->_levelStrings[text->data.text_id];
            return Pid::face(i);
        }
    }
    return Pid();
}

void attachEvent(EvtInstruction instruction) {
    constexpr int event = 32000;
    instruction.step = 0;
    engine->_localEventMap.add(event, instruction);
    EvtInstruction exit(EVENT_Exit);
    exit.step = 1;
    engine->_localEventMap.add(event, exit);
    pLevelDecorations[0].uEventID = event;
}

}  // namespace

GAME_TEST(MM7Telekinesis, OriginalCauldronRewardsCasterWithNextCharacterReady) {
    engine->config->debug.NoActors.setValue(true);
    game.startNewGame();
    game.teleportTo(MAP_ERATHIA, Vec3f(), 0);
    ASSERT_GT(pLevelDecorations.size(), 534u);
    Vec3f position = pLevelDecorations[534].vPosition - Vec3f(1000, 0, 0);
    bool onWater = false;
    int floorFace = -1;
    position.z = ODM_GetFloorLevel(position, &onWater, &floorFace);
    ASSERT_GT(position.z, -30000); // A face of -1 is valid terrain, rather than a model floor.
    ASSERT_FALSE(onWater);
    game.teleportTo(MAP_ERATHIA, position, 0);
    prepareCaster(0, false);
    const auto before = resistanceTotals();
    game.castSpell(0, SPELL_EARTH_TELEKINESIS);
    game.tick(2); // The book confirmation schedules admission for the next frame.
    ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
    game.pointMouseAtDecoration(534);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick(3);
    EXPECT_NE(pParty->activeCharacterIndex(), 0);
    EXPECT_GE(pParty->pCharacters[0].timeToRecovery, 250_ticks);
    EXPECT_EQ(pParty->pCharacters[0].mana,
              1000 - pSpellDatas[SPELL_EARTH_TELEKINESIS].mana_per_skill[MASTERY_MASTER]);
    const auto after = resistanceTotals();
    for (int i = 0; i < 4; ++i)
        EXPECT_EQ(after[i] - before[i], i == 0 ? 2 : 0) << i;
}

GAME_TEST(MM7Telekinesis, OriginalCauldronRewardsCasterWhileNobodyIsActive) {
    engine->config->debug.NoActors.setValue(true);
    game.startNewGame();
    game.teleportTo(MAP_ERATHIA, Vec3f(), 0);
    ASSERT_GT(pLevelDecorations.size(), 534u);
    const auto before = resistanceTotals();
    castTelekinesis(Pid::decoration(534), 3, true);
    const auto after = resistanceTotals();
    for (int i = 0; i < 4; ++i)
        EXPECT_EQ(after[i] - before[i], i == 3 ? 2 : 0) << i;
}

GAME_TEST(MM7Telekinesis, OriginalLockedDoorReactionBelongsToCaster) {
    engine->config->debug.NoActors.setValue(true);
    game.startNewGame();
    game.teleportTo(MAP_HARMONDALE, Vec3f(), 0);
    std::string lockedMessage;
    const Pid door = lockedDoor(&lockedMessage);
    ASSERT_TRUE(door);
    castTelekinesis(door, 0, false);
    EXPECT_EQ(engine->_statusBar->get(), lockedMessage);
    EXPECT_NE(pParty->pCharacters[0].portrait, PORTRAIT_NORMAL);
    for (int i = 1; i < 4; ++i)
        EXPECT_EQ(pParty->pCharacters[i].portrait, PORTRAIT_NORMAL) << i;
}

GAME_TEST(MM7Telekinesis, OriginalWellDamageRecordBelongsToCaster) {
    engine->config->debug.NoActors.setValue(true);
    engine->config->debug.NoDamage.setValue(false);
    game.startNewGame();
    game.teleportTo(MAP_BRACADA_DESERT, Vec3f(), 0);
    // Isolate the shipped damage instruction from the well's random reward branches.
    EvtInstruction damage = engine->_localEventMap.instruction(459, 12);
    ASSERT_EQ(damage.opcode, EVENT_ReceiveDamage);
    ASSERT_EQ(damage.who, CHOOSE_ACTIVE);
    attachEvent(damage);
    castTelekinesis(Pid::decoration(0), 0, false);
    EXPECT_LT(pParty->pCharacters[0].health, 1000);
    for (int i = 1; i < 4; ++i)
        EXPECT_EQ(pParty->pCharacters[i].health, 1000) << i;
}

GAME_TEST(MM7Telekinesis, ActiveForPartyMemberAliasRewardsCaster) {
    game.startNewGame();
    EvtInstruction choose(EVENT_ForPartyMember);
    choose.who = CHOOSE_ACTIVE;
    choose.step = 0;
    EvtInstruction add(EVENT_Add);
    add.step = 1;
    add.data.variable_descr = {VAR_BaseMight, 7};
    EvtInstruction exit(EVENT_Exit);
    exit.step = 2;
    engine->_localEventMap.add(32000, choose);
    engine->_localEventMap.add(32000, add);
    engine->_localEventMap.add(32000, exit);
    pLevelDecorations[0].uEventID = 32000;
    std::array<int, 4> before;
    for (int i = 0; i < 4; ++i)
        before[i] = pParty->pCharacters[i]._stats[ATTRIBUTE_MIGHT];
    castTelekinesis(Pid::decoration(0), 0, false);
    for (int i = 0; i < 4; ++i)
        EXPECT_EQ(pParty->pCharacters[i]._stats[ATTRIBUTE_MIGHT] - before[i], i == 0 ? 7 : 0) << i;
}

GAME_TEST(MM7Telekinesis, ActiveShowFaceAliasBelongsToCaster) {
    game.startNewGame();
    EvtInstruction face(EVENT_ShowFace);
    face.who = CHOOSE_ACTIVE;
    face.data.portrait_id = PORTRAIT_NO;
    attachEvent(face);
    castTelekinesis(Pid::decoration(0), 0, false);
    for (int i = 0; i < 4; ++i)
        EXPECT_EQ(pParty->pCharacters[i].portrait, i == 0 ? PORTRAIT_NO : PORTRAIT_NORMAL) << i;
}

GAME_TEST(MM7Telekinesis, ActiveCharacterAnimationAliasBelongsToCaster) {
    game.startNewGame();
    EvtInstruction reaction(EVENT_CharacterAnimation);
    reaction.who = CHOOSE_ACTIVE;
    reaction.data.speech_id = SPEECH_DOOR_LOCKED;
    attachEvent(reaction);
    castTelekinesis(Pid::decoration(0), 0, false);
    EXPECT_NE(pParty->pCharacters[0].portrait, PORTRAIT_NORMAL);
    for (int i = 1; i < 4; ++i)
        EXPECT_EQ(pParty->pCharacters[i].portrait, PORTRAIT_NORMAL) << i;
}
