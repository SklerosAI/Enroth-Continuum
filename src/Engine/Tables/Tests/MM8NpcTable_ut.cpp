#include <charconv>
#include <memory>
#include <ranges>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "Testing/Unit/MM8TestData.h"
#include "Testing/Unit/UnitTest.h"

#include "Engine/GameTitle.h"
#include "Engine/Tables/NPCTable.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"
#include "Utility/ScopedRollback.h"
#include "Utility/String/Transformations.h"

UNIT_TEST(MM8NpcTable, OwnedTablesLoad) {
    // MM8 numbers texts past MM7's 789 and NPCs past 500, so the loader wrote out of bounds and dropped NPCs.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    ScopedRollback restoreTopics(&pNPCTopics, decltype(pNPCTopics){});
    const auto stats = std::make_unique<NPCStats>();
    ASSERT_NO_THROW(stats->InitializeNPCData(data->textData("npcdata.txt"), GameTitle::MM8));
    ASSERT_NO_THROW(stats->InitializeNPCGreets(data->textData("npcgreet.txt"), GameTitle::MM8));
    ASSERT_NO_THROW(stats->InitializeNPCGroups(data->textData("npcgroup.txt")));
    ASSERT_NO_THROW(stats->InitializeNPCNews(data->textData("npcnews.txt")));
    ASSERT_NO_THROW(stats->InitializeNPCText(data->textData("npctext.txt")));
    ASSERT_NO_THROW(stats->InitializeNPCTopics(data->textData("npctopic.txt")));

    EXPECT_EQ(stats->uNumNewNPCs, 551);
    EXPECT_EQ(stats->pOriginalNPCData.size(), 551u);
    EXPECT_EQ(stats->pNPCData.size(), 551u);

    const NPCData &first = stats->pOriginalNPCData[1];
    EXPECT_EQ(first.portraitId, 833);
    EXPECT_EQ(first.house, static_cast<HouseId>(173));
    EXPECT_EQ(first.greetingIndex, 3);
    EXPECT_EQ(first.dialogue_1_evt_id, 7);
    EXPECT_EQ(first.dialogue_3_evt_id, 9);
    EXPECT_EQ(stats->pOriginalNPCData[501].portraitId, 1080);
    EXPECT_EQ(stats->pOriginalNPCData[501].dialogue_1_evt_id, 704);
    EXPECT_EQ(stats->pOriginalNPCData[527].portraitId, 1044);
    EXPECT_FALSE(stats->pNPCUnicNames[527].empty());

    EXPECT_FALSE(stats->pNPCGreetings[115].pGreeting1.empty());
    EXPECT_EQ(stats->pOriginalGroups[2], 12);
    EXPECT_FALSE(stats->pCatchPhrases[49].empty());
    EXPECT_TRUE(stats->pCatchPhrases[50].empty());

    EXPECT_FALSE(pNPCTopics[790 - 1].pText.empty());
    EXPECT_FALSE(pNPCTopics[942 - 1].pText.empty());
    EXPECT_TRUE(pNPCTopics[943 - 1].pText.empty());
    EXPECT_FALSE(pNPCTopics[750].pTopic.empty());
}

UNIT_TEST(MM8NpcTable, TextIdPastTheTableThrows) {
    // An npctext.txt id past the topic table was written out of bounds.
    ScopedRollback restoreTopics(&pNPCTopics, decltype(pNPCTopics){});
    const auto stats = std::make_unique<NPCStats>();
    EXPECT_THROW(stats->InitializeNPCText(Blob::fromString("#\tText\r\n1001\tText\r\n")), std::out_of_range);
}

static std::vector<std::string_view> npcColumns(std::string_view line) {
    std::vector<std::string_view> result;
    for (const auto &column : line | std::views::split('\t'))
        result.emplace_back(column.begin(), column.end());
    return result;
}

static int npcNumber(std::string_view token) {
    if (token.empty())
        return 0;
    int result = 0;
    const auto [end, error] = std::from_chars(token.data(), token.data() + token.size(), result);
    EXPECT_EQ(error, std::errc());
    EXPECT_TRUE(end == token.data() + token.size());
    return result;
}

UNIT_TEST(MM8NpcTable, ShippedFieldsUsePhysicalDomainsAndPreserveEmptyRows) {
    const auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

    ScopedRollback restoreTopics(&pNPCTopics, decltype(pNPCTopics){});
    const auto stats = std::make_unique<NPCStats>();
    const Blob definitions = data->textData("npcdata.txt");
    stats->InitializeNPCData(definitions, GameTitle::MM8);
    ASSERT_EQ(stats->pOriginalNPCData.size(), 551u);
    EXPECT_TRUE(stats->pOriginalNPCData[0].name.empty());
    int physicalLine = 0;
    int rows = 0;
    for (const auto &line : definitions.str() | std::views::split(std::string_view("\r\n"))) {
        if (physicalLine++ < 2 || line.empty())
            continue;
        const auto cells = npcColumns(std::string_view(line.begin(), line.end()));
        ASSERT_GE(cells.size(), 16u);
        const int id = npcNumber(cells[0]);
        SCOPED_TRACE(id);
        ASSERT_EQ(id, ++rows);
        if (id > 550)
            continue;
        const auto &npc = stats->pOriginalNPCData[id];
        EXPECT_TRUE(npc.name == unquote(cells[1]));
        EXPECT_EQ(npc.portraitId, npcNumber(cells[2]));
        EXPECT_EQ(std::to_underlying(npc.house), npcNumber(cells[6]));
        EXPECT_EQ(std::to_underlying(npc.profession), npcNumber(cells[7]));
        EXPECT_EQ(npc.greetingIndex, npcNumber(cells[8]));
        EXPECT_EQ(npc.canJoin, !cells[9].empty() && cells[9].front() == 'y');
        EXPECT_EQ(npc.dialogue_1_evt_id, npcNumber(cells[10]));
        EXPECT_EQ(npc.dialogue_2_evt_id, npcNumber(cells[11]));
        EXPECT_EQ(npc.dialogue_3_evt_id, npcNumber(cells[12]));
        EXPECT_EQ(npc.dialogue_4_evt_id, npcNumber(cells[13]));
        EXPECT_EQ(npc.dialogue_5_evt_id, npcNumber(cells[14]));
        EXPECT_EQ(npc.dialogue_6_evt_id, npcNumber(cells[15]));
    }
    EXPECT_EQ(rows, 1000);

    const Blob greetings = data->textData("npcgreet.txt");
    stats->InitializeNPCGreets(greetings, GameTitle::MM8);
    physicalLine = 0;
    rows = 0;
    EXPECT_FALSE(stats->pNPCGreetings[0].authored);
    for (const auto &line : greetings.str() | std::views::split(std::string_view("\r\n"))) {
        if (physicalLine++ == 0 || line.empty())
            continue;
        const auto cells = npcColumns(std::string_view(line.begin(), line.end()));
        if (cells[0].empty())
            continue;
        const int id = npcNumber(cells[0]);
        SCOPED_TRACE(id);
        ASSERT_EQ(id, ++rows);
        ASSERT_LT(id, stats->pNPCGreetings.size());
        ASSERT_GE(cells.size(), 3u);
        const auto &greeting = stats->pNPCGreetings[id];
        EXPECT_TRUE(greeting.authored);
        EXPECT_TRUE(greeting.pGreeting1 == unquote(cells[1]));
        EXPECT_TRUE(greeting.pGreeting2 == unquote(cells[2]));
    }
    EXPECT_EQ(rows, 205);

    const Blob bodies = data->textData("npctext.txt");
    stats->InitializeNPCText(bodies);
    const Blob topics = data->textData("npctopic.txt");
    stats->InitializeNPCTopics(topics);
    for (auto [blob, count, member, offset] : {
         std::tuple<const Blob *, int, std::string NPCTopic::*, int>{&bodies, 1047, &NPCTopic::pText, 1},
         {&topics, 750, &NPCTopic::pTopic, 0}}) {
        physicalLine = 0;
        rows = 0;
        for (const auto &line : blob->str() | std::views::split(std::string_view("\r\n"))) {
            if (physicalLine++ == 0 || line.empty())
                continue;
            const auto cells = npcColumns(std::string_view(line.begin(), line.end()));
            const int id = npcNumber(cells[0]);
            ASSERT_EQ(id, ++rows);
            const auto index = static_cast<size_t>(id - offset);
            if (index >= pNPCTopics.size())
                continue;
            const auto body = cells.size() > 1 ? cells[1] : std::string_view{};
            EXPECT_TRUE(pNPCTopics[index].*member == unquote(body)) << id << '/' << offset;
        }
        EXPECT_EQ(rows, count);
    }
}

UNIT_TEST(MM8NpcTable, FixtureUsesExplicitIdsAndColumnSpecificTailPolicies) {
    // NPC topic labels and bodies share storage with different file index bases.
    ScopedRollback restoreTopics(&pNPCTopics, decltype(pNPCTopics){});
    const auto stats = std::make_unique<NPCStats>();
    stats->InitializeNPCText(Blob::fromString("header\r\n2\tsecond\tunused\r\n1\tfirst"));
    stats->InitializeNPCTopics(Blob::fromString("header\r\n1\ttopic\tunused"));
    EXPECT_EQ(pNPCTopics[0].pText, "first");
    EXPECT_TRUE(pNPCTopics[0].pTopic.empty());
    EXPECT_EQ(pNPCTopics[1].pText, "second");
    EXPECT_EQ(pNPCTopics[1].pTopic, "topic");

    stats->InitializeNPCGreets(Blob::fromString("header\r\n205\tfirst\treturn\tignored\r\n\torphan"), GameTitle::MM8);
    EXPECT_FALSE(stats->pNPCGreetings[0].authored);
    EXPECT_TRUE(stats->pNPCGreetings[205].authored);
    EXPECT_EQ(stats->pNPCGreetings[205].pGreeting2, "return");

    stats->InitializeNPCGroups(Blob::fromString("header\r\n50\t65535\tignored\r\n0\t10"));
    EXPECT_EQ(stats->pOriginalGroups[50], 65535);
    EXPECT_EQ(stats->pOriginalGroups[0], 10);
    EXPECT_THROW(stats->InitializeNPCGroups(Blob::fromString("header\r\n51\t0")), std::out_of_range);
    stats->InitializeNPCNews(Blob::fromString("header\r\n50\tlast\tignored\r\n0\tfirst"));
    EXPECT_EQ(stats->pCatchPhrases[50], "last");
    EXPECT_EQ(stats->pCatchPhrases[0], "first");
}

UNIT_TEST(MM8NpcTable, EmptyJoinCellIsFalseAndMissingRequiredNumericTailIsRejected) {
    // A missing join cell could be dereferenced before the parser detects the missing dialogue IDs.
    const auto stats = std::make_unique<NPCStats>();
    const auto definitions = Blob::fromString("header\r\nheader\r\n1\tFirst\t10\t0\t0\t0\t0\t0\t0\t\t0\t0\t0\t0\t0\t0"
                                             "\r\n2\tSecond\t11\t0\t0\t0\t0\t0\t0\ty\t0\t0\t0\t0\t0\t0");
    ASSERT_NO_THROW(stats->InitializeNPCData(definitions, GameTitle::MM8));
    EXPECT_FALSE(stats->pOriginalNPCData[1].canJoin);
    EXPECT_TRUE(stats->pOriginalNPCData[2].canJoin);
    const auto truncated = Blob::fromString("header\r\nheader\r\n1\tFirst\t10\t0\t0\t0\t0\t0\t0");
    EXPECT_THROW(stats->InitializeNPCData(truncated, GameTitle::MM8), Exception);
}
