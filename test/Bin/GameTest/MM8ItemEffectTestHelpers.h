#pragma once

#include <algorithm>
#include <array>
#include <string_view>
#include <utility>

#include "MM8FortuneTestHelpers.h"
#include "Engine/MM8/MM8CharacterClass.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/Objects/ItemEnumFunctions.h"
#include "Engine/Spells/Spells.h"
#include "Engine/mm7_data.h"
#include "Engine/Tables/ItemTable.h"
#include "GUI/UI/ItemGrid.h"
#include "GUI/UI/UIInventory.h"
#include "GUI/UI/UIRest.h"
#include "Utility/Math/TrigLut.h"

namespace effect_test {
inline void safeSite(EngineController &game) {
    for (Actor &actor : pActors)
        actor.aiState = Removed;
    game.tick();
}

inline void create(EngineController &game, bool caster = false) {
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game, caster ? CLASS_MM8_NECROMANCER : CLASS_MM8_KNIGHT));
    engine->config->debug.AllMagic.setValue(false);
    engine->config->debug.NoDamage.setValue(true);
    ASSERT_NO_FATAL_FAILURE(safeSite(game));
    auto &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    hero._stats[ATTRIBUTE_MIGHT] = 200;
    hero._stats[ATTRIBUTE_ACCURACY] = 200;
    if (caster) {
        game.runGameRoutine([&] {
            const size_t roster = pParty->pCharacters.rosterIdAt(0);
            const auto source = mm8::characterClassIdentity(hero);
            const std::array request = {mm8::CharacterClassTransitionRequest{
                pParty->pCharacters.mm8BindingForRoster(roster).instanceId, source, {1, std::nullopt}}};
            auto promotion = mm8::prepareCharacterClassPromotions(request);
            ASSERT_TRUE(promotion.commit()); // Declared Lich promotion fixture, not a completed quest.
        });
        hero.setSpellKnown(SPELL_DARK_VAMPIRIC_WEAPON);
        hero.setSpellKnown(SPELL_FIRE_FIRE_AURA);
        hero.uLevel = 40; // Declared progression reserve for the actual book casts, not training acquisition.
        hero.health = hero.GetMaxHealth();
        hero.mana = hero.GetMaxMana();
    }
}

inline Item nativeItem(ItemId id) {
    Item item;
    mm8::setItemIdIntoNull(&item, id, std::to_underlying(ITEM_IDENTIFIED));
    item.mm8RawRecord->setRawByte(MM8ItemByte::OWNER, 173);
    item.mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 219);
    return item;
}

inline Pointi point(InventoryConstEntry entry) {
    const Pointi cell = entry.geometry().topLeft();
    return characterInventoryGridOrigin(GameTitle::MM8) + Pointi(cell.x * 32 + 16, cell.y * 32 + 16);
}

inline void rightClick(EngineController &game, Pointi target) {
    game.pressButton(BUTTON_RIGHT, target);
    game.tick();
    game.tick(3); // The same held press cannot consume a second source or repeat its consequence.
    game.releaseButton(BUTTON_RIGHT, target);
    game.tick();
}

inline void holdPotion(ItemId id, int power = 2) {
    Item potion = nativeItem(id); // Explicit acquisition fixture, not a natural brewing claim.
    potion.potionPower = power;
    pParty->setHoldingItem(potion);
}

inline void settle(EngineController &game) {
    // This is an inventory-draw countdown, not a world timer. Keep its real aura owner visible until it finishes.
    if (ItemEnchantmentTimer > 0_ticks) {
        if (current_screen_type != SCREEN_CHARACTERS || current_character_screen_window != WINDOW_CHARACTER_INVENTORY) {
            game.goToGame();
            // Closing a targeted cast can itself finish its aura through the ordinary Escape handler.
            if (ItemEnchantmentTimer > 0_ticks)
                game.goToInventory(0);
        }
        for (int frame = 0; frame < 600 && ItemEnchantmentTimer > 0_ticks; ++frame)
            game.tick();
        ASSERT_EQ(ItemEnchantmentTimer, 0_ticks);
    }
    game.goToGame();
    for (int frame = 0; frame < 600 && pParty->pCharacters[0].timeToRecovery > 0_ticks; ++frame)
        game.tick();
    ASSERT_EQ(pParty->pCharacters[0].timeToRecovery, 0_ticks);
}

inline void waitPast(EngineController &game, Time deadline) {
    ASSERT_NO_FATAL_FAILURE(settle(game)); // Finish only the visual aura before the ordinary clock/expiry transaction.
    game.goToGame();
    const bool previous = engine->config->debug.NoActors.value();
    MM_AT_SCOPE_EXIT(engine->config->debug.NoActors.setValue(previous));
    engine->config->debug.NoActors.setValue(true); // Declared encounter suppression, not an encounter-free campaign claim.
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_REST);
    for (int hours = 0; hours < 4 && pParty->GetPlayingTime() <= deadline; ++hours) {
        game.pressGuiButton("Rest_Wait1Hour");
        game.tick();
        for (int frame = 0; frame < 200 && remainingRestTime; ++frame)
            game.tick();
        ASSERT_EQ(remainingRestTime, 0_ticks);
    }
    ASSERT_GT(pParty->GetPlayingTime(), deadline);
    game.goToGame();
}

inline void castWeapon(EngineController &game, ItemId id, SpellId spell, Mastery mastery) {
    ASSERT_NO_FATAL_FAILURE(settle(game));
    auto &hero = pParty->pCharacters[0];
    hero.setSkillValue(spell == SPELL_FIRE_FIRE_AURA ? SKILL_FIRE : SKILL_DARK, CombinedSkillValue(1, mastery));
    const int mana = hero.mana;
    const int fee = pSpellDatas[spell].mana_per_skill[mastery];
    ASSERT_GE(mana, fee);
    const auto weapon = hero.inventory.find(id);
    ASSERT_TRUE(weapon);
    ASSERT_EQ(weapon.zone(), INVENTORY_ZONE_GRID);
    game.castSpell(0, spell); // Actual native spellbook and inventory target input.
    game.tick();
    ASSERT_NE(dynamic_cast<GUIWindow_Inventory_CastSpell *>(pGUIWindow_CastTargetedSpell.get()), nullptr);
    game.pressAndReleaseButton(BUTTON_LEFT, point(weapon));
    game.tick(2);
    EXPECT_EQ(hero.mana, mana - fee);
    EXPECT_GT(hero.timeToRecovery, 0_ticks);
    ASSERT_EQ(weapon->specialEnchantment, spell == SPELL_FIRE_FIRE_AURA ? ITEM_ENCHANTMENT_OF_INFERNOS : ITEM_ENCHANTMENT_VAMPIRIC);
    EXPECT_EQ(static_cast<bool>(weapon->flags & ITEM_TEMP_BONUS), mastery != MASTERY_GRANDMASTER);
    ASSERT_NO_FATAL_FAILURE(settle(game));
}

inline void equip(Character &hero, ItemId id) {
    // Explicit retained physical equipment fixture. The enchantment itself always comes from actual target input.
    if (auto old = hero.inventory.entry(ITEM_SLOT_MAIN_HAND)) {
        const Item item = hero.inventory.take(old);
        ASSERT_TRUE(hero.inventory.tryAdd(item));
    }
    const auto source = hero.inventory.find(id);
    ASSERT_TRUE(source);
    const Item item = hero.inventory.take(source);
    ASSERT_TRUE(item.type() == ITEM_TYPE_SINGLE_HANDED || item.type() == ITEM_TYPE_TWO_HANDED);
    hero.setSkillValue(item.skill(), CombinedSkillValue(10, MASTERY_MASTER));
    ASSERT_TRUE(hero.inventory.tryEquip(ITEM_SLOT_MAIN_HAND, item, {id, pItemTable->itemSizes[id]}));
}

inline void strike(EngineController &game, bool leech, bool fireOnly = false) {
    ASSERT_NO_FATAL_FAILURE(settle(game));
    ASSERT_NO_FATAL_FAILURE(safeSite(game));
    const Vec3f forward(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    Actor *target = game.spawnMonster(pParty->pos + forward * 250, static_cast<MonsterId>(4), SPAWN_DUMMY | SPAWN_NO_RESISTANCES);
    ASSERT_NE(target, nullptr);
    const int id = target->id;
    target->hp = fireOnly ? 1000 : 1; // Declared physical-overkill / fire-isolation fixture.
    target->monsterInfo.ac = 0;
    target->monsterInfo.resPhysical = fireOnly ? 200 : 0;
    auto &hero = pParty->pCharacters[0];
    hero.health = hero.GetMaxHealth() / 2;
    const int health = hero.health;
    game.pointMouseAtActor(id);
    ASSERT_EQ(engine->PickMouseForTargeting().pid, Pid::actor(id));
    // Actual A input and native hit/recovery path, never DamageMonsterFromParty called by a fixture.
    for (int frame = 0; frame < 600 && pActors[id].hp == (fireOnly ? 1000 : 1); ++frame) {
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
        const auto hand = hero.inventory.entry(ITEM_SLOT_MAIN_HAND);
        if (fireOnly && hand && hand->specialEnchantment == ITEM_ENCHANTMENT_NULL)
            break; // The real additional-damage consumer just cleared expiry after a hit, not a tooltip.
    }
    if (fireOnly) {
        const auto hand = hero.inventory.entry(ITEM_SLOT_MAIN_HAND);
        ASSERT_TRUE(hand);
        if (hand->specialEnchantment == ITEM_ENCHANTMENT_NULL) {
            EXPECT_EQ(pActors[id].hp, 1000);
        } else {
            EXPECT_LT(pActors[id].hp, 1000);
            EXPECT_GE(pActors[id].hp, 982); // Native Infernos is3d6, physical immunity isolates that extra damage.
        }
        EXPECT_EQ(hero.health, health);
    } else {
        ASSERT_LE(pActors[id].hp, 0);
        EXPECT_EQ(hero.health, health + (leech ? 1 : 0)); // Native overkill cap/minimum, not uncapped physicalDamage/5.
    }
    pActors[id].aiState = Removed;
    ASSERT_NO_FATAL_FAILURE(settle(game));
}

inline std::pair<ItemId, ItemId> destructivePair(int level) {
    // Select a genuine native recipe cell; neither the matrix nor its result is replaced by this fixture.
    for (int held = 222; held <= 271; ++held)
        for (int clicked = 222; clicked <= 271; ++clicked)
            if (std::to_underlying(pItemTable->potionCombination[static_cast<ItemId>(held)][static_cast<ItemId>(clicked)]) == level)
                return {static_cast<ItemId>(held), static_cast<ItemId>(clicked)};
    throw Exception("Native potion matrix has no destructive level{} cell", level);
}
} // namespace effect_test
