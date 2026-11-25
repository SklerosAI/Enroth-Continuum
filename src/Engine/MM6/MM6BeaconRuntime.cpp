#include "MM6BeaconRuntime.h"

#include <algorithm>
#include <stdexcept>
#include <utility>

#include "Engine/Graphics/Image.h"
#include "Engine/Party.h"
#include "Engine/Tables/MapTable.h"

#include "Utility/String/Ascii.h"

namespace mm6 {

SavedBeacons captureBeacons(const Party &party, const MapTable &maps, GameTitle title) {
    SavedBeacons result;
    for (int character = 0; character < party.pCharacters.size(); character++) {
        for (int slot = 0; slot < 5; slot++) {
            const auto &beacon = party.pCharacters[character].vBeacons[slot];
            if (!beacon)
                continue;
            if (!std::ranges::contains(maps.pInfos.indices(), beacon->mapId) || !beacon->image || beacon->image->size() != Sizei(92, 68))
                throw std::runtime_error("MM6 beacon has no known map or valid preview");
            SavedBeacon saved;
            saved.character = character;
            saved.slot = slot;
            saved.map = ascii::toLower(maps.pInfos[beacon->mapId].fileName);
            saved.expires = beacon->uBeaconTime;
            saved.position = beacon->_partyPos;
            saved.yaw = beacon->_partyViewYaw;
            saved.pitch = beacon->_partyViewPitch;
            saved.unknown = beacon->unknown;
            for (Color color : beacon->image->rgba().pixels()) {
                saved.rgba.push_back(color.r);
                saved.rgba.push_back(color.g);
                saved.rgba.push_back(color.b);
                saved.rgba.push_back(color.a);
            }
            result.push_back(std::move(saved));
        }
    }
    (void) encodeBeaconSection(result, title);
    return result;
}

void stageBeacons(const SavedBeacons &beacons, Party *detachedParty, MapTable &maps, GameTitle title) {
    (void) encodeBeaconSection(beacons, title);
    for (Character &character : detachedParty->pCharacters)
        character.vBeacons.fill(std::nullopt);
    for (const SavedBeacon &saved : beacons) {
        const MapId map = maps.GetMapInfo(saved.map);
        if (map == MAP_INVALID)
            throw std::runtime_error("MM6 beacon names an unknown map");
        LloydBeacon beacon;
        beacon.mapId = map;
        beacon.uBeaconTime = saved.expires;
        beacon._partyPos = saved.position;
        beacon._partyViewYaw = saved.yaw;
        beacon._partyViewPitch = saved.pitch;
        beacon.unknown = saved.unknown;
        RgbaImage image = RgbaImage::uninitialized(92, 68);
        for (std::size_t i = 0; i < image.pixels().size(); i++)
            image.pixels()[i] = Color(saved.rgba[4 * i], saved.rgba[4 * i + 1], saved.rgba[4 * i + 2], saved.rgba[4 * i + 3]);
        beacon.image = GraphicsImage::Create(std::move(image));
        detachedParty->pCharacters[saved.character].vBeacons[saved.slot] = std::move(beacon);
    }
}

} // namespace mm6
