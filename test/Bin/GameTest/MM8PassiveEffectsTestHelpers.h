#pragma once

#include <array>
#include <algorithm>
#include <string>
#include <utility>

#include "MM8ItemEffectTestHelpers.h"
#include "MM8ProfileTestHelpers.h"
#include "Engine/Evt/EvtInterpreter.h"
#include "Engine/MM8/MM8ConditionRules.h"
#include "Engine/MM8/MM8RegenerationRules.h"
#include "Engine/Objects/Monsters.h"
#include "Engine/Spells/SpellBuff.h"
#include "GUI/GUIButton.h"
#include "GUI/UI/UIHouses.h"

namespace passive_test {
inline void emptySite(EngineController &game) {
    // Preserve complete original actor loading and save provenance. Quiesce the loaded records, never omit them.
    ASSERT_FALSE(engine->config->debug.NoActors.value());
    game.teleportTo(pMapTable->GetMapInfo("pbp.odm"), {13858, -19595, 1}, 90);
    ASSERT_FALSE(engine->config->debug.NoActors.value());
    for (Actor &actor : pActors)
        actor.aiState = Removed;
}

inline void equip(EngineController &game, Item item) {
    auto &hero = pParty->pCharacters[0];
    ASSERT_TRUE(hero.CanEquip_RaceAndAlignmentCheck(item.itemId));
    if (isWeapon(item.type()) || item.type() == ITEM_TYPE_ARMOUR || item.isShield()) {
        ASSERT_GE(hero.maxSkillMastery(item.skill()), MASTERY_NOVICE);
        hero.setSkillValue(item.skill(), CombinedSkillValue(1, MASTERY_NOVICE)); // Declared legal equipment prerequisite.
    }
    const auto entry = hero.inventory.tryAdd(item);
    ASSERT_TRUE(entry);
    game.goToInventory(0);
    game.pressAndReleaseButton(BUTTON_LEFT, effect_test::point(entry));
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, item.itemId);
    game.pressAndReleaseButton(BUTTON_LEFT, {540, 180});
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    ASSERT_EQ(hero.inventory.find(item.itemId).zone(), INVENTORY_ZONE_EQUIPMENT);
    game.goToGame();
}

inline void createPaidRegenerator(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game, CLASS_MM8_VAMPIRE));
    auto &hero = pParty->pCharacters[0];
    ASSERT_FALSE(hero.getSkillValue(SKILL_REGENERATION));
    pParty->SetGold(1000); // Payment fixture for the original500-gold temple lesson.
    game.teleportTo(pMapTable->GetMapInfo("out01.odm"), {9316, 9386, 1792}, 0);
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    ASSERT_NE(window_SpeakInHouse, nullptr);
    game.pressGuiButton("HouseDialogue_Option2");
    game.tick();
    game.pressGuiButton("HouseDialogue_Option0");
    game.tick();
    EXPECT_EQ(hero.getSkillValue(SKILL_REGENERATION), CombinedSkillValue(1, MASTERY_NOVICE));
    EXPECT_EQ(pParty->GetGold(), 500);
    game.goToGame();
    ASSERT_NO_FATAL_FAILURE(emptySite(game));
    hero.inventory.clear();
    hero.uLevel = 40; // Declared resource-cap reserve; no training/progression claim.
}

inline void waitFiveMinutes(EngineController &game) {
    game.goToGame();
    ASSERT_FALSE(engine->config->debug.NoActors.value()); // Wait5Minutes is REST_WAIT, not the REST_HEAL encounter path.
    const Time before = pParty->GetPlayingTime();
    const int food = pParty->GetFood();
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_REST);
    game.pressGuiButton("Rest_Wait5Minutes");
    game.tick();
    for (int frame = 0; frame < 200 && remainingRestTime; ++frame)
        game.tick();
    ASSERT_EQ(remainingRestTime, 0_ticks);
    EXPECT_GE(pParty->GetPlayingTime(), before + Duration::fromMinutes(5));
    EXPECT_LT(pParty->GetPlayingTime(), before + Duration::fromMinutes(6));
    EXPECT_EQ(pParty->GetFood(), food);
    game.goToGame();
}

inline void addHealthyWitness() {
    // Explicit original retained-body occupancy fixture, not a natural recruitment claim.
    EvtInstruction add(EVENT_Add);
    add.data.variable_descr.type = VAR_MM8_Players;
    add.data.variable_descr.value = 4;
    ASSERT_EQ(EvtInterpreter().executeInstruction(add).type, EVT_FLOW_NEXT);
    ASSERT_EQ(pParty->pCharacters.size(), 2u);
    pParty->pCharacters[1].conditions = {};
    pParty->pCharacters[1].health = pParty->pCharacters[1].GetMaxHealth();
}

inline void prepareProfile(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(createPaidRegenerator(game));
    ASSERT_NO_FATAL_FAILURE(equip(game, effect_test::nativeItem(static_cast<ItemId>(520))));
    ASSERT_NO_FATAL_FAILURE(equip(game, effect_test::nativeItem(static_cast<ItemId>(513))));
    engine->config->gameplay.RegenStacking.setValue(true);
    // Reach a partial interval by ordinary frame progression. Never replace playing_time or last_regenerated.
    const auto now = pParty->GetPlayingTime().toDurationSinceSilence();
    auto deadline = now.roundedDown(Duration::fromMinutes(5)) + Duration::fromMinutes(2);
    if (deadline <= now)
        deadline += Duration::fromMinutes(5);
    for (int frame = 0; frame < 2000 && pParty->GetPlayingTime().toDurationSinceSilence() < deadline; ++frame)
        game.tick();
    ASSERT_GE(pParty->GetPlayingTime().toDurationSinceSilence(), deadline);
    auto &hero = pParty->pCharacters[0];
    ASSERT_GT(hero.GetMaxHealth(), 30);
    ASSERT_GT(hero.GetMaxMana(), 3);
    hero.health = 20;
    hero.mana = 1; // Declared depletion fixture, thereafter only the real scheduler changes resources.
}

inline void nextPeriodicTick(EngineController &game) {
    const Time last = pParty->last_regenerated;
    const int health = pParty->pCharacters[0].health;
    const int mana = pParty->pCharacters[0].mana;
    const auto raw = ore_test::ownedItems(*pParty);
    int changes = 0;
    int previous = health;
    for (int frame = 0; frame < 2000 && pParty->last_regenerated == last; ++frame) {
        game.tick();
        if (pParty->pCharacters[0].health != previous) {
            ++changes;
            previous = pParty->pCharacters[0].health;
        }
    }
    ASSERT_GT(pParty->last_regenerated, last);
    EXPECT_EQ(changes, 1);
    EXPECT_EQ(pParty->pCharacters[0].health, health + 2); // Native Novice skill1 + one functional HP artifact1.
    EXPECT_EQ(pParty->pCharacters[0].mana, mana + 1);
    EXPECT_EQ(ore_test::ownedItems(*pParty), raw);
    game.tick(3);
    EXPECT_EQ(pParty->pCharacters[0].health, health + 2); // No replay on the next ordinary frame.
    EXPECT_EQ(pParty->pCharacters[0].mana, mana + 1);
}

inline MonsterId nativeSpecial(MonsterSpecialAttack special) {
    MonsterId result = MONSTER_INVALID;
    int chance = 0;
    for (MonsterId id : pMonsterStats->infos.indices()) {
        const auto &info = pMonsterStats->infos[id];
        const int score = info.level * info.specialAttackLevel;
        // MM8 leaves unnamed rows after its native roster uninitialized. Normal and never-flee AI also attack
        // at full HP. Selecting only the 10%-flee Aggressive policy excludes valid original special-attack owners.
        if (info.id == id && !info.name.empty() && info.specialAttackType == special &&
            info.hostilityType != HOSTILITY_FRIENDLY && info.aiType != MONSTER_AI_WIMP &&
            info.attack1MissileType == MONSTER_PROJECTILE_NONE && score > chance) {
            result = id;
            chance = score;
        }
    }
    if (result == MONSTER_INVALID)
        throw Exception("No original hostile melee monster owns special{}", std::to_underlying(special));
    return result;
}

inline int spawnSpecial(EngineController &game, MonsterSpecialAttack special) {
    engine->config->debug.NoActors.setValue(false);
    engine->config->debug.NoDamage.setValue(false);
    const Vec3f forward(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    const MonsterId id = nativeSpecial(special);
    const auto &original = pMonsterStats->infos[id];
    auto *actor = game.spawnMonster(pParty->pos + forward * 250, id, SPAWN_STATIONARY);
    ASSERT_NE(actor, nullptr);
    ASSERT_EQ(actor->monsterInfo.id, id);
    ASSERT_EQ(actor->monsterInfo.specialAttackType, special); // Original definition, not a substituted attack program.
    ASSERT_EQ(actor->monsterInfo.specialAttackLevel, original.specialAttackLevel);
    ASSERT_EQ(actor->monsterInfo.aiType, original.aiType);
    ASSERT_EQ(actor->monsterInfo.attack1MissileType, MONSTER_PROJECTILE_NONE);
    return actor->id;
}

inline void combatVictim() {
    auto &hero = pParty->pCharacters[0];
    hero.conditions = {};
    hero.health = 1000000; // Explicit survivable incoming-impact fixture, not healed/earned HP.
    for (auto stat : allStatAttributes())
        hero._stats[stat] = 13;
    hero.sResBodyBase = 0;
    hero.sResMindBase = 0;
    hero.sResEarthBase = 0;
}
} // namespace passive_test
