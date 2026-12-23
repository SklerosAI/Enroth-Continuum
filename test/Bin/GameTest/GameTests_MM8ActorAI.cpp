#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <map>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>


#include "Testing/Game/GameTest.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8Portraits.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Tables/HostilityTable.h"
#include "Engine/TurnEngine/TurnEngine.h"
#include "Utility/String/Split.h"
#include "MM8ClassPackTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8FortuneArtifactTestHelpers.h"
#include "MM8OreTestHelpers.h"

#include "OffscreenCaptureForTest.h"

#include "Application/GameConfig.h"

#include "Engine/AttackList.h"
#include "Engine/Data/AwardEnums.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/LocationFunctions.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/MM8/MM8CharacterClass.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/MonsterEnumFunctions.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/SaveLoad.h"
#include "Engine/Random/Random.h"
#include "Engine/Spells/SpellEnums.h"
#include "Engine/Spells/Spells.h"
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

static void enterEmptyPlane(EngineController &game, Class clazz = CLASS_MM8_VAMPIRE) {
    // Creates a hero and takes them to the Plane Between Planes without its monsters.
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (int face = 0; face < 30 && pParty->pCharacters[0].classType != clazz; ++face) {
        game.pressGuiButton("PartyCreation_FaceNext");
        game.tick();
    }
    ASSERT_EQ(pParty->pCharacters[0].classType, clazz);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_V, PlatformKey::KEY_L, PlatformKey::KEY_A, PlatformKey::KEY_D}) {
        game.pressAndReleaseKey(key);
        game.tick();
    }
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    game.pressGuiButton(clazz == CLASS_MM8_CLERIC ? "PartyCreation_Skill0" : "PartyCreation_Skill4");
    game.tick();
    game.pressGuiButton(clazz == CLASS_MM8_CLERIC ? "PartyCreation_Skill1" : "PartyCreation_Skill0");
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
    ASSERT_EQ(pParty->pCharacters[0].classType, clazz);
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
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
    // Declared learned-spell fixture for this message-level effect control.
    pParty->pCharacters[0].setSpellKnown(spell);
    game.tick(); // The tapes' first frame, before the cast.
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_CastSpellFromBook, std::to_underlying(spell), 0);
    game.tick();
    game.pointMouseAtActor(actor);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
}

static void prepareEnslavePriest(EngineController &game, int mindRank = 10) {
    ASSERT_NO_FATAL_FAILURE(enterEmptyPlane(game, CLASS_MM8_CLERIC));
    game.runGameRoutine([mindRank] {
        const size_t roster = pParty->pCharacters.rosterIdAt(0);
        const mm8::ClassFormIdentity source = mm8::characterClassIdentity(pParty->pCharacters.rosterAt(roster));
        ASSERT_EQ(source, (mm8::ClassFormIdentity{2, std::nullopt}));
        const std::array request = {mm8::CharacterClassTransitionRequest{
            pParty->pCharacters.mm8BindingForRoster(roster).instanceId, source, {3, std::nullopt}}};
        auto promotion = mm8::prepareCharacterClassPromotions(request);
        ASSERT_TRUE(promotion.commit()); // Declared promoted caster fixture, not a promotion-quest completion.
        Character &hero = pParty->pCharacters[0];
        ASSERT_EQ(mm8::characterClassIdentity(hero), (mm8::ClassFormIdentity{3, std::nullopt}));
        ASSERT_EQ(hero.classType, CLASS_MM8_PRIEST_OF_LIGHT);
        ASSERT_EQ(hero.maxSkillMastery(SKILL_MIND), MASTERY_GRANDMASTER);
        hero.setSkillValue(SKILL_MIND, CombinedSkillValue(mindRank, MASTERY_GRANDMASTER));
        hero.setSpellKnown(SPELL_MIND_ENSLAVE);
        ASSERT_TRUE(hero.knowsSpell(SPELL_MIND_ENSLAVE));
        ASSERT_EQ(hero.getActualSkillValue(SKILL_MIND), CombinedSkillValue(mindRank, MASTERY_GRANDMASTER));
        hero.mana = 200;
    });
}

static void castLearnedEnslaveAt(EngineController &game, int actor) {
    game.castSpell(0, SPELL_MIND_ENSLAVE);
    game.tick();
    ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
    game.pointMouseAtActor(actor);
    ASSERT_EQ(engine->PickMouseForTargeting().pid, Pid::actor(actor));
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    ASSERT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

static auto enslaveSpriteIds(CommonTapeRecorder &tapes) {
    return tapes.custom([] {
        AccessibleVector<SpriteId> result;
        for (const SpriteObject &sprite : pSpriteObjects)
            if (sprite.spriteId != SPRITE_NULL && sprite.uSpellID == SPELL_MIND_ENSLAVE)
                result.push_back(sprite.spriteId);
        return result;
    });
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
    auto attackMessages = tapes.uiMessages();
    auto attackRecovery = charTapes.isRecovering(0);
    auto attackSpeeches = tapes.speeches();
    test.startTaping();

    game.tick();
    assertMeleePick(game, man); // Actual opaque target pixel, damageability and radius-adjusted melee range.
    Character &hero = pParty->pCharacters[0];
    const auto mainHand = hero.inventory.entry(ITEM_SLOT_MAIN_HAND);
    const std::string handDiagnostic = fmt::format("mainHand={} wand={} charges={} bow={} canAct={} active={} recovery={}",
        mainHand ? std::to_underlying(mainHand->itemId) : 0, mainHand && mainHand->isWand(), mainHand ? mainHand->numCharges : 0,
        static_cast<bool>(hero.inventory.entry(ITEM_SLOT_BOW)), hero.CanAct(), pParty->activeCharacterIndex(),
        ::testing::PrintToString(hero.timeToRecovery));
    for (int frame = 0; frame < 600 && manHpTape.delta() == 0; frame++) {
        SCOPED_TRACE(handDiagnostic);
        ASSERT_EQ(engine->PickMouseForTargeting().pid, Pid::actor(man));
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick(); // Native recovery and misses permit only a few actual swings in the former100-frame budget.
    }

    EXPECT_CONTAINS(attackMessages.flatten(), UIMSG_Attack);
    EXPECT_CONTAINS(attackRecovery, true);
    ASSERT_LT(manHpTape.delta(), 0)
        << handDiagnostic << " messages=" << ::testing::PrintToString(attackMessages.flatten())
        << " recovery=" << ::testing::PrintToString(attackRecovery)
        << " speeches=" << ::testing::PrintToString(attackSpeeches.flatten());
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
    assertMeleePick(game, peasant);
    for (int frame = 0; frame < 600 && !stateTape.contains(Dying); frame++) {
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

GAME_TEST(MM8ActorAI, LearnedEnslaveReplacesMindEffectsAndKeepsTheNativeFaction) {
    for (ActorBuff prior : {ACTOR_BUFF_BERSERK, ACTOR_BUFF_CHARM}) {
        SCOPED_TRACE(std::to_underlying(prior));
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(prepareEnslavePriest(game));
        const int actor = game.spawnMonster(ahead(600), MM8_MONSTER_CYCLOPS, SPAWN_DUMMY)->id;
        for (Mastery mastery : {MASTERY_NOVICE, MASTERY_EXPERT, MASTERY_MASTER, MASTERY_GRANDMASTER}) {
            EXPECT_EQ(pSpellDatas[SPELL_MIND_ENSLAVE].mana_per_skill[mastery], 30);
            EXPECT_EQ(pSpellDatas[SPELL_MIND_ENSLAVE].recovery_per_skill[mastery], 120_ticks);
        }
        pActors[actor].buffs[prior].Apply(pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_MASTER, 7, 0, -1);
        auto enslaved = actorTapes.hasBuff(actor, ACTOR_BUFF_ENSLAVED);
        auto mana = charTapes.mp(0);
        auto recovering = charTapes.isRecovering(0);
        auto sounds = tapes.sounds();
        auto spriteIds = enslaveSpriteIds(tapes);
        auto faction = actorTapes.custom(actor, [](const Actor &value) { return value.hostilityGroup; });
        auto aggressor = actorTapes.custom(actor, [](const Actor &value) { return value.ActorEnemy(); });
        auto health = actorTapes.hp(actor);
        auto priorEffects = actorTapes.custom(actor, [](const Actor &value) {
            return std::array{value.buffs[ACTOR_BUFF_BERSERK].Active(), value.buffs[ACTOR_BUFF_CHARM].Active()};
        });
        auto metadata = actorTapes.custom(actor, [](const Actor &value) {
            const SpellBuff &buff = value.buffs[ACTOR_BUFF_ENSLAVED];
            return std::array{static_cast<int>(buff.skillMastery), int(buff.power), int(buff.overlayId), buff.caster};
        });
        // Capture the start of each simulation frame, including book/targeting pauses.
        auto duration = tapes.custom([actor, frameStart = pParty->GetPlayingTime()]() mutable {
            const SpellBuff &buff = pActors[actor].buffs[ACTOR_BUFF_ENSLAVED];
            const Duration result = buff.Active() ? buff.expireTime - frameStart : Duration();
            frameStart = pParty->GetPlayingTime();
            return result;
        });
        test.startTaping();
        game.tick();
        ASSERT_NO_FATAL_FAILURE(castLearnedEnslaveAt(game, actor));
        ASSERT_TRUE(enslaved.back());
        EXPECT_EQ(enslaved, tape(false, true));
        EXPECT_EQ(mana.delta(), -30);
        EXPECT_EQ(recovering.frontBack(), tape(false, true));
        EXPECT_EQ(duration.back(), Duration::fromMinutes(100));
        EXPECT_EQ(metadata.frontBack(), tape(std::array{0, 0, 0, -1}, std::array{4, 0, 0, -1}));
        EXPECT_EQ(priorEffects, tape(std::array{prior == ACTOR_BUFF_BERSERK, prior == ACTOR_BUFF_CHARM}, std::array{false, false}));
        EXPECT_EQ(faction.size(), 1);
        EXPECT_EQ(faction.front(), static_cast<MonsterType>(31)); // Native Cyclops family.
        EXPECT_EQ(aggressor, tape(true));
        EXPECT_EQ(health.size(), 1);
        EXPECT_EQ(pActors[actor].GetActorsRelation(nullptr), HOSTILITY_FRIENDLY);
        const auto played = sounds.flatten();
        const auto sprites = spriteIds.flatten();
        EXPECT_CONTAINS(played, static_cast<SoundId>(15100));
        EXPECT_CONTAINS(sprites, static_cast<SpriteId>(6100));
    }
}

GAME_TEST(MM8ActorAI, MindImmuneEnslaveKeepsThePriorEffectAndFaction) {
    ASSERT_NO_FATAL_FAILURE(prepareEnslavePriest(game));
    const int actor = game.spawnMonster(ahead(600), MM8_MONSTER_CYCLOPS, SPAWN_DUMMY)->id;
    pActors[actor].monsterInfo.resMind = 200; // Runtime representation of native65000 immunity.
    const Time priorDeadline = pParty->GetPlayingTime() + Duration::fromHours(1);
    pActors[actor].buffs[ACTOR_BUFF_CHARM].Apply(priorDeadline, MASTERY_MASTER, 7, 0, -1);
    auto enslaved = actorTapes.hasBuff(actor, ACTOR_BUFF_ENSLAVED);
    auto mana = charTapes.mp(0);
    auto recovering = charTapes.isRecovering(0);
    auto faction = actorTapes.custom(actor, [](const Actor &value) { return value.hostilityGroup; });
    auto aggressor = actorTapes.custom(actor, [](const Actor &value) { return value.ActorEnemy(); });
    auto health = actorTapes.hp(actor);
    auto charm = actorTapes.custom(actor, [](const Actor &value) {
        const SpellBuff &buff = value.buffs[ACTOR_BUFF_CHARM];
        return std::pair{buff.expireTime, buff.power};
    });
    auto sounds = tapes.sounds();
    auto spriteIds = enslaveSpriteIds(tapes);
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(castLearnedEnslaveAt(game, actor));
    EXPECT_EQ(enslaved, tape(false));
    EXPECT_EQ(mana.delta(), -30);
    EXPECT_EQ(recovering.frontBack(), tape(false, true));
    EXPECT_EQ(charm, tape(std::pair{priorDeadline, uint16_t{7}}));
    EXPECT_EQ(faction.size(), 1);
    EXPECT_EQ(faction.front(), static_cast<MonsterType>(31));
    EXPECT_EQ(aggressor, tape(true));
    EXPECT_EQ(health.size(), 1);
    const auto played = sounds.flatten();
    const auto sprites = spriteIds.flatten();
    EXPECT_CONTAINS(played, static_cast<SoundId>(15100));
    EXPECT_CONTAINS(sprites, static_cast<SpriteId>(6100));
}

GAME_TEST(MM8ActorAI, EnslavedCyclopsAttacksAnEnemyAndSparesAPartyAlly) {
    ASSERT_NO_FATAL_FAILURE(prepareEnslavePriest(game));
    const int actor = game.spawnMonster(ahead(800), MM8_MONSTER_CYCLOPS, SPAWN_DUMMY)->id;
    ASSERT_NO_FATAL_FAILURE(castLearnedEnslaveAt(game, actor));
    ASSERT_TRUE(pActors[actor].buffs[ACTOR_BUFF_ENSLAVED].Active());
    const int enemy = game.spawnMonster(aside(800, 200), MM8_MONSTER_CYCLOPS, SPAWN_DUMMY)->id;
    const int bystander = game.spawnMonster(aside(800, -800), MM8_MONSTER_CYCLOPS, SPAWN_DUMMY | SPAWN_FRIENDLY)->id;
    pActors[actor].hp = 10000;
    pActors[enemy].hp = 10000;
    ASSERT_EQ(pActors[actor].GetActorsRelation(nullptr), HOSTILITY_FRIENDLY);
    EXPECT_EQ(pActors[actor].GetActorsRelation(&pActors[enemy]), HOSTILITY_LONG);
    EXPECT_EQ(pActors[actor].GetActorsRelation(&pActors[bystander]), HOSTILITY_FRIENDLY);
    auto target = tapes.custom([actor] { return ai_near_actors_targets_pid[actor]; });
    auto enemyHealth = actorTapes.hp(enemy);
    auto bystanderHealth = actorTapes.hp(bystander);
    auto state = actorTapes.aiState(actor);
    auto bystanderState = actorTapes.aiState(bystander);
    auto damageSource = tapes.custom([enemy, previousHp = pActors[enemy].hp]() mutable {
        const int hp = pActors[enemy].hp;
        const Pid source = hp < previousHp ? pActors[enemy].lastCharacterIdToHit : Pid();
        previousHp = hp;
        return source;
    });
    test.startTaping();
    game.tick();
    for (int frame = 0; frame < 300 && enemyHealth.delta() == 0; ++frame)
        game.tick();
    EXPECT_EQ(target.back(), Pid::actor(enemy));
    EXPECT_CONTAINS(state, AttackingMelee);
    EXPECT_LT(enemyHealth.delta(), 0);
    EXPECT_CONTAINS(damageSource, Pid::actor(actor));
    EXPECT_MISSES(damageSource, Pid::actor(bystander));
    for (AIState attack : {AttackingMelee, AttackingRanged1, AttackingRanged2, AttackingRanged3, AttackingRanged4})
        EXPECT_MISSES(bystanderState, attack);
    EXPECT_EQ(bystanderHealth.delta(), 0);
    EXPECT_TRUE(pActors[actor].buffs[ACTOR_BUFF_ENSLAVED].Active());
    EXPECT_EQ(pActors[actor].GetActorsRelation(nullptr), HOSTILITY_FRIENDLY);
}

GAME_TEST(MM8ActorAI, EnslaveExpiresStrictlyAfterItsDeadlineAndRestoresThePartyTarget) {
    ASSERT_NO_FATAL_FAILURE(prepareEnslavePriest(game, 1)); // Encoded GM1 fixture keeps native expiry short, not a trainer/acquisition claim.
    const int actor = game.spawnMonster(ahead(600), MM8_MONSTER_CYCLOPS, SPAWN_DUMMY)->id;
    ASSERT_TRUE(pActors[actor].ActorEnemy());
    ASSERT_EQ(pActors[actor].GetActorsRelation(nullptr), HOSTILITY_LONG);
    const MonsterType faction = pActors[actor].hostilityGroup;
    ASSERT_NO_FATAL_FAILURE(castLearnedEnslaveAt(game, actor));
    ASSERT_TRUE(pActors[actor].buffs[ACTOR_BUFF_ENSLAVED].Active());
    ASSERT_EQ(pActors[actor].GetActorsRelation(nullptr), HOSTILITY_FRIENDLY);
    const Time deadline = pActors[actor].buffs[ACTOR_BUFF_ENSLAVED].expireTime;
    // Boundary arithmetic on a detached copy, followed by actual frame-driven expiration below.
    SpellBuff boundary = pActors[actor].buffs[ACTOR_BUFF_ENSLAVED];
    EXPECT_FALSE(boundary.IsBuffExpiredToTime(deadline));
    EXPECT_TRUE(boundary.Active());
    EXPECT_TRUE(boundary.IsBuffExpiredToTime(deadline + 1_ticks));
    EXPECT_TRUE(boundary.Expired());
    game.tick(2);
    EXPECT_NE(ai_near_actors_targets_pid[actor], Pid::character(0));
    ASSERT_FALSE(pActors[actor].lastCharacterIdToHit);
    for (int frame = 0; frame < 512 &&
         (pActors[actor].buffs[ACTOR_BUFF_ENSLAVED].Active() || ai_near_actors_targets_pid[actor] != Pid::character(0)); ++frame)
        game.tick();
    EXPECT_GT(pParty->GetPlayingTime(), deadline);
    EXPECT_FALSE(pActors[actor].buffs[ACTOR_BUFF_ENSLAVED].Active());
    EXPECT_EQ(pActors[actor].GetActorsRelation(nullptr), HOSTILITY_LONG);
    EXPECT_EQ(ai_near_actors_targets_pid[actor], Pid::character(0));
    EXPECT_EQ(pActors[actor].hostilityGroup, faction);
    EXPECT_TRUE(pActors[actor].ActorEnemy());
}

GAME_TEST(MM8ActorAI, TwoLearnedEnslavesBefriendBothNativeAggressors) {
    ASSERT_NO_FATAL_FAILURE(prepareEnslavePriest(game));
    const int first = game.spawnMonster(ahead(600), MM8_MONSTER_CYCLOPS, SPAWN_DUMMY)->id;
    auto firstEnslaved = actorTapes.hasBuff(first, ACTOR_BUFF_ENSLAVED);
    auto mana = charTapes.mp(0);
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(castLearnedEnslaveAt(game, first));
    ASSERT_TRUE(firstEnslaved.back());
    for (int frame = 0; frame < 64 && pParty->pCharacters[0].timeToRecovery > 0_ticks; ++frame)
        game.tick();
    ASSERT_EQ(pParty->pCharacters[0].timeToRecovery, 0_ticks);
    const int second = game.spawnMonster(aside(1200, 400), MM8_MONSTER_LIZARDMAN_SOLDIER, SPAWN_DUMMY)->id;
    ASSERT_FALSE(pActors[first].lastCharacterIdToHit);
    ASSERT_FALSE(pActors[second].lastCharacterIdToHit);
    auto enslaved = actorTapes.custom({first, second}, [](const Actor &value) {
        return value.buffs[ACTOR_BUFF_ENSLAVED].Active();
    });
    auto faction = actorTapes.custom({first, second}, [](const Actor &value) { return value.hostilityGroup; });
    auto aggressor = actorTapes.custom({first, second}, [](const Actor &value) { return value.ActorEnemy(); });
    auto group = actorTapes.custom({first, second}, [](const Actor &value) { return value.group; });
    auto health = actorTapes.custom({first, second}, [](const Actor &value) { return value.hp; });
    auto lastAttacker = actorTapes.custom({first, second}, [](const Actor &value) { return value.lastCharacterIdToHit; });
    auto relations = tapes.custom([first, second] {
        return std::array{pActors[first].GetActorsRelation(&pActors[second]),
                          pActors[second].GetActorsRelation(&pActors[first]),
                          pActors[first].GetActorsRelation(nullptr), pActors[second].GetActorsRelation(nullptr)};
    });
    game.tick();
    ASSERT_NO_FATAL_FAILURE(castLearnedEnslaveAt(game, second));
    game.tick(4);
    EXPECT_EQ(firstEnslaved, tape(false, true));
    EXPECT_EQ(enslaved, tape({true, false}, {true, true}));
    EXPECT_EQ(faction, tape({static_cast<MonsterType>(31), static_cast<MonsterType>(2)}));
    EXPECT_EQ(aggressor, tape({true, true}));
    EXPECT_EQ(group, tape({0u, 0u}));
    EXPECT_EQ(health.size(), 1);
    EXPECT_EQ(lastAttacker, tape({Pid(), Pid()}));
    EXPECT_EQ(mana, tape(200, 170, 140));
    EXPECT_EQ(relations.front(), (std::array{HOSTILITY_LONG, HOSTILITY_LONG, HOSTILITY_FRIENDLY, HOSTILITY_LONG}));
    EXPECT_EQ(relations.back(), (std::array{HOSTILITY_FRIENDLY, HOSTILITY_FRIENDLY, HOSTILITY_FRIENDLY, HOSTILITY_FRIENDLY}));
    // Background AI writes a party placeholder when an actor leaves the camera's full-AI set.
    std::array<Pid, 2> selected;
    game.runGameRoutine([&] {
        Actor::_SelectTarget(first, &selected[0], true);
        Actor::_SelectTarget(second, &selected[1], true);
    });
    EXPECT_EQ(selected, (std::array{Pid(), Pid()}));
    if (const char *stem = std::getenv("MM8_ENSLAVE_CAPTURE_STEM")) {
        // Declared promoted-Cleric/GM learned-spell and spawned-actor fixture, not campaign progression.
        ASSERT_FALSE(window->isVisible());
        ASSERT_FALSE(window->grabsMouse());
        ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
        const std::string path = fmt::format("{}-allied-pair.png", stem);
        ASSERT_TRUE(isOffscreenCapturePath(path.c_str()));
        test.stopTaping(); // Keep the explicit unswapped redraw out of the ordinary frame tapes.
        writeOffscreenCapture(path.c_str(), drawOffscreenGameFrame(game));
        test.startTaping();
    }
}


namespace corpse_lifetime_test {
class ScriptRandom : public RandomEngine {
 public:
    explicit ScriptRandom(std::vector<std::pair<int, int>> values) : script(std::move(values)) {}
    float randomFloat() override { throw Exception("Unexpected corpse float draw"); }
    int random(int hi) override {
        bounds.push_back(hi);
        if (next >= script.size() || script[next].first != hi)
            throw Exception("Unexpected corpse draw{} at{}", hi, next);
        return script[next++].second;
    }
    int peek(int) const override { return next < script.size() ? script[next].second : 0; }
    void seed(int) override { throw Exception("Unexpected corpse RNG reseed"); }
    bool consumed() const { return next == script.size(); }
    std::vector<int> bounds;

 private:
    std::vector<std::pair<int, int>> script;
    size_t next = 0;
};

MM8ItemRecord generatedSword() {
    MM8ItemRecord result;
    result.setRawDword(MM8ItemDword::NUMBER, 1);
    return result;
}
} // namespace corpse_lifetime_test

GAME_TEST(MM8ActorAI, ActualRandomCorpseRemovalBoundaryAndRetainedRepeatConserveEachPhysicalGeneration) {
    ASSERT_NO_FATAL_FAILURE(enterEmptyPlane(game));
    engine->config->gameplay.MM8MonsterLootRerollInGame.setValue(false);
    auto &hero = pParty->pCharacters[0];
    hero._stats[ATTRIBUTE_MIGHT] = 255;
    hero._stats[ATTRIBUTE_ACCURACY] = 255;
    ASSERT_GT(pItemTable->items[static_cast<ItemId>(1)].identifyAndRepairDifficulty, 0);
    int publications = 0;
    int clicks = 0;
    for (int removal : {89, 90}) {
        SCOPED_TRACE(removal);
        gameTimer->setPaused(false);
        for (Actor &actor : pActors)
            actor.aiState = Removed;
        Actor *target = game.spawnMonster(ahead(250), MM8_MONSTER_LIZARDMAN_SOLDIER, SPAWN_DUMMY | SPAWN_NO_RESISTANCES);
        ASSERT_NE(target, nullptr);
        const int id = target->id;
        target->hp = target->monsterInfo.hp = 1; // Declared encounter/drop fixture, death still requires real attack input.
        target->monsterInfo.ac = 0;
        target->attributes &= ~ACTOR_HAS_ITEM;
        target->carriedItemId = ITEM_NULL;
        for (Item &item : target->items)
            item.Reset();
        target->monsterInfo.goldDiceRolls = target->monsterInfo.goldDiceSides = 0;
        target->monsterInfo.treasureDropChance = 100;
        target->monsterInfo.treasureLevel = ITEM_TREASURE_LEVEL_1;
        target->monsterInfo.treasureType = RANDOM_ITEM_SWORD;
        game.pointMouseAtActor(id);
        for (int frame = 0; frame < 600 && pActors[id].aiState != Dead; ++frame) {
            game.pressAndReleaseKey(PlatformKey::KEY_A);
            game.tick();
        }
        ASSERT_EQ(pActors[id].aiState, Dead);
        ASSERT_NO_FATAL_FAILURE(artifact_test::pointAtCorpse(game, id));
        const auto before = ore_test::ownedItems(*pParty);
        const auto gold = pParty->GetGold();
        auto expected = before;
        expected[pParty->pCharacters.rosterIdAt(0)].push_back(corpse_lifetime_test::generatedSword());
        {
            gameTimer->setPaused(true);
            corpse_lifetime_test::ScriptRandom random({{100, 0}, {20, 0}, {100, removal}});
            ScopedRollback<RandomEngine *> restore(&grng, &random);
            game.pressAndReleaseButton(BUTTON_LEFT);
            game.tick(2);
            EXPECT_TRUE(random.consumed());
            EXPECT_EQ(random.bounds, (std::vector<int>{100, 20, 100}));
        }
        ++clicks;
        ++publications;
        EXPECT_EQ(pActors[id].aiState, removal == 89 ? Removed : Dead);
        EXPECT_EQ(ore_test::ownedItems(*pParty), expected);
        EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        EXPECT_EQ(pParty->GetGold(), gold);
        if (removal == 90) {
            auto entries = hero.inventory.entries(static_cast<ItemId>(1));
            const auto old = std::ranges::find_if(entries, [](const auto entry) {
                return entry->mm8RawRecord->rawByte(MM8ItemByte::PADDING) == 0;
            });
            ASSERT_NE(old, entries.end());
            (*old)->mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 0xB1); // Retained old-generation witness before the new native roll.
            expected = ore_test::ownedItems(*pParty);
            expected[pParty->pCharacters.rosterIdAt(0)].push_back(corpse_lifetime_test::generatedSword());
            corpse_lifetime_test::ScriptRandom random({{100, 0}, {20, 0}, {100, 89}});
            ScopedRollback<RandomEngine *> restore(&grng, &random);
            game.pressAndReleaseButton(BUTTON_LEFT); // Native surviving corpse legitimately generates a second source item.
            game.tick(2);
            ++clicks;
            ++publications;
            EXPECT_TRUE(random.consumed());
            EXPECT_EQ(random.bounds, (std::vector<int>{100, 20, 100}));
            EXPECT_EQ(pActors[id].aiState, Removed);
            EXPECT_EQ(ore_test::ownedItems(*pParty), expected);
            EXPECT_EQ(pParty->GetGold(), gold);
        }
        const auto exhausted = ore_test::ownedItems(*pParty);
        corpse_lifetime_test::ScriptRandom none({});
        {
            ScopedRollback<RandomEngine *> restore(&grng, &none);
            game.pressAndReleaseButton(BUTTON_LEFT); // Actual former-corpse click cannot acquire another item.
            game.tick(2);
            ++clicks;
            game.runGameRoutine([&] { pActors[id].LootActor(); }); // Independent stale native callback also refuses.
        }
        EXPECT_TRUE(none.bounds.empty());
        EXPECT_EQ(ore_test::ownedItems(*pParty), exhausted);
        EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        EXPECT_EQ(pParty->GetGold(), gold);
    }
    gameTimer->setPaused(false);
    EXPECT_EQ(publications, 3);
    EXPECT_EQ(clicks, 5);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_corpse_removal_endpoints", 2);
    testing::Test::RecordProperty("native_generation_publications", publications);
    testing::Test::RecordProperty("actual_corpse_and_exhausted_clicks", clicks);
}

namespace native_actor_domains {
constexpr std::array<size_t, 5> roster = {0, 49, 7, 12, 28};
struct PartyModel {
    std::array<int, 5> classes = {0, 2, 4, 10, 14};
    std::array<uint8_t, 5> faces = {0, 1, 0, 1, 0};
    std::array<bool, 5> eligible = {true, true, true, true, true};
};
void members(const PartyModel &model, bool legalFaces = false) {
    for (size_t slot = 0; slot < roster.size(); ++slot) {
        auto &body = pParty->pCharacters[slot];
        body.classType = *mm8::engineClass(model.classes[slot]);
        body.mm8ClassForm.reset();
        body.conditions.resetAll();
        body.inventory.clear();
        body.pCharacterBuffs.fill(SpellBuff{});
        body.mm8CharacterBuffs.fill(SpellBuff{});
        body._stats.fill(13);
        body._statBonuses.fill(0);
        body.health = 1000000; // Explicit durable victim, no earned growth or healing claim.
        body.timeToRecovery = 0_ticks;
        body.uCurrentFace = model.faces[slot];
        if (legalFaces) {
            for (int face = 0; face < mm8::kClassFaceCount; ++face) {
                if (mm8::portraitRules().nativeClasses[face] == (model.classes[slot] & ~1)) {
                    body.uCurrentFace = face;
                    break;
                }
            }
            GameUI_ReloadPlayerPortraits(slot, body.uCurrentFace);
        }
        if (!model.eligible[slot])
            body.conditions.set(CONDITION_PARALYZED, pParty->GetPlayingTime());
    }
    pParty->setActiveCharacterIndex(0);
}
std::vector<int> candidates(unsigned mask, const PartyModel &model) {
    int last = -1;
    for (int bit = 0; bit < 10; ++bit)
        if (mask & (1u << bit))
            last = bit;
    std::vector<int> result;
    for (int slot = 0; slot < roster.size(); ++slot) {
        const bool matches = last < 0 ? false : last < 8 ? model.classes[slot] / 2 == last :
            (model.faces[slot] == 0) == (last == 8);
        if (model.eligible[slot] && matches)
            result.push_back(slot);
    }
    if (result.empty()) {
        for (int slot = 0; slot < roster.size(); ++slot)
            if (model.eligible[slot])
                result.push_back(slot);
    }
    return result; // Native425BC7 resets the candidates for each set bit, then425C66 supplies fallback.
}
class CandidateRandom final : public RandomEngine {
 public:
    int requested = 0, calls = 0, bound = 0;
    float randomFloat() override { return 0.5f; }
    int random(int hi) override { ++calls; bound = hi; return std::min(requested, hi - 1); }
    int peek(int hi) const override { return std::min(requested, hi - 1); }
    void seed(int) override { calls = bound = 0; }
};
class ContactRandom final : public RandomEngine {
 public:
    float randomFloat() override { return 0.5f; }
    int random(int hi) override { return hi <= 5 ? 0 : hi - 1; }
    int peek(int hi) const override { return hi <= 5 ? 0 : hi - 1; }
    void seed(int) override {}
};
void reset(EngineController &game) {
    game.goToGame();
    if (pParty->bTurnBasedModeOn) {
        game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
        game.tick();
    }
    ASSERT_FALSE(pParty->bTurnBasedModeOn);
    for (auto &actor : pActors)
        actor.aiState = Removed;
    for (auto &sprite : pSpriteObjects)
        sprite.uObjectDescID = 0;
    pParty->pPartyBuffs.fill(SpellBuff{});
    game.teleportTo(engine->_currentLoadedMapId, {13858, -19595, 1}, 90);
}
void preferenceContact(EngineController &game, unsigned mask, int preferred, int slot, bool authored, bool sex = false) {
    ASSERT_NO_FATAL_FAILURE(reset(game));
    PartyModel model;
    model.classes.fill(preferred == 4 ? 0 : 4);
    model.classes[slot] = preferred;
    model.faces.fill(sex ? 1 : 0);
    if (sex) {
        model.classes.fill(0);
        model.faces[slot] = mask == 0x100 ? 0 : 1;
        if (mask == 0x200) {
            model.faces.fill(0);
            model.faces[slot] = 1;
        }
    }
    if (mask == 3) {
        model.classes.fill(4);
        model.classes[0] = 0;
        model.classes[slot] = 2;
    }
    members(model, !sex);
    if (sex) {
        for (int member = 0; member < roster.size(); ++member)
            GameUI_ReloadPlayerPortraits(member, pParty->pCharacters[member].uCurrentFace);
    }
    engine->config->debug.NoDamage.setValue(false);
    const std::array<std::pair<unsigned, int>, 8> sources = {{{1, 46}, {2, 52}, {4, 190}, {8, 91},
        {16, 58}, {128, 43}, {256, 100}, {512, 169}}};
    int native = 4;
    for (auto [bit, id] : sources)
        if (mask == bit)
            native = id;
    const int actor = game.spawnMonster(ahead(200), static_cast<MonsterId>(native), SPAWN_STATIONARY)->id;
    auto &source = pActors[actor].monsterInfo;
    if (authored) {
        ASSERT_EQ(std::to_underlying(source.attackPreferences), mask);
    } else {
        source.attackPreferences = static_cast<MonsterAttackPreference>(mask); // Declared supported mask, no natural source credit.
    }
    source.spell1UseChance = source.spell2UseChance = source.attack2Chance = 0; // Isolate the original primary attack, not its spell choice.
    const auto items = ore_test::ownedItems(*pParty);
    const auto gold = pParty->GetGold();
    ContactRandom random;
    ScopedRollback<RandomEngine *> guard(&grng, &random);
    for (int frame = 0; frame < 800; ++frame) {
        game.tick(); // Genuine AI windup, completion and victim selection, no supplied target or impact.
        const bool hit = std::ranges::any_of(pParty->pCharacters, [](const Character &body) { return body.health < 1000000; });
        if (hit)
            break;
    }
    for (int member = 0; member < roster.size(); ++member) {
        if (member == slot) {
            EXPECT_LT(pParty->pCharacters[member].health, 1000000);
        } else {
            EXPECT_EQ(pParty->pCharacters[member].health, 1000000);
        }
    }
    EXPECT_EQ(ore_test::ownedItems(*pParty), items);
    EXPECT_EQ(pParty->GetGold(), gold);
    pActors[actor].aiState = Removed;
}
void morale(EngineController &game, MonsterId native, int hp, bool flee, bool turns) {
    ASSERT_NO_FATAL_FAILURE(reset(game));
    members(PartyModel{}, true);
    engine->config->debug.NoDamage.setValue(true); // Survival only, target choice, state and movement stay real.
    const int actor = game.spawnMonster(ahead(1500), native)->id;
    const auto original = pMonsterStats->infos[native];
    ASSERT_EQ(pActors[actor].monsterInfo.aiType, original.aiType);
    pActors[actor].hp = hp; // Explicit morale-health prerequisite, native maximum and AI policy stay unchanged.
    // spawnMonster draws one full-HP frame. Supply readiness only after HP, before the actual next AI decision.
    pActors[actor].monsterInfo.recoveryTime = 0_ticks;
    pActors[actor].currentActionTime = pActors[actor].currentActionLength = 0_ticks;
    pActors[actor].aiState = Standing;
    pActors[actor].velocity = {0, 0, 0};
    pActors[actor].attributes &= ~ACTOR_FLEEING;
    const float before = (pActors[actor].pos - pParty->pos).length();
    bool fled = false;
    if (turns) {
        game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
        game.tick();
        ASSERT_TRUE(pParty->bTurnBasedModeOn);
    }
    for (int frame = 0; frame < 1000; ++frame) {
        if (turns && (pTurnEngine->turn_stage == TE_MOVEMENT ||
            pTurnEngine->turn_stage == TE_ATTACK && pParty->hasActiveCharacter() && !pParty->activeCharacter().timeToRecovery))
            game.pressAndReleaseKey(PlatformKey::KEY_B); // Ordinary Pass finishes player movement or advances its attack phase.
        game.tick();
        fled = fled || pActors[actor].aiState == Fleeing;
        if (std::abs((pActors[actor].pos - pParty->pos).length() - before) > 128)
            break;
    }
    EXPECT_EQ(fled, flee);
    EXPECT_EQ((pActors[actor].pos - pParty->pos).length() > before, flee);
    EXPECT_GT(std::abs((pActors[actor].pos - pParty->pos).length() - before), 128);
    EXPECT_EQ(pActors[actor].monsterInfo.aiType, original.aiType);
    EXPECT_EQ(pActors[actor].monsterInfo.hp, original.hp);
    EXPECT_EQ(pActors[actor].hp, hp);
    pActors[actor].aiState = Removed;
    ASSERT_NO_FATAL_FAILURE(reset(game));
}
} // namespace native_actor_domains

GAME_TEST(MM8NativeActorDomains, FiniteTemplatesFactionsPreferenceCandidatesAndActualDualModeMoraleShareOneGame) {
    namespace nd = native_actor_domains;
    ASSERT_NO_FATAL_FAILURE(enterEmptyPlane(game));
    const Character prototype = pParty->pCharacters[0];
    for (size_t roster : nd::roster)
        if (roster)
            pParty->pCharacters.rosterAt(roster) = prototype; // Explicit retained occupancy, not recruitment.
    pParty->pCharacters.setActiveRosterIds(nd::roster);
    GameUI_LoadPlayerPortraitsAndVoices(); // Publish all five HUD owners before any later world frame or portrait swap.
    int variants = 0;
    for (const auto &info : pMonsterStats->infos) {
        if (info.name.empty())
            continue;
        ++variants;
        const int native = std::to_underlying(info.id);
        EXPECT_GE(native, 1);
        EXPECT_LE(native, 198);
        EXPECT_EQ(std::to_underlying(monsterTypeForMonsterId(info.id)), (native - 1) / 3 + 1);
        EXPECT_EQ(std::to_underlying(monsterTierForMonsterId(info.id)), (native - 1) % 3);
    }
    EXPECT_EQ(variants, 198);
    std::array<std::array<int, 67>, 67> reference{};
    int rawRow = 0, cells = 0;
    const Blob original = engine->resources()->eventsData("hostile.txt");
    for (auto line : split(original.str()).by("\r\n").drop(1).skip("")) {
        int column = 0;
        for (auto value : split(line).by('\t').drop(1)) {
            if (value.empty())
                break;
            ASSERT_LT(rawRow, 67);
            ASSERT_LT(column, 67);
            reference[column++][rawRow] = std::stoi(std::string(value)); // Original4533C3 advances89bytes per raw column.
            ++cells;
        }
        if (column)
            ++rawRow;
    }
    ASSERT_EQ(rawRow, 67);
    ASSERT_EQ(cells, 4489);
    Actor source, target;
    int relations = 0;
    for (int from = 0; from < 67; ++from) {
        source.hostilityGroup = static_cast<MonsterType>(from);
        for (int to = 0; to < 67; ++to) {
            SCOPED_TRACE(fmt::format("Direct native relation {}->{}", from, to));
            target.hostilityGroup = static_cast<MonsterType>(to);
            const int expected = from == 0 && reference[to][0] != 0 ? 4 : reference[from][to];
            EXPECT_EQ(std::to_underlying(source.GetActorsRelation(&target)), expected);
            ++relations;
        }
    }
    nd::PartyModel model;
    nd::members(model);
    nd::CandidateRandom random;
    int methods = 0, classMethods = 0;
    for (int nativeClass = 0; nativeClass < 16; ++nativeClass) {
        pParty->pCharacters[0].classType = *mm8::engineClass(nativeClass);
        for (int bit = 0; bit < 10; ++bit) {
            const bool expected = bit < 8 ? nativeClass == 2 * bit || nativeClass == 2 * bit + 1 : bit == 8;
            EXPECT_EQ(pParty->pCharacters[0].matchesAttackPreference(static_cast<MonsterAttackPreference>(1u << bit)), expected);
            ++classMethods;
        }
    }
    nd::members(model); // Restore the declared candidate-party model after direct base/promotion class observations.
    game.runGameRoutine([&] {
        ScopedRollback<RandomEngine *> guard(&grng, &random);
        Actor selector;
        for (unsigned mask = 0; mask < 1024; ++mask) {
            SCOPED_TRACE(fmt::format("Direct supported native mask{}", mask));
            selector.monsterInfo.attackPreferences = static_cast<MonsterAttackPreference>(mask);
            const auto expected = nd::candidates(mask, model);
            for (int index : {0, static_cast<int>(expected.size()) - 1}) {
                random.requested = index;
                random.calls = random.bound = 0;
                const int actual = stru_50C198.which_player_to_attack(&selector);
                EXPECT_EQ(random.calls, 1);
                EXPECT_EQ(random.bound, expected.size());
                EXPECT_EQ(actual, expected[index]);
                ++methods;
            }
        }
        for (Condition blocked : {CONDITION_PARALYZED, CONDITION_UNCONSCIOUS, CONDITION_DEAD, CONDITION_PETRIFIED, CONDITION_ERADICATED}) {
            SCOPED_TRACE(std::to_underlying(blocked));
            pParty->pCharacters[1].conditions.set(blocked, pParty->GetPlayingTime());
            model.eligible[1] = false;
            for (unsigned mask : {2u, 3u, 0u}) {
                selector.monsterInfo.attackPreferences = static_cast<MonsterAttackPreference>(mask);
                const auto expected = nd::candidates(mask, model);
                random.requested = static_cast<int>(expected.size()) - 1;
                random.calls = random.bound = 0;
                EXPECT_EQ(stru_50C198.which_player_to_attack(&selector), expected.back());
                EXPECT_EQ(random.bound, expected.size());
                ++methods;
            }
            pParty->pCharacters[1].conditions.resetAll();
            model.eligible[1] = true;
        }
    });
    int contacts = 0;
    for (const auto [mask, clazz] : {std::pair{1u, 0}, std::pair{2u, 2}, std::pair{4u, 4}, std::pair{8u, 6},
            std::pair{16u, 8}, std::pair{128u, 14}})
        for (int slot : {0, 4}) {
            SCOPED_TRACE(fmt::format("Authored native preference{} occupied{}", mask, slot));
            ASSERT_NO_FATAL_FAILURE(nd::preferenceContact(game, mask, clazz, slot, true));
            ++contacts;
        }
    for (unsigned mask : {256u, 512u})
        for (int slot : {0, 4}) {
            SCOPED_TRACE(fmt::format("Authored native face preference{} occupied{}", mask, slot));
            ASSERT_NO_FATAL_FAILURE(nd::preferenceContact(game, mask, 0, slot, true, true));
            ++contacts;
        }
    for (const auto [mask, clazz] : {std::pair{32u, 10}, std::pair{64u, 12}, std::pair{3u, 2}}) {
        SCOPED_TRACE(fmt::format("Declared supported preference{}", mask));
        ASSERT_NO_FATAL_FAILURE(nd::preferenceContact(game, mask, clazz, 4, false));
        ++contacts;
    }
    struct Morale { int native, health; bool flee; };
    const std::array rows = {Morale{1, 1, true}, Morale{4, 2, true}, Morale{4, 3, false},
        Morale{10, 8, true}, Morale{10, 9, false}, Morale{31, 1, false}};
    int moraleRows = 0;
    for (bool turns : {false, true})
        for (const auto &row : rows) {
            SCOPED_TRACE(fmt::format("Actual native morale body{} hp{} turns{}", row.native, row.health, turns));
            ASSERT_NO_FATAL_FAILURE(nd::morale(game, static_cast<MonsterId>(row.native), row.health, row.flee, turns));
            ++moraleRows;
        }
    EXPECT_EQ(classMethods, 160);
    EXPECT_EQ(methods, 2063);
    EXPECT_EQ(contacts, 19);
    EXPECT_EQ(moraleRows, 12);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("native_template_identity_observations", variants);
    testing::Test::RecordProperty("direct_native_relation_consumer_observations", relations);
    testing::Test::RecordProperty("direct_native_class_preference_observations", classMethods);
    testing::Test::RecordProperty("direct_supported_preference_candidate_observations", methods);
    testing::Test::RecordProperty("actual_native_and_declared_preference_contacts", contacts);
    testing::Test::RecordProperty("actual_dual_mode_morale_rows", moraleRows);
    testing::Test::RecordProperty("native_integer_equality_morale_boundary_disposition", "open until native precision control is pinned");
}


namespace native_actor_programs {
class ProgramRandom final : public RandomEngine {
 public:
    float randomFloat() override { return 0.5f; }
    int random(int hi) override { return peek(hi); }
    int peek(int hi) const override { return hi <= 10 ? std::min(1, hi - 1) : hi - 1; }
    void seed(int) override {}
};
struct Packet {
    SpriteId type;
    Vec3f position, velocity;
    int facing;
    friend bool operator==(const Packet &, const Packet &) = default;
};
void reset(EngineController &game) {
    ASSERT_TRUE(attackList.empty());
    ASSERT_NO_FATAL_FAILURE(native_actor_domains::reset(game));
    engine->config->debug.NoDamage.setValue(false);
    auto &hero = pParty->pCharacters[0];
    hero.conditions.resetAll();
    hero.inventory.clear();
    hero.pCharacterBuffs.fill(SpellBuff{});
    hero.mm8CharacterBuffs.fill(SpellBuff{});
    hero._stats.fill(13);
    hero._statBonuses.fill(0);
    hero._stats[ATTRIBUTE_ACCURACY] = 2000;
    hero._melee_dmg_bonus = 100; // Declared deterministic lethal input, not earned equipment or training.
    hero.health = 1000000;
    hero.timeToRecovery = 0_ticks;
    pParty->setActiveCharacterIndex(0);
}
void ready(int id) {
    auto &actor = pActors[id];
    actor.monsterInfo.recoveryTime = 0_ticks;
    actor.currentActionTime = actor.currentActionLength = 0_ticks;
    actor.aiState = Standing;
    actor.velocity = {};
}
void hold(int id) {
    ASSERT_TRUE(pActors[id].buffs[ACTOR_BUFF_PARALYZED].Apply(
        pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_MASTER, 1, 0, -1));
}
} // namespace native_actor_programs

GAME_TEST(MM8NativeActorPrograms, OriginalHealAdmissionMultishotAndEarnedDeathSourcesShareOneGame) {
    namespace np = native_actor_programs;
    ASSERT_NO_FATAL_FAILURE(enterEmptyPlane(game, CLASS_MM8_KNIGHT));
    np::ProgramRandom random;
    ScopedRollback<RandomEngine *> guard(&grng, &random);
    int healRows = 0, shotRows = 0, deathRows = 0;
    struct Heal { int native, rank; Mastery mastery; };
    const std::array heals = {Heal{46, 5, MASTERY_EXPERT}, Heal{47, 7, MASTERY_MASTER}, Heal{48, 11, MASTERY_GRANDMASTER}};
    for (const auto &row : heals) {
        for (int mode = 0; mode < 3; ++mode) {
            SCOPED_TRACE(fmt::format("Original Heal body{} mode{}", row.native, mode));
            ASSERT_NO_FATAL_FAILURE(np::reset(game));
            const int actor = game.spawnMonster(ahead(1000), static_cast<MonsterId>(row.native), SPAWN_STATIONARY)->id;
            auto &source = pActors[actor];
            ASSERT_EQ(source.monsterInfo.spell2Id, SPELL_BODY_FIRST_AID);
            ASSERT_EQ(source.monsterInfo.spell2SkillMastery, CombinedSkillValue(row.rank, row.mastery));
            ASSERT_GT(source.monsterInfo.spell2UseChance, 0);
            source.monsterInfo.spell1UseChance = source.monsterInfo.attack2Chance = 0;
            source.monsterInfo.spell2UseChance = 100; // Isolate the original second-slot payload, not its natural random chance.
            const int full = source.monsterInfo.hp;
            const int healing = 5 + row.rank * 2; // Native405A20/451720 rolls rank dice, scripted interior face2.
            ASSERT_GT(full, healing + 5);
            const int before = mode == 0 ? full - healing - 3 : mode == 1 ? full - 1 : full;
            source.hp = before;
            np::ready(actor); // Supply readiness after the HP fixture, before the next ordinary AI decision.
            auto state = actorTapes.aiState(actor);
            auto health = actorTapes.hp(actor);
            auto partyHealth = charTapes.hp(0);
            test.startTaping();
            game.tick();
            for (int frame = 0; frame < 1200; ++frame) {
                if (mode < 2 ? health.back() != before : partyHealth.back() < partyHealth.front())
                    break;
                game.tick();
            }
            if (mode < 2) {
                EXPECT_CONTAINS(state, AttackingRanged4);
                EXPECT_EQ(health, tape(before, std::min(full, before + healing)));
            } else {
                EXPECT_FALSE(state.contains(AttackingRanged4));
                EXPECT_CONTAINS(state, AttackingRanged1);
                EXPECT_EQ(health, tape(full));
                EXPECT_LT(partyHealth.delta(), 0); // Healthy refusal must reach a real primary fallback, not an idle fixture.
            }
            test.stopTaping();
            pActors[actor].aiState = Removed;
            ++healRows;
        }
    }
    for (int native : {110, 111}) {
        SCOPED_TRACE(fmt::format("Original primary shot body{}", native));
        ASSERT_NO_FATAL_FAILURE(np::reset(game));
        const int actor = game.spawnMonster(ahead(1400), static_cast<MonsterId>(native), SPAWN_STATIONARY)->id;
        auto &source = pActors[actor];
        const int count = native == 111 ? 3 : 1;
        const auto missile = source.monsterInfo.attack1MissileType;
        ASSERT_EQ(missile, native == 111 ? MONSTER_PROJECTILE_AIR_BOLT : MONSTER_PROJECTILE_FIRE_BOLT);
        const auto projectile = spriteForMonsterProjectile(missile);
        ASSERT_EQ(source.monsterInfo.specialAbilityType, count == 3 ? MONSTER_SPECIAL_ABILITY_MULTI_SHOT : MONSTER_SPECIAL_ABILITY_NONE);
        if (count == 3)
            ASSERT_EQ(source.monsterInfo.specialAbilityDamageDiceBonus, 3);
        source.monsterInfo.spell1UseChance = source.monsterInfo.spell2UseChance = source.monsterInfo.attack2Chance = 0;
        np::ready(actor);
        auto state = actorTapes.aiState(actor);
        auto health = charTapes.hp(0);
        auto flights = tapes.custom([actor, projectile] {
            std::vector<np::Packet> result;
            for (const auto &sprite : pSpriteObjects) {
                if (sprite.uObjectDescID && sprite.spell_caster_pid == Pid::actor(actor) && sprite.spriteId == projectile) {
                    EXPECT_EQ(sprite.spellCasterAbility, ABILITY_ATTACK1);
                    EXPECT_EQ(sprite.uSpellID, SPELL_NONE);
                    result.push_back({sprite.spriteId, sprite.vPosition, sprite.vVelocity, sprite.uFacing});
                }
            }
            return result;
        });
        test.startTaping();
        game.tick();
        for (int frame = 0; frame < 1200 && flights.back().size() != count; ++frame)
            game.tick();
        ASSERT_EQ(flights.back().size(), count);
        EXPECT_CONTAINS(state, AttackingRanged1);
        const auto launch = flights.back();
        ASSERT_NO_FATAL_FAILURE(np::hold(actor)); // Freeze only later volleys, first launch and flying packets remain runtime-owned.
        const int facing = launch[0].facing;
        for (int ray = 0; ray < count; ++ray) {
            const auto &packet = launch[ray];
            const int yaw = facing + (ray == 1 ? 30 : ray == 2 ? -30 : 0);
            const float horizontal = std::hypot(packet.velocity.x, packet.velocity.y);
            ASSERT_GT(horizontal, 0);
            EXPECT_NEAR(packet.velocity.x / horizontal, TrigLUT.cos(yaw), 0.02f);
            EXPECT_NEAR(packet.velocity.y / horizontal, TrigLUT.sin(yaw), 0.02f);
            EXPECT_EQ(packet.facing, facing); // Original packet facing stays central while Create receives each ray's yaw.
        }
        for (int frame = 0; frame < 1200 && health.delta() == 0; ++frame)
            game.tick();
        EXPECT_LT(health.delta(), 0);
        test.stopTaping();
        pActors[actor].aiState = Removed;
        ++shotRows;
    }
    for (int native : {142, 143, 144, 160, 161, 162, 110}) {
        SCOPED_TRACE(fmt::format("Earned original death body{}", native));
        ASSERT_NO_FATAL_FAILURE(np::reset(game));
        const bool explosive = native != 110;
        const auto original = pMonsterStats->infos[static_cast<MonsterId>(native)];
        ASSERT_EQ(original.specialAbilityType, explosive ? MONSTER_SPECIAL_ABILITY_EXPLODE : MONSTER_SPECIAL_ABILITY_NONE);
        if (explosive)
            ASSERT_EQ(original.field_3C_some_special_attack, std::to_underlying(DAMAGE_PHYSICAL));
        const int actor = game.spawnMonster(ahead(200), static_cast<MonsterId>(native), SPAWN_STATIONARY)->id;
        ASSERT_NO_FATAL_FAILURE(np::hold(actor));
        pActors[actor].monsterInfo.spell1UseChance = pActors[actor].monsterInfo.spell2UseChance = 0;
        pActors[actor].group = 900;
        const Vec3f center = pActors[actor].pos + Vec3f(0, 0, pActors[actor].height * .75f);
        std::array<int, 4> observers{};
        for (int role = 0; role < observers.size(); ++role) {
            const Vec3f position = aside(role == 2 ? 2000 : 250, role == 0 ? 180 : role == 1 ? -180 : role == 3 ? 300 : 0);
            const int observer = game.spawnMonster(position, MM8_MONSTER_LIZARDMAN_SOLDIER, SPAWN_STATIONARY)->id;
            observers[role] = observer;
            auto &body = pActors[observer];
            body.hp = body.monsterInfo.hp = 10000; // Durable, zero-AC/resistance receiving fixtures, not natural monster growth.
            body.monsterInfo.ac = body.monsterInfo.resPhysical = 0;
            ASSERT_NO_FATAL_FAILURE(np::hold(observer));
            if (role == 3) {
                body.group = 900; // Same-group friendly negative, with no Berserk state.
            } else {
                ASSERT_TRUE(body.buffs[ACTOR_BUFF_BERSERK].Apply(
                    pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_MASTER, 1, 0, -1));
            }
            if (role == 1)
                body.monsterInfo.resPhysical = 200; // Native monster physical immunity sentinel.
            EXPECT_EQ(pActors[actor].GetActorsRelation(&body) != HOSTILITY_FRIENDLY, role != 3);
            const float distance = (body.pos + Vec3f(0, 0, body.height / 2) - center).length();
            if (role == 2) {
                EXPECT_GT(distance, 512 + body.radius);
            } else {
                EXPECT_LT(distance, 512 + body.radius);
                ASSERT_TRUE(Check_LineOfSight(body.pos + Vec3f(0, 0, 50), center));
            }
        }
        pActors[actor].hp = 1; // Softening prerequisite, only the ordinary player input below earns death.
        pActors[actor].monsterInfo.ac = 0;
        pActors[actor].monsterInfo.resPhysical = 0;
        auto state = actorTapes.aiState(actor);
        auto health = charTapes.hp(0);
        auto receivers = tapes.custom([observers] {
            std::vector<int> result;
            for (int id : observers)
                result.push_back(pActors[id].hp);
            return result;
        });
        auto deliveries = tapes.custom([observers] {
            std::vector<Pid> result;
            for (int id : observers)
                result.push_back(pActors[id].lastCharacterIdToHit);
            return result;
        });
        auto packets = tapes.custom([actor, center] {
            std::vector<SpriteId> result;
            for (const auto &sprite : pSpriteObjects) {
                if (sprite.uObjectDescID && sprite.spell_caster_pid == Pid::actor(actor) &&
                    (sprite.spriteId == SPRITE_OBJECT_EXPLODE || sprite.spriteId == SPRITE_OBJECT_EXPLODE_IMPACT)) {
                    EXPECT_EQ(sprite.spellCasterAbility, ABILITY_SPECIAL);
                    EXPECT_EQ(sprite.uSpellID, SPELL_NONE);
                    EXPECT_NEAR((sprite.vPosition - center).length(), 0, 1);
                    result.push_back(sprite.spriteId);
                }
            }
            return result;
        });
        test.startTaping();
        game.tick();
        game.pointMouseAtActor(actor);
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        for (int frame = 0; frame < 300 && pActors[actor].aiState != Dying && pActors[actor].aiState != Dead; ++frame)
            game.tick();
        ASSERT_TRUE(pActors[actor].aiState == Dying || pActors[actor].aiState == Dead);
        game.tick(120); // Ordinary zero-speed sprite expiry/impact and frame-owned AoE settlement.
        EXPECT_TRUE(state.contains(Dying) || state.contains(Dead));
        const auto emitted = packets.flatten();
        if (explosive) {
            // Frame-end tapes can first see601 after earned death and zero-speed impact settle in the same tick.
            // Native403169/404A87 proves the600producer, this observation claims only its retained601packet.
            EXPECT_CONTAINS(emitted, SPRITE_OBJECT_EXPLODE_IMPACT);
            const int damage = original.specialAbilityDamageDiceRolls * 2 + original.specialAbilityDamageDiceBonus;
            EXPECT_EQ(receivers.back()[0], 10000 - damage); // Native437880 passes retained packet4 to the hostile actor consumer.
            const int primary = original.attack1DamageDiceRolls * 2 + original.attack1DamageBonus;
            EXPECT_EQ(health.delta(), -primary); // Native46C042 queues ability0 for party receiving, distinct from actor4.
        } else {
            EXPECT_TRUE(emitted.empty());
            EXPECT_EQ(receivers.back()[0], 10000);
            EXPECT_EQ(health.delta(), 0);
        }
        for (int role = 0; role < observers.size(); ++role) {
            EXPECT_FALSE(deliveries.front()[role]);
            EXPECT_EQ(deliveries.back()[role], explosive && role < 2 ? Pid::actor(actor) : Pid());
            if (role)
                EXPECT_EQ(receivers.back()[role], 10000); // Physical-immune, far hostile and friendly each remain untouched.
        }
        EXPECT_EQ(pActors[actor].monsterInfo.specialAbilityDamageDiceRolls, original.specialAbilityDamageDiceRolls);
        EXPECT_EQ(pActors[actor].monsterInfo.specialAbilityDamageDiceSides, original.specialAbilityDamageDiceSides);
        ASSERT_TRUE(attackList.empty());
        const auto settled = receivers.back();
        const int partySettled = health.back();
        game.tick(80);
        EXPECT_EQ(receivers.back(), settled);
        EXPECT_EQ(health.back(), partySettled);
        test.stopTaping();
        ++deathRows;
    }
    EXPECT_EQ(healRows, 9);
    EXPECT_EQ(shotRows, 2);
    EXPECT_EQ(deathRows, 7);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_authored_heal_admission_and_cap_rows", healRows);
    testing::Test::RecordProperty("actual_authored_multishot_and_single_source_rows", shotRows);
    testing::Test::RecordProperty("actual_earned_original_death_source_rows", deathRows);
    testing::Test::RecordProperty("actual_native_program_source_episodes", healRows + shotRows + deathRows);
    testing::Test::RecordProperty("faction_prerequisite", "Declared Berserk receiving actors, not natural family48 hostility");
}


namespace native_actor_specials {
class OnsetRandom final : public RandomEngine {
 public:
    float randomFloat() override { return 0.5f; }
    int random(int hi) override { return peek(hi); }
    int peek(int hi) const override { return hi == 100 ? 0 : std::min(29, hi - 1); }
    void seed(int) override {}
};
} // namespace native_actor_specials

GAME_TEST(MM8NativeActorPrograms, EightRemainingOriginalSpecialSourcesReachTheirSelectedOnsetAndPhysicalOwnerFromOneGame) {
    ASSERT_NO_FATAL_FAILURE(enterEmptyPlane(game, CLASS_MM8_CLERIC));
    native_actor_specials::OnsetRandom random;
    ScopedRollback<RandomEngine *> guard(&grng, &random);
    struct Row { int native; MonsterSpecialAttack special; Condition condition; bool broken; };
    const std::array rows = {Row{10, SPECIAL_ATTACK_BREAK_ANY, CONDITION_GOOD, true},
        Row{11, SPECIAL_ATTACK_BREAK_ARMOR, CONDITION_GOOD, true},
        Row{34, SPECIAL_ATTACK_DISEASE_WEAK, CONDITION_DISEASE_WEAK, false},
        Row{35, SPECIAL_ATTACK_DISEASE_MEDIUM, CONDITION_DISEASE_MEDIUM, false},
        Row{53, SPECIAL_ATTACK_MANA_DRAIN, CONDITION_GOOD, false},
        Row{151, SPECIAL_ATTACK_FEAR, CONDITION_FEAR, false},
        Row{87, SPECIAL_ATTACK_CURSE, CONDITION_CURSED, false},
        Row{152, SPECIAL_ATTACK_INSANE, CONDITION_INSANE, false}};
    int onsets = 0;
    auto delivered = tapes.specialAttacks(); // One call observer for the whole initialized source matrix.
    auto sounds = tapes.sounds();
    for (const auto &row : rows) {
        SCOPED_TRACE(fmt::format("Original special body{} kind{}", row.native, std::to_underlying(row.special)));
        ASSERT_NO_FATAL_FAILURE(native_actor_programs::reset(game));
        auto &hero = pParty->pCharacters[0];
        hero.uLevel = 40; // Declared legal mana capacity, no training or progression claim.
        ASSERT_GE(hero.GetMaxMana(), 17);
        hero.mana = 17;
        ASSERT_EQ(hero.GetActualLuck(), 13);
        ASSERT_EQ(hero.GetActualPersonality(), 13);
        ASSERT_EQ(hero.GetActualEndurance(), 13);
        ASSERT_EQ(hero.GetActualResistance(ATTRIBUTE_RESIST_MIND), 0);
        ASSERT_EQ(pParty->pCharacters.rosterIdAt(0), 0);
        if (row.broken) {
            ItemId id = static_cast<ItemId>(1);
            if (row.special == SPECIAL_ATTACK_BREAK_ARMOR) {
                id = ITEM_NULL;
                for (int native = 1; native <= 151; ++native) {
                    const Item candidate(static_cast<ItemId>(native));
                    if (candidate.type() == ITEM_TYPE_ARMOUR && candidate.skill() == SKILL_LEATHER) {
                        id = candidate.itemId;
                        break;
                    }
                }
                ASSERT_NE(id, ITEM_NULL);
                ASSERT_TRUE(hero.CanEquip_RaceAndAlignmentCheck(id));
                ASSERT_GE(hero.maxSkillMastery(SKILL_LEATHER), MASTERY_NOVICE);
                hero.setSkillValue(SKILL_LEATHER, CombinedSkillValue::novice(1)); // Supplied legal armor prerequisite.
            }
            Item item;
            mm8::setItemIdIntoNull(&item, id, std::to_underlying(ITEM_IDENTIFIED));
            if (row.special == SPECIAL_ATTACK_BREAK_ARMOR) {
                ASSERT_TRUE(hero.inventory.tryEquip(ITEM_SLOT_ARMOUR, item,
                    {id, mm8::liveInventoryContext().definition(id).footprint}));
            } else {
                ASSERT_TRUE(hero.inventory.tryAdd(item)); // Break Any must reach its real bag candidate, not a substituted worn item.
            }
        }
        const auto owned = ore_test::ownedItems(*pParty);
        auto expectedOwned = owned;
        if (row.broken) {
            ASSERT_EQ(expectedOwned[0].size(), 1);
            auto &record = expectedOwned[0][0];
            record.setRawDword(MM8ItemDword::FLAGS, record.rawDword(MM8ItemDword::FLAGS) | std::to_underlying(ITEM_BROKEN));
        }
        const auto &original = pMonsterStats->infos[static_cast<MonsterId>(row.native)];
        ASSERT_EQ(original.specialAttackType, row.special);
        ASSERT_EQ(original.specialAttackLevel, 1);
        ASSERT_GT(original.level * original.specialAttackLevel, 0);
        ASSERT_EQ(original.attack1MissileType, MONSTER_PROJECTILE_NONE);
        const int actor = game.spawnMonster(ahead(200), original.id, SPAWN_STATIONARY)->id;
        auto &source = pActors[actor];
        source.monsterInfo.spell1UseChance = source.monsterInfo.spell2UseChance = source.monsterInfo.attack2Chance = 0;
        native_actor_programs::ready(actor); // Choice and readiness only, keep original special, multiplier and source level.
        ASSERT_EQ(source.monsterInfo.specialAttackType, original.specialAttackType);
        ASSERT_EQ(source.monsterInfo.specialAttackLevel, original.specialAttackLevel);
        ASSERT_EQ(source.monsterInfo.level, original.level);
        const size_t priorDeliveries = delivered.flatten().size();
        const auto priorStarCues = std::ranges::count(sounds.flatten(), static_cast<SoundId>(155));
        auto state = actorTapes.aiState(actor);
        auto health = charTapes.hp(0);
        auto mana = charTapes.mp(0);
        auto inactiveMana = tapes.custom([] {
            std::vector<int> result;
            for (size_t roster = 1; roster < pParty->pCharacters.rosterSize(); ++roster)
                result.push_back(pParty->pCharacters.rosterAt(roster).mana);
            return result;
        });
        auto inactiveConditions = tapes.custom([] {
            std::vector<Time> result;
            for (size_t roster = 1; roster < pParty->pCharacters.rosterSize(); ++roster)
                for (Condition condition : allConditions())
                    if (condition != CONDITION_GOOD)
                        result.push_back(pParty->pCharacters.rosterAt(roster).conditions.get(condition));
            return result;
        });
        const Time before = pParty->GetPlayingTime();
        test.startTaping();
        game.tick();
        for (int frame = 0; frame < 1500 && delivered.flatten().size() == priorDeliveries; ++frame)
            game.tick();
        ASSERT_EQ(delivered.flatten().size(), priorDeliveries + 1);
        EXPECT_EQ(delivered.flatten().back(), row.special);
        EXPECT_CONTAINS(state, AttackingMelee);
        EXPECT_LT(health.delta(), 0);
        ASSERT_NO_FATAL_FAILURE(native_actor_programs::hold(actor));
        for (Condition condition : allConditions()) {
            if (condition == CONDITION_GOOD)
                continue;
            EXPECT_EQ(hero.conditions.has(condition), condition == row.condition);
            if (condition == row.condition)
                EXPECT_GE(hero.conditions.get(condition), before);
        }
        // Selected shared M29 corrects original Disease1->severe and Disease2/3->no effect, this is no native-off claim.
        EXPECT_EQ(ore_test::ownedItems(*pParty), expectedOwned);
        if (row.broken) {
            EXPECT_EQ(std::ranges::count(sounds.flatten(), static_cast<SoundId>(155)), priorStarCues + 1);
            EXPECT_MISSES(sounds.flatten(), SOUND_metal_vs_metal03h);
        }
        EXPECT_EQ(mana, row.special == SPECIAL_ATTACK_MANA_DRAIN ? tape(17, 0) : tape(17));
        EXPECT_EQ(inactiveMana, tape(inactiveMana.front()));
        EXPECT_EQ(inactiveConditions, tape(inactiveConditions.front()));
        game.tick(10);
        EXPECT_EQ(delivered.flatten().size(), priorDeliveries + 1);
        EXPECT_EQ(delivered.flatten().back(), row.special);
        EXPECT_EQ(ore_test::ownedItems(*pParty), expectedOwned);
        test.stopTaping();
        pActors[actor].aiState = Removed;
        ++onsets;
    }
    EXPECT_EQ(onsets, 8);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_remaining_original_special_source_onsets", onsets);
    testing::Test::RecordProperty("native_disease_disposition", "Selected inherited M29 correction, no unpatched disease parity claim");
    testing::Test::RecordProperty("source_scope", "Original special type, source level and multiplier, declared primary choice and legal victim prerequisites");
}


namespace native_actor_carriers {
struct Packet {
    Vec3f initialPosition, velocity;
    int facing;
    friend bool operator==(const Packet &, const Packet &) = default;
};
} // namespace native_actor_carriers

GAME_TEST(MM8NativeActorPrograms, OriginalSparksAndRangedSpecialAdmissionUseThreeActualSourcesInOneGame) {
    ASSERT_NO_FATAL_FAILURE(enterEmptyPlane(game, CLASS_MM8_CLERIC));
    native_actor_specials::OnsetRandom random;
    ScopedRollback<RandomEngine *> guard(&grng, &random);
    auto specials = tapes.specialAttacks(); // One observer for all three source episodes.
    int sources = 0;
    for (int mode = 0; mode < 3; ++mode) {
        SCOPED_TRACE(fmt::format("Original ranged carrier mode{}", mode));
        ASSERT_NO_FATAL_FAILURE(native_actor_programs::reset(game));
        const bool sparks = mode == 0;
        const bool primary = mode == 1;
        const int native = sparks ? 82 : 55;
        const auto original = pMonsterStats->infos[static_cast<MonsterId>(native)];
        ASSERT_EQ(original.spell1Id, sparks ? SPELL_AIR_SPARKS : SPELL_DARK_TOXIC_CLOUD);
        ASSERT_EQ(original.spell1SkillMastery, CombinedSkillValue(sparks ? 9 : 4, sparks ? MASTERY_MASTER : MASTERY_EXPERT));
        ASSERT_GT(original.spell1UseChance, 0);
        ASSERT_EQ(original.specialAttackType, sparks ? SPECIAL_ATTACK_NONE : SPECIAL_ATTACK_FEAR);
        if (!sparks) {
            ASSERT_EQ(original.attack1MissileType, MONSTER_PROJECTILE_DARK_BOLT);
            ASSERT_EQ(original.specialAttackLevel, 1);
        }
        const int actor = game.spawnMonster(ahead(sparks ? 400 : 1400), original.id, SPAWN_STATIONARY)->id;
        auto &source = pActors[actor];
        source.monsterInfo.spell1UseChance = primary ? 0 : 100;
        source.monsterInfo.spell2UseChance = source.monsterInfo.attack2Chance = 0; // Declared choice only, original spell/special fields stay intact.
        native_actor_programs::ready(actor);
        const Vec3f muzzle = source.pos + Vec3f(0, 0, source.height * (primary ? .75f : .5f));
        const auto ability = primary ? ABILITY_ATTACK1 : ABILITY_SPELL1;
        const auto spell = primary ? SPELL_NONE : original.spell1Id;
        const auto projectile = primary ? spriteForMonsterProjectile(original.attack1MissileType) : SpellSpriteMapping[spell];
        const size_t priorSpecials = specials.flatten().size();
        auto state = actorTapes.aiState(actor);
        auto health = charTapes.hp(0);
        auto flights = tapes.custom([actor, ability, spell, projectile, original] {
            std::vector<native_actor_carriers::Packet> result;
            for (const auto &sprite : pSpriteObjects) {
                if (!sprite.uObjectDescID || sprite.spell_caster_pid != Pid::actor(actor) || sprite.spriteId != projectile)
                    continue;
                EXPECT_EQ(sprite.uSpellID, spell);
                EXPECT_EQ(sprite.spellCasterAbility, ability); // Selected shared S4 preserves the requested slot, unlike the unpatched source bug.
                EXPECT_EQ(sprite.spell_level, spell == SPELL_NONE ? 0 : original.spell1SkillMastery.level());
                EXPECT_EQ(sprite.spell_skill, MASTERY_NONE);
                result.push_back({sprite.initialPosition, sprite.vVelocity, sprite.uFacing});
            }
            return result;
        });
        test.startTaping();
        game.tick();
        const int count = sparks ? 7 : 1; // Native4052DD Master bit selects7 for the original82Master9 program.
        for (int frame = 0; frame < 1500 && flights.back().size() != count; ++frame)
            game.tick();
        ASSERT_EQ(flights.back().size(), count);
        EXPECT_CONTAINS(state, primary ? AttackingRanged1 : AttackingRanged3);
        const auto launch = flights.back();
        const int direction = TrigLUT.atan2(pParty->pos.x - source.pos.x, pParty->pos.y - source.pos.y);
        ASSERT_NO_FATAL_FAILURE(native_actor_programs::hold(actor)); // Stop only subsequent casts, retain actual launched packets and their owner.
        const std::array<int, 7> offsets = {-170, -114, -58, -2, 54, 110, 166};
        for (int ray = 0; ray < count; ++ray) {
            EXPECT_NEAR((launch[ray].initialPosition - muzzle).length(), 0, 1);
            EXPECT_GT(launch[ray].velocity.length(), 0);
            EXPECT_EQ(launch[ray].facing, direction + (sparks ? offsets[ray] : 0));
        }
        for (int frame = 0; frame < 2000 && health.delta() == 0; ++frame)
            game.tick();
        ASSERT_LT(health.delta(), 0); // Actual ordinary flight and receiving, not an injected impact or scalar helper.
        EXPECT_EQ(pParty->pCharacters[0].conditions.has(CONDITION_FEAR), primary);
        EXPECT_EQ(specials.flatten().size(), priorSpecials + (primary ? 1 : 0));
        if (primary)
            EXPECT_EQ(specials.flatten().back(), SPECIAL_ATTACK_FEAR);
        EXPECT_EQ(source.monsterInfo.specialAttackType, original.specialAttackType);
        EXPECT_EQ(source.monsterInfo.specialAttackLevel, original.specialAttackLevel);
        EXPECT_EQ(source.monsterInfo.level, original.level);
        EXPECT_EQ(source.monsterInfo.spell1SkillMastery, original.spell1SkillMastery);
        test.stopTaping();
        pActors[actor].aiState = Removed;
        ++sources;
    }
    EXPECT_EQ(sources, 3);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_original_positive_carrier_and_special_admission_sources", sources);
    testing::Test::RecordProperty("actual_original_sparks_master9_fan_count", 7);
    testing::Test::RecordProperty("special_admission_disposition", "Original ranged primary applies Fear, original Toxic Cloud spell does not");
}

namespace declared_actor_programs {
class SourceRandom final : public RandomEngine {
 public:
    int hitBound = -1, hitValue = 0, hitDraws = 0, angleDraws = 0, hundredValue = 0;
    float randomFloat() override { return 0.5f; }
    int random(int hi) override {
        if (hi == 2048)
            ++angleDraws;
        if (hi == hitBound) {
            ++hitDraws;
            return std::clamp(hitValue, 0, hi - 1);
        }
        return hi == 100 ? hundredValue : 0;
    }
    int peek(int hi) const override { return hi == hitBound ? std::clamp(hitValue, 0, hi - 1) : hi == 100 ? hundredValue : 0; }
    void seed(int) override {}
};
void program(int actor, SpellId spell, Mastery mastery) {
    auto &info = pActors[actor].monsterInfo;
    info.spell1Id = spell;
    info.spell1SkillMastery = CombinedSkillValue(7, mastery);
    info.spell1UseChance = 100;
    info.spell2UseChance = info.attack2Chance = 0;
    info.specialAttackType = SPECIAL_ATTACK_NONE;
    native_actor_programs::ready(actor);
}
std::map<MapId, Vec3f> nativeArrivals() {
    std::map<MapId, Vec3f> result;
    for (MapId map : pMapTable->pInfos.indices()) {
        const auto &file = pMapTable->pInfos[map].fileName;
        if (!file.ends_with(".blv") && !file.ends_with(".odm"))
            continue;
        auto program = EvtProgram::load(engine->resources()->eventsData(file.substr(0, file.size() - 4) + ".evt"), GameTitle::MM8);
        for (const auto &trigger : program.enumerateTriggers(EVENT_MoveToMap)) {
            const auto &move = program.instruction(trigger.eventId, trigger.eventStep);
            const auto &placement = move.data.move_map_descr;
            if (move.str.starts_with('0') || !(placement.x || placement.y || placement.z))
                continue;
            const auto target = pMapTable->GetMapInfo(move.str);
            if (target != MAP_INVALID)
                result.try_emplace(target, placement.x, placement.y, placement.z);
        }
    }
    return result;
}
struct BuffMoment {
    Time clock, deadline;
    int power;
    Mastery mastery;
    int overlay, caster;
    bool gm;
    friend bool operator==(const BuffMoment &, const BuffMoment &) = default;
};
struct ChildMoment {
    int id;
    MonsterId monster, info;
    int hp;
    unsigned experience;
    int gold;
    RandomItemType treasure;
    AIState state;
    Duration length;
    unsigned group;
    MonsterType faction;
    bool aggressor, timed;
    Vec3f initialPosition;
    int sector;
    friend bool operator==(const ChildMoment &, const ChildMoment &) = default;
};
struct FamilyMoment {
    MapId map;
    Pid parent;
    Time clock;
    int quota;
    std::vector<ChildMoment> children;
    friend bool operator==(const FamilyMoment &, const FamilyMoment &) = default;
};
FamilyMoment family(MapId map, Pid parent) {
    FamilyMoment result{engine->_currentLoadedMapId, parent, pParty->GetPlayingTime(), -1, {}};
    if (result.map != map || parent.id() >= pActors.size())
        return result;
    result.quota = pActors[parent.id()].monsterInfo.specialAbilityDamageDiceBonus;
    for (const auto &child : pActors) {
        if (child.aiState == Removed || child.summonerId != parent)
            continue;
        result.children.push_back({child.id, child.monsterId, child.monsterInfo.id, child.hp, child.monsterInfo.exp,
            child.monsterInfo.goldDiceRolls, child.monsterInfo.treasureType, child.aiState, child.currentActionLength,
            child.group, child.hostilityGroup, !!(child.attributes & ACTOR_AGGRESSOR), child.buffs[ACTOR_BUFF_SUMMONED].Active(),
            child.initialPosition, child.sectorId});
    }
    return result;
}
struct BuffRow {
    SpellId spell;
    ActorBuff buff;
    Mastery mastery;
    Duration length;
    int power;
};
struct Packet {
    Vec3f initialPosition, velocity;
    int facing;
    friend bool operator==(const Packet &, const Packet &) = default;
};
std::vector<Packet> packets(int actor, SpellId spell, ActorAbility ability) {
    std::vector<Packet> result;
    for (const auto &sprite : pSpriteObjects) {
        if (!sprite.uObjectDescID || sprite.spell_caster_pid != Pid::actor(actor) || sprite.uSpellID != spell)
            continue;
        const auto flightType = spell == SPELL_NONE ? SPRITE_PROJECTILE_AIR_BOLT : SpellSpriteMapping[spell];
        if (sprite.spriteId != flightType)
            continue; // Impact animations retain the spell owner but are not newly launched flight packets.
        EXPECT_EQ(sprite.spellCasterAbility, ability);
        EXPECT_EQ(sprite.spell_level, spell == SPELL_NONE ? 0 : 7);
        EXPECT_EQ(sprite.spell_skill, MASTERY_NONE);
        result.push_back({sprite.initialPosition, sprite.vVelocity, sprite.uFacing});
    }
    return result;
}
} // namespace declared_actor_programs

GAME_TEST(MM8NativeActorPrograms, DeclaredSupportedBuffHealMeteorSummonAndCarrierSourcesReachTheirActualConsumersFromOneGame) {
    namespace d = declared_actor_programs;
    namespace n = native_actor_programs;
    ASSERT_NO_FATAL_FAILURE(enterEmptyPlane(game, CLASS_MM8_KNIGHT));
    d::SourceRandom random;
    ScopedRollback<RandomEngine *> guard(&grng, &random);
    // Tapes survive until the test ends. Bounds checks keep old outdoor source IDs safe across the indoor map load.
    auto stateTape = [&](int actor) {
        return tapes.custom([actor] { return actor < pActors.size() ? pActors[actor].aiState : Removed; });
    };
    auto healthTape = [&](int actor) {
        return tapes.custom([actor] { return actor < pActors.size() ? pActors[actor].hp : 0; });
    };
    int buffRows = 0, buffConsumers = 0, healingRows = 0, meteorRows = 0, summonRows = 0, carrierRows = 0;
    // These supported programs are declared at rank7. The original198-class source census gives no natural acquisition credit.
    const std::array rows = {
        d::BuffRow{SPELL_EARTH_STONESKIN, ACTOR_BUFF_STONESKIN, MASTERY_EXPERT, Duration::fromMinutes(99), 12},
        d::BuffRow{SPELL_EARTH_STONESKIN, ACTOR_BUFF_STONESKIN, MASTERY_MASTER, Duration::fromMinutes(169), 12},
        d::BuffRow{SPELL_EARTH_STONESKIN, ACTOR_BUFF_STONESKIN, MASTERY_GRANDMASTER, Duration::fromHours(71), 12},
        d::BuffRow{SPELL_SPIRIT_FATE, ACTOR_BUFF_FATE, MASTERY_EXPERT, Duration::fromMinutes(5), 54},
        d::BuffRow{SPELL_SPIRIT_FATE, ACTOR_BUFF_FATE, MASTERY_MASTER, Duration::fromMinutes(5), 81},
        d::BuffRow{SPELL_SPIRIT_FATE, ACTOR_BUFF_FATE, MASTERY_GRANDMASTER, Duration::fromMinutes(5), 162},
        d::BuffRow{SPELL_BODY_HAMMERHANDS, ACTOR_BUFF_HAMMERHANDS, MASTERY_MASTER, Duration::fromHours(7), 7},
        d::BuffRow{SPELL_LIGHT_HOUR_OF_POWER, ACTOR_BUFF_HOUR_OF_POWER, MASTERY_EXPERT, Duration::fromMinutes(99), 12},
        d::BuffRow{SPELL_LIGHT_HOUR_OF_POWER, ACTOR_BUFF_HOUR_OF_POWER, MASTERY_MASTER, Duration::fromMinutes(169), 12},
        d::BuffRow{SPELL_LIGHT_HOUR_OF_POWER, ACTOR_BUFF_HOUR_OF_POWER, MASTERY_GRANDMASTER, Duration::fromMinutes(204), 12}
    };
    for (const auto &row : rows) {
        SCOPED_TRACE(fmt::format("Declared buff{} mastery{}", std::to_underlying(row.spell), std::to_underlying(row.mastery)));
        ASSERT_NO_FATAL_FAILURE(n::reset(game));
        random.hitBound = -1;
        const int actor = game.spawnMonster(ahead(400), MM8_MONSTER_LIZARDMAN_SOLDIER, SPAWN_STATIONARY)->id;
        d::program(actor, row.spell, row.mastery);
        ASSERT_EQ(pActors[actor].monsterInfo.attack1DamageDiceRolls, 3);
        ASSERT_EQ(pActors[actor].monsterInfo.attack1DamageDiceSides, 4);
        ASSERT_EQ(pActors[actor].monsterInfo.attack1DamageBonus, 0);
        auto state = stateTape(actor);
        const auto map = engine->_currentLoadedMapId;
        auto payload = tapes.custom([actor, key = row.buff, map] {
            if (engine->_currentLoadedMapId != map || actor >= pActors.size())
                return d::BuffMoment{};
            const auto &buff = pActors[actor].buffs[key];
            return d::BuffMoment{pParty->GetPlayingTime(), buff.expireTime, buff.power, buff.skillMastery, buff.overlayId, buff.caster, buff.isGM};
        });
        test.startTaping();
        game.tick();
        for (int frame = 0; frame < 1500 && pActors[actor].buffs[row.buff].Inactive(); ++frame)
            game.tick();
        ASSERT_TRUE(pActors[actor].buffs[row.buff].Active());
        EXPECT_EQ(payload.front().deadline, Time());
        const auto onset = std::ranges::find_if(payload, [](const d::BuffMoment &value) { return value.deadline != Time(); });
        ASSERT_NE(onset, payload.end());
        EXPECT_EQ(onset->deadline, onset->clock + row.length);
        EXPECT_EQ(onset->power, row.power);
        EXPECT_EQ(onset->mastery, row.mastery);
        EXPECT_EQ(onset->overlay, 0);
        EXPECT_EQ(onset->caster, -1);
        EXPECT_FALSE(onset->gm);
        EXPECT_CONTAINS(state, AttackingRanged3);
        EXPECT_NE(pActors[actor].aiState, AttackingRanged3);
        const auto &buff = pActors[actor].buffs[row.buff];
        EXPECT_EQ(buff.expireTime, pParty->GetPlayingTime() + row.length);
        EXPECT_EQ(buff.power, row.power);
        EXPECT_EQ(buff.skillMastery, row.mastery);
        EXPECT_EQ(buff.overlayId, 0);
        EXPECT_EQ(buff.caster, -1);
        EXPECT_FALSE(pActors[actor]._427102_IsOkToCastSpell(row.spell, 400)); // Method admission is separate from the actual source above.
        test.stopTaping();
        ++buffRows;
        if (row.mastery != MASTERY_MASTER)
            continue;
        pActors[actor].monsterInfo.spell1UseChance = 0; // Keep the acquired buff, stop only future spell choices.
        if (row.buff == ACTOR_BUFF_STONESKIN) {
            ASSERT_NO_FATAL_FAILURE(n::hold(actor));
            pActors[actor].hp = pActors[actor].monsterInfo.hp = 10000;
            pActors[actor].monsterInfo.ac = pActors[actor].monsterInfo.resPhysical = 0;
            const int striker = game.spawnMonster(ahead(350), MM8_MONSTER_LIZARDMAN_SOLDIER, SPAWN_STATIONARY)->id;
            pActors[striker].monsterInfo.spell1UseChance = pActors[striker].monsterInfo.spell2UseChance = pActors[striker].monsterInfo.attack2Chance = 0;
            pActors[striker].monsterInfo.specialAttackType = SPECIAL_ATTACK_NONE;
            ASSERT_TRUE(pActors[striker].buffs[ACTOR_BUFF_BERSERK].Apply(
                pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_MASTER, 1, 0, -1));
            for (bool protectedByStone : {true, false}) {
                if (!protectedByStone)
                    pActors[actor].buffs[ACTOR_BUFF_STONESKIN].Reset(); // Declared negative control, not a dispel or expiry claim.
                random.hitBound = (protectedByStone ? 12 : 0) + 2 * pActors[striker].monsterInfo.level + 10;
                random.hitValue = 10;
                random.hitDraws = 0;
                n::ready(striker);
                auto health = healthTape(actor);
                auto target = tapes.custom([striker] { return ai_near_actors_targets_pid[striker]; });
                auto windup = stateTape(striker);
                test.startTaping();
                game.tick();
                for (int frame = 0; frame < 1500 && random.hitDraws == 0; ++frame)
                    game.tick();
                ASSERT_GT(random.hitDraws, 0);
                EXPECT_CONTAINS(windup, AttackingMelee);
                EXPECT_EQ(target.back(), Pid::actor(actor));
                EXPECT_EQ(health.delta(), protectedByStone ? 0 : -3); // Native armor+5 strict threshold, three native primary dice and zero bonus.
                test.stopTaping();
            }
            pActors[striker].aiState = Removed;
        } else {
            auto &hero = pParty->pCharacters[0];
            hero.sACModifier = 0;
            ASSERT_EQ(hero.GetActualAC(), 0);
            pActors[actor].pos = pActors[actor].initialPosition = ahead(200);
            random.hitBound = 2 * pActors[actor].monsterInfo.level + 10;
            random.hitValue = row.buff == ACTOR_BUFF_FATE ? 0 : random.hitBound - 1;
            random.hitDraws = 0;
            n::ready(actor);
            auto health = charTapes.hp(0);
            auto windup = stateTape(actor);
            test.startTaping();
            game.tick();
            for (int frame = 0; frame < 1500 && random.hitDraws == 0; ++frame)
                game.tick();
            ASSERT_GT(random.hitDraws, 0);
            EXPECT_CONTAINS(windup, AttackingMelee);
            EXPECT_EQ(health.delta(), -(3 + (row.buff == ACTOR_BUFF_FATE ? 0 : row.power)));
            test.stopTaping();
            if (row.buff == ACTOR_BUFF_FATE) {
                EXPECT_TRUE(pActors[actor].buffs[row.buff].Inactive());
                const int before = hero.health;
                random.hitDraws = 0;
                auto spentHealth = charTapes.hp(0);
                auto spentWindup = stateTape(actor);
                auto spentDraws = tapes.custom([&random] { return random.hitDraws; });
                n::ready(actor);
                test.startTaping();
                game.tick();
                for (int frame = 0; frame < 1500 && random.hitDraws == 0; ++frame)
                    game.tick();
                ASSERT_GT(random.hitDraws, 0);
                EXPECT_CONTAINS(spentWindup, AttackingMelee);
                EXPECT_EQ(spentDraws, tape(0, 1));
                EXPECT_EQ(spentHealth, tape(before)); // Same zero roll misses after actual one-use Fate consumption.
                test.stopTaping();
            }
        }
        pActors[actor].aiState = Removed;
        ++buffConsumers;
    }
    for (int mode = 0; mode < 3; ++mode) {
        SCOPED_TRACE(fmt::format("Declared PowerCure mode{}", mode));
        ASSERT_NO_FATAL_FAILURE(n::reset(game));
        random.hitBound = -1;
        const int actor = game.spawnMonster(ahead(200), static_cast<MonsterId>(12), SPAWN_STATIONARY)->id;
        d::program(actor, SPELL_BODY_POWER_CURE, MASTERY_MASTER);
        const int full = pActors[actor].monsterInfo.hp;
        ASSERT_GT(full, 50);
        const int before = mode == 0 ? full - 50 : mode == 1 ? full - 1 : full;
        pActors[actor].hp = before;
        auto state = stateTape(actor);
        auto hp = healthTape(actor);
        auto partyHealth = charTapes.hp(0);
        if (mode == 2) {
            random.hitBound = 2 * pActors[actor].monsterInfo.level + 10;
            random.hitValue = random.hitBound - 1;
        }
        test.startTaping();
        game.tick();
        for (int frame = 0; frame < 1500 && (mode == 2 ? partyHealth.delta() == 0 : hp.back() == before); ++frame)
            game.tick();
        if (mode < 2) {
            EXPECT_CONTAINS(state, AttackingRanged3);
            EXPECT_EQ(hp, tape(before, std::min(full, before + 45))); // Native405A81 is5r+10, capped at original maximum.
        } else {
            EXPECT_FALSE(state.contains(AttackingRanged3));
            EXPECT_CONTAINS(state, AttackingMelee);
            EXPECT_EQ(hp, tape(full));
            EXPECT_LT(partyHealth.delta(), 0);
        }
        test.stopTaping();
        pActors[actor].aiState = Removed;
        ++healingRows;
    }
    for (Mastery mastery : {MASTERY_NOVICE, MASTERY_EXPERT, MASTERY_MASTER, MASTERY_GRANDMASTER}) {
        SCOPED_TRACE(fmt::format("Declared monster Meteor mastery{}", std::to_underlying(mastery)));
        ASSERT_NO_FATAL_FAILURE(n::reset(game));
        random.hitBound = -1;
        const int actor = game.spawnMonster(ahead(1000), MM8_MONSTER_LIZARDMAN_SOLDIER, SPAWN_STATIONARY)->id;
        d::program(actor, SPELL_FIRE_METEOR_SHOWER, mastery);
        auto flights = tapes.custom([actor] { return d::packets(actor, SPELL_FIRE_METEOR_SHOWER, ABILITY_SPELL1); });
        auto health = charTapes.hp(0);
        auto state = stateTape(actor);
        const int count = 6 + 2 * std::to_underlying(mastery); // Native404EF3..404F14 selects8/10/12/14, distinct from player counts.
        test.startTaping();
        game.tick();
        for (int frame = 0; frame < 1500 && flights.back().size() != count; ++frame)
            game.tick();
        ASSERT_EQ(flights.back().size(), count);
        EXPECT_CONTAINS(state, AttackingRanged3);
        ASSERT_NO_FATAL_FAILURE(n::hold(actor));
        for (const auto &packet : flights.back()) {
            EXPECT_NEAR(packet.initialPosition.x, pParty->pos.x, 1);
            EXPECT_NEAR(packet.initialPosition.y, pParty->pos.y, 1);
            EXPECT_NEAR(packet.initialPosition.z - pParty->pos.z, 2500, 1);
            EXPECT_GT(packet.velocity.length(), 0);
        }
        for (int frame = 0; frame < 2000 && health.delta() == 0; ++frame)
            game.tick();
        EXPECT_LT(health.delta(), 0); // The undisplaced first original ray falls onto the party through ordinary terrain/impact handling.
        test.stopTaping();
        pActors[actor].aiState = Removed;
        ++meteorRows;
    }
    for (SpellId spell : {SPELL_MIND_PSYCHIC_SHOCK, SPELL_DARK_DRAGON_BREATH, SPELL_NONE}) {
        SCOPED_TRACE(fmt::format("Declared carrier{}", std::to_underlying(spell)));
        ASSERT_NO_FATAL_FAILURE(n::reset(game));
        random.hitBound = -1;
        const bool shot2 = spell == SPELL_NONE;
        const int actor = game.spawnMonster(ahead(1000), static_cast<MonsterId>(shot2 ? 111 : 4), SPAWN_STATIONARY)->id;
        if (shot2) {
            pActors[actor].monsterInfo.spell1UseChance = pActors[actor].monsterInfo.spell2UseChance = pActors[actor].monsterInfo.attack2Chance = 0;
            ASSERT_EQ(pActors[actor].monsterInfo.specialAbilityType, MONSTER_SPECIAL_ABILITY_MULTI_SHOT);
            pActors[actor].monsterInfo.specialAbilityDamageDiceBonus = 2; // Supported native404D86 branch, absent from the original class table.
            n::ready(actor);
            random.hitBound = 2 * pActors[actor].monsterInfo.level + 10;
            random.hitValue = random.hitBound - 1; // The ordinary primary contact still needs a successful native accuracy draw.
        } else {
            d::program(actor, spell, MASTERY_MASTER);
        }
        const auto ability = shot2 ? ABILITY_ATTACK1 : ABILITY_SPELL1;
        auto flights = tapes.custom([actor, spell, ability] { return d::packets(actor, spell, ability); });
        auto health = charTapes.hp(0);
        auto state = stateTape(actor);
        test.startTaping();
        game.tick();
        for (int frame = 0; frame < 1500 && flights.back().size() != (shot2 ? 2 : 1); ++frame)
            game.tick();
        ASSERT_EQ(flights.back().size(), shot2 ? 2 : 1);
        EXPECT_CONTAINS(state, shot2 ? AttackingRanged1 : AttackingRanged3);
        const auto launch = flights.back();
        ASSERT_NO_FATAL_FAILURE(n::hold(actor));
        if (shot2) {
            EXPECT_EQ(launch[0].facing, launch[1].facing);
            EXPECT_NEAR(launch[0].initialPosition.x, launch[1].initialPosition.x, 1);
            EXPECT_NEAR(launch[0].initialPosition.y, launch[1].initialPosition.y, 1);
            EXPECT_NEAR(launch[1].initialPosition.z - launch[0].initialPosition.z, 40, 1);
        }
        for (int frame = 0; frame < 2000 && health.delta() == 0; ++frame)
            game.tick();
        EXPECT_LT(health.delta(), 0);
        test.stopTaping();
        pActors[actor].aiState = Removed;
        ++carrierRows;
    }
    auto summon = [&](const Vec3f &position, bool randomTier, bool quota) {
        random.hitBound = -1;
        engine->config->debug.NoDamage.setValue(true);
        const int actor = game.spawnMonster(position, MM8_MONSTER_LIZARDMAN_SOLDIER, SPAWN_STATIONARY)->id;
        auto &info = pActors[actor].monsterInfo;
        info.spell1UseChance = info.spell2UseChance = info.attack2Chance = 0;
        info.specialAbilityType = MONSTER_SPECIAL_ABILITY_SUMMON;
        info.specialAbilityDamageDiceRolls = randomTier ? 0 : 2;
        info.specialAbilityDamageDiceBonus = 0;
        info.field_3C_some_special_attack = 4; // Parsed base-A family with fixed-B selector, or native random-tier route.
        pActors[actor].group = 777;
        pActors[actor].attributes |= ACTOR_AGGRESSOR;
        if (uCurrentlyLoadedLevelType == LEVEL_INDOOR)
            pActors[actor].attributes |= ACTOR_NEARBY; // Declared detected-source prerequisite, not portal sensing or target-selection credit.
        const auto faction = pActors[actor].hostilityGroup;
        n::ready(actor);
        random.angleDraws = 0;
        auto windup = stateTape(actor);
        const auto map = engine->_currentLoadedMapId;
        const auto parent = Pid::actor(actor);
        auto family = tapes.custom([map, parent] { return d::family(map, parent); });
        ASSERT_FALSE(gameTimer->isPaused());
        gameTimer->setPaused(true);
        test.startTaping();
        game.tick(); // Passive zero-quota baseline before the first ready AI decision can publish a child.
        gameTimer->setPaused(false);
        std::vector<int> children;
        const int goal = quota ? 3 : 1;
        for (int frame = 0; frame < 6000 && children.size() < goal; ++frame) {
            game.tick(); // The ordinary ability picker owns the5percent source and lifetime-produced quota.
            for (const auto &child : pActors) {
                if (child.aiState == Removed || child.summonerId != Pid::actor(actor) || std::ranges::find(children, child.id) != children.end())
                    continue;
                children.push_back(child.id);
            }
        }
        const Vec3f actual = pActors[actor].pos;
        const Vec3f destination(static_cast<int64_t>(actual.x + (uCurrentlyLoadedLevelType == LEVEL_INDOOR ? 64 : 128)),
                                static_cast<int64_t>(actual.y), actual.z);
        const int actualSector = uCurrentlyLoadedLevelType == LEVEL_INDOOR ? pIndoor->GetSector(actual) : 0;
        const int destinationSector = uCurrentlyLoadedLevelType == LEVEL_INDOOR ? pIndoor->GetSector(destination) : 0;
        const float floor = uCurrentlyLoadedLevelType == LEVEL_INDOOR ? BLV_GetFloorLevel(Vec3f(destination.x, destination.y, 64), destinationSector) : 0;
        if (uCurrentlyLoadedLevelType == LEVEL_INDOOR) {
            EXPECT_TRUE(!!(pActors[actor].attributes & ACTOR_FULL_AI_STATE));
            EXPECT_TRUE(pActors[actor].CanAct());
            EXPECT_CONTAINS(windup, AttackingMelee);
            EXPECT_GT(random.angleDraws, 0); // A real source decision reached the native random-angle producer, not an idle fixture.
            ASSERT_NE(actualSector, 0);
            ASSERT_EQ(destinationSector, actualSector);
            const float nativeFloor = BLV_GetFloorLevel(destination, destinationSector);
            ASSERT_NE(nativeFloor, -30000);
            ASSERT_LE(std::abs(nativeFloor - actual.z), 1024);
            ASSERT_TRUE(floor == -30000 || std::abs(floor - 64) > 1024); // Explicit source-Z positive versus legacy-radius refusal geometry.
        }
        ASSERT_EQ(children.size(), goal) << fmt::format("summoner{} indoor{} state{} sectors{}/{}/{} floor{} at({},{},{}) party({},{},{})",
            actor, uCurrentlyLoadedLevelType == LEVEL_INDOOR, std::to_underlying(pActors[actor].aiState), pActors[actor].sectorId,
            actualSector, destinationSector, floor, actual.x, actual.y, actual.z, pParty->pos.x, pParty->pos.y, pParty->pos.z);
        EXPECT_EQ(pActors[actor].monsterInfo.specialAbilityDamageDiceBonus, goal);
        if (!quota)
            ASSERT_NO_FATAL_FAILURE(n::hold(actor)); // Only the quota row leaves the parent ready to attempt further summons.
        for (int frame = 0; frame < 200; ++frame)
            game.tick(); // Materialization completes through ordinary frames while the ready quota3 source cannot create a fourth.
        EXPECT_EQ(family.front().map, map);
        EXPECT_EQ(family.front().parent, parent);
        EXPECT_EQ(family.front().quota, 0);
        EXPECT_TRUE(family.front().children.empty());
        std::vector<int> quotaPath;
        std::vector<d::ChildMoment> births;
        for (const auto &sample : family) {
            EXPECT_EQ(sample.map, map);
            EXPECT_EQ(sample.parent, parent);
            EXPECT_EQ(sample.quota, sample.children.size());
            EXPECT_LE(sample.quota, goal);
            if (quotaPath.empty() || quotaPath.back() != sample.quota)
                quotaPath.push_back(sample.quota);
            for (const auto &child : sample.children) {
                const auto known = std::ranges::find(births, child.id, &d::ChildMoment::id);
                if (known == births.end())
                    births.push_back(child);
            }
        }
        ASSERT_GE(quotaPath.size(), 2u);
        EXPECT_EQ(quotaPath.front(), 0);
        EXPECT_EQ(quotaPath.back(), goal);
        EXPECT_TRUE(std::ranges::is_sorted(quotaPath)); // Multiple ordinary producer calls may publish in one observed frame.
        ASSERT_EQ(births.size(), goal);
        for (const auto &child : births) {
            EXPECT_EQ(child.monster, static_cast<MonsterId>(randomTier ? 4 : 5));
            EXPECT_EQ(child.info, child.monster);
            EXPECT_EQ(child.hp, pMonsterStats->infos[child.monster].hp);
            EXPECT_EQ(child.experience, 0u);
            EXPECT_EQ(child.gold, 0);
            EXPECT_EQ(child.treasure, RANDOM_ITEM_ANY);
            EXPECT_EQ(child.state, Summoned);
            EXPECT_EQ(child.length, 256_ticks);
            EXPECT_EQ(child.group, 777u);
            EXPECT_EQ(child.faction, faction);
            EXPECT_TRUE(child.aggressor);
            EXPECT_FALSE(child.timed); // NPC materialization is separate from the player Wisp timed-owner role.
            const Vec3f delta = child.initialPosition - position;
            EXPECT_NEAR(std::hypot(delta.x, delta.y), uCurrentlyLoadedLevelType == LEVEL_INDOOR ? 64 : 128, 2);
            EXPECT_NEAR(delta.z, 0, 1);
            if (uCurrentlyLoadedLevelType == LEVEL_INDOOR) {
                EXPECT_NE(child.sector, 0);
                EXPECT_EQ(child.sector, pActors[actor].sectorId);
            }
        }
        EXPECT_GT(family.back().clock, family.front().clock); // Immediate first publication may precede the resumed timer's first positive delta.
        EXPECT_EQ(family.back().quota, goal);
        ASSERT_EQ(family.back().children.size(), goal);
        for (const auto &child : family.back().children)
            EXPECT_NE(child.state, Summoned);
        test.stopTaping();
        for (auto &body : pActors)
            body.aiState = Removed;
        ++summonRows;
    };
    for (bool randomTier : {false, true}) {
        SCOPED_TRACE(fmt::format("Declared outdoor NPC summon random{}", randomTier));
        ASSERT_NO_FATAL_FAILURE(n::reset(game));
        ASSERT_NO_FATAL_FAILURE(summon(ahead(1000), randomTier, !randomTier));
    }
    ASSERT_NO_FATAL_FAILURE(n::reset(game));
    engine->config->debug.NoActors.setValue(true);
    std::optional<Vec3f> indoorSource;
    const auto arrivals = d::nativeArrivals(); // Reuse the finite original EVT placement domain, no guessed dungeon anchor.
    for (const char *name : {"d10.blv", "d20.blv"}) {
        const auto map = pMapTable->GetMapInfo(name);
        const auto arrival = arrivals.find(map);
        ASSERT_NE(arrival, arrivals.end());
        game.goToGame();
        game.teleportTo(map, arrival->second, 90); // Bounded original-room geometry search, one actual source and no natural traversal credit.
        game.goToGame();
        for (auto &body : pActors)
            body.aiState = Removed;
        for (const auto &face : pIndoor->faces) {
            if (face.polygonType != POLYGON_Floor || face.Ethereal() || face.eventId != 0 ||
                face.boundingBox.x2 - face.boundingBox.x1 < 256 || face.boundingBox.y2 - face.boundingBox.y1 < 256)
                continue;
            const Vec3f position = face.boundingBox.center() + Vec3f(0, 0, 1);
            const Vec3f destination(static_cast<int64_t>(position.x + 64), static_cast<int64_t>(position.y), position.z); // Exact native zero-angle integer placement.
            const Vec3f party = position - Vec3f(0, 128, 0);
            const int sector = pIndoor->GetSector(position);
            if (!sector || pIndoor->GetSector(destination) != sector || pIndoor->GetSector(party) != sector)
                continue;
            int sourceFace = -1, partyFace = -1;
            const float sourceFloor = BLV_GetFloorLevel(position, sector, &sourceFace);
            const float partyFloor = BLV_GetFloorLevel(party, sector, &partyFace);
            const float nativeFloor = BLV_GetFloorLevel(destination, sector);
            const float radiusFloor = BLV_GetFloorLevel(Vec3f(destination.x, destination.y, 64), sector);
            if (sourceFloor == -30000 || partyFloor == -30000 || nativeFloor == -30000 ||
                std::abs(sourceFloor - position.z) > 2 || std::abs(partyFloor - position.z) > 2 || std::abs(nativeFloor - position.z) > 2)
                continue;
            if (sourceFace < 0 || partyFace < 0 || pIndoor->faces[sourceFace].eventId || pIndoor->faces[partyFace].eventId)
                continue; // No entry/touch script is part of this declared AI programme scene.
            if (radiusFloor != -30000 && std::abs(radiusFloor - 64) <= 1024)
                continue;
            if (!Check_LineOfSight(position + Vec3f(0, 0, 50), party + Vec3f(0, 0, 50)))
                continue;
            indoorSource = position;
            break;
        }
        if (indoorSource)
            break;
    }
    ASSERT_TRUE(indoorSource.has_value()) << "Need a wide original source-Z admitted floor rejected by the inherited radius64 query";
    game.teleportTo(engine->_currentLoadedMapId, *indoorSource - Vec3f(0, 128, 0), 90);
    engine->config->debug.NoActors.setValue(false);
    for (int frame = 0; frame < 20; ++frame) {
        game.goToGame();
        gameTimer->setPaused(false);
        game.tick();
        if (!gameTimer->isPaused() && current_screen_type == SCREEN_GAME)
            break;
    }
    ASSERT_FALSE(gameTimer->isPaused()) << fmt::format("screen{} menu{} gameState{}",
        std::to_underlying(current_screen_type), std::to_underlying(GetCurrentMenuID()), std::to_underlying(uGameState));
    ASSERT_GT(gameTimer->dt(), 0_ticks);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_EQ(uCurrentlyLoadedLevelType, LEVEL_INDOOR);
    ASSERT_NO_FATAL_FAILURE(summon(*indoorSource, false, false));
    random.hitBound = -1;
    const int indoorCaster = game.spawnMonster(*indoorSource, MM8_MONSTER_LIZARDMAN_SOLDIER, SPAWN_STATIONARY)->id;
    d::program(indoorCaster, SPELL_FIRE_METEOR_SHOWER, MASTERY_MASTER);
    auto indoorState = stateTape(indoorCaster);
    auto indoorFlights = tapes.custom([indoorCaster] { return d::packets(indoorCaster, SPELL_FIRE_METEOR_SHOWER, ABILITY_SPELL1); });
    bool completed = false;
    test.startTaping();
    game.tick();
    for (int frame = 0; frame < 1500; ++frame) {
        if (indoorState.contains(AttackingRanged3) && pActors[indoorCaster].aiState != AttackingRanged3) {
            completed = true;
            break;
        }
        game.tick();
    }
    EXPECT_TRUE(completed);
    EXPECT_TRUE(indoorFlights.flatten().empty()); // Real windup completed, original404EBB indoor branch emits no falling packet.
    test.stopTaping();
    pActors[indoorCaster].aiState = Removed;
    ++meteorRows;
    engine->config->debug.NoActors.setValue(true);
    game.teleportTo(pMapTable->GetMapInfo("pbp.odm"), {13858, -19595, 1}, 90);
    engine->config->debug.NoActors.setValue(false);
    game.goToGame();
    const auto neutralFace = pParty->pCharacters[0].uCurrentFace;
    const std::array<size_t, 2> occupied = {0, 7};
    pack_test::setOrder(occupied, 0); // Declared retained conscious ally, not earned recruitment or a second initialization.
    for (size_t slot = 0; slot < occupied.size(); ++slot) {
        auto &body = pParty->pCharacters[slot];
        body.classType = CLASS_MM8_KNIGHT;
        body.mm8ClassForm.reset();
        body.uCurrentFace = neutralFace;
        body.conditions.resetAll();
        body.inventory.clear();
        body.pCharacterBuffs.fill(SpellBuff{});
        body.mm8CharacterBuffs.fill(SpellBuff{});
        body._stats.fill(13);
        body._statBonuses.fill(0);
        body.health = 1000000;
        body.mana = 17;
        body.sAgeModifier = 0;
        GameUI_ReloadPlayerPortraits(slot, body.uCurrentFace);
    }
    auto specials = tapes.specialAttacks(); // One observer owns all six supported special source episodes.
    using Recipient = std::tuple<int, int, int, std::vector<int64_t>>;
    auto recipient = [](const Character &body) {
        std::vector<int64_t> bank;
        for (Condition condition : allConditions())
            bank.push_back(body.conditions.get(condition).ticks());
        return Recipient(body.health, body.mana, body.sAgeModifier, std::move(bank));
    };
    struct SpecialRow { MonsterSpecialAttack special; std::optional<Condition> condition; };
    const std::array specialRows = {
        SpecialRow{SPECIAL_ATTACK_WEAK, CONDITION_WEAK}, SpecialRow{SPECIAL_ATTACK_SLEEP, CONDITION_SLEEP},
        SpecialRow{SPECIAL_ATTACK_DRUNK, CONDITION_DRUNK}, SpecialRow{SPECIAL_ATTACK_UNCONSCIOUS, CONDITION_UNCONSCIOUS},
        SpecialRow{SPECIAL_ATTACK_ERADICATED, CONDITION_ERADICATED}, SpecialRow{SPECIAL_ATTACK_AGING, std::nullopt}
    };
    int specialSources = 0;
    for (const auto &row : specialRows) {
        SCOPED_TRACE(fmt::format("Declared zero-authored special{}", std::to_underlying(row.special)));
        ASSERT_NO_FATAL_FAILURE(n::reset(game));
        auto &hero = pParty->pCharacters[0];
        hero._stats[ATTRIBUTE_LUCK] = 1;
        hero.sACModifier = 0;
        hero.mana = 17;
        hero.sAgeModifier = 0;
        ASSERT_EQ(hero.GetActualAC(), 0);
        ASSERT_EQ(hero.GetActualResistance(ATTRIBUTE_RESIST_BODY), 0);
        ASSERT_TRUE(pParty->pCharacters[1].CanAct());
        const int actor = game.spawnMonster(ahead(200), MM8_MONSTER_LIZARDMAN_SOLDIER, SPAWN_STATIONARY)->id;
        auto &source = pActors[actor].monsterInfo;
        source.spell1UseChance = source.spell2UseChance = source.attack2Chance = 0;
        source.specialAttackType = row.special; // Valid supported program override, absent from the original198-class authored source catalogue.
        source.specialAttackLevel = 1;
        ASSERT_EQ(source.level, 4);
        random.hitBound = 18;
        random.hitValue = 17;
        random.hitDraws = 0;
        n::ready(actor);
        const size_t beforeSpecials = specials.flatten().size();
        auto victim = charTapes.custom(0, recipient);
        auto ally = charTapes.custom(1, recipient);
        auto gear = tapes.custom([] { return ore_test::ownedItems(*pParty); });
        auto windup = stateTape(actor);
        auto hitDraws = tapes.custom([&random] { return random.hitDraws; });
        test.startTaping();
        game.tick();
        for (int frame = 0; frame < 1500 && specials.flatten().size() == beforeSpecials; ++frame)
            game.tick();
        ASSERT_EQ(specials.flatten().size(), beforeSpecials + 1);
        EXPECT_EQ(specials.flatten().back(), row.special);
        EXPECT_CONTAINS(windup, AttackingMelee);
        EXPECT_EQ(hitDraws, tape(0, 1));
        const auto &[hp, mana, age, bank] = victim.back();
        EXPECT_EQ(std::get<0>(victim.front()), 1000000);
        EXPECT_EQ(std::get<1>(victim.front()), 17);
        EXPECT_EQ(std::get<2>(victim.front()), 0);
        EXPECT_TRUE(std::ranges::all_of(std::get<3>(victim.front()), [](int64_t stamp) { return stamp == 0; }));
        const bool unconscious = row.special == SPECIAL_ATTACK_UNCONSCIOUS;
        const bool eradicated = row.special == SPECIAL_ATTACK_ERADICATED;
        EXPECT_EQ(hp, unconscious || eradicated ? 0 : 999997); // Original4primary3d4 with scripted minimum faces, then the native special onset.
        EXPECT_EQ(mana, eradicated ? 0 : 17);
        EXPECT_EQ(age, row.special == SPECIAL_ATTACK_AGING ? 1 : 0);
        for (size_t condition = 0; condition < bank.size(); ++condition) {
            if (row.condition && condition == std::to_underlying(*row.condition)) {
                EXPECT_GT(bank[condition], 0);
            } else {
                EXPECT_EQ(bank[condition], 0);
            }
        }
        EXPECT_EQ(ally, tape(ally.front()));
        EXPECT_EQ(gear, tape(gear.front()));
        EXPECT_EQ(source.specialAttackType, row.special);
        EXPECT_EQ(source.specialAttackLevel, 1);
        EXPECT_EQ(source.level, 4);
        test.stopTaping();
        pActors[actor].aiState = Removed;
        ++specialSources;
    }
    EXPECT_EQ(specialSources, 6);
    testing::Test::RecordProperty("actual_zero_authored_special_primary_onsets", specialSources);
    testing::Test::RecordProperty("actual_supported_program_and_zero_authored_source_contexts", 24 + specialSources);
    const std::array<size_t, 5> digitReceivers = {0, 7, 11, 28, 49};
    pack_test::setOrder(digitReceivers, 0); // Five explicit eligible retained receivers, not recruitment or natural encounter credit.
    for (size_t slot = 0; slot < digitReceivers.size(); ++slot) {
        auto &body = pParty->pCharacters[slot];
        body.classType = CLASS_MM8_KNIGHT;
        body.mm8ClassForm.reset();
        body.uCurrentFace = neutralFace;
        body.conditions.resetAll();
        body.inventory.clear();
        body.pCharacterBuffs.fill(SpellBuff{});
        body.mm8CharacterBuffs.fill(SpellBuff{});
        body._stats.fill(13);
        body._stats[ATTRIBUTE_LUCK] = 1;
        body._statBonuses.fill(0);
        body.sACModifier = 0;
        body.sResFireBase = body.sResFireBonus = body.sResAirBase = body.sResAirBonus = 0;
        body.sResWaterBase = body.sResWaterBonus = body.sResEarthBase = body.sResEarthBonus = 0;
        body.sResMindBase = body.sResMindBonus = body.sResSpiritBase = body.sResSpiritBonus = 0;
        body.sResBodyBase = body.sResBodyBonus = body.sResLightBase = body.sResLightBonus = 0;
        body.sResDarkBase = body.sResDarkBonus = body.sResPhysicalBase = body.sResPhysicalBonus = 0;
        body.sResMagicBase = body.sResMagicBonus = 0;
        body.health = 1000000;
        body.mana = 17;
        body.sAgeModifier = 0;
        body.timeToRecovery = 0_ticks;
        GameUI_ReloadPlayerPortraits(slot, body.uCurrentFace);
        ASSERT_TRUE(body.CanAct());
        ASSERT_EQ(body.GetActualAC(), 0);
    }
    int digitContacts = 0;
    for (int native : {112, 153}) {
        for (bool originalDigit : {true, false}) {
            SCOPED_TRACE(fmt::format("Original target digit body{} original{}", native, originalDigit));
            ASSERT_NO_FATAL_FAILURE(n::reset(game));
            auto &hero = pParty->pCharacters[0];
            hero.mana = 17;
            hero._stats[ATTRIBUTE_LUCK] = 1;
            hero.sAgeModifier = 0;
            const auto original = pMonsterStats->infos[static_cast<MonsterId>(native)];
            const bool ranged = native == 112;
            const int digit = ranged ? 2 : 3;
            const int damage = ranged ? 12 : 10; // Original112is12d8,153is10d8, both zero bonus and scripted minimum faces.
            ASSERT_EQ(original.numCharactersAttackedPerSpecialAbility, digit);
            ASSERT_EQ(original.attackPreferences, MonsterAttackPreferences{});
            ASSERT_EQ(original.attack1DamageDiceRolls, damage);
            ASSERT_EQ(original.attack1DamageDiceSides, 8);
            ASSERT_EQ(original.attack1DamageBonus, 0);
            ASSERT_EQ(original.specialAbilityType, MONSTER_SPECIAL_ABILITY_NONE);
            const int actor = game.spawnMonster(ahead(ranged ? 1000 : 200), original.id, SPAWN_STATIONARY)->id;
            auto &source = pActors[actor].monsterInfo;
            source.spell1UseChance = source.spell2UseChance = source.attack2Chance = 0; // Isolate the original primary payload and its parsed digit.
            if (!originalDigit)
                source.numCharactersAttackedPerSpecialAbility = 0; // Declared counterfactual metadata, not an original table row.
            random.hundredValue = 99; // Original153Insane multiplier1atlevel90is deliberately not triggered, its payload remains intact.
            random.hitBound = 2 * source.level + 10;
            random.hitValue = random.hitBound - 1;
            random.hitDraws = 0;
            n::ready(actor);
            const auto projectile = spriteForMonsterProjectile(source.attack1MissileType);
            ASSERT_EQ(source.attack1MissileType != MONSTER_PROJECTILE_NONE, ranged);
            ASSERT_LT(source.specialAttackLevel * source.level, 100);
            const size_t priorSpecials = specials.flatten().size();
            auto windup = stateTape(actor);
            auto receivers = tapes.custom([recipient] {
                std::vector<Recipient> result;
                for (const auto &body : pParty->pCharacters)
                    result.push_back(recipient(body));
                return result;
            });
            auto gear = tapes.custom([] { return ore_test::ownedItems(*pParty); });
            auto gold = tapes.custom([] { return pParty->GetGold(); });
            auto experience = charTapes.experiences();
            using Source = std::tuple<MonsterId, int, int, DamageType, int, int, int, MonsterSpecialAttack, int>;
            const auto map = engine->_currentLoadedMapId;
            auto payload = tapes.custom([actor, map] {
                if (engine->_currentLoadedMapId != map || actor >= pActors.size())
                    return Source{};
                const auto &body = pActors[actor].monsterInfo;
                return Source(body.id, body.numCharactersAttackedPerSpecialAbility, body.level, body.attack1Type,
                    body.attack1DamageDiceRolls, body.attack1DamageDiceSides, body.attack1DamageBonus, body.specialAttackType, body.specialAttackLevel);
            });
            using DigitPacket = std::tuple<d::Packet, SpellId, ActorAbility>;
            auto packets = tapes.custom([actor, projectile] {
                std::vector<DigitPacket> result;
                for (const auto &sprite : pSpriteObjects) {
                    if (!sprite.uObjectDescID || sprite.spell_caster_pid != Pid::actor(actor) || sprite.spriteId != projectile)
                        continue;
                    result.emplace_back(d::Packet{sprite.initialPosition, sprite.vVelocity, sprite.uFacing}, sprite.uSpellID, sprite.spellCasterAbility);
                }
                return result;
            });
            test.startTaping();
            game.tick();
            if (ranged) {
                for (int frame = 0; frame < 1500 && packets.back().empty(); ++frame)
                    game.tick();
                ASSERT_EQ(packets.back().size(), 1u); // Native multishot is a separate ability, not this numeric preference cell.
                EXPECT_EQ(std::get<1>(packets.back()[0]), SPELL_NONE);
                EXPECT_EQ(std::get<2>(packets.back()[0]), ABILITY_ATTACK1);
                ASSERT_NO_FATAL_FAILURE(n::hold(actor));
            }
            for (int frame = 0; frame < 1500 && std::get<0>(receivers.back()[0]) == 1000000; ++frame)
                game.tick();
            EXPECT_CONTAINS(windup, ranged ? AttackingRanged1 : AttackingMelee);
            std::vector<Recipient> expected = receivers.front();
            ASSERT_EQ(expected.size(), 5u);
            for (const auto &body : expected) {
                EXPECT_EQ(std::get<0>(body), 1000000);
                EXPECT_EQ(std::get<1>(body), 17);
            }
            std::get<0>(expected[0]) -= damage;
            EXPECT_EQ(receivers, tape(receivers.front(), expected)); // One actual recipient with the original digit or its declared zero contrast.
            EXPECT_EQ(payload, tape(Source(original.id, originalDigit ? digit : 0, original.level, original.attack1Type,
                damage, 8, 0, original.specialAttackType, original.specialAttackLevel)));
            EXPECT_EQ(gear, tape(gear.front()));
            EXPECT_EQ(gold, tape(gold.front()));
            EXPECT_EQ(experience, tape(experience.front()));
            EXPECT_EQ(specials.flatten().size(), priorSpecials);
            test.stopTaping();
            pActors[actor].aiState = Removed;
            ++digitContacts;
        }
    }
    EXPECT_EQ(digitContacts, 4);
    testing::Test::RecordProperty("actual_original_target_digit_primary_contrasts", digitContacts);
    testing::Test::RecordProperty("all_supported_onset_and_target_digit_contexts", 30 + digitContacts);
    EXPECT_EQ(buffRows, 10);
    EXPECT_EQ(buffConsumers, 4);
    EXPECT_EQ(healingRows, 3);
    EXPECT_EQ(meteorRows, 5);
    EXPECT_EQ(carrierRows, 3);
    EXPECT_EQ(summonRows, 3);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_declared_supported_producer_context_rows", buffRows + healingRows + meteorRows + summonRows + carrierRows);
    testing::Test::RecordProperty("actual_acquired_buff_receiving_groups", buffConsumers);
    testing::Test::RecordProperty("declared_supported_program_provenance", "Explicit scene and NPC program prerequisites, no natural class source credit");
}
