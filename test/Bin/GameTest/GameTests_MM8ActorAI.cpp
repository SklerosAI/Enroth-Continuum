#include <cstdlib>
#include <utility>

#include "Testing/Game/GameTest.h"

#include "Application/GameConfig.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/MonsterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Spells/SpellEnums.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/mm7_data.h"

#include "GUI/GUIEnums.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/GUIWindow.h"

#include "Utility/Math/TrigLut.h"
#include "Utility/String/Format.h"

static constexpr MonsterId MM8_MONSTER_LIZARDMAN_PEASANT = static_cast<MonsterId>(1); // Wimp.
static constexpr MonsterId MM8_MONSTER_LIZARDMAN_SOLDIER = static_cast<MonsterId>(4); // Normal, of the lizardman warriors' family.
static constexpr MonsterId MM8_MONSTER_REGNAN_BANDIT = static_cast<MonsterId>(10);
static constexpr MonsterId MM8_MONSTER_CYCLOPS = static_cast<MonsterId>(91);
static constexpr MonsterId MM8_MONSTER_PIRATE = static_cast<MonsterId>(181); // Dagger Wound's pirates, a family apart from the Regnans.

static void enterEmptyPlane(EngineController &game) {
    // Creates a Vampire hero, who has spell points, and takes them to the Plane Between Planes without its monsters.
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (int face = 0; face < 12; face++) { // Up to the first Vampire face.
        game.pressGuiButton("PartyCreation_FaceNext");
        game.tick();
    }
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_V, PlatformKey::KEY_L, PlatformKey::KEY_A, PlatformKey::KEY_D}) {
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
    game.tick();
    ASSERT_EQ(pParty->pCharacters.size(), 1);
    ASSERT_EQ(pParty->pCharacters[0].classType, CLASS_MM8_VAMPIRE);
    for (int step = 0; step < 30 && current_screen_type == SCREEN_GAME; ++step)
        game.tick(); // The introductory conversation opens a moment after the party arrives.
    ASSERT_EQ(current_screen_type, SCREEN_NPC_DIALOGUE);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    engine->config->debug.NoActors.setValue(true);
    game.teleportTo(pMapTable->GetMapInfo("pbp.odm"), Vec3f(13858, -19595, 1), 90); // Where leaving the Prison of the Lord of Earth puts the party.
    engine->config->debug.NoActors.setValue(false);
    engine->config->debug.NoDamage.setValue(true); // A new hero doesn't outlive the monsters' blows.
}

static Vec3f ahead(float distance) {
    return pParty->pos + Vec3f(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0) * distance;
}

static Vec3f aside(float forward, float side) {
    const int yaw = pParty->_viewYaw + TrigLUT.uIntegerHalfPi;
    return ahead(forward) + Vec3f(TrigLUT.cos(yaw), TrigLUT.sin(yaw), 0) * side;
}

static int spawnVillager(EngineController &game, Vec3f position, MonsterId monster) {
    // A map's own villager keeps its monster family, SPAWN_FRIENDLY would put it in the party's.
    Actor *actor = game.spawnMonster(position, monster, SPAWN_DUMMY | SPAWN_FRIENDLY);
    actor->hostilityGroup = monsterTypeForMonsterId(monster);
    return actor->id;
}

static void castAtActor(EngineController &game, SpellId spell, int actor) {
    game.tick(); // The tapes' first frame, before the cast.
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_CastSpellFromBook, std::to_underlying(spell), 0);
    game.tick();
    game.pointMouseAtActor(actor);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
}

static bool struck(const TestTape<AIState> &stateTape) {
    // A blow lands when the attack animation ends.
    return stateTape.contains(AttackingMelee) && stateTape.back() != AttackingMelee;
}

GAME_TEST(MM8ActorAI, WimpFleesAtFullHealth) {
    // A hostile Wimp, like a lizardman peasant, runs from the party however healthy it is. A Normal monster, like a
    // lizardman soldier, comes at the party until it's badly hurt.
    for (MonsterId monster : {MM8_MONSTER_LIZARDMAN_PEASANT, MM8_MONSTER_LIZARDMAN_SOLDIER}) {
        SCOPED_TRACE(std::to_underlying(monster));
        const bool wimp = monster == MM8_MONSTER_LIZARDMAN_PEASANT;
        test.prepareForNextTest();
        enterEmptyPlane(game);
        const int actor = game.spawnMonster(ahead(1500), monster)->id;
        auto stateTape = actorTapes.aiState(actor);
        auto hpTape = actorTapes.hp(actor);
        auto targetTape = tapes.custom([actor] { return ai_near_actors_targets_pid[actor]; });
        auto distanceTape = tapes.custom([actor] { return static_cast<int>((pActors[actor].pos - pParty->pos).length()); });
        test.startTaping();

        game.tick();
        for (int frame = 0; frame < 300 && std::abs(distanceTape.back() - distanceTape.front()) < 256; frame++)
            game.tick(); // The monster runs off or closes in.

        EXPECT_EQ(targetTape.back(), Pid::character(0));
        EXPECT_EQ(stateTape.contains(Fleeing), wimp);
        EXPECT_EQ(stateTape.contains(Pursuing), !wimp);
        EXPECT_EQ(distanceTape.back() > distanceTape.front(), wimp);
        EXPECT_EQ(hpTape.delta(), 0);
    }
}

GAME_TEST(MM8ActorAI, StruckVillagerRalliesItsFamily) {
    // A villager the party strikes turns hostile, and so does a nearby villager of its family. A villager of the same
    // family far away and a nearby soldier of another family stay peaceful.
    enterEmptyPlane(game);
    const int victim = spawnVillager(game, ahead(250), MM8_MONSTER_LIZARDMAN_PEASANT);
    const int kin = spawnVillager(game, aside(250, 800), MM8_MONSTER_LIZARDMAN_PEASANT);
    const int farKin = spawnVillager(game, ahead(4600), MM8_MONSTER_LIZARDMAN_PEASANT);
    const int soldier = spawnVillager(game, aside(250, -800), MM8_MONSTER_LIZARDMAN_SOLDIER);
    auto victimHpTape = actorTapes.hp(victim);
    auto hostilityTape = actorTapes.custom({victim, kin, farKin, soldier}, [](const Actor &actor) { return actor.monsterInfo.hostilityType; });
    auto aggressorTape = actorTapes.custom({victim, kin, farKin, soldier}, [](const Actor &actor) { return actor.ActorEnemy(); });
    test.startTaping();

    game.tick();
    game.pointMouseAtActor(victim);
    for (int frame = 0; frame < 100 && victimHpTape.delta() == 0; frame++) {
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick(); // The hero swings whenever recovered, and a swing can miss.
    }

    EXPECT_LT(victimHpTape.delta(), 0);
    EXPECT_EQ(hostilityTape, tape({HOSTILITY_FRIENDLY, HOSTILITY_FRIENDLY, HOSTILITY_FRIENDLY, HOSTILITY_FRIENDLY},
                                  {HOSTILITY_LONG, HOSTILITY_LONG, HOSTILITY_FRIENDLY, HOSTILITY_FRIENDLY}));
    EXPECT_EQ(aggressorTape, tape({false, false, false, false}, {true, true, false, false}));
}

GAME_TEST(MM8ActorAI, IslandPiratesHuntLizardmen) {
    // MM8's hostility table sets Dagger Wound's pirates on the lizardman villagers, and the villager turns hostile
    // when the pirate comes for it. A Regnan bandit leaves the villager next to it alone and goes for the party.
    for (MonsterId raiderId : {MM8_MONSTER_PIRATE, MM8_MONSTER_REGNAN_BANDIT}) {
        SCOPED_TRACE(std::to_underlying(raiderId));
        const bool hunts = raiderId == MM8_MONSTER_PIRATE;
        test.prepareForNextTest();
        enterEmptyPlane(game);
        const int raider = game.spawnMonster(ahead(800), raiderId)->id;
        const int villager = spawnVillager(game, aside(800, 250), MM8_MONSTER_LIZARDMAN_PEASANT);
        auto raiderStateTape = actorTapes.aiState(raider);
        auto raiderTargetTape = tapes.custom([raider] { return ai_near_actors_targets_pid[raider]; });
        auto villagerHpTape = actorTapes.hp(villager);
        auto villagerHostilityTape = actorTapes.custom(villager, [](const Actor &actor) { return actor.monsterInfo.hostilityType; });
        test.startTaping();

        game.tick();
        const auto done = [&] { return hunts ? villagerHpTape.delta() < 0 : struck(raiderStateTape); };
        for (int frame = 0; frame < 300 && !done(); frame++)
            game.tick(); // The raider closes in and strikes its target.

        EXPECT_EQ(raiderTargetTape.contains(Pid::actor(villager)), hunts);
        EXPECT_EQ(raiderTargetTape.contains(Pid::character(0)), !hunts);
        EXPECT_EQ(villagerHpTape.delta() < 0, hunts);
        EXPECT_EQ(villagerHostilityTape, hunts ? tape(HOSTILITY_FRIENDLY, HOSTILITY_LONG) : tape(HOSTILITY_FRIENDLY));
    }
}

GAME_TEST(MM8ActorAI, BerserkCyclopsTurnsOnItsKind) {
    // Two hostile cyclopes go for the party together until one is driven berserk. Then it strikes the other one,
    // which stands closer than the party.
    enterEmptyPlane(game);
    pParty->pCharacters[0].setSkillValue(SKILL_MIND, CombinedSkillValue(3, MASTERY_GRANDMASTER));
    pParty->pCharacters[0].mana = 200;
    const int berserker = game.spawnMonster(ahead(800), MM8_MONSTER_CYCLOPS, SPAWN_DUMMY)->id;
    const int neighbour = game.spawnMonster(aside(800, 200), MM8_MONSTER_CYCLOPS, SPAWN_DUMMY)->id;
    auto berserkTape = actorTapes.hasBuff(berserker, ACTOR_BUFF_BERSERK);
    auto targetTape = tapes.custom([berserker] { return ai_near_actors_targets_pid[berserker]; });
    auto neighbourHpTape = actorTapes.hp(neighbour);
    test.startTaping();

    castAtActor(game, SPELL_MIND_BERSERK, berserker);
    for (int frame = 0; frame < 300 && neighbourHpTape.delta() == 0; frame++)
        game.tick(); // The berserk cyclops swings until a blow lands.

    EXPECT_EQ(berserkTape, tape(false, true));
    EXPECT_CONTAINS(targetTape, Pid::character(0));
    EXPECT_EQ(targetTape.back(), Pid::actor(neighbour));
    EXPECT_LT(neighbourHpTape.delta(), 0);
}
