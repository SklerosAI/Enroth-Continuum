#pragma once

#include <string_view>

#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/GameTitle.h"

class Blob;

inline constexpr std::string_view MM8_SESSION_RNG_ENTRY = "ec8rng.bin";

/**
 * Required port continuation leaf. Original MM8 imports initialize a new port state. Wire tags are version1/title8,
 * engine1=Mersenne Twister and2=sequential, independent of runtime enum ordinals. MT text has a64KiB outer wire
 * limit and must also satisfy the local endpoint's stricter parser. This does not restore globals or admit a session.
 */
void validateMM8SessionRng(const GameplayRandomState &state, GameTitle title);

/** Validates before publishing an owned complete Blob. MT requires sequential data0; sequential requires no MT text. */
void encodeMM8SessionRng(const GameplayRandomState &state, GameTitle title, Blob *dst);

/** Strict magic/version/title/type/length/EOF checks and local state validation; refusal leaves dst unchanged. */
void decodeMM8SessionRng(const Blob &src, GameTitle title, GameplayRandomState *dst);
