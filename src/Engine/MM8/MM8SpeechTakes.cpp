#include "MM8SpeechTakes.h"

#include <cstdint>

#include "Engine/MM8/MM8Executable.h"

namespace mm8 {

static constexpr std::uint32_t speechTakesAddress = 0x4FF0B0; // MM8-Rel.exe 0x494A5A reads it at 0x4FF092 + 30 * variant + voice.

SpeechTakes decodeSpeechTakes(const Executable &exe) {
    SpeechTakes result;
    for (int variant = 0; variant < kSpeechVariantCount; ++variant)
        for (int voice = 0; voice < kSpeechVoiceCount; ++voice)
            result[variant][voice] = exe.u8(speechTakesAddress + variant * kSpeechVoiceCount + voice);
    return result;
}

int speechTakes(int variant, int voice) {
    static const auto takes = decodeSpeechTakes(executable());
    return takes.at(variant - 1).at(voice);
}

} // namespace mm8
