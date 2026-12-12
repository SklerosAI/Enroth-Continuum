#pragma once

#include <string>

#include "Engine/Data/SpecialEnchantmentData.h"
#include "Engine/Data/StandardEnchantmentData.h"
#include "Engine/Data/ItemData.h"
#include "Engine/GameTitle.h"
#include "Engine/Mods/MM8PrivateMods.h"
#include "Engine/Tables/MM6PotionCombinations.h"
#include "Engine/Objects/Item.h"

#include "Library/Geometry/Size.h"

#include "Utility/IndexedArray.h"
#include "Utility/Segment.h"

class ResourceManager;
class Blob;

/** Highest item id any title's `items.txt` numbers. MM6 and MM7 stop at `ITEM_LAST_VALID`. */
inline constexpr ItemId ITEM_LAST_TABLE_ROW = static_cast<ItemId>(802);

struct ItemTable {
    void Initialize(ResourceManager *resourceManager, GameTitle title);
    void InitializeMm6(ResourceManager *resourceManager);

    /**
     * Reads the MM6 item templates and the enchantment and treasure tables. Unlike `InitializeMm6`, it doesn't load
     * the potion combinations or the item sizes.
     *
     * @param standard                  Contents of `stditems.txt`.
     * @param special                   Contents of `spcitems.txt`.
     * @param templates                 Contents of `items.txt`.
     * @param random                    Contents of `rnditems.txt`.
     */
    void loadMm6Tables(const Blob &standard, const Blob &special, const Blob &templates, const Blob &random);

    /**
     * Reads the MM7 or MM8 item templates and the potion, enchantment and treasure tables. Unlike `Initialize`, it
     * doesn't load the item sizes or apply the fixups keyed on MM7 items.
     *
     * @param title                     `GameTitle::MM7` or `GameTitle::MM8`.
     * @param potions                   Contents of `potion.txt`.
     * @param potionNotes               Contents of `potnotes.txt`.
     * @param standard                  Contents of `stditems.txt`.
     * @param special                   Contents of `spcitems.txt`.
     * @param templates                 Contents of `items.txt`.
     * @param random                    Contents of `rnditems.txt`.
     */
    void loadTables(GameTitle title, const Blob &potions, const Blob &potionNotes, const Blob &standard,
                    const Blob &special, const Blob &templates, const Blob &random);

    void LoadStandardEnchantments(const Blob &stditems);
    void LoadSpecialEnchantments(const Blob &spcitems);
    void LoadItems(const Blob &items, GameTitle title);
    void LoadRandomItems(const Blob &rnditems, GameTitle title);
    void LoadPotions(const Blob &potions);
    void LoadPotionNotes(const Blob &notes);
    void LoadItemSizes();
    /** Applies optional local MM7 armor template values after the original item table is loaded. */
    void ApplyPrivateArmorOverrides();
    int privateArmorOverrideCount() const { return _privateArmorOverrideCount; }
    mm8::mods::PrivateModReport mm8PrivateArmorReport() const { return _mm8PrivateArmorReport; }

    /**
     * @offset 0x456620
     */
    void generateItem(ItemTreasureLevel treasureLevel, RandomItemType uTreasureType, Item *pItem);

    /**
     * Uses MM8's native fourth-argument enchantment mode for specific initial item producers. Native zero-chance
     * branches still return plain items. Shares ordinary MM8 generation's complete 36-byte item publication.
     *
     * @param treasureLevel             Random treasure level.
     * @param treasureType              Requested random item family.
     * @param[out] outItem              Destination, published after native field finalization.
     * @throws Exception                If the active title is not MM8.
     */
    void generateMM8ItemWithForcedEnchantment(ItemTreasureLevel treasureLevel, RandomItemType treasureType, Item *outItem);

    /** Item data for all items in the game. */
    IndexedArray<ItemData, ITEM_FIRST_VALID, ITEM_LAST_TABLE_ROW> items;

    /** Item sizes in inventory slots for all items in the game. */
    IndexedArray<Sizei, ITEM_FIRST_VALID, ITEM_LAST_TABLE_ROW> itemSizes;

    /** Data for standard item enchantments. */
    IndexedArray<StandardEnchantmentData, ATTRIBUTE_FIRST_ENCHANTABLE, ATTRIBUTE_LAST_ENCHANTABLE> standardEnchantments;

    /** Data for special item enchantments. */
    IndexedArray<SpecialEnchantmentData, ITEM_ENCHANTMENT_FIRST_VALID, ITEM_ENCHANTMENT_LAST_VALID> specialEnchantments;

    char field_9FC4[5000];
    char field_B348[5000];
    char field_C6D0[5000];
    char field_DA58[5000];
    char field_EDE0[384];

    // TODO(captainurist): do a proper struct here
    /** Mapping `potion1 x potion2 => potion3`. Alchemy recipes, basically.
     *
     * `ITEM_NULL` means "can't mix even if you try", and is set for cases when `potion1 == potion2`. Item ids in
     * `[1, 4]` denote damage level from mixing. */
    IndexedArray<IndexedArray<ItemId, ITEM_FIRST_REAL_POTION, ITEM_LAST_REAL_POTION>, ITEM_FIRST_REAL_POTION, ITEM_LAST_REAL_POTION> potionCombination;

    /** MM6 useitems.txt outcomes. Opaque markers have no implemented effect. */
    mm6::PotionCombinations mm6PotionCombinations;

    /** Index of autonote bit (`Party::_autonoteBits`) for the potion recipe.
     *
     * Can be zero for valid potion combination when resulting potion is of lower grade than it's components, e.g.
     * Cure Paralysis (white) + Cure Wounds (red) = Cure Wounds (red). */
    IndexedArray<IndexedArray<uint16_t, ITEM_FIRST_REAL_POTION, ITEM_LAST_REAL_POTION>, ITEM_FIRST_REAL_POTION, ITEM_LAST_REAL_POTION> potionNotes;

    /** Items have a per-treasure level chances to be randomly generated. This array is a per-treasure level sum of
     * these chances for all items. Effectively used for weighted random sampling in item generation. */
    IndexedArray<unsigned int, ITEM_TREASURE_LEVEL_FIRST_RANDOM, ITEM_TREASURE_LEVEL_LAST_RANDOM> itemChanceSumByTreasureLevel;

    /** Chance to get a standard enchantment on a non-weapon item, by treasure level. Number in `[0, 100]`. */
    IndexedArray<unsigned int, ITEM_TREASURE_LEVEL_FIRST_RANDOM, ITEM_TREASURE_LEVEL_LAST_RANDOM> standardEnchantmentChanceForEquipment;

    /** Chance to get an attribute enchantment OR a special enchantment on a non-weapon item, by treasure level.
     * Number in `[0, 100]`. This basically a cumulative chance to get some enchantment. */
    IndexedArray<unsigned int, ITEM_TREASURE_LEVEL_FIRST_RANDOM, ITEM_TREASURE_LEVEL_LAST_RANDOM> specialEnchantmentChanceForEquipment;

    /** Chance to get a special enchantment on a weapon, by treasure level. Number in `[0, 100]`. */
    IndexedArray<unsigned int, ITEM_TREASURE_LEVEL_FIRST_RANDOM, ITEM_TREASURE_LEVEL_LAST_RANDOM> specialEnchantmentChanceForWeapons;

    /** Standard enchantments have a per-item type chance to be randomly generated. This array is a per-item type
     * sum of these chances for all standard enchantments. Effectively used for weighted random sampling in standard
     * enchantment generation. */
    IndexedArray<unsigned int, ITEM_TYPE_FIRST_NORMAL_ENCHANTABLE, ITEM_TYPE_LAST_NORMAL_ENCHANTABLE> standardEnchantmentChanceSumByItemType;

    /** Ranges of standard enchantment strength by item treasure level. */
    IndexedArray<Segment<int>, ITEM_TREASURE_LEVEL_FIRST_RANDOM, ITEM_TREASURE_LEVEL_LAST_RANDOM> standardEnchantmentRangeByTreasureLevel;

 private:
    int _privateArmorOverrideCount = 0;
    mm8::mods::PrivateModReport _mm8PrivateArmorReport;
};

extern ItemTable *pItemTable;
