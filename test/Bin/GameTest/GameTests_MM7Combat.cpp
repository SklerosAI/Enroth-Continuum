#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <memory>
#include <numbers>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Engine/AttackList.h"
#include "Engine/Engine.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/MM6/MM6ChestMapLoadRoute.h"
#include "Engine/Mods/PrivateMods.h"
#include "Engine/Localization.h"
#include "Engine/Party.h"
#include "Engine/Random/Random.h"
#include "Engine/Resources/LOD.h"
#include "Engine/SaveLoad.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/EntitySnapshots.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/ItemEnums.h"
#include "Engine/Objects/MonsterEnums.h"
#include "Engine/Objects/MonsterEnumFunctions.h"
#include "Engine/Objects/Monsters.h"
#include "Engine/Objects/NPC.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Spells/CastSpellInfo.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"
#include "Engine/Timer.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/NPCTopics.h"
#include "GUI/UI/UIStatusBar.h"
#include "Library/Config/AnyConfigEntry.h"
#include "Library/Geometry/Rect.h"
#include "Library/Lod/LodReader.h"
#include "Library/LodFormats/LodFormats.h"
#include "Library/Snapshots/SnapshotSerialization.h"
#include "Media/Audio/AudioPlayer.h"
#include "Utility/ScopeGuard.h"

#include "NativeSaveProfileForTest.h"

MonsterProjectile ParseMissleAttackType(std::string_view missle_attack_str, MonsterMissileNames missileNames);
std::pair<int, int> MonsterPopup_Draw(unsigned int uActorID, Recti* pWindow);

static int fireballSprites() {
    // Fireballs flying or bursting on the map.
    return std::ranges::count_if(pSpriteObjects, [](const SpriteObject &object) {
        return object.uObjectDescID != 0 &&
               (object.spriteId == SPRITE_SPELL_FIRE_FIREBALL || object.spriteId == SPRITE_SPELL_FIRE_FIREBALL_IMPACT);
    });
}

static AccessibleVector<int> fireballBurstHeights() {
    // How high the bursting Fireballs on the map are, rounded.
    AccessibleVector<int> result;
    for (const SpriteObject &object : pSpriteObjects)
        if (object.uObjectDescID != 0 && object.spriteId == SPRITE_SPELL_FIRE_FIREBALL_IMPACT)
            result.push_back(std::lround(object.vPosition.z));
    return result;
}

static void startMM6NewGameThroughInput(EngineController &game) {
    game.goToMainMenu();
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (PlatformKey key : {PlatformKey::KEY_DIGIT_1, PlatformKey::KEY_DIGIT_2, PlatformKey::KEY_DIGIT_3, PlatformKey::KEY_DIGIT_4}) {
        game.pressAndReleaseKey(key);
        game.tick();
        for (int skill = 0; skill < 3; ++skill) {
            game.pressGuiButton(fmt::format("PartyCreation_Skill{}", skill));
            game.tick();
        }
        for (int attribute = 0; attribute < 7; ++attribute) {
            for (int point = 0; point < 3; ++point) {
                game.pressAndReleaseKey(PlatformKey::KEY_ADD);
                game.tick();
            }
            game.pressAndReleaseKey(PlatformKey::KEY_DOWN);
            game.tick();
        }
    }
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.tick();
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("oute3.odm"));
}

static void killMonsterWithKinAcrossTheMap(EngineController &game, TestController &test, ActorTapeRecorder &actorTapes,
                                          MapId map, Vec3f stand, Vec3f farKin, MonsterId id) {
    engine->config->debug.NoDamage.setValue(true);
    const float direction = farKin.x > stand.x ? 1.0f : -1.0f;
    const int yaw = direction > 0 ? 0 : 180;
    {
        std::optional<mm6::ScopedChestMapLoadOptIn> chestLoad;
        MM_AT_SCOPE_EXIT(if (chestLoad) game.runGameRoutine([&] { chestLoad.reset(); }));
        if (engine->gameTitle() == GameTitle::MM6)
            game.runGameRoutine([&] { chestLoad.emplace(); });
        game.teleportTo(map, stand, yaw);
    }
    ASSERT_EQ(engine->_currentLoadedMapId, map);
    game.goToGame();
    for (Actor &actor : pActors)
        actor.aiState = Removed;

    const auto onLand = [](Vec3f position) {
        bool water = false;
        int floorFace = -1;
        position.z = ODM_GetFloorLevel(position, &water, &floorFace);
        EXPECT_FALSE(water);
        EXPECT_EQ(floorFace, -1);
        return position;
    };
    const auto spawnPeasant = [&](Vec3f position) {
        Actor *actor = game.spawnMonster(position, id, SPAWN_DUMMY | SPAWN_FRIENDLY);
        actor->pos = position;
        actor->moveSpeed = 0;
        actor->hostilityGroup = monsterTypeForMonsterId(actor->monsterInfo.id);
        return actor;
    };
    const Vec3f target = onLand(stand + Vec3f(180 * direction, 0, 0));
    Actor *victim = spawnPeasant(target);
    victim->hp = 1;
    const int monster = victim->id;
    const int near = spawnPeasant(onLand(target + Vec3f(1600 * direction, 0, 0)))->id;
    const int far = spawnPeasant(onLand(farKin))->id;
    ASSERT_GE(std::abs(pActors[far].pos.x - victim->pos.x), 46400);
    ASSERT_GE(std::abs(pActors[far].pos.y - victim->pos.y), 46400);

    stand.z = onLand(stand).z + 1;
    const float eyeToTarget = victim->pos.z + victim->height / 2 - stand.z - pParty->eyeLevel;
    const int pitch = std::lround(std::atan2(eyeToTarget, 180 + pParty->_yawGranularity) * 180 / std::numbers::pi);
    game.teleportTo(engine->_currentLoadedMapId, stand, yaw, pitch);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_TRUE(pParty->hasActiveCharacter());
    ASSERT_EQ(pParty->activeCharacterIndex(), 0);
    pParty->pCharacters[0].inventory.clear();
    game.pointMouseAtActor(monster);
    ASSERT_EQ(engine->PickMouseForTargeting().pid, Pid::actor(monster));

    auto hpTape = actorTapes.hp(monster);
    auto monsterTape = actorTapes.aiState(monster);
    auto kinTape = actorTapes.custom({near, far}, [](const Actor &actor) { return actor.monsterInfo.hostilityType; });
    auto aggressorTape = actorTapes.custom({near, far}, [](const Actor &actor) { return actor.ActorEnemy(); });
    test.startTaping();
    game.tick();
    for (int frame = 0; frame < 120 && hpTape.back() > 0; ++frame) {
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
    }
    test.stopTaping();

    ASSERT_EQ(hpTape, tape(1, 0));
    EXPECT_CONTAINS(monsterTape, Dying);
    EXPECT_EQ(kinTape, tape({HOSTILITY_FRIENDLY, HOSTILITY_FRIENDLY}, {HOSTILITY_LONG, HOSTILITY_FRIENDLY}));
    EXPECT_EQ(aggressorTape, tape({false, false}, {true, false}));
}

GAME_TEST(MM7Combat, DragoonVitalsAdvanceAtEachPromotion) {
    game.startNewGame();
    auto &character = pParty->pCharacters[0];
    int tier = 0;
    for (Class classType : {CLASS_DRAGOON, CLASS_LANCER, CLASS_DRAGON_KNIGHT, CLASS_DREAD_LANCER}) {
        character.classType = classType;
        character.uLevel = 10;
        const int health = character.GetMaxHealth();
        const int mana = character.GetMaxMana();
        character.uLevel = 11;
        EXPECT_EQ(character.GetMaxHealth() - health, tier == 0 ? 4 : tier == 1 ? 6 : 8);
        EXPECT_EQ(character.GetMaxMana() - mana, tier == 0 ? 2 : tier == 1 ? 3 : 5);
        ++tier;
    }
}

GAME_TEST(MM7Combat, SpiritLashOutOfRangeDoesNotSpendMana) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM7);
    game.startNewGame();
    ASSERT_GT(pActors.size(), 10u);

    Character &caster = pParty->pCharacters[0];
    caster.setSkillValue(SKILL_SPIRIT, CombinedSkillValue(10, MASTERY_MASTER));
    caster.mana = 100;

    Actor &target = pActors[10];
    target.pos = pParty->pos + Vec3f(10000, 0, 0); // Beyond Spirit Lash's melee-only range.
    ASSERT_TRUE(target.CanBeDamaged());

    pushSpellOrRangedAttack(SPELL_SPIRIT_SPIRIT_LASH, 0, CombinedSkillValue::none(), 0, Pid(OBJECT_Actor, 10));
    game.tick();

    EXPECT_EQ(caster.mana, 100);
    EXPECT_EQ(engine->_statusBar->get(), "Spell failed");
}

GAME_TEST(MM7Combat, MonsterPopupBoundsInactiveSpellIds) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM7);
    game.startNewGame();
    ASSERT_FALSE(pActors.empty());

    Actor &actor = pActors[0];
    actor.aiState = AIState::Standing;
    actor.monsterInfo.spell1Id = static_cast<SpellId>(255);
    actor.monsterInfo.spell1UseChance = 0;
    actor.monsterInfo.spell2Id = static_cast<SpellId>(254);
    actor.monsterInfo.spell2UseChance = 0;
    engine->config->debug.FullMonsterID.setValue(true);

    auto [width, height] = MonsterPopup_Draw(0, nullptr);
    EXPECT_GT(width, 0);
    EXPECT_GT(height, 0);
}

GAME_TEST(MM7Combat, MonsterPopupKeepsRegularSpellNames) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM7);
    game.startNewGame();
    ASSERT_FALSE(pActors.empty());

    Actor &actor = pActors[0];
    actor.monsterInfo.spell1Id = SPELL_FIRE_FIRE_BOLT;
    actor.monsterInfo.spell2Id = SPELL_AIR_SPARKS;
    engine->config->debug.FullMonsterID.setValue(true);

    EXPECT_FALSE(pSpellStats->pInfos[SPELL_FIRE_FIRE_BOLT].pShortName.empty());
    EXPECT_FALSE(pSpellStats->pInfos[SPELL_AIR_SPARKS].pShortName.empty());
    auto [width, height] = MonsterPopup_Draw(0, nullptr);
    EXPECT_GT(width, 0);
    EXPECT_GT(height, 0);
}

GAME_TEST(MM6Popup, RegularMonsterSpellRenders) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);
    pActors.emplace_back();
    const unsigned int actorId = pActors.size() - 1;

    pActors[actorId].monsterInfo.spell1Id = SPELL_FIRE_FIRE_BOLT;
    pActors[actorId].monsterInfo.spell2Id = SPELL_NONE;
    engine->config->debug.FullMonsterID.setValue(true);

    auto [width, height] = MonsterPopup_Draw(actorId, nullptr);
    EXPECT_GT(width, 0);
    EXPECT_GT(height, 0);
}

GAME_TEST(MM7NpcProfession, InvalidTitleFallsBackToName) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM7);
    game.startNewGame();

    NPCData npc;
    npc.name = "Synthetic NPC";
    npc.profession = static_cast<NpcProfession>(78); // First index beyond the shared profession table.
    EXPECT_EQ(NameAndTitle(&npc), npc.name);

    npc.profession = NPC_PROFESSION_NONE; // Quest NPCs can have no profession.
    EXPECT_EQ(NameAndTitle(&npc), npc.name);
    npc.profession = NPC_PROFESSION_SMITH;
    EXPECT_NE(NameAndTitle(&npc), npc.name);
}

GAME_TEST(MM7NpcProfession, InvalidProfessionHasNoHireOption) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM7);
    game.startNewGame();

    NPCData npc;
    npc.name = "Synthetic NPC";
    npc.canJoin = true;
    npc.profession = static_cast<NpcProfession>(78);
    EXPECT_TRUE(prepareScriptedNPCDialogueTopics(&npc).empty());

    npc.profession = NPC_PROFESSION_NONE;
    EXPECT_TRUE(prepareScriptedNPCDialogueTopics(&npc).empty());
    npc.profession = NPC_PROFESSION_SMITH;
    EXPECT_EQ(prepareScriptedNPCDialogueTopics(&npc).front(), DIALOGUE_13_hiring_related);
}

GAME_TEST(MM7NpcProfession, SquireAndSageApplyDocumentedSkillBonuses) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM7);
    game.startNewGame();

    Character &character = pParty->pCharacters[0];
    for (Skill skill : allArmorSkills())
        character.setSkillValue(skill, CombinedSkillValue::novice(4));
    for (Skill skill : allWeaponSkills())
        character.setSkillValue(skill, CombinedSkillValue::novice(4));
    character.setSkillValue(SKILL_ITEM_ID, CombinedSkillValue::novice(4));
    character.setSkillValue(SKILL_MONSTER_ID, CombinedSkillValue::novice(4));

    pParty->pHirelings[0].profession = NPC_PROFESSION_SQUIRE;
    for (Skill skill : allArmorSkills())
        EXPECT_EQ(character.getActualSkillValue(skill).level(), 6) << std::to_underlying(skill);
    for (Skill skill : allWeaponSkills())
        EXPECT_EQ(character.getActualSkillValue(skill).level(), 6) << std::to_underlying(skill);
    EXPECT_EQ(character.getActualSkillValue(SKILL_ITEM_ID).level(), 4);
    EXPECT_EQ(character.getActualSkillValue(SKILL_MONSTER_ID).level(), 4);

    pParty->pHirelings[0].profession = NPC_PROFESSION_SAGE;
    EXPECT_EQ(character.getActualSkillValue(SKILL_ITEM_ID).level(), 10);
    EXPECT_EQ(character.getActualSkillValue(SKILL_MONSTER_ID).level(), 10);
}

GAME_TEST(MM6NpcProfession, ValidTitleAndHireOptionRemain) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);

    NPCData npc;
    npc.name = "Synthetic NPC";
    npc.canJoin = true;
    npc.profession = NPC_PROFESSION_SMITH;
    EXPECT_NE(NameAndTitle(&npc), npc.name);
    EXPECT_EQ(prepareScriptedNPCDialogueTopics(&npc), (std::vector<DialogueId>{DIALOGUE_WEEKDAY_TOPIC, DIALOGUE_13_hiring_related}));
}

static Pid appendCharacterDamageSprite(SpellId spell, Pid caster) {
    pSpriteObjects.emplace_back();
    SpriteObject &sprite = pSpriteObjects.back();
    sprite.uSpellID = spell;
    sprite.spell_caster_pid = caster;
    sprite.spell_level = 1;
    sprite.spell_skill = MASTERY_NOVICE;
    return Pid(OBJECT_Sprite, pSpriteObjects.size() - 1);
}

GAME_TEST(MM7CharacterSpriteDamage, RejectsSavedSpell255BeforePartyMutation) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM7);
    game.startNewGame();

    Character &target = pParty->pCharacters[0];
    target.health = 10000;
    target.conditions.set(CONDITION_SLEEP, Time::fromTicks(1));
    const Pid projectile = appendCharacterDamageSprite(static_cast<SpellId>(255), Pid(OBJECT_Sprite, 1000));

    DamageCharacterFromMonster(projectile, ABILITY_SPELL1, 0);
    EXPECT_EQ(target.health, 10000);
    EXPECT_TRUE(target.conditions.has(CONDITION_SLEEP));
}

GAME_TEST(MM7CharacterSpriteDamage, KeepsRegularSpellAndCharacterArrow) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM7);
    game.startNewGame();

    Character &target = pParty->pCharacters[0];
    target.health = 10000;
    for (auto [spell, caster] : {
             std::pair{SPELL_FIRE_FIRE_BOLT, Pid(OBJECT_Sprite, 1000)},
             std::pair{SPELL_BOW_ARROW, Pid(OBJECT_Character, 0)}}) {
        target.conditions.set(CONDITION_SLEEP, Time::fromTicks(1));
        const Pid projectile = appendCharacterDamageSprite(spell, caster);

        DamageCharacterFromMonster(projectile, ABILITY_SPELL1, 0);
        EXPECT_FALSE(target.conditions.has(CONDITION_SLEEP));
    }
}

GAME_TEST(MM6CharacterSpriteDamage, NumericCharacterArrowStillTraversesDamagePath) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);

    Character &target = pParty->pCharacters[0];
    target.health = 10000;
    target.conditions.set(CONDITION_SLEEP, Time::fromTicks(1));
    const Pid projectile = appendCharacterDamageSprite(SPELL_BOW_ARROW, Pid(OBJECT_Character, 0));

    DamageCharacterFromMonster(projectile, ABILITY_SPELL1, 0);
    EXPECT_FALSE(target.conditions.has(CONDITION_SLEEP));
}

GAME_TEST(MM7Combat, BreakWeaponAffectsEquippedSword) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM7);
    test.prepareForNextTest(10, RANDOM_ENGINE_SEQUENTIAL);
    game.startNewGame();

    Character &target = pParty->pCharacters[0];
    target.inventory.clear();
    InventoryEntry sword = target.inventory.equip(ITEM_SLOT_MAIN_HAND, Item(ITEM_BROADSWORD));
    ASSERT_FALSE(sword->IsBroken());

    for (int attempt = 0; attempt < 100 && !sword->IsBroken(); ++attempt)
        target.ReceiveSpecialAttackEffect(SPECIAL_ATTACK_BREAK_WEAPON, nullptr);

    EXPECT_TRUE(sword->IsBroken());
}

GAME_TEST(MM7Combat, BreakWeaponLeavesUnarmedTargetSafe) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM7);
    game.startNewGame();

    Character &target = pParty->pCharacters[0];
    target.inventory.clear();
    EXPECT_EQ(target.ReceiveSpecialAttackEffect(SPECIAL_ATTACK_BREAK_WEAPON, nullptr), 0);
}

GAME_TEST(MM7Combat, LichResistsMindAndBodyDamage) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM7);
    test.prepareForNextTest(10, RANDOM_ENGINE_SEQUENTIAL);
    game.startNewGame();

    Character &target = pParty->pCharacters[0];
    target.classType = CLASS_LICH;
    EXPECT_EQ(target.CalculateIncommingDamage(DAMAGE_MIND, 128), 0);
    EXPECT_EQ(target.CalculateIncommingDamage(DAMAGE_BODY, 128), 0);
    EXPECT_GT(target.CalculateIncommingDamage(DAMAGE_FIRE, 128), 0);

    target.classType = CLASS_SORCERER;
    EXPECT_GT(target.CalculateIncommingDamage(DAMAGE_MIND, 128), 0);
}

GAME_TEST(MM7Combat, DivineRestorationClearsTargetConditions) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM7);
    game.startNewGame();

    Character &target = pParty->pCharacters[0];
    Character &drinker = pParty->pCharacters[1];
    target.conditions.set(CONDITION_CURSED, Time::fromTicks(1));
    target.conditions.set(CONDITION_WEAK, Time::fromTicks(1));
    drinker.conditions.set(CONDITION_CURSED, Time::fromTicks(1));
    pParty->setActiveCharacterIndex(1);
    pParty->setHoldingItem(Item(ITEM_POTION_DIVINE_RESTORATION));

    drinker.useItem(0, true);

    EXPECT_FALSE(target.conditions.has(CONDITION_CURSED));
    EXPECT_FALSE(target.conditions.has(CONDITION_WEAK));
    EXPECT_TRUE(drinker.conditions.has(CONDITION_CURSED));
}

GAME_TEST(MM7Combat, FlamingArcherProjectileToken) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM7);
    EXPECT_EQ(ParseMissleAttackType("FireAr", MONSTER_MISSILE_NAMES_GRAYFACE), MONSTER_PROJECTILE_FLAMING_ARROW);
    EXPECT_EQ(ParseMissleAttackType("ARROWF", MONSTER_MISSILE_NAMES_GRAYFACE), MONSTER_PROJECTILE_FLAMING_ARROW);
}

GAME_TEST(MM7NpcGeneration, GeneratedHumanPortraitRanges) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM7);
    test.prepareForNextTest(10, RANDOM_ENGINE_MERSENNE_TWISTER);
    game.startNewGame();

    std::set<Sex> seen;
    for (const Actor &actor : pActors) {
        if (actor.npcId < 5000)
            continue;
        MonsterType type = monsterTypeForMonsterId(actor.monsterInfo.id);
        ASSERT_EQ(raceForMonsterType(type), RACE_HUMAN) << actor.id;
        Sex sex = sexForMonsterType(type);
        auto [minPortrait, maxPortrait] = sex == SEX_MALE ? std::pair{2, 100} : std::pair{201, 250};
        const NPCData *npc = getNPCData(actor.npcId);
        ASSERT_NE(npc, nullptr);
        EXPECT_GE(npc->portraitId, minPortrait) << actor.id;
        EXPECT_LE(npc->portraitId, maxPortrait) << actor.id;
        seen.insert(sex);
    }
    EXPECT_EQ(seen, std::set<Sex>({SEX_MALE, SEX_FEMALE}));
}

GAME_TEST(MM7Combat, DivineInterventionRecoveryFallsWithLightSkill) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM7);

    auto recoveryAtLevel = [&](int level) {
        test.prepareForNextTest(10, RANDOM_ENGINE_SEQUENTIAL);
        game.startNewGame();

        Character &caster = pParty->pCharacters[0];
        caster.classType = CLASS_PRIEST_OF_SUN;
        caster.uLevel = 100;
        caster.setSkillValue(SKILL_LIGHT, CombinedSkillValue(level, MASTERY_GRANDMASTER));
        caster.bHaveSpell[SPELL_LIGHT_DIVINE_INTERVENTION] = true;
        caster.mana = caster.GetMaxMana();

        game.castSpell(0, SPELL_LIGHT_DIVINE_INTERVENTION);
        game.tick();
        EXPECT_EQ(caster.uNumDivineInterventionCastsThisDay, 1);
        return caster.timeToRecovery;
    };

    Duration lowSkillRecovery = recoveryAtLevel(1);
    Duration highSkillRecovery = recoveryAtLevel(10);
    EXPECT_GT(lowSkillRecovery, highSkillRecovery);
}

GAME_TEST(MM7Combat, DivineInterventionPreservesZombie) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM7);
    game.startNewGame();

    Character &caster = pParty->pCharacters[0];
    caster.classType = CLASS_PRIEST_OF_SUN;
    caster.uLevel = 100;
    caster.setSkillValue(SKILL_LIGHT, CombinedSkillValue(10, MASTERY_GRANDMASTER));
    caster.bHaveSpell[SPELL_LIGHT_DIVINE_INTERVENTION] = true;
    caster.mana = caster.GetMaxMana();
    Character &zombie = pParty->pCharacters[1];
    zombie.conditions.set(CONDITION_ZOMBIE, Time::fromTicks(1));
    zombie.conditions.set(CONDITION_WEAK, Time::fromTicks(1));

    game.castSpell(0, SPELL_LIGHT_DIVINE_INTERVENTION);
    game.tick();

    EXPECT_TRUE(zombie.conditions.has(CONDITION_ZOMBIE));
    EXPECT_FALSE(zombie.conditions.has(CONDITION_WEAK));
}

GAME_TEST(MM7Combat, DeathExplosionUsesSpecialDamage) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM7);
    game.startNewGame();
    ASSERT_FALSE(pActors.empty());

    pSpriteObjects.clear();
    attackList.clear();
    Actor &actor = pActors[0];
    actor.monsterInfo.specialAbilityDamageDiceRolls = 0;
    actor.monsterInfo.specialAbilityDamageDiceSides = 0;
    actor.monsterInfo.specialAbilityDamageDiceBonus = 37;
    actor.monsterInfo.field_3C_some_special_attack = std::to_underlying(DAMAGE_FIRE);

    EXPECT_EQ(actor._43B3E0_CalcDamage(ABILITY_SPECIAL), 37);
    EXPECT_EQ(actor.abilityDamageType(ABILITY_SPECIAL), DAMAGE_FIRE);

    Actor::Explode(0);
    ASSERT_EQ(pSpriteObjects.size(), 1u);
    EXPECT_EQ(pSpriteObjects[0].spellCasterAbility, ABILITY_SPECIAL);
    processSpellImpact(0, Pid());

    ASSERT_EQ(attackList.size(), 1u);
    EXPECT_EQ(attackList[0].attackSpecial, ABILITY_SPECIAL);
    attackList.clear();
}

GAME_TEST(MM7Combat, FateImprovesCharacterAndHindersMonsterHit) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM7);
    game.startNewGame();
    ASSERT_FALSE(pActors.empty());

    Character &character = pParty->pCharacters[0];
    Actor &actor = pActors[0];
    actor.monsterInfo.ac = 1000;

    character.pCharacterBuffs[CHARACTER_BUFF_FATE]
        .Apply(pParty->GetPlayingTime() + Duration::fromMinutes(5), MASTERY_NOVICE, 10000, 0, -1);
    EXPECT_TRUE(character.characterHitOrMiss(&actor, 3, 0));
    EXPECT_TRUE(character.pCharacterBuffs[CHARACTER_BUFF_FATE].Inactive());

    actor.buffs[ACTOR_BUFF_FATE]
        .Apply(pParty->GetPlayingTime() + Duration::fromMinutes(5), MASTERY_NOVICE, 10000, 0, -1);
    EXPECT_FALSE(actor.ActorHitOrMiss(&character));
    EXPECT_TRUE(actor.buffs[ACTOR_BUFF_FATE].Inactive());
}

GAME_TEST(MM7Combat, FateUsesDocumentedBasePower) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM7);
    game.startNewGame();
    ASSERT_FALSE(pActors.empty());

    Character &caster = pParty->pCharacters[0];
    caster.setSkillValue(SKILL_SPIRIT, CombinedSkillValue(3, MASTERY_EXPERT));
    caster.mana = 100;

    pushSpellOrRangedAttack(SPELL_SPIRIT_FATE, 0, CombinedSkillValue::none(), 0, Pid(OBJECT_Actor, 0));
    game.tick();

    EXPECT_EQ(pActors[0].buffs[ACTOR_BUFF_FATE].power, 26); // 20 + 2 * Spirit skill.
}

GAME_TEST(MM7Combat, GrandmasterUnarmedRetainsMeleeEvasionAtRankBoundary) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM7);
    game.startNewGame();
    class Rolls final : public RandomEngine {
     public:
        virtual float randomFloat() override { return 0.5f; }
        virtual int random(int hi) override { return hi == 100 ? percentile : hi - 1; }
        virtual int peek(int hi) const override { return hi == 100 ? percentile : hi - 1; }
        virtual void seed(int) override {}
        int percentile = 99;
    } random;
    RandomEngine *previous = grng;
    ScopeGuard restore([&] { grng = previous; });
    grng = &random;
    ASSERT_FALSE(pActors.empty());
    auto &enemy = pActors[0];
    enemy.monsterInfo.level = 100;
    enemy.monsterInfo.attack1DamageDiceRolls = enemy.monsterInfo.attack1DamageDiceSides = 0;
    enemy.monsterInfo.attack1DamageBonus = 64;
    enemy.monsterInfo.attack1Type = DAMAGE_PHYSICAL;
    enemy.monsterInfo.specialAttackType = SPECIAL_ATTACK_NONE;
    enemy.buffs.fill(SpellBuff{});
    engine->config->debug.NoDamage.setValue(false);
    auto &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    hero.pCharacterBuffs.fill(SpellBuff{});
    hero._stats[ATTRIBUTE_SPEED] = 13;
    hero._statBonuses.fill(0);
    hero.sACModifier = 0;
    for (Skill skill : allSkills())
        hero.setSkillValue(skill, CombinedSkillValue::none());
    for (Mastery mastery : {MASTERY_MASTER, MASTERY_GRANDMASTER}) {
        for (int percentile : {9, 10}) {
            SCOPED_TRACE(fmt::format("mastery{} percentile{}", std::to_underlying(mastery), percentile));
            hero.conditions.resetAll();
            hero.setSkillValue(SKILL_UNARMED, CombinedSkillValue(10, mastery));
            hero.health = 10000;
            random.percentile = percentile;
            DamageCharacterFromMonster(Pid::actor(0), ABILITY_ATTACK1, 0);
            EXPECT_EQ(hero.health, mastery == MASTERY_GRANDMASTER && percentile < 10 ? 10000 : 9936);
        }
    }
}

GAME_TEST(MM7Combat, StandingPartyRecoversAtFullSpeedWithRunOn) {
    // A party standing still with always run on recovered at half speed.
    AnyConfigEntry *option = engine->config->gameplay.entry("fix_standing_run_recovery");
    game.startNewGame();
    engine->config->settings.AlwaysRun.setValue(true);
    Character &hero = pParty->pCharacters[0];
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        if (option)
            option->setString(fixed ? "true" : "false");
        hero.timeToRecovery = Duration::fromMinutes(10); // Longer than the wait.
        auto time = tapes.time();
        auto timer = charTapes.custom(0, [](const Character &character) { return character.timeToRecovery; });
        test.startTaping();
        game.tick(); // Record the initial state.
        pParty->_roundingDt = 0_ticks; // Halving carries an odd tick into the next frame.
        game.tick();
        test.stopTaping();
        EXPECT_EQ(timer.front() - timer.back(), fixed ? time.delta() : time.delta() / 2);
    }
}

GAME_TEST(MM7Combat, RunningPartyRecoversAtHalfSpeed) {
    // A party running with always run on recovers at half speed.
    AnyConfigEntry *option = engine->config->gameplay.entry("fix_standing_run_recovery");
    game.startNewGame();
    if (option)
        option->setString("true");
    engine->config->settings.AlwaysRun.setValue(true);
    pParty->pCharacters[0].timeToRecovery = Duration::fromMinutes(10); // Longer than the run.
    auto time = tapes.time();
    auto timer = charTapes.custom(0, [](const Character &character) { return character.timeToRecovery; });
    auto position = tapes.custom([] { return pParty->pos; });
    game.pressKey(PlatformKey::KEY_UP);
    game.tick(); // The party starts running.
    test.startTaping();
    game.tick(); // Record the initial state.
    pParty->_roundingDt = 0_ticks; // Halving carries an odd tick into the next frame.
    game.tick();
    test.stopTaping();
    game.releaseKey(PlatformKey::KEY_UP);
    EXPECT_NE(position.front(), position.back());
    EXPECT_EQ(timer.front() - timer.back(), time.delta() / 2);
}

GAME_TEST(MM7Combat, NewGameDuringATurnBasedFireBoltKeepsTheNextTurnsMoving) {
    // A new game started while a turn-based Fire Bolt was in flight left the next turn-based combat waiting for the bolt forever.
    auto activeCharacterTape = tapes.activeCharacterIndex();
    auto turnBasedTape = tapes.turnBasedMode();
    engine->config->debug.AllMagic.setValue(true);
    game.startNewGame();
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick(5); // Turn based mode opens with a short pause before the party's turn.
    game.castQuickSpell(0, SPELL_FIRE_FIRE_BOLT);
    game.tick(3); // The bolt is in flight, as Issue1447a checks.

    engine->config->debug.NoActors.setValue(true);
    game.startNewGame();
    test.startTaping();
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    for (int i = 0; i < 8; i++) {
        game.pressAndReleaseKey(PlatformKey::KEY_B); // Pass.
        do {
            game.tick();
        } while (!pParty->hasActiveCharacter());
    }
    EXPECT_EQ(turnBasedTape, tape(true));
    EXPECT_EQ(activeCharacterTape, tape(-1, 0, 1, 2, 3, 0, 1, -1, 1));
}

GAME_TEST(MM7Combat, FireballBurstingOnTheFloorHurtsThePartyAndAMonsterBehindIt) {
    // A Fireball that burst on the floor hurt nobody, the floor hid the burst. The party looks down in a Castle
    // Harmondale hall and casts one onto the floor in front of it, with a monster standing behind it.
    engine->config->debug.NoActors.setValue(true);
    engine->config->debug.AllMagic.setValue(true);
    game.startNewGame();
    game.teleportTo(MAP_CASTLE_HARMONDALE, Vec3f(-3900, 900, 1), 180); // In the east hall, facing west along it.
    engine->config->debug.NoActors.setValue(false);
    for (Character &character : pParty->pCharacters)
        character.health = 1000; // Health fixture, the party lives through its own Fireball.
    const int monster = game.spawnMonster(Vec3f(-3700, 900, 1), MONSTER_GOBLIN_A, SPAWN_DUMMY)->id; // Out of sight, so not the target.

    auto burstTape = tapes.custom([] { return fireballBurstHeights(); });
    auto partyHpTape = tapes.totalHp();
    auto monsterHpTape = actorTapes.hp(monster);
    test.startTaping();
    game.pressKey(PlatformKey::KEY_DELETE); // Look down.
    game.tick(10);
    game.releaseKey(PlatformKey::KEY_DELETE);
    game.castQuickSpell(0, SPELL_FIRE_FIREBALL);
    for (int frame = 0; frame < 30 && fireballSprites() > 0; ++frame)
        game.tick(); // The Fireball flies down to the floor and bursts.
    test.stopTaping();

    EXPECT_CONTAINS(burstTape, tape(0)); // On the floor.
    EXPECT_LT(partyHpTape.back(), partyHpTape.front());
    EXPECT_LT(monsterHpTape.back(), monsterHpTape.front());
}

GAME_TEST(MM7Combat, LosingMovieOnEmeraldIslandGivesTheMusicBack) {
    // After the losing movie the music stayed off. A party that dies on Emerald Island wakes up there, and with no map
    // to load nothing started the island's track again.
    engine->config->debug.NoActors.setValue(true);
    game.startNewGame();
    ASSERT_EQ(pAudioPlayer->playingMusicTrack(), pMapTable->pInfos[MAP_EMERALD_ISLAND].musicId);
    engine->config->debug.NoVideo.setValue(false);

    auto videosTape = tapes.videoRequests();
    auto deathsTape = tapes.deaths();
    auto mapTape = tapes.map();
    auto screenTape = tapes.screen();
    auto timerTape = tapes.custom([] { return gameTimer->isPaused(); });
    auto musicTape = tapes.custom([] { return pAudioPlayer->isMusicPaused(); });
    test.startTaping();
    game.tick(); // The frame the party dies in isn't drawn, so the tapes need a frame from before it.
    for (Character &character : pParty->pCharacters)
        character.receiveDamage(10000, DAMAGE_PHYSICAL); // The party falls in a fight.
    for (int frame = 0; frame < 10 && current_screen_type != SCREEN_VIDEO; ++frame)
        game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_VIDEO);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    test.stopTaping();

    EXPECT_EQ(videosTape.flatten(), tape<std::string>("losegame"));
    EXPECT_EQ(deathsTape, tape(0, 1));
    EXPECT_EQ(mapTape, tape(MAP_EMERALD_ISLAND));
    EXPECT_EQ(screenTape, tape(SCREEN_GAME, SCREEN_VIDEO, SCREEN_GAME));
    EXPECT_EQ(timerTape, tape(false, true, false));
    EXPECT_EQ(musicTape, tape(false, true, false));
}

GAME_TEST(MM7Combat, KillingAMonsterLeavesItsKinAcrossTheMapFriendly) {
    // A peasant's kin turned hostile from across the map when the party killed the peasant.
    game.startNewGame();
    killMonsterWithKinAcrossTheMap(game, test, actorTapes, pMapTable->GetMapInfo("out11.odm"),
        {-15360, 15232, 1}, {31220, -31168, 0}, MONSTER_PEASANT_HUMAN1_MALE_A_A);
}

GAME_TEST(MM6Combat, KillingAMonsterLeavesItsKinAcrossTheMapFriendly) {
    // A peasant's kin turned hostile from across the map when the party killed the peasant.
    ASSERT_NO_FATAL_FAILURE(startMM6NewGameThroughInput(game));
    killMonsterWithKinAcrossTheMap(game, test, actorTapes, pMapTable->GetMapInfo("outc2.odm"),
        {15360, -16512, 161}, {-31220, 29888, 160}, static_cast<MonsterId>(121));
}

GAME_TEST(MM7Combat, TelepathyLeavesTheCorpseItsRandomTreasure) {
    // Telepathy rolled a monster's treasure early, and looting its corpse gave the gold but never the item. A party that
    // left the map before looting lost the item too, because the corpse then rolled anew.
    for (const auto &[fix, leave] : {std::pair(true, false), std::pair(true, true), std::pair(false, false), std::pair(false, true)}) {
        SCOPED_TRACE(fmt::format("fix={} leave={}", fix, leave));
        test.prepareForNextTest();
        engine->config->gameplay.FixPersistentArtifactLoot.setValue(fix);
        engine->config->debug.NoActors.setValue(true);
        engine->config->debug.AllMagic.setValue(true);
        game.startNewGame();
        engine->config->debug.NoActors.setValue(false);
        const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
        Actor *hydra = game.spawnMonster(pParty->pos + ahead * 250, MONSTER_HYDRA_A, SPAWN_DUMMY); // Close enough that its corpse stays in reach.
        ASSERT_EQ(hydra->monsterInfo.treasureDropChance, 100);
        hydra->hp = 1;
        const int monster = hydra->id;
        const Vec3f stand = pParty->pos;
        const int yaw = pParty->_viewYaw * 90 / 512; // teleportTo takes degrees.

        auto treasureTape = tapes.custom([&] { return engine->_currentLoadedMapId == MAP_EMERALD_ISLAND ? pActors[monster].items[2].itemId : ITEM_NULL; });
        auto itemsTape = tapes.custom([] {
            AccessibleVector<ItemId> result;
            for (const Character &character : pParty->pCharacters)
                for (InventoryConstEntry entry : character.inventory.entries())
                    result.push_back(entry->itemId);
            if (pParty->pPickedItem.itemId != ITEM_NULL)
                result.push_back(pParty->pPickedItem.itemId);
            std::ranges::sort(result);
            return result;
        });
        auto goldTape = tapes.gold();
        auto mapTape = tapes.map();
        test.startTaping();
        game.castSpell(0, SPELL_MIND_TELEPATHY);
        game.pointMouseAtActor(monster);
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick();
        game.pointMouseAtActor(monster);
        for (int frame = 0; frame < 300 && !pActors[monster].IsNotAlive(); ++frame) { // Blows can miss.
            game.pressAndReleaseKey(PlatformKey::KEY_A);
            game.tick();
        }
        for (int frame = 0; frame < 100 && pActors[monster].aiState != Dead; ++frame)
            game.tick(); // The hydra falls.
        if (leave) {
            game.pressAndReleaseKey(PlatformKey::KEY_F5); // Quicksave, which stores the map with the corpse.
            game.tick();
            game.teleportTo(MAP_HARMONDALE, Vec3f(-17331, 12547, 465), 0);
            game.teleportTo(MAP_EMERALD_ISLAND, stand, yaw);
        }
        game.pointMouseAtActor(monster);
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick();
        test.stopTaping();

        EXPECT_EQ(mapTape, leave ? tape(MAP_EMERALD_ISLAND, MAP_HARMONDALE, MAP_EMERALD_ISLAND) : tape(MAP_EMERALD_ISLAND));
        const auto looted = itemsTape.back();
        const auto before = itemsTape.front();
        EXPECT_GT(goldTape.delta(), 0);
        if (fix) {
            EXPECT_EQ(treasureTape, tape(ITEM_NULL)); // Telepathy rolls no treasure, the corpse does.
            EXPECT_EQ(looted.size(), before.size() + 1);
        } else {
            const auto rolled = treasureTape.filter([](ItemId item) { return item != ITEM_NULL; });
            ASSERT_FALSE(rolled.empty());
            EXPECT_EQ(std::ranges::count(looted, rolled.front()), std::ranges::count(before, rolled.front()));
            EXPECT_EQ(looted.size(), before.size() + leave); // Only a corpse that forgot the inspection rolls anew.
        }
    }
}

GAME_TEST(MM7Combat, TelepathyTreasureInAnOlderSaveDropsFromTheCorpse) {
    // A save made with fix_persistent_artifact_loot off held the treasure Telepathy had rolled, and with the flag on
    // the corpse rolled a new item in its place, so the rolled one was lost.
    engine->config->gameplay.FixPersistentArtifactLoot.setValue(false);
    engine->config->debug.NoActors.setValue(true);
    engine->config->debug.AllMagic.setValue(true);
    game.startNewGame();
    engine->config->debug.NoActors.setValue(false);
    const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    Actor *hydra = game.spawnMonster(pParty->pos + ahead * 250, MONSTER_HYDRA_A, SPAWN_DUMMY);
    ASSERT_EQ(hydra->monsterInfo.treasureDropChance, 100);
    hydra->hp = 1;
    const int monster = hydra->id;

    auto treasureTape = tapes.custom([&] { return monster < std::ssize(pActors) ? pActors[monster].items[2].itemId : ITEM_NULL; });
    auto itemsTape = tapes.custom([] {
        AccessibleVector<ItemId> result;
        for (const Character &character : pParty->pCharacters)
            for (InventoryConstEntry entry : character.inventory.entries())
                result.push_back(entry->itemId);
        if (pParty->pPickedItem.itemId != ITEM_NULL)
            result.push_back(pParty->pPickedItem.itemId);
        std::ranges::sort(result);
        return result;
    });
    test.startTaping();
    game.castSpell(0, SPELL_MIND_TELEPATHY);
    game.pointMouseAtActor(monster);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    game.pointMouseAtActor(monster);
    for (int frame = 0; frame < 300 && !pActors[monster].IsNotAlive(); ++frame) { // Blows can miss.
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
    }
    for (int frame = 0; frame < 100 && pActors[monster].aiState != Dead; ++frame)
        game.tick(); // The hydra falls.
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick();
    const std::string save = getCurrentQuickSave();
    engine->config->gameplay.FixPersistentArtifactLoot.setValue(true);
    game.pressAndReleaseKey(PlatformKey::KEY_F9);
    game.skipLoadingScreen();
    ASSERT_EQ(engine->_lastLoadedSaveFileName, save);
    game.pointMouseAtActor(monster);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    test.stopTaping();

    const auto rolled = treasureTape.filter([](ItemId item) { return item != ITEM_NULL; }).unique();
    ASSERT_EQ(rolled.size(), 1);
    EXPECT_EQ(treasureTape.front(), ITEM_NULL);
    EXPECT_EQ(treasureTape.back(), ITEM_NULL);
    AccessibleVector<ItemId> looted = itemsTape.front();
    looted.push_back(rolled.front());
    std::ranges::sort(looted);
    EXPECT_EQ(itemsTape.back(), looted); // The rolled item and nothing else.
}

GAME_TEST(MM7Combat, QuickloadRefusesASaveWithAnUnknownCorpseTreasure) {
    // A save whose monster held an item number past the end of the item table in its treasure slot loaded, and
    // looting that corpse read past the item table.
    game.startNewGame();
    NativeSaveProfileForTest profile;
    std::filesystem::create_directory(profile.root() / "saves");
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick();
    const std::string path = "saves/" + getCurrentQuickSave();
    auto save = std::make_unique<SaveGame_MM7>();
    deserialize(Blob::fromString(profile.read(path)), save.get());
    auto base = std::make_unique<OutdoorLocation_MM7>();
    deserialize(lod::decodeMaybeCompressed(pGames_LOD->read("out01.odm")), base.get());
    auto delta = std::make_unique<OutdoorDelta_MM7>();
    deserialize(lod::decodeMaybeCompressed(save->mapDeltas.at("out01.ddm")), delta.get(), tags::context(*base));
    delta->actors.at(0).items[2].itemId = std::to_underlying(ITEM_LAST_VALID) + 1;
    Blob deltaBytes;
    serialize(*delta, &deltaBytes);
    save->mapDeltas["out01.ddm"] = lod::encodeCompressed(deltaBytes);
    Blob saveBytes;
    serialize(*save, &saveBytes);
    profile.write(path, std::string(saveBytes.str()));
    auto loadedTape = tapes.custom([] { return engine->_lastLoadedSaveFileName; });
    auto statusTape = tapes.statusBar();
    test.startTaping();

    game.pressAndReleaseKey(PlatformKey::KEY_F9);
    game.tick();

    EXPECT_EQ(loadedTape.size(), 1);
    EXPECT_CONTAINS(statusTape, localization->str(LSTR_ERROR));
}
