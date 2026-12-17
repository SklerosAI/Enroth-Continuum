#include <array>
#include <span>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8SystemsActionLedger.h"
#include "MM8SystemsEquipmentHelpers.h"
#include "Utility/ScopeGuard.h"

namespace {
namespace se = mm8_systems_equipment;
struct CureRow {
    int id;
    ItemId potion;
    std::vector<Condition> before;
    std::vector<Condition> after;
};
const std::array cures = {
    CureRow{171, ITEM_POTION_CURE_WEAKNESS, {CONDITION_WEAK}, {}},
    CureRow{172, ITEM_POTION_CURE_DISEASE, {CONDITION_DISEASE_WEAK}, {}},
    CureRow{173, ITEM_POTION_CURE_DISEASE, {CONDITION_DISEASE_MEDIUM}, {}},
    CureRow{174, ITEM_POTION_CURE_DISEASE, {CONDITION_DISEASE_SEVERE}, {}},
    CureRow{175, ITEM_POTION_CURE_POISON, {CONDITION_POISON_WEAK}, {}},
    CureRow{176, ITEM_POTION_CURE_POISON, {CONDITION_POISON_MEDIUM}, {}},
    CureRow{177, ITEM_POTION_CURE_POISON, {CONDITION_POISON_SEVERE}, {}},
    CureRow{178, ITEM_POTION_AWAKEN, {CONDITION_SLEEP}, {}},
    CureRow{179, ITEM_POTION_REMOVE_FEAR, {CONDITION_FEAR}, {}},
    CureRow{180, ITEM_POTION_REMOVE_CURSE, {CONDITION_CURSED}, {}},
    CureRow{181, ITEM_POTION_CURE_INSANITY, {CONDITION_INSANE}, {}},
    CureRow{182, ITEM_POTION_CURE_PARALYSIS, {CONDITION_PARALYZED}, {}},
    CureRow{184, ITEM_POTION_DIVINE_RESTORATION,
        {CONDITION_WEAK, CONDITION_CURSED, CONDITION_FEAR, CONDITION_POISON_SEVERE, CONDITION_DISEASE_SEVERE}, {}},
    CureRow{185, ITEM_POTION_DIVINE_RESTORATION, {CONDITION_DEAD, CONDITION_FEAR}, {CONDITION_DEAD}},
    CureRow{186, ITEM_POTION_DIVINE_RESTORATION, {CONDITION_PETRIFIED, CONDITION_FEAR}, {CONDITION_PETRIFIED}},
    CureRow{187, ITEM_POTION_DIVINE_RESTORATION, {CONDITION_ERADICATED, CONDITION_FEAR}, {CONDITION_ERADICATED}},
    CureRow{196, ITEM_POTION_CURE_DISEASE, {CONDITION_DISEASE_SEVERE, CONDITION_POISON_SEVERE}, {CONDITION_POISON_SEVERE}},
    CureRow{197, ITEM_POTION_DIVINE_RESTORATION, {CONDITION_ZOMBIE, CONDITION_INSANE}, {}},
    CureRow{199, ITEM_POTION_CURE_POISON, {CONDITION_POISON_WEAK, CONDITION_POISON_MEDIUM, CONDITION_POISON_SEVERE, CONDITION_FEAR}, {CONDITION_FEAR}},
    CureRow{200, ITEM_POTION_CURE_DISEASE, {CONDITION_DISEASE_WEAK, CONDITION_DISEASE_MEDIUM, CONDITION_DISEASE_SEVERE, CONDITION_FEAR}, {CONDITION_FEAR}}
};

void prepare(EngineController &game, std::span<const Condition> conditions) {
    game.goToInventory(0); // Pause native world updates; witnesses remain healthy for terminal target fixtures.
    auto &body = pParty->pCharacters[se::targetSlot];
    body.conditions.resetAll();
    body.health = 10;
    body.mana = 1;
    body.sAgeModifier = 0;
    if (std::ranges::find(conditions, CONDITION_DEAD) != conditions.end() ||
        std::ranges::find(conditions, CONDITION_ERADICATED) != conditions.end())
        body.health = 0;
    body.pCharacterBuffs.fill(SpellBuff{});
    for (Condition condition : conditions)
        body.conditions.set(condition, pParty->GetPlayingTime()); // Declared affliction, not enemy-acquisition credit.
}

void drink(EngineController &game, ItemId potion, int power = 2) {
    effect_test::holdPotion(potion, power); // Explicit physical consumable prerequisite.
    ASSERT_NO_FATAL_FAILURE(effect_test::rightClick(game, mm8HudPortraitPosition(se::targetSlot) + Pointi(31, 40)));
}

void expectConditions(std::span<const Condition> wanted) {
    const auto &body = pParty->pCharacters[se::targetSlot];
    for (Condition condition : allConditions())
        EXPECT_EQ(body.conditions.has(condition), std::ranges::find(wanted, condition) != wanted.end() ||
            (condition == CONDITION_UNCONSCIOUS && body.health < 1 && body.GetBaseEndurance() + body.health >= 1)) << std::to_underlying(condition);
}
} // namespace

GAME_TEST(MM8SystemsConditions, CurePotionsConsumeOnceAndRespectEveryNativeConditionBankFromOneGame) {
    ASSERT_NO_FATAL_FAILURE(se::initialize(game));
    const bool oldPolicy = engine->config->gameplay.NoPotionsForEradicated.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.NoPotionsForEradicated.setValue(oldPolicy));
    engine->config->gameplay.NoPotionsForEradicated.setValue(false); // Native policy for the explicit terminal-preservation row.
    for (const auto &row : cures) {
        SCOPED_TRACE(row.id);
        ASSERT_NO_FATAL_FAILURE(prepare(game, row.before));
        const auto before = se::bodies();
        auto &body = pParty->pCharacters[se::targetSlot];
        std::vector<Time> preserved;
        for (Condition condition : row.after)
            preserved.push_back(body.conditions.get(condition));
        const Time earliest = pParty->GetPlayingTime();
        ASSERT_NO_FATAL_FAILURE(drink(game, row.potion));
        EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        if (body.health < 1 && body.GetBaseEndurance() + body.health >= 1) {
            EXPECT_GE(body.conditions.get(CONDITION_UNCONSCIOUS), earliest);
            EXPECT_LE(body.conditions.get(CONDITION_UNCONSCIOUS), pParty->GetPlayingTime());
        }
        ASSERT_NO_FATAL_FAILURE(expectConditions(row.after));
        size_t index = 0;
        for (Condition condition : row.after)
            EXPECT_EQ(body.conditions.get(condition), preserved[index++]);
        ASSERT_NO_FATAL_FAILURE(se::otherOwners(before));
        systemsAction(row.id, "Actual portrait potion consumes once and transforms the declared condition bank");
    }
    systemsActionsComplete({171, 172, 173, 174, 175, 176, 177, 178, 179, 180, 181, 182, 184, 185, 186, 187, 196, 197, 199, 200});
}

GAME_TEST(MM8SystemsConditions, ResourceThresholdsAgingAndEradicatedPolicyUseActualConsumablesFromOneGame) {
    ASSERT_NO_FATAL_FAILURE(se::initialize(game));
    const bool oldPolicy = engine->config->gameplay.NoPotionsForEradicated.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.NoPotionsForEradicated.setValue(oldPolicy));
    engine->config->gameplay.NoPotionsForEradicated.setValue(false);
    auto &body = pParty->pCharacters[se::targetSlot];
    struct Row { int id; ItemId potion; int kind; };
    constexpr std::array rows = {
        Row{183, ITEM_POTION_REJUVENATION, 0}, Row{188, ITEM_POTION_CURE_WOUNDS, 1},
        Row{189, ITEM_POTION_CURE_WOUNDS, 2}, Row{190, ITEM_POTION_CURE_WOUNDS, 3},
        Row{191, ITEM_POTION_CURE_WOUNDS, 4}, Row{192, ITEM_POTION_DIVINE_CURE, 5},
        Row{193, ITEM_POTION_DIVINE_POWER, 6}, Row{194, ITEM_POTION_MAGIC, 7},
        Row{195, ITEM_POTION_CURE_WOUNDS, 8}, Row{198, ITEM_POTION_HASTE, 9}
    };
    for (const auto &row : rows) {
        SCOPED_TRACE(row.id);
        ASSERT_NO_FATAL_FAILURE(prepare(game, {}));
        if (row.kind == 0) body.sAgeModifier = 75;
        if (row.kind == 1 || row.kind == 2) {
            body.health = row.kind == 1 ? -5 : -12;
            body.conditions.set(CONDITION_UNCONSCIOUS, pParty->GetPlayingTime());
        }
        if (row.kind == 3) {
            body.health = 0;
            body.conditions.set(CONDITION_DEAD, pParty->GetPlayingTime());
        }
        if (row.kind == 4) {
            body.conditions.set(CONDITION_ZOMBIE, pParty->GetPlayingTime());
            body.health = body.GetMaxHealth() / 2 - 1;
        }
        if (row.kind == 7) body.mana = body.GetMaxMana() - 1;
        if (row.kind == 8) {
            body.health = 0;
            body.conditions.set(CONDITION_ERADICATED, pParty->GetPlayingTime());
            engine->config->gameplay.NoPotionsForEradicated.setValue(true);
        }
        if (row.kind == 9) body.conditions.set(CONDITION_WEAK, pParty->GetPlayingTime());
        const auto before = se::bodies();
        ASSERT_NO_FATAL_FAILURE(drink(game, row.potion));
        if (row.kind == 8) {
            EXPECT_EQ(pParty->pPickedItem.itemId, row.potion);
            EXPECT_EQ(se::bodies(), before);
            pParty->takeHoldingItem(); // Explicit post-refusal cleanup, never counted as consumption.
            engine->config->gameplay.NoPotionsForEradicated.setValue(false);
        } else {
            EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        }
        if (row.kind == 0) EXPECT_EQ(body.sAgeModifier, 0);
        if (row.kind == 1) {
            EXPECT_EQ(body.health, 7);
            EXPECT_FALSE(body.conditions.has(CONDITION_UNCONSCIOUS));
        }
        if (row.kind == 2) {
            EXPECT_EQ(body.health, 0);
            EXPECT_TRUE(body.conditions.has(CONDITION_UNCONSCIOUS));
        }
        if (row.kind == 3) {
            EXPECT_EQ(body.health, 0);
            EXPECT_TRUE(body.conditions.has(CONDITION_DEAD));
        }
        if (row.kind == 4) EXPECT_EQ(body.health, body.GetMaxHealth() / 2);
        if (row.kind == 5) EXPECT_EQ(body.health, 20); // Native5*power2, on declared10 HP.
        if (row.kind == 6) EXPECT_EQ(body.mana, 11); // Native5*power2, on declared1 SP.
        if (row.kind == 7) EXPECT_EQ(body.mana, body.GetMaxMana());
        if (row.kind == 9) {
            EXPECT_TRUE(body.conditions.has(CONDITION_WEAK));
            EXPECT_FALSE(body.pCharacterBuffs[CHARACTER_BUFF_HASTE].Active());
        }
        ASSERT_NO_FATAL_FAILURE(se::otherOwners(before));
        systemsAction(row.id, "Actual consumable reaches a distinct resource, aging or eligibility boundary");
    }
    systemsActionsComplete({183, 188, 189, 190, 191, 192, 193, 194, 195, 198});
}
