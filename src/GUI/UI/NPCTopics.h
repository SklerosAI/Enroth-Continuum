#pragma once

#include <string>
#include <vector>

#include "Engine/Tables/NPCTable.h"
#include "GUI/GUIDialogues.h"

struct MM8NpcTopicEventResult;

std::string npcDialogueOptionString(DialogueId topic, NPCData *npcData);

std::vector<DialogueId> prepareScriptedNPCDialogueTopics(NPCData *npcData);

DialogueId handleScriptedNPCTopicSelection(DialogueId topic, NPCData *npcData);
/** Live callers consume scoped outcomes before refreshing the conversation that invoked the action. */
DialogueId handleScriptedNPCTopicSelection(DialogueId topic, NPCData *npcData, MM8NpcTopicEventResult &result);
std::vector<DialogueId> listNPCDialogueOptions(DialogueId topic);

void selectSpecialNPCTopicSelection(DialogueId topic, NPCData* npcData);

/** Invalidates an MM8 recruit offer when its dialogue closes or changes NPC. */
void cancelMM8RecruitmentOffer();

/** Confirms a current MM8 roster offer. Returns false for an invalid or stale choice. */
bool completeMM8RecruitmentOffer(DialogueId topic, NPCData *npcData);

/** Native MM8 trainer quotes bind retained identity, NPC, topic, window and session epoch. */
void cancelMM8MasteryTrainingOffer();
bool completeMM8MasteryTraining(NPCData *npcData);

/** Native Arena tier confirmations are checked before shared NPC window/index consumers. */
bool completeMM8ArenaSelection(DialogueId topic, NPCData *npcData);

extern int gold_transaction_amount;
