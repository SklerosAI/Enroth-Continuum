#include "MM8Arena.h"

#include <algorithm>
#include <bit>
#include <cstdint>
#include <deque>
#include <memory>
#include <type_traits>
#include <utility>
#include <vector>

#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/Components/Random/TracingRandomEngine.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/MonsterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/SaveLoad.h"
#include "Engine/Snapshots/EntitySnapshots.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8MapEntityReferences.h"
#include "Engine/Tables/MapTable.h"

#include "Library/Platform/Application/PlatformApplication.h"
#include "Library/Random/MersenneTwisterRandomEngine.h"
#include "Library/Random/SequentialRandomEngine.h"

#include "Utility/Exception.h"

namespace mm8 {

static Actor arenaActor(MonsterId id, const MM8MapEntityContext &context) {
    const auto &bindings = context.bindings().monsters;
    const auto found = std::ranges::lower_bound(bindings, std::to_underlying(id), {}, &MM8MapMonsterBinding::id);
    if (found == bindings.end() || found->id != std::to_underlying(id))
        throw Exception("MM8 Arena candidate has no selected monster resource binding");
    const auto &info = pMonsterStats->infos[id];
    const auto &description = pMonsterList->monsters[id];
    Actor result;
    result.monsterInfo = info;
    result.monsterInfo.name.clear();
    result.monsterInfo.internalName.clear();
    result.hp = std::bit_cast<int16_t>(static_cast<uint16_t>(info.hp));
    result.monsterId = id;
    result.radius = description.monsterRadius;
    result.height = description.monsterHeight;
    result.moveSpeed = info.baseSpeed;
    result.attributes |= ACTOR_AGGRESSOR;
    result.monsterInfo.treasureType = RANDOM_ITEM_ANY;
    result.monsterInfo.treasureLevel = ITEM_TREASURE_LEVEL_INVALID;
    result.monsterInfo.goldDiceSides = 0;
    result.monsterInfo.goldDiceRolls = 0;
    result.monsterInfo.treasureDropChance = 0;
    result.tetherDistance = 256;
    result.hostilityGroup = monsterTypeForMonsterId(id);
    result.group = 1;
    result.monsterInfo.hostilityType = HOSTILITY_LONG;
    for (ActorAnimation animation : result.spriteIds.indices())
        result.spriteIds[animation] = found->preparedFrames[std::to_underlying(animation)];
    result.soundSampleIds = description.soundSampleIds;
    return result;
}

uint32_t startArenaFight(ArenaLevel tier) {
    if (!engine || engine->gameTitle() != GameTitle::MM8 || !engine->_mm8SessionResources ||
        !pParty || pParty->pCharacters.gameTitle() != GameTitle::MM8 || pParty->pCharacters.empty() ||
        pParty->pCharacters.size() > 5 || !isCurrentMapArena() || uCurrentlyLoadedLevelType != LEVEL_INDOOR ||
        pParty->arenaState != ARENA_STATE_INITIAL || pParty->arenaLevel != ARENA_LEVEL_INVALID)
        throw Exception("MM8 Arena requires an unstarted native Arena visit and occupied party");
    const auto &resources = engine->_mm8SessionResources->view();
    if (!resources.entities)
        throw Exception("MM8 Arena needs copied selected monster resources");
    const auto &rules = arenaRules();
    std::vector<ArenaMonsterBinding> monsters;
    monsters.reserve(rules.excludedMonsters.size() - 1);
    for (size_t number = 1; number < rules.excludedMonsters.size(); ++number) {
        const auto id = static_cast<MonsterId>(number);
        if (!pMonsterStats->infos.indices().contains(id) || !pMonsterList->monsters.indices().contains(id))
            throw Exception("MM8 Arena table does not cover the original monster bank");
        const auto &info = pMonsterStats->infos[id];
        monsters.push_back({id, info.level, std::to_underlying(info.aiType)});
    }
    int maximumLevel = 0;
    for (const Character &member : pParty->pCharacters)
        maximumLevel = std::max(maximumLevel, member.GetActualLevel());
    const auto preparation = prepareArenaFight(rules, tier, maximumLevel, monsters);
    const size_t maximumCount = preparation.countMinimum + std::max(0, preparation.countRandomRange - 1);
    const int limit = std::min(rules.actorLimit, engine->config->gameplay.MaxActors.value());
    if (limit < 0 || pActors.size() > static_cast<size_t>(limit) || maximumCount > static_cast<size_t>(limit) - pActors.size())
        throw Exception("MM8 Arena cannot append a complete fight within actor capacity");
    std::vector<Actor> templates;
    templates.reserve(preparation.candidates.size());
    MM8MapEntityShape shape;
    shape.indoor = true;
    shape.preserveSavedActorFrames = true;
    shape.sectorCount = pIndoor->sectors.size();
    shape.nativeRosterCount = pParty->pCharacters.rosterSize();
    shape.occupiedCharacterCount = pParty->pCharacters.size();
    shape.allowExtendedRoster = shape.nativeRosterCount > 50;
    for (MonsterId id : preparation.candidates) {
        Actor actor = arenaActor(id, *resources.entities);
        actor.id = 0;
        Actor_MM7 wire;
        snapshotMM8Actor(actor, &wire, resources.inventory);
        validateMM8MapEntityReferences(std::span(&wire, 1), {}, *resources.entities, shape);
        templates.push_back(std::move(actor));
    }
    // Reserve the complete owner before even local diagnostic RNG draws. Nothing is published on failure.
    std::array<int, 20> sectors = {};
    for (size_t i = 0; i < maximumCount; ++i)
        sectors[i] = pIndoor->GetSector(rules.placements[i].toFloat());
    auto actors = std::make_unique<std::deque<Actor>>(pActors);
    const size_t first = actors->size();
    actors->resize(first + maximumCount);
    auto *component = application->component<EngineRandomComponent>();
    const GameplayRandomState initial = component->captureGameplayState();
    std::unique_ptr<RandomEngine> local;
    if (initial.type == RANDOM_ENGINE_MERSENNE_TWISTER) {
        auto next = std::make_unique<MersenneTwisterRandomEngine>();
        next->restoreStateText(initial.mtState);
        local = std::move(next);
    } else if (initial.type == RANDOM_ENGINE_SEQUENTIAL) {
        auto next = std::make_unique<SequentialRandomEngine>();
        next->restoreState(initial.sequentialState);
        local = std::move(next);
    } else {
        throw Exception("MM8 Arena does not support this gameplay random endpoint");
    }
    TracingRandomEngine traced(application->platform(), local.get());
    const auto plan = rollArenaFight(preparation, component->isTracing() ? static_cast<RandomEngine &>(traced) : *local);
    for (int i = 0; i < plan.count; ++i) {
        const auto found = std::ranges::lower_bound(preparation.candidates, std::to_underlying(plan.monsters[i]), {}, [](MonsterId id) { return std::to_underlying(id); });
        const size_t index = found - preparation.candidates.begin();
        Actor &actor = (*actors)[first + i];
        actor = templates[index];
        actor.id = first + i;
        actor.pos = rules.placements[i].toFloat();
        actor.initialPosition = actor.pos;
        actor.sectorId = sectors[i];
    }
    actors->resize(first + plan.count);
    GameplayRandomState next = initial;
    if (initial.type == RANDOM_ENGINE_MERSENNE_TWISTER)
        next.mtState = static_cast<MersenneTwisterRandomEngine *>(local.get())->stateText();
    else
        next.sequentialState = static_cast<SequentialRandomEngine *>(local.get())->state();
    // restoreGameplayState validates/parses detached state before assigning the actual endpoint.
    component->restoreGameplayState(next);
    static_assert(noexcept(pActors.swap(*actors)));
    pActors.swap(*actors);
    pParty->arenaState = ARENA_STATE_FIGHTING;
    pParty->arenaLevel = tier;
    return plan.reward;
}

bool arenaFightComplete(const std::deque<Actor> &actors) {
    return std::ranges::all_of(actors, [](const Actor &actor) {
        return actor.aiState == Dead || actor.aiState == Removed || actor.aiState == Disabled ||
            (actor.summonerId && actor.summonerId.type() == OBJECT_Character);
    });
}

ArenaClaim claimArenaReward(Party *party, ArenaLevel tier, uint32_t prize) {
    if (!party || party->pCharacters.gameTitle() != GameTitle::MM8 || party->pCharacters.empty() ||
        party->pCharacters.size() > 5 || party->arenaState != ARENA_STATE_FIGHTING || party->arenaLevel != tier)
        throw Exception("MM8 Arena prize needs the current occupied party and fighting tier");
    ArenaClaim result;
    result.reward = prepareArenaReward(tier, prize, static_cast<uint32_t>(party->uNumGold), party->uNumArenaWins[tier]);
    result.occupiedCount = party->pCharacters.size();
    const auto award = static_cast<AwardId>(result.reward.nativeAward);
    for (int i = 0; i < result.occupiedCount; ++i)
        result.newAwards[i] = !party->pCharacters[i]._achievedAwardsBits[award];
    // Fixed-size bitsets/scalars only after all shape/index checks. Inactive retained bodies remain untouched.
    for (Character &member : party->pCharacters)
        member._achievedAwardsBits.set(award);
    party->uNumArenaWins[tier] = result.reward.wins;
    party->uNumGold = std::bit_cast<int32_t>(result.reward.gold);
    party->arenaState = ARENA_STATE_WON;
    party->arenaLevel = ARENA_LEVEL_INVALID;
    return result;
}

} // namespace mm8
