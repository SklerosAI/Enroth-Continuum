#pragma once

#include <cstdint>
#include <optional>
#include <string>

namespace mm8 {

/** Stable registered form identity. This is neither a recruit definition nor a numeric Class enum value. */
struct ClassFormRef {
    std::string id;
    uint32_t version = 1;
    bool operator==(const ClassFormRef &) const = default;
};

/** Null form explicitly means native identity0..15; a registered form declares its separate native wire shadow. */
struct ClassFormIdentity {
    int nativeShadow = 0;
    std::optional<ClassFormRef> form;
    bool operator==(const ClassFormIdentity &) const = default;
};

} // namespace mm8
