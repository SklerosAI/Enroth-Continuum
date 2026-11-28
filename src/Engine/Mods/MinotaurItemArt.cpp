#include "MinotaurItemArt.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Engine/Mods/ArcomageArtifacts.h"
#include "Engine/Resources/GameResourceArchive.h"
#include "Engine/Tables/ItemTable.h"

#include "Library/FileSystem/Lowercase/LowercaseFileSystem.h"
#include "Library/FileSystem/Native/NativeFileSystem.h"
#include "Library/Lod/LodReader.h"
#include "Library/LodFormats/LodFormats.h"
#include "Library/LodFormats/LodImage.h"
#include "Library/Logger/Logger.h"

#include "Utility/String/Ascii.h"
#include "Utility/String/Format.h"
#include "Utility/System/Path.h"

namespace minotaur {
namespace {

struct Models {
    std::map<ItemId, MinotaurItemArt> mapped;
    GameTitle title;
};
std::unique_ptr<Models> models;

bool equipment(const ItemData &item) {
    return !item.iconName.empty() && item.type >= ITEM_TYPE_SINGLE_HANDED && item.type <= ITEM_TYPE_WAND;
}

Skill family(Skill skill) { return skill == SKILL_CLUB ? SKILL_MACE : skill; }

bool compatible(const ItemData &source, const ItemData &native) {
    return source.type == native.type && (source.type == ITEM_TYPE_WAND || family(source.skill) == family(native.skill));
}

bool fitsWeaponPanel(const ItemData &item, const LodReader &icons) {
    if (item.type != ITEM_TYPE_SINGLE_HANDED && item.type != ITEM_TYPE_TWO_HANDED && item.type != ITEM_TYPE_WAND)
        return true;
    const LodImage image = lod::decodeImage(icons.read(item.iconName));
    int left = image.image.width();
    int top = image.image.height();
    for (int y = 0; y < image.image.height(); ++y)
        for (int x = 0; x < image.image.width(); ++x)
            if (image.image[y][x]) {
                left = std::min(left, x);
                top = std::min(top, y);
            }
    if (left == image.image.width())
        return false;
    // Preserve the native hand grip, but choose another compatible model if its silhouette enters the backpack.
    if (fittedPaperdollPoint({487 - item.paperdollAnchorOffset.x + left, 0}).x < 467)
        return false;
    if (item.type == ITEM_TYPE_SINGLE_HANDED && (item.skill == SKILL_SWORD || item.skill == SKILL_DAGGER) &&
        fittedPaperdollPoint({612 - item.paperdollAnchorOffset.y + top, 0}).x < 467)
        return false;
    return true;
}

int shape(std::string_view name) {
    const std::string lower = ascii::toLower(name);
    static constexpr std::array<std::string_view, 13> shapes = {
        "cutlass", "broad", "longsword", "scimitar", "flail", "hammer", "club", "halberd", "pike", "crossbow",
        "longbow", "shortbow", "battle axe"
    };
    for (int index = 0; index < static_cast<int>(shapes.size()); ++index)
        if (lower.find(shapes[index]) != std::string::npos)
            return index;
    return -1;
}

int score(const ItemData &source, const ItemData &native) {
    const int sourceShape = shape(source.name + " " + source.unidentifiedName + " " + source.iconName);
    const int nativeShape = shape(native.name + " " + native.unidentifiedName);
    int result = sourceShape >= 0 && sourceShape != nativeShape ? 100000 : 0;
    if (ascii::noCaseEquals(source.name, native.name))
        result -= 1000000;
    result += 100 * std::abs(source.damageDice - native.damageDice) + 20 * std::abs(source.damageRoll - native.damageRoll);
    result += 5 * std::abs(source.damageMod - native.damageMod);
    result += std::min(10000, std::abs(source.baseValue - native.baseValue) / 10);
    return result;
}

std::unique_ptr<Models> load(GameTitle title) {
    auto result = std::make_unique<Models>();
    result->title = title;
    const char *root = std::getenv("ENROTH_MINOTAUR_MM8_DATA");
    if (!root || !*root)
        return result;
    NativeFileSystem native{Path(root)};
    LowercaseFileSystem files(&native);
    GameResourceArchive text;
    text.open(files, GameTitle::MM8, GameResourceRole::TABLES_AND_EVENTS);
    LodReader icons(files.read("data/icons.lod"));
    auto table = std::make_unique<ItemTable>();
    table->LoadItems(lod::decodeMaybeCompressed(text.read("items.txt")), GameTitle::MM8);
    std::vector<ItemId> targets;
    for (ItemId id : table->items.indices())
        if (equipment(table->items[id]) && icons.exists(table->items[id].iconName) && fitsWeaponPanel(table->items[id], icons))
            targets.push_back(id);
    std::vector<ItemId> sources;
    for (ItemId id : pItemTable->items.indices()) {
        if (title == GameTitle::MM6 && static_cast<int>(id) > 581)
            continue;
        if (title == GameTitle::MM7 && id == ITEM_QUEST_WETSUIT)
            continue; // MM7's underwater suit has its own body renderer.
        if (equipment(pItemTable->items[id]) && !arcomage::isChampionshipRing(title, id))
            sources.push_back(id);
    }
    // Allocate unique models first, independently for each campaign. The source identities never change.
    std::stable_sort(sources.begin(), sources.end(), [](ItemId a, ItemId b) {
        return pItemTable->items[a].rarity > pItemTable->items[b].rarity;
    });
    std::set<ItemId> used;
    std::set<std::string> uniqueModels;
    for (ItemId sourceId : sources) {
        const ItemData &source = pItemTable->items[sourceId];
        const bool unique = source.rarity != RARITY_COMMON;
        ItemId chosen = ITEM_NULL;
        int best = 2147483647;
        for (ItemId id : targets) {
            const ItemData &candidate = table->items[id];
            if (!compatible(source, candidate) || (unique ? candidate.rarity == RARITY_COMMON : candidate.rarity != RARITY_COMMON) || used.contains(id))
                continue;
            const int distance = score(source, candidate) + (!unique && candidate.rarity != RARITY_COMMON ? 10000000 : 0);
            if (distance < best) {
                best = distance;
                chosen = id;
            }
        }
        if (chosen == ITEM_NULL) {
            // MM8 has fewer unique models in several families. Reuse a compatible shape with a dedicated skin.
            for (int pass = 0; pass < (unique ? 2 : 1) && chosen == ITEM_NULL; ++pass) {
                for (ItemId id : targets) {
                    const ItemData &candidate = table->items[id];
                    if (!compatible(source, candidate) ||
                        (unique && pass == 0 ? candidate.rarity == RARITY_COMMON : candidate.rarity != RARITY_COMMON))
                        continue;
                    const int distance = score(source, candidate);
                    if (distance < best) {
                        best = distance;
                        chosen = id;
                    }
                }
            }
        }
        if (chosen == ITEM_NULL)
            continue;
        used.insert(chosen);
        const ItemData &chosenData = table->items[chosen];
        MinotaurItemArt art;
        art.nativeItemId = chosen;
        art.type = chosenData.type;
        art.skill = source.type == ITEM_TYPE_WAND ? source.skill : family(chosenData.skill);
        art.iconName = "mm8-minotaur/" + chosenData.iconName;
        art.paperdollAnchorOffset = chosenData.paperdollAnchorOffset;
        art.nativeArtifact = chosenData.rarity != RARITY_COMMON;
        art.unique = unique;
        const bool sharesOrdinaryModel = std::ranges::any_of(targets, [&](ItemId id) {
            return table->items[id].rarity == RARITY_COMMON && ascii::noCaseEquals(table->items[id].iconName, chosenData.iconName);
        });
        if (unique && (!art.nativeArtifact || sharesOrdinaryModel || !uniqueModels.insert(chosenData.iconName).second)) {
            art.paletteVariant = (title == GameTitle::MM6 ? 1000 : 2000) + static_cast<int>(sourceId);
            art.iconName = fmt::format("mm8-minotaur-skin/{}/{}", art.paletteVariant, chosenData.iconName);
        }
        // Native MM8 fitted positions from the pinned public MMExtension PaperDol.txt table.
        if (source.type == ITEM_TYPE_ARMOUR) {
            static constexpr std::array<Pointi, 18> positions = {{{44, 108}, {45, 111}, {40, 101}, {29, 107}, {38, 103},
                {46, 111}, {45, 116}, {46, 107}, {36, 100}, {28, 105}, {41, 115}, {39, 109}, {34, 109},
                {39, 96}, {39, 100}, {27, 100}, {36, 103}, {32, 107}}};
            static constexpr std::array<int, 18> images = {84, 85, 86, 87, 88, 89, 90, 91, 92, 93, 94, 95, 96, 97, 98, 251, 252, 253};
            for (int index = 0; index < static_cast<int>(images.size()); ++index) {
                if (ascii::noCaseEquals(chosenData.iconName, fmt::format("item{:03}", images[index]))) {
                    art.fittedIndex = index;
                    art.bodyOffset = positions[index];
                    art.bodyImage = art.iconName + "v3";
                    break;
                }
            }
            if (art.bodyImage.empty() || !icons.exists(chosenData.iconName + "v3"))
                continue;
        }
        if (source.type == ITEM_TYPE_BELT) {
            static constexpr std::array<Pointi, 5> positions = {{{55, 194}, {57, 194}, {54, 193}, {58, 190}, {58, 198}}};
            for (int index = 0; index < 5; ++index) {
                if (ascii::noCaseEquals(chosenData.iconName, fmt::format("item{}", 117 + index))) {
                    art.fittedIndex = index;
                    art.bodyOffset = positions[index];
                    art.bodyImage = art.iconName + "v1";
                    break;
                }
            }
        }
        if (source.type == ITEM_TYPE_CLOAK) {
            static constexpr std::array<Pointi, 6> back = {{{40, 120}, {40, 119}, {40, 115}, {40, 119}, {40, 123}, {40, 120}}};
            static constexpr std::array<Pointi, 6> collar = {{{68, 120}, {64, 116}, {65, 113}, {65, 114}, {48, 104}, {68, 105}}};
            static constexpr std::array<int, 6> images = {122, 123, 124, 125, 126, 260};
            for (int index = 0; index < 6; ++index) {
                if (ascii::noCaseEquals(chosenData.iconName, fmt::format("item{}", images[index]))) {
                    art.fittedIndex = index;
                    art.bodyOffset = back[index];
                    art.collarOffset = collar[index];
                    art.backImage = art.iconName + "v1a";
                    art.collarImage = art.iconName + "v1b";
                    if (index == 4)
                        art.collarExtraImage = art.iconName + "v1c";
                    break;
                }
            }
        }
        result->mapped.emplace(sourceId, std::move(art));
    }
    return result;
}

} // namespace

Sizei fittedPaperdollSize(Sizei size) {
    return {(size.w * 4 + 4) / 5, (size.h * 4 + 4) / 5};
}

Pointi fittedPaperdollPoint(Pointi point) {
    return {558 + static_cast<int>(std::lround((point.x - 558) * 0.8)),
            180 + static_cast<int>(std::lround((point.y - 180) * 0.8))};
}

std::optional<MinotaurItemArt> itemArt(GameTitle title, ItemId sourceItem) {
    if (title != GameTitle::MM6 && title != GameTitle::MM7)
        return std::nullopt;
    if (!models || models->title != title) {
        try {
            models = load(title);
        } catch (const std::exception &error) {
            MM_WARNING("Optional MM8 equipment models unavailable: {}", error.what());
            models = std::make_unique<Models>();
            models->title = title;
        }
    }
    const auto found = models->mapped.find(sourceItem);
    return found == models->mapped.end() ? std::nullopt : std::optional(found->second);
}

void resetItemArt() { models.reset(); }

} // namespace minotaur
