#include <array>
#include <initializer_list>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

#include "Testing/Unit/MM8TestData.h"
#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8QuestDataFixes.h"
#include "Utility/Memory/Blob.h"
#include "Utility/Sha256.h"

namespace {
std::string outside(std::string_view bytes, std::initializer_list<int> events) {
    std::string result;
    for (size_t pos = 0; pos < bytes.size();) {
        const size_t size = static_cast<unsigned char>(bytes[pos]) + 1;
        if (size < 5 || size > bytes.size() - pos)
            return "invalid record framing";
        const int event = static_cast<unsigned char>(bytes[pos + 1]) | (static_cast<unsigned char>(bytes[pos + 2]) << 8);
        bool selected = false;
        for (int allowed : events)
            selected |= event == allowed;
        if (!selected)
            result += bytes.substr(pos, size);
        pos += size;
    }
    return result;
}
} // namespace

UNIT_TEST(MM8QuestDataFixes, ForeignUnknownTruncatedAndDisabledDataAreUntouched) {
    for (GameTitle title : {GameTitle::MM6, GameTitle::MM7, GameTitle::MM8}) {
        for (std::string_view file : {"d07.evt", "d16.evt", "d17.evt", "d19.evt", "d22.evt", "d27.evt", "d29.evt"}) {
            EXPECT_FALSE(mm8::patchedQuestDataFile(title, file, std::string(65537, 'x'), true, true, true));
            EXPECT_FALSE(mm8::patchedQuestDataFile(title, file, std::string(6, '\0'), true, true, true));
            EXPECT_FALSE(mm8::patchedQuestDataFile(title, file, {}, false, false, false));
        }
    }
}

UNIT_TEST(MM8QuestDataFixes, OwnedSelectedOutputsMatchIndependentOfficialCallbacksAndPreserveEveryExcludedRecord) {
    auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << "OPENENROTH_MM8_PATH is not set";
    struct Expected {
        std::string_view name;
        std::string_view hash;
        std::initializer_list<int> selected;
    };
    const std::array<Expected, 7> expected = {{
        {"d07.evt", "0420d41404d8577ceb756f31813b2300cf432a87ae03b0047049031fff86eb8c", {1, 6}},
        {"d16.evt", "e0ee0c81e57d1b00274ff3b6c04a88dd7bbbc20dc2861d4bd91763e868c5f64b", {5, 10}},
        {"d17.evt", "37810c5bade334711e65e819445f838694f48641ef601fb32514ec4b6b11cf47", {5, 8}},
        {"d19.evt", "435b2814f905a419c411ec1f5b98b524d8ffe5c99bedf01c22a157b7756f3a2f", {6}},
        {"d22.evt", "0d58cd933c9eed5963d1a8ec6773ed33099b63a27358c8ac7d6475fa4c0db70c", {5}},
        {"d27.evt", "0d1cda651dee04df823dcc35de7664df6f4fcebed68be23a800f5113d4efa999", {6}},
        {"d29.evt", "985f34a10eb07ac6d2c5cf7e040f21fbe19969a12aad976b3b1cd05868d8a055", {6}},
    }};
    for (const auto &entry : expected) {
        SCOPED_TRACE(entry.name);
        const std::string original(data->textData(entry.name).str());
        const auto fixed = mm8::patchedQuestDataFile(GameTitle::MM8, entry.name, original, true, true, true);
        ASSERT_TRUE(fixed);
        EXPECT_EQ(sha256(*fixed), entry.hash);
        // In particular: D19reload1/recruit203 and D22leave6/7/451 stay entirely native, including their timers/quests.
        EXPECT_EQ(outside(original, entry.selected), outside(*fixed, entry.selected));
        EXPECT_FALSE(mm8::patchedQuestDataFile(GameTitle::MM8, entry.name, original, false, false, false));
        EXPECT_FALSE(mm8::patchedQuestDataFile(GameTitle::MM8, entry.name, *fixed, true, true, true));
        EXPECT_FALSE(mm8::patchedQuestDataFile(GameTitle::MM8, "unrecognized.evt", original, true, true, true));
        for (GameTitle title : {GameTitle::MM6, GameTitle::MM7})
            EXPECT_FALSE(mm8::patchedQuestDataFile(title, entry.name, original, true, true, true));
        std::string modified(original);
        modified.back() ^= 1;
        EXPECT_FALSE(mm8::patchedQuestDataFile(GameTitle::MM8, entry.name, modified, true, true, true));
    }
}

UNIT_TEST(MM8QuestDataFixes, SharedOriginalD16CoalescesIndependentGuardAndTopicPolicies) {
    auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << "OPENENROTH_MM8_PATH is not set";
    const std::string original(data->textData("d16.evt").str());
    // Independent official callbacks, with each optional insertion reversed in the private comparison oracle.
    for (const auto &[guard, topic, hash] : {
            std::tuple{true, false, "cd909bc94ca5afab926a933169655d204fa938754cbe24eaeb48ec609b90f423"},
            std::tuple{false, true, "7d467e3a2c393e46dcabb17acb40db1a1e4b6b7adf0f220be9ed4e836660720b"},
            std::tuple{true, true, "e0ee0c81e57d1b00274ff3b6c04a88dd7bbbc20dc2861d4bd91763e868c5f64b"}}) {
        SCOPED_TRACE(guard);
        SCOPED_TRACE(topic);
        const auto fixed = mm8::patchedQuestDataFile(GameTitle::MM8, "d16.evt", original, false, guard, topic);
        ASSERT_TRUE(fixed);
        EXPECT_EQ(sha256(*fixed), hash);
        EXPECT_EQ(outside(original, {5, 10}), outside(*fixed, {5, 10}));
        if (!guard)
            EXPECT_EQ(outside(original, {10}), outside(*fixed, {10}));
    }
    EXPECT_FALSE(mm8::patchedQuestDataFile(GameTitle::MM8, "d16.evt", original, true, false, false));
}

UNIT_TEST(MM8QuestDataFixes, OwnedCauriAndDysonMatchSelectedOfficialRecordsAndCoalesceIndependentPolicies) {
    auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << "OPENENROTH_MM8_PATH is not set";
    for (const auto &[file, companion, hash] : {
            std::tuple{"global.evt", false, "06a2edd6830a2048c9fe58ce536bb5e5e7225a23c271c9af09cd2b8d84409bac"},
            std::tuple{"global.evt", true, "a3922eaf0ab852d82e8ccea80e76772d3f7a9572fa99c69c88bdb3d52732cdb2"},
            std::tuple{"out07.evt", false, "1044b9c2c4ceb19bad1292d3a264e2247e0363b7291c914d7349561eddfec1eb"},
            std::tuple{"d19.evt", false, "2ee3e11af961f048ac33e8683826c7c6bd0f2038e97f75a9541b44b431edf56c"},
            std::tuple{"d19.evt", true, "b9349ca14f9654a5465e920ef91eb55b2f3feba5e4306a8f0ddbfd757815f3f0"}}) {
        SCOPED_TRACE(file);
        SCOPED_TRACE(companion);
        const std::string original(data->textData(file).str());
        const bool dyson = std::string_view(file) == "d19.evt";
        const auto fixed = mm8::patchedQuestDataFile(GameTitle::MM8, file, original, false, dyson && companion, false,
                                                    !dyson, dyson, !dyson && companion);
        ASSERT_TRUE(fixed);
        EXPECT_EQ(sha256(*fixed), hash);
        if (dyson) {
            EXPECT_EQ(outside(original, companion ? std::initializer_list<int>{6, 203} : std::initializer_list<int>{203}),
                      outside(*fixed, companion ? std::initializer_list<int>{6, 203} : std::initializer_list<int>{203}));
        } else if (std::string_view(file) == "out07.evt") {
            EXPECT_EQ(outside(original, {132}), outside(*fixed, {132}));
        } else {
            EXPECT_EQ(outside(original, {23, 25, 733, 281, 282, 283, 284, 598}),
                      outside(*fixed, {23, 25, 733, 281, 282, 283, 284, 598}));
            if (!companion)
                EXPECT_EQ(outside(original, {23, 25, 733}), outside(*fixed, {23, 25, 733}));
        }
        EXPECT_FALSE(mm8::patchedQuestDataFile(GameTitle::MM8, file, *fixed, false, false, false, true, true, true));
        EXPECT_FALSE(mm8::patchedQuestDataFile(GameTitle::MM8, file, original, false, false, false, false, false));
        std::string modified(original);
        modified.back() ^= 1;
        EXPECT_FALSE(mm8::patchedQuestDataFile(GameTitle::MM8, file, modified, false, true, true, true, true, true));
        for (GameTitle title : {GameTitle::MM6, GameTitle::MM7})
            EXPECT_FALSE(mm8::patchedQuestDataFile(title, file, original, false, true, true, true, true, true));
    }
}

UNIT_TEST(MM8QuestDataFixes, EntranceFacingTurnsOnlyTheRecognizedArrivalYaw) {
    // Entering the Ogre Raiding Fort and the Uplifted Library left the party facing the wrong way.
    auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << "OPENENROTH_MM8_PATH is not set";
    for (const auto &[file, event, hash] : {
            std::tuple{"out01.evt", 503, "966ebce1472967249fc8ff63f800f36078da7ff912125a975b909cb5ea4510f8"},
            std::tuple{"out03.evt", 502, "a4675995b11f3fc3a1ce2e301ec3f937ce42c4df8628bc9cd751300aca239d93"}}) {
        SCOPED_TRACE(file);
        const std::string original(data->textData(file).str());
        const auto fixed = mm8::patchedQuestDataFile(GameTitle::MM8, file, original, false, false, false, false, false,
                                                    false, true);
        ASSERT_TRUE(fixed);
        EXPECT_EQ(sha256(*fixed), hash);
        EXPECT_EQ(original.size(), fixed->size());
        EXPECT_EQ(outside(original, {event}), outside(*fixed, {event}));
        EXPECT_FALSE(mm8::patchedQuestDataFile(GameTitle::MM8, file, original, true, true, true, true, true, true, false));
        EXPECT_FALSE(mm8::patchedQuestDataFile(GameTitle::MM8, file, *fixed, false, false, false, false, false, false, true));
        for (GameTitle title : {GameTitle::MM6, GameTitle::MM7})
            EXPECT_FALSE(mm8::patchedQuestDataFile(title, file, original, false, false, false, false, false, false, true));
        std::string modified(original);
        modified.back() ^= 1;
        EXPECT_FALSE(mm8::patchedQuestDataFile(GameTitle::MM8, file, modified, false, false, false, false, false, false, true));
    }
}

UNIT_TEST(MM8QuestDataFixes, SecretStashesCheckPerceptionAndMarkOnlyThemselves) {
    // Outdoor secret stashes checked Repair instead of Perception, and one of them marked another stash as found.
    auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << "OPENENROTH_MM8_PATH is not set";
    for (const auto &[file, first, last, hash, withFacing] : {
            std::tuple{"out01.evt", 494, 495,
                       "d5db4f2acb2e77127bfc0b9d55c5b45b06e625109b9cae33c213ad6f455365df",
                       "efaeea495bb53e9ec322401586e43362a71e4044f83c9b67fed80b4a18230aab"},
            std::tuple{"out02.evt", 495, 497,
                       "24ca9cc75358a62155712b86e0553c5e2aa9f39369732ddf6c0aa191fe28e669", ""},
            std::tuple{"out03.evt", 495, 496,
                       "2d9b975da3e8f71841fd032441ac33daafaff994e1e23f1c0c8ce6ac34a781b1",
                       "e0f7dd53226459d32268c2d751716c78115bfac2a9f1b0374335ab271974d3ca"},
            std::tuple{"out04.evt", 494, 495,
                       "4fb9cba9f41d41e75c95e902d2e914de932a790c3eef23dcb73d7dc2dca48fad", ""},
            std::tuple{"out06.evt", 494, 496,
                       "07c9e3b82b7979a4a547d5837f2aebd6d241b91d74b8ff2fbc4d51b7eecc1b91", ""}}) {
        SCOPED_TRACE(file);
        const std::string original(data->textData(file).str());
        const auto fixed = mm8::patchedQuestDataFile(GameTitle::MM8, file, original, false, false, false, false, false,
                                                    false, false, true);
        ASSERT_TRUE(fixed);
        EXPECT_EQ(sha256(*fixed), hash);
        EXPECT_EQ(original.size(), fixed->size());
        EXPECT_EQ(outside(original, {first, first + 1, last}), outside(*fixed, {first, first + 1, last}));
        const auto both = mm8::patchedQuestDataFile(GameTitle::MM8, file, original, false, false, false, false, false,
                                                   false, true, true);
        EXPECT_EQ(both ? sha256(*both) : "", *withFacing ? withFacing : hash);
        EXPECT_FALSE(mm8::patchedQuestDataFile(GameTitle::MM8, file, *fixed, false, false, false, false, false, false, false, true));
        for (GameTitle title : {GameTitle::MM6, GameTitle::MM7})
            EXPECT_FALSE(mm8::patchedQuestDataFile(title, file, original, false, false, false, false, false, false, false, true));
        std::string modified(original);
        modified.back() ^= 1;
        EXPECT_FALSE(mm8::patchedQuestDataFile(GameTitle::MM8, file, modified, false, false, false, false, false, false, false, true));
    }
}

UNIT_TEST(MM8QuestDataFixes, BlackmailHandInClearsTheCoveGrudge) {
    // Handing in the Blackmail letter left the Smuggler's Cove grudge bit set, so its guards stayed hostile.
    auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << "OPENENROTH_MM8_PATH is not set";
    const std::string original(data->textData("global.evt").str());
    for (const auto &[cauri, trash, hash] : {
            std::tuple{false, false, "7227b722c049d6bd15cbbb72156e9777b832c4ee198ed91932cad00dd910342b"},
            std::tuple{false, true, "4dcfc1aade751da5036ff027aa69370f120a954b3a03d5b500535ce2c67c2cb5"},
            std::tuple{true, false, "2f0c2f203466f0ca06f0e31f934104ba439df8588a8646bda931def7ba0d209c"},
            std::tuple{true, true, "26d0c76e020cdf7e16ea8b65e66dd9ef40f2f9347e3830e4b96507c2f20d856c"}}) {
        SCOPED_TRACE(cauri);
        SCOPED_TRACE(trash);
        const auto fixed = mm8::patchedQuestDataFile(GameTitle::MM8, "global.evt", original, false, false, false, cauri,
                                                    false, trash, false, false, true);
        ASSERT_TRUE(fixed);
        EXPECT_EQ(sha256(*fixed), hash);
        EXPECT_EQ(outside(original, {23, 25, 32, 733, 281, 282, 283, 284, 598}),
                  outside(*fixed, {23, 25, 32, 733, 281, 282, 283, 284, 598}));
        if (!cauri && !trash)
            EXPECT_EQ(outside(original, {32}), outside(*fixed, {32}));
        EXPECT_FALSE(mm8::patchedQuestDataFile(GameTitle::MM8, "global.evt", *fixed, false, false, false, false, false,
                                               false, false, false, true));
    }
    std::string modified(original);
    modified.back() ^= 1;
    EXPECT_FALSE(mm8::patchedQuestDataFile(GameTitle::MM8, "global.evt", modified, false, false, false, false, false,
                                           false, false, false, true));
    for (GameTitle title : {GameTitle::MM6, GameTitle::MM7})
        EXPECT_FALSE(mm8::patchedQuestDataFile(title, "global.evt", original, false, false, false, false, false, false,
                                               false, false, true));
}

UNIT_TEST(MM8QuestDataFixes, ChangedSelectedProvidersStayUntouchedUnderEveryOptionalCombination) {
    const auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << "OPENENROTH_MM8_PATH is not set";
    // A selected provider can retain valid native framing while changing unrelated content. No enabled feature
    // combination is authority to replace that provider with a recognized-original derivative.
    for (std::string_view file : {"global.evt", "out07.evt", "d07.evt", "d16.evt", "d17.evt", "d19.evt",
                                  "d22.evt", "d27.evt", "d29.evt", "out01.evt", "out02.evt", "out03.evt", "out04.evt",
                                  "out06.evt"}) {
        SCOPED_TRACE(file);
        const std::string original(data->textData(file).str());
        ASSERT_FALSE(original.empty());
        std::string modified = original;
        modified.back() ^= 1;
        const std::string incoming = modified;
        for (unsigned options = 0; options < 512; ++options) {
            SCOPED_TRACE(options);
            EXPECT_FALSE(mm8::patchedQuestDataFile(GameTitle::MM8, file, modified,
                options & 1, options & 2, options & 4, options & 8, options & 16, options & 32, options & 64, options & 128,
                options & 256));
            EXPECT_EQ(modified, incoming);
        }
        EXPECT_FALSE(mm8::patchedQuestDataFile(GameTitle::MM8, file, original, false, false, false, false, false, false, false,
                                               false, false));
    }
}
