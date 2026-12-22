#pragma once

#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Engine/GameTitle.h"
#include "Engine/MM8/MM8AppearanceIdentity.h"

#include "MM8ForkState.h"

class Blob;
namespace mm8 { class AppearanceCatalog; }

inline constexpr std::string_view MM8_APPEARANCE_STATE_ENTRY = "ec8looks.bin";

struct MM8AppearanceSlot {
    int nativeShadow = 0;
    std::optional<mm8::AppearanceSelection> selection;
    bool operator==(const MM8AppearanceSlot &) const = default;
};
struct MM8AppearanceBinding {
    std::string instanceId;
    MM8AppearanceSlot current;
    MM8AppearanceSlot previous;
    bool operator==(const MM8AppearanceBinding &) const = default;
};
struct MM8AppearanceState {
    std::vector<MM8AppearanceBinding> characters;
    bool operator==(const MM8AppearanceState &) const = default;
};
struct MM8AppearanceBodyBinding {
    std::string instanceId;
    int currentFace = 0;
    int previousFace = 0;
};

/** EC8A/version1/title8, <=1MiB, canonical instance order, exact EOF. Decode and encode publish only on success. */
void encodeMM8AppearanceState(const MM8AppearanceState &state, GameTitle title, Blob *dst);
void decodeMM8AppearanceState(const Blob &bytes, GameTitle title, MM8AppearanceState *dst);

/** Full retained domain and both native body shadows validate independently of selected provider availability. */
void validateMM8AppearanceBodyBindings(const MM8AppearanceState &state, const MM8ForkContext &instances,
    std::span<const MM8AppearanceBodyBinding> bodies);
/**
 * Moves each saved selection whose loaded appearance and model both list the saved versions in `compatibleVersions`
 * to the loaded versions. Selections the loaded pack doesn't accept stay as saved, for
 * `requireMM8AppearanceResources` to refuse.
 *
 * @param catalog                       Loaded appearances and models.
 * @param state                         Decoded saved owner, changed in place.
 * @return                              Whether any selection moved.
 */
bool migrateMM8AppearanceVersions(const mm8::AppearanceCatalog &catalog, MM8AppearanceState *state);
/**
 * After structural validation, missing or mismatched exact appearance/model providers refuse compatibility. The
 * refusal names the appearance or model, the saved and loaded versions and the instance.
 */
void requireMM8AppearanceResources(const MM8AppearanceState &state, const mm8::AppearanceCatalog *catalog);
