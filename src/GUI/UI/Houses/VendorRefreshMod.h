#pragma once

#include <string_view>

#include "Engine/GameTitle.h"

// One instance belongs to one vendor window, which represents one visit.
// Each title uses its own launch capability. A rejected title/disabled call does not consume the visit.
class VendorRefreshVisit {
 public:
    bool takeMM7EntryRefresh(GameTitle title, const char *flag) {
        if (_refreshed || title != GameTitle::MM7 || !flag || std::string_view(flag) != "1")
            return false;
        _refreshed = true;
        return true;
    }

    bool takeMM8EntryRefresh(GameTitle title, bool enabled) {
        if (_refreshed || title != GameTitle::MM8 || !enabled)
            return false;
        _refreshed = true;
        return true;
    }

 private:
    bool _refreshed = false;
};
