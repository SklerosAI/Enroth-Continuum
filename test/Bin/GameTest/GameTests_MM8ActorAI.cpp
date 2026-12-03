#include <array>
#include <cstdlib>
#include <string>
#include <utility>

#include "Testing/Game/GameTest.h"

#include "Application/GameConfig.h"

#include "Engine/Data/AwardEnums.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/LocationFunctions.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/MonsterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/SaveLoad.h"
#include "Engine/Random/Random.h"
#include "Engine/Spells/SpellEnums.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/mm7_data.h"

#include "GUI/GUIEnums.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIGame.h"

#include "Utility/Math/TrigLut.h"
#include "Utility/ScopedRollback.h"
#include "Utility/String/Format.h"

static constexpr MonsterId MM8_MONSTER_LIZARDMAN_PEASANT = static_cast<MonsterId>(1); // Wimp.
static constexpr MonsterId MM8_MONSTER_LIZARDMAN_VILLAGER = static_cast<MonsterId>(3); // The sturdiest lizardman peasant.
static constexpr MonsterId MM8_MONSTER_LIZARDMAN_SOLDIER = static_cast<MonsterId>(4); // Normal, of the lizardman warriors' family.
static constexpr MonsterId MM8_MONSTER_REGNAN_BANDIT = static_cast<MonsterId>(10);
static constexpr MonsterId MM8_MONSTER_DARK_ELF_PEASANT_MAN = static_cast<MonsterId>(21);
static constexpr MonsterId MM8_MONSTER_DARK_ELF_PEASANT_WOMAN = static_cast<MonsterId>(24);
static constexpr MonsterId MM8_MONSTER_DARK_ELVEN_WARRIOR = static_cast<MonsterId>(25);
static constexpr MonsterId MM8_MONSTER_DRAGON_HUNTER = static_cast<MonsterId>(43); // Prefers dragons.
static constexpr MonsterId MM8_MONSTER_DIRE_WOLF_YEARLING = static_cast<MonsterId>(85);
static constexpr MonsterId MM8_MONSTER_CYCLOPS = static_cast<MonsterId>(91);
static constexpr MonsterId MM8_MONSTER_DANCING_LIGHT = static_cast<MonsterId>(97); // The Wisp an Expert caster summons.
static constexpr MonsterId MM8_MONSTER_HUMAN_PEASANT = static_cast<MonsterId>(166);
static constexpr MonsterId MM8_MONSTER_BOULDER = static_cast<MonsterId>(142); // Malevolent Boulder, Normal AI.
static constexpr MonsterId MM8_MONSTER_PIRATE = static_cast<MonsterId>(181); // Dagger Wound's pirates, a family apart from the Regnans.

static void enterEmptyPlane(EngineController &game) {
    // Creates a Vampire hero, who has spell points, and takes them to the Plane Between Planes without its monsters.
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (int face = 0; face < 30 && pParty->pCharacters[0].classType != CLASS_MM8_VAMPIRE; ++face) {
        game.pressGuiButton("PartyCreation_FaceNext");
        game.tick();
    }
    ASSERT_EQ(pParty->pCharacters[0].classType, CLASS_MM8_VAMPIRE);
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

// Verify actual melee input without changing equipment, RNG, damage or the production attack path.
static void assertMeleePick(EngineController &game, int actor) {
    game.pointMouseAtActor(actor); // Settles the camera and confirms an opaque picked pixel after mouse movement.
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_EQ(uCurrentlyLoadedLevelType, LEVEL_OUTDOOR);
    ASSERT_EQ(engine->PickMouseForTargeting().pid, Pid::actor(actor));
    ASSERT_TRUE(pActors[actor].CanBeDamaged());
    const Vec3f delta = pActors[actor].pos - pParty->pos;
    const int distance = Vec3i(static_cast<int>(delta.x), static_cast<int>(delta.y), static_cast<int>(delta.z)).length() - pActors[actor].radius;
    ASSERT_LE(distance, 407.2); // Exact CharacterAttacksActor melee-branch boundary, with target radius subtracted.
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
    auto attackMessages = tapes.uiMessages();
    auto attackRecovery = charTapes.isRecovering(0);
    auto attackSpeeches = tapes.speeches();
    test.startTaping();

    game.tick();
    assertMeleePick(game, victim);
    Character &hero = pParty->pCharacters[0];
    const auto mainHand = hero.inventory.entry(ITEM_SLOT_MAIN_HAND);
    const std::string handDiagnostic = fmt::format("mainHand={} wand={} charges={} bow={} canAct={} active={} recovery={}",
        mainHand ? std::to_underlying(mainHand->itemId) : 0, mainHand && mainHand->isWand(), mainHand ? mainHand->numCharges : 0,
        static_cast<bool>(hero.inventory.entry(ITEM_SLOT_BOW)), hero.CanAct(), pParty->activeCharacterIndex(),
        ::testing::PrintToString(hero.timeToRecovery));
    for (int frame = 0; frame < 600 && victimHpTape.delta() == 0; frame++) {
        SCOPED_TRACE(handDiagnostic);
        ASSERT_EQ(engine->PickMouseForTargeting().pid, Pid::actor(victim));
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick(); // A new unarmed Vampire made only three rolls in 100 frames; allow native recovery and misses.
    }

    EXPECT_CONTAINS(attackMessages.flatten(), UIMSG_Attack);
    EXPECT_CONTAINS(attackRecovery, true); // At least one input must reach a physical/ranged attack's recovery path.
    EXPECT_LT(victimHpTape.delta(), 0)
        << handDiagnostic << " messages=" << ::testing::PrintToString(attackMessages.flatten())
        << " recovery=" << ::testing::PrintToString(attackRecovery)
        << " speeches=" << ::testing::PrintToString(attackSpeeches.flatten());
    EXPECT_EQ(hostilityTape, tape({HOSTILITY_FRIENDLY, HOSTILITY_FRIENDLY, HOSTILITY_FRIENDLY, HOSTILITY_FRIENDLY},
                                  {HOSTILITY_LONG, HOSTILITY_LONG, HOSTILITY_FRIENDLY, HOSTILITY_FRIENDLY}));
    EXPECT_EQ(aggressorTape, tape({false, false, false, false}, {true, true, false, false}));
}

GAME_TEST(MM8ActorAI, IslandPiratesHuntLizardmen) {
    // MM8's hostility table sets Dagger Wound's pirates and the lizardman villagers on each other. A Regnan bandit
    // leaves the villager next to it alone and goes for the party.
    for (MonsterId raiderId : {MM8_MONSTER_PIRATE, MM8_MONSTER_REGNAN_BANDIT}) {
        SCOPED_TRACE(std::to_underlying(raiderId));
        const bool hunts = raiderId == MM8_MONSTER_PIRATE;
        test.prepareForNextTest();
        enterEmptyPlane(game);
        const int villager = spawnVillager(game, aside(800, 250), MM8_MONSTER_LIZARDMAN_PEASANT);
        const int raider = game.spawnMonster(ahead(800), raiderId)->id;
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
    // A berserk monster spared the monsters its map placed in its group. Two hostile cyclopes go for the party
    // together, in one group or not, until one is driven berserk. Then it strikes the other one, which stands closer
    // than the party.
    for (int group : {0, 1}) {
        SCOPED_TRACE(group);
        test.prepareForNextTest();
        enterEmptyPlane(game);
        pParty->pCharacters[0].setSkillValue(SKILL_MIND, CombinedSkillValue(3, MASTERY_GRANDMASTER));
        pParty->pCharacters[0].mana = 200;
        const int berserker = game.spawnMonster(ahead(800), MM8_MONSTER_CYCLOPS, SPAWN_DUMMY)->id;
        const int neighbour = game.spawnMonster(aside(800, 200), MM8_MONSTER_CYCLOPS, SPAWN_DUMMY)->id;
        pActors[berserker].group = group;
        pActors[neighbour].group = group;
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
}

GAME_TEST(MM8ActorAI, BittenWarriorTurnsOnTheWolf) {
    // A monster struck by another monster fought back only when the attacker was the map's first actor. A dark elven
    // warrior a dire wolf bites turns on the wolf, and a warrior the wolf leaves alone pays it no mind.
    enterEmptyPlane(game);
    const int bystander = spawnVillager(game, aside(800, -1200), MM8_MONSTER_DARK_ELVEN_WARRIOR); // The first actor.
    const int bitten = spawnVillager(game, aside(800, 300), MM8_MONSTER_DARK_ELVEN_WARRIOR);
    const int wolf = game.spawnMonster(ahead(800), MM8_MONSTER_DIRE_WOLF_YEARLING)->id;
    auto wolfTargetTape = tapes.custom([wolf] { return ai_near_actors_targets_pid[wolf]; });
    auto bittenTargetTape = tapes.custom([bitten] { return ai_near_actors_targets_pid[bitten]; });
    auto bystanderTargetTape = tapes.custom([bystander] { return ai_near_actors_targets_pid[bystander]; });
    test.startTaping();

    game.tick();
    for (int frame = 0; frame < 300 && !bittenTargetTape.contains(Pid::actor(wolf)); frame++)
        game.tick(); // The wolf runs up and bites.

    EXPECT_CONTAINS(wolfTargetTape, Pid::actor(bitten));
    EXPECT_CONTAINS(bittenTargetTape, Pid::actor(wolf));
    EXPECT_MISSES(bystanderTargetTape, Pid::actor(wolf));
}

GAME_TEST(MM8ActorAI, CyclopsForgivesItsBerserkKin) {
    // A monster struck by a berserk monster of its own family kept fighting it after the Berserk wore off. Once it
    // wears off, both cyclopes go back to the party.
    enterEmptyPlane(game);
    pParty->pCharacters[0].setSkillValue(SKILL_MIND, CombinedSkillValue(2, MASTERY_EXPERT));
    pParty->pCharacters[0].mana = 200;
    const int berserker = game.spawnMonster(ahead(800), MM8_MONSTER_CYCLOPS, SPAWN_DUMMY)->id; // The first actor.
    const int neighbour = game.spawnMonster(aside(800, 200), MM8_MONSTER_CYCLOPS, SPAWN_DUMMY)->id;
    for (int cyclops : {berserker, neighbour})
        pActors[cyclops].hp = 10000; // Both have to outlast ten game minutes of each other's blows.
    auto berserkTape = actorTapes.hasBuff(berserker, ACTOR_BUFF_BERSERK);
    auto berserkerTargetTape = tapes.custom([berserker] { return ai_near_actors_targets_pid[berserker]; });
    auto neighbourTargetTape = tapes.custom([neighbour] { return ai_near_actors_targets_pid[neighbour]; });
    auto neighbourHpTape = actorTapes.hp(neighbour);
    test.startTaping();

    castAtActor(game, SPELL_MIND_BERSERK, berserker);
    const auto done = [&] {
        return berserkTape.contains(true) && !berserkTape.back() && neighbourTargetTape.back() == Pid::character(0) &&
               berserkerTargetTape.back() == Pid::character(0);
    };
    for (int frame = 0; frame < 400 && !done(); frame++)
        game.tick(); // The cyclopes trade blows until the Berserk wears off.

    EXPECT_EQ(berserkTape, tape(false, true, false));
    EXPECT_LT(neighbourHpTape.delta(), 0);
    EXPECT_CONTAINS(neighbourTargetTape, Pid::actor(berserker));
    EXPECT_EQ(neighbourTargetTape.back(), Pid::character(0));
    EXPECT_EQ(berserkerTargetTape.back(), Pid::character(0));
}

GAME_TEST(MM8ActorAI, WispFightsOnlyThePartysEnemies) {
    // A summoned Wisp went for every monster around it, villagers included, but left a Regnan bandit unharmed. It
    // leaves a lizardman villager alone and turns on the bandit.
    for (MonsterId otherId : {MM8_MONSTER_LIZARDMAN_PEASANT, MM8_MONSTER_REGNAN_BANDIT}) {
        SCOPED_TRACE(std::to_underlying(otherId));
        const bool enemy = otherId == MM8_MONSTER_REGNAN_BANDIT;
        test.prepareForNextTest();
        enterEmptyPlane(game);
        Character &hero = pParty->pCharacters[0];
        hero.setSkillValue(SKILL_LIGHT, CombinedSkillValue(3, MASTERY_EXPERT));
        hero.setSpellKnown(SPELL_LIGHT_SUMMON_WISP);
        hero.mana = 200;
        engine->_messageQueue->addMessageCurrentFrame(UIMSG_CastSpellFromBook, std::to_underlying(SPELL_LIGHT_SUMMON_WISP), 0);
        game.tick();
        ASSERT_EQ(pActors.size(), 1);
        ASSERT_EQ(pActors[0].monsterInfo.id, MM8_MONSTER_DANCING_LIGHT);
        const int wisp = pActors[0].id;
        const int other = enemy ? game.spawnMonster(ahead(600), otherId, SPAWN_DUMMY)->id : spawnVillager(game, ahead(600), otherId);
        auto wispStateTape = actorTapes.aiState(wisp);
        auto wispTargetTape = tapes.custom([wisp] { return ai_near_actors_targets_pid[wisp]; });
        auto wispHostilityTape = actorTapes.custom(wisp, [](const Actor &actor) { return actor.monsterInfo.hostilityType; });
        auto otherHpTape = actorTapes.hp(other);
        test.startTaping();

        game.tick();
        const auto done = [&] {
            const bool looked = wispStateTape.back() != Summoned && wispTargetTape.back() != Pid::character(0);
            return looked && (!enemy || otherHpTape.delta() < 0);
        };
        for (int frame = 0; frame < 300 && !done(); frame++)
            game.tick(); // The Wisp finishes appearing, picks a target and strikes it.

        EXPECT_CONTAINS(wispStateTape, Summoned);
        EXPECT_EQ(wispTargetTape.contains(Pid::actor(other)), enemy);
        EXPECT_EQ(wispHostilityTape, enemy ? tape(HOSTILITY_FRIENDLY, HOSTILITY_LONG) : tape(HOSTILITY_FRIENDLY));
        EXPECT_EQ(otherHpTape.delta() < 0, enemy);
    }
}

GAME_TEST(MM8ActorAI, StruckDarkElfManRalliesTheWomen) {
    // Dark elf peasants of one sex ignored the party striking one of the other. A woman rallies to a struck man, and
    // a lizardman villager as near stays out of it.
    enterEmptyPlane(game);
    const int man = spawnVillager(game, ahead(250), MM8_MONSTER_DARK_ELF_PEASANT_MAN);
    const int woman = spawnVillager(game, aside(250, 800), MM8_MONSTER_DARK_ELF_PEASANT_WOMAN);
    const int lizardman = spawnVillager(game, aside(250, -800), MM8_MONSTER_LIZARDMAN_VILLAGER);
    auto manHpTape = actorTapes.hp(man);
    auto hostilityTape = actorTapes.custom({man, woman, lizardman}, [](const Actor &actor) { return actor.monsterInfo.hostilityType; });
    auto aggressorTape = actorTapes.custom({man, woman, lizardman}, [](const Actor &actor) { return actor.ActorEnemy(); });
    test.startTaping();

    game.tick();
    game.pointMouseAtActor(man);
    for (int frame = 0; frame < 100 && manHpTape.delta() == 0; frame++) {
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick(); // The hero swings whenever recovered, and a swing can miss.
    }

    EXPECT_LT(manHpTape.delta(), 0);
    EXPECT_EQ(hostilityTape, tape({HOSTILITY_FRIENDLY, HOSTILITY_FRIENDLY, HOSTILITY_FRIENDLY},
                                  {HOSTILITY_LONG, HOSTILITY_LONG, HOSTILITY_FRIENDLY}));
    EXPECT_EQ(aggressorTape, tape({false, false, false}, {true, true, false}));
}

GAME_TEST(MM8ActorAI, PartyAllySitsOutTheRally) {
    // A party ally turned on the party when the party struck another ally. The struck one turns hostile and the other
    // one doesn't. SPAWN_FRIENDLY puts both in the party's faction, as a summon or a reanimated monster is.
    enterEmptyPlane(game);
    const int struck = game.spawnMonster(ahead(250), MM8_MONSTER_LIZARDMAN_VILLAGER, SPAWN_DUMMY | SPAWN_FRIENDLY)->id;
    const int ally = game.spawnMonster(aside(250, 800), MM8_MONSTER_LIZARDMAN_VILLAGER, SPAWN_DUMMY | SPAWN_FRIENDLY)->id;
    auto struckHpTape = actorTapes.hp(struck);
    auto aggressorTape = actorTapes.custom({struck, ally}, [](const Actor &actor) { return actor.ActorEnemy(); });
    auto attackMessages = tapes.uiMessages();
    auto attackRecovery = charTapes.isRecovering(0);
    auto attackSpeeches = tapes.speeches();
    test.startTaping();

    game.tick();
    assertMeleePick(game, struck);
    Character &hero = pParty->pCharacters[0];
    const auto mainHand = hero.inventory.entry(ITEM_SLOT_MAIN_HAND);
    const std::string handDiagnostic = fmt::format("mainHand={} wand={} charges={} bow={} canAct={} active={} recovery={}",
        mainHand ? std::to_underlying(mainHand->itemId) : 0, mainHand && mainHand->isWand(), mainHand ? mainHand->numCharges : 0,
        static_cast<bool>(hero.inventory.entry(ITEM_SLOT_BOW)), hero.CanAct(), pParty->activeCharacterIndex(),
        ::testing::PrintToString(hero.timeToRecovery));
    for (int frame = 0; frame < 600 && struckHpTape.delta() == 0; frame++) {
        SCOPED_TRACE(handDiagnostic);
        ASSERT_EQ(engine->PickMouseForTargeting().pid, Pid::actor(struck));
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick(); // A new unarmed Vampire made only three rolls in 100 frames; allow native recovery and misses.
    }

    EXPECT_CONTAINS(attackMessages.flatten(), UIMSG_Attack);
    EXPECT_CONTAINS(attackRecovery, true); // At least one input must reach a physical/ranged attack's recovery path.
    EXPECT_LT(struckHpTape.delta(), 0)
        << handDiagnostic << " messages=" << ::testing::PrintToString(attackMessages.flatten())
        << " recovery=" << ::testing::PrintToString(attackRecovery)
        << " speeches=" << ::testing::PrintToString(attackSpeeches.flatten());
    EXPECT_EQ(aggressorTape, tape({false, false}, {true, false}));
}

GAME_TEST(MM8ActorAI, KillingAPeasantCostsNoFine) {
    // Killing a peasant charged MM7's fine and worsened the map's reputation. MM8 charges nothing and takes no gold.
    enterEmptyPlane(game);
    const int peasant = spawnVillager(game, ahead(250), MM8_MONSTER_HUMAN_PEASANT);
    auto stateTape = actorTapes.aiState(peasant);
    auto fineTape = tapes.custom([] { return pParty->uFine; });
    auto goldTape = tapes.custom([] { return pParty->GetGold(); });
    auto reputationTape = tapes.custom([] { return currentLocationInfo().reputation; });
    auto awardTape = charTapes.custom(0, [](const Character &character) { return static_cast<bool>(character._achievedAwardsBits[AWARD_FINE]); });
    test.startTaping();

    game.tick();
    game.pointMouseAtActor(peasant);
    for (int frame = 0; frame < 100 && !stateTape.contains(Dying); frame++) {
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick(); // The hero swings whenever recovered, and a swing can miss.
    }

    EXPECT_CONTAINS(stateTape, Dying);
    EXPECT_EQ(fineTape, tape(0));
    EXPECT_EQ(goldTape.delta(), 0);
    EXPECT_EQ(reputationTape.delta(), 0);
    EXPECT_EQ(awardTape, tape(false));
}

GAME_TEST(MM8ActorAI, ReturningCalmsAStruckVillager) {
    // Coming back to a map calmed the monsters on MM7's peasant list, so a struck lizardman villager stayed hostile
    // and a pirate made peace. Back on the plane, the villager is calm and the pirate is still hostile.
    enterEmptyPlane(game);
    const MapId plane = engine->_currentLoadedMapId;
    const int villager = spawnVillager(game, ahead(250), MM8_MONSTER_LIZARDMAN_VILLAGER);
    const int pirate = game.spawnMonster(aside(250, 3000), MM8_MONSTER_PIRATE, SPAWN_DUMMY)->id;
    // Both hold the last value seen on the plane while the party is away.
    auto villagerAggressorTape = tapes.custom([=, last = false]() mutable {
        if (engine->_currentLoadedMapId == plane)
            last = pActors[villager].ActorEnemy();
        return last;
    });
    auto pirateAggressorTape = tapes.custom([=, last = false]() mutable {
        if (engine->_currentLoadedMapId == plane)
            last = pActors[pirate].ActorEnemy();
        return last;
    });
    test.startTaping();

    game.tick();
    game.pointMouseAtActor(villager);
    for (int frame = 0; frame < 100 && !villagerAggressorTape.back(); frame++) {
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick(); // The hero swings whenever recovered, and a swing can miss.
    }
    ASSERT_EQ(pActors[pirate].monsterInfo.id, MM8_MONSTER_PIRATE);
    ASSERT_EQ(std::to_underlying(pActors[pirate].hostilityGroup), 61);
    ASSERT_FALSE(pActors[pirate].IsPeasant());
    // The debug teleport bypasses startMapTransition's ordinary pre-departure save/park call.
    // Park before disabling destination actors so this test returns to its declared dynamic actor fixture.
    game.runGameRoutine([] { autoSave(); });
    engine->config->debug.NoActors.setValue(true);
    game.teleportTo(pMapTable->GetMapInfo("out01.odm"), Vec3f(2648, 11200, 736), 0);
    engine->config->debug.NoActors.setValue(false);
    game.teleportTo(plane, Vec3f(13858, -19595, 1), 90);

    ASSERT_LT(pirate, pActors.size());
    EXPECT_EQ(pActors[villager].monsterInfo.id, MM8_MONSTER_LIZARDMAN_VILLAGER);
    EXPECT_EQ(pActors[pirate].monsterInfo.id, MM8_MONSTER_PIRATE);
    EXPECT_EQ(std::to_underlying(pActors[pirate].hostilityGroup), 61);
    EXPECT_FALSE(pActors[pirate].IsPeasant());
    EXPECT_EQ(villagerAggressorTape, tape(false, true, false));
    EXPECT_EQ(pirateAggressorTape, tape(true));
}

GAME_TEST(MM8ActorAI, HurtBoulderHoldsItsGround) {
    // Malevolent Boulders walked, fled and gave chase like any monster. A badly hurt Boulder stays where it is while a
    // lizardman soldier as badly hurt runs off.
    enterEmptyPlane(game);
    const int boulder = game.spawnMonster(aside(1500, 600), MM8_MONSTER_BOULDER)->id;
    const int soldier = game.spawnMonster(aside(1500, -600), MM8_MONSTER_LIZARDMAN_SOLDIER)->id;
    for (int actor : {boulder, soldier})
        pActors[actor].hp = 1; // Below the fifth of full health where a Normal monster flees.
    const auto distance = [](int actor) { return static_cast<int>((pActors[actor].pos - pParty->pos).xy().length()); };
    auto boulderStateTape = actorTapes.aiState(boulder);
    auto soldierStateTape = actorTapes.aiState(soldier);
    auto boulderDistanceTape = tapes.custom([=] { return distance(boulder); });
    auto soldierDistanceTape = tapes.custom([=] { return distance(soldier); });
    test.startTaping();

    game.tick();
    for (int frame = 0; frame < 300 && std::abs(soldierDistanceTape.delta()) < 256; frame++)
        game.tick(); // The soldier runs off.

    EXPECT_CONTAINS(soldierStateTape, Fleeing);
    EXPECT_GT(soldierDistanceTape.delta(), 0);
    EXPECT_MISSES(boulderStateTape, Fleeing);
    EXPECT_MISSES(boulderStateTape, Pursuing);
    EXPECT_EQ(boulderDistanceTape.delta(), 0);
}

GAME_TEST(MM8ActorAI, DragonHunterGoesForTheDragon) {
    // MM8's monster target preferences were read with MM7's letters and classes, so a Dragon Hunter struck at random.
    // It strikes the party's Dragon every time and leaves the Vampire alone.
    enterEmptyPlane(game);
    game.runGameRoutine([] { // Ithilgore, a Dragon from MM8's roster, joins the party.
        pParty->pCharacters.setActiveRosterIds(std::array<size_t, 2>{0, 8});
        for (size_t slot = 0; slot < pParty->pCharacters.size(); ++slot)
            GameUI_ReloadPlayerPortraits(slot, pParty->pCharacters[slot].uCurrentFace);
    });
    ASSERT_EQ(pParty->pCharacters.size(), 2);
    ASSERT_EQ(pParty->pCharacters[1].classType, CLASS_MM8_DRAGON);
    engine->config->debug.NoDamage.setValue(false);
    for (Character &character : pParty->pCharacters)
        character.health = 1000; // Both outlast the hunter's blows.
    const int hunter = game.spawnMonster(ahead(400), MM8_MONSTER_DRAGON_HUNTER)->id;
    ASSERT_EQ(std::to_underlying(pActors[hunter].monsterInfo.attackPreferences), 0x80);
    const auto dragonPreference = static_cast<MonsterAttackPreference>(0x80);
    EXPECT_FALSE(pParty->pCharacters[0].matchesAttackPreference(dragonPreference));
    EXPECT_TRUE(pParty->pCharacters[1].matchesAttackPreference(dragonPreference));
    game.runGameRoutine([hunter] {
        class FirstVictimRandom final : public RandomEngine {
         public:
            int draws = 0;
            int bound = 0;
            float randomFloat() override { return 0; }
            int random(int hi) override { ++draws; bound = hi; return 0; }
            int peek(int) const override { return 0; }
            void seed(int) override { draws = 0; bound = 0; }
        } random;
        ScopedRollback<RandomEngine *> guard(&grng, &random);
        // With no matching preference, choosing candidate zero would hit the Vampire in slot 0.
        EXPECT_EQ(stru_50C198.which_player_to_attack(&pActors[hunter]), 1);
        EXPECT_EQ(random.draws, 1);
        EXPECT_EQ(random.bound, 1);
    });
    auto vampireHpTape = charTapes.hp(0);
    auto dragonHpTape = charTapes.hp(1);
    test.startTaping();

    game.tick();
    for (int frame = 0; frame < 400 && vampireHpTape.size() + dragonHpTape.size() < 10; frame++)
        game.tick(); // The hunter walks up and lands eight blows.

    EXPECT_EQ(vampireHpTape, tape(1000));
    EXPECT_EQ(dragonHpTape.size(), 9);
}

GAME_TEST(MM8ActorAI, SexPreferencesUseCurrentFaceRatherThanVoiceOrCachedSex) {
    enterEmptyPlane(game);
    Character &member = pParty->pCharacters[0];
    ScopedRollback face(&member.uCurrentFace, member.uCurrentFace);
    ScopedRollback voice(&member.uVoiceID, member.uVoiceID);
    ScopedRollback sex(&member.uSex, member.uSex);
    struct Case { uint8_t face; unsigned voice; Sex cachedSex; bool male; };
    // Native face0 is male and face1 female. Native GetSex(false) treats faces beyond27 as male.
    for (const Case &c : {Case{0, 1, SEX_FEMALE, true}, Case{1, 0, SEX_MALE, false}, Case{28, 1, SEX_FEMALE, true}}) {
        SCOPED_TRACE(c.face);
        member.uCurrentFace = c.face;
        member.uVoiceID = c.voice;
        member.uSex = c.cachedSex;
        EXPECT_EQ(member.matchesAttackPreference(static_cast<MonsterAttackPreference>(0x100)), c.male);
        EXPECT_EQ(member.matchesAttackPreference(static_cast<MonsterAttackPreference>(0x200)), !c.male);
    }
}

GAME_TEST(MM8ActorAI, VillagerRallyUsesNativeDiagonalDistanceAndStrictBoundary) {
    enterEmptyPlane(game);
    const int victim = spawnVillager(game, ahead(250), MM8_MONSTER_LIZARDMAN_PEASANT);
    const int diagonal = spawnVillager(game, ahead(250), MM8_MONSTER_LIZARDMAN_PEASANT);
    const int inside = spawnVillager(game, ahead(250), MM8_MONSTER_LIZARDMAN_PEASANT);
    const int boundary = spawnVillager(game, ahead(250), MM8_MONSTER_LIZARDMAN_PEASANT);
    game.runGameRoutine([=] {
        // Set exact deltas immediately before the production rally: no AI movement can blur the boundary.
        pActors[diagonal].pos = pActors[victim].pos + Vec3f(3000, 3000, 0);
        pActors[inside].pos = pActors[victim].pos + Vec3f(4095, 0, 0);
        pActors[boundary].pos = pActors[victim].pos + Vec3f(4096, 0, 0);
        Actor::AggroSurroundingPeasants(victim, 1);
        // Native approximation3000 +(11*3000>>5)=4031 is inside; Euclidean4242 would wrongly refuse it.
        EXPECT_EQ(pActors[diagonal].monsterInfo.hostilityType, HOSTILITY_LONG);
        EXPECT_TRUE(pActors[diagonal].ActorEnemy());
        EXPECT_EQ(pActors[inside].monsterInfo.hostilityType, HOSTILITY_LONG);
        EXPECT_TRUE(pActors[inside].ActorEnemy());
        EXPECT_EQ(pActors[boundary].monsterInfo.hostilityType, HOSTILITY_FRIENDLY);
        EXPECT_FALSE(pActors[boundary].ActorEnemy());
    });
}
