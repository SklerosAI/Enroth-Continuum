#pragma once

#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "MM8ClassPackTestHelpers.h"
#include "MM8ItemEffectTestHelpers.h"
#include "Engine/Objects/Actor.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/MM8/MM8Spells.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/UICharacter.h"

namespace mm8_systems_equipment {
inline constexpr std::array<size_t, 5> order = {0, 7, 11, 28, 49};
inline constexpr size_t targetSlot = 4;
inline constexpr size_t targetRoster = 49;

inline void initialize(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game)); // One initialization for the whole matrix.
    pack_test::setOrder(order, 0); // Declared retained occupancy, not recruitment.
    engine->config->debug.NoDamage.setValue(true);
    engine->config->debug.AllMagic.setValue(false); // Real learned skill, mastery and mana consumers.
    game.teleportTo(pMapTable->GetMapInfo("pbp.odm"), {13858, -19595, 1}, 90);
    for (auto &actor : pActors)
        actor.aiState = Removed;
    for (auto &body : pParty->pCharacters) {
        body.conditions.resetAll();
        body.inventory.clear();
        body.classType = CLASS_MM8_PRIEST_OF_LIGHT;
        body.mm8ClassForm.reset();
        body.uLevel = 50;
        body.uBirthYear += body.GetBaseAge() - 25;
        body.sAgeModifier = 0;
        body._statBonuses.fill(0);
        for (Attribute stat : allStatAttributes())
            body._stats[stat] = 50;
        body.pCharacterBuffs.fill(SpellBuff{});
        body.mm8CharacterBuffs.fill(SpellBuff{});
        body.health = body.GetMaxHealth();
        body.mana = body.GetMaxMana();
    }
}

using BodyState = std::tuple<int, int, int, std::vector<int64_t>, Class, uint64_t, int, int,
std::array<CombinedSkillValue, 39>, std::vector<bool>, std::vector<std::pair<int, MM8ItemRecord>>>;
inline std::vector<BodyState> bodies() {
    std::vector<BodyState> result;
    for (size_t roster = 0; roster < pParty->pCharacters.rosterSize(); ++roster) {
        const auto &body = pParty->pCharacters.rosterAt(roster);
        std::vector<int64_t> conditions;
        for (Condition condition : allConditions())
            conditions.push_back(body.conditions.get(condition).ticks());
        std::array<CombinedSkillValue, 39> skills;
        for (int native = 0; native < 39; ++native)
            skills[native] = body.getSkillValue(*mm8::engineSkill(native));
        std::vector<bool> spells;
        for (int native = 1; native <= 132; ++native)
            if (const auto spell = mm8::engineSpell(native))
                spells.push_back(body.knowsSpell(*spell));
        std::vector<std::pair<int, MM8ItemRecord>> inventory;
        for (auto entry : body.inventory.entries())
            inventory.emplace_back(entry.index(), captureMM8WorldItem(*entry, mm8::liveInventoryContext()));
        result.emplace_back(body.health, body.mana, body.sAgeModifier, std::move(conditions), body.classType,
            body.experience, body.uLevel, body.uSkillPoints, skills, std::move(spells), std::move(inventory));
    }
    return result;
}

inline void otherOwners(const std::vector<BodyState> &before) {
    const auto after = bodies();
    ASSERT_EQ(after.size(), before.size());
    for (size_t roster = 0; roster < before.size(); ++roster)
        if (roster != targetRoster)
            EXPECT_EQ(after[roster], before[roster]) << roster;
}

inline void equip(EngineController &game, ItemId id) {
    auto &hero = pParty->pCharacters[targetSlot];
    auto entry = hero.inventory.find(id);
    ASSERT_TRUE(entry);
    ASSERT_EQ(entry.zone(), INVENTORY_ZONE_GRID);
    game.goToInventory(targetSlot);
    game.pressAndReleaseButton(BUTTON_LEFT, effect_test::point(entry));
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, id);
    game.pressAndReleaseButton(BUTTON_LEFT, {540, 180});
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    ASSERT_EQ(hero.inventory.find(id).zone(), INVENTORY_ZONE_EQUIPMENT);
}

inline std::optional<Pointi> equipmentPixel(int index) {
    for (int y = 24; y < 345; ++y)
        for (int x = 476; x < 640; ++x)
            if (equipmentHitMap.query({x, y}, -1) == index)
                return Pointi(x, y);
    return std::nullopt;
}

inline void removeToBag(EngineController &game, ItemId id) {
    auto &hero = pParty->pCharacters[targetSlot];
    game.goToInventory(targetSlot);
    game.tick();
    const auto entry = hero.inventory.find(id);
    ASSERT_TRUE(entry);
    ASSERT_EQ(entry.zone(), INVENTORY_ZONE_EQUIPMENT);
    auto hit = equipmentPixel(entry.index());
    if (!hit && pCharacterScreen_DetalizBtn && pCharacterScreen_DetalizBtn->rect.w > 0) {
        game.pressAndReleaseButton(BUTTON_LEFT, pCharacterScreen_DetalizBtn->rect.center());
        game.tick();
        hit = equipmentPixel(entry.index());
    }
    ASSERT_TRUE(hit) << "No physical pixel exposes equipped native owner " << entry.index();
    game.pressAndReleaseButton(BUTTON_LEFT, *hit);
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, id);
    game.pressAndReleaseButton(BUTTON_LEFT, characterInventoryGridOrigin(GameTitle::MM8) + Pointi(16, 16));
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    ASSERT_EQ(hero.inventory.find(id).zone(), INVENTORY_ZONE_GRID);
}
} // namespace mm8_systems_equipment
