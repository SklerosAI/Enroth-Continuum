#pragma once

#include <cstdint>
#include <optional>
#include <string>

namespace mm8 {

/** Separate versioned identity domains, independent of classes, recruits, numeric faces and asset paths. */
struct AppearanceRef {
    std::string id;
    uint32_t version = 1;
    bool operator==(const AppearanceRef &) const = default;
};
struct AppearanceModelRef {
    std::string id;
    uint32_t version = 1;
    bool operator==(const AppearanceModelRef &) const = default;
};
struct AppearanceIdentity {
    int nativeShadow = 0;
    std::optional<AppearanceRef> appearance;
    bool operator==(const AppearanceIdentity &) const = default;
};

/** A retained custom choice requires both exact providers. Native choice is an absent selection. */
struct AppearanceSelection {
    AppearanceRef appearance;
    AppearanceModelRef model;
    bool operator==(const AppearanceSelection &) const = default;
};

} // namespace mm8
