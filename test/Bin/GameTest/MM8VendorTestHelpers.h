#pragma once

#include <cstdlib>
#include <memory>
#include <string>

#include "Library/Environment/Interface/Environment.h"

// Each test owns its launch inputs. A foreign MM7 flag deliberately stays on to detect cross-title leakage.
struct MM8VendorRefreshFlags {
    std::unique_ptr<Environment> environment = Environment::createStandardEnvironment();
    std::string previousMM8 = std::getenv("ENROTH_MM8_VENDOR_REFRESH_ON_ENTRY") ? std::getenv("ENROTH_MM8_VENDOR_REFRESH_ON_ENTRY") : "";
    std::string previousMM7 = std::getenv("ENROTH_MM7_VENDOR_REFRESH_ON_ENTRY") ? std::getenv("ENROTH_MM7_VENDOR_REFRESH_ON_ENTRY") : "";

    explicit MM8VendorRefreshFlags(bool enabled = false) {
        setEnabled(enabled);
        environment->setenv("ENROTH_MM7_VENDOR_REFRESH_ON_ENTRY", "1");
    }
    ~MM8VendorRefreshFlags() {
        environment->setenv("ENROTH_MM8_VENDOR_REFRESH_ON_ENTRY", previousMM8);
        environment->setenv("ENROTH_MM7_VENDOR_REFRESH_ON_ENTRY", previousMM7);
    }
    void setEnabled(bool enabled) {
        environment->setenv("ENROTH_MM8_VENDOR_REFRESH_ON_ENTRY", enabled ? "1" : "0");
    }
};
