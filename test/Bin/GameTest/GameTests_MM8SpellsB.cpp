#include <string>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Spells/SpellEnums.h"

#include "GUI/GUIEnums.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/GUIWindow.h"

#include "Utility/Math/TrigLut.h"

static constexpr MonsterId MM8_MONSTER_REGNAN_BRIGADIER = static_cast<MonsterId>(12);

static void createDragon(EngineController &game, Mastery mastery, int level, SpellId spell) {
    // Creates the MM8 hero, enters the first map and turns the hero into a Dragon who knows the spell. MM8's creation
    // screen doesn't offer the Dragon faces.
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_D, PlatformKey::KEY_R, PlatformKey::KEY_A, PlatformKey::KEY_K}) {
        game.pressAndReleaseKey(key);
        game.tick();
    }
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    game.pressGuiButton("PartyCreation_Skill4");
    game.tick();
    game.pressGuiButton("PartyCreation_Skill0");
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

    Character &dragon = pParty->pCharacters[0];
    dragon.classType = CLASS_MM8_DRAGON;
    dragon.setSkillValue(SKILL_DRAGON_ABILITY, CombinedSkillValue(level, mastery));
    dragon.setSpellKnown(spell);
    dragon.mana = 100;
}

static void castFromSpellbook(EngineController &game, SpellId spell) {
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_CastSpellFromBook, std::to_underlying(spell), 0);
    game.tick();
}

static Vec3f ahead(float distance, float sideways = 0) {
    const Vec3f facing(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    const Vec3f left(-facing.y, facing.x, 0);
    return pParty->pos + facing * distance + left * sideways;
}

GAME_TEST(MM8SpellsB, FlameBlast) {
    // Flame Blast was refused as an unimplemented spell. It flies like a Fireball and its explosion hurts every
    // monster near the one it hits. MM8 has no spellbook page yet, so the cast is the message the spellbook's second
    // click sends.
    createDragon(game, MASTERY_GRANDMASTER, 1, SPELL_DRAGON_FLAME_BLAST);
    const int target = game.spawnMonster(ahead(1500), MM8_MONSTER_REGNAN_BRIGADIER, SPAWN_DUMMY)->id;
    const int neighbour = game.spawnMonster(ahead(1500, 200), MM8_MONSTER_REGNAN_BRIGADIER, SPAWN_DUMMY)->id;
    const int farAway = game.spawnMonster(ahead(1500, 1500), MM8_MONSTER_REGNAN_BRIGADIER, SPAWN_DUMMY)->id;
    auto hpTape = actorTapes.hps({target, neighbour, farAway});
    auto mpTape = charTapes.mp(0);
    auto partyHpTape = charTapes.hp(0);
    auto recoveringTape = charTapes.isRecovering(0);
    auto portraitTape = charTapes.portrait(0);
    auto soundsTape = tapes.sounds();
    auto spritesTape = tapes.sprites();
    test.startTaping();

    castFromSpellbook(game, SPELL_DRAGON_FLAME_BLAST);
    game.pointMouseAtActor(target);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick(5); // The fireball flies to the monster and explodes.

    EXPECT_EQ(mpTape.delta(), -10);
    EXPECT_EQ(recoveringTape.frontBack(), tape(false, true));
    EXPECT_CONTAINS(portraitTape, PORTRAIT_CAST_SPELL);
    EXPECT_CONTAINS(soundsTape.flatten(), static_cast<SoundId>(21010));
    EXPECT_CONTAINS(spritesTape.flatten(), static_cast<SpriteId>(12010));
    EXPECT_CONTAINS(spritesTape.flatten(), static_cast<SpriteId>(12011));
    for (int i : {0, 1}) {
        EXPECT_LE(hpTape.slice(i).delta(), -13); // Grandmaster, 12 plus 1-12 per point of skill.
        EXPECT_GE(hpTape.slice(i).delta(), -24);
    }
    EXPECT_EQ(hpTape.slice(2).delta(), 0);
    EXPECT_EQ(partyHpTape.size(), 1);
}
