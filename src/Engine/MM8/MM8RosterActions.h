#pragma once

#include <vector>

#include "Engine/MM8/MM8RecruitCatalog.h"

struct Party;

namespace mm8 {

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
};

/** Returns copied stable identities, in native roster order. Unbound custom metadata never becomes a live offer. */
std::vector<RecruitIdentity> availableInnRecruits(const Party &party, const RecruitCatalog &catalog);

/** Resolves an occupied slot to a stable identity without making a row number a character identity. */
std::optional<RecruitIdentity> activeRecruitIdentity(const Party &party, int slot, const RecruitCatalog &catalog);

/** Shared native membership transaction. Event receipts and Inn availability have distinct native policies. */
RosterActionResult recruitRosterCharacter(Party &party, const RecruitIdentity &identity, RosterActionPolicy policy);

/** Shared native dismissal transaction. Inn policy protects the first occupied slot and the last member. */
RosterActionResult dismissRosterMember(Party &party, const RecruitIdentity &identity, RosterActionPolicy policy);

} // namespace mm8
