#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "Engine/GameTitle.h"
#include "Engine/Objects/CharacterEnums.h"

#include "Core/Time/Duration.h"

class MM8CharacterRecord;
class Character;

/** Native fields only. The opaque word at 1C8E and all other Character bytes remain outside this owner. */
struct MM8CharacterPresentation {
    uint16_t expression = 0;
    uint16_t elapsed = 0;
    uint16_t duration = 0;
    uint16_t cachedTexture = 0;
    int32_t talkElapsed = 0;
    uint32_t talkFrame = 0; // Native frame-table index, never an implicit PortraitId.
};

struct MM8PresentationExpression {
    uint16_t nativeExpression;
    PortraitId portrait;
};

/** Caller binds an actual MM8 frame-table head to its runtime talk portrait and both verified durations. */
struct MM8PresentationTalkFrame {
    uint32_t nativeFrameIndex;
    PortraitId portrait;
    Duration nativeFrameDuration;
    Duration runtimeAnimationDuration;
};

/** Copied native expression/frame catalog. No assets, globals, borrowed table lifetime or implicit enum conversion. */
class MM8CharacterPresentationContext {
 public:
    MM8CharacterPresentationContext(GameTitle title, std::span<const MM8PresentationExpression> expressions,
                                    std::span<const MM8PresentationTalkFrame> talkFrames);

 private:
    friend void applyMM8CharacterPresentation(const MM8CharacterPresentation &, const MM8CharacterPresentationContext &, Character *);
    friend MM8CharacterPresentation captureMM8CharacterPresentation(const Character &, const MM8CharacterPresentationContext &);
    std::vector<MM8PresentationExpression> _expressions;
    std::vector<MM8PresentationTalkFrame> _talkFrames;
};

/** Lossless raw access, including signed talk time and unknown frame-index bits; no semantic admission. */
MM8CharacterPresentation readMM8CharacterPresentation(const MM8CharacterRecord &record);
void replaceMM8CharacterPresentation(const MM8CharacterPresentation &fields, MM8CharacterRecord *record);

/**
 * Atomically assigns presentation without playEmotion, TalkAnimation.init or RNG. Cached textures are 0..55,
 * ordinary elapsed/duration fit unsigned 16-bit fields. Supported talk states are between completed animation updates:
 * elapsed is nonnegative and below the copied head duration, avoiding unsafe overdue update loops.
 * Native frame 0/time 0 is dormant INVALID/0 for non-talking expressions; active TALK requires a bound head.
 * Retained talk metadata can also accompany non-talking expressions. No animation initialization occurs here.
 */
void applyMM8CharacterPresentation(const MM8CharacterPresentation &fields, const MM8CharacterPresentationContext &context,
                                    Character *character);
MM8CharacterPresentation captureMM8CharacterPresentation(const Character &character, const MM8CharacterPresentationContext &context);
