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
        {"d19.evt", "b41e14060ef4e9166c7caac6da9bf7c9a1cfe931ec47ed903a1f93736aa3132b", {1, 6}},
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
        // Without the calm-down option, D19 recruit203 and D22 leave6/7/451 stay native, including their timers.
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
            std::tuple{"d19.evt", true, "6e51e99c02603d9c9312ccb5c96af18ef3819c6e5934987276fbeda04b7285bc"}}) {
        SCOPED_TRACE(file);
        SCOPED_TRACE(companion);
        const std::string original(data->textData(file).str());
        const bool dyson = std::string_view(file) == "d19.evt";
        const auto fixed = mm8::patchedQuestDataFile(GameTitle::MM8, file, original, false, dyson && companion, false,
                                                    !dyson, dyson, !dyson && companion);
        ASSERT_TRUE(fixed);
        EXPECT_EQ(sha256(*fixed), hash);
        if (dyson) {
            EXPECT_EQ(outside(original, companion ? std::initializer_list<int>{1, 6, 203} : std::initializer_list<int>{203}),
                      outside(*fixed, companion ? std::initializer_list<int>{1, 6, 203} : std::initializer_list<int>{203}));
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

UNIT_TEST(MM8QuestDataFixes, GuardScriptsKeepTheGrudgeAndLetItLapseAfterTwoMonths) {
    // Necromancers' Guild guards calmed after a save and reload, and Temple of the Sun guards never calmed down.
    auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << "OPENENROTH_MM8_PATH is not set";
    struct Expected {
        std::string_view name;
        bool guard;
        bool calm;
        bool dyson;
        std::string_view hash;
        std::initializer_list<int> changed;
    };
    // With every option the outputs are the GrayFace patch's d19.evt and d22.evt.
    const std::array<Expected, 7> expected = {{
        {"d19.evt", true, false, false, "b41e14060ef4e9166c7caac6da9bf7c9a1cfe931ec47ed903a1f93736aa3132b", {1, 6}},
        {"d19.evt", false, true, false, "cd13bd43bd8d2cf6f11c977de484d9b1559f33e716c1eee93fb90c861e0ed2a2", {1}},
        {"d19.evt", true, true, false, "57ad5926043ed678ee4cc624c263ade9439a103bc7f60ee03f23c5baaca0b08c", {1, 6}},
        {"d19.evt", false, true, true, "925ee1de567d46e196fc7baa899fbe39aa7d97c9f9aff5bf53a581b0a96d297b", {1, 203}},
        {"d19.evt", true, true, true, "3b01a98bd346568967bae85ae486bd5d5cbcf03d4910f4df45a09c366f263a47", {1, 6, 203}},
        {"d22.evt", false, true, false, "d0c985e0d5aa2af0857f7568c2053c118f8d9c57fe1a67e5e077ab522f9cd87b", {6, 7, 451}},
        {"d22.evt", true, true, false, "904190eed2fc9b766fca12f4a3b50a1a2923d2d6dcfb5063e8340b04ba5fd329", {5, 6, 7, 451}},
    }};
    for (const Expected &entry : expected) {
        SCOPED_TRACE(entry.name);
        SCOPED_TRACE(entry.guard);
        SCOPED_TRACE(entry.calm);
        SCOPED_TRACE(entry.dyson);
        const std::string original(data->textData(entry.name).str());
        const auto patch = [&](GameTitle title, std::string_view bytes) {
            return mm8::patchedQuestDataFile(title, entry.name, bytes, false, entry.guard, false, false, entry.dyson, false,
                                             false, false, false, entry.calm);
        };
        const auto fixed = patch(GameTitle::MM8, original);
        ASSERT_TRUE(fixed);
        EXPECT_EQ(sha256(*fixed), entry.hash);
        EXPECT_EQ(outside(original, entry.changed), outside(*fixed, entry.changed));
        EXPECT_FALSE(patch(GameTitle::MM8, *fixed));
        for (GameTitle title : {GameTitle::MM6, GameTitle::MM7})
            EXPECT_FALSE(patch(title, original));
        std::string modified(original);
        modified.back() ^= 1;
        EXPECT_FALSE(patch(GameTitle::MM8, modified));
    }
}

UNIT_TEST(MM8QuestDataFixes, RavenshorePiratesWaitTwoMonthsAndTheVaultOfTimeStays) {
    // The pirates invaded Ravenshore at once, and the Vault of Time vanished once its key was used.
    auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << "OPENENROTH_MM8_PATH is not set";
    const std::string original(data->textData("out02.evt").str());
    // With the secret stash option too, the output is the GrayFace patch's out02.evt.
    for (const auto &[secret, hash] : {
            std::tuple{false, "ce4998b9c33e94805a34c1445d947a9a5d52d3783cab1c2e1ff3ba043bd734a3"},
            std::tuple{true, "fecc855d1475d9ef4e12109af5f505cbcba05f8998063382a5c03c5c730b9500"}}) {
        SCOPED_TRACE(secret);
        const auto patch = [secret](GameTitle title, std::string_view bytes) {
            return mm8::patchedQuestDataFile(title, "out02.evt", bytes, false, false, false, false, false, false, false,
                                             secret, false, false, true);
        };
        const auto fixed = patch(GameTitle::MM8, original);
        ASSERT_TRUE(fixed);
        EXPECT_EQ(sha256(*fixed), hash);
        EXPECT_EQ(outside(original, {4, 100, 495, 497}), outside(*fixed, {4, 100, 495, 497}));
        if (!secret)
            EXPECT_EQ(outside(original, {4, 100}), outside(*fixed, {4, 100}));
        EXPECT_FALSE(patch(GameTitle::MM8, *fixed));
        for (GameTitle title : {GameTitle::MM6, GameTitle::MM7})
            EXPECT_FALSE(patch(title, original));
        std::string modified(original);
        modified.back() ^= 1;
        EXPECT_FALSE(patch(GameTitle::MM8, modified));
    }
}

UNIT_TEST(MM8QuestDataFixes, SilverDustCargoSetsItsOwnQuestBits) {
    // Buying Silver Dust of the Sea set Heartwood of Jadame's quest bits, so Journey kept selling the dust.
    auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << "OPENENROTH_MM8_PATH is not set";
    const std::string original(data->textData("global.evt").str());
    // With the Cauri, trash heap and Blackmail options too, the output is the GrayFace patch's global.evt with only
    // event 262's two quest bit writes changed. The trash heap option alone still gets its own repair.
    for (const auto &[others, trash, hash] : {
            std::tuple{false, false, "27585dfb3a7043aa658094c881737d705303afb296afcf7f3213fb9495cfe4dd"},
            std::tuple{false, true, "904e702f9d7444b2a4ee5c84ebba6a7e3d3a0abbd8bde89b2c91eb5122ab9b14"},
            std::tuple{true, true, "bfe310b17b701d77ac99ae0ae66aa06e91b34f9f75a964e34bc5ea17593f2296"}}) {
        SCOPED_TRACE(others);
        SCOPED_TRACE(trash);
        const auto patch = [others, trash](GameTitle title, std::string_view bytes) {
            return mm8::patchedQuestDataFile(title, "global.evt", bytes, false, false, false, others, false, trash, false,
                                             false, others, false, false, true);
        };
        const auto fixed = patch(GameTitle::MM8, original);
        ASSERT_TRUE(fixed);
        EXPECT_EQ(sha256(*fixed), hash);
        EXPECT_EQ(outside(original, {23, 25, 32, 262, 733, 281, 282, 283, 284, 598}),
                  outside(*fixed, {23, 25, 32, 262, 733, 281, 282, 283, 284, 598}));
        if (!others && !trash) {
            EXPECT_EQ(original.size(), fixed->size());
            EXPECT_EQ(outside(original, {262}), outside(*fixed, {262}));
        }
        EXPECT_FALSE(patch(GameTitle::MM8, *fixed));
        for (GameTitle title : {GameTitle::MM6, GameTitle::MM7})
            EXPECT_FALSE(patch(title, original));
        std::string modified(original);
        modified.back() ^= 1;
        EXPECT_FALSE(patch(GameTitle::MM8, modified));
    }
}

UNIT_TEST(MM8QuestDataFixes, CargoRefusalChecksThePriceBeforeAnyQuestBit) {
    // A trade cargo seller who refused a party short of gold had already cleared a cargo quest bit.
    auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << "OPENENROTH_MM8_PATH is not set";
    const std::string original(data->textData("global.evt").str());
    const std::initializer_list<int> topics = {250, 252, 254, 256, 258, 260, 262, 264, 266};
    for (const auto &[dust, hash] : {
            std::tuple{false, "b91b1096ce6f7bbb91952a9b8212b69a44698d3c88ef69f19eb36795a7f14e6f"},
            std::tuple{true, "693a6009bd23595d12bcfcc7bc61497dbbc710de265c76db88c636d6ba08d033"}}) {
        SCOPED_TRACE(dust);
        const auto patch = [dust](GameTitle title, std::string_view bytes) {
            return mm8::patchedQuestDataFile(title, "global.evt", bytes, false, false, false, false, false, false, false,
                                             false, false, false, false, dust, true);
        };
        const auto fixed = patch(GameTitle::MM8, original);
        ASSERT_TRUE(fixed);
        EXPECT_EQ(sha256(*fixed), hash);
        EXPECT_EQ(original.size(), fixed->size());
        EXPECT_EQ(outside(original, topics), outside(*fixed, topics));
        EXPECT_FALSE(patch(GameTitle::MM8, *fixed));
        for (GameTitle title : {GameTitle::MM6, GameTitle::MM7})
            EXPECT_FALSE(patch(title, original));
        std::string modified(original);
        modified.back() ^= 1;
        EXPECT_FALSE(patch(GameTitle::MM8, modified));
    }
}

UNIT_TEST(MM8QuestDataFixes, TemplePropheciesAreFoundInAnyPack) {
    // Walking out of the Abandoned Temple found the Prophecies of the Snake only in the active member's pack.
    auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << "OPENENROTH_MM8_PATH is not set";
    const std::string original(data->textData("d05.evt").str());
    const auto patch = [](GameTitle title, std::string_view bytes, bool prophecies) {
        return mm8::patchedQuestDataFile(title, "d05.evt", bytes, true, true, true, true, true, true, true, true, true,
                                         true, true, true, true, prophecies);
    };
    const auto fixed = patch(GameTitle::MM8, original, true);
    ASSERT_TRUE(fixed);
    EXPECT_EQ(sha256(*fixed), "75e0ba8558f4f3fe9a27efda82c62faa87a62e0f24f10c940086bb349f9144b7");
    EXPECT_EQ(fixed->size(), original.size() + 6);
    EXPECT_EQ(outside(original, {10}), outside(*fixed, {10}));
    EXPECT_FALSE(patch(GameTitle::MM8, original, false));
    EXPECT_FALSE(patch(GameTitle::MM8, *fixed, true));
    for (GameTitle title : {GameTitle::MM6, GameTitle::MM7})
        EXPECT_FALSE(patch(title, original, true));
    std::string modified(original);
    modified.back() ^= 1;
    EXPECT_FALSE(patch(GameTitle::MM8, modified, true));
}

UNIT_TEST(MM8QuestDataFixes, TrollHomeEntranceLeavesTheFoundBitToTheHome) {
    // The Ancient Troll Home's entrance marked the home found before the party went in, so the home's own check that
    // every Thunder Lizard is dead never ran.
    auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << "OPENENROTH_MM8_PATH is not set";
    const std::string original(data->textData("out07.evt").str());
    const auto patch = [](GameTitle title, std::string_view bytes) {
        return mm8::patchedQuestDataFile(title, "out07.evt", bytes, false, false, false, false, false, false, false,
                                         false, false, false, false, false, false, false, true);
    };
    const auto fixed = patch(GameTitle::MM8, original);
    ASSERT_TRUE(fixed);
    EXPECT_EQ(sha256(*fixed), "e13a9196441c8c12cdb59e5208f1c69585e1d04525f64b2227798e743350db18");
    EXPECT_EQ(fixed->size(), original.size() - 5);
    EXPECT_EQ(outside(original, {504}), outside(*fixed, {504}));
    EXPECT_FALSE(patch(GameTitle::MM8, *fixed));
    for (GameTitle title : {GameTitle::MM6, GameTitle::MM7})
        EXPECT_FALSE(patch(title, original));
    std::string modified(original);
    modified.back() ^= 1;
    EXPECT_FALSE(patch(GameTitle::MM8, modified));
}

UNIT_TEST(MM8QuestDataFixes, WyvernHornBuyerPaysWhatItsTopicPromises) {
    // The Wyvern Horn buyer's topic promised 1500 gold per horn, but its script paid 500.
    auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << "OPENENROTH_MM8_PATH is not set";
    const std::string original(data->textData("global.evt").str());
    const auto patch = [](GameTitle title, std::string_view bytes) {
        return mm8::patchedQuestDataFile(title, "global.evt", bytes, false, false, false, false, false, false, false,
                                         false, false, false, false, false, false, false, false, true);
    };
    const auto fixed = patch(GameTitle::MM8, original);
    ASSERT_TRUE(fixed);
    EXPECT_EQ(sha256(*fixed), "54af4523d305da2245916514e4d343d430772a4322d05fb19cbc9763759d01f5");
    EXPECT_EQ(fixed->size(), original.size());
    EXPECT_EQ(outside(original, {243}), outside(*fixed, {243}));
    EXPECT_FALSE(patch(GameTitle::MM8, *fixed));
    for (GameTitle title : {GameTitle::MM6, GameTitle::MM7})
        EXPECT_FALSE(patch(title, original));
    std::string modified(original);
    modified.back() ^= 1;
    EXPECT_FALSE(patch(GameTitle::MM8, modified));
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
        for (unsigned options = 0; options < 4096; ++options) {
            SCOPED_TRACE(options);
            EXPECT_FALSE(mm8::patchedQuestDataFile(GameTitle::MM8, file, modified,
                options & 1, options & 2, options & 4, options & 8, options & 16, options & 32, options & 64, options & 128,
                options & 256, options & 512, options & 1024, options & 2048));
            EXPECT_EQ(modified, incoming);
        }
        EXPECT_FALSE(mm8::patchedQuestDataFile(GameTitle::MM8, file, original, false, false, false, false, false, false, false,
                                               false, false, false, false, false));
    }
}
