#pragma once

#include <vector>

#include "Engine/MM8/MM8CharacterIdentity.h"
#include "Engine/MM8/MM8RecruitCatalog.h"

struct Party;

namespace mm8 {

class CustomRecruitCatalog;
struct RecruitVenue;

/** Queued Inn identity; physical storage is re-resolved from instanceId before every transaction. */
struct RecruitOffer {
    MM8ForkCharacterBinding binding;
    bool operator==(const RecruitOffer &other) const {
        return binding.instanceId == other.binding.instanceId && binding.definitionId == other.binding.definitionId &&
            binding.definitionVersion == other.binding.definitionVersion;
    }
};

enum class RosterActionPolicy {
    ROSTER_ACTION_EVENT,
    ROSTER_ACTION_INN,
};

enum class RosterActionResult {
    ROSTER_ACTION_JOINED,
    ROSTER_ACTION_DISMISSED,
    ROSTER_ACTION_ALREADY_ACTIVE,
    ROSTER_ACTION_UNAVAILABLE,
    ROSTER_ACTION_FULL,
    ROSTER_ACTION_TURN_BASED,
    ROSTER_ACTION_FIRST_MEMBER,
    ROSTER_ACTION_LAST_MEMBER,
    ROSTER_ACTION_NOT_ENOUGH_GOLD,
};

/** Returns copied stable identities, in native roster order. Unbound custom metadata never becomes a live offer. */
std::vector<RecruitIdentity> availableInnRecruits(const Party &party, const RecruitCatalog &catalog);

/** Resolves an occupied slot to a stable identity without making a row number a character identity. */
std::optional<RecruitIdentity> activeRecruitIdentity(const Party &party, int slot, const RecruitCatalog &catalog);

/** Shared native membership transaction. Event receipts and Inn availability have distinct native policies. */
RosterActionResult recruitRosterCharacter(Party &party, const RecruitIdentity &identity, RosterActionPolicy policy);

/** Shared native dismissal transaction. Inn policy protects the first occupied slot and the last member. */
RosterActionResult dismissRosterMember(Party &party, const RecruitIdentity &identity, RosterActionPolicy policy);

/**
 * Native offers plus validated additional instances placed at `venue`, retaining one ordinary PartyCharacters body per
 * instance. Hiring resolves the offer against the same venue.
 */
std::vector<RecruitOffer> availableInnRecruitOffers(const Party &party, const CustomRecruitCatalog *custom, const RecruitVenue &venue);
std::optional<RecruitOffer> activeRecruitOffer(const Party &party, int slot, const CustomRecruitCatalog *custom);
RosterActionResult recruitRosterCharacter(Party &party, const RecruitOffer &offer, RosterActionPolicy policy,
                                         const CustomRecruitCatalog *custom, const RecruitVenue &venue);
RosterActionResult dismissRosterMember(Party &party, const RecruitOffer &offer, RosterActionPolicy policy,
                                      const CustomRecruitCatalog *custom);

} // namespace mm8
