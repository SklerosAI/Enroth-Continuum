#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "Engine/Tables/NPCTable.h"

class Blob;

/** Exact retained npcdata.bin/npcgroup.bin owners. No pointer dereference, field interpretation or new save format. */
class MM8NpcBacking {
 public:
    static constexpr size_t npcCount = 551;
    static constexpr size_t npcStride = 76;
    static constexpr size_t groupCount = 51;
    static constexpr size_t npcByteSize = npcCount * npcStride;
    static constexpr size_t groupByteSize = groupCount * 2;

    MM8NpcBacking(const Blob &npcData, const Blob &npcGroups);
    std::span<const std::byte> npcBytes() const { return _npcs; }
    std::span<const std::byte> groupBytes() const { return _groups; }
    uint32_t dword(int nativeNpcId, size_t byteOffset) const;
    void setDword(int nativeNpcId, size_t byteOffset, uint32_t bits);
    uint16_t group(int nativeGroupId) const;
    void setGroup(int nativeGroupId, uint16_t bits);

 private:
    std::vector<std::byte> _npcs;
    std::array<std::byte, groupByteSize> _groups;
};

/** Explicit allowed native IDs, copied from the caller's matching MM8 authored tables. Not enum ordinal ranges. */
struct MM8NpcDomains {
    std::vector<int> portraits;
    std::vector<int> houses;
    std::vector<int> professions;
    std::vector<int> greetings;
    std::vector<uint32_t> topics; // EVT/topic IDs, including explicitly supplied recruitment events; not text-count capped.
    std::vector<uint16_t> news; // Group values are unsigned16, independently of reference signed annotations.
};

/** Copied canonical551-row table and checked ID domains. No globals, borrowed registry pointers or custom-ID mapping. */
class MM8NpcContext {
 public:
    MM8NpcContext(GameTitle title, std::span<const NPCData> authored, MM8NpcDomains domains);

 private:
    friend struct MM8NpcState;
    friend void applyMM8NpcState(const MM8NpcBacking &, const MM8NpcContext &, struct MM8NpcState *);
    friend void captureMM8NpcState(const struct MM8NpcState &, MM8NpcBacking *);
    void validate(const NPCData &npc) const;
    std::vector<NPCData> _authored;
    MM8NpcDomains _domains;
};

/**
 * Detached native NPC owner, heap-backed for small control-thread stacks. An empty default owner is not a native seed.
 * Apply retains original wire/context and freezes unowned runtime fields separately. Caller edits only the proven
 * scalar fields, complete flags and six topics. Custom instances and generated streetNPCs need separate owners.
 */
struct MM8NpcState {
    std::vector<NPCData> records;
    std::array<uint16_t, MM8NpcBacking::groupCount> groups = {};

 private:
    friend void applyMM8NpcState(const MM8NpcBacking &, const MM8NpcContext &, MM8NpcState *);
    friend void captureMM8NpcState(const MM8NpcState &, MM8NpcBacking *);
    std::optional<MM8NpcBacking> _original;
    std::optional<MM8NpcContext> _context;
    std::vector<std::array<int, 3>> _unownedBaseline;
};

/**
 * Stages all551 records and51groups. Row0 requires null saved pointer and neutral runtime sentinel except its owned
 * signed32 UsedSpell counter; all other row0 raw words stay opaque. Rows1..550 bind canonical names regardless of
 * saved pointer. Reputation and UsedSpell retain full signed32 values; Sex supports only canonical0/1. Unproven
 * Fame/TellsNews/NewsTopic retain existing runtime values (or authored defaults).
 */
void applyMM8NpcState(const MM8NpcBacking &src, const MM8NpcContext &context, MM8NpcState *dst);

/**
 * Captures over retained original bytes after checking names, domains, shape and unchanged unowned runtime fields.
 * All pointerDWORDs and unowned wire words survive unchanged. No capture without prior apply; no partial publication.
 */
void captureMM8NpcState(const MM8NpcState &src, MM8NpcBacking *dst);
