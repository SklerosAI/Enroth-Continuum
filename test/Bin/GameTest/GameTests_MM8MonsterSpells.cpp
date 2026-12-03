#include <utility>

#include "Testing/Game/GameTest.h"

#include "Application/GameConfig.h"

#include "Engine/Engine.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/SpriteEnums.h"
#include "Engine/Party.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIWindow.h"

#include "Utility/Math/TrigLut.h"
#include "Utility/String/Format.h"

static constexpr MonsterId MM8_MONSTER_PLANE_GUARDIAN = static_cast<MonsterId>(145);

static void createProtagonist(EngineController &game) {
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_PARTY_CREATION);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_A, PlatformKey::KEY_T, PlatformKey::KEY_L, PlatformKey::KEY_A, PlatformKey::KEY_S}) {
        game.pressAndReleaseKey(key);
        game.tick();
    }
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick(2);
    game.pressGuiButton("PartyCreation_Skill0");
    game.tick();
    game.pressGuiButton("PartyCreation_Skill1");
    game.tick();
    for (int attempt = 0; attempt < 30 && CharacterCreation_GetUnspentAttributePointCount() > 0; ++attempt) {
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
    game.tick();
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
}

static void dismissIntroductoryConversation(EngineController &game) {
    for (int step = 0; step < 30 && current_screen_type == SCREEN_GAME; ++step)
        game.tick(); // The introductory conversation opens a moment after the party arrives.
    ASSERT_EQ(current_screen_type, SCREEN_NPC_DIALOGUE);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

static bool castEnded(const TestTape<AIState> &stateTape) {
    // A monster spell takes effect when the cast animation ends.
    return stateTape.contains(AttackingRanged3) && stateTape.back() != AttackingRanged3;
}

GAME_TEST(MM8MonsterSpells, PlaneGuardianParalyze) {
    // A Plane Guardian's only spell is Paralyze, which MM8 has no monster version of. With
    // fix_unimplemented_monster_spells the guardian never picks it and strikes the party instead. Without the fix it
    // sometimes casts and loses its turn, as in MM8: nobody is paralyzed, and unlike a monster's Paralyze in MM7 no
    // Dispel Magic strips the party's spells.
    for (bool fix : {true, false}) {
        SCOPED_TRACE(fix);
        test.prepareForNextTest();
        engine->config->gameplay.FixUnimplementedMonsterSpells.setValue(fix);
        createProtagonist(game);
        dismissIntroductoryConversation(game);
        engine->config->debug.NoActors.setValue(true); // The Plane Between Planes' own monsters stay out of the fight.
        game.teleportTo(pMapTable->GetMapInfo("pbp.odm"), Vec3f(13858, -19595, 1), 90); // Where leaving the Prison of the Lord of Earth puts the party.
        engine->config->debug.NoActors.setValue(false);
        engine->config->debug.NoDamage.setValue(true); // A new hero doesn't outlive the guardian's blows.
        const Time tomorrow = pParty->GetPlayingTime() + Duration::fromDays(1);
        pParty->pPartyBuffs[PARTY_BUFF_WIZARD_EYE].Apply(tomorrow, MASTERY_EXPERT, 5, 0, 0); // Spells a Dispel Magic would strip.
        pParty->pCharacters[0].pCharacterBuffs[CHARACTER_BUFF_BLESS].Apply(tomorrow, MASTERY_EXPERT, 5, 0, 0);
        const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
        const int guardian = game.spawnMonster(pParty->pos + ahead * 300, MM8_MONSTER_PLANE_GUARDIAN, SPAWN_STATIONARY)->id;
        auto stateTape = actorTapes.aiState(guardian);
        auto wizardEyeTape = tapes.custom([] { return pParty->pPartyBuffs[PARTY_BUFF_WIZARD_EYE].Active(); });
        auto blessTape = charTapes.hasBuff(0, CHARACTER_BUFF_BLESS);
        auto conditionTape = charTapes.condition(0);
        auto spritesTape = tapes.sprites();
        test.startTaping();

        game.tick();
        for (int frame = 0; frame < 500 && !castEnded(stateTape); frame++)
            game.tick(); // The guardian strikes the party, and casts whenever it picks its spell.

        if (!fix)
            ASSERT_TRUE(castEnded(stateTape)); // Observe the effect boundary, not merely the start of a late cast.
        EXPECT_EQ(stateTape.contains(AttackingRanged3), !fix);
        if (fix)
            EXPECT_CONTAINS(stateTape, AttackingMelee);
        EXPECT_EQ(wizardEyeTape, tape(true));
        EXPECT_EQ(blessTape, tape(true));
        EXPECT_EQ(conditionTape, tape(CONDITION_GOOD));
        EXPECT_MISSES(spritesTape.flatten(), SPRITE_SPELL_LIGHT_PARALYZE);
    }
}
