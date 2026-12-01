#pragma once

#include <string>
#include <cstdint>

#include "Engine/Evt/EvtContext.h"

struct MM8DateSchedule;

/** Copied live native date bank; separate from periodic map timer vectors and their lifetime. */
MM8DateSchedule snapshotMM8DateSchedule();
/** Checks consumed calendar/dispatch fields before publishing a copied bank. No callbacks or clock changes. */
void restoreMM8DateSchedule(const MM8DateSchedule &schedule);
/** Actual new-session reset only; ordinary map leave/load must preserve the bank. */
void resetMM8DateSchedule();
/** Implements the native first-matching-ID operation with checked dispatch widths before enabling. */
void enableMM8DateTimer(uint32_t nativeId, bool on);

/**
 * @offset 0x4613C4
 */
void initDecorationEvents();

/**
 * @offset 0x46CC4B
 */
void checkDecorationEvents();

/**
 * @param context                       Event to run, and what it runs for.
 * @param startStep                     Step to start from.
 */
void runEvent(EvtContext context, int startStep = 0);

/**
 * @param eventId                       Global event behind an NPC's scripted topic.
 * @return                              Whether the topic is listed in the NPC's dialogue.
 */
bool canShowTopic(int eventId);
bool hasEventHint(int eventId);
std::string getEventHintString(int eventId);

void onMapLoad();
void onMapLeave();
void onTimer();
