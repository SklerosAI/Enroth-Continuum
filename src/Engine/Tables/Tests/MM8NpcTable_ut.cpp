#include <memory>
#include <stdexcept>

#include "Testing/Unit/MM8TestData.h"
#include "Testing/Unit/UnitTest.h"

#include "Engine/GameTitle.h"
#include "Engine/Tables/NPCTable.h"

#include "Utility/Memory/Blob.h"

UNIT_TEST(MM8NpcTable, OwnedTablesLoad) {
    // MM8 numbers texts past MM7's 789 and NPCs past 500, so the loader wrote out of bounds and dropped NPCs.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;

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
    const auto stats = std::make_unique<NPCStats>();
    EXPECT_THROW(stats->InitializeNPCText(Blob::fromString("#\tText\r\n1001\tText\r\n")), std::out_of_range);
}
