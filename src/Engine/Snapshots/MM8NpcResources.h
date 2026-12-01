#pragma once

#include "MM8NpcState.h"

/**
 * Copies the matching MM8 authored table's 551 canonical rows and explicit ID domains. The provider must have
 * native-zero Fame/TellsNews/NewsTopic defaults; those words have no owned runtime encoding. Allowed IDs come
 * only from pOriginalNPCData, pOriginalGroups, NULL zero and additional caller-validated native definitions.
 * Current live NPC/group values never expand these domains. Duplicate allowed IDs are merged, not enum ranges.
 */
MM8NpcContext makeMM8NpcContext(GameTitle title, const NPCStats &provider, MM8NpcDomains additionalValidatedDomains = {});

/**
 * Explicit NEW-session capture over native-zero pointer/unowned backing. Apply first freezes the authored
 * unowned baseline; only then are current live rows/groups captured through the checked existing owner.
 * Changed canonical names, unowned fields, unsupported domains or non-native shapes refuse before publication.
 * Never substitutes for imported backing. No globals, resource loading, RNG or live state changes occur.
 */
MM8NpcBacking captureMM8NewSessionNpcs(GameTitle title, const NPCStats &provider, MM8NpcDomains additionalValidatedDomains = {});

/** Captures current rows against an already frozen authored context. Never re-derives domains or canonical names. */
MM8NpcBacking captureMM8NewSessionNpcs(const MM8NpcContext &context, const NPCStats &provider);
