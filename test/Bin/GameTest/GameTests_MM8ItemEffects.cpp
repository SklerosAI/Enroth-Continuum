#include <algorithm>
#include <array>
#include <cctype>
#include <sstream>
#include <utility>
#include <vector>
#include <optional>
#include <string>

#include "Testing/Game/GameTest.h"
#include "MM8ItemEffectTestHelpers.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Evt/EvtInterpreter.h"
#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Snapshots/MM8StagedSession.h"
#include "Library/Platform/Application/PlatformApplication.h"
#include "GUI/UI/UIPopup.h"
#include "Io/Mouse.h"

namespace {
void potionAttempt(EngineController &game, ItemId id, bool eligible, bool fixed, int refusal = 0,
                   ItemId potion = ITEM_POTION_FLAMING, ItemEnchantment enchantment = ITEM_ENCHANTMENT_OF_FLAME) {
    auto &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    Item target = effect_test::nativeItem(id);
    if (refusal == 1)
        target.flags |= ITEM_BROKEN;
    if (refusal == 2)
        target.specialEnchantment = ITEM_ENCHANTMENT_OF_FIRE;
    if (refusal == 3) {
        target.standardEnchantment = ATTRIBUTE_MIGHT;
        target.standardEnchantmentStrength = 3;
    }
    const auto entry = hero.inventory.add({0, 0}, target);
    const auto before = ore_test::nativeItem(*entry);
    game.goToInventory(0);
    effect_test::holdPotion(potion);
    const auto source = ore_test::nativeItem(pParty->pPickedItem);
    const Time start = pParty->GetPlayingTime();
    ASSERT_NO_FATAL_FAILURE(effect_test::rightClick(game, effect_test::point(entry)));
    if (eligible) {
        auto expected = before;
        expected.setRawDword(MM8ItemDword::SPECIAL_ENCHANTMENT, std::to_underlying(enchantment));
        expected.setRawDword(MM8ItemDword::FLAGS, expected.rawDword(MM8ItemDword::FLAGS) |
            std::to_underlying(ITEM_TEMP_BONUS) | std::to_underlying(ITEM_AURA_EFFECT_RED));
        expected.setExpirationBits(static_cast<uint64_t>((start + Duration::fromHours(1)).ticks()));
        EXPECT_EQ(ore_test::nativeItem(*entry), expected);
        EXPECT_EQ(entry->specialEnchantment, enchantment);
        EXPECT_TRUE(entry->flags & ITEM_TEMP_BONUS);
        EXPECT_EQ(entry->enchantmentExpirationTime, start + Duration::fromHours(1));
        EXPECT_EQ(entry->mm8RawRecord->rawByte(MM8ItemByte::OWNER), 173);
        EXPECT_EQ(entry->mm8RawRecord->rawByte(MM8ItemByte::PADDING), 219);
        EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    } else {
        EXPECT_EQ(ore_test::nativeItem(*entry), before);
        if (fixed)
            EXPECT_EQ(ore_test::nativeItem(pParty->pPickedItem), source);
        else
            EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    }
    pParty->takeHoldingItem(); // Fixture cleanup only after all conservation assertions.
    ASSERT_NO_FATAL_FAILURE(effect_test::settle(game));
}

void prepareWeapons(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(effect_test::create(game, true));
    auto &hero = pParty->pCharacters[0];
    for (const auto &[id, position] : std::array{std::pair{1, Pointi(0, 0)}, std::pair{2, Pointi(3, 0)}, std::pair{64, Pointi(6, 0)}})
        ASSERT_TRUE(hero.inventory.add(position, effect_test::nativeItem(static_cast<ItemId>(id))));
    ASSERT_NO_FATAL_FAILURE(effect_test::castWeapon(game, static_cast<ItemId>(1), SPELL_DARK_VAMPIRIC_WEAPON, MASTERY_MASTER));
    ASSERT_NO_FATAL_FAILURE(effect_test::castWeapon(game, static_cast<ItemId>(2), SPELL_DARK_VAMPIRIC_WEAPON, MASTERY_GRANDMASTER));
    game.goToInventory(0);
    effect_test::holdPotion(ITEM_POTION_FLAMING);
    ASSERT_NO_FATAL_FAILURE(effect_test::rightClick(game, effect_test::point(hero.inventory.find(static_cast<ItemId>(64)))));
    ASSERT_EQ(hero.inventory.find(static_cast<ItemId>(64))->specialEnchantment, ITEM_ENCHANTMENT_OF_FLAME);
    ASSERT_NO_FATAL_FAILURE(effect_test::settle(game));
}

void expectWeaponState(const Party &party, bool expired) {
    const auto &hero = party.pCharacters[0];
    for (int id : {1, 2, 64}) {
        const auto item = hero.inventory.find(static_cast<ItemId>(id));
        ASSERT_TRUE(item);
        const bool temporary = id != 2;
        EXPECT_EQ(item->specialEnchantment, expired && id == 1 ? ITEM_ENCHANTMENT_NULL :
            id == 64 ? ITEM_ENCHANTMENT_OF_FLAME : ITEM_ENCHANTMENT_VAMPIRIC);
        EXPECT_EQ(static_cast<bool>(item->flags & ITEM_TEMP_BONUS), temporary && !(expired && id == 1));
        EXPECT_EQ(item->mm8RawRecord->rawByte(MM8ItemByte::OWNER), 173);
        EXPECT_EQ(item->mm8RawRecord->rawByte(MM8ItemByte::PADDING), 219);
    }
}

void useAndExpireWeapons(EngineController &game) {
    auto &hero = pParty->pCharacters[0];
    ASSERT_NO_FATAL_FAILURE(effect_test::equip(hero, static_cast<ItemId>(1)));
    ASSERT_NO_FATAL_FAILURE(effect_test::strike(game, true));
    const Time expiry = hero.inventory.find(static_cast<ItemId>(1))->enchantmentExpirationTime;
    ASSERT_NO_FATAL_FAILURE(effect_test::waitPast(game, expiry));
    ASSERT_TRUE(hero.inventory.find(static_cast<ItemId>(1))->flags & ITEM_TEMP_BONUS); // No tooltip or forced expiry call.
    ASSERT_NO_FATAL_FAILURE(effect_test::strike(game, false));
    EXPECT_FALSE(hero.inventory.find(static_cast<ItemId>(1))->flags & ITEM_TEMP_BONUS);
    // The unused crossbow keeps its expired raw payload until an actual consumer examines it.
    ASSERT_NO_FATAL_FAILURE(effect_test::equip(hero, static_cast<ItemId>(2)));
    ASSERT_NO_FATAL_FAILURE(effect_test::strike(game, true)); // GM source is permanent across the same ordinary wait.
    ASSERT_NO_FATAL_FAILURE(expectWeaponState(*pParty, true));
}

using Files = std::array<std::optional<std::string>, 4>;
constexpr std::array<const char *, 4> slots = {"saves/save000.mm8", "saves/save000.mm8.bak", "saves/quicksave0.mm8", "saves/quicksave0.mm8.bak"};
Files files() {
    Files result;
    for (size_t i = 0; i < slots.size(); ++i)
        if (ufs->exists(slots[i]))
            result[i] = ufs->read(slots[i]).str();
    return result;
}
void unchanged(const Files &before, bool primaryOnly = false) {
    for (size_t i = 0; i < (primaryOnly ? 2u : slots.size()); ++i) {
        EXPECT_EQ(ufs->exists(slots[i]), before[i].has_value());
        if (before[i])
            EXPECT_EQ(ufs->read(slots[i]).str(), *before[i]);
    }
}

void prepareAlchemy(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(effect_test::create(game));
    EvtInstruction add(EVENT_Add);
    add.data.variable_descr.type = VAR_MM8_Players;
    add.data.variable_descr.value = 2;
    ASSERT_EQ(EvtInterpreter().executeInstruction(add).type, EVT_FLOW_NEXT); // Healthy witness permits saving after eradication.
    ASSERT_EQ(pParty->pCharacters.size(), 2u);
    engine->config->debug.NoDamage.setValue(false);
    auto &hero = pParty->pCharacters[0];
    hero._stats[ATTRIBUTE_LUCK] = 13;
    hero.sResFireBase = 0;
    hero.health = 1000; // Explicit survivable blast fixture for levels1..3, not a level/healing claim.
    hero.mana = 37;
    hero.setSkillValue(SKILL_ALCHEMY, CombinedSkillValue(10, MASTERY_GRANDMASTER));
    ASSERT_EQ(hero.GetActualResistance(ATTRIBUTE_RESIST_FIRE), 0);
    ASSERT_EQ(hero.GetActualLuck(), 13);
}

void explode(EngineController &game, int level, bool fixed) {
    auto &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    hero.health = 1000;
    hero.mana = 37;
    hero.conditions = {};
    engine->config->gameplay.FixMM8AlchemyHardenedItems.setValue(fixed);
    std::array<int, 6> records;
    for (int i = 0; i < 6; ++i) {
        Item item = effect_test::nativeItem(static_cast<ItemId>(i == 5 ? 151 : i + 1));
        if (i == 1)
            item.flags |= ITEM_HARDENED;
        const auto entry = i == 0 ? hero.inventory.tryEquip(ITEM_SLOT_MAIN_HAND, item,
            {item.itemId, pItemTable->itemSizes[item.itemId]}) : hero.inventory.tryAdd(item);
        ASSERT_TRUE(entry);
        EXPECT_EQ(entry.zone(), i == 0 ? INVENTORY_ZONE_EQUIPMENT : INVENTORY_ZONE_GRID);
        records[i] = entry.index();
    }
    const auto pair = effect_test::destructivePair(level);
    const auto clicked = hero.inventory.tryAdd(effect_test::nativeItem(pair.second));
    ASSERT_TRUE(clicked);
    game.goToInventory(0);
    effect_test::holdPotion(pair.first);
    auto *random = application->component<EngineRandomComponent>();
    const auto previous = random->captureGameplayState();
    MM_AT_SCOPE_EXIT(random->setType(previous.type); random->restoreGameplayState(previous));
    random->setType(RANDOM_ENGINE_SEQUENTIAL);
    random->restoreGameplayState({RANDOM_ENGINE_SEQUENTIAL, {}, 5});
    const auto witnessItems = ore_test::ownedItems(*pParty)[pParty->pCharacters.rosterIdAt(1)];
    const int witnessHealth = pParty->pCharacters[1].health;
    const int witnessMana = pParty->pCharacters[1].mana;
    ASSERT_NO_FATAL_FAILURE(effect_test::rightClick(game, effect_test::point(clicked)));
    EXPECT_EQ(ore_test::ownedItems(*pParty)[pParty->pCharacters.rosterIdAt(1)], witnessItems);
    EXPECT_EQ(pParty->pCharacters[1].health, witnessHealth);
    EXPECT_EQ(pParty->pCharacters[1].mana, witnessMana);
    EXPECT_FALSE(hero.inventory.find(pair.first));
    EXPECT_FALSE(hero.inventory.find(pair.second));
    EXPECT_FALSE(hero.inventory.find(ITEM_POTION_BOTTLE));
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    ASSERT_EQ(hero.inventory.size(), 6);
    if (level < 4) {
        constexpr std::array<int, 3> damage = {16, 36, 56}; // Independent native modulo ranges, first sequential draw6.
        EXPECT_EQ(hero.health, 1000 - damage[level - 1]);
        EXPECT_EQ(hero.mana, 37);
        EXPECT_FALSE(hero.IsEradicated());
        const unsigned draws = level == 1 ? 1 : level == 2 ? 2 : fixed ? 6 : 5;
        EXPECT_EQ(random->captureGameplayState().sequentialState, 5u + draws);
        if (level == 1) {
            for (int index : records)
                EXPECT_FALSE(hero.inventory.entry(index)->IsBroken());
        } else if (level == 2) {
            // Native candidate0 is unhardened; random draw7 selects hardened candidate1. GF skips that target.
            for (int i = 0; i < 6; ++i)
                EXPECT_EQ(hero.inventory.entry(records[i])->IsBroken(), !fixed && i == 1);
        } else {
            constexpr std::array<bool, 6> vanilla = {false, true, true, true, true, false};
            constexpr std::array<bool, 6> patched = {false, false, true, true, true, true};
            for (int i = 0; i < 6; ++i)
                EXPECT_EQ(hero.inventory.entry(records[i])->IsBroken(), fixed ? patched[i] : vanilla[i]);
        }
    } else {
        EXPECT_TRUE(hero.IsEradicated());
        EXPECT_EQ(hero.health, 0); // Native SetCondition(16) clears positive HP/SP; the mix has no additional clear.
        EXPECT_EQ(hero.mana, 0);
        EXPECT_EQ(random->captureGameplayState().sequentialState, 5u); // Break-all does not draw a random target.
        for (int i = 0; i < 6; ++i)
            EXPECT_EQ(hero.inventory.entry(records[i])->IsBroken(), i != 1);
    }
    for (int index : records) {
        const auto item = hero.inventory.entry(index);
        EXPECT_EQ(item->mm8RawRecord->rawByte(MM8ItemByte::OWNER), 173);
        EXPECT_EQ(item->mm8RawRecord->rawByte(MM8ItemByte::PADDING), 219);
    }
}
} // namespace

GAME_TEST(MM8ItemEffects, EnchantingPotionsUseNativeCrossbowsAndExpiryWithDefaultAndVanillaRefusalCosts) {
    ASSERT_NO_FATAL_FAILURE(effect_test::create(game));
    for (bool fixed : {true, false}) {
        engine->config->gameplay.FixMM8WastedItemPotions.setValue(fixed);
        for (int id : {64, 65})
            ASSERT_NO_FATAL_FAILURE(potionAttempt(game, static_cast<ItemId>(id), true, fixed));
        for (int refusal : {1, 2, 3})
            ASSERT_NO_FATAL_FAILURE(potionAttempt(game, static_cast<ItemId>(1), false, fixed, refusal));
        ASSERT_NO_FATAL_FAILURE(potionAttempt(game, static_cast<ItemId>(500), false, fixed));
        ASSERT_NO_FATAL_FAILURE(potionAttempt(game, ITEM_POTION_BOTTLE, false, fixed));
    }
    auto &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    game.goToInventory(0);
    effect_test::holdPotion(ITEM_POTION_FLAMING);
    const auto source = ore_test::nativeItem(pParty->pPickedItem);
    ASSERT_NO_FATAL_FAILURE(effect_test::rightClick(game, {400, 280})); // Empty cell has no actual target.
    EXPECT_EQ(ore_test::nativeItem(pParty->pPickedItem), source);
    const auto weapon = hero.inventory.add({0, 0}, effect_test::nativeItem(static_cast<ItemId>(64)));
    const auto targetBefore = ore_test::nativeItem(*weapon);
    hero.conditions.set(CONDITION_PARALYZED, pParty->GetPlayingTime());
    ASSERT_NO_FATAL_FAILURE(effect_test::rightClick(game, effect_test::point(weapon)));
    EXPECT_EQ(ore_test::nativeItem(pParty->pPickedItem), source);
    EXPECT_EQ(ore_test::nativeItem(*weapon), targetBefore);
    hero.conditions.reset(CONDITION_PARALYZED);
    pParty->takeHoldingItem();
    game.goToGame();
    game.goToInventory(0);
    effect_test::holdPotion(ITEM_POTION_FLAMING, 1);
    ASSERT_NO_FATAL_FAILURE(effect_test::rightClick(game, effect_test::point(weapon)));
    const Time expiry = weapon->enchantmentExpirationTime;
    ASSERT_NO_FATAL_FAILURE(effect_test::waitPast(game, expiry));
    ASSERT_TRUE(weapon->flags & ITEM_TEMP_BONUS);
    game.goToInventory(0);
    effect_test::holdPotion(ITEM_POTION_FREEZING, 1);
    const auto stale = ore_test::nativeItem(*weapon);
    pParty->pPickedItem.maxCharges = 256; // Specific late-field refusal witness, not a supported native item.
    game.runGameRoutine([&] {
        mouse->setPosition(effect_test::point(weapon));
        rightClickItemActionPerformed = false;
        EXPECT_THROW(UI_OnMouseRightClick(effect_test::point(weapon)), Exception);
    });
    EXPECT_EQ(ore_test::nativeItem(*weapon), stale); // Even expiry cleanup waits for valid source preflight.
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_POTION_FREEZING);
    pParty->pPickedItem.maxCharges = 0;
    ASSERT_NO_FATAL_FAILURE(effect_test::rightClick(game, effect_test::point(weapon)));
    EXPECT_EQ(weapon->specialEnchantment, ITEM_ENCHANTMENT_OF_FROST); // Reapplication cleans stale payload first.
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    ASSERT_NO_FATAL_FAILURE(effect_test::settle(game)); // Do not leave this live animation owner behind at the next New Game.
}

GAME_TEST(MM8ItemEffects, TemporaryAndGrandmasterWeaponCastsReachRealDamageLeechAndExpireWithoutTooltips) {
    ASSERT_NO_FATAL_FAILURE(prepareWeapons(game));
    ASSERT_NO_FATAL_FAILURE(useAndExpireWeapons(game));
    auto &hero = pParty->pCharacters[0];
    const auto fire = hero.inventory.tryAdd(effect_test::nativeItem(static_cast<ItemId>(3)));
    ASSERT_TRUE(fire);
    ASSERT_NO_FATAL_FAILURE(effect_test::castWeapon(game, static_cast<ItemId>(3), SPELL_FIRE_FIRE_AURA, MASTERY_MASTER));
    ASSERT_NO_FATAL_FAILURE(effect_test::equip(hero, static_cast<ItemId>(3)));
    ASSERT_NO_FATAL_FAILURE(effect_test::strike(game, false, true));
    const Time expiry = hero.inventory.entry(ITEM_SLOT_MAIN_HAND)->enchantmentExpirationTime;
    ASSERT_NO_FATAL_FAILURE(effect_test::waitPast(game, expiry));
    ASSERT_TRUE(hero.inventory.entry(ITEM_SLOT_MAIN_HAND)->flags & ITEM_TEMP_BONUS);
    ASSERT_NO_FATAL_FAILURE(effect_test::strike(game, false, true));
    EXPECT_EQ(hero.inventory.entry(ITEM_SLOT_MAIN_HAND)->specialEnchantment, ITEM_ENCHANTMENT_NULL);
}

GAME_TEST(MM8ItemEffects, DestructiveAlchemyConsumesInputsOnceAndUsesNativeDamageAndHardenedModes) {
    ASSERT_NO_FATAL_FAILURE(prepareAlchemy(game));
    for (bool fixed : {true, false})
        for (int level : {1, 2, 3, 4}) {
            SCOPED_TRACE(fixed);
            SCOPED_TRACE(level);
            ASSERT_NO_FATAL_FAILURE(explode(game, level, fixed));
        }
}

GAME_TEST(MM8WeaponEffectProfile, DISABLED_WriteProfile) {
    ASSERT_NO_FATAL_FAILURE(prepareWeapons(game));
    ASSERT_NO_FATAL_FAILURE(expectWeaponState(*pParty, false));
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true));
    const auto primary = fortune_test::saved("save000.mm8");
    ASSERT_NO_FATAL_FAILURE(expectWeaponState(primary->party(), false));
}

GAME_TEST(MM8WeaponEffectProfile, DISABLED_ContinueProfile) {
    const auto before = files();
    const auto primary = fortune_test::saved("save000.mm8");
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "save000.mm8", *primary));
    engine->config->debug.NoDamage.setValue(true);
    ASSERT_NO_FATAL_FAILURE(expectWeaponState(*pParty, false));
    ASSERT_NO_FATAL_FAILURE(useAndExpireWeapons(game));
    ASSERT_NO_FATAL_FAILURE(fortune_test::quicksave(game));
    const auto quick = fortune_test::saved("quicksave0.mm8");
    ASSERT_NO_FATAL_FAILURE(expectWeaponState(quick->party(), true));
    ASSERT_NO_FATAL_FAILURE(unchanged(before, true));
}

GAME_TEST(MM8WeaponEffectProfile, DISABLED_VerifyRetainedProfile) {
    const auto before = files();
    const auto primary = fortune_test::saved("save000.mm8");
    const auto quick = fortune_test::saved("quicksave0.mm8");
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "save000.mm8", *primary));
    ASSERT_NO_FATAL_FAILURE(expectWeaponState(*pParty, false));
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "quicksave0.mm8", *quick));
    engine->config->debug.NoDamage.setValue(true);
    ASSERT_NO_FATAL_FAILURE(expectWeaponState(*pParty, true));
    ASSERT_NO_FATAL_FAILURE(effect_test::equip(pParty->pCharacters[0], static_cast<ItemId>(2)));
    ASSERT_NO_FATAL_FAILURE(effect_test::strike(game, true));
    ASSERT_NO_FATAL_FAILURE(unchanged(before));
}

GAME_TEST(MM8AlchemyDamageProfile, DISABLED_WriteProfile) {
    ASSERT_NO_FATAL_FAILURE(prepareAlchemy(game));
    ASSERT_NO_FATAL_FAILURE(explode(game, 2, false));
    ASSERT_NO_FATAL_FAILURE(effect_test::settle(game));
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true));
}

GAME_TEST(MM8AlchemyDamageProfile, DISABLED_ContinueProfile) {
    const auto before = files();
    const auto primary = fortune_test::saved("save000.mm8");
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "save000.mm8", *primary));
    EXPECT_EQ(pParty->pCharacters[0].health, 964);
    EXPECT_TRUE(pParty->pCharacters[0].inventory.find(static_cast<ItemId>(2))->IsBroken());
    engine->config->debug.NoDamage.setValue(false);
    ASSERT_NO_FATAL_FAILURE(explode(game, 4, true));
    game.goToGame();
    if (!pParty->hasActiveCharacter() || pParty->activeCharacterIndex() != 1) {
        game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_2);
        game.tick();
    }
    ASSERT_TRUE(pParty->hasActiveCharacter());
    ASSERT_EQ(pParty->activeCharacterIndex(), 1); // Do not reopen the sheet when native fallback already selected this witness.
    ASSERT_TRUE(pParty->activeCharacter().CanAct());
    ASSERT_NO_FATAL_FAILURE(fortune_test::quicksave(game));
    const auto next = fortune_test::saved("quicksave0.mm8");
    EXPECT_TRUE(next->party().pCharacters[0].IsEradicated());
    EXPECT_EQ(next->party().pCharacters[0].health, 0);
    EXPECT_EQ(next->party().pCharacters[0].mana, 0);
    ASSERT_NO_FATAL_FAILURE(unchanged(before, true));
}

GAME_TEST(MM8AlchemyDamageProfile, DISABLED_VerifyRetainedProfile) {
    const auto before = files();
    const auto primary = fortune_test::saved("save000.mm8");
    const auto continued = fortune_test::saved("quicksave0.mm8");
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "save000.mm8", *primary));
    EXPECT_FALSE(pParty->pCharacters[0].IsEradicated());
    EXPECT_TRUE(pParty->pCharacters[0].inventory.find(static_cast<ItemId>(2))->IsBroken());
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "quicksave0.mm8", *continued));
    const auto &hero = pParty->pCharacters[0];
    EXPECT_TRUE(hero.IsEradicated());
    EXPECT_EQ(hero.health, 0);
    EXPECT_EQ(hero.mana, 0);
    EXPECT_FALSE(hero.inventory.find(static_cast<ItemId>(2))->IsBroken());
    EXPECT_TRUE(hero.inventory.find(static_cast<ItemId>(151))->IsBroken());
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    game.tick(10);
    EXPECT_EQ(ore_test::ownedItems(*pParty), ore_test::ownedItems(continued->party())); // No resumed explosion/input replay.
    ASSERT_NO_FATAL_FAILURE(unchanged(before));
}


namespace potion_catalogue {
using Matrix = std::array<std::array<int, 50>, 50>;
Matrix originalTable(const char *name) {
    Matrix result{};
    std::array<bool, 50> seen{};
    std::istringstream lines(std::string(engine->resources()->eventsData(name).str()));
    for (std::string line; std::getline(lines, line);) {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        std::vector<std::string> fields;
        std::istringstream cells(line);
        for (std::string cell; std::getline(cells, cell, '\t');)
            fields.push_back(cell);
        if (fields.empty() || fields[0].empty() || !std::isdigit(static_cast<unsigned char>(fields[0][0])))
            continue;
        const int id = std::stoi(fields[0]);
        if (id < 222 || id > 271)
            continue;
        if (fields.size() < 57 || seen[id - 222])
            throw Exception("Original potion matrix requires each complete native row once");
        seen[id - 222] = true;
        for (int column = 0; column < 50; ++column) {
            const auto &cell = fields[7 + column];
            result[id - 222][column] = cell == "no" ? 0 : cell.starts_with('E') ? std::stoi(cell.substr(1)) : std::stoi(cell);
        }
    }
    if (std::count(seen.begin(), seen.end(), true) != 50)
        throw Exception("Original potion matrix requires50native rows");
    return result;
}

void prepare(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(prepareAlchemy(game));
    auto &hero = pParty->pCharacters[0];
    bool legal = false;
    for (int native = 0; native < 16; ++native) {
        hero.classType = *mm8::engineClass(native);
        hero.mm8ClassForm.reset();
        if (hero.maxSkillMastery(SKILL_ALCHEMY) == MASTERY_GRANDMASTER) {
            legal = true;
            break;
        }
    }
    ASSERT_TRUE(legal); // Declared legal mastery/class fixture, not promotion or recipe acquisition.
    hero.setSkillValue(SKILL_ITEM_ID, CombinedSkillValue());
    hero.setSkillValue(SKILL_REPAIR, CombinedSkillValue());
}

Item source(int id, int power) {
    Item item = effect_test::nativeItem(static_cast<ItemId>(id));
    item.potionPower = power;
    item.flags = ItemFlags(0x80000001u);
    return item;
}

std::vector<int> noteOwners() {
    std::vector<int> result;
    for (int index : pParty->autonoteIndices())
        if (pParty->hasAutonote(index))
            result.push_back(index);
    return result;
}

void mix(EngineController &game, int clicked, int held, int product, Mastery mastery, int note, bool full) {
    auto &hero = pParty->pCharacters[0];
    hero.conditions.resetAll();
    hero.health = 1000; // Explicit survival prerequisite for nonterminal explosions, not earned HP or healing.
    hero.mana = 37;
    hero.setSkillValue(SKILL_ALCHEMY, mastery == MASTERY_NONE ? CombinedSkillValue() : CombinedSkillValue(10, mastery));
    game.goToInventory(0);
    pParty->takeHoldingItem();
    hero.inventory.clear();
    const auto entry = hero.inventory.tryAdd(Pointi(0, 0), source(clicked, 17));
    ASSERT_TRUE(entry);
    if (full) {
        while (mm8::addItemById(&hero.inventory, ITEM_POTION_BOTTLE, std::to_underlying(ITEM_IDENTIFIED))) {}
        ASSERT_FALSE(hero.inventory.findSpace(source(220, 0)));
    }
    pParty->setHoldingItem(source(held, 31));
    const auto context = mm8::liveInventoryContext();
    const auto before = captureMM8WorldItem(*entry, context);
    const auto heldBefore = captureMM8WorldItem(pParty->pPickedItem, context);
    const int count = hero.inventory.size();
    const auto notes = noteOwners();
    int severity = product > 0 && product < 221 ? product : 0;
    if (product >= 225 && product <= 227 && mastery == MASTERY_NONE)
        severity = 1;
    if (product >= 228 && product <= 239 && mastery <= MASTERY_NOVICE)
        severity = 2;
    if (product >= 240 && product <= 261 && mastery <= MASTERY_EXPERT)
        severity = 3;
    if (product >= 262 && mastery <= MASTERY_MASTER)
        severity = 4;
    ASSERT_NO_FATAL_FAILURE(effect_test::rightClick(game, effect_test::point(entry)));
    if (!product) {
        EXPECT_EQ(captureMM8WorldItem(*hero.inventory.entry(Pointi(0, 0)), context), before);
        EXPECT_EQ(captureMM8WorldItem(pParty->pPickedItem, context), heldBefore);
        EXPECT_EQ(hero.inventory.size(), count);
        EXPECT_EQ(noteOwners(), notes);
        EXPECT_EQ(hero.health, 1000);
    } else if (severity) {
        EXPECT_EQ(hero.inventory.size(), count - 1);
        EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        EXPECT_EQ(noteOwners(), notes);
        if (severity >= 4)
            EXPECT_TRUE(hero.conditions.has(CONDITION_ERADICATED));
        else
            EXPECT_LT(hero.health, 1000);
    } else {
        const int output = clicked == 221 ? held : held == 221 ? clicked : product;
        auto expected = before;
        expected.setRawDword(MM8ItemDword::NUMBER, output);
        expected.setRawDword(MM8ItemDword::ENCHANTMENT, clicked == 221 && held == 221 ? 31 : clicked == 221 ? 17 : held == 221 ? 31 : 24);
        EXPECT_EQ(captureMM8WorldItem(*hero.inventory.entry(Pointi(0, 0)), context), expected);
        EXPECT_EQ(hero.inventory.size(), count + (full ? 0 : 1));
        EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        EXPECT_EQ(hero.health, 1000);
        EXPECT_EQ(hero.mana, 37);
        auto expectedNotes = notes;
        if (note && clicked != 221 && held != 221) {
            expectedNotes.push_back(note);
            std::ranges::sort(expectedNotes);
            expectedNotes.erase(std::unique(expectedNotes.begin(), expectedNotes.end()), expectedNotes.end());
        }
        EXPECT_EQ(noteOwners(), expectedNotes);
    }
}
} // namespace potion_catalogue

GAME_TEST(MM8PotionCatalogue, EveryOriginalOrderedRecipeAndMasteryUsesActualMixingWithNativeConsumptionAndNotes) {
    ASSERT_NO_FATAL_FAILURE(potion_catalogue::prepare(game));
    const auto recipes = potion_catalogue::originalTable("potion.txt");
    const auto notes = potion_catalogue::originalTable("potnotes.txt");
    int rows = 0;
    for (int clicked = 222; clicked <= 271; ++clicked) {
        for (int held = 222; held <= 271; ++held) {
            const auto product = static_cast<ItemId>(recipes[held - 222][clicked - 222]);
            EXPECT_EQ(pItemTable->potionCombination[static_cast<ItemId>(held)][static_cast<ItemId>(clicked)], product);
            EXPECT_EQ(pItemTable->potionNotes[static_cast<ItemId>(clicked)][static_cast<ItemId>(held)], notes[clicked - 222][held - 222]);
            for (Mastery mastery : {MASTERY_NONE, MASTERY_NOVICE, MASTERY_EXPERT, MASTERY_MASTER, MASTERY_GRANDMASTER}) {
                SCOPED_TRACE(fmt::format("clicked{} held{} mastery{}", clicked, held, std::to_underlying(mastery)));
                ASSERT_NO_FATAL_FAILURE(potion_catalogue::mix(game, clicked, held, std::to_underlying(product), mastery,
                    notes[clicked - 222][held - 222], false));
                ++rows;
            }
        }
    }
    EXPECT_EQ(rows, 12500);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("original_ordered_recipe_mastery_inputs", rows);
}

GAME_TEST(MM8PotionCatalogue, EveryCatalystOrientationUsesActualPowerSelectionWithFreeAndFullBagBottleDisposition) {
    ASSERT_NO_FATAL_FAILURE(potion_catalogue::prepare(game));
    int rows = 0;
    for (int other = 221; other <= 271; ++other) {
        for (bool reverse : {false, true}) {
            if (other == 221 && reverse)
                continue;
            for (bool full : {false, true}) {
                SCOPED_TRACE(fmt::format("other{} reverse{} full{}", other, reverse, full));
                ASSERT_NO_FATAL_FAILURE(potion_catalogue::mix(game, reverse ? other : 221, reverse ? 221 : other,
                    221, MASTERY_GRANDMASTER, 0, full));
                ++rows;
            }
        }
    }
    EXPECT_EQ(rows, 202);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("catalyst_orientation_space_inputs", rows);
}


GAME_TEST(MM8PotionCatalogue, AllSixWeaponPotionsPublishExactEffectsAndPreserveEveryRefusalInBothConsumptionPolicies) {
    ASSERT_NO_FATAL_FAILURE(effect_test::create(game));
    const std::array effects = {
        std::pair{ITEM_POTION_FLAMING, ITEM_ENCHANTMENT_OF_FLAME},
        std::pair{ITEM_POTION_FREEZING, ITEM_ENCHANTMENT_OF_FROST},
        std::pair{ITEM_POTION_NOXIOUS, ITEM_ENCHANTMENT_OF_POISON},
        std::pair{ITEM_POTION_SHOCKING, ITEM_ENCHANTMENT_OF_SPARKS},
        std::pair{ITEM_POTION_SWIFT, ITEM_ENCHANTMENT_SWIFT},
        std::pair{ITEM_POTION_SLAYING, ITEM_ENCHANTMENT_DRAGON_SLAYING}
    };
    int rows = 0;
    int contacts = 0;
    for (bool fixed : {false, true}) {
        engine->config->gameplay.FixMM8WastedItemPotions.setValue(fixed);
        for (const auto &[potion, enchantment] : effects) {
            SCOPED_TRACE(fmt::format("potion{} fixed{}", std::to_underlying(potion), fixed));
            for (int native : {1, 64, 65}) {
                ASSERT_NO_FATAL_FAILURE(potionAttempt(game, static_cast<ItemId>(native), true, fixed, 0, potion, enchantment));
                ++rows;
                if (fixed && native == 1 && potion >= ITEM_POTION_FLAMING && potion <= ITEM_POTION_SHOCKING) {
                    ASSERT_NO_FATAL_FAILURE(effect_test::equip(pParty->pCharacters[0], static_cast<ItemId>(1)));
                    ASSERT_NO_FATAL_FAILURE(effect_test::strike(game, false, true)); // Physical immunity isolates the four applied elemental effects.
                    ++contacts;
                }
            }
            for (int refusal : {1, 2, 3}) {
                ASSERT_NO_FATAL_FAILURE(potionAttempt(game, static_cast<ItemId>(1), false, fixed, refusal, potion, enchantment));
                ++rows;
            }
            for (int native : {500, 84, 152, 220}) {
                ASSERT_NO_FATAL_FAILURE(potionAttempt(game, static_cast<ItemId>(native), false, fixed, 0, potion, enchantment));
                ++rows;
            }
        }
    }
    EXPECT_EQ(rows, 120);
    EXPECT_EQ(contacts, 4);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("weapon_potion_apply_refusal_rows", rows);
    testing::Test::RecordProperty("actual_elemental_potion_contacts", contacts);
}
