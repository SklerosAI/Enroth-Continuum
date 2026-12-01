#include "MM8RosterActions.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <optional>
#include <utility>
#include <vector>

#include "Engine/EngineIocContainer.h"
#include "Engine/Evt/MM8EvtRules.h"
#include "Engine/Party.h"
#include "Engine/SpellFxRenderer.h"
#include "Engine/Spells/CastSpellInfo.h"

namespace mm8 {

static std::optional<RecruitIdentity> canonicalIdentity(const RecruitIdentity &identity) {
    const auto canonical = resolveNativeRecruitOffer(identity.nativeOfferTopic.value_or(-1));
    if (canonical != identity)
        return std::nullopt;
    return canonical;
}

static std::vector<size_t> activeRosterIds(const Party &party) {
    std::vector<size_t> result;
    for (size_t i = 0; i < party.pCharacters.size(); ++i)
        result.push_back(party.pCharacters.rosterIdAt(i));
    return result;
}

std::vector<RecruitIdentity> availableInnRecruits(const Party &party, const RecruitCatalog &catalog) {
    std::vector<RecruitIdentity> result;
    if (party.pCharacters.gameTitle() != GameTitle::MM8)
        return result;
    for (const RecruitIdentity &identity : catalog.identities()) {
        if (!identity.nativeRosterIndex || !identity.nativeOfferTopic)
            continue;
        const int roster = *identity.nativeRosterIndex;
        // Native Inn list-builder 0x4CAB24 starts at roster one, independently of which members are active.
        if (roster == 0 || std::cmp_greater_equal(roster, party.pCharacters.rosterSize()) ||
            party.pCharacters.activeIndexForRoster(roster) || !party._questBits[static_cast<QuestBit>(400 + roster)])
            continue;
        result.push_back(identity);
    }
    std::ranges::sort(result, {}, [](const RecruitIdentity &identity) { return *identity.nativeRosterIndex; });
    return result;
}

std::optional<RecruitIdentity> activeRecruitIdentity(const Party &party, int slot, const RecruitCatalog &catalog) {
    if (party.pCharacters.gameTitle() != GameTitle::MM8 || slot < 0 || std::cmp_greater_equal(slot, party.pCharacters.size()))
        return std::nullopt;
    const size_t roster = party.pCharacters.rosterIdAt(slot);
    for (const RecruitIdentity &identity : catalog.identities())
        if (identity.nativeRosterIndex && std::cmp_equal(*identity.nativeRosterIndex, roster))
            return identity;
    return std::nullopt;
}

static void remapCaster(SpellBuff &buff, const std::array<int, 5> &slotMap, bool expireDepartedCaster) {
    if (buff.caster < 0 || std::cmp_greater_equal(buff.caster, slotMap.size()))
        return;
    const int next = slotMap[buff.caster];
    if (next < 0 && expireDepartedCaster) {
        buff.Reset();
    } else {
        buff.caster = next;
    }
}

static void publishRosterMapping(Party &party, const std::vector<size_t> &members) {
    const std::vector<size_t> previous = activeRosterIds(party);
    std::optional<size_t> selectedRoster;
    if (party.hasActiveCharacter())
        selectedRoster = party.pCharacters.rosterIdAt(party.activeCharacterIndex());
    std::array<int, 5> slotMap;
    slotMap.fill(-1);
    for (size_t slot = 0; slot < previous.size(); ++slot) {
        const auto next = std::ranges::find(members, previous[slot]);
        if (next != members.end())
            slotMap[slot] = next - members.begin();
    }

    if (&party == pParty)
        CastSpellInfoHelpers::remapMM8PartyMembers(std::span(slotMap).first(previous.size()), previous);

    auto recovery = party.pTurnBasedCharacterRecoveryTimes;
    party.pTurnBasedCharacterRecoveryTimes.fill(Duration());
    auto picked = party.playerAlreadyPicked;
    party.playerAlreadyPicked.fill(false);
    assert(picked.size() >= previous.size());
    for (size_t old = 0; old < previous.size(); ++old) {
        if (slotMap[old] < 0)
            continue;
        party.pTurnBasedCharacterRecoveryTimes[slotMap[old]] = recovery[old];
        party.playerAlreadyPicked[slotMap[old]] = picked[old];
    }
    for (SpellBuff &buff : party.pPartyBuffs)
        remapCaster(buff, slotMap, true);
    for (Character &character : party.pCharacters.roster()) {
        for (SpellBuff &buff : character.pCharacterBuffs)
            remapCaster(buff, slotMap, false);
        for (SpellBuff &buff : character.mm8CharacterBuffs)
            remapCaster(buff, slotMap, false);
    }
    if (party._delayedReactionCharacterId >= 0 && party._delayedReactionCharacterId < static_cast<int>(previous.size())) {
        party._delayedReactionCharacterId = slotMap[party._delayedReactionCharacterId];
        if (party._delayedReactionCharacterId < 0) {
            party._delayedReactionTimer = Duration();
            party._delayedReactionSpeech = SPEECH_NONE;
        }
    }
    if (&party == pParty) {
        auto *effects = EngineIocContainer::ResolveSpellFxRenderer();
        const auto animations = effects->pCharacterBuffs;
        effects->pCharacterBuffs.fill({});
        for (size_t old = 0; old < previous.size(); ++old)
            if (slotMap[old] >= 0)
                effects->pCharacterBuffs[slotMap[old]] = animations[old];
    }
    party.pCharacters.setActiveRosterIds(members);
    party.setActiveCharacterIndex(-1);
    if (selectedRoster) {
        if (const auto slot = party.pCharacters.activeIndexForRoster(*selectedRoster))
            party.setActiveCharacterIndex(*slot);
        else
            party.switchToNextActiveCharacter();
    }
}

RosterActionResult recruitRosterCharacter(Party &party, const RecruitIdentity &identity, RosterActionPolicy policy) {
    const auto canonical = canonicalIdentity(identity);
    if (party.pCharacters.gameTitle() != GameTitle::MM8 || !canonical)
        return RosterActionResult::ROSTER_ACTION_UNAVAILABLE;
    const int roster = *canonical->nativeRosterIndex;
    if (policy == RosterActionPolicy::ROSTER_ACTION_INN &&
        (roster == 0 || !party._questBits[static_cast<QuestBit>(400 + roster)]))
        return RosterActionResult::ROSTER_ACTION_UNAVAILABLE;
    std::array<int, 5> slots;
    slots.fill(-1);
    std::vector<size_t> members = activeRosterIds(party);
    for (size_t i = 0; i < members.size(); ++i)
        slots[i] = members[i];
    const MM8Recruit plan = mm8RecruitToParty(roster, slots, party.bTurnBasedModeOn);
    if (policy == RosterActionPolicy::ROSTER_ACTION_EVENT)
        party._questBits.set(static_cast<QuestBit>(400 + roster));
    if (plan.outcome == MM8_RECRUIT_ALREADY_IN_PARTY)
        return RosterActionResult::ROSTER_ACTION_ALREADY_ACTIVE;
    if (plan.outcome == MM8_RECRUIT_REFUSED)
        return party.bTurnBasedModeOn ? RosterActionResult::ROSTER_ACTION_TURN_BASED : RosterActionResult::ROSTER_ACTION_FULL;
    members.push_back(roster);
    publishRosterMapping(party, members);
    return RosterActionResult::ROSTER_ACTION_JOINED;
}

RosterActionResult dismissRosterMember(Party &party, const RecruitIdentity &identity, RosterActionPolicy policy) {
    const auto canonical = canonicalIdentity(identity);
    if (party.pCharacters.gameTitle() != GameTitle::MM8 || !canonical)
        return RosterActionResult::ROSTER_ACTION_UNAVAILABLE;
    const auto slot = party.pCharacters.activeIndexForRoster(*canonical->nativeRosterIndex);
    if (!slot)
        return RosterActionResult::ROSTER_ACTION_UNAVAILABLE;
    if (party.bTurnBasedModeOn)
        return RosterActionResult::ROSTER_ACTION_TURN_BASED;
    if (policy == RosterActionPolicy::ROSTER_ACTION_INN) {
        if (party.pCharacters.size() <= 1)
            return RosterActionResult::ROSTER_ACTION_LAST_MEMBER;
        if (*slot == 0)
            return RosterActionResult::ROSTER_ACTION_FIRST_MEMBER;
    }
    std::vector<size_t> members = activeRosterIds(party);
    members.erase(members.begin() + *slot);
    publishRosterMapping(party, members);
    party._questBits.set(static_cast<QuestBit>(400 + *canonical->nativeRosterIndex));
    return RosterActionResult::ROSTER_ACTION_DISMISSED;
}

} // namespace mm8
