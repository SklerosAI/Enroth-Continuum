#include <array>
#include <cstdlib>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "Testing/Unit/UnitTest.h"
#include "Engine/Mods/MM8PrivateMods.h"
#include "Engine/Mods/PrivateMods.h"
#include "Utility/ScopeGuard.h"

namespace {
enum class Flag {
    MONSTER_LOOT, CHEST, ALL_ARTIFACTS, STORAGE, DRAGOON, MINOTAUR, VENDOR, HORSESHOE, PORTRAITS, ARMOR, COUNT
};

constexpr std::array<const char *, static_cast<size_t>(Flag::COUNT)> mm8Flags = {
    "ENROTH_MM8_MONSTER_LOOT_REROLL", "ENROTH_MM8_CHEST_REROLL", "ENROTH_MM8_ALL_ARTIFACTS", "ENROTH_MM8_STORAGE",
    "ENROTH_MM8_DRAGOON_CLASS", "ENROTH_MM8_ENHANCED_MINOTAUR", "ENROTH_MM8_VENDOR_REFRESH_ON_ENTRY",
    "ENROTH_MM8_HORSESHOE_SKILL_POINT_CHOICE", "ENROTH_MM8_PRIVATE_PORTRAITS", "ENROTH_MM8_ARMOR_OVERRIDES",
};

constexpr std::array siblingFlags = {
    "ENROTH_MM7_ALL_ARTIFACTS_STORAGE", "ENROTH_MM7_CHEST_REROLL", "ENROTH_MM7_MONSTER_LOOT_REROLL", "ENROTH_MM7_DRAGOON_CLASS",
    "ENROTH_MM7_VENDOR_REFRESH_ON_ENTRY", "ENROTH_MM6_ALL_ARTIFACTS", "ENROTH_MM6_MONSTER_LOOT_REROLL", "ENROTH_MM6_CHEST_REROLL",
};

class SavedEnvironment {
 public:
    SavedEnvironment() {
        for (size_t i = 0; i < mm8Flags.size(); ++i)
            if (const char *value = std::getenv(mm8Flags[i]))
                _mm8[i] = value;
        for (size_t i = 0; i < siblingFlags.size(); ++i)
            if (const char *value = std::getenv(siblingFlags[i]))
                _siblings[i] = value;
    }
    ~SavedEnvironment() {
        for (size_t i = 0; i < mm8Flags.size(); ++i)
            restore(mm8Flags[i], _mm8[i]);
        for (size_t i = 0; i < siblingFlags.size(); ++i)
            restore(siblingFlags[i], _siblings[i]);
    }

 private:
    static void restore(const char *name, const std::optional<std::string> &value) {
        if (value)
            ::setenv(name, value->c_str(), 1);
        else
            ::unsetenv(name);
    }

    std::array<std::optional<std::string>, mm8Flags.size()> _mm8;
    std::array<std::optional<std::string>, siblingFlags.size()> _siblings;
};

constexpr std::array<const char *, 2> binary = {"0", "1"};
constexpr std::array<const char *, 3> horseshoeStates = {nullptr, "0", "1"}; // The horseshoe choice is on when unset.

std::span<const char *const> states(Flag flag) {
    if (flag == Flag::HORSESHOE)
        return horseshoeStates;
    return binary;
}

void setFlag(Flag flag, const char *value) {
    if (value)
        ::setenv(mm8Flags[static_cast<size_t>(flag)], value, 1);
    else
        ::unsetenv(mm8Flags[static_cast<size_t>(flag)]);
}
} // namespace

UNIT_TEST(MM8ModSelection, EachLaunchFlagSelectsOnlyItsOwnFeatureAndItsDeclaredDependents) {
    // Every MM8 launch flag turns on its own feature whatever the others say. Fortune's Turn also turns on chest
    // rerolls, a loaded Dragoon save turns on the Dragoon class, and the horseshoe choice is on unless its flag is "0".
    SavedEnvironment saved;
    MM_AT_SCOPE_EXIT(mm8::mods::setDragoonClassAdopted(false));
    for (const char *name : siblingFlags)
        ::setenv(name, "1", 1);
    constexpr size_t count = static_cast<size_t>(Flag::COUNT);
    size_t combinations = 1;
    for (size_t i = 0; i < count; ++i)
        combinations *= states(static_cast<Flag>(i)).size();
    for (bool adopted : {false, true}) {
        mm8::mods::setDragoonClassAdopted(adopted);
        for (size_t combination = 0; combination < combinations; ++combination) {
            std::array<const char *, count> values = {};
            for (size_t i = 0, rest = combination; i < count; ++i) {
                const auto choices = states(static_cast<Flag>(i));
                values[i] = choices[rest % choices.size()];
                rest /= choices.size();
                setFlag(static_cast<Flag>(i), values[i]);
            }
            const auto on = [&](Flag flag) {
                const char *value = values[static_cast<size_t>(flag)];
                return value && std::string_view(value) == "1";
            };
            const auto off = [&](Flag flag) {
                const char *value = values[static_cast<size_t>(flag)];
                return value && std::string_view(value) == "0";
            };
            SCOPED_TRACE(::testing::Message() << "adopted " << adopted << ", combination " << combination);
            ASSERT_EQ(mm8::mods::monsterLootRerollEnabled(GameTitle::MM8), on(Flag::MONSTER_LOOT));
            ASSERT_EQ(mm8::mods::chestRerollEnabled(GameTitle::MM8), on(Flag::CHEST) || on(Flag::MONSTER_LOOT));
            ASSERT_EQ(mm8::mods::allArtifactsEnabled(GameTitle::MM8), on(Flag::ALL_ARTIFACTS));
            ASSERT_EQ(mm8::mods::storageEnabled(GameTitle::MM8), on(Flag::STORAGE));
            ASSERT_EQ(mm8::mods::dragoonClassEnabled(GameTitle::MM8), on(Flag::DRAGOON) || adopted);
            ASSERT_EQ(mm8::mods::enhancedMinotaurEnabled(GameTitle::MM8), on(Flag::MINOTAUR));
            ASSERT_EQ(mm8::mods::vendorRefreshEnabled(GameTitle::MM8), on(Flag::VENDOR));
            ASSERT_EQ(mm8::mods::horseshoeSkillPointChoiceEnabled(GameTitle::MM8), !off(Flag::HORSESHOE));
            ASSERT_EQ(mm8::mods::privatePortraitsEnabled(GameTitle::MM8), on(Flag::PORTRAITS));
            ASSERT_EQ(mm8::mods::armorOverridesEnabled(GameTitle::MM8), on(Flag::ARMOR));
        }
    }
}

UNIT_TEST(MM8ModSelection, MM8LaunchFlagsTurnOnNothingInMM6OrMM7) {
    // A launch with every MM8 flag on leaves every MM6 and MM7 option off, and turns on no MM8 option in another title.
    SavedEnvironment saved;
    MM_AT_SCOPE_EXIT(mm8::mods::setDragoonClassAdopted(false));
    mm8::mods::setDragoonClassAdopted(true);
    for (const char *name : siblingFlags)
        ::unsetenv(name);
    for (const char *name : mm8Flags)
        ::setenv(name, "1", 1);
    for (GameTitle title : {GameTitle::MM6, GameTitle::MM7}) {
        SCOPED_TRACE(static_cast<int>(title));
        EXPECT_FALSE(mm8::mods::monsterLootRerollEnabled(title));
        EXPECT_FALSE(mm8::mods::chestRerollEnabled(title));
        EXPECT_FALSE(mm8::mods::allArtifactsEnabled(title));
        EXPECT_FALSE(mm8::mods::storageEnabled(title));
        EXPECT_FALSE(mm8::mods::dragoonClassEnabled(title));
        EXPECT_FALSE(mm8::mods::enhancedMinotaurEnabled(title));
        EXPECT_FALSE(mm8::mods::vendorRefreshEnabled(title));
        EXPECT_FALSE(mm8::mods::horseshoeSkillPointChoiceEnabled(title));
        EXPECT_FALSE(mm8::mods::privatePortraitsEnabled(title));
        EXPECT_FALSE(mm8::mods::armorOverridesEnabled(title));
        EXPECT_FALSE(mm7::mods::allArtifactsStorageEnabled(title));
        EXPECT_FALSE(mm7::mods::chestRerollEnabled(title));
        EXPECT_FALSE(mm7::mods::monsterLootRerollEnabled(title));
        EXPECT_FALSE(mm7::mods::dragoonClassEnabled(title));
        EXPECT_FALSE(mm7::mods::vendorRefreshEnabled(title));
        EXPECT_FALSE(mm6::mods::allArtifactsEnabled(title));
        EXPECT_FALSE(mm6::mods::monsterLootRerollEnabled(title));
        EXPECT_FALSE(mm6::mods::chestRerollEnabled(title));
    }
}
