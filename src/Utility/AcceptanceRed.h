#pragma once

#include <cstdlib>
#include <string_view>

inline bool acceptanceRed(std::string_view check, bool batch = false) {
    const char *setting = std::getenv("ENROTH_CONTROLS_ACCEPTANCE_RED");
    if (!setting)
        return batch;
    const std::string_view selection(setting);
    return selection == check || (batch && selection == "batch");
}
