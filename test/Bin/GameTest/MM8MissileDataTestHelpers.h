#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <tuple>

#include "MM8FortuneTestHelpers.h"
#include "Application/GameConfig.h"
#include "Engine/Engine.h"
#include "Engine/mm7_data.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/LocationFunctions.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Objects/Item.h"
#include "Engine/Objects/MonsterEnums.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Snapshots/TableSerialization.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"
#include "GUI/UI/UIStatusBar.h"
#include "Utility/Exception.h"
#include "Utility/ScopeGuard.h"

namespace missile_data_test {
inline constexpr int trashIndex = 549;
inline constexpr int portalIndex = 690;
inline constexpr Vec3f doorwaySource = {504, -2304, 1};
inline constexpr Vec3f doorwayTarget = {504, -1280, 1};
inline constexpr float doorwayCrossingY = -1800;

// Explicit startup-resource comparison fixture. Uses the production loader, never a replacement event provider.
inline void policies(bool radius, bool trash, bool skills = true) {
    // Native persistence requires the complete original actor material; isolate combat by state after loading it.
    engine->config->debug.NoActors.setValue(false);
    engine->config->debug.NoDamage.setValue(true); // Actual arrow receiving explicitly enables damage at its boundary.
    engine->config->gameplay.FixMM8JuggernautRadius.setValue(radius);
    engine->config->gameplay.FixMM8TrashPerception.setValue(trash);
    engine->config->gameplay.FixMM8EventSkills.setValue(skills);
    engine->resources()->open(engine->config->graphics.Saturation.value(), engine->config->graphics.Lightness.value(),
                              GameTitle::MM8, true, radius, trash, true, true, true, true, true, true, true, true, true,
                              true, true, true, true, true, true, true, true, skills);
    deserialize(engine->resources()->eventsData("dmonlist.bin"), pMonsterList, GameTitle::MM8);
    engine->_globalEventMap = EvtProgram::load(engine->resources()->eventsData("global.evt"), GameTitle::MM8);
}
inline void begin(EngineController &game, bool radius = true, bool trash = true, bool skills = true) {
    policies(radius, trash, skills);
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    engine->config->gameplay.MM8MonsterLootRerollInGame.setValue(false);
    engine->config->gameplay.MM8OtherLootRerollInGame.setValue(false);
    for (Actor &actor : pActors)
        actor.aiState = Removed;
}
inline void trashMap(EngineController &game) {
    game.teleportTo(pMapTable->GetMapInfo("out02.odm"), {2728, 1280, 193}, 270);
    for (Actor &actor : pActors)
        actor.aiState = Removed;
    ASSERT_LT(trashIndex, pLevelDecorations.size());
    auto &trash = pLevelDecorations[trashIndex];
    ASSERT_EQ(std::to_underlying(trash.uDecorationDescID), 192);
    ASSERT_EQ(trash.uEventID, 0);
    ASSERT_TRUE(trash.IsInteractive());
    ASSERT_GE(trash.eventVarId, 0);
    ASSERT_LT(trash.eventVarId, 124);
}
inline int trashEvent() {
    return decorationGlobalEvent(engine->_persistentVariables.decorVars[pLevelDecorations[trashIndex].eventVarId]);
}
inline void clickTrash(EngineController &game) {
    game.goToGame();
    game.pointMouseAtDecoration(trashIndex);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
}
inline void perception(bool perception, bool repair) {
    auto &hero = pParty->pCharacters.rosterAt(0);
    hero.setSkillValue(SKILL_PERCEPTION, perception ? CombinedSkillValue(1, MASTERY_NOVICE) : CombinedSkillValue::none());
    hero.setSkillValue(SKILL_REPAIR, repair ? CombinedSkillValue(1, MASTERY_NOVICE) : CombinedSkillValue::none());
}
inline void collectTrash(EngineController &game, bool fixed, bool learnedPerception = true, bool learnedRepair = false, int branch = 0) {
    ASSERT_NO_FATAL_FAILURE(trashMap(game));
    ASSERT_EQ(trashEvent(), 282);
    perception(learnedPerception, learnedRepair);
    pParty->pCharacters.rosterAt(0).conditions.resetAll();
    const auto before = ore_test::ownedItems(*pParty);
    const auto gold = pParty->GetGold();
    {
        auto *random = application->component<EngineRandomComponent>();
        const auto previous = random->captureGameplayState();
        MM_AT_SCOPE_EXIT(random->setType(previous.type); random->restoreGameplayState(previous));
        random->setType(RANDOM_ENGINE_SEQUENTIAL);
        random->restoreGameplayState({RANDOM_ENGINE_SEQUENTIAL, {}, static_cast<uint32_t>(branch - 1)});
        ASSERT_NO_FATAL_FAILURE(clickTrash(game));
    } // Restore serializable ordinary RNG before any save.
    const bool failedSkill = !(fixed ? learnedPerception : learnedRepair);
    const auto &conditions = pParty->pCharacters.rosterAt(0).conditions;
    EXPECT_EQ(conditions.has(CONDITION_DISEASE_WEAK) || conditions.has(CONDITION_DISEASE_MEDIUM), failedSkill);
    if (failedSkill) {
        EXPECT_EQ(engine->_statusBar->get(), pNPCTopics[(fixed ? 726 : 726 + branch) - 1].pText);
        EXPECT_EQ(conditions.has(CONDITION_DISEASE_MEDIUM), branch == 2);
    }
    ASSERT_NE(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_EQ(ore_test::ownedItems(*pParty), before); // Native reward arrives on the cursor first.
    EXPECT_EQ(pParty->GetGold(), gold); // This native heap charges no fee.
    EXPECT_EQ(trashEvent(), 284);
    ASSERT_NO_FATAL_FAILURE(ore_test::stashHeld(game));
    const auto owned = ore_test::ownedItems(*pParty);
    ASSERT_NO_FATAL_FAILURE(clickTrash(game));
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
    EXPECT_EQ(pParty->GetGold(), gold);
}
inline int juggernaut() {
    for (const Actor &actor : pActors)
        if (std::to_underlying(actor.monsterInfo.id) >= 157 && std::to_underlying(actor.monsterInfo.id) <= 159)
            return actor.id;
    throw Exception("Native Druid Circle has no generated Juggernaut");
}
inline void doorwayMap(EngineController &game, bool fixed) {
    game.teleportTo(pMapTable->GetMapInfo("d23.blv"), doorwayTarget, 270);
    ASSERT_EQ(uCurrentlyLoadedLevelType, LEVEL_INDOOR);
    ASSERT_LT(portalIndex, pIndoor->faces.size());
    const auto &portal = pIndoor->faces[portalIndex];
    ASSERT_TRUE(portal.isPortal());
    EXPECT_EQ(portal.sectorId, 11);
    EXPECT_EQ(portal.backSectorId, 2);
    // Native portal, not an authored collision fixture. Its true opening is 336 wide; bounds include a five-unit pad.
    EXPECT_EQ(portal.boundingBox.x2 - portal.boundingBox.x1, 346);
    const int actor = juggernaut();
    for (Actor &other : pActors)
        if (other.id != actor)
            other.aiState = Removed;
    EXPECT_EQ(pActors[actor].radius, fixed ? 166 : 175);
}
inline void chase(EngineController &game, bool fixed) {
    const int id = juggernaut();
    auto &actor = pActors[id];
    // Declared placement and hostility only; the actor, portal, animation, movement and collisions remain native.
    actor.pos = doorwaySource;
    actor.initialPosition = doorwaySource;
    actor.guardingPosition = doorwaySource;
    actor.velocity = {};
    actor.sectorId = pIndoor->GetSector(doorwaySource);
    actor.tetherDistance = 4096;
    actor.monsterInfo.hostilityType = HOSTILITY_LONG;
    actor.attributes |= ACTOR_AGGRESSOR;
    actor.aiState = Standing;
    actor.currentActionTime = 0_ticks;
    actor.currentActionLength = 0_ticks;
    pParty->pos = doorwayTarget;
    pParty->velocity = {};
    ASSERT_EQ(actor.sectorId, 11);
    ASSERT_EQ(pIndoor->GetSector(doorwayTarget), 2);
    int floorSector = 0;
    int floorFace = -1;
    ASSERT_EQ(GetIndoorFloorZ(doorwaySource + Vec3f(0, 0, actor.radius), &floorSector, &floorFace), 0);
    ASSERT_EQ(floorSector, 11);
    ASSERT_EQ(GetIndoorFloorZ(doorwayTarget + Vec3f(0, 0, pParty->radius), &floorSector, &floorFace), 0);
    ASSERT_EQ(floorSector, 2);
    ASSERT_EQ(floorFace, 18);
    // AI subtracts the actor radius before comparing meleeRange. The old -1504 target let even the corrected
    // body stop before the portal at -1904. This supported native floor keeps pursuit active through the threshold.
    ASSERT_GT(doorwayTarget.y - doorwayCrossingY - actor.radius, meleeRange);
    const auto owned = ore_test::ownedItems(*pParty);
    const auto gold = pParty->GetGold();
    bool approached = false;
    bool crossed = false;
    for (int frame = 0; frame < 600; ++frame) {
        game.tick();
        approached |= pActors[id].pos.y > doorwaySource.y + 50;
        crossed |= pActors[id].pos.y > doorwayCrossingY;
        if (crossed)
            break;
    }
    EXPECT_TRUE(approached); // Distinguish a blocked aperture from an actor that never pursued the party.
    EXPECT_EQ(crossed, fixed) << "Actor position: " << pActors[id].pos.x << ", " << pActors[id].pos.y << ", " << pActors[id].pos.z;
    EXPECT_EQ(pActors[id].radius, fixed ? 166 : 175);
    if (crossed)
        EXPECT_EQ(pActors[id].sectorId, 2);
    EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
    EXPECT_EQ(pParty->GetGold(), gold);
    pActors[id].aiState = Standing;
}
inline Item nativeGear(ItemSlot slot, uint8_t tag, ItemEnchantment enchantment = ITEM_ENCHANTMENT_NULL) {
    for (int number = 1; number <= 151; ++number) {
        Item item;
        mm8::setItemIdIntoNull(&item, static_cast<ItemId>(number));
        if (item.type() != (slot == ITEM_SLOT_OFF_HAND ? ITEM_TYPE_SHIELD : slot == ITEM_SLOT_ARMOUR ? ITEM_TYPE_ARMOUR : ITEM_TYPE_RING))
            continue;
        item.specialEnchantment = enchantment;
        item.flags = ITEM_IDENTIFIED;
        item.mm8RawRecord->setRawByte(MM8ItemByte::PADDING, tag);
        item.mm8RawRecord->setRawByte(MM8ItemByte::OWNER, 13);
        return item;
    }
    throw Exception("Missing declared native equipment type");
}
inline void mitigationGear(bool personal, bool shielding, bool storm, bool gm, bool broken = false, bool backpack = false) {
    auto &hero = pParty->pCharacters.rosterAt(0);
    // Explicit legal equipment/stat/buff preparation, not natural acquisition or spell-learning evidence.
    hero.inventory.clear();
    hero.uLevel = 100;
    hero.conditions.resetAll();
    hero.health = hero.GetMaxHealth();
    hero.setSkillValue(SKILL_SHIELD, CombinedSkillValue(10, gm ? MASTERY_GRANDMASTER : MASTERY_MASTER));
    hero.pCharacterBuffs[CHARACTER_BUFF_SHIELD].Reset();
    if (personal)
        hero.pCharacterBuffs[CHARACTER_BUFF_SHIELD].Apply(pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_NOVICE, 1, 0, 0);
    pParty->pPartyBuffs[PARTY_BUFF_SHIELD].Reset();
    for (const auto &[slot, tag, enchantment] : {
            std::tuple{ITEM_SLOT_OFF_HAND, uint8_t(0xB1), ITEM_ENCHANTMENT_NULL},
            std::tuple{ITEM_SLOT_ARMOUR, uint8_t(0xB2), shielding ? ITEM_ENCHANTMENT_OF_SHIELDING : ITEM_ENCHANTMENT_NULL},
            std::tuple{ITEM_SLOT_RING1, uint8_t(0xB3), storm ? ITEM_ENCHANTMENT_OF_STORM : ITEM_ENCHANTMENT_NULL}}) {
        Item item = nativeGear(slot, tag, enchantment);
        if (item.skill() != SKILL_MISC && item.skill() != SKILL_SHIELD)
            hero.setSkillValue(item.skill(), CombinedSkillValue(1, MASTERY_NOVICE));
        if (broken)
            item.flags |= ITEM_BROKEN;
        if (backpack)
            ASSERT_TRUE(hero.inventory.tryAdd(item));
        else
            ASSERT_TRUE(hero.inventory.tryEquip(slot, item));
    }
}
inline void arrow(EngineController &game, int expectedDamage) {
    // Declared clear outdoor firing lane; no supplied collision geometry or direct damage/cast dispatch.
    game.teleportTo(pMapTable->GetMapInfo("out01.odm"), {13858, -19595, 1}, 0);
    game.goToGame();
    engine->config->debug.NoDamage.setValue(false);
    auto &hero = pParty->pCharacters.rosterAt(0);
    for (Actor &actor : pActors)
        actor.aiState = Removed;
    // Native body and sprite, explicitly supplied physical missile/damage slots; not a natural caster-row claim.
    const int id = game.spawnMonster(pParty->pos + Vec3f(1000, 0, 0), static_cast<MonsterId>(145), SPAWN_STATIONARY)->id;
    auto &actor = pActors[id];
    actor.monsterInfo.attack1MissileType = MONSTER_PROJECTILE_ARROW;
    actor.monsterInfo.attack1Type = DAMAGE_PHYSICAL;
    actor.monsterInfo.attack1DamageDiceRolls = 1;
    actor.monsterInfo.attack1DamageDiceSides = 1;
    actor.monsterInfo.attack1DamageBonus = 254;
    actor.monsterInfo.attack2Chance = 0;
    actor.monsterInfo.spell1UseChance = 0;
    actor.monsterInfo.spell2UseChance = 0;
    actor.buffs[ACTOR_BUFF_BLESS].Apply(pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_NOVICE, 1000, 0, 0);
    const auto owned = ore_test::ownedItems(*pParty);
    const auto cursor = ore_test::nativeItem(pParty->pPickedItem);
    const int gold = pParty->GetGold();
    const int mana = hero.mana;
    const int health = hero.health;
    bool windup = false;
    bool sprite = false;
    for (int frame = 0; frame < 600 && hero.health == health; ++frame) {
        game.tick();
        windup |= pActors[id].aiState == AttackingRanged1;
        for (const auto &object : pSpriteObjects)
            sprite |= object.spriteId == SPRITE_PROJECTILE_ARROW && object.spell_caster_pid == Pid::actor(id);
    }
    pActors[id].aiState = Removed;
    EXPECT_TRUE(windup);
    EXPECT_TRUE(sprite);
    EXPECT_EQ(health - hero.health, expectedDamage);
    EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
    EXPECT_EQ(ore_test::nativeItem(pParty->pPickedItem), cursor);
    EXPECT_EQ(pParty->GetGold(), gold);
    EXPECT_EQ(hero.mana, mana);
    engine->config->debug.NoDamage.setValue(true);
}
} // namespace missile_data_test
