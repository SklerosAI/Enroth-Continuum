#include "MM8Bounty.h"

#include <fmt/printf.h>

#include <algorithm>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/MM8/MM8BountyRules.h"
#include "Engine/MM8/MM8Currency.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Objects/Monsters.h"
#include "Engine/Party.h"
#include "Engine/Random/Random.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8MapEntityReferences.h"
#include "Engine/Tables/NPCTable.h"
#include "GUI/UI/UIStatusBar.h"
#include "Utility/Exception.h"

namespace mm8 {

BountyReply openBounty(Party *party, size_t board, bool npc, bool reroll) {
    if (!engine || engine->gameTitle() != GameTitle::MM8 || !party || party != pParty ||
        party->pCharacters.gameTitle() != GameTitle::MM8 || party->pCharacters.empty() || party->pCharacters.size() > 5 ||
        board >= party->mm8BountyBoards.size() || (npc && board != 0) || !engine->_mm8SessionResources)
        throw Exception("MM8 bounty needs the selected native service and occupied party");
    const auto &rules = bountyRules();
    const auto &resources = engine->_mm8SessionResources->view();
    if (!resources.entities)
        throw Exception("MM8 bounty requires selected monster resources");
    // Town-hall4BD379 divides by the loaded MonsterStats count, not the executable's bank capacity.
    const auto &monsters = resources.entities->bindings().monsters;
    if (monsters.empty() || monsters.size() > UINT16_MAX || rules.npcMonsterCount > static_cast<int>(monsters.size()))
        throw Exception("MM8 bounty requires a complete selected monster table");
    const int houseCount = monsters.size();
    const int count = npc ? rules.npcMonsterCount : houseCount;
    if (count < 1 || count > UINT16_MAX || rules.nativeAward > std::to_underlying(AWARD_LAST))
        throw Exception("MM8 bounty resource bounds do not cover the native rules");
    for (int number = 1; number <= houseCount; ++number) {
        const auto id = static_cast<MonsterId>(number);
        if (!pMonsterStats->infos.indices().contains(id) || pMonsterStats->infos[id].name.empty() ||
            monsters[number - 1].id != number)
            throw Exception("MM8 bounty target is outside selected native monster resources");
    }
    auto staged = party->mm8BountyBoards[board];
    const int current = std::to_underlying(staged.target);
    if (current < 0 || current > houseCount)
        throw Exception("MM8 retained bounty target is outside its native bank");
    const bool expired = staged.nextGeneration < party->GetPlayingTime();
    BountyReply result;
    if (reroll && (expired || staged.killed || staged.target == MONSTER_INVALID || (npc && staged.progress)))
        return result;
    if (expired || reroll) {
        if (expired)
            staged.nextGeneration = nextBountyMonth(party->GetPlayingTime());
        staged.killed = false;
        // Build every possible text first. No allocating operation follows the first gameplay draw.
        std::vector<std::string> replies(count + 1);
        for (int number = 1; number <= count; ++number)
            replies[number] = fmt::sprintf(pNPCTopics[132].pText, pMonsterStats->infos[static_cast<MonsterId>(number)].name,
                rules.rewardMultiplier * pMonsterStats->infos[static_cast<MonsterId>(number)].level); // NOLINT
        if (!npc)
            staged.progress = grng->random(rules.progressRandomRange) + 1;
        staged.target = rollBountyTarget(rules, *grng, npc, houseCount);
        result.text = std::move(replies[std::to_underlying(staged.target)]);
    } else if (staged.killed && staged.target != MONSTER_INVALID) {
        const auto &monster = pMonsterStats->infos[staged.target];
        const uint32_t reward = rules.rewardMultiplier * monster.level;
        result.text = fmt::sprintf(pNPCTopics[133].pText, monster.name, reward); // NOLINT
        result.goldStatus = party->foundGold(reward, GOLD_RECEIVE_SHARE).status;
        result.occupiedCount = party->pCharacters.size();
        const auto award = static_cast<AwardId>(rules.nativeAward);
        for (int slot = 0; slot < result.occupiedCount; ++slot)
            result.newAwards[slot] = !party->pCharacters[slot]._achievedAwardsBits[award];
        // All fallible preparation precedes scalar/bit publication and later UI/sound callbacks.
        staged.target = MONSTER_INVALID;
        staged.killed = false;
        party->uNumGold = currencyStorage(addCurrency(currencyBits(party->uNumGold), reward));
        party->uNumBountiesCollected = currencyStorage(addCurrency(currencyBits(party->uNumBountiesCollected), reward));
        for (Character &member : party->pCharacters)
            member._achievedAwardsBits.set(award);
        result.claimed = true;
    } else if (staged.target == MONSTER_INVALID || staged.killed) {
        result.text = pNPCTopics[134].pText;
    } else if (npc && staged.progress) {
        result.text = pNPCTopics[617].pText;
    } else {
        const auto &monster = pMonsterStats->infos[staged.target];
        result.text = fmt::sprintf(pNPCTopics[132].pText, monster.name, rules.rewardMultiplier * monster.level); // NOLINT
    }
    party->mm8BountyBoards[board] = staged;
    return result;
}

void showBountyFeedback(BountyReply *reply) {
    if (!reply->claimed)
        return;
    engine->_statusBar->setEvent(std::move(reply->goldStatus));
    for (int slot = 0; slot < reply->occupiedCount; ++slot)
        if (reply->newAwards[slot]) {
            pParty->pCharacters[slot].PlayAwardSound_Anim();
            pParty->pCharacters[slot].playReaction(SPEECH_AWARD_GOT);
        }
}

} // namespace mm8
