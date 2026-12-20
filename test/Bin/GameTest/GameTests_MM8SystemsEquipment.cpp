#include <array>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8SystemsActionLedger.h"
#include "MM8SystemsEquipmentHelpers.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8MasteryTraining.h"
#include "Engine/MM8/MM8Spells.h"
#include "GUI/UI/UISpell.h"
#include "Io/Mouse.h"

namespace {
namespace se = mm8_systems_equipment;
using Bonuses = std::array<int, 16>;
Bonuses bonuses(const Character &body) {
    Bonuses result;
    for (int index = 0; index < 16; ++index)
        result[index] = body.GetItemsBonus(static_cast<Attribute>(index));
    return result;
}

ItemId carrier(std::optional<Attribute> standard, ItemEnchantment special) {
    // Honor original generation-type eligibility instead of inventing e.g. a weapon-only enchantment on jewelry.
    constexpr std::array types = {ITEM_TYPE_RING, ITEM_TYPE_AMULET, ITEM_TYPE_CLOAK, ITEM_TYPE_BELT,
        ITEM_TYPE_GAUNTLETS, ITEM_TYPE_BOOTS, ITEM_TYPE_HELMET};
    for (ItemType type : types) {
        const int chance = standard ? pItemTable->standardEnchantments[*standard].chanceByItemType[type] :
            pItemTable->specialEnchantments[special].chanceByItemType[type];
        if (!chance)
            continue;
        for (int native = 1; native < 200; ++native) {
            const ItemId id = static_cast<ItemId>(native);
            if (pItemTable->items[id].type == type)
                return id;
        }
    }
    throw Exception("No original wearable carrier for this proposed enchantment row");
}

void activation(EngineController &game, std::optional<Attribute> standard, ItemEnchantment special, const Bonuses &expected) {
    game.goToInventory(se::targetSlot);
    auto &body = pParty->pCharacters[se::targetSlot];
    body.inventory.clear(); // Declared per-row item prerequisite, never acquisition credit.
    const ItemId id = carrier(standard, special);
    ASSERT_TRUE(body.inventory.tryAdd(effect_test::nativeItem(id)));
    ASSERT_NO_FATAL_FAILURE(se::equip(game, id));
    const auto plain = bonuses(body); // Intrinsic armor from a legal carrier has an independent plain-item baseline.
    ASSERT_NO_FATAL_FAILURE(se::removeToBag(game, id));
    auto entry = body.inventory.find(id);
    ASSERT_TRUE(entry);
    if (standard) {
        entry->standardEnchantment = standard;
        entry->standardEnchantmentStrength = 7;
    } else {
        entry->specialEnchantment = special; // Explicit enchanted physical item, not a native-generation claim.
    }
    const auto otherOwners = se::bodies();
    EXPECT_EQ(bonuses(body), Bonuses{}); // In a bag, neither intrinsic armor nor enchantment is active.
    ASSERT_NO_FATAL_FAILURE(se::equip(game, id));
    Bonuses wanted = plain;
    for (int index = 0; index < 16; ++index)
        wanted[index] += expected[index];
    EXPECT_EQ(bonuses(body), wanted);
    // Actual stats-tab input exercises the current character-record consumer after equipment publication.
    game.pressGuiButton("CharacterWindow_Stats");
    game.tick();
    for (Attribute stat : allStatAttributes())
        EXPECT_EQ(body.GetActualStat(stat), 50 + expected[std::to_underlying(stat)]);
    ASSERT_NO_FATAL_FAILURE(se::removeToBag(game, id));
    EXPECT_EQ(bonuses(body), Bonuses{}); // Removing the physical owner deactivates the entire native vector.
    EXPECT_EQ(body.inventory.find(id)->mm8RawRecord->rawByte(MM8ItemByte::OWNER), 173);
    EXPECT_EQ(body.inventory.find(id)->mm8RawRecord->rawByte(MM8ItemByte::PADDING), 219);
    ASSERT_NO_FATAL_FAILURE(se::otherOwners(otherOwners));
}

struct SpecialRow {
    int id;
    ItemEnchantment enchantment;
    Bonuses bonus;
};
constexpr std::array specials = {
    SpecialRow{152, ITEM_ENCHANTMENT_OF_PROTECTION, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 10, 10, 10, 10, 10, 10}},
    SpecialRow{153, ITEM_ENCHANTMENT_OF_GODS, {10, 10, 10, 10, 10, 10, 10}},
    SpecialRow{154, ITEM_ENCHANTMENT_OF_DOOM, {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1}},
    SpecialRow{155, ITEM_ENCHANTMENT_OF_EARTH, {0, 0, 0, 10, 0, 0, 0, 10, 0, 10}},
    SpecialRow{156, ITEM_ENCHANTMENT_OF_LIFE, {0, 0, 0, 0, 0, 0, 0, 10}},
    SpecialRow{157, ITEM_ENCHANTMENT_ROGUES, {0, 0, 0, 0, 5, 5}},
    SpecialRow{158, ITEM_ENCHANTMENT_OF_MOON, {0, 10, 0, 0, 0, 0, 10}},
    SpecialRow{159, ITEM_ENCHANTMENT_OF_SKY, {0, 10, 0, 0, 0, 10, 0, 0, 10}},
    SpecialRow{160, ITEM_ENCHANTMENT_OF_STARS, {0, 0, 0, 10, 10}},
    SpecialRow{161, ITEM_ENCHANTMENT_OF_SUN, {10, 0, 10}}
};

struct MagicRow {
    int id;
    ItemEnchantment enchantment;
    Skill skill;
    SpellId spell;
    PartyBuff partyBuff;
    CharacterBuff personalBuff;
    int expectedPower;
};
constexpr std::array magic = {
    MagicRow{162, ITEM_ENCHANTMENT_OF_FIRE_MAGIC, SKILL_FIRE, SPELL_FIRE_PROTECTION_FROM_FIRE, PARTY_BUFF_RESIST_FIRE, CHARACTER_BUFF_BLESS, 15},
    MagicRow{163, ITEM_ENCHANTMENT_OF_AIR_MAGIC, SKILL_AIR, SPELL_AIR_PROTECTION_FROM_AIR, PARTY_BUFF_RESIST_AIR, CHARACTER_BUFF_BLESS, 15},
    MagicRow{164, ITEM_ENCHANTMENT_OF_WATER_MAGIC, SKILL_WATER, SPELL_WATER_PROTECTION_FROM_WATER, PARTY_BUFF_RESIST_WATER, CHARACTER_BUFF_BLESS, 15},
    MagicRow{165, ITEM_ENCHANTMENT_OF_EARTH_MAGIC, SKILL_EARTH, SPELL_EARTH_PROTECTION_FROM_EARTH, PARTY_BUFF_RESIST_EARTH, CHARACTER_BUFF_BLESS, 15},
    MagicRow{166, ITEM_ENCHANTMENT_OF_SPIRIT_MAGIC, SKILL_SPIRIT, SPELL_SPIRIT_BLESS, PARTY_BUFF_HEROISM, CHARACTER_BUFF_BLESS, 20},
    MagicRow{167, ITEM_ENCHANTMENT_OF_MIND_MAGIC, SKILL_MIND, SPELL_MIND_PROTECTION_FROM_MIND, PARTY_BUFF_RESIST_MIND, CHARACTER_BUFF_BLESS, 15},
    MagicRow{168, ITEM_ENCHANTMENT_OF_BODY_MAGIC, SKILL_BODY, SPELL_BODY_PROTECTION_FROM_BODY, PARTY_BUFF_RESIST_BODY, CHARACTER_BUFF_BLESS, 15},
    MagicRow{169, ITEM_ENCHANTMENT_OF_LIGHT_MAGIC, SKILL_LIGHT, SPELL_LIGHT_DAY_OF_THE_GODS, PARTY_BUFF_DAY_OF_GODS, CHARACTER_BUFF_BLESS, 55},
    MagicRow{170, ITEM_ENCHANTMENT_OF_DARK_MAGIC, SKILL_DARK, SPELL_DARK_PAIN_REFLECTION, PARTY_BUFF_HEROISM, CHARACTER_BUFF_PAIN_REFLECTION, 20}
};

void amplifiedCast(EngineController &game, const MagicRow &row) {
    game.goToInventory(se::targetSlot);
    auto &body = pParty->pCharacters[se::targetSlot];
    body.inventory.clear();
    for (auto &buff : pParty->pPartyBuffs)
        buff.Reset();
    for (auto &member : pParty->pCharacters)
        member.pCharacterBuffs.fill(SpellBuff{});
    const int nativeSkill = *mm8::nativeSkill(row.skill);
    int legalClass = -1;
    for (int native = 0; native < mm8::kClassCount; ++native)
        if (mm8::masteryTrainingRules().caps[native][nativeSkill] >= 1) {
            legalClass = native;
            break;
        }
    ASSERT_GE(legalClass, 0);
    body.classType = *mm8::engineClass(legalClass); // Explicit legal caster, not a promotion transaction.
    body.mm8ClassForm.reset();
    body.setSkillValue(row.skill, CombinedSkillValue::novice(10));
    body.setSpellKnown(row.spell);
    body.timeToRecovery = 0_ticks;
    body.mana = body.GetMaxMana();
    const ItemId id = carrier(std::nullopt, row.enchantment);
    auto item = effect_test::nativeItem(id);
    item.specialEnchantment = row.enchantment;
    ASSERT_TRUE(body.inventory.tryAdd(item));
    ASSERT_EQ(body.getActualSkillValue(row.skill), CombinedSkillValue::novice(10));
    ASSERT_NO_FATAL_FAILURE(se::equip(game, id));
    ASSERT_EQ(body.getActualSkillValue(row.skill), CombinedSkillValue::novice(15)); // Half the stored rank10 adds5.
    game.goToGame();
    const int mana = body.mana;
    game.castSpell(se::targetSlot, row.spell);
    game.tick();
    const bool personal = row.skill == SKILL_SPIRIT || row.skill == SKILL_DARK;
    if (personal) {
        ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
        game.pressGuiButton("CastSpell_Character5");
        game.tick(2);
    }
    const auto &buff = personal ? body.pCharacterBuffs[row.personalBuff] : pParty->pPartyBuffs[row.partyBuff];
    ASSERT_TRUE(buff.Active());
    EXPECT_EQ(buff.power, row.expectedPower);
    EXPECT_EQ(body.mana, mana - pSpellDatas[row.spell].mana_per_skill[MASTERY_NOVICE]);
    EXPECT_EQ(body.getSkillValue(row.skill), CombinedSkillValue::novice(10)); // Equipment never grants stored training.
    ASSERT_NO_FATAL_FAILURE(se::removeToBag(game, id));
    EXPECT_EQ(body.getActualSkillValue(row.skill), CombinedSkillValue::novice(10));
}
} // namespace

GAME_TEST(MM8SystemsEquipment, StandardAndCompoundEnchantsActivateOnlyWhilePhysicallyEquippedFromOneGame) {
    ASSERT_NO_FATAL_FAILURE(se::initialize(game));
    for (int attribute = 0; attribute < 16; ++attribute) {
        SCOPED_TRACE(attribute);
        Bonuses expected{};
        expected[attribute] = 7;
        ASSERT_NO_FATAL_FAILURE(activation(game, static_cast<Attribute>(attribute), ITEM_ENCHANTMENT_NULL, expected));
        systemsAction(136 + attribute, "Native standard enchantment is dormant in bag and consumed by equipped stats");
    }
    for (const auto &row : specials) {
        SCOPED_TRACE(row.id);
        ASSERT_NO_FATAL_FAILURE(activation(game, std::nullopt, row.enchantment, row.bonus));
        systemsAction(row.id, "Distinct compound equipment vector activates and deactivates as one physical owner");
    }
    systemsActionsComplete({136, 137, 138, 139, 140, 141, 142, 143, 144, 145, 146, 147, 148, 149, 150, 151, 152, 153, 154, 155,
        156, 157, 158, 159, 160, 161});
}

GAME_TEST(MM8SystemsEquipment, NineMagicSchoolEnchantsReachPaidNativeCastsWithoutGrantingStoredRanksFromOneGame) {
    ASSERT_NO_FATAL_FAILURE(se::initialize(game));
    for (const auto &row : magic) {
        SCOPED_TRACE(row.id);
        ASSERT_NO_FATAL_FAILURE(amplifiedCast(game, row));
        systemsAction(row.id, "Physical magic-school enchantment contributes effective ranks to an actual paid spell effect");
    }
    systemsActionsComplete({162, 163, 164, 165, 166, 167, 168, 169, 170});
}


GAME_TEST(MM8SpecialItemStates, AllFiveInitializedNativeSpecialWeaponsKeepTheirFunctionalAndOpaqueOwnersAcrossStates) {
    ASSERT_NO_FATAL_FAILURE(se::initialize(game));
    auto &hero = pParty->pCharacters[se::targetSlot];
    hero.classType = CLASS_MM8_KNIGHT;
    hero.mm8ClassForm.reset();
    hero.mm8Appearance.reset();
    hero.uCurrentFace = 0;
    GameUI_ReloadPlayerPortraits(se::targetSlot, 0);
    const auto context = mm8::liveInventoryContext();
    int rows = 0;
    for (const auto [number, enchantment] : std::array{std::pair{538, 63}, std::pair{539, 40},
        std::pair{540, 40}, std::pair{541, 6}, std::pair{542, 3}}) {
        const auto id = static_cast<ItemId>(number);
        const auto &definition = pItemTable->items[id];
        ASSERT_EQ(definition.rarity, RARITY_SPECIAL);
        ASSERT_GE(hero.maxSkillMastery(definition.skill), MASTERY_NOVICE);
        hero.setSkillValue(definition.skill, CombinedSkillValue::novice());
        for (bool identified : {false, true}) {
            for (bool broken : {false, true}) {
                SCOPED_TRACE(fmt::format("native{} identified{} broken{}", number, identified, broken));
                game.goToInventory(se::targetSlot);
                pParty->takeHoldingItem();
                hero.inventory.clear();
                hero.health = hero.GetMaxHealth();
                hero.mana = hero.GetMaxMana();
                Item item = effect_test::nativeItem(id);
                mm8::initializeSpecialItem(&item);
                EXPECT_FALSE(item.standardEnchantment);
                EXPECT_EQ(std::to_underlying(item.specialEnchantment), enchantment);
                item.flags = ItemFlags(0x80000004u | (identified ? 1 : 0) | (broken ? 2 : 0));
                ASSERT_TRUE(hero.inventory.tryAdd(item));
                auto expected = captureMM8WorldItem(item, context);
                const auto otherOwners = se::bodies();
                ASSERT_NO_FATAL_FAILURE(se::equip(game, id));
                const ItemSlot slot = number == 542 ? ITEM_SLOT_BOW : ITEM_SLOT_MAIN_HAND;
                const auto equipped = hero.inventory.entry(slot);
                ASSERT_TRUE(equipped);
                expected.setRawByte(MM8ItemByte::BODY_SLOT, std::to_underlying(slot));
                EXPECT_EQ(captureMM8WorldItem(*equipped, context), expected);
                EXPECT_EQ(static_cast<bool>(hero.inventory.functionalEntry(slot)), !broken);
                const bool spear = definition.skill == SKILL_SPEAR;
                const int dice = item.GetDamageDice() + (spear ? 1 : 0);
                const Attribute low = number == 542 ? ATTRIBUTE_RANGED_DMG_MIN : ATTRIBUTE_MELEE_DMG_MIN;
                const Attribute high = number == 542 ? ATTRIBUTE_RANGED_DMG_MAX : ATTRIBUTE_MELEE_DMG_MAX;
                EXPECT_EQ(hero.GetItemsBonus(low), broken ? (number == 542 ? 0 : 1) : dice + item.GetDamageMod());
                EXPECT_EQ(hero.GetItemsBonus(high), broken ? (number == 542 ? 0 : 3) : dice * item.GetDamageRoll() + item.GetDamageMod());
                game.tick();
                auto hit = se::equipmentPixel(equipped.index());
                if (!hit && pCharacterScreen_DetalizBtn && pCharacterScreen_DetalizBtn->rect.w > 0) {
                    game.pressAndReleaseButton(BUTTON_LEFT, pCharacterScreen_DetalizBtn->rect.center());
                    game.tick();
                    hit = se::equipmentPixel(equipped.index());
                }
                ASSERT_TRUE(hit);
                game.pressAndReleaseButton(BUTTON_LEFT, *hit);
                game.tick();
                ASSERT_EQ(pParty->pPickedItem.itemId, id);
                // Honor the real paperdoll grab anchor when placing long native weapons in the empty bag.
                const Pointi drop = characterInventoryGridOrigin(GameTitle::MM8) - mouse->pickedItemOffset + Pointi(2, 2);
                game.pressAndReleaseButton(BUTTON_LEFT, drop);
                game.tick();
                ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
                ASSERT_EQ(hero.inventory.find(id).zone(), INVENTORY_ZONE_GRID);
                EXPECT_EQ(captureMM8WorldItem(*hero.inventory.find(id), context), expected);
                EXPECT_EQ(hero.GetItemsBonus(low), number == 542 ? 0 : 1);
                EXPECT_EQ(hero.GetItemsBonus(high), number == 542 ? 0 : 3);
                ASSERT_NO_FATAL_FAILURE(se::otherOwners(otherOwners));
                ++rows;
            }
        }
    }
    EXPECT_EQ(rows, 20);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("native_special_identified_broken_equipment_rows", rows);
}
