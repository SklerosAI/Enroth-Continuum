#include "MM8SpriteCarrier.h"

#include "EntitySnapshots.h"
#include "MM8MapEntityReferences.h"
#include "MM8MapDecode.h"
#include "MM8PartyContinuation.h"
#include "MM8PartyRecord.h"
#include "CompositeSnapshots.h"

#include <memory>

#include "Utility/Exception.h"
#include "Utility/String/Ascii.h"

MM8SpriteCarrierContext::MM8SpriteCarrierContext(std::string_view mapName, uint64_t flags, int64_t index,
    std::span<const SpriteObject_MM7> sprites, const MM8MapEntityContext &resources)
    : _mapName(mapName), _active((flags & 0x800) != 0), _index(index) {
    if (mapName.empty())
        throw Exception("MM8 sprite carrier context needs an explicit current map");
    if (!_active)
        return; // Dormant index bits are not references.
    if (index < 0 || static_cast<uint64_t>(index) >= sprites.size())
        throw Exception("MM8 carrier index has no current-map sprite");
    const auto &sprite = sprites[index];
    const auto &objects = resources.bindings().objects;
    if (sprite.spriteId != 570 || !sprite.objectDescId || sprite.objectDescId >= objects.size() ||
        objects[sprite.objectDescId].spriteId != 570)
        throw Exception("MM8 active carrier is not the current-map SpecialJump sprite");
}

void MM8SpriteCarrierContext::requireMatch(uint64_t flags, int64_t index) const {
    if (_active != ((flags & 0x800) != 0) || _index != index)
        throw Exception("MM8 carrier context differs from its validated Party source");
}

void MM8SpriteCarrierContext::requireMap(std::string_view mapName) const {
    if (!ascii::noCaseEquals(mapName, _mapName))
        throw Exception("MM8 carrier context belongs to a different current map");
}

MM8SpriteCarrierContext makeMM8SpriteCarrierContext(const MM8PartyRecord &party, std::string_view mapName,
    const Blob &base, const Blob &delta, const MM8MapEntityContext &resources) {
    const auto fields = readMM8PartyContinuation(party);
    if (mapName.ends_with(".blv")) {
        auto rawBase = std::make_unique<IndoorLocation_MM8>();
        auto rawDelta = std::make_unique<IndoorDelta_MM8>();
        decodeMM8IndoorBase(base, rawBase.get());
        decodeMM8IndoorDelta(delta, *rawBase, rawDelta.get());
        return MM8SpriteCarrierContext(mapName, fields.partyFlags, fields.carriedSpriteIndex, rawDelta->spriteObjects, resources);
    }
    if (mapName.ends_with(".odm")) {
        auto rawBase = std::make_unique<OutdoorLocation_MM8>();
        auto rawDelta = std::make_unique<OutdoorDelta_MM8>();
        decodeMM8OutdoorBase(base, rawBase.get());
        decodeMM8OutdoorDelta(delta, *rawBase, rawDelta.get());
        return MM8SpriteCarrierContext(mapName, fields.partyFlags, fields.carriedSpriteIndex, rawDelta->spriteObjects, resources);
    }
    throw Exception("MM8 carrier context requires a native current-map filename");
}
