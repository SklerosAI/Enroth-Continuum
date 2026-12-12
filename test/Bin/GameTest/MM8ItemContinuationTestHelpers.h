#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "MM8ClassPackTestHelpers.h"
#include "MM8FortuneTestHelpers.h"
#include "Engine/Graphics/LocationFunctions.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Snapshots/MM8CharacterUsage.h"
#include "Engine/MM8/MM8ItemRecord.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/ItemGrid.h"
#include "GUI/UI/UIInventory.h"
#include "Utility/Math/TrigLut.h"
#include "Utility/ScopeGuard.h"

namespace item_continuation_test {
inline constexpr std::array<std::pair<ItemId, Attribute>, 7> permanentPotions = {
    std::pair{ITEM_POTION_PURE_LUCK, ATTRIBUTE_LUCK}, std::pair{ITEM_POTION_PURE_SPEED, ATTRIBUTE_SPEED},
    std::pair{ITEM_POTION_PURE_INTELLECT, ATTRIBUTE_INTELLIGENCE}, std::pair{ITEM_POTION_PURE_ENDURANCE, ATTRIBUTE_ENDURANCE},
    std::pair{ITEM_POTION_PURE_PERSONALITY, ATTRIBUTE_PERSONALITY}, std::pair{ITEM_POTION_PURE_ACCURACY, ATTRIBUTE_ACCURACY},
    std::pair{ITEM_POTION_PURE_MIGHT, ATTRIBUTE_MIGHT}
};
inline constexpr uint8_t hardenedTag = 0x91, potionWandTag = 0x92, spellWandTag = 0x93, brokenWandTag = 0x94;
inline constexpr uint32_t sourceFlags = 0x80000001; // Unknown high flag is a raw canary, never a mod capability.

inline void create(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game, CLASS_MM8_NECROMANCER));
    engine->config->gameplay.MM8MonsterLootRerollInGame.setValue(false);
    engine->config->gameplay.MM8OtherLootRerollInGame.setValue(false);
    // Explicit retained occupancy/conditions, not recruitment or cure acquisition.
    pack_test::setOrder(std::array<size_t, 5>{0, 7, 11, 28, 49}, 0);
    for (auto &body : pParty->pCharacters)
        body.conditions.resetAll();
    for (Actor &actor : pActors)
        actor.aiState = Removed; // Isolate later actual wand input from the starting combat scene.
    auto &hero = pParty->pCharacters.rosterAt(0);
    hero.setSkillValue(SKILL_WATER, CombinedSkillValue(1, MASTERY_EXPERT));
    hero.setSpellKnown(SPELL_WATER_RECHARGE_ITEM);
    hero.uLevel = 20; // Declared caster-level reserve, not progression or training acquisition.
    hero.mana = hero.GetMaxMana();
    ASSERT_GE(hero.mana, 32); // Learned skill/spell/mana prerequisites, never an over-maximum reserve or rest claim.
}
inline MM8ItemRecord raw(const Item &item) { return ore_test::nativeItem(item); }
inline InventoryEntry tagged(size_t roster, uint8_t tag) {
    for (auto entry : pParty->pCharacters.rosterAt(roster).inventory.entries())
        if (entry->mm8RawRecord && entry->mm8RawRecord->rawByte(MM8ItemByte::PADDING) == tag)
            return entry;
    throw Exception("Missing declared native item continuation canary");
}
inline InventoryEntry give(ItemId id, uint8_t tag, int power = 0, int maximum = 17, int charges = 0, uint32_t flags = sourceFlags) {
    MM8ItemRecord record;
    record.setRawDword(MM8ItemDword::NUMBER, std::to_underlying(id));
    record.setRawDword(MM8ItemDword::FLAGS, flags);
    record.setRawDword(MM8ItemDword::ENCHANTMENT, power);
    record.setRawDword(MM8ItemDword::ENCHANTMENT_STRENGTH, 19); // Dormant native word is preserved through unrelated use.
    record.setRawDword(MM8ItemDword::CHARGES, charges);
    record.setRawByte(MM8ItemByte::MAX_CHARGES, maximum);
    record.setRawByte(MM8ItemByte::OWNER, 13);
    record.setRawByte(MM8ItemByte::PADDING, tag);
    Item item;
    applyMM8WorldItem(record, mm8::liveInventoryContext(), &item);
    auto entry = pParty->pCharacters.rosterAt(0).inventory.tryAdd(item);
    if (!entry)
        throw Exception("Native item continuation source fixture has no room");
    return entry;
}
inline Pointi cell(InventoryConstEntry entry) {
    if (entry.zone() != INVENTORY_ZONE_GRID)
        throw Exception("Native item continuation expects its declared pack source");
    return characterInventoryGridOrigin(GameTitle::MM8) + entry.geometry().topLeft() * 32 + Pointi(16, 16);
}
inline void waitRecovery(EngineController &game) {
    // Potion and spell auras finish in the inventory draw loop before another ordinary action can open.
    if (ItemEnchantmentTimer > 0_ticks) {
        if (current_screen_type != SCREEN_CHARACTERS || current_character_screen_window != WINDOW_CHARACTER_INVENTORY) {
            game.goToGame();
            if (ItemEnchantmentTimer > 0_ticks)
                game.goToInventory(*pParty->pCharacters.activeIndexForRoster(0));
        }
        for (int frame = 0; frame < 600 && ItemEnchantmentTimer > 0_ticks; ++frame)
            game.tick();
        ASSERT_EQ(ItemEnchantmentTimer, 0_ticks);
    }
    game.goToGame();
    auto &hero = pParty->pCharacters.rosterAt(0);
    for (int frame = 0; frame < 1600 && hero.timeToRecovery > 0_ticks; ++frame)
        game.tick();
    ASSERT_EQ(hero.timeToRecovery, 0_ticks);
}
inline void lift(EngineController &game, int index) {
    ASSERT_NO_FATAL_FAILURE(waitRecovery(game));
    const auto owner = pParty->pCharacters.activeIndexForRoster(0);
    ASSERT_TRUE(owner);
    game.goToInventory(*owner);
    const auto entry = pParty->pCharacters.rosterAt(0).inventory.entry(index);
    ASSERT_TRUE(entry);
    const auto expected = raw(*entry);
    game.pressAndReleaseButton(BUTTON_LEFT, cell(entry));
    game.tick();
    ASSERT_EQ(raw(pParty->pPickedItem), expected);
}
inline void expectConsumed(const MM8ItemRecord &source) {
    auto reset = source;
    reset.reset();
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_EQ(raw(pParty->pPickedItem), reset);
}
inline void applyPotion(EngineController &game, int sourceIndex, int targetIndex) {
    ASSERT_NO_FATAL_FAILURE(lift(game, sourceIndex));
    const auto target = pParty->pCharacters.rosterAt(0).inventory.entry(targetIndex);
    ASSERT_TRUE(target);
    game.pressButton(BUTTON_RIGHT, cell(target));
    game.tick(3); // Inventory actions dispatch while held; extra held frames must not replay the source.
    game.releaseButton(BUTTON_RIGHT, cell(target));
    game.tick();
}
inline void harden(EngineController &game) {
    const auto armor = give(static_cast<ItemId>(84), hardenedTag);
    const auto plain = give(static_cast<ItemId>(1), 0x96);
    const auto before = raw(*armor);
    const auto control = raw(*plain);
    const auto potion = give(ITEM_POTION_HARDEN_ITEM, 0xA0, 7);
    const auto source = raw(*potion);
    const auto count = pParty->pCharacters.rosterAt(0).inventory.size();
    ASSERT_NO_FATAL_FAILURE(applyPotion(game, potion.index(), armor.index()));
    ASSERT_NO_FATAL_FAILURE(expectConsumed(source));
    auto expected = before;
    expected.setRawDword(MM8ItemDword::FLAGS, sourceFlags | (std::to_underlying(ITEM_HARDENED) | std::to_underlying(ITEM_AURA_EFFECT_RED)));
    EXPECT_EQ(raw(*tagged(0, hardenedTag)), expected);
    EXPECT_EQ(raw(*tagged(0, 0x96)), control);
    EXPECT_EQ(pParty->pCharacters.rosterAt(0).inventory.size(), count - 1);
    const auto repeated = give(ITEM_POTION_HARDEN_ITEM, 0xA5, 7);
    const auto repeatedSource = raw(*repeated);
    ASSERT_NO_FATAL_FAILURE(applyPotion(game, repeated.index(), tagged(0, hardenedTag).index()));
    ASSERT_NO_FATAL_FAILURE(expectConsumed(repeatedSource)); // Already-hardened eligible gear is still a proper native target.
    EXPECT_EQ(raw(*tagged(0, hardenedTag)), expected);
    game.goToGame();
    game.runGameRoutine([&] {
        // Direct real break-all consumer trigger, not a natural alchemy explosion or positive-count immunity claim.
        pParty->pCharacters.rosterAt(0).ItemsPotionDmgBreak(0);
    });
    EXPECT_FALSE(tagged(0, hardenedTag)->IsBroken());
    EXPECT_TRUE(tagged(0, 0x96)->IsBroken());
    const auto after = raw(*tagged(0, hardenedTag));
    EXPECT_EQ(after.rawByte(MM8ItemByte::OWNER), 13);
    EXPECT_EQ(after.rawByte(MM8ItemByte::MAX_CHARGES), 17);
    EXPECT_EQ(after.rawByte(MM8ItemByte::PADDING), hardenedTag);
    EXPECT_TRUE(tagged(0, hardenedTag)->flags & ITEM_HARDENED);
}
inline void hardeningRefusal(EngineController &game, bool fixed) {
    const bool old = engine->config->gameplay.FixMM8WastedItemPotions.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8WastedItemPotions.setValue(old));
    engine->config->gameplay.FixMM8WastedItemPotions.setValue(fixed);
    const auto broken = give(static_cast<ItemId>(84), 0x97, 0, 17, 0, sourceFlags | std::to_underlying(ITEM_BROKEN));
    const auto target = raw(*broken);
    const auto potion = give(ITEM_POTION_HARDEN_ITEM, 0xA1, 9);
    const auto source = raw(*potion);
    const Pointi sourceCell = cell(potion);
    ASSERT_NO_FATAL_FAILURE(applyPotion(game, potion.index(), broken.index()));
    EXPECT_EQ(raw(*tagged(0, 0x97)), target);
    if (fixed) {
        EXPECT_EQ(raw(pParty->pPickedItem), source);
        game.pressAndReleaseButton(BUTTON_LEFT, sourceCell);
        game.tick();
        ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    } else {
        ASSERT_NO_FATAL_FAILURE(expectConsumed(source));
    }
    game.goToGame();
}
inline void hardenArtifact(EngineController &game, bool artifacts) {
    const bool old = engine->config->gameplay.FixMM8HardenArtifacts.value();
    const bool oldWaste = engine->config->gameplay.FixMM8WastedItemPotions.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8HardenArtifacts.setValue(old);
                     engine->config->gameplay.FixMM8WastedItemPotions.setValue(oldWaste));
    engine->config->gameplay.FixMM8WastedItemPotions.setValue(true);
    engine->config->gameplay.FixMM8HardenArtifacts.setValue(artifacts);
    const auto target = give(static_cast<ItemId>(500), artifacts ? 0x98 : 0x99); // Declared artifact, not natural generation/acquisition.
    ASSERT_TRUE(target->isWeapon() || target->isPassiveEquipment() || target->isWand());
    const auto before = raw(*target);
    const auto potion = give(ITEM_POTION_HARDEN_ITEM, 0xAA, 9);
    const auto source = raw(*potion);
    const Pointi from = cell(potion);
    ASSERT_NO_FATAL_FAILURE(applyPotion(game, potion.index(), target.index()));
    if (artifacts) {
        auto expected = before;
        expected.setRawDword(MM8ItemDword::FLAGS, sourceFlags | std::to_underlying(ITEM_HARDENED) | std::to_underlying(ITEM_AURA_EFFECT_RED));
        EXPECT_EQ(raw(*tagged(0, 0x98)), expected);
        ASSERT_NO_FATAL_FAILURE(expectConsumed(source));
    } else {
        EXPECT_EQ(raw(*tagged(0, 0x99)), before);
        EXPECT_EQ(raw(pParty->pPickedItem), source); // P7's default prevention is independent of P8's cutoff.
        game.pressAndReleaseButton(BUTTON_LEFT, from);
        game.tick();
        ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    }
    game.goToGame();
}
inline void castRecharge(EngineController &game, uint8_t tag, bool success) {
    ASSERT_NO_FATAL_FAILURE(waitRecovery(game));
    auto &hero = pParty->pCharacters.rosterAt(0);
    const auto target = tagged(0, tag);
    const auto before = raw(*target);
    const int mana = hero.mana;
    const int gold = pParty->GetGold();
    game.castSpell(*pParty->pCharacters.activeIndexForRoster(0), SPELL_WATER_RECHARGE_ITEM); // Actual book/tab/select/confirm.
    game.tick(); // Confirmation queues the inventory targeting window for the next frame.
    ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
    EXPECT_EQ(hero.mana, mana); // Selecting an inventory target, not opening the book, pays for the cast.
    game.pressAndReleaseButton(BUTTON_LEFT, cell(tagged(0, tag)));
    game.tick(2);
    EXPECT_EQ(hero.mana, mana - pSpellDatas[SPELL_WATER_RECHARGE_ITEM].mana_per_skill[MASTERY_EXPERT]);
    EXPECT_EQ(pParty->GetGold(), gold);
    if (success) {
        EXPECT_EQ(tagged(0, tag)->maxCharges, 9);
        EXPECT_EQ(tagged(0, tag)->numCharges, 9);
        auto expected = before;
        expected.setRawDword(MM8ItemDword::CHARGES, 9);
        expected.setRawByte(MM8ItemByte::MAX_CHARGES, 9);
        expected.setRawDword(MM8ItemDword::FLAGS, before.rawDword(MM8ItemDword::FLAGS) | std::to_underlying(ITEM_AURA_EFFECT_GREEN));
        EXPECT_EQ(raw(*tagged(0, tag)), expected);
        EXPECT_GT(hero.timeToRecovery, 0_ticks);
    } else {
        EXPECT_EQ(raw(*tagged(0, tag)), before);
        EXPECT_EQ(hero.timeToRecovery, 0_ticks); // Native MM8 refusal pays mana, without successful-cast recovery.
    }
    game.goToGame();
}
inline void equipWand(EngineController &game, uint8_t tag) {
    ASSERT_NO_FATAL_FAILURE(waitRecovery(game));
    const auto wanted = tagged(0, tag);
    if (wanted.slot() == ITEM_SLOT_MAIN_HAND)
        return;
    const Pointi from = cell(wanted);
    ASSERT_NO_FATAL_FAILURE(lift(game, wanted.index()));
    game.pressAndReleaseButton(BUTTON_LEFT, {540, 180});
    game.tick();
    ASSERT_EQ(tagged(0, tag).slot(), ITEM_SLOT_MAIN_HAND);
    if (pParty->pPickedItem.itemId != ITEM_NULL) {
        const auto displaced = raw(pParty->pPickedItem);
        const auto displacedTag = displaced.rawByte(MM8ItemByte::PADDING);
        // Paperdoll swaps reset the cursor grab offset. Place at the freed cell's top-left+1, not its pickup center.
        game.pressAndReleaseButton(BUTTON_LEFT, from - Pointi(15, 15));
        game.tick();
        ASSERT_EQ(raw(*tagged(0, displacedTag)), displaced);
    }
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    ASSERT_EQ(tagged(0, tag).slot(), ITEM_SLOT_MAIN_HAND);
    game.goToGame();
}
inline void fireWand(EngineController &game, uint8_t tag) {
    ASSERT_NO_FATAL_FAILURE(equipWand(game, tag));
    ASSERT_NO_FATAL_FAILURE(waitRecovery(game));
    auto &hero = pParty->pCharacters.rosterAt(0);
    const auto before = raw(*tagged(0, tag));
    const int mana = hero.mana;
    const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    const int actor = game.spawnMonster(pParty->pos + ahead * 300, static_cast<MonsterId>(4), SPAWN_DUMMY)->id;
    pActors[actor].hp = 1000; // Declared isolated target, not natural combat progression.
    game.tick();
    game.pointMouseAtActor(actor);
    game.pressAndReleaseKey(PlatformKey::KEY_A);
    game.tick(5);
    auto expected = before;
    expected.setRawDword(MM8ItemDword::CHARGES, before.rawDword(MM8ItemDword::CHARGES) - 1);
    EXPECT_EQ(raw(*tagged(0, tag)), expected);
    EXPECT_EQ(hero.mana, mana);
    EXPECT_GT(hero.timeToRecovery, 0_ticks);
    EXPECT_TRUE(std::ranges::any_of(pSpriteObjects, [](const SpriteObject &sprite) { return sprite.uSpellID == SPELL_FIRE_FIRE_BOLT; }));
    game.tick(60); // Let the real projectile resolve before any ordinary-file boundary.
    EXPECT_LT(pActors[actor].hp, 1000);
    pActors[actor].aiState = Removed;
}
inline void recharge(EngineController &game) {
    const auto potionWand = give(static_cast<ItemId>(152), potionWandTag, 0, 19, 19);
    const auto spellWand = give(static_cast<ItemId>(152), spellWandTag, 0, 19, 19);
    (void) give(static_cast<ItemId>(152), brokenWandTag, 0, 19, 1, sourceFlags | std::to_underlying(ITEM_BROKEN));
    const auto original = raw(*potionWand);
    const auto other = raw(*spellWand);
    const auto brokenBefore = raw(*tagged(0, brokenWandTag));
    const auto potion = give(ITEM_POTION_RECHARGE_ITEM, 0xA2, 10);
    const auto source = raw(*potion);
    const int mana = pParty->pCharacters.rosterAt(0).mana;
    ASSERT_NO_FATAL_FAILURE(applyPotion(game, potion.index(), potionWand.index()));
    ASSERT_NO_FATAL_FAILURE(expectConsumed(source));
    auto expected = original;
    expected.setRawDword(MM8ItemDword::CHARGES, 7);
    expected.setRawByte(MM8ItemByte::MAX_CHARGES, 7);
    EXPECT_EQ(raw(*tagged(0, potionWandTag)), expected); // Stable native arithmetic witness, even though current was full19.
    EXPECT_EQ(raw(*tagged(0, spellWandTag)), other);
    EXPECT_EQ(pParty->pCharacters.rosterAt(0).mana, mana);
    game.goToGame();
    const auto powerful = give(ITEM_POTION_RECHARGE_ITEM, 0xA3, 70);
    const auto powerfulSource = raw(*powerful);
    ASSERT_NO_FATAL_FAILURE(applyPotion(game, powerful.index(), tagged(0, brokenWandTag).index()));
    ASSERT_NO_FATAL_FAILURE(expectConsumed(powerfulSource));
    auto brokenExpected = brokenBefore;
    brokenExpected.setRawDword(MM8ItemDword::CHARGES, 19);
    EXPECT_EQ(raw(*tagged(0, brokenWandTag)), brokenExpected); // Broken wands are proper potion targets; breaking remains intact.
    game.goToGame();
    ASSERT_NO_FATAL_FAILURE(castRecharge(game, spellWandTag, true));
    ASSERT_NO_FATAL_FAILURE(castRecharge(game, brokenWandTag, false));
    if (std::ranges::none_of(pParty->pCharacters.rosterAt(0).inventory.entries(), [](auto entry) {
        return entry->mm8RawRecord && entry->mm8RawRecord->rawByte(MM8ItemByte::PADDING) == hardenedTag;
    }))
        (void) give(static_cast<ItemId>(84), hardenedTag);
    ASSERT_NO_FATAL_FAILURE(castRecharge(game, hardenedTag, false));
    const auto improper = give(ITEM_POTION_RECHARGE_ITEM, 0xA4, 10);
    const auto improperSource = raw(*improper);
    const auto armorBefore = raw(*tagged(0, hardenedTag));
    const Pointi from = cell(improper);
    ASSERT_NO_FATAL_FAILURE(applyPotion(game, improper.index(), tagged(0, hardenedTag).index()));
    EXPECT_EQ(raw(*tagged(0, hardenedTag)), armorBefore);
    EXPECT_EQ(raw(pParty->pPickedItem), improperSource); // Native non-wand refusal already retains the potion.
    game.pressAndReleaseButton(BUTTON_LEFT, from);
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    game.goToGame();
    ASSERT_NO_FATAL_FAILURE(fireWand(game, potionWandTag));
    ASSERT_NO_FATAL_FAILURE(fireWand(game, spellWandTag));
}
inline size_t count(ItemId id) {
    size_t result = pParty->pPickedItem.itemId == id;
    for (const auto &body : pParty->pCharacters.roster())
        result += std::ranges::distance(body.inventory.entries(id));
    return result;
}
inline void drink(EngineController &game, size_t recipient, ItemId id, Attribute stat, bool repeated, bool fixed) {
    auto &body = pParty->pCharacters.rosterAt(recipient);
    const auto stats = body._stats;
    const auto flags = body._pureStatPotionUsed;
    std::vector<decltype(body._stats)> otherStats;
    std::vector<decltype(body._pureStatPotionUsed)> otherFlags;
    for (const auto &other : pParty->pCharacters.roster()) {
        otherStats.push_back(other._stats);
        otherFlags.push_back(other._pureStatPotionUsed);
    }
    ASSERT_EQ(flags[stat], repeated);
    const bool old = engine->config->gameplay.FixWastedBlackPotion.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixWastedBlackPotion.setValue(old));
    engine->config->gameplay.FixWastedBlackPotion.setValue(fixed);
    const size_t oldCount = count(id);
    const auto potion = give(id, 0xB0 + std::to_underlying(stat), 17);
    const auto source = raw(*potion);
    const Pointi from = cell(potion);
    ASSERT_NO_FATAL_FAILURE(lift(game, potion.index()));
    const auto recovery = pParty->pCharacters.rosterAt(0).timeToRecovery;
    const int mana = pParty->pCharacters.rosterAt(0).mana;
    const int gold = pParty->GetGold();
    const auto position = pParty->pCharacters.activeIndexForRoster(recipient);
    ASSERT_TRUE(position);
    game.pressAndReleaseButton(BUTTON_RIGHT, mm8HudPortraitPosition(*position) + Pointi(31, 40));
    game.tick();
    for (Attribute checked : allStatAttributes()) {
        EXPECT_EQ(body._stats[checked], stats[checked] + (checked == stat && !repeated ? 50 : 0));
        EXPECT_EQ(body._pureStatPotionUsed[checked], flags[checked] || checked == stat);
    }
    for (size_t roster = 0; roster < pParty->pCharacters.rosterSize(); ++roster) {
        if (roster == recipient)
            continue;
        for (Attribute checked : allStatAttributes()) {
            EXPECT_EQ(pParty->pCharacters.rosterAt(roster)._stats[checked], otherStats[roster][checked]);
            EXPECT_EQ(pParty->pCharacters.rosterAt(roster)._pureStatPotionUsed[checked], otherFlags[roster][checked]);
        }
    }
    EXPECT_EQ(pParty->GetGold(), gold);
    EXPECT_EQ(pParty->pCharacters.rosterAt(0).mana, mana);
    if (repeated && fixed) {
        EXPECT_EQ(pParty->pCharacters.rosterAt(0).timeToRecovery, recovery);
        EXPECT_EQ(raw(pParty->pPickedItem), source);
        EXPECT_EQ(count(id), oldCount + 1);
        game.pressAndReleaseButton(BUTTON_LEFT, from);
        game.tick();
        ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    } else {
        ASSERT_NO_FATAL_FAILURE(expectConsumed(source));
        EXPECT_EQ(count(id), oldCount);
    }
    game.goToGame();
}
inline void permanent(EngineController &game, bool fixed) {
    for (const auto &[id, stat] : permanentPotions) {
        ASSERT_NO_FATAL_FAILURE(drink(game, 0, id, stat, false, fixed));
        ASSERT_NO_FATAL_FAILURE(drink(game, 0, id, stat, true, fixed));
    }
    pack_test::setOrder(std::array<size_t, 5>{7, 11, 28, 49, 0}, 4); // Same retained hero now occupies the fifth position.
    for (const auto &[id, stat] : permanentPotions) {
        EXPECT_FALSE(pParty->pCharacters.rosterAt(7)._pureStatPotionUsed[stat]);
        ASSERT_NO_FATAL_FAILURE(drink(game, 7, id, stat, false, fixed));
        ASSERT_NO_FATAL_FAILURE(drink(game, 0, id, stat, true, fixed));
    }
    pack_test::setOrder(std::array<size_t, 4>{11, 28, 49, 0}, 3);
    for (const auto &[id, stat] : permanentPotions)
        EXPECT_TRUE(pParty->pCharacters.rosterAt(7)._pureStatPotionUsed[stat]); // Receipt survives inactivity.
    pack_test::setOrder(std::array<size_t, 5>{7, 11, 28, 49, 0}, 4);
}
inline void expectSavedBodies(const MM8StagedSession &saved) {
    for (size_t roster : {size_t(0), size_t(7), size_t(11)}) {
        const auto &body = pParty->pCharacters.rosterAt(roster);
        const auto &frozen = saved.party().pCharacters.rosterAt(roster);
        for (Attribute stat : allStatAttributes()) {
            EXPECT_EQ(body._stats[stat], frozen._stats[stat]);
            EXPECT_EQ(body._pureStatPotionUsed[stat], frozen._pureStatPotionUsed[stat]);
        }
    }
    EXPECT_TRUE(tagged(0, hardenedTag)->flags & ITEM_HARDENED);
    EXPECT_FALSE(tagged(0, hardenedTag)->IsBroken());
    for (const auto tag : {potionWandTag, spellWandTag}) {
        const auto item = tagged(0, tag);
        EXPECT_EQ(raw(*item).rawByte(MM8ItemByte::OWNER), 13);
        EXPECT_EQ(raw(*item).rawByte(MM8ItemByte::PADDING), tag);
    }
}
} // namespace item_continuation_test
