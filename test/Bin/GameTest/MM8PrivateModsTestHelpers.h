#pragma once

#include <array>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>

#include "MM8ClassPackTestHelpers.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8ProfileTestHelpers.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Mods/MM8PrivateMods.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Library/Image/Png.h"
#include "Library/Platform/Interface/PlatformEnumFunctions.h"

namespace private_mm8_test {
inline Color normalColor(size_t roster) { return Color(31 + 31 * roster, 53 + 17 * roster, 191 - 23 * roster); }
inline constexpr Color hurtColor(213, 61, 27);

class Files {
 public:
    explicit Files(bool enabled = true) {
        if (const char *value = std::getenv("ENROTH_MM8_MOD_DIR")) _oldDirectory = value;
        if (const char *value = std::getenv("ENROTH_MM8_PRIVATE_PORTRAITS")) _oldFlag = value;
        std::string pattern = (std::filesystem::temp_directory_path() / "mm8-private-game-XXXXXX").string();
        const char *created = ::mkdtemp(pattern.data());
        if (!created)
            throw Exception("Could not create synthetic optional MM8 asset fixtures");
        _root = created;
        setenv("ENROTH_MM8_MOD_DIR", _root.string().c_str(), 1);
        setEnabled(enabled);
    }
    ~Files() {
        if (_oldDirectory) {
            setenv("ENROTH_MM8_MOD_DIR", _oldDirectory->c_str(), 1);
        } else {
            unsetenv("ENROTH_MM8_MOD_DIR");
        }
        if (_oldFlag) {
            setenv("ENROTH_MM8_PRIVATE_PORTRAITS", _oldFlag->c_str(), 1);
        } else {
            unsetenv("ENROTH_MM8_PRIVATE_PORTRAITS");
        }
        std::filesystem::remove_all(_root);
    }
    void setEnabled(bool enabled) { setenv("ENROTH_MM8_PRIVATE_PORTRAITS", enabled ? "1" : "0", 1); }
    void write(const Party &party, size_t roster, std::string_view mood, Color color) {
        const auto &body = party.pCharacters.rosterAt(roster);
        const auto &binding = party.pCharacters.mm8BindingForRoster(roster);
        const auto relative = mm8::mods::privatePortraitDirectory(binding.instanceId, body.uCurrentFace) + "/" + std::string(mood) + ".png";
        const auto path = _root / relative;
        std::filesystem::create_directories(path.parent_path());
        const auto encoded = png::encode(RgbaImage::solid(color, 32, 32)); // Synthetic solid art only, never original assets.
        std::ofstream(path, std::ios::binary).write(encoded.str().data(), encoded.size());
    }
    void install(const Party &party) {
        // Publish the synthetic package before enabling it. Creation frames may have cached its empty directory.
        setEnabled(false);
        (void) optionalMM8Portrait(pParty->pCharacters.rosterAt(0));
        for (size_t roster = 0; roster < 5; ++roster)
            write(party, roster, "normal", normalColor(roster));
        setEnabled(true);
    }

 private:
    std::filesystem::path _root;
    std::optional<std::string> _oldDirectory;
    std::optional<std::string> _oldFlag;
};

inline void create(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    engine->config->debug.NoDamage.setValue(true);
    // Explicit occupancy/condition fixtures isolate five rendered positions; this is not an actual hire/cure claim.
    pack_test::setOrder(std::array<size_t, 5>{0, 1, 2, 3, 4}, 0);
    for (auto &body : pParty->pCharacters) {
        body.conditions.resetAll();
        body.playEmotion(PORTRAIT_NORMAL, Duration::fromDays(1));
    }
}
inline void expectRetained(const Party &party) {
    for (size_t roster = 0; roster < 5; ++roster) {
        const auto &body = party.pCharacters.rosterAt(roster);
        ASSERT_FALSE(body.mm8Appearance);
        EXPECT_EQ(party.pCharacters.mm8BindingForRoster(roster).instanceId, "mm8:roster-" + std::to_string(roster));
        auto *image = optionalMM8Portrait(body); // Inactive retained owners are legal; no active index is inferred.
        ASSERT_NE(image, nullptr) << roster;
        EXPECT_EQ(image->size(), Sizei(59, 79));
        EXPECT_EQ(image->rgba()[40][29], normalColor(roster));
    }
}
} // namespace private_mm8_test
