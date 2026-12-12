#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8EnhancedMinotaurSettings.h"
#include "Utility/Exception.h"

UNIT_TEST(MM8EnhancedMinotaurSettings, UnboundNativePathIsExplicitAndMalformedValuesRefuse) {
    using mm8::EnhancedMinotaurPath;
    EXPECT_EQ(mm8::enhancedMinotaurDefaultPath(nullptr), EnhancedMinotaurPath::MINOTAUR_PATH_LIGHT);
    EXPECT_EQ(mm8::enhancedMinotaurDefaultPath("light"), EnhancedMinotaurPath::MINOTAUR_PATH_LIGHT);
    EXPECT_EQ(mm8::enhancedMinotaurDefaultPath("dark"), EnhancedMinotaurPath::MINOTAUR_PATH_DARK);
    for (const char *value : {"", "LIGHT", "Dark", "dark ", " light", "both"})
        EXPECT_THROW(mm8::enhancedMinotaurDefaultPath(value), Exception);
}
