#include "MM8RecruitCatalog.h"

#include <algorithm>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Engine/MM8/MM8Roster.h"

#include "Utility/Exception.h"

namespace mm8 {

static constexpr int kFirstNativeRecruitTopic = 600;

static std::string nativeRecruitIdentity(int rosterIndex) {
    return "mm8:roster-" + std::to_string(rosterIndex);
}

static bool isIdentityLetter(char c) {
    return c >= 'a' && c <= 'z';
}

static bool isIdentityComponent(std::string_view component) {
    return !component.empty() && isIdentityLetter(component.front()) &&
        std::ranges::all_of(component, [](char c) {
            return isIdentityLetter(c) || (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-';
        });
}

static void validateCustomIdentity(const RecruitIdentity &identity) {
    const size_t separator = identity.id.find(':');
    if (identity.id.size() > 128 || separator == std::string::npos || separator != identity.id.rfind(':') ||
        !isIdentityComponent(std::string_view(identity.id).substr(0, separator)) ||
        !isIdentityComponent(std::string_view(identity.id).substr(separator + 1)))
        throw Exception("Malformed MM8 recruit identity '{}'", identity.id);
    if (std::string_view(identity.id).substr(0, separator) == "mm8")
        throw Exception("MM8 recruit identity '{}' uses the reserved native namespace", identity.id);
    if (!identity.definitionVersion)
        throw Exception("MM8 recruit identity '{}' has definition version zero", identity.id);
    if (identity.nativeRosterIndex || identity.nativeOfferTopic)
        throw Exception("Custom MM8 recruit identity '{}' cannot bind a native roster record or offer", identity.id);
}

RecruitCatalog::RecruitCatalog() {
    for (int rosterIndex = 0; rosterIndex < kRosterSize; ++rosterIndex) {
        RecruitIdentity identity;
        identity.id = nativeRecruitIdentity(rosterIndex);
        identity.nativeRosterIndex = rosterIndex;
        identity.nativeOfferTopic = kFirstNativeRecruitTopic + rosterIndex;
        _identities.emplace(identity.id, std::move(identity));
    }
}

void RecruitCatalog::registerCustom(std::span<const RecruitIdentity> definitions) {
    auto staged = _identities;
    for (const RecruitIdentity &identity : definitions) {
        validateCustomIdentity(identity);
        if (!staged.emplace(identity.id, identity).second)
            throw Exception("MM8 recruit identity '{}' is already registered", identity.id);
    }
    _identities.swap(staged);
}

std::optional<RecruitIdentity> RecruitCatalog::find(std::string_view id) const {
    const auto entry = _identities.find(id);
    if (entry == _identities.end())
        return std::nullopt;
    return entry->second;
}

std::optional<RecruitIdentity> RecruitCatalog::nativeOffer(int topic) const {
    if (topic < kFirstNativeRecruitTopic || topic >= kFirstNativeRecruitTopic + kRosterSize)
        return std::nullopt;
    return find(nativeRecruitIdentity(topic - kFirstNativeRecruitTopic));
}

std::vector<RecruitIdentity> RecruitCatalog::identities() const {
    std::vector<RecruitIdentity> result;
    result.reserve(_identities.size());
    for (const auto &[id, identity] : _identities)
        result.push_back(identity);
    return result;
}

std::optional<RecruitIdentity> resolveNativeRecruitOffer(int topic) {
    static const RecruitCatalog catalog;
    return catalog.nativeOffer(topic);
}

} // namespace mm8
