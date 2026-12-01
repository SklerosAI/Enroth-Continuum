#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mm8 {

enum class RecruitBinding {
    RECRUIT_UNBOUND,
    RECRUIT_NATIVE,
};

/** Stable definition identity, separate from an occupied party slot or a definition's insertion order. */
struct RecruitIdentity {
    std::string id;
    uint32_t definitionVersion = 1;
    std::optional<int> nativeRosterIndex;
    std::optional<int> nativeOfferTopic;

    RecruitBinding binding() const {
        return nativeRosterIndex ? RecruitBinding::RECRUIT_NATIVE : RecruitBinding::RECRUIT_UNBOUND;
    }

    bool operator==(const RecruitIdentity &) const = default;
};

/**
 * Owns all 50 native definition identities and optional, unbound custom metadata. An inactive native character
 * still owns its record. Custom registration never allocates, reserves or replaces any native roster record.
 */
class RecruitCatalog {
 public:
    RecruitCatalog();

    /**
     * Registers a whole batch or leaves the catalog unchanged. IDs use a lowercase `namespace:key`, with letters,
     * digits, dots, underscores and hyphens in each component. Each component starts with a letter. IDs have at most
     * 128 bytes. `mm8` is reserved.
     * Versions must be positive. Native roster and offer bindings are forbidden for custom metadata.
     *
     * This does not register live offers or create characters. Extended storage and save ownership are prerequisites.
     */
    void registerCustom(std::span<const RecruitIdentity> definitions);

    /** Returns a copy so queued work can retain a stable key without holding a catalog pointer. */
    std::optional<RecruitIdentity> find(std::string_view id) const;
    std::optional<RecruitIdentity> nativeOffer(int topic) const;
    std::vector<RecruitIdentity> identities() const;

 private:
    std::map<std::string, RecruitIdentity, std::less<>> _identities;
};

/** Resolves the native dialogue boundary through the same seeded identity contract as custom metadata. */
std::optional<RecruitIdentity> resolveNativeRecruitOffer(int topic);

} // namespace mm8
