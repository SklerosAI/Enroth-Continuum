#include "MM8BeaconResources.h"

#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/ImageLoader.h"
#include "Engine/PartyCharacters.h"
#include "Engine/Snapshots/MM8PartyRecord.h"

#include "Library/Image/Pcx.h"

#include "Utility/Exception.h"

class MM8BeaconPcxLoader : public ImageLoader {
 public:
    MM8BeaconPcxLoader(std::string_view name, const Blob &bytes) : ImageLoader(nullptr, name), _bytes(Blob::share(bytes)) {}
    virtual RgbaImage loadRgba() override { return pcx::decode(_bytes); }
    virtual Sizei loadSize() override { return pcx::decodeSize(_bytes); }

 private:
    Blob _bytes;
};

std::string mm8NativeBeaconImageName(int nativeRosterIndex, int slot) {
    if (nativeRosterIndex < 0 || nativeRosterIndex >= MM8PartyRecord::rosterSize || slot < 0 || slot >= 5)
        throw Exception("Native MM8 beacon image key is outside the original roster/slot domain");
    return "lloyd" + std::string(nativeRosterIndex < 10 ? "0" : "") + std::to_string(nativeRosterIndex) + std::to_string(slot) + ".pcx";
}

std::vector<MM8SaveEnvelopeFile> captureMM8BeaconResources(const PartyCharacters &characters) {
    if (characters.gameTitle() != GameTitle::MM8 || characters.rosterSize() != MM8PartyRecord::rosterSize)
        throw Exception("Native MM8 beacon image capture requires all fifty original records");
    std::vector<MM8SaveEnvelopeFile> result;
    for (int roster = 0; roster < MM8PartyRecord::rosterSize; ++roster) {
        const auto &beacons = characters.rosterAt(roster).vBeacons;
        for (int slot = 0; slot < 5; ++slot) {
            if (!beacons[slot])
                continue;
            const auto &beacon = *beacons[slot];
            if (!beacon.uBeaconTime.isValid() || !beacon.image || beacon.image->size() != Sizei(92, 68) ||
                beacon.image->rgba().size() != Sizei(92, 68))
                throw Exception("Native MM8 beacon image capture requires a present beacon with decoded92x68 pixels");
            result.push_back({mm8NativeBeaconImageName(roster, slot), pcx::encode(beacon.image->rgba())});
        }
    }
    return result;
}

std::array<MM8BeaconPreviews, 50> decodeMM8BeaconResources(const MM8PartyRecord &party, const MM8SaveEnvelope &envelope) {
    std::array<MM8BeaconPreviews, 50> result;
    for (int roster = 0; roster < MM8PartyRecord::rosterSize; ++roster) {
        auto &previews = result[roster];
        previews.policy = MM8BeaconPreviewPolicy::REQUIRE_LIVE;
        previews.characterIdentity = "mm8:roster-" + std::to_string(roster);
        const auto beacons = readMM8CharacterBeacons(party.character(roster));
        for (int slot = 0; slot < 5; ++slot) {
            const auto &beacon = beacons.beacons[slot];
            if (beacon.expireTimeTicks == 0)
                continue;
            if (beacon.expireTimeTicks < 0)
                throw Exception("Native MM8 preview binding cannot admit negative beacon presence");
            const std::string name = mm8NativeBeaconImageName(roster, slot);
            const Blob bytes = envelope.read(name);
            if (pcx::decodeSize(bytes) != Sizei(92, 68))
                throw Exception("Native MM8 beacon PCX header has the wrong dimensions");
            auto image = GraphicsImage::Create(std::make_unique<MM8BeaconPcxLoader>(name, bytes));
            if (image->rgba().size() != Sizei(92, 68))
                throw Exception("Native MM8 beacon PCX pixels have the wrong dimensions");
            previews.images[slot] = std::move(image);
        }
    }
    return result;
}
