#include "MM8TwoMapHunts.h"

#include <algorithm>
#include <array>
#include <string>
#include <string_view>
#include <utility>

#include "Engine/Engine.h"
#include "Engine/Evt/EvtContext.h"
#include "Engine/Evt/EvtInstruction.h"
#include "Engine/Graphics/LocationFunctions.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Party.h"
#include "Engine/Resources/LOD.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/SaveLoad.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/MM8MapDecode.h"
#include "Engine/Tables/MapTable.h"

#include "Utility/Exception.h"

#include "Utility/AcceptanceRed.h"

struct HuntSite {
    std::string_view map;
    int event;
    int firstCheck;
    int firstMonster;
    int secondMonster;

    int firstClearCompare() const { return firstCheck + (secondMonster ? 12 : 6); }
};

struct TwoMapHunt {
    HuntSite indoor;
    HuntSite outdoor;
    int doneBit;
    int firstClearBit;
};

static constexpr std::array<TwoMapHunt, 4> twoMapHunts = {{
    {{"d08.blv", 6, 2, 85, 0}, {"out02.odm", 132, 2, 85, 0}, 140, 141},
    {{"d12.blv", 6, 2, 31, 106}, {"out03.odm", 131, 2, 31, 0}, 130, 131},
    {{"d16.blv", 9, 3, 43, 0}, {"out05.odm", 131, 20, 43, 0}, 158, 159},
    {{"d17.blv", 9, 4, 190, 70}, {"out05.odm", 131, 3, 190, 0}, 155, 156},
}};

struct HuntSummon {
    unsigned group;
    int uniqueName;
    Vec3f origin;
};

static std::optional<HuntSummon> huntSummon(const HuntSite &site, std::span<const EvtInstruction> event) {
    const auto spawn = std::ranges::find(event, site.firstClearCompare() + 2, &EvtInstruction::step);
    const auto hide = std::ranges::find(event, site.firstClearCompare() + 3, &EvtInstruction::step);
    if (spawn == event.end() || spawn->opcode != EVENT_SummonMonsters || hide == event.end() || hide->opcode != EVENT_ToggleActorGroupFlag)
        return std::nullopt;
    const auto &monster = spawn->data.monster_descr;
    const auto &flag = hide->data.actor_flag_descr;
    if (monster.group <= 0 || flag.id != monster.group || flag.attr != ACTOR_UNKNOW11 || !flag.is_set)
        return std::nullopt;
    return HuntSummon{static_cast<unsigned>(monster.group), monster.name_id, Vec3f(monster.x, monster.y, monster.z)};
}

static bool huntActorBlocks(const HuntSite &site, int monster, AIState state, int hp, bool hidden,
                            unsigned group, int uniqueName, Vec3f origin, const HuntSummon *legacy) {
    if ((monster < site.firstMonster || monster > site.firstMonster + 2) &&
        (!site.secondMonster || monster < site.secondMonster || monster > site.secondMonster + 2))
        return false;
    if (state == Dead || state == Dying || state == Removed)
        return false;
    // An old hunt disabled the whole summon group, including any corpses already in that group.
    return !(legacy && state == Disabled && hidden && group == legacy->group &&
             (hp <= 0 || (uniqueName == legacy->uniqueName && origin == legacy->origin && !acceptanceRed("hunt-legacy"))));
}

static bool liveHuntSiteCleared(const HuntSite &site, const HuntSummon *legacy) {
    const bool alert = currentLocationInfo().alertStatus;
    return std::ranges::none_of(pActors, [&](const Actor &actor) {
        return !!(actor.attributes & ACTOR_UNKNOW7) == alert &&
            huntActorBlocks(site, std::to_underlying(actor.monsterInfo.id), actor.aiState, actor.hp, !!(actor.attributes & ACTOR_UNKNOW11),
                            actor.group, actor.uniqueNameIndex, actor.initialPosition, legacy);
    });
}

template<class Base, class Delta>
static bool parkedHuntSiteCleared(const HuntSite &site, const Blob &bytes, const HuntSummon *legacy, void (*decodeBase)(const Blob &, Base *),
                                 void (*decodeDelta)(const Blob &, const Base &, Delta *)) {
    Base base;
    decodeBase(pGames_LOD->read(site.map), &base);
    Delta delta;
    decodeDelta(bytes, base, &delta);
    if (delta.header.info.lastRespawnDay <= 0)
        return false; // Unvisited deltas omit encounters rolled on first entry.
    return std::ranges::none_of(delta.actors, [&](const Actor_MM7 &actor) {
        return !!(actor.attributes & std::to_underlying(ACTOR_UNKNOW7)) == !!delta.header.info.alertStatus &&
            huntActorBlocks(site, actor.monsterInfo.id, static_cast<AIState>(actor.aiState), actor.hp,
                            !!(actor.attributes & std::to_underlying(ACTOR_UNKNOW11)), actor.group, actor.uniqueNameIndex,
                            actor.initialPosition.toFloat(), legacy);
    });
}

static bool parkedHuntSiteCleared(const HuntSite &site, bool firstClear) {
    std::string deltaName(site.map);
    deltaName[deltaName.size() - 3] = 'd';
    const auto found = pMapDeltas.find(deltaName);
    if (found == pMapDeltas.end())
        return false;
    try {
        std::optional<HuntSummon> summon;
        if (firstClear) {
            std::string eventName(site.map.substr(0, site.map.size() - 4));
            eventName += ".evt";
            const EvtProgram program = EvtProgram::load(engine->resources()->eventsData(eventName), GameTitle::MM8);
            if (program.hasEvent(site.event))
                summon = huntSummon(site, program.function(site.event));
        }
        const HuntSummon *legacy = summon ? &*summon : nullptr;
        if (site.map.ends_with(".blv"))
            return parkedHuntSiteCleared(site, found->second, legacy, decodeMM8IndoorBase, decodeMM8IndoorDelta);
        return parkedHuntSiteCleared(site, found->second, legacy, decodeMM8OutdoorBase, decodeMM8OutdoorDelta);
    } catch (const Exception &) {
        return false;
    }
}

std::optional<MM8TwoMapHuntBranch> mm8TwoMapHuntBranch(const EvtContext &context, std::span<const EvtInstruction> event, int step) {
    if (context.source != EVT_SOURCE_MAP || engine->_currentLoadedMapId == MAP_INVALID)
        return std::nullopt;

    const auto &map = pMapTable->pInfos[engine->_currentLoadedMapId].fileName;
    for (const TwoMapHunt &hunt : twoMapHunts) {
        const bool indoors = map == hunt.indoor.map;
        const HuntSite &site = indoors ? hunt.indoor : hunt.outdoor;
        if (map != site.map || context.eventId != site.event || step != site.firstCheck)
            continue;

        const auto at = [event](int step) { return std::ranges::find(event, step, &EvtInstruction::step); };
        const auto isBit = [event, at](int step, EvtOpcode opcode, int bit) {
            const auto ir = at(step);
            return ir != event.end() && ir->opcode == opcode && ir->data.variable_descr.type == VAR_QBits_QuestsDone &&
                ir->data.variable_descr.value == bit;
        };
        const int halfStep = site.firstClearCompare();
        const int finishStep = halfStep + 5;
        const auto fail = at(step + 1);
        if (fail == event.end() || fail->opcode != EVENT_Jmp ||
            !isBit(halfStep, EVENT_Compare, hunt.firstClearBit) || at(halfStep)->target_step != finishStep ||
            !isBit(halfStep + 1, EVENT_Set, hunt.firstClearBit) || !isBit(finishStep, EVENT_Set, hunt.doneBit))
            return std::nullopt;

        const auto summon = huntSummon(site, event);
        const auto skip = at(halfStep + 4);
        if (!summon || skip == event.end() || skip->opcode != EVENT_Jmp || skip->target_step != fail->target_step)
            return std::nullopt;

        for (int check = step; check < halfStep; check += 2) {
            const auto killed = at(check);
            const auto next = at(check + 1);
            const int monster = check < step + 6 ? site.firstMonster + (check - step) / 2 : site.secondMonster + (check - step - 6) / 2;
            if (killed == event.end() || killed->opcode != EVENT_IsActorKilled || killed->target_step != check + 2 ||
                killed->data.actor_descr.policy != KILL_CHECK_MONSTERID || killed->data.actor_descr.param != monster ||
                killed->data.actor_descr.num != 0 || killed->data.actor_descr.invisible_as_dead ||
                next == event.end() || next->opcode != EVENT_Jmp || next->target_step != fail->target_step)
                return std::nullopt;
        }

        if (acceptanceRed("hunt-summon") && site.map == "d12.blv")
            return std::nullopt;
        const bool firstClear = pParty->_questBits[static_cast<QuestBit>(hunt.firstClearBit)];
        if (!liveHuntSiteCleared(site, firstClear ? &*summon : nullptr) && !acceptanceRed("hunt-live"))
            return MM8TwoMapHuntBranch{fail->target_step};
        if ((acceptanceRed("hunt-remote") && !firstClear) || parkedHuntSiteCleared(indoors ? hunt.outdoor : hunt.indoor, firstClear))
            return MM8TwoMapHuntBranch{finishStep};
        return MM8TwoMapHuntBranch{fail->target_step, firstClear ? nullptr : &*at(halfStep + 1)};
    }
    return std::nullopt;
}
