#include <algorithm>
#include <array>
#include <charconv>
#include <cctype>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ClassPackTestHelpers.h"
#include "Engine/Random/Random.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Tables/ItemTable.h"
#include "Utility/Exception.h"
#include "Utility/ScopedRollback.h"
#include "Utility/ScopeGuard.h"

namespace native_catalog_test {
using Row = std::vector<std::string>;

std::vector<Row> rows(const Blob &blob) {
    std::vector<Row> result;
    std::istringstream stream(std::string(blob.str()));
    for (std::string line; std::getline(stream, line);) {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        Row row;
        std::istringstream columns(line);
        for (std::string field; std::getline(columns, field, '\t');)
            row.push_back(std::move(field));
        result.push_back(std::move(row));
    }
    return result;
}

std::string text(std::string value) {
    if (value.size() < 2 || value.front() != '"' || value.back() != '"')
        return value;
    value = value.substr(1, value.size() - 2);
    std::string result;
    for (size_t i = 0; i < value.size(); ++i) {
        result.push_back(value[i]);
        if (value[i] == '"' && i + 1 < value.size() && value[i + 1] == '"')
            ++i;
    }
    return result;
}

std::string lower(std::string value) {
    for (char &c : value)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return value;
}

int number(const std::string &value) { return value.empty() ? 0 : std::stoi(value); }

int rowId(const Row &row) {
    if (row.empty())
        return 0;
    int id = 0;
    const auto [end, error] = std::from_chars(row[0].data(), row[0].data() + row[0].size(), id);
    return error == std::errc() && end == row[0].data() + row[0].size() && id >= 1 && id <= 802 ? id : 0;
}

ItemType type(const std::string &value) {
    static const std::map<std::string, ItemType> types = {
        {"weapon", ITEM_TYPE_SINGLE_HANDED}, {"weapon1or2", ITEM_TYPE_SINGLE_HANDED}, {"weapon2", ITEM_TYPE_TWO_HANDED},
        {"missile", ITEM_TYPE_BOW}, {"armor", ITEM_TYPE_ARMOUR}, {"shield", ITEM_TYPE_SHIELD}, {"helm", ITEM_TYPE_HELMET},
        {"belt", ITEM_TYPE_BELT}, {"cloak", ITEM_TYPE_CLOAK}, {"gauntlets", ITEM_TYPE_GAUNTLETS}, {"boots", ITEM_TYPE_BOOTS},
        {"ring", ITEM_TYPE_RING}, {"amulet", ITEM_TYPE_AMULET}, {"weaponw", ITEM_TYPE_WAND}, {"reagent", ITEM_TYPE_REAGENT},
        {"bottle", ITEM_TYPE_POTION}, {"sscroll", ITEM_TYPE_SPELL_SCROLL}, {"book", ITEM_TYPE_BOOK},
        {"mscroll", ITEM_TYPE_MESSAGE_SCROLL}, {"gold", ITEM_TYPE_GOLD}, {"gem", ITEM_TYPE_GEM}, {"ore", ITEM_TYPE_GEM}
    };
    const auto found = types.find(lower(value));
    return found == types.end() ? ITEM_TYPE_MISC : found->second;
}

Skill skill(const std::string &value) {
    static const std::map<std::string, Skill> skills = {
        {"staff", SKILL_STAFF}, {"sword", SKILL_SWORD}, {"dagger", SKILL_DAGGER}, {"axe", SKILL_AXE}, {"spear", SKILL_SPEAR},
        {"bow", SKILL_BOW}, {"mace", SKILL_MACE}, {"club", SKILL_CLUB}, {"shield", SKILL_SHIELD},
        {"leather", SKILL_LEATHER}, {"chain", SKILL_CHAIN}, {"plate", SKILL_PLATE}
    };
    const auto found = skills.find(lower(value));
    return found == skills.end() ? SKILL_MISC : found->second;
}

ItemRarity rarity(const std::string &value) {
    const auto key = lower(value);
    return key == "artifact" ? RARITY_ARTIFACT : key == "relic" ? RARITY_RELIC : key == "special" ? RARITY_SPECIAL : RARITY_COMMON;
}

struct Reference {
    Row fields;
    std::array<int, 6> weights{};
    ItemType type = ITEM_TYPE_INVALID;
    Skill skill = SKILL_INVALID;
    int standard = 0;
    int special = 0;
    int strength = 0;
};

std::vector<Reference> references() {
    std::vector<Reference> result(803);
    std::array<bool, 803> seen{};
    for (auto row : rows(engine->resources()->eventsData("items.txt"))) {
        const int id = rowId(row);
        if (!id)
            continue;
        if (seen[id] || row.size() < 16)
            throw Exception("Native catalog reference requires each complete template once");
        row.resize(17);
        seen[id] = true;
        result[id].fields = std::move(row);
        result[id].type = type(result[id].fields[4]);
        result[id].skill = skill(result[id].fields[5]);
    }
    if (std::count(seen.begin(), seen.end(), true) != 802)
        throw Exception("Native catalog reference requires802templates");
    seen.fill(false);
    for (const auto &row : rows(engine->resources()->eventsData("rnditems.txt"))) {
        const int id = rowId(row);
        if (!id || row.size() < 8)
            continue;
        if (seen[id])
            throw Exception("Native catalog reference repeats a random-weight row");
        seen[id] = true;
        for (int tier = 0; tier < 6; ++tier)
            result[id].weights[tier] = number(row[2 + tier]);
    }
    if (std::count(seen.begin(), seen.end(), true) != 802)
        throw Exception("Native catalog reference requires802weightrows");
    const auto standard = rows(engine->resources()->eventsData("stditems.txt"));
    const auto special = rows(engine->resources()->eventsData("spcitems.txt"));
    for (int id = 1; id <= 802; ++id) {
        auto &ref = result[id];
        if (rarity(ref.fields[8]) != RARITY_SPECIAL)
            continue;
        for (int attribute = 0; attribute < 24; ++attribute)
            if (lower(ref.fields[12]) == lower(text(standard.at(4 + attribute).at(1))))
                ref.standard = attribute + 1;
        if (!ref.standard) {
            for (int enchantment = 1; enchantment <= 72; ++enchantment)
                if (lower(ref.fields[12]) == lower(text(special.at(3 + enchantment).at(1))))
                    ref.special = enchantment;
        }
        if (ref.standard) {
            const int byte = number(ref.fields[13]) & 255;
            ref.strength = byte ? byte >= 128 ? byte - 256 : byte : 1;
        }
    }
    return result;
}

void checkEnchantmentCatalog() {
    const auto standard = rows(engine->resources()->eventsData("stditems.txt"));
    const auto special = rows(engine->resources()->eventsData("spcitems.txt"));
    std::array<int, 9> totals{};
    for (int attribute = 0; attribute < 24; ++attribute) {
        const auto &row = standard.at(4 + attribute);
        const auto &actual = pItemTable->standardEnchantments[static_cast<Attribute>(attribute)];
        EXPECT_EQ(actual.attributeName, text(row.at(0)));
        EXPECT_EQ(actual.itemSuffix, text(row.at(1)));
        for (int type = 3; type <= 11; ++type) {
            const int weight = number(row.at(type - 1));
            EXPECT_EQ(actual.chanceByItemType[static_cast<ItemType>(type)], weight);
            totals[type - 3] += weight;
        }
    }
    for (int type = 3; type <= 11; ++type)
        EXPECT_EQ(pItemTable->standardEnchantmentChanceSumByItemType[static_cast<ItemType>(type)], totals[type - 3]);
    auto random = rows(engine->resources()->eventsData("rnditems.txt"));
    random.erase(random.begin(), random.begin() + 4);
    std::erase_if(random, [](const Row &row) { return row.empty(); });
    const std::array chanceArrays = {&pItemTable->standardEnchantmentChanceForEquipment,
        &pItemTable->specialEnchantmentChanceForEquipment, &pItemTable->specialEnchantmentChanceForWeapons};
    for (int kind = 0; kind < 3; ++kind)
        for (int tier = 1; tier <= 6; ++tier)
            EXPECT_EQ((*chanceArrays[kind])[static_cast<ItemTreasureLevel>(tier)], number(random.at(807 + kind).at(1 + tier)));
    int ranges = 0;
    for (const auto &row : standard) {
        if (row.size() < 4 || row[1].size() != 1 || row[1][0] < '1' || row[1][0] > '6')
            continue;
        const int tier = row[1][0] - '0';
        const auto range = pItemTable->standardEnchantmentRangeByTreasureLevel[static_cast<ItemTreasureLevel>(tier)];
        EXPECT_EQ(range.front(), number(row[2]));
        EXPECT_EQ(range.back(), number(row[3]));
        ++ranges;
    }
    EXPECT_EQ(ranges, 6);
    for (int enchantment = 1; enchantment <= 72; ++enchantment) {
        const auto &row = special.at(3 + enchantment);
        const auto &actual = pItemTable->specialEnchantments[static_cast<ItemEnchantment>(enchantment)];
        EXPECT_EQ(actual.description, text(row.at(0)));
        EXPECT_EQ(actual.itemSuffixOrPrefix, text(row.at(1)));
        for (int type = 0; type <= 11; ++type)
            EXPECT_EQ(actual.chanceByItemType[static_cast<ItemType>(type)], number(row.at(type + 2)));
        const auto value = lower(row.at(14));
        const bool multiplier = !value.empty() && value[0] == 'x';
        EXPECT_EQ(actual.valueMul, multiplier ? number(value.substr(1)) : 1);
        EXPECT_EQ(actual.valueAdd, multiplier ? 0 : number(value));
        EXPECT_EQ(actual.enchantmentLevel, row.at(15).empty() ? 0 : lower(row[15])[0] - 'a');
    }
}

void checkTemplate(int id, const Reference &ref, const MM8InventoryContext &context) {
    const auto itemId = static_cast<ItemId>(id);
    const auto &actual = pItemTable->items[itemId];
    const auto &f = ref.fields;
    EXPECT_EQ(actual.iconName, text(f[1]));
    EXPECT_EQ(actual.name, text(f[2]));
    EXPECT_EQ(actual.baseValue, number(f[3]));
    EXPECT_EQ(actual.type, ref.type);
    EXPECT_EQ(actual.skill, ref.skill);
    const auto dice = lower(f[6]);
    const auto d = dice.find('d');
    const bool literal = dice.empty() || (dice[0] != 's' && dice[0] != 'm');
    const int rolls = d != std::string::npos ? number(dice.substr(0, d)) : literal ? number(dice) : 0;
    const int sides = d != std::string::npos ? number(dice.substr(d + 1)) : literal ? 1 : 0;
    EXPECT_EQ(actual.damageDice, ref.type == ITEM_TYPE_REAGENT ? 0 : rolls);
    EXPECT_EQ(actual.damageRoll, ref.type == ITEM_TYPE_REAGENT ? 0 : sides);
    EXPECT_EQ(actual.damageMod, ref.type == ITEM_TYPE_REAGENT ? 0 : number(f[7]));
    EXPECT_EQ(actual.reagentPower, ref.type == ITEM_TYPE_REAGENT ? rolls : 0);
    EXPECT_EQ(actual.rarity, rarity(f[8]));
    EXPECT_EQ(actual.identifyAndRepairDifficulty, number(f[9]));
    EXPECT_EQ(actual.unidentifiedName, text(f[10]));
    EXPECT_EQ(std::to_underlying(actual.spriteId), number(f[11]));
    EXPECT_EQ(actual.standardEnchantment, ref.standard ? std::optional(static_cast<Attribute>(ref.standard - 1)) : std::nullopt);
    EXPECT_EQ(std::to_underlying(actual.specialEnchantment), ref.special);
    EXPECT_EQ(actual.standardEnchantmentStrength, ref.strength);
    EXPECT_EQ(actual.paperdollAnchorOffset, Pointi(number(f[14]), number(f[15])));
    EXPECT_EQ(actual.description, text(f[16]));
    for (int tier = 1; tier <= 6; ++tier)
        EXPECT_EQ(actual.uChanceByTreasureLvl[static_cast<ItemTreasureLevel>(tier)], ref.weights[tier - 1]);
    Item item;
    mm8::setItemIdIntoNull(&item, itemId);
    EXPECT_EQ(item.type(), ref.type);
    EXPECT_EQ(item.skill(), ref.skill);
    EXPECT_EQ(item.isWeapon(), ref.type >= ITEM_TYPE_SINGLE_HANDED && ref.type <= ITEM_TYPE_BOW);
    EXPECT_EQ(item.isArmor(), ref.type >= ITEM_TYPE_ARMOUR && ref.type <= ITEM_TYPE_BOOTS);
    EXPECT_EQ(item.isPassiveEquipment(), ref.type >= ITEM_TYPE_ARMOUR && ref.type <= ITEM_TYPE_AMULET);
    EXPECT_EQ(item.isWand(), ref.type == ITEM_TYPE_WAND);
    EXPECT_EQ(item.isPotion(), ref.type == ITEM_TYPE_POTION);
    EXPECT_EQ(item.isReagent(), ref.type == ITEM_TYPE_REAGENT);
    EXPECT_EQ(item.isGold(), ref.type == ITEM_TYPE_GOLD);
    EXPECT_EQ(item.isBook(), ref.type == ITEM_TYPE_BOOK);
    EXPECT_EQ(item.isSpellScroll(), ref.type == ITEM_TYPE_SPELL_SCROLL);
    EXPECT_EQ(item.isMessageScroll(), ref.type == ITEM_TYPE_MESSAGE_SCROLL);
    EXPECT_EQ(context.definition(itemId).fields.type, ref.type);
    EXPECT_EQ(captureMM8WorldItem(item, context).rawDword(MM8ItemDword::NUMBER), static_cast<uint32_t>(id));
}

std::vector<Reference> effectiveReferences(const std::vector<Reference> &native) {
    auto result = native;
    const auto ring = std::ranges::find_if(native, [](const Reference &ref) { return ref.type == ITEM_TYPE_RING; });
    if (ring == native.end())
        throw Exception("Native catalog needs a ring template for the declared Arcomage overlays");
    const std::array<std::string, 3> names = {"The Magister's Ring", "The Architect's Ring", "The Warlord's Ring"};
    const std::array<std::string, 3> unidentified = {"Engraved Sapphire Ring", "Engraved Emerald Ring", "Engraved Ruby Ring"};
    const std::array<std::string, 3> icons = {
        "images/arcomage-magister.png", "images/arcomage-architect.png", "images/arcomage-warlord.png"};
    const std::array<std::string, 3> descriptions = {
        "Sapphire Arcomage championship ring. Adds 5 effective ranks to learned magic skills. "
        "Grants at least rank 10 Master Meditation while equipped.",
        "Emerald Arcomage championship ring. Adds 5 effective ranks to learned utility skills. "
        "Grants at least rank 10 Grandmaster Alchemy before its utility bonus, even if unlearned.",
        "Ruby Arcomage championship ring. Adds 5 effective ranks to learned weapon, armor and martial skills. "
        "Grants at least rank 10 Grandmaster Armsmaster before its martial bonus, even if unlearned."
    };
    for (int kind = 0; kind < 3; ++kind) {
        auto &ref = result[797 + kind];
        ref = *ring;
        auto &f = ref.fields;
        f[0] = std::to_string(797 + kind);
        f[1] = icons[kind];
        f[2] = names[kind];
        f[3] = "50000";
        f[8] = "artifact";
        f[9] = "0";
        f[10] = unidentified[kind];
        f[16] = descriptions[kind] +
            " Wearing all three grants Grandmaster Meditation, Alchemy and Armsmaster, plus 5 ranks once to all learned skills. "
            "MM6 has a Master ceiling and only its native skills apply. Effects never change trained skills or class restrictions.";
        ref.weights.fill(0);
    }
    return result;
}

bool matches(int family, const Reference &ref) {
    // Original GOG455991 dispatch, independently decoded from the selected owned executable.
    if (!family)
        return true;
    if (family < 20)
        return std::to_underlying(ref.type) == family - 1;
    if (family == 20 || family == 21)
        return ref.type == (family == 20 ? ITEM_TYPE_SINGLE_HANDED : ITEM_TYPE_ARMOUR);
    if (family == 22)
        return ref.skill == SKILL_MISC || ref.skill == SKILL_CLUB; // Native Misc40 includes the engine's hidden Club tag.
    if (family >= 23 && family <= 28)
        return std::to_underlying(ref.skill) == family - 22;
    if (family == 29)
        return false; // Original fallthrough type28 has no native template.
    if (family == 30)
        return ref.skill == SKILL_STAFF;
    if (family >= 31 && family <= 33)
        return std::to_underlying(ref.skill) == family - 22;
    if (family >= 34 && family <= 42)
        return std::to_underlying(ref.type) == family - 30;
    return ref.type == (family == 43 ? ITEM_TYPE_SPELL_SCROLL : family == 44 ? ITEM_TYPE_POTION :
        family == 45 ? ITEM_TYPE_REAGENT : ITEM_TYPE_GEM);
}

class FactoryRandom final : public RandomEngine {
 public:
    std::vector<std::pair<int, int>> script;
    size_t index = 0;
    float randomFloat() override { ADD_FAILURE() << "Native item factory requires bounded integer draws"; return 0; }
    int random(int hi) override {
        EXPECT_GT(hi, 0);
        if (index < script.size()) {
            const auto [bound, value] = script[index++];
            EXPECT_EQ(hi, bound);
            return value;
        }
        return hi > 0 ? 99 % hi : 0;
    }
    int peek(int hi) const override { return index < script.size() ? script[index].second : hi > 0 ? 99 % hi : 0; }
    void seed(int) override { ADD_FAILURE() << "Unexpected item factory reseed"; }
};
} // namespace native_catalog_test

GAME_TEST(MM8ItemCatalog, NativeTemplatesClassificationAndGenerationFamiliesUseOneInitializedGame) {
    const bool oldClubsGeneration = engine->config->gameplay.FixMM8ClubsGeneration.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8ClubsGeneration.setValue(oldClubsGeneration));
    engine->config->gameplay.FixMM8ClubsGeneration.setValue(false);
    namespace nc = native_catalog_test;
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    const auto refs = nc::references();
    auto nativeTable = std::make_unique<ItemTable>();
    auto *resources = engine->resources();
    nativeTable->loadTables(GameTitle::MM8, resources->eventsData("potion.txt"), resources->eventsData("potnotes.txt"),
        resources->eventsData("stditems.txt"), resources->eventsData("spcitems.txt"),
        resources->eventsData("items.txt"), resources->eventsData("rnditems.txt"));
    {
        // Scalar/wire checks use declared positive footprints. This does not claim original icon geometry.
        nativeTable->itemSizes.fill(Sizei(1, 1));
        ScopedRollback<ItemTable *> nativeGuard(&pItemTable, nativeTable.get());
        const auto nativeContext = mm8::liveInventoryContext();
        for (int id = 1; id <= 802; ++id) {
            SCOPED_TRACE(fmt::format("native base{}", id));
            ASSERT_NO_FATAL_FAILURE(nc::checkTemplate(id, refs[id], nativeContext));
        }
    }
    const auto liveRefs = nc::effectiveReferences(refs);
    const auto context = mm8::liveInventoryContext();
    ASSERT_NO_FATAL_FAILURE(nc::checkEnchantmentCatalog());
    int templates = 0;
    int specialTemplates = 0;
    std::array<int, 6> sums{};
    for (int id = 1; id <= 802; ++id) {
        SCOPED_TRACE(id);
        const auto &ref = liveRefs[id];
        ASSERT_NO_FATAL_FAILURE(nc::checkTemplate(id, ref, context));
        if (id >= 797 && id <= 799)
            EXPECT_EQ(pItemTable->itemSizes[static_cast<ItemId>(id)], Sizei(1, 1));
        for (int tier = 0; tier < 6; ++tier) {
            sums[tier] += ref.weights[tier];
            if (id >= 500)
                EXPECT_EQ(ref.weights[tier], 0);
        }
        const auto itemId = static_cast<ItemId>(id);
        for (bool opaque : {false, true}) {
            MM8ItemRecord source;
            source.setRawDword(MM8ItemDword::NUMBER, id);
            source.setRawDword(MM8ItemDword::FLAGS, 0x80000001);
            source.setRawByte(MM8ItemByte::MAX_CHARGES, 23);
            source.setRawByte(MM8ItemByte::OWNER, 201);
            source.setRawByte(MM8ItemByte::PADDING, 0xA5);
            if (opaque) {
                source.setRawDword(MM8ItemDword::ENCHANTMENT, 0xA1B2C3D4);
                source.setRawDword(MM8ItemDword::SPECIAL_ENCHANTMENT, 0x81726354);
            }
            auto expected = source;
            if (nc::rarity(ref.fields[8]) == RARITY_SPECIAL) {
                expected.setRawDword(MM8ItemDword::ENCHANTMENT, ref.standard);
                expected.setRawDword(MM8ItemDword::SPECIAL_ENCHANTMENT, ref.special);
                expected.setRawDword(MM8ItemDword::ENCHANTMENT_STRENGTH, static_cast<uint32_t>(ref.strength));
            }
            auto actual = source;
            mm8::initializeSpecialItem(&actual, itemId);
            EXPECT_EQ(actual, expected);
            if (!opaque) {
                Item item;
                applyMM8ItemFields(source, context.definition(itemId).fields, &item);
                mm8::initializeSpecialItem(&item);
                EXPECT_EQ(captureMM8ItemFields(item, context.definition(itemId).fields), expected);
            }
        }
        specialTemplates += nc::rarity(ref.fields[8]) == RARITY_SPECIAL;
        ++templates;
    }
    EXPECT_EQ(sums, (std::array<int, 6>{446, 758, 1032, 1062, 1078, 775}));
    EXPECT_EQ(specialTemplates, 5);
    const bool old = engine->config->gameplay.FixItemGeneration.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixItemGeneration.setValue(old));
    const auto generated = pParty->mm8GeneratedArtifacts;
    int combinations = 0;
    int choices = 0;
    for (int family = 0; family <= 47; ++family) {
        for (int tier = 1; tier <= 6; ++tier) {
            std::vector<int> pool;
            int total = 0;
            std::set<int> endpoints = {0};
            for (int id = 1; id < 500; ++id) {
                if (!nc::matches(family, refs[id]))
                    continue;
                pool.push_back(id);
                total += refs[id].weights[tier - 1];
                endpoints.insert(total);
                if (total)
                    endpoints.insert(total - 1);
            }
            for (bool fixed : {false, true}) {
                engine->config->gameplay.FixItemGeneration.setValue(fixed);
                for (bool forced : {false, true}) {
                    ++combinations;
                    for (int raw : endpoints) {
                        if (total && raw >= total)
                            continue;
                        SCOPED_TRACE(fmt::format("family{} tier{} fixed{} forced{} raw{}", family, tier, fixed, forced, raw));
                        int expected = pool.empty() ? 1 : pool.front();
                        if (total) {
                            int cumulative = 0;
                            for (int id : pool) {
                                cumulative += refs[id].weights[tier - 1];
                                if (cumulative >= (fixed ? (family ? raw + 1 : std::max(raw, 1)) : raw)) {
                                    expected = id;
                                    break;
                                }
                            }
                        }
                        nc::FactoryRandom random;
                        if (!family)
                            random.script.emplace_back(100, 99); // Keep the separately covered43-artifact branch outside the pool choice.
                        if (total)
                            random.script.emplace_back(total, raw);
                        ScopedRollback<RandomEngine *> guard(&grng, &random);
                        Item item;
                        if (forced)
                            pItemTable->generateMM8ItemWithForcedEnchantment(static_cast<ItemTreasureLevel>(tier),
                                static_cast<RandomItemType>(family), &item);
                        else
                            pItemTable->generateItem(static_cast<ItemTreasureLevel>(tier), static_cast<RandomItemType>(family), &item);
                        EXPECT_EQ(random.index, random.script.size());
                        ASSERT_EQ(item.itemId, static_cast<ItemId>(expected));
                        EXPECT_EQ(item.type(), refs[expected].type);
                        ASSERT_TRUE(item.mm8RawRecord);
                        EXPECT_EQ(captureMM8WorldItem(item, context), *item.mm8RawRecord);
                        ++choices;
                    }
                }
            }
        }
    }
    EXPECT_EQ(templates, 802);
    EXPECT_EQ(combinations, 1152);
    EXPECT_GT(choices, combinations);
    EXPECT_EQ(pParty->mm8GeneratedArtifacts, generated);
    ::testing::Test::RecordProperty("initialized_games", 1);
    ::testing::Test::RecordProperty("native_template_rows", templates);
    ::testing::Test::RecordProperty("effective_template_rows", templates);
    ::testing::Test::RecordProperty("declared_port_overlays", 3);
    ::testing::Test::RecordProperty("native_enchantment_definitions", 96);
    ::testing::Test::RecordProperty("native_enchantment_chance_cells", 18);
    ::testing::Test::RecordProperty("native_special_templates", specialTemplates);
    ::testing::Test::RecordProperty("native_family_tier_modes", combinations);
    ::testing::Test::RecordProperty("native_factory_boundaries", choices);
}
