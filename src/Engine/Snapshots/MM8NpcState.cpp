#include "MM8NpcState.h"

#include <algorithm>
#include <bit>
#include <cstring>
#include <limits>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

static size_t npcOffset(int id, size_t offset) {
    if (id < 0 || id >= MM8NpcBacking::npcCount || offset % 4 || offset > MM8NpcBacking::npcStride - 4)
        throw Exception("Native MM8 NPC row/word is outside551x76 backing");
    return static_cast<size_t>(id) * MM8NpcBacking::npcStride + offset;
}

static size_t groupOffset(int id) {
    if (id < 0 || id >= MM8NpcBacking::groupCount)
        throw Exception("Native MM8 NPC group is outside51 words");
    return static_cast<size_t>(id) * 2;
}

MM8NpcBacking::MM8NpcBacking(const Blob &npcData, const Blob &npcGroups) {
    if (npcData.size() != npcByteSize || npcGroups.size() != groupByteSize)
        throw Exception("Native MM8 NPC backing requires41876 NPC bytes and102 group bytes");
    _npcs.resize(npcByteSize);
    std::memcpy(_npcs.data(), npcData.data(), npcByteSize);
    std::memcpy(_groups.data(), npcGroups.data(), groupByteSize);
}

uint32_t MM8NpcBacking::dword(int id, size_t offset) const {
    const size_t pos = npcOffset(id, offset);
    if (_npcs.size() != npcByteSize)
        throw Exception("Native MM8 NPC backing was moved from");
    uint32_t result = 0;
    for (size_t i = 0; i < 4; ++i)
        result |= std::to_integer<uint32_t>(_npcs[pos + i]) << (8 * i);
    return result;
}

void MM8NpcBacking::setDword(int id, size_t offset, uint32_t bits) {
    const size_t pos = npcOffset(id, offset);
    if (_npcs.size() != npcByteSize)
        throw Exception("Native MM8 NPC backing was moved from");
    for (size_t i = 0; i < 4; ++i)
        _npcs[pos + i] = static_cast<std::byte>((bits >> (8 * i)) & 255);
}

uint16_t MM8NpcBacking::group(int id) const {
    const size_t pos = groupOffset(id);
    return std::to_integer<uint16_t>(_groups[pos]) | (std::to_integer<uint16_t>(_groups[pos + 1]) << 8);
}

void MM8NpcBacking::setGroup(int id, uint16_t bits) {
    const size_t pos = groupOffset(id);
    _groups[pos] = static_cast<std::byte>(bits & 255);
    _groups[pos + 1] = static_cast<std::byte>(bits >> 8);
}

static std::array<uint32_t, 6> topics(const NPCData &npc) {
    return {npc.dialogue_1_evt_id, npc.dialogue_2_evt_id, npc.dialogue_3_evt_id,
            npc.dialogue_4_evt_id, npc.dialogue_5_evt_id, npc.dialogue_6_evt_id};
}

static void setTopics(NPCData *npc, const std::array<uint32_t, 6> &values) {
    npc->dialogue_1_evt_id = values[0];
    npc->dialogue_2_evt_id = values[1];
    npc->dialogue_3_evt_id = values[2];
    npc->dialogue_4_evt_id = values[3];
    npc->dialogue_5_evt_id = values[4];
    npc->dialogue_6_evt_id = values[5];
}

static bool neutralSentinel(const NPCData &npc, bool allowUsedSpell = false) {
    const NPCData empty;
    return npc.name.empty() && npc.portraitId == empty.portraitId && npc.flags == empty.flags &&
           npc.house == empty.house && npc.profession == empty.profession && npc.greetingIndex == 0 &&
           !npc.canJoin && npc.rep == 0 && npc.sex == SEX_MALE && (allowUsedSpell || npc.hasUsedAbility == 0) &&
           topics(npc) == topics(empty) && npc.fame == 0 && npc.field_24 == 0 && npc.newsTopic == 0;
}

template<class T>
static void validateDomain(std::vector<T> *values) {
    if (values->empty())
        throw Exception("MM8 NPC domain cannot be empty");
    std::ranges::sort(*values);
    if (std::adjacent_find(values->begin(), values->end()) != values->end())
        throw Exception("MM8 NPC domain contains duplicate IDs");
    for (T value : *values)
        if (static_cast<uint64_t>(value) > static_cast<uint64_t>(INT32_MAX))
            throw Exception("MM8 NPC domain ID exceeds proven nonnegative signed32 semantics");
}

template<class T, class U>
static void requireId(const std::vector<T> &values, U value, std::string_view field) {
    if (static_cast<uint64_t>(value) > static_cast<uint64_t>(std::numeric_limits<T>::max()) ||
        !std::ranges::binary_search(values, static_cast<T>(value)))
        throw Exception("MM8 NPC field has no explicit native definition binding: {} ID {}", field, value);
}

MM8NpcContext::MM8NpcContext(GameTitle title, std::span<const NPCData> authored, MM8NpcDomains domains) {
    if (title != GameTitle::MM8 || authored.size() != MM8NpcBacking::npcCount || !neutralSentinel(authored[0]))
        throw Exception("MM8 NPC context requires551 authored rows and a neutral row0 sentinel");
    validateDomain(&domains.portraits);
    validateDomain(&domains.houses);
    validateDomain(&domains.professions);
    validateDomain(&domains.greetings);
    validateDomain(&domains.topics);
    validateDomain(&domains.news);
    _domains = std::move(domains);
    _authored.assign(authored.begin(), authored.end());
    for (size_t i = 1; i < _authored.size(); ++i)
        validate(_authored[i]);
}

void MM8NpcContext::validate(const NPCData &npc) const {
    if (npc.sex != SEX_MALE && npc.sex != SEX_FEMALE)
        throw Exception("MM8 NPC runtime Sex supports only canonical0/1");
    requireId(_domains.portraits, npc.portraitId, "portrait");
    requireId(_domains.houses, std::to_underlying(npc.house), "house");
    requireId(_domains.professions, std::to_underlying(npc.profession), "profession");
    requireId(_domains.greetings, npc.greetingIndex, "greeting");
    for (uint32_t topic : topics(npc))
        requireId(_domains.topics, topic, "topic");
}

void applyMM8NpcState(const MM8NpcBacking &src, const MM8NpcContext &context, MM8NpcState *dst) {
    if (!dst || context._authored.size() != MM8NpcBacking::npcCount || src.dword(0, 0) != 0 ||
        (!dst->records.empty() && dst->records.size() != MM8NpcBacking::npcCount))
        throw Exception("MM8 NPC projection requires a null row0 pointer and native551 runtime shape");
    MM8NpcState staged = *dst;
    if (staged.records.empty())
        staged.records = context._authored;
    if (!neutralSentinel(staged.records[0], true))
        throw Exception("MM8 NPC row0 only supports its daily ability counter");
    staged._original = src;
    staged._context = context;
    // The native daily clear traverses all551 counters, including the otherwise opaque sentinel row.
    staged.records[0].hasUsedAbility = std::bit_cast<int32_t>(src.dword(0, 68));
    for (int i = 1; i < MM8NpcBacking::npcCount; ++i) {
        NPCData &npc = staged.records[i];
        npc.name = context._authored[i].name;
        npc.portraitId = src.dword(i, 4);
        npc.flags = NpcFlags(src.dword(i, 8));
        // Native save/load copies all551x76 bytes (MM8-Rel.exe45DFF2/45E78C). These three
        // signed payload words have matching runtime storage; no MM6 news/fame semantics or ID domains apply.
        npc.fame = std::bit_cast<int32_t>(src.dword(i, 12));
        npc.rep = std::bit_cast<int32_t>(src.dword(i, 16));
        npc.field_24 = std::bit_cast<int32_t>(src.dword(i, 36));
        npc.newsTopic = std::bit_cast<int32_t>(src.dword(i, 72));
        const uint32_t house = src.dword(i, 20), profession = src.dword(i, 24), greeting = src.dword(i, 28);
        if (house > INT32_MAX || profession > INT32_MAX || greeting > INT32_MAX || src.dword(i, 32) > 1 || src.dword(i, 64) > 1)
            throw Exception("MM8 NPC has unsupported signed field or noncanonical Joins/Sex value");
        npc.house = static_cast<HouseId>(house);
        npc.profession = static_cast<NpcProfession>(profession);
        npc.greetingIndex = static_cast<int>(greeting);
        npc.canJoin = src.dword(i, 32) != 0;
        npc.sex = static_cast<Sex>(src.dword(i, 64));
        npc.hasUsedAbility = std::bit_cast<int32_t>(src.dword(i, 68));
        std::array<uint32_t, 6> values;
        for (size_t topic = 0; topic < values.size(); ++topic)
            values[topic] = src.dword(i, 40 + 4 * topic);
        setTopics(&npc, values);
        context.validate(npc);
    }
    for (int i = 0; i < MM8NpcBacking::groupCount; ++i) {
        staged.groups[i] = src.group(i);
        requireId(context._domains.news, staged.groups[i], "news");
    }
    static_assert(std::is_nothrow_move_assignable_v<MM8NpcState>);
    *dst = std::move(staged);
}

void captureMM8NpcState(const MM8NpcState &src, MM8NpcBacking *dst) {
    if (!dst || !src._original || !src._context || src.records.size() != MM8NpcBacking::npcCount ||
        !neutralSentinel(src.records[0], true))
        throw Exception("MM8 NPC capture needs an applied native owner and unchanged sentinel");
    MM8NpcBacking staged = *src._original;
    const MM8NpcContext &context = *src._context;
    staged.setDword(0, 68, static_cast<uint32_t>(src.records[0].hasUsedAbility));
    for (int i = 1; i < MM8NpcBacking::npcCount; ++i) {
        const NPCData &npc = src.records[i];
        if (npc.name != context._authored[i].name)
            throw Exception("MM8 NPC canonical name was changed");
        context.validate(npc);
        staged.setDword(i, 4, npc.portraitId);
        staged.setDword(i, 8, std::to_underlying(npc.flags));
        staged.setDword(i, 12, static_cast<uint32_t>(npc.fame));
        staged.setDword(i, 16, static_cast<uint32_t>(npc.rep));
        staged.setDword(i, 36, static_cast<uint32_t>(npc.field_24));
        staged.setDword(i, 72, static_cast<uint32_t>(npc.newsTopic));
        staged.setDword(i, 20, std::to_underlying(npc.house));
        staged.setDword(i, 24, std::to_underlying(npc.profession));
        staged.setDword(i, 28, npc.greetingIndex);
        staged.setDword(i, 32, npc.canJoin);
        staged.setDword(i, 64, std::to_underlying(npc.sex));
        staged.setDword(i, 68, static_cast<uint32_t>(npc.hasUsedAbility));
        const auto values = topics(npc);
        for (size_t topic = 0; topic < values.size(); ++topic)
            staged.setDword(i, 40 + 4 * topic, values[topic]);
    }
    for (int i = 0; i < MM8NpcBacking::groupCount; ++i) {
        requireId(context._domains.news, src.groups[i], "news");
        staged.setGroup(i, src.groups[i]);
    }
    static_assert(std::is_nothrow_move_assignable_v<MM8NpcBacking>);
    *dst = std::move(staged);
}
