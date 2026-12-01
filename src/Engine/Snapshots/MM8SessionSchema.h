#pragma once

#include <string_view>

#include "Engine/GameTitle.h"
#include "Utility/Memory/Blob.h"

inline constexpr std::string_view MM8_SESSION_SCHEMA_ENTRY = "ec8session.bin";

/** Versioned port producer declaration. Version1/title8 requires the ID-keyed fork owner; native bytes stay native. */
Blob makeMM8SessionSchema(GameTitle title);
/** Exact version/title/known-required-features/EOF validation. Unknown required owners must never default away. */
void requireMM8SessionSchema(const Blob &bytes, GameTitle title);
