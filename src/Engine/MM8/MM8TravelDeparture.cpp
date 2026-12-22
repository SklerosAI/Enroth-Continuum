#include "MM8TravelDeparture.h"

#include <cstdint>
#include <exception>
#include <optional>
#include <set>
#include <utility>

#include "Engine/Data/SoundEnums.h"
#include "Engine/Engine.h"
#include "Engine/MM8/MM8SessionRestore.h"
#include "Engine/Party.h"
#include "Engine/PartyPlacement.h"
#include "Engine/Snapshots/MM8SessionBacking.h"

#include "GUI/UI/UIMainMenu.h"
#include "GUI/UI/UIStatusBar.h"

#include "Library/Logger/Logger.h"

#include "Media/Audio/AudioPlayer.h"

#include "Utility/Exception.h"

namespace mm8 {

struct TravelDeparture {
    MapId map = MAP_INVALID;
    uint64_t sessionGeneration = 0;
    Party party;
};

static std::optional<TravelDeparture> stagedDeparture;
static std::set<MapId> armedDestinationFailures;

void stageTravelDeparture() {
    stagedDeparture = TravelDeparture{engine->_currentLoadedMapId, mm8SessionBackingGeneration(), *pParty};
}

void forgetTravelDeparture() {
    stagedDeparture.reset();
}

static bool returnToTravelDeparture(MapId departureMap) {
    std::optional<TravelDeparture> departure = std::exchange(stagedDeparture, std::nullopt);
    if (!departure || departure->map != departureMap || departure->sessionGeneration != mm8SessionBackingGeneration())
        return false;

    *pParty = std::move(departure->party);
    engine->_pendingTransition = MapDestination(departureMap, PartyPlacement(pParty->pos, pParty->_viewYaw, pParty->_viewPitch, 0));
    PrepareWorld(0);

    engine->_statusBar->setEvent("The destination could not be loaded.");
    pAudioPlayer->playUISound(SOUND_error);
    return true;
}

bool recoverFromFailedTravel(MapId departureMap) {
    try {
        if (returnToTravelDeparture(departureMap))
            return true;
    } catch (const std::exception &e) {
        MM_WARNING("The departure could not be rebuilt either: {}", e.what());
    }
    abandonFailedTravel();
    return false;
}

void abandonFailedTravel() {
    forgetTravelDeparture();
    clearMM8SessionBacking(); // The half-loaded world must never become a save.
    abandonSessionRestore(/* allowUnpublished = */ true);
    GUIWindow_MainMenu::queueRefusal("The destination could not be loaded. Load a save to continue.");
}

void testing::setDestinationLoadFailureForTest(MapId map) {
    if (map == MAP_INVALID)
        armedDestinationFailures.clear();
    else
        armedDestinationFailures.insert(map);
}

void testing::runArmedDestinationLoadFailureForTest(MapId map) {
    if (!armedDestinationFailures.erase(map))
        return;
    throw Exception("Destination load failure armed for test");
}

} // namespace mm8
