#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "MM6V4SaveFields.h"
#include "MM6V5SpriteRuntimeFields.h"
#include "MM6V5ActorRuntimeFields.h"
#include "MM6V5DecorationRuntimeFields.h"

namespace mm6 {

/** V4 owners plus SPRT, ARTR, DECR and the optional last Town Portal town. */
struct V5SaveFields {
    V4SaveFields v4;
    SpriteRuntimeSaveFields sprites;
    ActorRuntimeSaveFields actors;
    DecorationRuntimeSaveFields decorations;
    std::string lastTown;
};

std::vector<std::uint8_t> encodeV5Save(const V5SaveFields &fields, GameTitle title);
V5SaveFields decodeV5Save(std::span<const std::uint8_t> bytes, GameTitle title);

} // namespace mm6
