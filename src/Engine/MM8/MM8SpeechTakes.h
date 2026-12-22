#pragma once

#include <array>

namespace mm8 {

class Executable;

inline constexpr int kSpeechVariantCount = 48;
inline constexpr int kSpeechVoiceCount = 30;

/** Recorded takes of each speech variant for each voice, indexed by variant minus one, then by voice. */
using SpeechTakes = std::array<std::array<int, kSpeechVoiceCount>, kSpeechVariantCount>;

SpeechTakes decodeSpeechTakes(const Executable &exe);

/**
 * @param variant                       Speech variant, numbered from 1 as `speechVariants` numbers them.
 * @param voice                         Character voice.
 * @return                              How many takes of `variant` MM8 recorded for `voice`.
 * @throws std::out_of_range            When `variant` or `voice` is outside MM8's table.
 */
int speechTakes(int variant, int voice);

} // namespace mm8
