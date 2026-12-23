#include "ArcomageArtifacts.h"

#include <algorithm>
#include <array>
#include <string>
#include <utility>

#include "Engine/Engine.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/MapEnums.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Party.h"
#include "Engine/PartyEnums.h"
#include "Engine/Snapshots/EntitySnapshots.h"
#include "Engine/Tables/ItemTable.h"

#include "Utility/Exception.h"
#include "Utility/String/Ascii.h"

#include "Utility/AcceptanceRed.h"

namespace arcomage {

namespace {

ItemId ringId(GameTitle title, int kind) {
    // Rows preserve each native championship identity; the other columns reserve compatible foreign identities.
    static constexpr int ids[3][3] = {{299, 399, 581}, {798, 799, 797}, {797, 798, 799}};
    int row = title == GameTitle::MM6 ? 0 : title == GameTitle::MM7 ? 1 : 2;
    return static_cast<ItemId>(ids[row][kind]);
}

bool supportsSkill(GameTitle title, Skill skill) {
    if (title == GameTitle::MM6)
        return (skill >= SKILL_STAFF && skill <= SKILL_TRAP_DISARM) || skill == SKILL_LEARNING;
    if (title == GameTitle::MM8)
        return mm8::nativeSkill(skill).has_value();
    return skill >= SKILL_FIRST_VISIBLE && skill <= SKILL_LAST_VISIBLE &&
        skill != SKILL_DIPLOMACY && skill != SKILL_THIEVERY;
}

bool isMartialSkill(Skill skill) {
    return (skill >= SKILL_STAFF && skill <= SKILL_PLATE) || skill == SKILL_DODGE ||
        skill == SKILL_UNARMED || skill == SKILL_ARMSMASTER || skill == SKILL_BODYBUILDING;
}

} // namespace

bool isMagisterRing(GameTitle title, ItemId item) { return item == ringId(title, 0); }
bool isArchitectRing(GameTitle title, ItemId item) { return item == ringId(title, 1); }
bool isWarlordRing(GameTitle title, ItemId item) { return item == ringId(title, 2); }
bool isChampionshipRing(GameTitle title, ItemId item) {
    return isMagisterRing(title, item) || isArchitectRing(title, item) || isWarlordRing(title, item);
}

bool wearsArchitectRing(const Character &character) {
    return character.wearsItem(ringId(engine->gameTitle(), 1));
}

bool isUtilitySkill(Skill skill) {
    switch (skill) {
    case SKILL_ITEM_ID: case SKILL_MONSTER_ID: case SKILL_MERCHANT: case SKILL_REPAIR:
    case SKILL_BODYBUILDING: case SKILL_MEDITATION: case SKILL_PERCEPTION: case SKILL_TRAP_DISARM:
    case SKILL_STEALING: case SKILL_ALCHEMY: case SKILL_LEARNING: case SKILL_DIPLOMACY: case SKILL_THIEVERY:
        return true;
    default:
        return false;
    }
}

CombinedSkillValue applySkillEffects(const Character &character, Skill skill, CombinedSkillValue natural) {
    const GameTitle title = engine->gameTitle();
    if (!supportsSkill(title, skill))
        return natural;
    // wearsItem ignores broken items and searches only the equipped inventory.
    const bool magister = character.wearsItem(ringId(title, 0));
    const bool architect = character.wearsItem(ringId(title, 1));
    const bool warlord = character.wearsItem(ringId(title, 2));
    const bool fullSet = magister && architect && warlord;
    const bool special = (magister && skill == SKILL_MEDITATION) ||
        (architect && skill == SKILL_ALCHEMY) || (warlord && skill == SKILL_ARMSMASTER);
    int level = natural.level();
    Mastery mastery = natural.mastery();
    if (special) {
        level = std::max(level, 10);
        const Mastery granted = title == GameTitle::MM6 || (skill == SKILL_MEDITATION && !fullSet) ?
            MASTERY_MASTER : MASTERY_GRANDMASTER;
        mastery = std::max(mastery, granted);
    }
    const bool category = fullSet || (magister && skill >= SKILL_FIRE && skill <= SKILL_DARK) ||
        (architect && isUtilitySkill(skill)) || (warlord && isMartialSkill(skill));
    // A union, not one bonus per ring. Special skills are the only unlearned skills the artifacts can grant.
    if (category && (character.getSkillValue(skill) || special))
        level = std::max(level, std::min(level + 5, 60));
    if (title == GameTitle::MM8 && level > 0 && mastery == MASTERY_NONE)
        mastery = std::max(MASTERY_NOVICE, character.getSkillValue(skill).mastery());
    if (title == GameTitle::MM6)
        mastery = std::min(mastery, MASTERY_MASTER);
    return CombinedSkillValue(level, mastery);
}

void initializeArtifacts(ItemTable *table, GameTitle title) {
    const std::array<std::string_view, 3> icons = {magisterIcon, architectIcon, warlordIcon};
    for (int kind = 0; kind < 3; ++kind) {
        const ItemData &row = table->items[ringId(title, kind)];
        const bool placeholder = row.baseValue == 0 && (row.iconName.empty() || ascii::noCaseEquals(row.iconName, "null"));
        if (!placeholder && !(acceptanceRed("arcomage-row") && row.iconName == icons[kind]))
            throw Exception("Item row {} is not the empty row the game ships there, so the Arcomage championship rings "
                            "can't be added. Move the modded item in that row to another row.",
                            std::to_underlying(ringId(title, kind)));
    }

    ItemData original;
    for (ItemId id : table->items.indices()) {
        if (table->items[id].type == ITEM_TYPE_RING && !isChampionshipRing(title, id)) {
            original = table->items[id];
            break;
        }
    }
    const std::array<std::string_view, 3> names = {"The Magister's Ring", "The Architect's Ring", "The Warlord's Ring"};
    const std::array<std::string_view, 3> unidentified = {"Engraved Sapphire Ring", "Engraved Emerald Ring", "Engraved Ruby Ring"};
    const std::array<std::string_view, 3> descriptions = {
        "Sapphire Arcomage championship ring. Adds 5 effective ranks to learned magic skills. "
        "Grants at least rank 10 Master Meditation while equipped.",
        "Emerald Arcomage championship ring. Adds 5 effective ranks to learned utility skills. "
        "Grants at least rank 10 Grandmaster Alchemy before its utility bonus, even if unlearned.",
        "Ruby Arcomage championship ring. Adds 5 effective ranks to learned weapon, armor and martial skills. "
        "Grants at least rank 10 Grandmaster Armsmaster before its martial bonus, even if unlearned."
    };
    for (int kind = 0; kind < 3; ++kind) {
        ItemData ring = original;
        ring.name = names[kind];
        ring.unidentifiedName = unidentified[kind];
        ring.iconName = icons[kind];
        ring.description = std::string(descriptions[kind]) +
            " Wearing all three grants Grandmaster Meditation, Alchemy and Armsmaster, plus 5 ranks once to all learned skills. "
            "MM6 has a Master ceiling and only its native skills apply. Effects never change trained skills or class restrictions.";
        ring.rarity = RARITY_ARTIFACT;
        ring.baseValue = 50000;
        ring.identifyAndRepairDifficulty = 0;
        ring.uChanceByTreasureLvl.fill(0);
        table->items[ringId(title, kind)] = ring;
        table->itemSizes[ringId(title, kind)] = Sizei(1, 1);
    }
}

/**
 * @param chestId                       Chest of the loaded Erathia map.
 * @return                              Whether an OpenChest of the chest shares its event with the check of Gina's
 *                                      completed Arcomage quest.
 */
static bool isArchitectRewardChest(int chestId) {
    bool rewardChest = false;
    for (const EventTrigger &trigger : engine->_localEventMap.enumerateTriggers(EVENT_OpenChest)) {
        const auto &event = engine->_localEventMap.function(trigger.eventId);
        if (engine->_localEventMap.instruction(trigger.eventId, trigger.eventStep).data.chest_id != chestId)
            continue;
        rewardChest |= std::ranges::any_of(event, [](const EvtInstruction &instruction) {
            return instruction.opcode == EVENT_Compare && instruction.data.variable_descr.type == VAR_QBits_QuestsDone &&
                   instruction.data.variable_descr.value == static_cast<int>(QBIT_ARCOMAGE_QUEST_FINISHED);
        });
    }
    return rewardChest;
}

void prepareArchitectReward(int chestId) {
    if (engine->gameTitle() != GameTitle::MM7 || engine->_currentLoadedMapId != MAP_ERATHIA ||
        !pParty->_questBits[QBIT_ARCOMAGE_QUEST_FINISHED] || pParty->architectRingClaimed)
        return;
    // Bind to the shipped, quest-locked reward event, including old saves whose gauntlets have already been taken.
    if (!isArchitectRewardChest(chestId))
        return;
    Chest &chest = vChests[chestId];
    if (chest.inventory.find(ITEM_ARTIFACT_ARCHITECTS_RING))
        return;
    Item ring(ITEM_ARTIFACT_ARCHITECTS_RING);
    ring.SetIdentified();
    // A full chest keeps every vanilla item. Retry after the player makes room, without claiming the ring early.
    chest.inventory.tryAdd(ring);
}

std::optional<StoredArchitectRing> storedArchitectRing(std::span<const Chest_MM7> chests) {
    if (engine->gameTitle() != GameTitle::MM7 || engine->_currentLoadedMapId != MAP_ERATHIA || !pParty->architectRingClaimed)
        return std::nullopt;
    for (int chestId = 0; chestId < static_cast<int>(chests.size()); ++chestId) {
        if (!isArchitectRewardChest(chestId))
            continue;
        for (const Item_MM7 &record : chests[chestId].items) {
            if (record.itemId != std::to_underlying(ITEM_ARTIFACT_ARCHITECTS_RING))
                continue;
            StoredArchitectRing result;
            result.chestId = chestId;
            reconstruct(record, &result.ring);
            return result;
        }
    }
    return std::nullopt;
}

void restoreStoredArchitectRing(const StoredArchitectRing &stored) {
    ChestInventory &inventory = vChests[stored.chestId].inventory;
    if (!inventory.tryAdd(stored.ring) && !inventory.tryStash(stored.ring))
        throw Exception("The refilled Erathia reward chest has no record left for the Architect's Ring");
}

} // namespace arcomage
