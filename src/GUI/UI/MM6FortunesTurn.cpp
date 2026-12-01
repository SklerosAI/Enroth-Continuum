#include "GUI/UI/MM6FortunesTurn.h"

#include <utility>

#include "Engine/Engine.h"
#include "Engine/Evt/MM6GiveItemEvent.h"
#include "Engine/MM6/MM6ArtifactCollection.h"
#include "Engine/MM6/MM6ChestTitleState.h"
#include "Engine/MM6/MM6ItemGenerator.h"
#include "Engine/Mods/PrivateMods.h"
#include "Engine/Random/Random.h"
#include "Engine/Party.h"
#include "Engine/Tables/ItemTable.h"


namespace mm6 {

bool fortunesTurnOn() {
    return engine && mods::monsterLootRerollEnabled(engine->gameTitle()) &&
           engine->config->gameplay.MM6MonsterLootRerollInGame.value();
}

MonsterLootOffer rollCorpseFortune(const Actor &actor) {
    MonsterLootOffer offer;
    offer.gold = grng->randomDice(actor.monsterInfo.goldDiceRolls, actor.monsterInfo.goldDiceSides);
    if (grng->random(100) < actor.monsterInfo.treasureDropChance && actor.monsterInfo.treasureLevel != ITEM_TREASURE_LEVEL_INVALID)
        offer.item = rollFortuneItem(actor.monsterInfo.treasureLevel, actor.monsterInfo.treasureType);
    return offer;
}

Item rollFortuneItem(ItemTreasureLevel level, RandomItemType type) {
    const ItemKindRoll kindRoll = engine->config->gameplay.FixItemGeneration.value() ? ITEM_KIND_ROLL_FIXED : ITEM_KIND_ROLL_VANILLA;
    const StagedTitleItem staged = stageTitleItem(chestTitleState(), *pItemTable, level, type, kindRoll, collectedArtifactExclusion());
    chestTitleState().lcgState = staged.nextState.lcgState;
    return staged.item;
}

void claimFortuneItem(ItemId itemId) {
    const int id = std::to_underlying(itemId);
    if (id >= 400 && id <= 429)
        chestTitleState().generatedArtifactFlags[id - 400] = 1;
}

void takeFortuneItem(const Item &item) {
    takeFortuneItem(item, pParty->hasActiveCharacter() ? pParty->activeCharacterIndex() : -1);
}

void takeFortuneItem(const Item &item, int activeIndex) {
    holdEventItem(item, activeIndex);
    claimFortuneItem(item.itemId);
}

} // namespace mm6
