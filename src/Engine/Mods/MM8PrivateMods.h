#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

#include "Engine/GameTitle.h"
#include "Engine/Objects/CharacterEnums.h"
#include "Utility/System/Path.h"

class Character;
class GraphicsImage;
struct ItemTable;

namespace mm8::mods {

bool privatePortraitsEnabled(GameTitle title, const char *flag);
bool privatePortraitsEnabled(GameTitle title);
bool armorOverridesEnabled(GameTitle title, const char *flag);
bool armorOverridesEnabled(GameTitle title);

enum class PrivateModStatus { DISABLED, MISSING, LOADED, IGNORED };
struct PrivateModReport {
    PrivateModStatus status = PrivateModStatus::DISABLED;
    size_t loaded = 0;
    size_t ignored = 0;
};

/** Collision-free hex-encoded namespace/key components; rejects malformed stable IDs and native faces outside0..29. */
std::string privatePortraitDirectory(std::string_view instanceId, int nativeFace);

/** Optional presentation only. No roster mutation, required provider, save capability or active-slot binding. */
class PrivatePortraits {
 public:
    PrivatePortraits();
    ~PrivatePortraits();
    GraphicsImage *get(GameTitle title, bool enabled, PathView directory, uint64_t resources, uint64_t session,
        std::string_view instanceId, int nativeFace, PortraitId portrait, Condition condition);
    PrivateModReport report() const;
    void releaseRenderIds();

 private:
    struct State;
    std::unique_ptr<State> _state;
};

/** Startup-only atomic publication after all rows validate; never changes native IDs/types or original archives. */
PrivateModReport applyPrivateArmorOverrides(GameTitle title, bool enabled, PathView directory, ItemTable *items);

} // namespace mm8::mods

/** Required registered appearance is checked first. Null keeps the native presentation route. */
GraphicsImage *optionalMM8Portrait(const Character &character);
void releaseOptionalMM8PortraitTextures();
mm8::mods::PrivateModReport optionalMM8PortraitReport();
