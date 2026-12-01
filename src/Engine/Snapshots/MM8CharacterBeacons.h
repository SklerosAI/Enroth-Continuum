#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "Engine/GameTitle.h"
#include "Engine/MapEnums.h"

class Character;
class GraphicsImage;
class MM8CharacterRecord;

/** Audited28-byte native beacon. Widened inputs allow checked replacement without narrowing. */
struct MM8CharacterBeacon {
    int64_t expireTimeTicks = 0;
    std::array<int64_t, 3> position = {};
    int64_t yaw = 0;
    int64_t pitch = 0;
    uint64_t unknown = 0;
    int64_t mapIndex = 0;

    bool operator==(const MM8CharacterBeacon &) const = default;
};

struct MM8CharacterBeacons {
    std::array<MM8CharacterBeacon, 5> beacons = {};
    bool operator==(const MM8CharacterBeacons &) const = default;
};

struct MM8BeaconMapBinding {
    int nativeIndex = 0; // Zero-based ORIGINAL Games LOD directory index, not sorted ls() order or MapStats ordinal.
    std::string filename;
    MapId mapId = MAP_INVALID;
};

/** Copied unambiguous base-map bindings supplied by the title's original archive/map provider. No globals. */
class MM8BeaconContext {
 public:
    MM8BeaconContext(GameTitle title, size_t sourceDirectoryEntries, std::span<const MM8BeaconMapBinding> bindings);
    const MM8BeaconMapBinding &nativeMap(int nativeIndex) const;
    const MM8BeaconMapBinding &runtimeMap(MapId mapId) const;

 private:
    std::vector<MM8BeaconMapBinding> _bindings;
};

enum class MM8BeaconPreviewPolicy { DETACHED, REQUIRE_LIVE };

/**
 * Explicit preview binding for one stable namespaced character identity (native or future custom), slots0..4.
 * Apply consumes these supplied images; capture validates CURRENT beacon-owned images. Identity binding and pixel
 * archive ownership belong to the caller. REQUIRE_LIVE demands decoded nonnull92x68 previews for present slots.
 * DETACHED permits missing images and grants no right to publish the Character to a live Lloyd book.
 */
struct MM8BeaconPreviews {
    MM8BeaconPreviewPolicy policy = MM8BeaconPreviewPolicy::DETACHED;
    std::string characterIdentity;
    std::array<std::shared_ptr<GraphicsImage>, 5> images = {};
};

MM8CharacterBeacons readMM8CharacterBeacons(const MM8CharacterRecord &src);
void replaceMM8CharacterBeacons(const MM8CharacterBeacons &fields, MM8CharacterRecord *dst);

/**
 * Atomic detached projection with source-order map binding and exact signed32->float positions. Positive expiry
 * means present; native negative expiry refuses. Absent slots retain all dormant bytes in Character's current
 * per-slot backing, independently of native roster count. No cleanup, RNG, global map/image resolution or UI calls.
 */
void applyMM8CharacterBeacons(const MM8CharacterRecord &src, const MM8BeaconContext &context,
                            const MM8BeaconPreviews &previews, Character *dst);

/**
 * Captures current per-slot owners over original backing. Preserves absent dormant bytes, but refuses an unexplained
 * absent slot with retained nonzero expiry. Character's explicit MM8 cleanup clears all28 bytes; replacement retains
 * the old opaque word. Present positions must be exact integers; save-boundary quantization is a separate owner.
 * Original/output may alias. Preview pixels and complete live session/save admission remain separate transactions.
 */
void captureMM8CharacterBeacons(const Character &src, const MM8CharacterRecord &original,
                              const MM8BeaconContext &context, const MM8BeaconPreviews &previews,
                              MM8CharacterRecord *dst);
