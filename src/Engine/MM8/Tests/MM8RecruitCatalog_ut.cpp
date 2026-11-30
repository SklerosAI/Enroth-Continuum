#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8RecruitCatalog.h"

#include "Utility/Exception.h"

static mm8::RecruitIdentity customRecruit(std::string id, uint32_t version = 1) {
    mm8::RecruitIdentity result;
    result.id = std::move(id);
    result.definitionVersion = version;
    return result;
}

UNIT_TEST(MM8RecruitCatalog, AllNativeRecordsKeepDistinctStableIdentities) {
    const mm8::RecruitCatalog catalog;
    ASSERT_EQ(catalog.identities().size(), 50u);
    for (int roster = 0; roster < 50; ++roster) {
        const auto identity = catalog.find("mm8:roster-" + std::to_string(roster));
        ASSERT_TRUE(identity);
        EXPECT_EQ(identity->definitionVersion, 1u);
        EXPECT_EQ(identity->binding(), mm8::RecruitBinding::RECRUIT_NATIVE);
        EXPECT_EQ(identity->nativeRosterIndex, roster);
        EXPECT_EQ(identity->nativeOfferTopic, 600 + roster);
        EXPECT_EQ(catalog.nativeOffer(600 + roster), identity);
        EXPECT_EQ(mm8::resolveNativeRecruitOffer(600 + roster), identity);
    }
    for (int topic : {-1, 599, 650, std::numeric_limits<int>::max()}) {
        EXPECT_FALSE(catalog.nativeOffer(topic));
        EXPECT_FALSE(mm8::resolveNativeRecruitOffer(topic));
    }
}

UNIT_TEST(MM8RecruitCatalog, AdditionalCustomMetadataCannotTakeInactiveNativeRecords) {
    mm8::RecruitCatalog catalog;
    const auto native = catalog.identities();
    const std::array additions = {customRecruit("example:cleric", 3), customRecruit("another-mod:dragon", 8)};
    catalog.registerCustom(additions);
    EXPECT_EQ(catalog.identities().size(), 52u);
    for (const auto &identity : native)
        EXPECT_EQ(catalog.find(identity.id), identity);
    for (const auto &definition : additions) {
        const auto identity = catalog.find(definition.id);
        ASSERT_TRUE(identity);
        EXPECT_EQ(identity, definition);
        EXPECT_EQ(identity->binding(), mm8::RecruitBinding::RECRUIT_UNBOUND);
        EXPECT_FALSE(identity->nativeRosterIndex);
        EXPECT_FALSE(identity->nativeOfferTopic);
    }
    EXPECT_FALSE(catalog.nativeOffer(650));
}

UNIT_TEST(MM8RecruitCatalog, ShuffledInsertionAndLaterAdditionsPreserveIdentityAndVersion) {
    const std::array definitions = {customRecruit("example:cleric", 3), customRecruit("another:hero", 8),
                                    customRecruit("example:knight", 2)};
    auto reversed = definitions;
    std::ranges::reverse(reversed);
    mm8::RecruitCatalog first;
    mm8::RecruitCatalog second;
    first.registerCustom(definitions);
    second.registerCustom(reversed);
    EXPECT_EQ(first.identities(), second.identities());

    const auto existing = first.identities();
    const auto queuedIdentity = first.find("example:cleric");
    const std::array additions = {customRecruit("aaa:earlier-sorting", 4), customRecruit("zzz:later-sorting", 7)};
    first.registerCustom(additions);
    for (const auto &identity : existing)
        EXPECT_EQ(first.find(identity.id), identity);
    EXPECT_EQ(first.find("example:cleric"), queuedIdentity);
}

UNIT_TEST(MM8RecruitCatalog, DuplicateBatchesAndUnrequestedVersionReplacementAreAtomic) {
    mm8::RecruitCatalog catalog;
    const std::array original = {customRecruit("example:existing", 2)};
    catalog.registerCustom(original);
    const auto before = catalog.identities();

    const std::array collision = {customRecruit("example:new"), customRecruit("example:existing", 3)};
    EXPECT_THROW(catalog.registerCustom(collision), Exception);
    EXPECT_EQ(catalog.identities(), before);
    EXPECT_FALSE(catalog.find("example:new"));

    const std::array duplicate = {customRecruit("example:new"), customRecruit("example:new")};
    EXPECT_THROW(catalog.registerCustom(duplicate), Exception);
    EXPECT_EQ(catalog.identities(), before);
}

UNIT_TEST(MM8RecruitCatalog, InvalidAndReservedDefinitionsLeaveTheWholeBatchUnchanged) {
    mm8::RecruitCatalog catalog;
    const auto before = catalog.identities();
    std::vector<mm8::RecruitIdentity> invalid;
    for (const char *id : {"", "hero", ":hero", "mod:", "Mod:hero", "mod:Hero", "mod:hero:extra", "mod:hero/name",
                           "mod:hero name", "mm8:roster-0", "mm8:future", "0mod:hero"})
        invalid.push_back(customRecruit(id));
    invalid.push_back(customRecruit("example:" + std::string(128, 'a')));
    invalid.push_back(customRecruit("example:zero-version", 0));
    auto nativeRecord = customRecruit("example:vanilla-record");
    nativeRecord.nativeRosterIndex = 0;
    invalid.push_back(nativeRecord);
    nativeRecord.nativeRosterIndex = 49;
    invalid.push_back(nativeRecord);
    auto nativeOffer = customRecruit("example:vanilla-offer");
    nativeOffer.nativeOfferTopic = 600;
    invalid.push_back(nativeOffer);

    for (const auto &bad : invalid) {
        SCOPED_TRACE(bad.id);
        const std::array batch = {customRecruit("example:first-valid"), bad};
        EXPECT_THROW(catalog.registerCustom(batch), Exception);
        EXPECT_EQ(catalog.identities(), before);
        EXPECT_FALSE(catalog.find("example:first-valid"));
    }
}

UNIT_TEST(MM8RecruitCatalog, LookupsReturnIndependentIdentityValues) {
    mm8::RecruitCatalog catalog;
    const std::array definitions = {customRecruit("example:hero", std::numeric_limits<uint32_t>::max())};
    catalog.registerCustom(definitions);
    auto copy = catalog.find("example:hero");
    ASSERT_TRUE(copy);
    copy->id = "example:edited-copy";
    copy->definitionVersion = 1;
    copy->nativeRosterIndex = 2;
    EXPECT_EQ(catalog.find("example:hero"), definitions[0]);
    EXPECT_FALSE(catalog.find(copy->id));
    EXPECT_EQ(catalog.find("example:hero")->binding(), mm8::RecruitBinding::RECRUIT_UNBOUND);
}
