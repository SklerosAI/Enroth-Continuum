#include "Processor.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Engine/Engine.h"
#include "Engine/Data/HouseEnums.h"
#include "Engine/Localization.h"
#include "Engine/mm7_data.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/LocationFunctions.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/MM6/MM6MapVisit.h"
#include "Engine/MM8/MM8DateRuntime.h"
#include "Engine/MM8/MM8MapTimerRules.h"
#include "Engine/MM8/MM8ClassEventAdmission.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/MM8/MM8PromotionQuest.h"
#include "Engine/Tables/NPCTable.h"
#include "Engine/Tables/DecorationTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Evt/EvtInstruction.h"
#include "Engine/Evt/EvtInterpreter.h"
#include "Engine/Evt/EvtContinuation.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Engine/Party.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/UIDialogue.h"
#include "GUI/UI/UIBranchlessDialogue.h"
#include "GUI/UI/UITransition.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UIStatusBar.h"

#include "Library/Logger/Logger.h"

#include "Utility/Exception.h"
#include "Utility/ScopeGuard.h"

#include "Utility/AcceptanceRed.h"

struct MapTimer {
    Duration interval;
    Duration timeInsideDay;
    Duration altInterval;
    Time alarmTime;
    int eventId = 0;
    int eventStep = 0;
};

static std::vector<EventTrigger> onMapLoadTriggers;
static std::vector<EventTrigger> onMapLeaveTriggers;

static std::vector<MapTimer> onLongTimerTriggers;
static std::vector<MapTimer> onTimerTriggers;

struct MM8PeriodicTimer {
    mm8::MapTimerSpec spec;
    int64_t alarmTicks = 0;
    int eventId = 0;
    int eventStep = 0;
};

static std::vector<MM8PeriodicTimer> mm8PeriodicTimers;
static uint64_t mm8TimerMapEpoch = 0;
static bool mm8FixedTimerBank = false; // Policy is selected when the map bank is registered, like startup hooks.

static void advanceMM8TimerMapEpoch() {
    if (mm8TimerMapEpoch == std::numeric_limits<uint64_t>::max())
        throw Exception("MM8 timer map epoch exhausted");
    ++mm8TimerMapEpoch;
}

static mm8::MapTimerTail &mm8CurrentTimerTail() {
    if (uCurrentlyLoadedLevelType == LEVEL_INDOOR)
        return pIndoor->mm8MapTimerTail;
    if (uCurrentlyLoadedLevelType == LEVEL_OUTDOOR)
        return pOutdoor->mm8MapTimerTail;
    throw Exception("MM8 periodic timer needs a loaded native map owner");
}

static MM8DateRuntime mm8Dates = MM8DateRuntime::fresh(GameTitle::MM8);

MM8DateSchedule snapshotMM8DateSchedule() { return mm8Dates.schedule(); }

void restoreMM8DateSchedule(const MM8DateSchedule &schedule) {
    MM8DateRuntime staged(GameTitle::MM8, schedule);
    validateMM8DateScheduleForRuntime(staged.schedule(), pParty->GetPlayingTime().ticks());
    mm8Dates = std::move(staged);
}

void resetMM8DateSchedule() { mm8Dates = MM8DateRuntime::fresh(GameTitle::MM8); }

void enableMM8DateTimer(uint32_t nativeId, bool on) {
    MM8DateRuntime staged = mm8Dates;
    staged.enable(nativeId, on);
    validateMM8DateScheduleForRuntime(staged.schedule(), pParty->GetPlayingTime().ticks());
    mm8Dates = std::move(staged);
}

static void registerMM8DateTrigger(const EventTrigger &trigger) {
    const auto &ir = engine->_localEventMap.instruction(trigger.eventId, trigger.eventStep);
    const auto &date = ir.data.mm8_date_registration;
    MM8DateRegistration registration;
    registration.idByte = date.id;
    registration.fullYearPlusOne = date.fullYearPlusOne;
    registration.eventId = trigger.eventId;
    registration.triggerStep = trigger.eventStep;
    registration.enableAfter = date.enableAfter;
    std::ranges::copy(date.dateOperands, registration.dateOperands.begin());
    (void)mm8Dates.registerTrigger(registration); // Native full-bank append is a no-op.
}

static std::vector<int> decorationsWithEvents;

// Was in original code and ensures that timers are checked not more often than 30 game seconds.
// Do not needed in practice but can be considered optimization to avoid checking timers too often.
static Time timerGuard;

namespace {

struct PaintingReloadSource {
    MapId map;
    int eventId;
    ItemId item;
    QuestBit takenBit;
    int emptyTextureCog;
    std::string_view emptyTexture;
};

constexpr std::array paintingReloadSources = {
    PaintingReloadSource{MAP_HAUNTED_MANSION, 376, ITEM_QUEST_ANGEL_STATUE_PAINTING,
                         QBIT_ANGEL_STATUE_PAINTING_TAKEN, 15, "t2bs"},
    PaintingReloadSource{MAP_CASTLE_GRYPHONHEART, 377, ITEM_QUEST_ROLAND_IRONFIST_PAINTING,
                         QBIT_ROLAND_PAINTING_TAKEN, 15, "chb1"},
    PaintingReloadSource{MAP_CASTLE_GRYPHONHEART, 378, ITEM_QUEST_ARCHIBALD_IRONFIST_PAINTING,
                         QBIT_ARCHIBALD_PAINTING_TAKEN, 16, "chb1"},
};

constexpr Vec3f originalAvleeRockPosition(-15088, -4288, 208);
constexpr float correctedAvleeRockZ = 148;

constexpr int mountNighonSetupEventId = 1;
constexpr int mountNighonWarlockGroupA = 26;
constexpr int mountNighonWarlockGroupB = 27;

struct MountNighonDoorHalf {
    int model;
    int face;
    int originalEvent;
    int correctedEvent;
    HouseId house;
};

constexpr std::array mountNighonDoorHalves = {
    MountNighonDoorHalf{0, 38, 12, 11, HOUSE_TAVERN_MOUNT_NIGHON},
    MountNighonDoorHalf{12, 17, 10, 9, HOUSE_TRAINING_HALL_MOUNT_NIGHON},
};

const EvtInstruction *originalPaintingEmptyTexture(const PaintingReloadSource &source) {
    if (engine->gameTitle() != GameTitle::MM7 || engine->_currentLoadedMapId != source.map ||
        !engine->_localEventMap.hasEvent(source.eventId))
        return nullptr;

    const std::span<const EvtInstruction> instructions = engine->_localEventMap.function(source.eventId);
    if (instructions.size() != 6 ||
        std::ranges::any_of(instructions, [](const EvtInstruction &instruction) {
            return instruction.opcode == EVENT_OnMapReload;
        }))
        return nullptr;

    const EvtInstruction &gate = engine->_localEventMap.instruction(source.eventId, 0);
    const EvtInstruction &texture = engine->_localEventMap.instruction(source.eventId, 1);
    const EvtInstruction &item = engine->_localEventMap.instruction(source.eventId, 2);
    const EvtInstruction &taken = engine->_localEventMap.instruction(source.eventId, 3);
    const EvtInstruction &exit = engine->_localEventMap.instruction(source.eventId, 4);
    const int textureCount = std::ranges::count(instructions, EVENT_SetTexture, &EvtInstruction::opcode);
    if (gate.opcode != EVENT_Compare || gate.target_step != 4 ||
        gate.data.variable_descr.type != VAR_QBits_QuestsDone ||
        gate.data.variable_descr.value != std::to_underlying(source.takenBit) ||
        texture.opcode != EVENT_SetTexture || texture.data.sprite_texture_descr.cog != source.emptyTextureCog ||
        texture.str != source.emptyTexture || textureCount != 1 ||
        item.opcode != EVENT_Add || item.data.variable_descr.type != VAR_PlayerItemInHands ||
        item.data.variable_descr.value != std::to_underlying(source.item) ||
        taken.opcode != EVENT_Add || taken.data.variable_descr.type != VAR_QBits_QuestsDone ||
        taken.data.variable_descr.value != std::to_underlying(source.takenBit) || exit.opcode != EVENT_Exit)
        return nullptr;
    return &texture;
}

void restoreTakenPaintingTextures() {
    for (const PaintingReloadSource &source : paintingReloadSources) {
        if (!pParty->_questBits[source.takenBit])
            continue;
        if (const EvtInstruction *texture = originalPaintingEmptyTexture(source))
            setTexture(texture->data.sprite_texture_descr.cog, texture->str);
    }
}

void correctOriginalAvleeFlyingRock() {
    if (engine->gameTitle() != GameTitle::MM7 || engine->_currentLoadedMapId != MAP_AVLEE)
        return;

    LevelDecoration *candidate = nullptr;
    for (LevelDecoration &decoration : pLevelDecorations) {
        if (decoration.vPosition.x != originalAvleeRockPosition.x ||
            decoration.vPosition.y != originalAvleeRockPosition.y)
            continue;
        if (candidate)
            return; // A duplicate coordinate is custom data, so leave both untouched.
        candidate = &decoration;
    }
    if (!candidate || candidate->uDecorationDescID != DECORATION_ROCK_110 ||
        pDecorationTable->decoration(candidate->uDecorationDescID)->internalName != "rock01" ||
        candidate->uFlags != LevelDecorationFlags() || candidate->vPosition != originalAvleeRockPosition ||
        candidate->_yawAngle != 0 || candidate->uCog != 0 || candidate->uEventID != 0 ||
        candidate->uTriggerRange != 0 || candidate->eventVarId != -75)
        return;

    bool onWater = false;
    int faceId = -1;
    const float floor = ODM_GetFloorLevel(candidate->vPosition, &onWater, &faceId);
    if (onWater || floor != correctedAvleeRockZ)
        return;
    candidate->vPosition.z = floor;
}

bool hasMountNighonHouseInstruction(std::span<const EvtInstruction> instructions, int step,
                                    EvtOpcode opcode, HouseId house = HOUSE_INVALID) {
    return std::ranges::any_of(instructions, [=](const EvtInstruction &instruction) {
        return instruction.step == step && instruction.opcode == opcode &&
               (opcode != EVENT_SpeakInHouse || instruction.data.house_id == house);
    });
}

bool hasOriginalMountNighonDoorEvents(const MountNighonDoorHalf &source) {
    if (!engine->_localEventMap.hasEvent(source.originalEvent) ||
        !engine->_localEventMap.hasEvent(source.correctedEvent))
        return false;

    const std::span<const EvtInstruction> original = engine->_localEventMap.function(source.originalEvent);
    const std::span<const EvtInstruction> corrected = engine->_localEventMap.function(source.correctedEvent);
    return original.size() == 3 && corrected.size() == 2 &&
           hasMountNighonHouseInstruction(original, 0, EVENT_Exit) &&
           hasMountNighonHouseInstruction(original, 1, EVENT_SpeakInHouse, source.house) &&
           hasMountNighonHouseInstruction(corrected, 0, EVENT_SpeakInHouse, source.house);
}

void correctOriginalMountNighonDoorHalves() {
    if (engine->gameTitle() != GameTitle::MM7 || engine->_currentLoadedMapId != MAP_MOUNT_NIGHON)
        return;

    for (const MountNighonDoorHalf &source : mountNighonDoorHalves) {
        if (!hasOriginalMountNighonDoorEvents(source) || source.model >= std::ssize(pOutdoor->pBModels))
            continue;
        const BSPModel &model = pOutdoor->pBModels[source.model];
        if (source.face >= std::ssize(model.faces))
            continue;
        BLVFace &face = pOutdoor->faces[model.faces[source.face]];
        if (face.eventId != source.originalEvent || !face.Clickable())
            continue;
        face.eventId = source.correctedEvent;
    }
}

bool isOriginalMountNighonFactionSetup() {
    if (engine->gameTitle() != GameTitle::MM7 || engine->_currentLoadedMapId != MAP_MOUNT_NIGHON ||
        !engine->_localEventMap.hasEvent(mountNighonSetupEventId))
        return false;

    const std::span<const EvtInstruction> instructions =
        engine->_localEventMap.function(mountNighonSetupEventId);
    if (instructions.size() != 7)
        return false;

    const auto hasInstruction = [instructions](int step, EvtOpcode opcode) {
        return std::ranges::any_of(instructions, [=](const EvtInstruction &instruction) {
            return instruction.step == step && instruction.opcode == opcode;
        });
    };
    const bool hasTownPortalGate = std::ranges::any_of(instructions, [](const EvtInstruction &instruction) {
        return instruction.step == 1 && instruction.target_step == 3 && instruction.opcode == EVENT_Compare &&
               instruction.data.variable_descr.type == VAR_QBits_QuestsDone &&
               instruction.data.variable_descr.value == std::to_underlying(QBIT_TOWN_PORTAL_TO_MOUNT_NIGHON);
    });
    const bool hasTownPortalUnlock = std::ranges::any_of(instructions, [](const EvtInstruction &instruction) {
        return instruction.step == 2 && instruction.opcode == EVENT_Add &&
               instruction.data.variable_descr.type == VAR_QBits_QuestsDone &&
               instruction.data.variable_descr.value == std::to_underlying(QBIT_TOWN_PORTAL_TO_MOUNT_NIGHON);
    });
    const bool hasWildernessAggression = std::ranges::any_of(instructions, [](const EvtInstruction &instruction) {
        return instruction.step == 3 && instruction.opcode == EVENT_ToggleActorGroupFlag &&
               instruction.data.actor_flag_descr.id == 5 &&
               instruction.data.actor_flag_descr.attr == ACTOR_AGGRESSOR &&
               instruction.data.actor_flag_descr.is_set;
    });
    const bool hasPatchedFactionWrite = std::ranges::any_of(instructions, [](const EvtInstruction &instruction) {
        return instruction.opcode == EVENT_ChangeGroupAlly;
    });
    return hasInstruction(0, EVENT_OnMapReload) && hasTownPortalGate &&
           hasTownPortalUnlock && hasWildernessAggression &&
           hasInstruction(4, EVENT_Exit) && hasInstruction(5, EVENT_Exit) && !hasPatchedFactionWrite;
}

void correctOriginalMountNighonWarlockFaction() {
    if (!isOriginalMountNighonFactionSetup())
        return;

    for (Actor &actor : pActors) {
        if (actor.group == mountNighonWarlockGroupA || actor.group == mountNighonWarlockGroupB)
            actor.hostilityGroup = MONSTER_TYPE_WARLOCK;
    }
}

} // namespace

void initDecorationEvents() {
    DecorationId id = pDecorationTable->decorationId("Event Trigger");

    decorationsWithEvents.clear();
    for (int i = 0; i < pLevelDecorations.size(); ++i) {
        if (pLevelDecorations[i].uDecorationDescID == id) {
            decorationsWithEvents.push_back(i);
        }
    }
}

void checkDecorationEvents() {
    for (int decorationId : decorationsWithEvents) {
        const LevelDecoration &decoration = pLevelDecorations[decorationId];

        if (decoration.uFlags & LEVEL_DECORATION_TRIGGERED_BY_TOUCH)
            if ((decoration.vPosition - pParty->pos).length() < decoration.uTriggerRange)
                runEvent(EvtContext(EVT_SOURCE_MAP, decoration.uEventID, Pid(OBJECT_Decoration, decorationId)));

        if (decoration.uFlags & LEVEL_DECORATION_TRIGGERED_BY_MONSTER)
            for (const Actor &actor : pActors)
                if ((decoration.vPosition - actor.pos).length() < decoration.uTriggerRange)
                    runEvent(EvtContext(EVT_SOURCE_MAP, decoration.uEventID));

        if (decoration.uFlags & LEVEL_DECORATION_TRIGGERED_BY_OBJECT)
            for (const SpriteObject &object : pSpriteObjects)
                if ((decoration.vPosition - object.vPosition).length() < decoration.uTriggerRange)
                    runEvent(EvtContext(EVT_SOURCE_MAP, decoration.uEventID));
    }
}

static void registerTimerTriggers(EvtOpcode triggerType, std::vector<MapTimer> *triggers) {
    std::vector<EventTrigger> timerTriggers = engine->_localEventMap.enumerateTriggers(triggerType);

    // TODO(Nik-RE-dev): using time of last visit will help timers only slightly because each map leaving resets it.
    //                   To support fair timers they need to be saved directly.
    Time levelLastVisit = uCurrentlyLoadedLevelType == LEVEL_INDOOR ? pIndoor->lastVisitTime : pOutdoor->lastVisitTime;

    triggers->clear();
    for (EventTrigger &trigger : timerTriggers) {
        MapTimer timer;
        EvtInstruction ir = engine->_localEventMap.instruction(trigger.eventId, trigger.eventStep);

        if (ir.data.timer_descr.alt_halfmin_interval) {
            // Alternative interval is defined in terms of half-minutes
            timer.altInterval = Duration::fromSeconds(ir.data.timer_descr.alt_halfmin_interval * 30);
            timer.alarmTime = pParty->GetPlayingTime() + timer.altInterval;
        } else {
            if (ir.data.timer_descr.is_yearly) {
                timer.interval = Duration::fromYears(1);
            } else if (ir.data.timer_descr.is_monthly) {
                timer.interval = Duration::fromDays(28);
            } else if (ir.data.timer_descr.is_weekly) {
                timer.interval = Duration::fromDays(7);
            } else {
                // Interval is daily with exact time of day
                timer.interval = Duration::fromDays(1);
                timer.timeInsideDay = Duration::fromHours(ir.data.timer_descr.daily_start_hour);
                timer.timeInsideDay += Duration::fromMinutes(ir.data.timer_descr.daily_start_minute);
                timer.timeInsideDay += Duration::fromSeconds(ir.data.timer_descr.daily_start_second);
            }

            if (engine->gameTitle() == GameTitle::MM6 && engine->config->gameplay.FixMapTimers.value()) {
                const auto firings = mm6::mapTimerFirings().find(pMapTable->pInfos[engine->_currentLoadedMapId].fileName);
                const Time lastFiring = firings == mm6::mapTimerFirings().end() ? Time() : firings->second[mm6::mapTimerIntervalIndex(timer.interval)];
                timer.alarmTime = mm6::mapTimerFirstAlarmAfterLastFiring(triggerType, timer.interval, timer.timeInsideDay, levelLastVisit,
                                                                         lastFiring, pParty->GetPlayingTime());
            } else if (engine->gameTitle() == GameTitle::MM6) {
                timer.alarmTime = mm6::mapTimerFirstAlarm(triggerType, timer.interval, timer.timeInsideDay, levelLastVisit,
                                                          pParty->GetPlayingTime());
            } else if (timer.interval == Duration::fromDays(1)) {
                if (levelLastVisit) {
                    // Calculate alarm time inside last visit day
                    timer.alarmTime = Time::fromDays(levelLastVisit.toDays()) + timer.timeInsideDay;
                    if (timer.alarmTime < levelLastVisit) {
                        // Last visit time already passed alarm time inside that day so move alarm to next day
                        timer.alarmTime = timer.alarmTime + Duration::fromDays(1);
                    }
                } else {
                    // Set alarm time to zero because it must always fire
                    timer.alarmTime = Time();
                }
            } else {
                if (levelLastVisit) {
                    timer.alarmTime = levelLastVisit + timer.interval;
                } else {
                    // Without last visit all timers must fire immediately
                    timer.alarmTime = pParty->GetPlayingTime();
                }
            }

            assert(timer.interval > 0_ticks);
        }
        timer.eventId = trigger.eventId;
        timer.eventStep = trigger.eventStep;

        triggers->push_back(timer);
    }
}

static void registerFixedMM8PeriodicTimer(const EventTrigger &trigger, const EvtInstruction &ir) {
    const auto &description = ir.data.timer_descr;
    const auto sourceByte = [](int value) {
        if (value < 0 || value > UINT8_MAX)
            throw Exception("MM8 periodic timer operand exceeds its native source byte");
        return static_cast<uint8_t>(value);
    };
    if (description.alt_halfmin_interval < 0 || description.alt_halfmin_interval > UINT16_MAX)
        throw Exception("MM8 alternate timer exceeds its native source word");
    MM8PeriodicTimer timer;
    timer.spec.onLongTimer = ir.opcode == EVENT_OnLongTimer;
    timer.spec.eachYear = description.is_yearly;
    timer.spec.eachMonth = description.is_monthly;
    timer.spec.eachWeek = description.is_weekly;
    timer.spec.hour = sourceByte(description.daily_start_hour);
    timer.spec.minute = sourceByte(description.daily_start_minute);
    timer.spec.second = sourceByte(description.daily_start_second);
    timer.spec.alternateHalfMinutes = static_cast<uint16_t>(description.alt_halfmin_interval);
    const Time now = pParty->GetPlayingTime();
    if (timer.spec.alternateHalfMinutes) {
        timer.alarmTicks = (now + Duration::fromSeconds(timer.spec.alternateHalfMinutes * 30)).ticks();
    } else {
        const Time lastVisit = uCurrentlyLoadedLevelType == LEVEL_INDOOR ? pIndoor->lastVisitTime : pOutdoor->lastVisitTime;
        timer.alarmTicks = mm8::fixedMapTimerFirstAlarm(timer.spec, mm8CurrentTimerTail(), lastVisit.ticks(), now.ticks());
    }
    timer.eventId = trigger.eventId;
    timer.eventStep = trigger.eventStep;
    mm8PeriodicTimers.push_back(timer);
}

static bool pollFixedMM8PeriodicTimers() {
    const uint64_t epoch = mm8TimerMapEpoch;
    for (size_t index = 0; index < mm8PeriodicTimers.size(); ++index) {
        if (epoch != mm8TimerMapEpoch)
            return false;
        // No vector reference or iterator survives runEvent, which may clear/rebuild the entire map bank.
        MM8PeriodicTimer timer = mm8PeriodicTimers[index];
        const int64_t now = pParty->GetPlayingTime().ticks();
        if (static_cast<uint64_t>(now) < static_cast<uint64_t>(timer.alarmTicks))
            continue; // Native due comparison is unsigned, including a borrowed negative signed alarm carrier.
        auto tail = mm8CurrentTimerTail();
        if (timer.spec.alternateHalfMinutes) {
            timer.alarmTicks = (pParty->GetPlayingTime() + Duration::fromSeconds(timer.spec.alternateHalfMinutes * 30)).ticks();
        } else {
            timer.alarmTicks = mm8::fixedMapTimerNextAlarm(timer.spec, timer.alarmTicks, now);
            if (timer.spec.onLongTimer)
                tail = mm8::withMapTimerFiring(tail, timer.spec, now);
        }
        // All fallible work precedes publication. Native callback sees the new alarm and retained firing word.
        mm8PeriodicTimers[index] = timer;
        mm8CurrentTimerTail() = tail;
        runEvent(EvtContext(EVT_SOURCE_MAP, timer.eventId), timer.eventStep + 1);
        if (epoch != mm8TimerMapEpoch)
            return false; // A real leave/reload ends this old-map poll. Do not dispatch its dates on a new map.
    }
    return true;
}

static uint64_t mm8ConversationSerial = 0;
static uint64_t mm8ActiveConversation = 0;
static uint64_t mm8ExecutionRevision = 0;

uint64_t mm8EventExecutionRevision() noexcept {
    return mm8ExecutionRevision;
}

void noteMM8EventExecution() {
    if (mm8ExecutionRevision == std::numeric_limits<uint64_t>::max())
        throw Exception("MM8 event execution revision exhausted");
    ++mm8ExecutionRevision;
}

uint64_t beginMM8NpcConversation() {
    if (!engine || engine->gameTitle() != GameTitle::MM8)
        return 0;
    if (mm8ConversationSerial == std::numeric_limits<uint64_t>::max())
        throw Exception("MM8 NPC conversation generation exhausted");
    mm8ActiveConversation = ++mm8ConversationSerial;
    return mm8ActiveConversation;
}

void endMM8NpcConversation(uint64_t generation) {
    if (generation && mm8ActiveConversation == generation)
        mm8ActiveConversation = 0;
}

uint64_t currentMM8NpcConversationGeneration() noexcept {
    return mm8ActiveConversation;
}

bool isMM8NpcConversationSuperseded(uint64_t generation) {
    return engine && engine->gameTitle() == GameTitle::MM8 && generation && mm8ActiveConversation &&
        generation != mm8ActiveConversation;
}

bool isCurrentMM8NpcConversation(uint64_t generation) {
    return engine && engine->gameTitle() == GameTitle::MM8 && generation && generation == mm8ActiveConversation;
}

static int mm8NpcTopicEvent(const NPCData &npc, int topicSlot) {
    const std::array<unsigned int, 6> events = {npc.dialogue_1_evt_id, npc.dialogue_2_evt_id, npc.dialogue_3_evt_id,
        npc.dialogue_4_evt_id, npc.dialogue_5_evt_id, npc.dialogue_6_evt_id};
    return topicSlot >= 0 && topicSlot < 6 ? events[topicSlot] : 0;
}

static bool currentMM8NpcSurface(const NPCData &npc, int nativeNpcId, MM8NpcTopicSurface *surface, int *houseId) {
    if (current_screen_type == SCREEN_NPC_DIALOGUE && speakingNpcId == nativeNpcId) {
        *surface = MM8NpcTopicSurface::STREET;
        *houseId = 0;
        return true; // Initial street topic construction precedes publication of pDialogueWindow.
    }
    if (current_screen_type == SCREEN_HOUSE && window_SpeakInHouse && currentHouseNpc >= 0 &&
        std::cmp_less(currentHouseNpc, houseNpcs.size()) && houseNpcs[currentHouseNpc].npc == &npc) {
        *surface = MM8NpcTopicSurface::HOUSE;
        *houseId = std::to_underlying(window_SpeakInHouse->houseId());
        return *houseId > 0;
    }
    return false;
}

std::optional<EvtContext> makeMM8NpcTopicContext(const NPCData &npc, int topicSlot) {
    if (!engine || engine->gameTitle() != GameTitle::MM8 || !engine->_mm8SessionResources || !pNPCStats ||
        engine->_currentLoadedMapId == MAP_INVALID || !mm8ActiveConversation)
        return std::nullopt;
    int nativeNpcId = -1;
    for (size_t index = 0; index < pNPCStats->pNPCData.size(); ++index)
        if (&pNPCStats->pNPCData[index] == &npc) {
            nativeNpcId = index;
            break;
        }
    MM8NpcTopicSurface surface;
    int houseId = 0;
    const int eventId = mm8NpcTopicEvent(npc, topicSlot);
    if (nativeNpcId < 0 || eventId <= 0 || !currentMM8NpcSurface(npc, nativeNpcId, &surface, &houseId))
        return std::nullopt;
    EvtContext result(EVT_SOURCE_GLOBAL, eventId);
    result.mm8NpcTopic = MM8NpcTopicProvenance{nativeNpcId, surface, houseId, std::to_underlying(npc.house),
        static_cast<int>(std::to_underlying(engine->_currentLoadedMapId)), topicSlot, eventId,
        engine->_mm8SessionResources->generation(), mm8SessionBackingGeneration(), mm8ActiveConversation};
    return result;
}

static bool currentMM8NpcTopicValues(const MM8NpcTopicProvenance &provided) {
    if (!engine || engine->gameTitle() != GameTitle::MM8 || !engine->_mm8SessionResources || !pNPCStats ||
        provided.nativeNpcId < 0 || std::cmp_greater_equal(provided.nativeNpcId, pNPCStats->pNPCData.size()) ||
        provided.expectedEventId < 0 || provided.loadedMapId <= 0 ||
        provided.loadedMapId != std::to_underlying(engine->_currentLoadedMapId) ||
        provided.resourceGeneration != engine->_mm8SessionResources->generation() ||
        provided.sessionGeneration != mm8SessionBackingGeneration())
        return false;
    const auto &npc = pNPCStats->pNPCData[provided.nativeNpcId];
    return provided.topicSlot >= 0 && provided.topicSlot < 6 &&
        provided.expectedEventId == mm8NpcTopicEvent(npc, provided.topicSlot) &&
        provided.npcHouseId == std::to_underlying(npc.house);
}

bool isCurrentMM8NpcTopicContext(const EvtContext &context) {
    if (!context.mm8NpcTopic || context.source != EVT_SOURCE_GLOBAL || context.duringMapLoad || context.objectPid != Pid() ||
        context.actingCharacterIndex != -1 || !currentMM8NpcTopicValues(*context.mm8NpcTopic))
        return false;
    const auto &provided = *context.mm8NpcTopic;
    if (provided.expectedEventId <= 0 || provided.expectedEventId != context.eventId ||
        !provided.conversationGeneration || provided.conversationGeneration != mm8ActiveConversation)
        return false;
    const auto &npc = pNPCStats->pNPCData[provided.nativeNpcId];
    MM8NpcTopicSurface surface;
    int houseId = 0;
    return currentMM8NpcSurface(npc, provided.nativeNpcId, &surface, &houseId) &&
        provided.surface == surface && provided.surfaceHouseId == houseId;
}

static bool sameMM8NpcEventContext(const EvtContext &left, const EvtContext &right) {
    return left.source == right.source && left.eventId == right.eventId && left.objectPid == right.objectPid &&
        left.duringMapLoad == right.duringMapLoad && left.actingCharacterIndex == right.actingCharacterIndex &&
        left.mm8NpcTopic == right.mm8NpcTopic;
}

struct MM8NpcEventDispatchAuthority {
    EvtContext context;
    bool active = true;
};

bool isActiveMM8NpcTopicDispatch(const EvtContext &context) {
    const auto &authority = context._mm8NpcDispatch;
    return authority && authority->active && sameMM8NpcEventContext(context, authority->context) &&
        isCurrentMM8NpcTopicContext(context);
}

struct MM8NpcTopicContinuationReceipt {
    EvtContext context; // Immutable actual NPC event origin.
    MM8NpcTopicProvenance yielded; // Independent live NPC/topic/house/map fences captured at this yield.
    int step;
    uint64_t conversationSerial;
    bool claimed = false;
    bool consumed = false;
};

struct MM8NpcTopicContinuationOwner::State {
    std::shared_ptr<MM8NpcTopicContinuationReceipt> receipt;
    Surface surface;
    bool readyToResume = false;
    bool resumedSuccessfully = false;
};

EvtContinuation makeEvtContinuation(EvtContext context, int step) {
    auto authority = context._mm8NpcDispatch;
    context._mm8NpcDispatch.reset();
    EvtContinuation result(context, step);
    if (!context.mm8NpcTopic)
        return result;
    if (!authority || !authority->active || !sameMM8NpcEventContext(context, authority->context) || step < 0 ||
        !engine || !engine->_mm8SessionResources || !pNPCStats)
        return result; // An arbitrary saved context cannot mint a pending resume authority.
    auto provided = *result.context.mm8NpcTopic;
    if (provided.nativeNpcId < 0 || std::cmp_greater_equal(provided.nativeNpcId, pNPCStats->pNPCData.size()) ||
        provided.resourceGeneration != engine->_mm8SessionResources->generation() ||
        provided.sessionGeneration != mm8SessionBackingGeneration() || provided.conversationGeneration != mm8ConversationSerial)
        return result;
    const auto &npc = pNPCStats->pNPCData[provided.nativeNpcId];
    // Earlier instructions can legitimately move the NPC or replace its topic before yielding.
    provided.expectedEventId = mm8NpcTopicEvent(npc, provided.topicSlot);
    provided.npcHouseId = std::to_underlying(npc.house);
    provided.loadedMapId = std::to_underlying(engine->_currentLoadedMapId);
    if (!currentMM8NpcTopicValues(provided))
        return result;
    result._mm8NpcReceipt = std::make_shared<MM8NpcTopicContinuationReceipt>(
        MM8NpcTopicContinuationReceipt{result.context, provided, step, mm8ConversationSerial});
    return result;
}

MM8NpcTopicContinuationOwner::MM8NpcTopicContinuationOwner(const EvtContinuation &continuation, Surface surface) {
    const auto &receipt = continuation._mm8NpcReceipt;
    if (!receipt || receipt->claimed || receipt->consumed || continuation.step != receipt->step ||
        !sameMM8NpcEventContext(continuation.context, receipt->context) ||
        receipt->conversationSerial != mm8ConversationSerial || !currentMM8NpcTopicValues(receipt->yielded))
        return;
    _state = std::make_unique<State>(receipt, surface);
    receipt->claimed = true;
}

MM8NpcTopicContinuationOwner::~MM8NpcTopicContinuationOwner() {
    if (_state)
        _state->receipt->consumed = true;
}

namespace {
enum class EventInvocation { FRESH, OWNED_CONTINUATION };
} // namespace

bool isMM8ClassEventAdmitted(const EvtContext &context) {
    if (!engine || engine->gameTitle() != GameTitle::MM8 || !context.eventId)
        return true;
    const auto &program = context.source == EVT_SOURCE_GLOBAL ? engine->_globalEventMap : engine->_localEventMap;
    if (!program.hasEvent(context.eventId))
        return true;
    const auto &function = program.function(context.eventId);
    if (!mm8::writesNativeClass(function))
        return true;
    if (!pParty || pParty->pCharacters.gameTitle() != GameTitle::MM8)
        return false;
    std::vector<uint8_t> registered;
    registered.reserve(pParty->pCharacters.rosterSize());
    for (const auto &character : pParty->pCharacters.roster())
        registered.push_back(character.mm8ClassForm.has_value());
    std::vector<size_t> occupied;
    occupied.reserve(pParty->pCharacters.size());
    for (size_t slot = 0; slot < pParty->pCharacters.size(); ++slot)
        occupied.push_back(pParty->pCharacters.rosterIdAt(slot));
    return mm8::admitsNativeClassEvent(function, registered, occupied, engine->config->gameplay.FixMM8EmptyEventTargets.value());
}

static MM8NpcTopicEventResult executeEvent(EvtContext context, int startStep, EventInvocation invocation) {
    if (engine && engine->gameTitle() == GameTitle::MM8)
        noteMM8EventExecution();
    auto scoped = mm8::tryPromotionQuest(context, startStep);
    if (scoped.scopedPromotionHandled)
        return scoped;
    if (!isMM8ClassEventAdmitted(context)) {
        engine->_statusBar->setEvent("This class-changing event is unavailable for the current party.");
        // The existing handled flag also stops the ordinary NPC UI tail on structural refusal. No post-context
        // or new dispatch authority is issued. The audited adapter above remains the only registered quest writer.
        return {true, std::nullopt};
    }
    if (invocation == EventInvocation::FRESH && context.mm8NpcTopic && startStep == 0)
        current_npc_text.clear(); // An owned continuation can also target step0; it must retain the current reply.
    if (!context.eventId) {
        engine->_statusBar->nothingHere();
        return {};
    }
    EvtInterpreter interpreter;
    MM_TRACE("Executing event starting from step {}", startStep);
    interpreter.prepare(context);
    if (!interpreter.isValid()) {
        MM_WARNING("Face has invalid event ID");
        engine->_statusBar->nothingHere();
        return {};
    }
    if (interpreter.execute(startStep) == EVT_TRANSITION_STARTED)
        onMapLeave();
    return {};
}

MM8NpcTopicEventResult runEventWithResult(EvtContext context, int startStep) {
    context._mm8NpcDispatch.reset(); // Only this gateway can issue a new actual dispatch, never a supplied copy.
    if (context.mm8NpcTopic && (startStep != 0 || !isCurrentMM8NpcTopicContext(context))) {
        auto scoped = mm8::tryPromotionQuest(context, startStep);
        if (scoped.scopedPromotionHandled)
            return scoped;
        engine->_statusBar->setEvent("This conversation is no longer available.");
        return {};
    }
    if (!context.mm8NpcTopic)
        return executeEvent(context, startStep, EventInvocation::FRESH);
    auto authority = std::make_shared<MM8NpcEventDispatchAuthority>(context);
    context._mm8NpcDispatch = authority;
    ScopeGuard finish([&] { authority->active = false; });
    return executeEvent(context, startStep, EventInvocation::FRESH);
}

void runEvent(EvtContext context, int startStep) {
    (void)runEventWithResult(std::move(context), startStep);
}

bool MM8NpcTopicContinuationOwner::valid() const {
    return _state && !_state->receipt->consumed;
}

bool MM8NpcTopicContinuationOwner::consume(const EvtContinuation &continuation) {
    if (!valid())
        return false;
    auto &receipt = *_state->receipt;
    receipt.consumed = true; // Copied/replayed/tampered pending leases cannot retry after this attempt.
    bool pendingOwner = false;
    if (_state->surface == Surface::BRANCHLESS && pGUIWindow_BranchlessDialogue) {
        const auto current = pGUIWindow_BranchlessDialogue->continuation();
        pendingOwner = current && current->_mm8NpcReceipt == _state->receipt;
    } else if (_state->surface == Surface::ENTRY_EXIT && pDialogueWindow && pDialogueWindow->eWindowType == WINDOW_INDOOR_ENTRY_EXIT) {
        const auto current = static_cast<GUIWindow_IndoorEntryExit *>(pDialogueWindow.get())->continuation();
        pendingOwner = current._mm8NpcReceipt == _state->receipt;
    }
    if (!pendingOwner || continuation._mm8NpcReceipt != _state->receipt || continuation.step != receipt.step ||
        !sameMM8NpcEventContext(continuation.context, receipt.context) || receipt.conversationSerial != mm8ConversationSerial ||
        !currentMM8NpcTopicValues(receipt.yielded)) {
        engine->_statusBar->setEvent("This conversation is no longer available.");
        return false;
    }
    if (!isMM8ClassEventAdmitted(receipt.context)) {
        engine->_statusBar->setEvent("This class-changing event is unavailable for the current party.");
        return false; // One-shot attempt consumed before a transition can copy destinations or play its sounds.
    }
    _state->readyToResume = true;
    return true;
}

bool MM8NpcTopicContinuationOwner::resume() {
    if (!_state || !_state->readyToResume)
        return false;
    _state->readyToResume = false;
    const auto &receipt = *_state->receipt;
    if (receipt.conversationSerial != mm8ConversationSerial || current_screen_type != SCREEN_GAME ||
        !currentMM8NpcTopicValues(receipt.yielded)) {
        engine->_statusBar->setEvent("This conversation is no longer available.");
        return false;
    }
    if (!isMM8ClassEventAdmitted(receipt.context)) {
        engine->_statusBar->setEvent("This class-changing event is unavailable for the current party.");
        return false;
    }
    EvtContext context = receipt.context;
    context._mm8NpcDispatch.reset();
    auto authority = std::make_shared<MM8NpcEventDispatchAuthority>(context);
    context._mm8NpcDispatch = authority;
    ScopeGuard finish([&] { authority->active = false; });
    const auto result = executeEvent(context, receipt.step, EventInvocation::OWNED_CONTINUATION);
    if (result.scopedPromotionHandled && !result.postContext)
        return false; // A refused invocation must not gain the successful-resume restoration privilege.
    _state->resumedSuccessfully = true;
    return true;
}

bool MM8NpcTopicContinuationOwner::ownsConversationForClose() const {
    if (!_state || !_state->receipt->claimed || !engine || engine->gameTitle() != GameTitle::MM8 || !pNPCStats ||
        !pDialogueWindow || pDialogueWindow->eWindowType != WINDOW_DIALOGUE)
        return false;
    const auto &receipt = *_state->receipt;
    const auto &origin = *receipt.context.mm8NpcTopic;
    if (!origin.conversationGeneration || origin.conversationGeneration != mm8ActiveConversation ||
        receipt.conversationSerial != mm8ConversationSerial || origin.nativeNpcId < 0 ||
        std::cmp_greater_equal(origin.nativeNpcId, pNPCStats->pNPCData.size()))
        return false;
    if (pGUIWindow_BranchlessDialogue) {
        const auto pending = pGUIWindow_BranchlessDialogue->continuation();
        if (current_screen_type != SCREEN_BRANCHLESS_NPC_DIALOG || !pending || pending->_mm8NpcReceipt != _state->receipt)
            return false;
    } else if (current_screen_type != SCREEN_GAME &&
        !(origin.surface == MM8NpcTopicSurface::STREET && current_screen_type == SCREEN_NPC_DIALOGUE) &&
        !(origin.surface == MM8NpcTopicSurface::HOUSE && current_screen_type == SCREEN_HOUSE)) {
        return false;
    }
    if (origin.surface == MM8NpcTopicSurface::STREET)
        return speakingNpcId == origin.nativeNpcId && origin.surfaceHouseId == 0;
    if (origin.surface == MM8NpcTopicSurface::HOUSE)
        return window_SpeakInHouse && origin.surfaceHouseId == std::to_underlying(window_SpeakInHouse->houseId()) &&
            currentHouseNpc >= 0 && std::cmp_less(currentHouseNpc, houseNpcs.size()) &&
            houseNpcs[currentHouseNpc].npc == &pNPCStats->pNPCData[origin.nativeNpcId];
    return false;
}

std::optional<MM8NpcTopicProvenance> MM8NpcTopicContinuationOwner::conversationReturn() const {
    if (!ownsConversationForClose() || !_state->receipt->consumed ||
        (!_state->readyToResume && !_state->resumedSuccessfully) || !engine || engine->gameTitle() != GameTitle::MM8 ||
        engine->_pendingTransition || !engine->_mm8SessionResources || !pNPCStats || !pDialogueWindow ||
        pDialogueWindow->eWindowType != WINDOW_DIALOGUE)
        return std::nullopt;
    const auto &receipt = *_state->receipt;
    const auto &origin = *receipt.context.mm8NpcTopic;
    const auto &yielded = receipt.yielded;
    if (!origin.conversationGeneration || origin.conversationGeneration != mm8ActiveConversation ||
        receipt.conversationSerial != mm8ConversationSerial || origin.loadedMapId != yielded.loadedMapId ||
        yielded.loadedMapId != std::to_underlying(engine->_currentLoadedMapId) ||
        yielded.resourceGeneration != engine->_mm8SessionResources->generation() ||
        yielded.sessionGeneration != mm8SessionBackingGeneration() || origin.nativeNpcId < 0 ||
        std::cmp_greater_equal(origin.nativeNpcId, pNPCStats->pNPCData.size()))
        return std::nullopt;
    if (pGUIWindow_BranchlessDialogue) {
        const auto pending = pGUIWindow_BranchlessDialogue->continuation();
        if (current_screen_type != SCREEN_BRANCHLESS_NPC_DIALOG || !pending || pending->_mm8NpcReceipt != _state->receipt)
            return std::nullopt;
    } else if (current_screen_type != SCREEN_GAME) {
        return std::nullopt;
    }
    const auto &npc = pNPCStats->pNPCData[origin.nativeNpcId];
    if (yielded.npcHouseId != std::to_underlying(npc.house) ||
        (!_state->resumedSuccessfully && yielded.expectedEventId != mm8NpcTopicEvent(npc, yielded.topicSlot)))
        return std::nullopt;
    auto result = origin;
    result.npcHouseId = std::to_underlying(npc.house);
    result.expectedEventId = mm8NpcTopicEvent(npc, origin.topicSlot);
    return result;
}

bool canShowTopic(int eventId) {
    return canShowTopic(EvtContext(EVT_SOURCE_GLOBAL, eventId));
}

bool canShowTopic(EvtContext context) {
    if (context.mm8NpcTopic && !isCurrentMM8NpcTopicContext(context))
        return false;
    EvtInterpreter interpreter;
    interpreter.prepare(context);
    return interpreter.canShowTopic();
}

bool hasEventHint(int eventId) {
    return engine->_localEventMap.hasHint(eventId);
}

std::string getEventHintString(int eventId) {
    return engine->_localEventMap.hint(eventId);
}

static void registerEventTriggers() {
    onMapLoadTriggers.clear();
    onMapLoadTriggers = engine->_localEventMap.enumerateTriggers(EVENT_OnMapReload);
    onMapLeaveTriggers.clear();
    onMapLeaveTriggers = engine->_localEventMap.enumerateTriggers(EVENT_OnMapLeave);

    mm8FixedTimerBank = engine->gameTitle() == GameTitle::MM8 && engine->config->gameplay.FixMapTimers.value();
    mm8PeriodicTimers.clear();
    if (mm8FixedTimerBank) {
        onLongTimerTriggers.clear();
        onTimerTriggers.clear();
    } else {
        registerTimerTriggers(EVENT_OnLongTimer, &onLongTimerTriggers);
        registerTimerTriggers(EVENT_OnTimer, &onTimerTriggers);
    }
}

void onMapLoad() {
    if (engine->gameTitle() == GameTitle::MM8)
        advanceMM8TimerMapEpoch();
    // Register all triggers when map done loading
    registerEventTriggers();

    timerGuard = pParty->GetPlayingTime();

    if (mm8FixedTimerBank) {
        const uint64_t epoch = mm8TimerMapEpoch;
        const Time lastVisit = uCurrentlyLoadedLevelType == LEVEL_INDOOR ? pIndoor->lastVisitTime : pOutdoor->lastVisitTime;
        mm8CurrentTimerTail() = mm8::validatedMapTimerTail(mm8CurrentTimerTail(), lastVisit.ticks());
        // Native441CD1 appends both periodic opcodes to one bank at their authored source positions.
        const auto triggers = engine->_localEventMap.enumerateTriggersInSourceOrder(
            {EVENT_OnMapReload, EVENT_OnDateTimer, EVENT_OnTimer, EVENT_OnLongTimer});
        for (const EventTrigger trigger : triggers) {
            if (epoch != mm8TimerMapEpoch)
                return;
            const EvtInstruction ir = engine->_localEventMap.instruction(trigger.eventId, trigger.eventStep);
            if (ir.opcode == EVENT_OnDateTimer) {
                registerMM8DateTrigger(trigger);
            } else if (ir.opcode == EVENT_OnTimer || ir.opcode == EVENT_OnLongTimer) {
                registerFixedMM8PeriodicTimer(trigger, ir);
            } else {
                if (acceptanceRed("b34-reload") && trigger.eventId == 2 && pMapTable->pInfos[engine->_currentLoadedMapId].fileName == "d05.blv")
                    continue;
                runEvent(EvtContext(EVT_SOURCE_MAP, trigger.eventId, Pid(), /* duringMapLoad = */ true), trigger.eventStep + 1);
            }
            if (epoch != mm8TimerMapEpoch)
                return;
        }
    } else if (engine->gameTitle() == GameTitle::MM8) {
        // The correction-disabled MM8 path keeps its existing registration behavior.
        for (const auto &trigger : engine->_localEventMap.enumerateTriggersInSourceOrder({EVENT_OnMapReload, EVENT_OnDateTimer})) {
            if (engine->_localEventMap.instruction(trigger.eventId, trigger.eventStep).opcode == EVENT_OnDateTimer)
                registerMM8DateTrigger(trigger);
            else
                runEvent(EvtContext(EVT_SOURCE_MAP, trigger.eventId, Pid(), /* duringMapLoad = */ true), trigger.eventStep + 1);
        }
    } else {
        for (EventTrigger &triggers : onMapLoadTriggers)
            runEvent(EvtContext(EVT_SOURCE_MAP, triggers.eventId, Pid(), /* duringMapLoad = */ true), triggers.eventStep + 1);
    }

    // The original painting pickups persist only their quest bits. Reapply their authored empty-wall texture after
    // normal reload events so revisiting the map cannot make a taken painting appear again.
    restoreTakenPaintingTextures();

    // Avlee's original rock01 at this exact coordinate is authored sixty units above its terrain tile.
    correctOriginalAvleeFlyingRock();

    // Mount Nighon's original data assigns two door halves to exit-only events and leaves two authored peasants in
    // factions that the town's Warlocks attack. Apply the two exact GrayFace corrections only while all shipped
    // event signatures are intact, leaving patched and custom map data authoritative.
    correctOriginalMountNighonDoorHalves();
    correctOriginalMountNighonWarlockFaction();
}

void onMapLeave() {
    const bool fixedMM8 = engine->gameTitle() == GameTitle::MM8 && mm8FixedTimerBank;
    if (engine->gameTitle() == GameTitle::MM8) {
        advanceMM8TimerMapEpoch();
        mm8PeriodicTimers.clear();
    }
    if (fixedMM8) {
        const uint64_t epoch = mm8TimerMapEpoch;
        const auto leaving = onMapLeaveTriggers;
        for (const EventTrigger trigger : leaving) {
            if (epoch != mm8TimerMapEpoch)
                return;
            runEvent(EvtContext(EVT_SOURCE_MAP, trigger.eventId), trigger.eventStep + 1);
        }
        if (epoch != mm8TimerMapEpoch)
            return; // A nested load owns its new banks. Never clear them as an old-map cleanup tail.
    } else {
        for (EventTrigger &triggers : onMapLeaveTriggers)
            runEvent(EvtContext(EVT_SOURCE_MAP, triggers.eventId), triggers.eventStep + 1);
    }

    // Cleanup timers to avoid firing while map transition is in process
    onLongTimerTriggers.clear();
    onTimerTriggers.clear();
}

static void checkTimer(MapTimer &timer, EvtOpcode triggerType) {
    if (pParty->GetPlayingTime() >= timer.alarmTime) {
        const bool mm6PeriodicTimer = engine->gameTitle() == GameTitle::MM6 && engine->config->gameplay.FixMapTimers.value() &&
                                      triggerType == EVENT_OnLongTimer && !timer.altInterval;
        if (mm6PeriodicTimer) {
            mm6::mapTimerFirings()[pMapTable->pInfos[engine->_currentLoadedMapId].fileName][mm6::mapTimerIntervalIndex(timer.interval)] =
                pParty->GetPlayingTime();
        }
        runEvent(EvtContext(EVT_SOURCE_MAP, timer.eventId), timer.eventStep + 1);
        if (timer.altInterval) {
            timer.alarmTime = pParty->GetPlayingTime() + timer.altInterval;
        } else if (mm6PeriodicTimer) {
            timer.alarmTime = mm6::longTimerNextAlarm(timer.alarmTime, timer.interval, pParty->GetPlayingTime());
        } else if (engine->gameTitle() == GameTitle::MM6 && engine->config->gameplay.FixMapTimers.value() &&
                   timer.interval == Duration::fromDays(1)) {
            timer.alarmTime = mm6::dailyTimerNextAlarm(timer.timeInsideDay, pParty->GetPlayingTime());
        } else {
            if (!timer.alarmTime.isValid() && timer.interval == Duration::fromDays(1)) {
                // Initial firing of daily timers, next alarm must be configured to fire on exact time of day
                timer.alarmTime = Time() + timer.timeInsideDay;
            }
            while (pParty->GetPlayingTime() >= timer.alarmTime) {
                timer.alarmTime += timer.interval;
            }
        }
    }
}

void onTimer() {
    if (gameTimer->isPaused()) {
        return;
    }

    if ((pParty->GetPlayingTime() - timerGuard) < Duration::fromSeconds(30)) { // 30 game seconds = 1 realtime second.
        return;
    }

    timerGuard = pParty->GetPlayingTime();

    if (engine->gameTitle() == GameTitle::MM8 && mm8FixedTimerBank) {
        if (!pollFixedMM8PeriodicTimers())
            return;
    } else {
        // MM6, MM7 and correction-disabled MM8 retain their existing scheduling paths.
        for (MapTimer &timer : onTimerTriggers)
            checkTimer(timer, EVENT_OnTimer);
        for (MapTimer &timer : onLongTimerTriggers)
            checkTimer(timer, EVENT_OnLongTimer);
    }

    if (engine->gameTitle() == GameTitle::MM8) {
        // Dispatch immediately and reread count: a callback may enable later rows or append on a map load.
        for (size_t row = 0; row < mm8Dates.count(); ++row)
            if (const auto due = mm8Dates.takeDue(row, pParty->GetPlayingTime().ticks()))
                runEvent(EvtContext(EVT_SOURCE_MAP, static_cast<int>(due->eventId)), static_cast<int>(due->triggerStep) + 1);
    }
}
