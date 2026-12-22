#include "MM6MapTransition.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "Engine/Engine.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Objects/NPC.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/SaveLoad.h"
#include "Engine/Tables/DecorationTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Timer.h"
#include "Engine/mm7_data.h"
#include "Engine/Snapshots/MM6IndoorSnapshot.h"
#include "Engine/Snapshots/MM6OutdoorDeltaSnapshot.h"

#include "Library/Logger/Logger.h"

#include "Utility/String/TransparentFunctors.h"

#include "Media/Audio/AudioPlayer.h"

#include "MM6ArtifactCollection.h"
#include "MM6ChestReroll.h"
#include "MM6ChestMapLoadRoute.h"
#include "MM6FirstMapManualSave.h"
#include "MM6MapVisit.h"
#include "MM6OutdoorBorderConfirmation.h"
#include "MM6PartyRest.h"

namespace mm6 {

static bool borderArrivalPending = false;
static std::unordered_map<std::string, SessionMap, TransparentStringHash, TransparentStringEquals> parkedMaps;

static std::string activeDeltaName() {
    const std::string &mapName = pMapTable->pInfos[engine->_currentLoadedMapId].fileName;
    return mapName.substr(0, mapName.size() - 3) + (uCurrentlyLoadedLevelType == LEVEL_INDOOR ? "dlv" : "ddm");
}

/**
 * @return                              The active map parked the way leaving it now would park it. Throws when its
 *                                      state can't be parked.
 */
static SessionMap captureActiveMap() {
    const std::string &mapName = pMapTable->pInfos[engine->_currentLoadedMapId].fileName;
    const bool indoor = uCurrentlyLoadedLevelType == LEVEL_INDOOR;
    SessionMap result;
    result.deltaName = activeDeltaName();
    const Blob delta = indoor ? encodeMM6IndoorParkedState(*pIndoor) : encodeMM6OutdoorParkedState(*pOutdoor);
    const auto *deltaBytes = static_cast<const std::uint8_t *>(delta.data());
    std::vector<std::uint8_t> stamped(deltaBytes, deltaBytes + delta.size());
    recordMapVisit(stamped, pParty->GetPlayingTime(), indoor ? "" : pOutdoor->weather.skyTextureName);
    result.delta = Blob::copy(stamped.data(), stamped.size());
    result.runtime.mapName = mapName;
    result.runtime.actors.assign(pActors.begin(), pActors.end());
    result.runtime.sprites = pSpriteObjects;
    result.runtime.variables = engine->_persistentVariables;
    return result;
}

static void parkActiveMap() {
    try {
        SessionMap parked = captureActiveMap();
        std::string deltaName = parked.deltaName;
        parkedMaps.insert_or_assign(std::move(deltaName), std::move(parked));
    } catch (const std::exception &e) {
        MM_WARNING("MM6 map '{}' will be back as it was saved, its state can't be parked: {}",
                   pMapTable->pInfos[engine->_currentLoadedMapId].fileName, e.what());
        parkedMaps.erase(activeDeltaName());
    }
}

static bool partyCanStandAt(Vec2f point) {
    const Vec3f pos(point.x, point.y, 0);
    if (pOutdoor->pTerrain.isWaterByPos(pos) || pOutdoor->pTerrain.isSlopeTooHighByPos(pos))
        return false;
    const float radius = pParty->radius;
    for (const BSPModel &model : pOutdoor->pBModels) {
        const BBoxi &box = model.boundingBox;
        if (point.x >= box.x1 - radius && point.x <= box.x2 + radius && point.y >= box.y1 - radius &&
            point.y <= box.y2 + radius)
            return false;
    }
    for (const LevelDecoration &decoration : pLevelDecorations) {
        const DecorationData *desc = pDecorationTable->decoration(decoration.uDecorationDescID);
        if (decoration.uFlags & LEVEL_DECORATION_INVISIBLE || desc->canMoveThrough())
            continue;
        if ((decoration.vPosition.xy() - point).length() < desc->uRadius + radius)
            return false;
    }
    return true;
}

static void standInsideBorder() {
    const Vec2f point = borderAutosavePosition(pParty->pos.x, pParty->pos.y, partyCanStandAt);
    pParty->pos = Vec3f(point.x, point.y, pOutdoor->pTerrain.heightByPos(Vec3f(point.x, point.y, 0)));
    pParty->uFallStartZ = pParty->pos.z;
}

MapDestination borderTravelDestination(int partyX, int partyY) {
    const BorderTravelAssessment route = assessOutdoorBorderTravel(
        GameTitle::MM6, pMapTable->pInfos[engine->_currentLoadedMapId].fileName, partyX, partyY, {});
    if (!route.candidate)
        return {};

    uDefaultTravelTime_ByFoot = borderTravelDays({});
    const Vec3f arrival(route.candidate->arrivalX, route.candidate->arrivalY, pParty->pos.z);
    return MapDestination(pMapTable->GetMapInfo(route.candidate->destinationMap),
                          PartyPlacement(arrival, -1, pParty->_viewPitch, 0));
}

bool confirmBorderTravel(const MapDestination &offered) {
    const std::string &sourceMap = pMapTable->pInfos[engine->_currentLoadedMapId].fileName;
    const BorderTravelHirelings hirelings = borderTravelHirelings(CheckHiredNPCSpeciality);
    const BorderTravelAssessment route = assessOutdoorBorderTravel(GameTitle::MM6, sourceMap, pParty->pos.x, pParty->pos.y,
                                                                   hirelings);
    if (!route.candidate || offered.map() != pMapTable->GetMapInfo(route.candidate->destinationMap))
        return false;
    BorderConfirmation confirmed = stageBorderConfirmation(GameTitle::MM6, sourceMap, *route.candidate, *pParty, hirelings,
                                                           restAndHealDetachedParty);
    if (confirmed.refusal != BorderConfirmationRefusal::None)
        return false;

    pAudioPlayer->stopSounds();
    gameTimer->setPaused(true);
    leaveMap(offered.map());
    if (engine->config->gameplay.FixBorderAutosave.value())
        standInsideBorder(); // Only the autosave sees this, the trip runs on the party copy.
    autoSave(); // The original saves before the trip's days pass, with the party still past the edge.
    *pParty = std::move(*confirmed.party);
    notePartyRested();
    for (int character : confirmed.weakReactions)
        pParty->pCharacters[character].playReaction(SPEECH_WEAK);

    borderArrivalPending = true;
    uGameState = GAME_STATE_CHANGE_LOCATION;
    engine->_pendingTransition = MapDestination(offered.map(), PartyPlacement(pParty->pos, -1, pParty->_viewPitch, 0));
    return true;
}

void settleBorderArrival(PartyPlacement *placement) {
    if (!borderArrivalPending)
        return;
    borderArrivalPending = false;
    placement->pos.z = pOutdoor->pTerrain.heightByPos(placement->pos);
    pOutdoor->SetFog(); // MM6.exe 0x42C248 rolls the fog after a trip across the border.
}

void leaveMap(MapId target) {
    parkActiveMap();
    leaveFirstMapManualSave(); // Its anchor covers only the first map of a session that never left it.
    admitChestMapLoad(target);
}

std::optional<Blob> parkedMapDelta(std::string_view deltaName) {
    const auto pos = parkedMaps.find(deltaName);
    if (pos == parkedMaps.end())
        return std::nullopt;
    return Blob::share(pos->second.delta);
}

const ParkedMapRuntime *parkedMapRuntime(std::string_view deltaName) {
    const auto pos = parkedMaps.find(deltaName);
    return pos == parkedMaps.end() ? nullptr : &pos->second.runtime;
}

void restoreParkedMap(std::string_view deltaName, bool respawned) {
    const auto pos = parkedMaps.find(deltaName);
    if (pos == parkedMaps.end())
        return;
    if (!respawned) {
        ParkedMapRuntime &runtime = pos->second.runtime;
        pActors.assign(runtime.actors.begin(), runtime.actors.end());
        pSpriteObjects = std::move(runtime.sprites);
        engine->_persistentVariables = runtime.variables;
    }
    parkedMaps.erase(pos);
}

void forgetParkedMaps() {
    parkedMaps.clear();
    mapTimerFirings().clear();
    artifactCollection() = {};
    chestRerollLayouts().clear();
}

std::vector<SessionMap> captureSessionMaps() {
    std::vector<SessionMap> result;
    result.reserve(parkedMaps.size() + 1);
    for (const auto &[deltaName, parked] : parkedMaps)
        result.push_back({deltaName, Blob::copy(parked.delta), parked.runtime});
    SessionMap active = captureActiveMap();
    std::erase_if(result, [&](const SessionMap &map) { return map.deltaName == active.deltaName; });
    result.push_back(std::move(active));
    std::ranges::sort(result, {}, [](const SessionMap &map) { return map.runtime.mapName; });
    return result;
}

void restoreSessionMaps(std::vector<SessionMap> maps) {
    parkedMaps.clear();
    for (SessionMap &map : maps) {
        std::string deltaName = map.deltaName;
        parkedMaps.insert_or_assign(std::move(deltaName), std::move(map));
    }
}

} // namespace mm6
