#include "MM8TravelDeparture.h"

#include <cstdint>
#include <optional>
#include <utility>

#include "Engine/Data/SoundEnums.h"
#include "Engine/Engine.h"
#include "Engine/Party.h"
#include "Engine/PartyPlacement.h"
#include "Engine/Snapshots/MM8SessionBacking.h"

#include "GUI/UI/UIStatusBar.h"

#include "Media/Audio/AudioPlayer.h"

#include "Utility/Exception.h"

namespace mm8 {

struct TravelDeparture {
    MapId map = MAP_INVALID;
    uint64_t sessionGeneration = 0;
    Party party;
};

static std::optional<TravelDeparture> stagedDeparture;
static MapId armedDestinationFailure = MAP_INVALID;

void stageTravelDeparture() {
    stagedDeparture = TravelDeparture{engine->_currentLoadedMapId, mm8SessionBackingGeneration(), *pParty};
}

void forgetTravelDeparture() {
    stagedDeparture.reset();
}

bool returnToTravelDeparture(MapId departureMap) {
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

void testing::setDestinationLoadFailureForTest(MapId map) {
    armedDestinationFailure = map;
}

void testing::runArmedDestinationLoadFailureForTest(MapId map) {
    if (armedDestinationFailure != map)
        return;
    armedDestinationFailure = MAP_INVALID;
    throw Exception("Destination load failure armed for test");
}

} // namespace mm8
