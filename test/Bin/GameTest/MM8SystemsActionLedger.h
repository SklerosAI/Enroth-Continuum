#pragma once

#include <fmt/format.h>
#include <gtest/gtest.h>

#include <initializer_list>
#include <string>
#include <string_view>

inline void systemsAction(int id, std::string_view detail) {
    ASSERT_GE(id, 1);
    ASSERT_LE(id, 250);
    ASSERT_FALSE(detail.empty());
    if (::testing::Test::HasFailure())
        return;
    const std::string key = fmt::format("S250-{:03}", id);
    const auto *result = ::testing::UnitTest::GetInstance()->current_test_info()->result();
    for (int index = 0; index < result->test_property_count(); ++index)
        ASSERT_NE(std::string_view(result->GetTestProperty(index).key()), key);
    ::testing::Test::RecordProperty(key, std::string(detail));
}

inline void systemsActionsComplete(std::initializer_list<int> ids) {
    const auto *result = ::testing::UnitTest::GetInstance()->current_test_info()->result();
    int credited = 0;
    for (int index = 0; index < result->test_property_count(); ++index)
        credited += std::string_view(result->GetTestProperty(index).key()).starts_with("S250-");
    ASSERT_EQ(credited, static_cast<int>(ids.size()));
    for (int id : ids) {
        const std::string key = fmt::format("S250-{:03}", id);
        bool found = false;
        for (int index = 0; index < result->test_property_count(); ++index)
            found |= std::string_view(result->GetTestProperty(index).key()) == key;
        ASSERT_TRUE(found) << key;
    }
}
