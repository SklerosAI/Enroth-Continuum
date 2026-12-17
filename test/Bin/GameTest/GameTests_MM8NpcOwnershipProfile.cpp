#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8MapNoteTestHelpers.h"
#include "MM8ProfileTestHelpers.h"

#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/MM8/MM8SessionRestore.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/MM8NpcState.h"
#include "Engine/Snapshots/MM8SessionHeader.h"
#include "Engine/Snapshots/MM8StagedSession.h"
#include "Engine/Tables/NPCTable.h"

#include "Utility/Exception.h"
#include "Utility/ScopeGuard.h"

namespace {
// Native payload-state fixtures exercise their complete signed storage. They are not earned fame/news effects.
std::array<int32_t, 3> payload(size_t row, bool continued) {
    constexpr std::array<int32_t, 5> values = {INT32_MIN, -1, 0, 1, INT32_MAX};
    const size_t shift = continued ? 1 : 0;
    return {values[(row + shift) % values.size()], values[(row + 1 + shift) % values.size()],
            values[(row + 2 + shift) % values.size()]};
}

std::vector<uint16_t> selectedNews() {
    std::vector<uint16_t> result = {0};
    for (size_t i = 1; i < pNPCStats->pCatchPhrases.size(); ++i)
        if (!pNPCStats->pCatchPhrases[i].empty())
            result.push_back(static_cast<uint16_t>(i));
    if (result.size() < 2)
        throw Exception("NPC ownership proof requires selected original news definitions");
    return result;
}

uint16_t groupValue(size_t group, bool continued, const std::vector<uint16_t> &news) {
    return news[(group + (continued ? 1 : 0)) % news.size()];
}

void seedOwnedState(bool continued) {
    const auto news = selectedNews();
    ASSERT_EQ(pNPCStats->pNPCData.size(), MM8NpcBacking::npcCount);
    for (size_t row = 1; row < pNPCStats->pNPCData.size(); ++row) {
        const auto values = payload(row, continued);
        auto &npc = pNPCStats->pNPCData[row];
        npc.fame = values[0];
        npc.field_24 = values[1];
        npc.newsTopic = values[2];
    }
    for (size_t group = 0; group < pNPCStats->pGroups.size(); ++group)
        pNPCStats->pGroups[group] = groupValue(group, continued, news);
}

void expectOwnedState(const std::vector<NPCData> &records,
                      const std::array<uint16_t, MM8NpcBacking::groupCount> &groups, bool continued, bool afterReload = false) {
    ASSERT_EQ(records.size(), MM8NpcBacking::npcCount);
    const auto news = selectedNews();
    for (size_t row = 1; row < records.size(); ++row) {
        SCOPED_TRACE(row);
        const auto values = payload(row, continued);
        EXPECT_EQ(records[row].fame, values[0]);
        EXPECT_EQ(records[row].field_24, values[1]);
        EXPECT_EQ(records[row].newsTopic, values[2]);
    }
    for (size_t group = 0; group < groups.size(); ++group) {
        SCOPED_TRACE(group);
        // Original out01 OnMapReload event2 steps2/3 select news12 for both groups while quest6 is clear.
        // Every other group must still have its exact saved fixture value.
        const uint16_t expected = afterReload && (group == 12 || group == 13) ? 12 : groupValue(group, continued, news);
        EXPECT_EQ(groups[group], expected);
    }
}

std::unique_ptr<MM8StagedSession> savedNpcState(std::string_view name) {
    auto candidate = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), name,
        engine->_mm8SessionResources->view());
    if (!candidate || candidate->fromBackup)
        throw Exception("NPC ownership proof requires its ordinary primary file");
    return std::move(candidate->session);
}

void expectLive(bool continued, bool afterReload = false) {
    if (afterReload)
        ASSERT_FALSE(pParty->_questBits[static_cast<QuestBit>(6)]); // Select the independently audited native branch.
    expectOwnedState(pNPCStats->pNPCData, pNPCStats->pGroups, continued, afterReload);
    const mm8::MapNotes notes(map_note_test::liveBytes());
    EXPECT_EQ(notes.count(), 1);
    EXPECT_TRUE(notes.at(0).active);
    EXPECT_EQ(notes.at(0).text, continued ? "npc state retained" : "npc state");
}

void expectSaved(std::string_view name, bool continued) {
    const auto saved = savedNpcState(name);
    expectOwnedState(saved->npcs().records, saved->npcs().groups, continued);
    ASSERT_EQ(saved->header().mapName(), "out01.odm");
    ASSERT_FALSE(saved->indoors());
    ASSERT_NE(saved->outdoorDelta(), nullptr);
    const auto &delta = *saved->outdoorDelta();
    ASSERT_TRUE(delta.mapNoteCount);
    EXPECT_EQ(*delta.mapNoteCount, 1);
    EXPECT_NE(delta.mapNotes[0].active, 0);
    EXPECT_EQ(std::string_view(delta.mapNotes[0].text.data()), continued ? "npc state retained" : "npc state");
}

void loadNpcProfile(EngineController &game, std::string_view name, bool continued) {
    const auto saved = savedNpcState(name);
    ASSERT_EQ(saved->header().mapName(), "out01.odm");
    ASSERT_FALSE(saved->party()._questBits[static_cast<QuestBit>(6)]);
    bool observed = false;
    mm8::testing::setRestorePreEventCheckpoint([&] {
        observed = true;
        // Publication must retain all1650 scalar payloads and51 group values before authored load effects.
        ASSERT_NO_FATAL_FAILURE(expectOwnedState(pNPCStats->pNPCData, pNPCStats->pGroups, continued));
        ASSERT_FALSE(pParty->_questBits[static_cast<QuestBit>(6)]);
    });
    ScopeGuard clear([] { mm8::testing::setRestorePreEventCheckpoint({}); });
    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, name));
    EXPECT_TRUE(observed);
}

void protectLoad() {
    engine->config->debug.NoDamage.setValue(true); // Isolated save/input ownership proof, not a combat journey.
}
} // namespace

GAME_TEST(MM8NpcOwnershipProfile, DISABLED_WriteProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    protectLoad();
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(seedOwnedState(false));
    ASSERT_NO_FATAL_FAILURE(map_note_test::addAtCenter(game, "npc state"));
    ASSERT_NO_FATAL_FAILURE(expectLive(false));
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true));
    ASSERT_NO_FATAL_FAILURE(expectSaved("save000.mm8", false));
    ASSERT_NO_FATAL_FAILURE(expectLive(false));
    EXPECT_FALSE(ufs->exists("saves/quicksave0.mm8"));
}

GAME_TEST(MM8NpcOwnershipProfile, DISABLED_ContinueProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    protectLoad();
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    ASSERT_NO_FATAL_FAILURE(expectSaved("save000.mm8", false));
    ASSERT_NO_FATAL_FAILURE(loadNpcProfile(game, "save000.mm8", false));
    ASSERT_NO_FATAL_FAILURE(expectLive(false, true));
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    ASSERT_NO_FATAL_FAILURE(seedOwnedState(true));
    ASSERT_NO_FATAL_FAILURE(map_note_test::open(game));
    const auto note = mm8::MapNotes(map_note_test::liveBytes()).at(0);
    viewparams->sViewCenterX = note.x;
    viewparams->sViewCenterY = note.y;
    viewparams->uMapBookMapZoom = 1536; // Viewport fixture only; retain the original saved note coordinates.
    game.tick();
    ASSERT_NO_FATAL_FAILURE(map_note_test::begin(game));
    EXPECT_EQ(keyboardInputHandler->GetTextInput(), "npc state");
    ASSERT_NO_FATAL_FAILURE(map_note_test::text(game, "npc state retained"));
    ASSERT_NO_FATAL_FAILURE(map_note_test::save(game));
    ASSERT_NO_FATAL_FAILURE(map_note_test::close(game));
    ASSERT_NO_FATAL_FAILURE(expectLive(true));
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick(5); // Complete the ordinary queued quicksave and thumbnail capture.
    ASSERT_TRUE(ufs->exists("saves/quicksave0.mm8"));
    ASSERT_NO_FATAL_FAILURE(expectSaved("quicksave0.mm8", true));
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
}

GAME_TEST(MM8NpcOwnershipProfile, DISABLED_VerifyRetainedProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    protectLoad();
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto quick = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    ASSERT_NO_FATAL_FAILURE(expectSaved("save000.mm8", false));
    ASSERT_NO_FATAL_FAILURE(expectSaved("quicksave0.mm8", true));
    ASSERT_NO_FATAL_FAILURE(loadNpcProfile(game, "quicksave0.mm8", true));
    ASSERT_NO_FATAL_FAILURE(expectLive(true, true));
    ASSERT_NO_FATAL_FAILURE(map_note_test::open(game));
    ASSERT_NO_FATAL_FAILURE(map_note_test::close(game));
    ASSERT_NO_FATAL_FAILURE(expectLive(true, true));
    ASSERT_NO_FATAL_FAILURE(loadNpcProfile(game, "save000.mm8", false));
    ASSERT_NO_FATAL_FAILURE(expectLive(false, true));
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), quick.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
}
