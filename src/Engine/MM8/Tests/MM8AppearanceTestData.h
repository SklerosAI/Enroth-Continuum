#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "Engine/MM8/MM8AppearanceCatalog.h"

namespace mm8test {

inline mm8::AppearanceSelection appearanceChoice(bool second = false, uint32_t appearanceVersion = 2, uint32_t modelVersion = 3) {
    return {{second ? "test:face-b" : "test:face-a", appearanceVersion}, {"test:rig", modelVersion}};
}

/** Original synthetic pixels and a small independent renderer contract, never native artwork or fitting claims. */
inline mm8::AppearanceCatalog appearances(uint32_t appearanceVersion = 2, uint32_t modelVersion = 3,
                                          std::vector<uint32_t> compatibleAppearances = {}, std::vector<uint32_t> compatibleModels = {}) {
    const auto portrait = RgbaImage::solid(Color(20, 40, 60), 59, 79);
    const auto bust = RgbaImage::solid(Color(70, 80, 90), 63, 73);
    const auto background = RgbaImage::solid(Color(10, 20, 30), 172, 378);
    const auto body = RgbaImage::solid(Color(200, 100, 50), 4, 6);
    const auto selection = appearanceChoice(false, appearanceVersion, modelVersion);
    const mm8::AppearanceImageLayer layer{{"art:body", std::nullopt}, {2, 3}};
    const mm8::AppearanceModelDefinition model{selection.model, {20, 30}, {{"body", {layer}}}, {}, std::move(compatibleModels)};
    const mm8::AppearanceModelRequirements contract{selection.model, {"body"}, {}};
    std::array<mm8::AppearanceDefinition, 2> definitions;
    for (int i = 0; i < 2; ++i) {
        auto &definition = definitions[i];
        definition.identity = {i ? 8 : 4, appearanceChoice(i, appearanceVersion, modelVersion).appearance};
        definition.name = "Synthetic appearance " + std::to_string(i);
        definition.model = selection.model;
        definition.portraits.fill({"art:portrait", std::nullopt});
        definition.innBust = {"art:bust", std::nullopt};
        definition.creationBackground = {"art:background", std::nullopt};
        definition.compatibleVersions = compatibleAppearances;
    }
    const std::array<mm8::AppearanceAssetInput, 4> assets = {{{"art:portrait", portrait}, {"art:bust", bust},
        {"art:background", background}, {"art:body", body}}};
    return {GameTitle::MM8, definitions, std::array{model}, std::array{contract}, assets};
}

} // namespace mm8test
