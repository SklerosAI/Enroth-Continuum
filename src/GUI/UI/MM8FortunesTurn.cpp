#include "MM8FortunesTurn.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <map>
#include <optional>
#include <string_view>
#include <vector>
#include <cstdint>
#include <string>
#include <utility>

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/EvtContext.h"
#include "Engine/Evt/EvtInstruction.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/MM8/MM8ArtifactCollection.h"
#include "Engine/MM8/MM8Currency.h"
#include "Engine/Mods/PrivateMods.h"
#include "Engine/Objects/RefillArtifacts.h"
#include "Engine/Party.h"
#include "Engine/Random/Random.h"
#include "Engine/Snapshots/MM8InventorySnapshot.h"
#include "Engine/Snapshots/MM8ItemSnapshot.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"
#include "GUI/UI/UIMonsterLoot.h"
#include "GUI/UI/UIStatusBar.h"
#include "Utility/Exception.h"
#include "Utility/ScopeGuard.h"
#include "Utility/String/Ascii.h"
#include "Utility/String/Split.h"

namespace mm8 {
namespace {
struct OfferIdentity {
    int generation;
    std::string group;
};

template<class T>
bool canonicalNumber(std::string_view text, T *value) {
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), *value);
    return error == std::errc() && end == text.data() + text.size() && std::to_string(*value) == text;
}

std::optional<OfferIdentity> offerIdentity(const std::string &key, const FortuneOffer &receipt) {
    const std::vector<std::string_view> parts = split(key).by(':');
    if (parts.size() < 4 || parts[0] != receipt.mapName)
        return std::nullopt;
    int generation = 0;
    if (!canonicalNumber(parts[2], &generation) || generation < 0)
        return std::nullopt;
    if (receipt.kind == FortuneSource::Corpse) {
        uint32_t actor = 0;
        if (parts.size() != 4 || parts[1] != "corpse" || !canonicalNumber(parts[3], &actor) || actor > Pid::ID_MAX ||
            receipt.objectPid != Pid::actor(actor).packed() || receipt.event || receipt.instruction || receipt.transaction)
            return std::nullopt;
        return OfferIdentity{generation, {}};
    }
    uint32_t source = 0, object = 0, event = 0, instruction = 0, transaction = 0;
    if (parts.size() != 8 || parts[1] != "event" || !canonicalNumber(parts[3], &source) || source > 1 ||
        !canonicalNumber(parts[4], &object) || object > UINT16_MAX || !canonicalNumber(parts[5], &event) || !event || event > UINT16_MAX ||
        !canonicalNumber(parts[6], &instruction) || instruction > UINT8_MAX || !canonicalNumber(parts[7], &transaction) ||
        object != receipt.objectPid || event != receipt.event || instruction != receipt.instruction || transaction != receipt.transaction ||
        receipt.kind < FortuneSource::ClickedRandom || receipt.kind > FortuneSource::PaidService)
        return std::nullopt;
    return OfferIdentity{generation, key.substr(0, key.rfind(':')) + ":kind:" + std::to_string(std::to_underlying(receipt.kind))};
}

uint32_t nextTransaction(const std::string &prefix) {
    uint32_t result = 0;
    for (const auto &[key, receipt] : pParty->mm8Fortune.offers) {
        if (!key.starts_with(prefix) || !offerIdentity(key, receipt))
            continue;
        if (receipt.transaction == UINT32_MAX)
            throw Exception("MM8 Fortune source transaction counter is exhausted");
        result = std::max(result, receipt.transaction + 1);
    }
    // Opaque rows reserve their key, but acquire no authority to resume a native event or set its serial.
    while (pParty->mm8Fortune.offers.contains(prefix + std::to_string(result))) {
        if (result == UINT32_MAX)
            throw Exception("MM8 Fortune source transaction keys are exhausted");
        ++result;
    }
    return result;
}

std::string currentMap() {
    if (!engine || engine->gameTitle() != GameTitle::MM8 || engine->_currentLoadedMapId == MAP_INVALID)
        throw Exception("MM8 Fortune needs a current native map");
    return ascii::toLower(pMapTable->pInfos[engine->_currentLoadedMapId].fileName);
}

int loadedGeneration() {
    return uCurrentlyLoadedLevelType == LEVEL_INDOOR ? pIndoor->dlv.respawnCount : pOutdoor->ddm.respawnCount;
}

std::string eventPrefix(const EvtContext &context, int generation) {
    return fmt::format("{}:event:{}:{}:{}:{}:", currentMap(), generation, std::to_underlying(context.source), context.objectPid.packed(), context.eventId);
}

/**
 * A decoration's ChangeEvent moves it on to another global event, as an emptied trash heap moves from 282 to 284. An
 * offer left pending at such a decoration belongs to the decoration, whichever event it now runs.
 *
 * @param context                       Event a click is about to run.
 * @param generation                    Refill count of the offers to match.
 * @return                              Key prefix of the pending offers that click reopens.
 */
std::string resumePrefix(const EvtContext &context, int generation) {
    if (context.source == EVT_SOURCE_GLOBAL && context.objectPid.type() == OBJECT_Decoration)
        return fmt::format("{}:event:{}:{}:{}:", currentMap(), generation, std::to_underlying(context.source), context.objectPid.packed());
    return eventPrefix(context, generation);
}

/**
 * A pending paid offer already holds the ore or gem the player handed in, so it stays claimable after its map refills.
 *
 * @param receipt                       Receipt to check.
 * @return                              Whether `receipt` outlives a refill of its map.
 */
bool survivesRefill(const FortuneOffer &receipt) {
    return receipt.kind == FortuneSource::PaidService && !receipt.consumed;
}

MM8ItemRecord snapshot(const Item &item) {
    return item.itemId == ITEM_NULL ? captureMM8DefaultNullItem(item) : captureMM8ItemFields(item, liveItemDefinition(item.itemId));
}

Item restore(const MM8ItemRecord &record) {
    Item result;
    const auto id = static_cast<ItemId>(record.rawDword(MM8ItemDword::NUMBER));
    if (id == ITEM_NULL)
        applyMM8WorldItem(record, MM8InventoryContext({}), &result);
    else
        applyMM8ItemFields(record, liveItemDefinition(id), &result);
    return result;
}

Item shelfItem(int id) {
    Item result;
    if (id) {
        // Native Add(PlayerItemInHands) owns this initial identified state; viewing the preview adds no flags.
        setItemIdIntoNull(&result, static_cast<ItemId>(id), std::to_underlying(ITEM_IDENTIFIED));
        result.postGenerate(ITEM_SOURCE_SCRIPT);
    }
    return result;
}

bool randomRewardEnabled() {
    return engine && engine->gameTitle() == GameTitle::MM8 && otherLootRerollSwitchedOn();
}

FortuneOffer eventOffer(const EvtContext &context, int instruction, FortuneSource kind) {
    FortuneOffer result;
    result.kind = kind;
    result.mapName = currentMap();
    result.objectPid = context.objectPid.packed();
    result.event = context.eventId;
    result.instruction = instruction;
    return result;
}

void queueReceipt(const std::string &key) {
    if (clickedLootCaptureActive())
        queueMM8ClickedLoot(key);
    else
        openMM8FortuneReceipt(key);
}
} // namespace

void compactFortuneOffers(FortuneState *state, std::string_view nativeMap, int generation, std::span<const uint32_t> removedActorPids) {
    struct Row { std::string key; OfferIdentity identity; };
    std::vector<Row> candidates;
    std::vector<std::string> erase;
    std::map<std::string, uint32_t> latest;
    // Complete fallible preparation precedes erasure; no borrowed row survives a map mutation.
    for (const auto &[key, receipt] : state->offers) {
        const auto identity = offerIdentity(key, receipt);
        if (!identity)
            continue;
        const bool currentMap = receipt.mapName == nativeMap && generation >= 0;
        const bool retiredGeneration = currentMap && identity->generation < generation && !survivesRefill(receipt); // Other lookups compose only the loaded generation.
        const bool removedCorpse = currentMap && identity->generation == generation && receipt.kind == FortuneSource::Corpse &&
            std::ranges::find(removedActorPids, receipt.objectPid) != removedActorPids.end();
        if (retiredGeneration || removedCorpse) {
            erase.push_back(key);
        } else if (receipt.consumed && receipt.kind != FortuneSource::Corpse) {
            latest[identity->group] = std::max(latest[identity->group], receipt.transaction);
            candidates.push_back({key, *identity});
        }
    }
    for (const auto &candidate : candidates)
        if (state->offers.at(candidate.key).transaction < latest.at(candidate.identity.group))
            erase.push_back(candidate.key);
    for (const auto &key : erase)
        state->offers.erase(key);
}

void compactLiveFortuneOffers() {
    if (!engine || engine->gameTitle() != GameTitle::MM8 || engine->_currentLoadedMapId == MAP_INVALID ||
        (uCurrentlyLoadedLevelType != LEVEL_INDOOR && uCurrentlyLoadedLevelType != LEVEL_OUTDOOR))
        return;
    const int generation = loadedGeneration();
    std::vector<uint32_t> removed;
    for (const auto &actor : pActors)
        if (actor.aiState == Removed && actor.id >= 0 && actor.id <= Pid::ID_MAX)
            removed.push_back(Pid::actor(actor.id).packed());
    compactFortuneOffers(&pParty->mm8Fortune, currentMap(), generation, removed);
}

Item rollFortuneItem(ItemTreasureLevel level, RandomItemType type) {
    const auto artifacts = pParty->mm8GeneratedArtifacts;
    MM_AT_SCOPE_EXIT(pParty->mm8GeneratedArtifacts = artifacts);
    Item result;
    pItemTable->generateItem(level, type, &result);
    return result;
}

MonsterLootOffer rollCorpseFortune(const Actor &actor) {
    MonsterLootOffer offer;
    offer.gold = grng->randomDice(actor.monsterInfo.goldDiceRolls, actor.monsterInfo.goldDiceSides);
    // Keep ordinary MM8 LootActor's draw order even when this source has no eligible item level.
    if (grng->random(100) < actor.monsterInfo.treasureDropChance && actor.monsterInfo.treasureLevel != ITEM_TREASURE_LEVEL_INVALID)
        offer.item = rollFortuneItem(actor.monsterInfo.treasureLevel, actor.monsterInfo.treasureType);
    return offer;
}

std::string corpseFortuneKey(int actor) {
    return fmt::format("{}:corpse:{}:{}", currentMap(), loadedGeneration(), actor);
}

bool corpseFortuneConsumed(int actor) {
    if (pParty->mm8Fortune.offers.empty() || engine->_currentLoadedMapId == MAP_INVALID)
        return false;
    const auto found = pParty->mm8Fortune.offers.find(corpseFortuneKey(actor));
    return found != pParty->mm8Fortune.offers.end() && offerIdentity(found->first, found->second) && found->second.consumed;
}

bool corpseFortuneEligible(int actor) {
    const auto key = corpseFortuneKey(actor);
    const auto found = pParty->mm8Fortune.offers.find(key);
    return found == pParty->mm8Fortune.offers.end() || offerIdentity(found->first, found->second).has_value();
}

bool resumeCorpseFortune(int actor) {
    if (pParty->mm8Fortune.offers.empty() || engine->_currentLoadedMapId == MAP_INVALID)
        return false;
    const auto key = corpseFortuneKey(actor);
    const auto found = pParty->mm8Fortune.offers.find(key);
    if (found == pParty->mm8Fortune.offers.end() || !offerIdentity(found->first, found->second))
        return false;
    if (!found->second.consumed) {
        if (fortunesTurnSwitchedOn())
            openMM8FortuneReceipt(key);
        else
            engine->_statusBar->setEvent("Enable Fortune's Turn monster loot to claim this pending reward.");
    }
    return true;
}

std::string prepareCorpseFortune(int actor) {
    compactLiveFortuneOffers();
    const auto key = corpseFortuneKey(actor);
    if (pParty->mm8Fortune.offers.contains(key))
        return key;
    FortuneOffer receipt;
    receipt.kind = FortuneSource::Corpse;
    receipt.mapName = currentMap();
    receipt.objectPid = Pid::actor(actor).packed();
    receipt.treasureLevel = std::to_underlying(pActors.at(actor).monsterInfo.treasureLevel);
    receipt.itemType = std::to_underlying(pActors.at(actor).monsterInfo.treasureType);
    const auto offer = rollCorpseFortune(pActors.at(actor));
    receipt.currentOffer = snapshot(offer.item);
    receipt.gold = currencyBits(offer.gold);
    pParty->mm8Fortune.offers.emplace(key, std::move(receipt));
    return key;
}

MonsterLootOffer fortuneOffer(const std::string &key) {
    const auto &receipt = pParty->mm8Fortune.offers.at(key);
    if (!offerIdentity(key, receipt))
        throw Exception("MM8 Fortune receipt is not bound to its native source");
    return {currencyStorage(receipt.gold), restore(receipt.currentOffer)};
}

bool rerollFortuneOffer(const std::string &key) {
    auto found = pParty->mm8Fortune.offers.find(key);
    if (found == pParty->mm8Fortune.offers.end() || found->second.consumed || !offerIdentity(found->first, found->second))
        return false;
    auto &receipt = found->second;
    if (receipt.kind == FortuneSource::Corpse ? !fortunesTurnSwitchedOn() : !otherLootRerollSwitchedOn())
        return false;
    MonsterLootOffer next;
    if (receipt.kind == FortuneSource::Corpse) {
        const auto pid = Pid::fromPacked(receipt.objectPid);
        if (pid.type() != OBJECT_Actor || pid.id() >= pActors.size() || corpseFortuneKey(pid.id()) != key || pActors[pid.id()].aiState != Dead)
            return false;
        next = rollCorpseFortune(pActors[pid.id()]);
    } else if (receipt.kind == FortuneSource::Bookshelf) {
        if (receipt.bookshelfChoices.empty())
            return false;
        next.item = shelfItem(grng->randomSample(receipt.bookshelfChoices));
    } else {
        next.item = rollFortuneItem(static_cast<ItemTreasureLevel>(receipt.treasureLevel), static_cast<RandomItemType>(receipt.itemType));
    }
    const auto record = snapshot(next.item);
    receipt.currentOffer = record;
    receipt.gold = currencyBits(next.gold);
    return true;
}

bool takeFortuneOffer(const std::string &key) {
    auto found = pParty->mm8Fortune.offers.find(key);
    if (found == pParty->mm8Fortune.offers.end() || found->second.consumed || !offerIdentity(found->first, found->second))
        return false;
    const auto &receipt = found->second;
    const Item item = restore(receipt.currentOffer);
    if (item.itemId != ITEM_NULL && pParty->pPickedItem.itemId != ITEM_NULL) {
        engine->_statusBar->setEvent("Put away the held item before taking this reward.");
        return false;
    }
    const int id = std::to_underlying(item.itemId);
    if (artifactCollectionIndex(item.itemId) >= 0) {
        const bool collectionMode = mods::allArtifactsEnabled(engine->gameTitle());
        if (collectionMode)
            initializeArtifactCollection(pParty);
        if (engine->config->gameplay.FixPersistentArtifactLoot.value() && isPreplacedRandomArtifact(GameTitle::MM8, item.itemId)) {
            engine->_statusBar->setEvent("This artifact already exists. Reroll this reward.");
            return false;
        }
        if (artifactUnavailable(item.itemId, pParty->mm8GeneratedArtifacts, pParty->mm8ArtifactCollection, collectionMode)) {
            engine->_statusBar->setEvent(collectionMode && pParty->mm8ArtifactCollection.collected[artifactCollectionIndex(item.itemId)] ?
                "This artifact has already been collected. Reroll this reward." :
                "This artifact has already been generated. Reroll this reward.");
            return false;
        }
    }
    int actor = -1;
    if (receipt.kind == FortuneSource::Corpse) {
        const auto pid = Pid::fromPacked(receipt.objectPid);
        if (pid.type() != OBJECT_Actor || pid.id() >= pActors.size() || corpseFortuneKey(pid.id()) != key || pActors[pid.id()].aiState != Dead)
            return false;
        actor = pid.id();
    }
    // Prepare fallible text and native item projection before publishing the once-only receipt or any payment.
    FoundGold gold;
    if (receipt.gold)
        gold = pParty->foundGold(receipt.gold, GOLD_RECEIVE_SHARE);
    found->second.consumed = true;
    if (receipt.gold)
        pParty->SetGold(addCurrency(currencyBits(pParty->uNumGold), currencyWord(gold.gold - gold.hirelingShare)), true);

    if (id >= 500 && id <= 542)
        pParty->mm8GeneratedArtifacts[id - 500] = true;
    if (actor >= 0)
        pActors[actor].Remove();
    // setHoldingItem publishes its plain item copy before cursor presentation. The source and gold are already
    // committed, so a later presentation callback cannot permit a second Take of an already delivered reward.
    if (item.itemId != ITEM_NULL)
        pParty->setHoldingItem(item);
    if (!gold.status.empty())
        engine->_statusBar->setEvent(std::move(gold.status));
    compactLiveFortuneOffers(); // Native Removed state and item/gold publication now own the completed transaction.
    return true;
}

bool resumeFortuneEvent(const EvtContext &context) {
    if (!engine || engine->gameTitle() != GameTitle::MM8 || pParty->mm8Fortune.offers.empty() || context.duringMapLoad ||
        (current_screen_type != SCREEN_GAME && current_screen_type != SCREEN_HOUSE && current_screen_type != SCREEN_NPC_DIALOGUE))
        return false;
    const auto prefix = resumePrefix(context, loadedGeneration());
    bool handled = false;
    for (const auto &[key, receipt] : pParty->mm8Fortune.offers) {
        const auto identity = offerIdentity(key, receipt);
        if (!identity || receipt.kind == FortuneSource::Corpse ||
            !key.starts_with(survivesRefill(receipt) ? resumePrefix(context, identity->generation) : prefix))
            continue;
        // Consumed transactions return to the native prerequisites. Refill or an authored MapVar reset may
        // legitimately make a source available again; only a pending, already side-effected offer bypasses them.
        if (!receipt.consumed) {
            handled = true;
            if (randomRewardEnabled())
                queueReceipt(key);
            else
                engine->_statusBar->setEvent("Enable Fortune's Turn other loot to claim this pending reward.");
        }
    }
    return handled;
}

bool captureFortuneRandomReward(const EvtContext &context, const EvtInstruction &ir, bool paidService) {
    if (!randomRewardEnabled() || (!clickedLootCaptureActive() && !paidService) || ir.data.give_item_descr.item_id != ITEM_NULL)
        return false;
    compactLiveFortuneOffers();
    const auto level = ir.data.give_item_descr.treasure_level;
    if (!isRandomTreasureLevel(level))
        return false;
    const auto prefix = eventPrefix(context, loadedGeneration()) + std::to_string(ir.step) + ":";
    const uint32_t transaction = nextTransaction(prefix);
    const auto key = prefix + std::to_string(transaction);
    auto receipt = eventOffer(context, ir.step, paidService ? FortuneSource::PaidService : FortuneSource::ClickedRandom);
    receipt.transaction = transaction;
    receipt.treasureLevel = std::to_underlying(level);
    receipt.itemType = std::to_underlying(ir.data.give_item_descr.treasure_type);
    receipt.currentOffer = snapshot(rollFortuneItem(level, ir.data.give_item_descr.treasure_type));
    pParty->mm8Fortune.offers.emplace(key, std::move(receipt));
    queueReceipt(key);
    return true;
}

bool captureFortuneBookshelf(const EvtContext &context, int instruction, std::span<const ItemId> choices) {
    if (!randomRewardEnabled() || !clickedLootCaptureActive() || choices.empty())
        return false;
    compactLiveFortuneOffers();
    const auto prefix = eventPrefix(context, loadedGeneration()) + std::to_string(instruction) + ":";
    const uint32_t transaction = nextTransaction(prefix);
    const auto key = prefix + std::to_string(transaction);
    auto receipt = eventOffer(context, instruction, FortuneSource::Bookshelf);
    receipt.transaction = transaction;
    for (ItemId item : choices)
        receipt.bookshelfChoices.push_back(std::to_underlying(item));
    receipt.currentOffer = snapshot(shelfItem(grng->randomSample(receipt.bookshelfChoices)));
    pParty->mm8Fortune.offers.emplace(key, std::move(receipt));
    queueReceipt(key);
    return true;
}

bool isNativeOreFortuneReward(const EvtContext &context, std::span<const EvtInstruction> instructions, const EvtInstruction &reward) {
    if (!randomRewardEnabled() || (current_screen_type != SCREEN_HOUSE && current_screen_type != SCREEN_NPC_DIALOGUE) ||
        context.source != EVT_SOURCE_GLOBAL || context.eventId < 594 || context.eventId > 596 ||
        reward.opcode != EVENT_GiveItem || reward.data.give_item_descr.item_id != ITEM_NULL)
        return false;
    const int branch = (reward.step - 9) / 4;
    if (reward.step < 9 || reward.step > 29 || reward.step != 9 + 4 * branch ||
        std::to_underlying(reward.data.give_item_descr.treasure_level) != 6 - branch ||
        std::to_underlying(reward.data.give_item_descr.treasure_type) != context.eventId - 574)
        return false;
    for (int i = 0; i < 6; ++i) {
        const auto compare = std::ranges::find(instructions, i, &EvtInstruction::step);
        const auto subtract = std::ranges::find(instructions, 8 + 4 * i, &EvtInstruction::step);
        const auto grant = std::ranges::find(instructions, 9 + 4 * i, &EvtInstruction::step);
        if (compare == instructions.end() || compare->opcode != EVENT_Compare ||
            compare->data.variable_descr.type != VAR_PlayerItemInHands || compare->data.variable_descr.value != 691 - i ||
            subtract == instructions.end() || grant == instructions.end() || subtract->opcode != EVENT_Subtract ||
            subtract->data.variable_descr.type != VAR_PlayerItemInHands || subtract->data.variable_descr.value != 691 - i ||
            grant->opcode != EVENT_GiveItem || grant->data.give_item_descr.item_id != ITEM_NULL ||
            std::to_underlying(grant->data.give_item_descr.treasure_level) != 6 - i ||
            std::to_underlying(grant->data.give_item_descr.treasure_type) != context.eventId - 574)
            return false;
    }
    return true;
}
bool isNativeGemTreeFortuneReward(const EvtContext &context, std::span<const EvtInstruction> instructions, const EvtInstruction &reward) {
    constexpr int topaz = 182;
    constexpr std::array<int, 5> grants = {43, 45, 47, 49, 51};
    constexpr std::array<RandomItemType, 5> types = {RANDOM_ITEM_WEAPON, RANDOM_ITEM_ARMOR, RANDOM_ITEM_SPELL_SCROLL,
                                                     RANDOM_ITEM_RING, RANDOM_ITEM_MICS};
    if (!engine || engine->gameTitle() != GameTitle::MM8 || engine->_currentLoadedMapId == MAP_INVALID ||
        context.source != EVT_SOURCE_MAP || context.eventId != 455 || reward.opcode != EVENT_GiveItem ||
        std::ranges::find(grants, reward.step) == grants.end() ||
        ascii::toLower(pMapTable->pInfos[engine->_currentLoadedMapId].fileName) != "out07.odm")
        return false;
    const auto at = [&](int step) -> const EvtInstruction * {
        const auto found = std::ranges::find(instructions, step, &EvtInstruction::step);
        return found == instructions.end() ? nullptr : &*found;
    };
    const EvtInstruction *compare = at(4), *payment = at(26), *jump = at(27), *lottery = at(41);
    if (!compare || compare->opcode != EVENT_Compare || compare->data.variable_descr.type != VAR_PlayerItemInHands ||
        compare->data.variable_descr.value != topaz || compare->target_step != 26 ||
        !payment || payment->opcode != EVENT_Subtract || payment->data.variable_descr.type != VAR_PlayerItemInHands ||
        payment->data.variable_descr.value != topaz || !jump || jump->opcode != EVENT_Jmp || jump->target_step != 41 ||
        !lottery || lottery->opcode != EVENT_RandomGoTo || lottery->data.random_goto_descr.random_goto_len != std::ssize(grants))
        return false;
    for (size_t i = 0; i < grants.size(); ++i) {
        const EvtInstruction *grant = at(grants[i]);
        if (lottery->data.random_goto_descr.random_goto[i] != grants[i] || !grant || grant->opcode != EVENT_GiveItem ||
            grant->data.give_item_descr.item_id != ITEM_NULL || grant->data.give_item_descr.treasure_level != ITEM_TREASURE_LEVEL_3 ||
            grant->data.give_item_descr.treasure_type != types[i])
            return false;
    }
    return true;
}
} // namespace mm8
