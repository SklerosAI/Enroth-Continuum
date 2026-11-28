#include "ArcomageArtifacts.h"

#include <algorithm>
#include <string>

#include "Engine/Engine.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/MapEnums.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Party.h"
#include "Engine/PartyEnums.h"
#include "Engine/Tables/ItemTable.h"

namespace arcomage {

bool isArchitectRing(GameTitle title, ItemId item) {
    return title == GameTitle::MM7 && item == ITEM_ARTIFACT_ARCHITECTS_RING;
}

bool wearsArchitectRing(const Character &character) {
    return engine->gameTitle() == GameTitle::MM7 && character.wearsItem(ITEM_ARTIFACT_ARCHITECTS_RING);
}

bool isUtilitySkill(Skill skill) {
    switch (skill) {
    case SKILL_ITEM_ID: case SKILL_MONSTER_ID: case SKILL_MERCHANT: case SKILL_REPAIR:
    case SKILL_BODYBUILDING: case SKILL_MEDITATION: case SKILL_PERCEPTION: case SKILL_TRAP_DISARM:
    case SKILL_STEALING: case SKILL_ALCHEMY: case SKILL_LEARNING:
        return true;
    default:
        return false;
    }
}

void initializeArchitectRing(ItemTable *table) {
    if (engine->gameTitle() != GameTitle::MM7)
        return;
    ItemData ring = table->items[ITEM_EMERALD_RING];
    ring.name = "The Architect's Ring";
    ring.unidentifiedName = "Engraved Emerald Ring";
    ring.iconName = std::string(architectIcon);
    ring.description = "Arcomage's emerald championship ring, engraved with a tower and arch. "
        "Adds 5 effective ranks to learned utility skills. While equipped, any class can learn and train Alchemy "
        "through Grandmaster. Normal invested ranks, prior mastery, teachers, gold and potion recipes are required. "
        "Removing it suspends Alchemy mastery above the class's normal limit, preserving earned training.";
    ring.rarity = RARITY_ARTIFACT;
    ring.baseValue = 50000;
    ring.identifyAndRepairDifficulty = 0;
    ring.uChanceByTreasureLvl.fill(0);
    table->items[ITEM_ARTIFACT_ARCHITECTS_RING] = ring;
    table->itemSizes[ITEM_ARTIFACT_ARCHITECTS_RING] = Sizei(1, 1);
}

void prepareArchitectReward(int chestId) {
    if (engine->gameTitle() != GameTitle::MM7 || engine->_currentLoadedMapId != MAP_ERATHIA ||
        !pParty->_questBits[QBIT_ARCOMAGE_QUEST_FINISHED] || pParty->architectRingClaimed)
        return;
    // Bind to the shipped, quest-locked reward event, including old saves whose gauntlets have already been taken.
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
    if (!rewardChest)
        return;
    Chest &chest = vChests[chestId];
    if (chest.inventory.find(ITEM_ARTIFACT_ARCHITECTS_RING))
        return;
    Item ring(ITEM_ARTIFACT_ARCHITECTS_RING);
    ring.SetIdentified();
    // A full chest keeps every vanilla item. Retry after the player makes room, without claiming the ring early.
    chest.inventory.tryAdd(ring);
}

} // namespace arcomage
