#include "MM8NpcResources.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

MM8NpcDomains makeMM8NpcHouseDomains(GameTitle title, const IndexedArray<HouseData, HOUSE_FIRST, HOUSE_LAST> &houses) {
    if (title != GameTitle::MM8)
        throw Exception("MM8 NPC house bindings require the selected MM8 house provider");
    MM8NpcDomains result;
    for (HouseId id : houses.indices())
        if (!houses[id].name.empty())
            result.houses.push_back(std::to_underlying(id));
    return result;
}

MM8NpcDomains makeMM8NpcDefinitionDomains(GameTitle title, std::span<const NPCGreeting> greetings,
    std::span<const NPCTopic> topics, std::span<const std::string> news, const IndexedArray<HouseData, HOUSE_FIRST, HOUSE_LAST> &houses) {
    if (title != GameTitle::MM8 || greetings.size() != 206 || topics.size() != 1000 || news.size() != 300)
        throw Exception("MM8 NPC definitions require the selected native greeting, topic and news tables");
    auto result = makeMM8NpcHouseDomains(title, houses);
    for (size_t id = 1; id < greetings.size(); ++id) // Zero is NULL, supplied separately by makeMM8NpcContext.
        if (!greetings[id].pGreeting1.empty() || !greetings[id].pGreeting2.empty())
            result.greetings.push_back(static_cast<int>(id));
    for (size_t id = 1; id < topics.size(); ++id)
        if (!topics[id].pTopic.empty())
            result.topics.push_back(static_cast<uint32_t>(id));
    for (size_t id = 1; id < news.size(); ++id)
        if (!news[id].empty())
            result.news.push_back(static_cast<uint16_t>(id));
    if (result.greetings.empty() || result.topics.empty())
        throw Exception("MM8 selected NPC definitions require populated authored greetings and event labels");
    return result;
}

template<class T>
static void includeNullAndUnique(std::vector<T> *values) {
    values->push_back(0);
    std::ranges::sort(*values);
    values->erase(std::unique(values->begin(), values->end()), values->end());
}

MM8NpcContext makeMM8NpcContext(GameTitle title, const NPCStats &provider, MM8NpcDomains domains) {
    if (title != GameTitle::MM8 || provider.pOriginalNPCData.size() != MM8NpcBacking::npcCount ||
        provider.uNumNewNPCs != MM8NpcBacking::npcCount)
        throw Exception("MM8 NPC resources require the matching native 551-row authored provider");
    for (const NPCData &npc : provider.pOriginalNPCData) {
        if (npc.fame != 0 || npc.field_24 != 0 || npc.newsTopic != 0)
            throw Exception("Fresh MM8 NPC resources require native-zero unowned authored words");
        if (npc.portraitId > INT32_MAX)
            throw Exception("MM8 authored NPC portrait exceeds the supported native ID domain");
        domains.portraits.push_back(static_cast<int>(npc.portraitId));
        domains.houses.push_back(std::to_underlying(npc.house));
        domains.professions.push_back(std::to_underlying(npc.profession));
        domains.greetings.push_back(npc.greetingIndex);
        const std::array topics = {npc.dialogue_1_evt_id, npc.dialogue_2_evt_id, npc.dialogue_3_evt_id,
                                   npc.dialogue_4_evt_id, npc.dialogue_5_evt_id, npc.dialogue_6_evt_id};
        domains.topics.insert(domains.topics.end(), topics.begin(), topics.end());
    }
    domains.news.insert(domains.news.end(), provider.pOriginalGroups.begin(), provider.pOriginalGroups.end());
    includeNullAndUnique(&domains.portraits);
    includeNullAndUnique(&domains.houses);
    includeNullAndUnique(&domains.professions);
    includeNullAndUnique(&domains.greetings);
    includeNullAndUnique(&domains.topics);
    includeNullAndUnique(&domains.news);
    return MM8NpcContext(title, provider.pOriginalNPCData, std::move(domains));
}

MM8NpcBacking captureMM8NewSessionNpcs(GameTitle title, const NPCStats &provider, MM8NpcDomains additionalValidatedDomains) {
    const auto context = makeMM8NpcContext(title, provider, std::move(additionalValidatedDomains));
    return captureMM8NewSessionNpcs(context, provider);
}

MM8NpcBacking captureMM8NewSessionNpcs(const MM8NpcContext &context, const NPCStats &provider) {
    if (provider.pNPCData.size() != MM8NpcBacking::npcCount || provider.uNumNewNPCs != MM8NpcBacking::npcCount)
        throw Exception("Fresh MM8 NPC capture requires all 551 live rows");
    MM8NpcBacking backing(Blob::fromString(std::string(MM8NpcBacking::npcByteSize, '\0')),
                          Blob::fromString(std::string(MM8NpcBacking::groupByteSize, '\0')));
    MM8NpcState staged;
    // The context owns canonical names/domains, independently of any later changes to the original live provider.
    applyMM8NpcState(backing, context, &staged);
    staged.records = provider.pNPCData;
    staged.groups = provider.pGroups;
    captureMM8NpcState(staged, &backing);
    return backing;
}
