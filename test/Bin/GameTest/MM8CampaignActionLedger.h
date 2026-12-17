#pragma once

#include <fmt/format.h>
#include <gtest/gtest.h>

#include <string>
#include <string_view>

namespace campaign250 {
// Private guarded runners credit unique properties only from complete passing cases.
// A replay, fixture, assertion or capture cannot create additional action credit.
inline void record(int id, std::string_view detail) {
    ASSERT_GE(id, 1);
    ASSERT_LE(id, 250);
    ASSERT_FALSE(detail.empty());
    if (::testing::Test::HasFailure())
        return;
    const std::string key = fmt::format("C250-{:03}", id);
    const auto *result = ::testing::UnitTest::GetInstance()->current_test_info()->result();
    for (int index = 0; index < result->test_property_count(); ++index)
        ASSERT_NE(std::string_view(result->GetTestProperty(index).key()), key);
    ::testing::Test::RecordProperty(key, std::string(detail));
}
}  // namespace campaign250
