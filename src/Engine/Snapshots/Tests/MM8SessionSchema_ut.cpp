#include <string>

#include "Testing/Unit/UnitTest.h"
#include "Engine/Snapshots/MM8SessionSchema.h"
#include "Utility/Exception.h"

UNIT_TEST(MM8SessionSchema, RequiredForkOwnerDeclarationHasExplicitVersionTitleAndFeatures) {
    const auto bytes = makeMM8SessionSchema(GameTitle::MM8);
    ASSERT_EQ(bytes.size(), 16);
    EXPECT_EQ(bytes.str().substr(0, 4), "EC8S");
    EXPECT_NO_THROW(requireMM8SessionSchema(bytes, GameTitle::MM8));
    EXPECT_THROW(makeMM8SessionSchema(GameTitle::MM7), Exception);
    EXPECT_THROW(requireMM8SessionSchema(bytes, GameTitle::MM6), Exception);
    for (size_t offset : {size_t(0), size_t(4), size_t(8), size_t(12), size_t(15)}) {
        std::string invalid(bytes.str());
        invalid[offset] ^= 2;
        EXPECT_THROW(requireMM8SessionSchema(Blob::view(invalid), GameTitle::MM8), Exception);
    }
    EXPECT_THROW(requireMM8SessionSchema(Blob::view(bytes.str().substr(0, 15)), GameTitle::MM8), Exception);
    EXPECT_THROW(requireMM8SessionSchema(Blob::fromString(std::string(bytes.str()) + "tail"), GameTitle::MM8), Exception);
}
