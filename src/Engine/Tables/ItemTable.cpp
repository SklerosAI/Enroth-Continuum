#include "ItemTable.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cstdlib>
#include <fstream>
#include <map>
#include <set>
#include <tuple>
#include <vector>
#include <string>
#include <string_view>
#include <utility>

#include "Library/Serialization/Serialization.h"

#include "Engine/Random/Random.h"
#include "Engine/MM6/MM6ItemIconGuard.h"
#include "Engine/MM8/MM8TypedItemGeneration.h"
#include "Engine/Mods/PrivateMods.h"
#include "Engine/Mods/ArcomageArtifacts.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Engine.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Party.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Resources/ResourceManager.h"

#include "GUI/UI/UIHouses.h"

#include "Library/LodFormats/LodFormats.h"
#include "Library/Logger/Logger.h"

#include "Utility/String/Ascii.h"
#include "Utility/Exception.h"
#include "Utility/MapAccess.h"
#include "Utility/Memory/Blob.h"
#include "Utility/String/Transformations.h"
#include "Utility/String/Split.h"

void ItemTable::LoadStandardEnchantments(const Blob &stditems) {
    // stditems.txt has two sections.
    std::vector<std::string_view> lines = split(stditems.str()).by("\r\n").drop(4).skip("");

    // #1 Standard Bonuses by Group: attribute name (localized) | suffix (localized) | chance by item type....
    standardEnchantmentChanceSumByItemType.fill(0);
    for (auto [line, i] : view(lines).zip(allEnchantableAttributes())) {
        std::array<std::string_view, 11> tokens = split(line).by('\t');
        standardEnchantments[i].attributeName = unquote(tokens[0]);
        standardEnchantments[i].itemSuffix = unquote(tokens[1]);

        int k = 2;
        for (ItemType equipType : standardEnchantments[i].chanceByItemType.indices()) {
            standardEnchantments[i].chanceByItemType[equipType] = fromString<int>(tokens[k++]);
            standardEnchantmentChanceSumByItemType[equipType] += standardEnchantments[i].chanceByItemType[equipType];
        }
    }

    // #2 Bonus range for Standard by Level: (empty) | treasure level | min | max.
    for (auto [line, i] : view(lines).drop(allEnchantableAttributes().size() + 3).zip(standardEnchantmentRangeByTreasureLevel.indices())) {
        std::array<std::string_view, 4> rangeTokens = split(line).by('\t');
        standardEnchantmentRangeByTreasureLevel[i] = Segment(fromString<int>(rangeTokens[2]), fromString<int>(rangeTokens[3]));
    }
}

void ItemTable::LoadSpecialEnchantments(const Blob &spcitems) {
    // spcitems.txt table structure: description (localized) | suffix/prefix (localized) | chance by item type... | gold value | enchantment level.
    for (auto [line, i] : split(spcitems.str()).by("\r\n").drop(4).skip("").zip(specialEnchantments.indices())) {
        std::array<std::string_view, 17> tokens = split(line).by('\t');
        specialEnchantments[i].description = unquote(tokens[0]);
        specialEnchantments[i].itemSuffixOrPrefix = unquote(tokens[1]);

        int k = 2;
        for (ItemType j : specialEnchantments[i].chanceByItemType.indices())
            specialEnchantments[i].chanceByItemType[j] = fromString<int>(tokens[k++]);

        std::string_view token14 = tokens[14];
        int res;
        bool isMul = !token14.empty() && (token14[0] == 'x' || token14[0] == 'X');
        if (isMul) {
            // "X 2" or "x2" — strip prefix, parse number.
            token14.remove_prefix(1);
            while (!token14.empty() && token14[0] == ' ')
                token14.remove_prefix(1);
            res = fromString<int>(token14);
        } else {
            res = fromString<int>(token14);
        }
        if (isMul) {
            specialEnchantments[i].valueMul = res;
        } else {
            specialEnchantments[i].valueAdd = res;
        }
        specialEnchantments[i].enchantmentLevel = !tokens[15].empty() ? (tolower(tokens[15][0]) - 'a') : 0;
    }
}

void ItemTable::LoadItems(const Blob &itemsBlob, GameTitle title) {
    // items.txt table structure: index | icon | name (localized) | value | type | skill | damage | mod | material | ...
    // MM8 puts a note line above the header. Item 0 is an empty row.

    static const std::map<std::string, ItemType, ascii::NoCaseLess> equipStatMap = { // TODO(captainurist): #enum use enum serialization
        {"weapon", ITEM_TYPE_SINGLE_HANDED},
        {"weapon2", ITEM_TYPE_TWO_HANDED},
        {"weapon1or2", ITEM_TYPE_SINGLE_HANDED},
        {"missile", ITEM_TYPE_BOW},
        {"bow", ITEM_TYPE_BOW},
        {"armor", ITEM_TYPE_ARMOUR},
        {"shield", ITEM_TYPE_SHIELD},
        {"helm", ITEM_TYPE_HELMET},
        {"belt", ITEM_TYPE_BELT},
        {"cloak", ITEM_TYPE_CLOAK},
        {"gauntlets", ITEM_TYPE_GAUNTLETS},
        {"boots", ITEM_TYPE_BOOTS},
        {"ring", ITEM_TYPE_RING},
        {"amulet", ITEM_TYPE_AMULET},
        {"weaponw", ITEM_TYPE_WAND},
        {"herb", ITEM_TYPE_REAGENT},
        {"reagent", ITEM_TYPE_REAGENT},
        {"bottle", ITEM_TYPE_POTION},
        {"sscroll", ITEM_TYPE_SPELL_SCROLL},
        {"book", ITEM_TYPE_BOOK},
        {"mscroll", ITEM_TYPE_MESSAGE_SCROLL},
        {"gold", ITEM_TYPE_GOLD},
        {"gem", ITEM_TYPE_GEM},
    };

    static const std::map<std::string, Skill, ascii::NoCaseLess> equipSkillMap = {
        {"staff", SKILL_STAFF},
        {"sword", SKILL_SWORD},
        {"dagger", SKILL_DAGGER},
        {"axe", SKILL_AXE},
        {"spear", SKILL_SPEAR},
        {"bow", SKILL_BOW},
        {"mace", SKILL_MACE},
        {"blaster", SKILL_BLASTER},
        {"shield", SKILL_SHIELD},
        {"leather", SKILL_LEATHER},
        {"chain", SKILL_CHAIN},
        {"plate", SKILL_PLATE},
        {"club", SKILL_CLUB},
    };

    static const std::map<std::string, ItemRarity, ascii::NoCaseLess> materialMap = {
        {"artifact", RARITY_ARTIFACT},
        {"relic", RARITY_RELIC},
        {"special", RARITY_SPECIAL},
    };

    for (std::string_view line : split(itemsBlob.str()).by("\r\n").drop(title == GameTitle::MM8 ? 3 : 2).skip("")) {
        std::array<std::string_view, 17> tokens = split(line).by('\t');
        ItemId item_counter = ItemId(fromString<int>(tokens[0]));
        items.at(item_counter).iconName = unquote(tokens[1]);
        items[item_counter].name = unquote(tokens[2]);
        items[item_counter].baseValue = fromString<int>(tokens[3]);
        if (title == GameTitle::MM8 && ascii::noCaseEquals(tokens[4], "ore")) {
            items[item_counter].type = ITEM_TYPE_GEM; // MM8-Rel.exe gives ore the gem equip stat.
        } else {
            items[item_counter].type = valueOr(equipStatMap, tokens[4], ITEM_TYPE_MISC);
        }
        items[item_counter].skill = valueOr(equipSkillMap, tokens[5], SKILL_MISC);
        std::array<std::string_view, 2> diceRollTokens = split(tokens[6]).by('d');
        char damagePrefix = tolower(diceRollTokens[0][0]);
        if (!diceRollTokens[1].empty()) {
            items[item_counter].damageDice = fromString<int>(diceRollTokens[0]);
            items[item_counter].damageRoll = fromString<int>(diceRollTokens[1]);
        } else if (damagePrefix != 's' && damagePrefix != 'm') {
            items[item_counter].damageDice = fromString<int>(diceRollTokens[0]);
            items[item_counter].damageRoll = 1;
        } else {
            items[item_counter].damageDice = 0;
            items[item_counter].damageRoll = 0;
        }
        items[item_counter].damageMod = fromString<int>(tokens[7]);
        items[item_counter].rarity = valueOr(materialMap, tokens[8], RARITY_COMMON);
        items[item_counter].identifyAndRepairDifficulty = fromString<int>(tokens[9]);
        items[item_counter].unidentifiedName = unquote(tokens[10]);
        items[item_counter].spriteId = static_cast<SpriteId>(fromString<int>(tokens[11]));

        if (items[item_counter].type == ITEM_TYPE_REAGENT) {
            items[item_counter].reagentPower = items[item_counter].damageDice;
            items[item_counter].damageDice = items[item_counter].damageRoll = items[item_counter].damageMod = 0;
        }

        items[item_counter].specialEnchantment = ITEM_ENCHANTMENT_NULL;
        items[item_counter].standardEnchantment = {};
        if (items[item_counter].rarity == RARITY_SPECIAL) {
            for (Attribute ii : allEnchantableAttributes()) {
                if (ascii::noCaseEquals(tokens[12], standardEnchantments[ii].itemSuffix)) { // TODO(captainurist): #unicode this is not ascii
                    items[item_counter].standardEnchantment = ii;
                    break;
                }
            }
            if (!items[item_counter].standardEnchantment) {
                for (ItemEnchantment ii : specialEnchantments.indices()) {
                    if (ascii::noCaseEquals(tokens[12], specialEnchantments[ii].itemSuffixOrPrefix)) { // TODO(captainurist): #unicode this is not ascii
                        items[item_counter].specialEnchantment = ii;
                    }
                }
            }
        }

        if ((items[item_counter].rarity == RARITY_SPECIAL) &&
            (items[item_counter].standardEnchantment)) {
            char b_s = fromString<int>(tokens[13]);
            if (b_s) {
                items[item_counter].standardEnchantmentStrength = b_s;
            } else {
                items[item_counter].standardEnchantmentStrength = 1;
            }
        } else {
            items[item_counter].standardEnchantmentStrength = 0;
        }
        items[item_counter].paperdollAnchorOffset.x = fromString<int>(tokens[14]);
        items[item_counter].paperdollAnchorOffset.y = fromString<int>(tokens[15]);
        items[item_counter].description = unquote(tokens[16]);
    }
}

void ItemTable::LoadRandomItems(const Blob &rnditems, GameTitle title) {
    // rnditems.txt has two sections.
    std::vector<std::string_view> lines = split(rnditems.str()).by("\r\n").drop(4).skip("");
    const size_t section1Size = title == GameTitle::MM8 ? 802 : 618;
    const size_t section2Header = title == GameTitle::MM8 ? section1Size + 4 : section1Size; // MM8 has four tab-filled lines before it.

    // #1 Per-item chances: item index | id (e.g. "ring1", not used) | chance by treasure level 1-6.
    for (std::string_view line : view(lines).drop(0).resize(section1Size, "")) {
        std::array<std::string_view, 8> tokens = split(line).by('\t');
        ItemId item_counter = ItemId(fromString<int>(tokens[0]));
        items.at(item_counter).uChanceByTreasureLvl[ITEM_TREASURE_LEVEL_1] = fromString<int>(tokens[2]);
        items[item_counter].uChanceByTreasureLvl[ITEM_TREASURE_LEVEL_2] = fromString<int>(tokens[3]);
        items[item_counter].uChanceByTreasureLvl[ITEM_TREASURE_LEVEL_3] = fromString<int>(tokens[4]);
        items[item_counter].uChanceByTreasureLvl[ITEM_TREASURE_LEVEL_4] = fromString<int>(tokens[5]);
        items[item_counter].uChanceByTreasureLvl[ITEM_TREASURE_LEVEL_5] = fromString<int>(tokens[6]);
        items[item_counter].uChanceByTreasureLvl[ITEM_TREASURE_LEVEL_6] = fromString<int>(tokens[7]);
    }
    itemChanceSumByTreasureLevel.fill(0);
    for (ItemTreasureLevel i : itemChanceSumByTreasureLevel.indices())
        for (ItemId j : items.indices())
            itemChanceSumByTreasureLevel[i] += items[j].uChanceByTreasureLvl[i];

    // #2: Enchantment chances by level: line type (not localized, not used) | enchantment type (not localized, not used) | chance by treasure level 1-6.
    auto chancesArray = std::array{&standardEnchantmentChanceForEquipment, &specialEnchantmentChanceForEquipment, &specialEnchantmentChanceForWeapons};
    for (auto [line, chances] : view(lines).drop(section2Header + 1).zip(chancesArray)) {
        std::array<std::string_view, 8> tokens = split(line).by('\t');
        for (ItemTreasureLevel i : chances->indices())
            (*chances)[i] = fromString<int>(tokens[2 + std::to_underlying(i) - std::to_underlying(ITEM_TREASURE_LEVEL_FIRST_RANDOM)]);
    }
}

//----- (00456D84) --------------------------------------------------------
void ItemTable::Initialize(ResourceManager *resourceManager, GameTitle title) {
    loadTables(title, resourceManager->eventsData("potion.txt"), resourceManager->eventsData("potnotes.txt"),
               resourceManager->eventsData("stditems.txt"), resourceManager->eventsData("spcitems.txt"),
               resourceManager->eventsData("items.txt"), resourceManager->eventsData("rnditems.txt"));

    Item::PopulateSpecialBonusMap();
    if (title == GameTitle::MM7)
        Item::PopulateArtifactBonusMap();
    LoadItemSizes();

    if (title == GameTitle::MM7) {
        // Patch up the data - we want wetsuits to be armor.
        items[ITEM_QUEST_WETSUIT].type = ITEM_TYPE_ARMOUR;
    }
    ApplyPrivateArmorOverrides();
    const char *directory = std::getenv("ENROTH_MM8_MOD_DIR");
    _mm8PrivateArmorReport = mm8::mods::applyPrivateArmorOverrides(title, mm8::mods::armorOverridesEnabled(title),
        Path(directory ? directory : ""), this);
    arcomage::initializeArtifacts(this, title);
}

void ItemTable::loadTables(GameTitle title, const Blob &potions, const Blob &potionNotes, const Blob &standard,
                           const Blob &special, const Blob &templates, const Blob &random) {
    assert(title == GameTitle::MM7 || title == GameTitle::MM8);
    LoadPotions(potions);
    LoadPotionNotes(potionNotes);
    LoadStandardEnchantments(standard);
    LoadSpecialEnchantments(special);
    LoadItems(templates, title);
    LoadRandomItems(random, title);
}

void ItemTable::ApplyPrivateArmorOverrides() {
    _privateArmorOverrideCount = 0;
    if (!engine || engine->gameTitle() != GameTitle::MM7)
        return;
    const char *directory = std::getenv("ENROTH_MM7_MOD_DIR");
    if (!directory || !*directory)
        return;

    std::ifstream stream(std::string(directory) + "/armor.tsv");
    if (!stream)
        return;

    auto parseNumber = [](std::string_view text, int *out) {
        auto result = std::from_chars(text.data(), text.data() + text.size(), *out);
        return result.ec == std::errc() && result.ptr == text.data() + text.size();
    };

    std::vector<std::tuple<ItemId, int, int>> overrides;
    std::set<int> seen;
    std::string line;
    while (std::getline(stream, line)) {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (line.empty() || line[0] == '#')
            continue;
        size_t first = line.find('\t');
        size_t second = first == std::string::npos ? first : line.find('\t', first + 1);
        int id = 0, base = 0, bonus = 0;
        if (line.size() > 128 || first == std::string::npos || second == std::string::npos ||
            line.find('\t', second + 1) != std::string::npos ||
            !parseNumber(std::string_view(line).substr(0, first), &id) ||
            !parseNumber(std::string_view(line).substr(first + 1, second - first - 1), &base) ||
            !parseNumber(std::string_view(line).substr(second + 1), &bonus) ||
            id < std::to_underlying(ITEM_FIRST_VALID) || id > std::to_underlying(ITEM_LAST_VALID) ||
            base < 0 || base > 100 || bonus < 0 || bonus > 100 || !seen.insert(id).second ||
            items[static_cast<ItemId>(id)].type != ITEM_TYPE_ARMOUR || overrides.size() >= 32) {
            MM_WARNING("Ignoring private armor overrides: invalid or non-armor entry. Original values remain in use.");
            return;
        }
        overrides.emplace_back(static_cast<ItemId>(id), base, bonus);
    }
    if (stream.bad()) {
        MM_WARNING("Ignoring private armor overrides: could not read the complete file.");
        return;
    }

    for (auto [id, base, bonus] : overrides) {
        items[id].damageDice = base;
        items[id].damageMod = bonus;
        MM_INFO("Applied private armor template override for item id {} (base AC {}, bonus AC {}).",
                std::to_underlying(id), base, bonus);
    }
    _privateArmorOverrideCount = static_cast<int>(overrides.size());
}

//----- (00453B3C) --------------------------------------------------------
void ItemTable::LoadPotions(const Blob &potions) {
    // potion.txt table structure: item index | name (localized) | unidentified name (localized) | effect (not localized) | mixing matrix...
    // First rows are reagents, then real potions follow. Reagents don't have the mixing matrix values.
    // Matrix values: item ID of result, "no" for self-mixing, "E{n}" for damage level n on invalid mix.
    for (std::string_view line : split(potions.str()).by("\r\n").skip("").drop(1)) {
        std::array<std::string_view, 57> tokens = split(line).by('\t'); // 7 header cells + 50 mixing-matrix cells.
        if (tokens[0].empty())
            continue; // Skip tab-only lines.

        ItemId row = static_cast<ItemId>(fromString<int>(tokens[0]));
        if (row < ITEM_FIRST_REAL_POTION || row > ITEM_LAST_REAL_POTION)
            continue; // Skip reagents, catalyst, etc.

        for (ItemId column : Segment(ITEM_FIRST_REAL_POTION, ITEM_LAST_REAL_POTION)) {
            int flatPotionId = std::to_underlying(column) - std::to_underlying(ITEM_FIRST_REAL_POTION);
            std::string_view cell = tokens[flatPotionId + 7];
            if (cell == "no") {
                potionCombination[row][column] = ITEM_NULL;
            } else if (cell[0] == 'E') {
                potionCombination[row][column] = static_cast<ItemId>(fromString<int>(cell.substr(1))); // Damage level.
            } else {
                potionCombination[row][column] = static_cast<ItemId>(fromString<int>(cell));
            }
        }
    }
}

//----- (00453CE5) --------------------------------------------------------
void ItemTable::LoadPotionNotes(const Blob &notes) {
    // potnotes.txt has the same layout as potion.txt, but the mixing matrix contains autonote bit indices
    // (for recipe discovery) instead of resulting item IDs.
    for (std::string_view line : split(notes.str()).by("\r\n").skip("").drop(1)) {
        std::array<std::string_view, 57> tokens = split(line).by('\t'); // 7 header cells + 50 mixing-matrix cells.
        if (tokens[0].empty())
            continue; // Skip tab-only lines.

        ItemId row = static_cast<ItemId>(fromString<int>(tokens[0]));
        if (row < ITEM_FIRST_REAL_POTION || row > ITEM_LAST_REAL_POTION)
            continue; // Skip reagents, catalyst, etc.

        for (ItemId column : Segment(ITEM_FIRST_REAL_POTION, ITEM_LAST_REAL_POTION)) {
            int flatPotionId = std::to_underlying(column) - std::to_underlying(ITEM_FIRST_REAL_POTION);
            std::string_view cell = tokens[flatPotionId + 7];
            potionNotes[row][column] = cell == "no" ? 0 : fromString<int>(cell);
        }
    }
}

void ItemTable::LoadItemSizes() {
    // Item sizes are loaded at startup directly from LOD image headers. This would have been an overkill back in 1999
    // (think about all these random reads from your HDD) but is totally fine today. Another option would've been to
    // precalculate these and place in a json file, but why precalculate what's cheap to recalculate?
    LodReader reader(dfs->read("data/icons.lod"));

    if (engine && engine->gameTitle() == GameTitle::MM6) {
        std::vector<ItemId> missing = mm6::collectMissingItemIconIds(
            *this, [&reader](std::string_view iconName) { return reader.exists(iconName); });
        if (!missing.empty())
            throw Exception("MM6 item {} has no icon in icons.lod", std::to_underlying(missing.front()));
    }

    for (ItemId itemId : items.indices()) {
        std::string iconName = items[itemId].iconName;

        Sizei iconSize(1, 1); // Actual icon name that will be used in this case is "pending", see Icon_LOD_Loader.
        if (reader.exists(iconName))
            iconSize = lod::decodeImageSize(reader.read(iconName));

        itemSizes[itemId] = Sizei(GetSizeInInventorySlots(iconSize.w), GetSizeInInventorySlots(iconSize.h));
    }
}

/**
 * Turns the remainder of an ANY-item or standard-enchantment draw into the threshold that the first candidate's
 * inclusive cumulative weight has to reach.
 *
 * @param raw                           Remainder of the draw, from zero to the weight total minus one.
 * @param isMM8                         Whether MM8 rules apply. MM6 and MM7 add one to the remainder.
 * @param fixedMM8Weights               Whether `gameplay.fix_item_generation` is on for MM8.
 * @return                              Threshold for the cumulative weight.
 */
static int weightedChoiceThreshold(int raw, bool isMM8, bool fixedMM8Weights) {
    if (!isMM8)
        return raw + 1;
    // A raw remainder can land on a zero-weight candidate only when it is zero and the leading weights are zero.
    return fixedMM8Weights ? std::max(raw, 1) : raw;
}

static void generateItemFields(ItemTable *table, ItemTreasureLevel treasureLevel, RandomItemType uTreasureType,
                               Item *outItem, bool forceMM8Enchantment) {
    auto &items = table->items;
    auto &specialEnchantments = table->specialEnchantments;
    auto &standardEnchantments = table->standardEnchantments;
    auto &specialEnchantmentChanceForWeapons = table->specialEnchantmentChanceForWeapons;
    auto &standardEnchantmentChanceForEquipment = table->standardEnchantmentChanceForEquipment;
    auto &specialEnchantmentChanceForEquipment = table->specialEnchantmentChanceForEquipment;
    auto &standardEnchantmentChanceSumByItemType = table->standardEnchantmentChanceSumByItemType;
    auto &standardEnchantmentRangeByTreasureLevel = table->standardEnchantmentRangeByTreasureLevel;
    const bool isMM8 = engine && engine->gameTitle() == GameTitle::MM8;
    const bool fixedMM8Weights = isMM8 && engine->config->gameplay.FixItemGeneration.value();
    const bool mm8LevelSevenScroll = isMM8 &&
        treasureLevel == ITEM_TREASURE_LEVEL_7 && uTreasureType == RANDOM_ITEM_SPELL_SCROLL;
    assert(isRandomTreasureLevel(treasureLevel) || mm8LevelSevenScroll);

    std::vector<ItemId> possibleItems;
    std::vector<ItemEnchantment> possibleEnchantments;
    std::vector<int> cumulativeWeights;
    int weightSum = 0;

    assert(outItem != NULL);
    *outItem = Item();

    if (uTreasureType != RANDOM_ITEM_ANY) {  // generate known treasure type
        auto [requestedType, requestedSkill] = isMM8 && std::to_underlying(uTreasureType) == mm8::kSecondGemItemFamily
            ? std::pair(ITEM_TYPE_GEM, SKILL_INVALID) : itemTypeOrSkillForRandomItemType(uTreasureType);
        const bool clubIsMisc = requestedSkill == SKILL_MISC && isMM8; // MM8-Rel.exe parses a club's skill as misc.
        // GOG455423 maps raw29 to unmatched type28, so vanilla MM8 has no candidates for this Club selector.
        const bool emptyNativeClub = isMM8 && uTreasureType == RANDOM_ITEM_CLUB && !engine->config->gameplay.FixMM8ClubsGeneration.value();
        for (ItemId itemId : allSpawnableItems()) {
            const bool skillMatches = requestedSkill == SKILL_INVALID || items[itemId].skill == requestedSkill || (clubIsMisc && items[itemId].skill == SKILL_CLUB);
            if (!emptyNativeClub && (requestedType == ITEM_TYPE_INVALID || items[itemId].type == requestedType) && skillMatches) {
                // GOG455459/455491 reads IdRepSt for authored L7 Scroll, then returns before tier-indexed enchantment tables.
                const int weight = mm8LevelSevenScroll ? static_cast<uint8_t>(items[itemId].identifyAndRepairDifficulty) :
                    items[itemId].uChanceByTreasureLvl[treasureLevel];
                if (isMM8 || weight) {
                    weightSum += weight;
                    possibleItems.push_back(itemId);
                    cumulativeWeights.push_back(weightSum);
                }
            }
        }

        if (isMM8) {
            if (mm8LevelSevenScroll && possibleItems.empty())
                throw Exception("MM8 level-seven scroll generation requires a spell-scroll candidate");
            const auto mode = fixedMM8Weights
                ? mm8::TypedItemGenerationMode::FIXED : mm8::TypedItemGenerationMode::VANILLA;
            outItem->itemId = mm8::selectTypedItem(possibleItems, cumulativeWeights, *grng, mode);
        } else if (weightSum) {
            int pickedWeight = grng->random(weightSum) + 1;
            auto foundWeight = std::lower_bound(cumulativeWeights.begin(), cumulativeWeights.end(), pickedWeight);

            assert(foundWeight != cumulativeWeights.end());

            outItem->itemId = possibleItems[std::distance(cumulativeWeights.begin(), foundWeight)];
        } else {
            outItem->itemId = ITEM_CRUDE_LONGSWORD;
        }
    } else {
        // Try to generate an artifact.
        if (isMM8) {
            // Native generator 0x45555F draws this roll at every level, before selecting an ordinary item.
            const int artifactRoll = grng->random(100);
            if (treasureLevel == ITEM_TREASURE_LEVEL_6 && artifactRoll < 5 && outItem->GenerateArtifact())
                return;
        } else if (treasureLevel == ITEM_TREASURE_LEVEL_6) {
            const bool collectionMode = mm7::mods::allArtifactsStorageEnabled(engine->gameTitle());
            if (collectionMode) {
                if (!pParty->artifactCollectionInitialized)
                    pParty->initializeCollectedArtifactsFromOwnedItems();
                std::vector<ItemId> eligibleArtifacts;
                for (ItemId itemId : allSpawnableArtifacts())
                    if (!pParty->isArtifactCollected[itemId] && !pParty->isArtifactGenerated[itemId])
                        eligibleArtifacts.push_back(itemId);
                if (!eligibleArtifacts.empty()) {
                    ItemId artifactRandomId = grng->randomSample(eligibleArtifacts);
                    if (grng->random(100) < 5) {
                        pParty->isArtifactGenerated[artifactRandomId] = true;
                        outItem->flags = 0;
                        outItem->itemId = artifactRandomId;
                        return;
                    }
                }
            } else {
                int artifactsGenerated = 0;
                ItemId artifactRandomId = grng->randomSample(allSpawnableArtifacts());
                for (ItemId i : allSpawnableArtifacts())
                    artifactsGenerated += pParty->isArtifactGenerated[i];
                bool artifactLimitReached = (engine->config->gameplay.ArtifactLimit.value() != 0 && artifactsGenerated >= engine->config->gameplay.ArtifactLimit.value());
                if ((grng->random(100) < 5) && !pParty->isArtifactGenerated[artifactRandomId] && !artifactLimitReached) {
                    pParty->isArtifactGenerated[artifactRandomId] = true;
                    outItem->flags = 0;
                    outItem->itemId = artifactRandomId;
                    return;
                }
            }
        }

        // Otherwise try to spawn any random item.
        // MM8 native 0x4555D2 compares the raw remainder against inclusive cumulative weights.
        int randomWeight = weightedChoiceThreshold(grng->random(table->itemChanceSumByTreasureLevel[treasureLevel]),
                                                   isMM8, fixedMM8Weights);
        for (ItemId itemId : allSpawnableItems()) {
            weightSum += items[itemId].uChanceByTreasureLvl[treasureLevel];
            if (weightSum >= randomWeight) {
                outItem->itemId = itemId;
                break;
            }
        }
    }
    if (outItem->isPotion() && outItem->itemId != ITEM_POTION_BOTTLE) {  // if it potion set potion spec
        outItem->potionPower = grng->randomDice(2, 4) * std::to_underlying(treasureLevel);
    }

    if (engine->gameTitle() == GameTitle::MM7 && outItem->itemId == ITEM_SPELLBOOK_DIVINE_INTERVENTION && !pParty->_questBits[QBIT_DIVINE_INTERVENTION_RETRIEVED])
        outItem->itemId = ITEM_SPELLBOOK_SUNRAY;
    if (pItemTable->items[outItem->itemId].identifyAndRepairDifficulty) {
        outItem->flags = 0;
    } else {
        outItem->flags = ITEM_IDENTIFIED;
    }

    if (!outItem->isPotion()) {
        outItem->specialEnchantment = ITEM_ENCHANTMENT_NULL;
        outItem->standardEnchantment = {};
    }
    // try get special enchantment
    switch (outItem->type()) {
        case ITEM_TYPE_SINGLE_HANDED:
        case ITEM_TYPE_TWO_HANDED:
        case ITEM_TYPE_BOW:
            // The native forced mode preserves this chance draw and the zero-chance early return.
            if (!specialEnchantmentChanceForWeapons[treasureLevel] ||
                (grng->random(100) >= specialEnchantmentChanceForWeapons[treasureLevel] && !forceMM8Enchantment))
                return;
            break;
        case ITEM_TYPE_ARMOUR:
        case ITEM_TYPE_SHIELD:
        case ITEM_TYPE_HELMET:
        case ITEM_TYPE_BELT:
        case ITEM_TYPE_CLOAK:
        case ITEM_TYPE_GAUNTLETS:
        case ITEM_TYPE_BOOTS:
        case ITEM_TYPE_RING:
        case ITEM_TYPE_AMULET: {
            if (!standardEnchantmentChanceForEquipment[treasureLevel])
                return;
            int bonusChanceRoll = grng->random(100);
            if (forceMM8Enchantment) {
                // Native 0x455721 keeps the initial draw, then samples only the enchantment outcomes.
                bonusChanceRoll = grng->random(standardEnchantmentChanceForEquipment[treasureLevel] +
                                              specialEnchantmentChanceForEquipment[treasureLevel]);
            }
            if (bonusChanceRoll < standardEnchantmentChanceForEquipment[treasureLevel]) {
                // MM8 native 0x455761 keeps the raw remainder. The later special-enchantment choice adds one.
                int enchantmentChanceSumRoll = weightedChoiceThreshold(
                    grng->random(standardEnchantmentChanceSumByItemType[outItem->type()]), isMM8, fixedMM8Weights);
                int currentEnchantmentChancesSum = 0;
                if (isMM8) {
                    // Native 0x455775 selects the first attribute even when the remainder and its weight are zero.
                    for (Attribute attr : allEnchantableAttributes()) {
                        currentEnchantmentChancesSum += standardEnchantments[attr].chanceByItemType[outItem->type()];
                        outItem->standardEnchantment = attr;
                        if (currentEnchantmentChancesSum >= enchantmentChanceSumRoll)
                            break;
                    }
                } else {
                    for (Attribute attr : allEnchantableAttributes()) {
                        if (currentEnchantmentChancesSum >= enchantmentChanceSumRoll)
                            break;

                        currentEnchantmentChancesSum += standardEnchantments[attr].chanceByItemType[outItem->type()];
                        outItem->standardEnchantment = attr;
                    }
                }
                assert(outItem->standardEnchantment);

                outItem->standardEnchantmentStrength = grng->randomSample(standardEnchantmentRangeByTreasureLevel[treasureLevel]);
                Attribute standardEnchantmentAttributeSkill = *outItem->standardEnchantment;
                if (standardEnchantmentAttributeSkill == ATTRIBUTE_SKILL_ARMSMASTER ||
                    standardEnchantmentAttributeSkill == ATTRIBUTE_SKILL_DODGE ||
                    standardEnchantmentAttributeSkill == ATTRIBUTE_SKILL_UNARMED) {
                    outItem->standardEnchantmentStrength /= 2;
                }
                // if enchantment generated, it needs to actually have an effect
                if (outItem->standardEnchantmentStrength <= 0) {
                    outItem->standardEnchantmentStrength = 1;
                }
                return;
            } else if (bonusChanceRoll >= standardEnchantmentChanceForEquipment[treasureLevel] + specialEnchantmentChanceForEquipment[treasureLevel]) {
                return;
            }
        }
            break;
        case ITEM_TYPE_WAND:
            outItem->numCharges = grng->random(6) + outItem->GetDamageMod() + 1;
            outItem->maxCharges = engine && engine->gameTitle() == GameTitle::MM8
                ? static_cast<uint8_t>(outItem->numCharges) : outItem->numCharges;
            return;
        default:
            return;
    }

    cumulativeWeights.clear();
    weightSum = 0;
    for (ItemEnchantment ench : specialEnchantments.indices()) {
        // Native 0x455E00 limits random generation to the first 71 of 72 loaded definitions.
        if (engine->gameTitle() == GameTitle::MM8 && std::to_underlying(ench) > 71)
            continue;
        int tr_lv = specialEnchantments[ench].enchantmentLevel;

        // tr_lv  0 = treasure level 3/4
        // tr_lv  1 = treasure level 3/4/5
        // tr_lv  2 = treasure level 4/5
        // tr_lv  3 = treasure level 5/6

        if ((treasureLevel == ITEM_TREASURE_LEVEL_3) && (tr_lv == 1 || tr_lv == 0) ||
            (treasureLevel == ITEM_TREASURE_LEVEL_4) && (tr_lv == 2 || tr_lv == 1 || tr_lv == 0) ||
            (treasureLevel == ITEM_TREASURE_LEVEL_5) && (tr_lv == 3 || tr_lv == 2 || tr_lv == 1) ||
            (treasureLevel == ITEM_TREASURE_LEVEL_6) && (tr_lv == 3)) {
            int spc = specialEnchantments[ench].chanceByItemType[outItem->type()];
            if (spc) {
                weightSum += spc;
                possibleEnchantments.push_back(ench);
                cumulativeWeights.push_back(weightSum);
            }
        }
    }

    int pickedWeight = grng->random(weightSum) + 1;
    auto foundWeight = std::lower_bound(cumulativeWeights.begin(), cumulativeWeights.end(), pickedWeight);
    assert(foundWeight != cumulativeWeights.end());
    outItem->specialEnchantment = possibleEnchantments[std::distance(cumulativeWeights.begin(), foundWeight)];
}

static void generateFinalizedMM8Item(ItemTable *table, ItemTreasureLevel treasureLevel, RandomItemType treasureType,
                                     Item *outItem, bool forceEnchantment) {
    // Native generator 0x4552CA zeroes 36 output bytes. Stage every early return before one final publication.
    Item staged;
    generateItemFields(table, treasureLevel, treasureType, &staged, forceEnchantment);
    const MM8ItemFieldContext definition = mm8::liveItemDefinition(staged.itemId);
    if (staged.mm8RawRecord) // Artifact overlay already owns a seed derived from this generator's default NULL.
        staged.mm8RawRecord = captureMM8ItemFields(staged, definition);
    else
        createMM8GeneratedItem(staged, definition, &staged);
    *outItem = std::move(staged);
}

void ItemTable::generateItem(ItemTreasureLevel treasureLevel, RandomItemType treasureType, Item *outItem) {
    assert(outItem);
    if (!engine || engine->gameTitle() != GameTitle::MM8) {
        generateItemFields(this, treasureLevel, treasureType, outItem, false);
        return;
    }
    generateFinalizedMM8Item(this, treasureLevel, treasureType, outItem, false);
}

void ItemTable::generateMM8ItemWithForcedEnchantment(ItemTreasureLevel treasureLevel, RandomItemType treasureType, Item *outItem) {
    assert(outItem);
    if (!engine || engine->gameTitle() != GameTitle::MM8)
        throw Exception("Forced MM8 item generation requires the active MM8 catalogue");
    generateFinalizedMM8Item(this, treasureLevel, treasureType, outItem, true);
}
