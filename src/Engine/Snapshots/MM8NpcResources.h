#pragma once

#include <span>
#include <string>

#include "MM8NpcState.h"
#include "Engine/Tables/HouseTable.h"

/**
 * Copies named definitions from the selected MM8 house table, including residences without a service type.
 * Unnamed/default table slots are not definitions. No live NPC values or global provider are consulted.
 */
MM8NpcDomains makeMM8NpcHouseDomains(GameTitle title, const IndexedArray<HouseData, HOUSE_FIRST, HOUSE_LAST> &houses);

/**
 * Copies definitions from the selected static MM8 greeting/topic/news/house tables before live quest edits.
 * Numbered greeting rows can define silence when enabled. News, event labels and house names require text.
 * Topic indices are raw native event IDs, not the one-based question/message text indices. No live NPC is read.
 * Zero remains NULL. Foreign titles, non-native table shapes and undefined nonzero greeting/topic tables refuse.
 */
MM8NpcDomains makeMM8NpcDefinitionDomains(GameTitle title, std::span<const NPCGreeting> greetings,
    std::span<const NPCTopic> topics, std::span<const std::string> news, const IndexedArray<HouseData, HOUSE_FIRST, HOUSE_LAST> &houses,
    bool includeSilentGreetings = false);

/**
 * Copies the matching MM8 authored table's 551 canonical rows and explicit ID domains. Native scalar payloads
 * remain separate from ID meanings. Allowed IDs come
 * only from pOriginalNPCData, pOriginalGroups, NULL zero and additional caller-validated native definitions.
 * Current live NPC/group values never expand these domains. Duplicate allowed IDs are merged, not enum ranges.
 */
MM8NpcContext makeMM8NpcContext(GameTitle title, const NPCStats &provider, MM8NpcDomains additionalValidatedDomains = {});

/**
 * Explicit NEW-session capture over native-zero pointer backing. Current scalar rows/groups are captured against
 * copied canonical names and ID meanings. Changed canonical names, unsupported domains or non-native shapes refuse
 * before publication.
 * Never substitutes for imported backing. No globals, resource loading, RNG or live state changes occur.
 */
MM8NpcBacking captureMM8NewSessionNpcs(GameTitle title, const NPCStats &provider, MM8NpcDomains additionalValidatedDomains = {});

/** Captures current rows against an already frozen authored context. Never re-derives domains or canonical names. */
MM8NpcBacking captureMM8NewSessionNpcs(const MM8NpcContext &context, const NPCStats &provider);
