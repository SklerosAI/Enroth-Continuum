#include <cstdint>
#include <limits>
#include <vector>
#include <utility>

#include "Testing/Unit/UnitTest.h"
#include "Testing/Unit/MM8TestData.h"
#include "Engine/MM8/MM8BountyRules.h"
#include "Engine/MM8/MM8Executable.h"
#include "Library/Random/RandomEngine.h"
#include "Utility/Exception.h"

class BountyDraws : public RandomEngine {
 public:
    virtual int random(int high) override {
        bounds.push_back(high);
        return next++ % high;
    }
    virtual float randomFloat() override { throw Exception("Unexpected bounty floating draw"); }
    virtual int peek(int) const override { throw Exception("Unexpected bounty peek"); }
    virtual void seed(int value) override { next = value; }
    int next = 0;
    std::vector<int> bounds;
};

UNIT_TEST(MM8BountyRules, NpcRejectionAndHouseDrawsUseTheirOwnDomains) {
    const mm8::BountyRules rules{705, 11, 1, 4, 61, 17, 88, 7};
    BountyDraws draws;
    EXPECT_EQ(std::to_underlying(mm8::rollBountyTarget(rules, draws, true, 19)), 5);
    EXPECT_EQ(draws.bounds, (std::vector<int>{11, 11, 11, 11, 11}));
    draws.bounds.clear();
    draws.next = 0;
    EXPECT_EQ(std::to_underlying(mm8::rollBountyTarget(rules, draws, false, 19)), 1);
    EXPECT_EQ(draws.bounds, (std::vector<int>{19}));
    draws.bounds.clear();
    EXPECT_THROW(mm8::rollBountyTarget(rules, draws, false, 0), Exception);
    EXPECT_TRUE(draws.bounds.empty());
}

UNIT_TEST(MM8BountyRules, NextMonthUsesNativeTicksWithoutNarrowCivilTime) {
    EXPECT_EQ(mm8::nextBountyMonth(Time::fromDays(27)), Time::fromMonths(1));
    EXPECT_EQ(mm8::nextBountyMonth(Time::fromMonths(1)), Time::fromMonths(2));
    EXPECT_EQ(mm8::nextBountyMonth(Time::fromMonths(11)), Time::fromYears(1));
    const auto far = Time::fromTicks(int64_t{1} << 55);
    EXPECT_GT(mm8::nextBountyMonth(far), far);
    EXPECT_THROW(mm8::nextBountyMonth(Time::fromTicks(-1)), Exception);
    EXPECT_THROW(mm8::nextBountyMonth(Time::fromTicks(std::numeric_limits<int64_t>::max())), Exception);
}

UNIT_TEST(MM8BountyRules, OwnedExecutableSuppliesNpcAndHouseOperands) {
    auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;
    const auto rules = mm8::decodeBountyRules(mm8::Executable(data->read("mm8-rel.exe")));
    EXPECT_EQ(rules.npcTopic, 579);
    EXPECT_EQ(rules.npcMonsterCount, 195);
    EXPECT_EQ(rules.npcExcludedFirst, 1);
    EXPECT_EQ(rules.npcExcludedLast, 3);
    EXPECT_EQ(rules.rewardMultiplier, 100);
    EXPECT_EQ(rules.nativeAward, 44);
    EXPECT_EQ(rules.firstTownHall, 102);
    EXPECT_EQ(rules.progressRandomRange, 10);
}
