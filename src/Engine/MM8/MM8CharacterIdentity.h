#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

/** Stable retained instance, its definition version and storage index. Native indexes remain immutable. */
struct MM8ForkCharacterBinding {
    std::string instanceId;
    std::string definitionId;
    uint32_t definitionVersion = 1;
    size_t rosterIndex = 0;
};
