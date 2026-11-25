#include <algorithm>
#include <array>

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

Pid lockedDoor() {
    for (int i = 0; i < pOutdoor->faces.size(); ++i) {
        int event = pOutdoor->faces[i].eventId;
        if (!engine->_localEventMap.hasEvent(event))
            continue;
        const auto &instructions = engine->_localEventMap.function(event);
        if (std::ranges::any_of(instructions, [](const EvtInstruction &instruction) {
                return instruction.opcode == EVENT_CharacterAnimation && instruction.who == CHOOSE_ACTIVE &&
                       instruction.data.speech_id == SPEECH_DOOR_LOCKED;
            }))
            return Pid::face(i);
    }
    return Pid();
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
    const Pid door = lockedDoor();
    ASSERT_TRUE(door);
    castTelekinesis(door, 0, false);
    EXPECT_NE(pParty->pCharacters[0].portrait, PORTRAIT_NORMAL);
    for (int i = 1; i < 4; ++i)
        EXPECT_EQ(pParty->pCharacters[i].portrait, PORTRAIT_NORMAL) << i;
}
