#pragma once

#include <initializer_list>
#include <string_view>
#include <vector>

#include "Engine/MapEnums.h"
#include "Engine/Objects/ItemEnums.h"

class EngineController;

/**
 * Starts a new MM6 game through the party creation screen. Each character takes its first three optional skills and
 * up to three points in every attribute, then the party enters the first map.
 *
 * @param game                          Engine controller of the running test.
 */
void startMM6SideQuestGame(EngineController &game);

/**
 * Runs an event of an outdoor map the way the player does: Space at a wall of the event, from the first place in front
 * of one where Space reaches it, or a click on a decoration of the event. Loads the map first when the party is
 * elsewhere.
 *
 * @param game                          Engine controller of the running test.
 * @param mapName                       Outdoor map of the event, e.g. `oute3.odm`.
 * @param eventId                       Local event.
 */
void useMM6SideQuestOutdoorEvent(EngineController &game, std::string_view mapName, int eventId);

/**
 * Enters a house through the door of an outdoor map event, takes one topic of one person and leaves.
 *
 * @param game                          Engine controller of the running test.
 * @param mapName                       Outdoor map of the door, e.g. `oute3.odm`.
 * @param doorEvent                     Local event of the door. A castle door asks first and is answered yes.
 * @param npcId                         NPC to talk to.
 * @param topicEvent                    Global event behind the topic.
 */
void askMM6SideQuestNpc(EngineController &game, std::string_view mapName, int doorEvent, int npcId, int topicEvent);

/**
 * Clicks the topic of the person an event brought up in an NPC dialogue.
 *
 * @param game                          Engine controller of the running test.
 * @param topicEvent                    Global event behind the topic.
 */
void selectMM6SideQuestDialogueTopic(EngineController &game, int topicEvent);

/**
 * Presses Escape until the party is back in the game view.
 *
 * @param game                          Engine controller of the running test.
 */
void closeMM6SideQuestDialogue(EngineController &game);

/**
 * Enters a dungeon through the door of an outdoor map event and answers yes to the prompt.
 *
 * @param game                          Engine controller of the running test.
 * @param mapName                       Outdoor map of the door.
 * @param doorEvent                     Local event of the door.
 * @param dungeonName                   Map the door leads to.
 */
void enterMM6SideQuestDungeon(EngineController &game, std::string_view mapName, int doorEvent, std::string_view dungeonName);

/**
 * Runs an event of the current indoor map the way the player does: walks onto its pressure plate, stands in front of
 * its wall and presses Space, or clicks its decoration.
 *
 * @param game                          Engine controller of the running test.
 * @param eventId                       Local event.
 */
void useMM6SideQuestIndoorEvent(EngineController &game, int eventId);

/**
 * Stands in front of the door that leads to a pressure plate on the current indoor map, presses Space and walks
 * through it onto the plate.
 *
 * @param game                          Engine controller of the running test.
 * @param doorEvent                     Local event of the door, the wall face of it nearest the plate is used.
 * @param plateEvent                    Local event of the plate.
 */
void walkThroughMM6SideQuestIndoorDoor(EngineController &game, int doorEvent, int plateEvent);

/**
 * @return                              Local event of the indoor floor face the party stands on, or 0 when there's
 *                                      none.
 */
int mm6SideQuestIndoorFloorEvent();

/**
 * Rests the party eight hours at a time by the New Sorpigal stable until a day of the year comes. Fixtures: the trip
 * to New Sorpigal, food for the rests, and no monster breaks a rest.
 *
 * @param game                          Engine controller of the running test.
 * @param day                           One-based day of the 336-day year.
 */
void restMM6SideQuestPartyUntilDay(EngineController &game, int day);

/**
 * Fixture for a quest item the party would find far away, put into the first character's backpack.
 *
 * @param itemId                        Item to add.
 */
void putMM6SideQuestItemInBackpack(ItemId itemId);

/**
 * @param ids                           Quest bits to look at.
 * @return                              The set ones among them.
 */
std::vector<int> mm6SideQuestBits(std::initializer_list<int> ids);

/**
 * @param award                         Award to look for.
 * @return                              Indices of the characters that have the award.
 */
std::vector<int> mm6SideQuestAwardHolders(int award);

/**
 * @param npcId                         NPC to look at.
 * @return                              Global events of the NPC's first three topics.
 */
std::vector<unsigned> mm6SideQuestTopics(int npcId);

/**
 * @param npcId                         NPC to look at.
 * @return                              Whether the NPC travels with the party.
 */
bool isMM6SideQuestNpcHired(int npcId);
