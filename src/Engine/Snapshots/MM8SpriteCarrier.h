#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

struct SpriteObject_MM7;
class MM8MapEntityContext;
class MM8PartyRecord;
class Blob;

/** Copied validation receipt for one CURRENT map's exact active carrier index, never a parked-map index. */
class MM8SpriteCarrierContext {
 public:
    MM8SpriteCarrierContext(std::string_view mapName, uint64_t flags, int64_t index,
        std::span<const SpriteObject_MM7> sprites, const MM8MapEntityContext &resources);
    void requireMatch(uint64_t flags, int64_t index) const;
    void requireMap(std::string_view mapName) const;

 private:
    std::string _mapName;
    bool _active;
    int64_t _index;
};

/** Decodes only the explicit current map; all other map/entity validations remain the full session gate. */
MM8SpriteCarrierContext makeMM8SpriteCarrierContext(const MM8PartyRecord &party, std::string_view mapName,
    const Blob &base, const Blob &delta, const MM8MapEntityContext &resources);
