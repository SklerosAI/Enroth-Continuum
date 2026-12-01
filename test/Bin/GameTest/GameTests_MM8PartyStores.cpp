#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>

#include "Testing/Game/GameTest.h"

#include "Engine/MM8/MM8Portraits.h"
#include "Engine/Party.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Snapshots/MM8NpcState.h"
#include "Engine/Tables/NPCTable.h"
#include "Engine/Snapshots/MM8PartyFieldProjection.h"
#include "Engine/Snapshots/MM8PartyGlobals.h"

#include "Utility/Memory/Blob.h"

GAME_TEST(MM8PartyStores, DetachedCompositionFitsGameControlStackWithoutPublishing) {
    // Synthetic backing exercises the complete staged owner graph on the bounded game-control stack.
    // It is not a native new-game initializer or a campaign save fixture.
    MM8PartyRecord original(Blob::fromString(std::string(MM8PartyRecord::byteSize, '\0')));
    for (int index = 0; index < MM8PartyRecord::rosterSize; ++index) {
        MM8CharacterRecord character;
        character.setName("Synthetic" + std::to_string(index));
        character.setClassType(CLASS_MM8_KNIGHT);
        character.setBaseLevel(1);
        original.replaceCharacter(index, character);
    }
    const std::array<int, 2> members = {0, 49};
    original.setActiveRosterIndexes(members);
    MM8PartyGlobals globals;
    globals.playingTimeTicks = Time::fromHours(9).ticks();
    replaceMM8PartyGlobals(globals, &original);
    const Party *liveParty = pParty;
    const size_t liveCount = pParty->pCharacters.size();
    const auto liveTime = pParty->GetPlayingTime();
    auto projected = std::make_unique<MM8PartyFieldProjection>(original, mm8::portraitRules(), mm8::liveInventoryContext());
    EXPECT_EQ(projected->party().pCharacters.rosterIdAt(1), 49);
    EXPECT_EQ(projected->party().mm8SpellBooksInGuilds.at(33).size(), 12);
    const auto captured = projected->capture();
    EXPECT_EQ(std::string(reinterpret_cast<const char *>(captured.bytes().data()), captured.bytes().size()),
              std::string(reinterpret_cast<const char *>(original.bytes().data()), original.bytes().size()));
    EXPECT_EQ(pParty, liveParty);
    EXPECT_EQ(pParty->pCharacters.size(), liveCount);
    EXPECT_EQ(pParty->GetPlayingTime(), liveTime);
}

GAME_TEST(MM8NpcState, OwnedAuthoredCatalogBindsAll551NamesWithoutUsingSavedPointers) {
    const auto &authored = pNPCStats->pOriginalNPCData;
    ASSERT_EQ(authored.size(), MM8NpcBacking::npcCount);
    MM8NpcDomains domains;
    domains.portraits = domains.houses = domains.professions = domains.greetings = {0};
    domains.topics = {0};
    domains.news = {0};
    MM8NpcBacking backing(Blob::fromString(std::string(MM8NpcBacking::npcByteSize, '\0')),
                          Blob::fromString(std::string(MM8NpcBacking::groupByteSize, '\0')));
    for (size_t i = 1; i < authored.size(); ++i) {
        const NPCData &npc = authored[i];
        domains.portraits.push_back(npc.portraitId);
        domains.houses.push_back(std::to_underlying(npc.house));
        domains.professions.push_back(std::to_underlying(npc.profession));
        domains.greetings.push_back(npc.greetingIndex);
        backing.setDword(i, 0, 0x12340000 + i); // Synthetic stale pointers, never dereferenced or rewritten.
        backing.setDword(i, 4, npc.portraitId);
        backing.setDword(i, 8, std::to_underlying(npc.flags));
        backing.setDword(i, 20, std::to_underlying(npc.house));
        backing.setDword(i, 24, std::to_underlying(npc.profession));
        backing.setDword(i, 28, npc.greetingIndex);
        backing.setDword(i, 32, npc.canJoin);
        const std::array topics = {npc.dialogue_1_evt_id, npc.dialogue_2_evt_id, npc.dialogue_3_evt_id,
                                   npc.dialogue_4_evt_id, npc.dialogue_5_evt_id, npc.dialogue_6_evt_id};
        for (size_t topic = 0; topic < topics.size(); ++topic) {
            domains.topics.push_back(topics[topic]);
            backing.setDword(i, 40 + 4 * topic, topics[topic]);
        }
    }
    for (size_t i = 0; i < pNPCStats->pGroups.size(); ++i) {
        domains.news.push_back(pNPCStats->pGroups[i]);
        backing.setGroup(i, pNPCStats->pGroups[i]);
    }
    auto unique = [](auto &values) {
        std::ranges::sort(values);
        values.erase(std::unique(values.begin(), values.end()), values.end());
    };
    unique(domains.portraits);
    unique(domains.houses);
    unique(domains.professions);
    unique(domains.greetings);
    unique(domains.topics);
    unique(domains.news);
    MM8NpcContext context(GameTitle::MM8, authored, std::move(domains));
    MM8NpcState projected;
    applyMM8NpcState(backing, context, &projected);
    ASSERT_EQ(projected.records.size(), MM8NpcBacking::npcCount);
    for (size_t i = 1; i < authored.size(); ++i)
        EXPECT_TRUE(projected.records[i].name == authored[i].name) << i;
    MM8NpcBacking captured = backing;
    captureMM8NpcState(projected, &captured);
    EXPECT_TRUE(std::ranges::equal(captured.npcBytes(), backing.npcBytes()));
    EXPECT_TRUE(std::ranges::equal(captured.groupBytes(), backing.groupBytes()));
}
