#include "MM8CharacterPresentation.h"

#include <algorithm>
#include <bit>
#include <cstddef>
#include <limits>
#include <span>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "Engine/Objects/Character.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

#include "MM8CharacterRecord.h"

static uint32_t readWord(std::span<const std::byte> bytes, size_t offset, size_t width) {
    uint32_t value = 0;
    for (size_t i = 0; i < width; ++i)
        value |= std::to_integer<uint32_t>(bytes[offset + i]) << (8 * i);
    return value;
}

static void writeWord(std::string *bytes, size_t offset, size_t width, uint32_t value) {
    for (size_t i = 0; i < width; ++i)
        (*bytes)[offset + i] = static_cast<char>((value >> (8 * i)) & 255);
}

static bool talkPortrait(PortraitId portrait) {
    return portrait == PORTRAIT_TALK || portrait == PORTRAIT_MOUTH_OPEN_WIDE ||
           portrait == PORTRAIT_MOUTH_OPEN_A || portrait == PORTRAIT_MOUTH_OPEN_O;
}

MM8CharacterPresentationContext::MM8CharacterPresentationContext(GameTitle title,
        std::span<const MM8PresentationExpression> expressions, std::span<const MM8PresentationTalkFrame> talkFrames) {
    if (title != GameTitle::MM8 || expressions.empty() || talkFrames.size() != 4)
        throw Exception("MM8 presentation context requires native expressions and all four talk heads");
    _expressions.assign(expressions.begin(), expressions.end());
    _talkFrames.assign(talkFrames.begin(), talkFrames.end());
    std::ranges::sort(_expressions, {}, &MM8PresentationExpression::nativeExpression);
    std::ranges::sort(_talkFrames, {}, &MM8PresentationTalkFrame::nativeFrameIndex);
    for (size_t i = 0; i < _expressions.size(); ++i) {
        for (size_t j = 0; j < i; ++j)
            if (_expressions[i].nativeExpression == _expressions[j].nativeExpression || _expressions[i].portrait == _expressions[j].portrait)
                throw Exception("MM8 presentation expressions must have unique native and runtime identities");
    }
    for (size_t i = 0; i < _talkFrames.size(); ++i) {
        const auto &frame = _talkFrames[i];
        const int64_t ticks = frame.nativeFrameDuration.ticks();
        if (frame.nativeFrameIndex != 21 + i || !talkPortrait(frame.portrait) || ticks <= 0 ||
            ticks > UINT16_MAX * int64_t{8} || ticks % 8 != 0 || frame.runtimeAnimationDuration != frame.nativeFrameDuration)
            throw Exception("MM8 talk binding requires heads 21..24 and matching positive native-word durations");
        for (size_t j = 0; j < i; ++j)
            if (frame.portrait == _talkFrames[j].portrait)
                throw Exception("MM8 talk portraits require an unambiguous reverse binding");
    }
}

MM8CharacterPresentation readMM8CharacterPresentation(const MM8CharacterRecord &record) {
    const auto bytes = record.bytes();
    return {static_cast<uint16_t>(readWord(bytes, 0x1C86, 2)), static_cast<uint16_t>(readWord(bytes, 0x1C88, 2)),
            static_cast<uint16_t>(readWord(bytes, 0x1C8A, 2)), static_cast<uint16_t>(readWord(bytes, 0x1C8C, 2)),
            std::bit_cast<int32_t>(readWord(bytes, 0x1C90, 4)), readWord(bytes, 0x1C94, 4)};
}

void replaceMM8CharacterPresentation(const MM8CharacterPresentation &fields, MM8CharacterRecord *record) {
    if (!record)
        throw Exception("MM8 presentation replacement requires an original owner");
    Blob original;
    serialize(*record, &original);
    std::string bytes(original.str());
    writeWord(&bytes, 0x1C86, 2, fields.expression);
    writeWord(&bytes, 0x1C88, 2, fields.elapsed);
    writeWord(&bytes, 0x1C8A, 2, fields.duration);
    writeWord(&bytes, 0x1C8C, 2, fields.cachedTexture);
    writeWord(&bytes, 0x1C90, 4, std::bit_cast<uint32_t>(fields.talkElapsed));
    writeWord(&bytes, 0x1C94, 4, fields.talkFrame);
    deserialize(Blob::fromString(std::move(bytes)), record);
}

void applyMM8CharacterPresentation(const MM8CharacterPresentation &fields, const MM8CharacterPresentationContext &context,
                                  Character *character) {
    if (!character || context._expressions.empty() || context._talkFrames.size() != 4 ||
        fields.cachedTexture >= 56 || fields.talkElapsed < 0)
        throw Exception("MM8 presentation has unsupported texture/time or missing context");
    const auto expression = std::ranges::find(context._expressions, fields.expression, &MM8PresentationExpression::nativeExpression);
    if (expression == context._expressions.end())
        throw Exception("MM8 expression has no explicit portrait binding");
    TalkAnimation::State talk;
    if (fields.talkFrame == 0) {
        if (fields.talkElapsed != 0 || expression->portrait == PORTRAIT_TALK)
            throw Exception("MM8 dormant talk frame requires a non-talking expression and zero elapsed time");
    } else {
        const auto frame = std::ranges::find(context._talkFrames, fields.talkFrame, &MM8PresentationTalkFrame::nativeFrameIndex);
        if (frame == context._talkFrames.end() || Duration::fromTicks(fields.talkElapsed) >= frame->nativeFrameDuration)
            throw Exception("MM8 talk frame has no explicit runtime portrait binding");
        talk = {frame->portrait, Duration::fromTicks(fields.talkElapsed)};
    }
    Character staged = *character;
    staged.portrait = expression->portrait;
    staged.portraitTimePassed = Duration::fromTicks(fields.elapsed);
    staged.portraitTimeLength = Duration::fromTicks(fields.duration);
    staged.portraitImageIndex = fields.cachedTexture;
    staged.talkAnimation.restoreState(talk);
    static_assert(std::is_nothrow_move_assignable_v<Character>);
    *character = std::move(staged);
}

MM8CharacterPresentation captureMM8CharacterPresentation(const Character &character, const MM8CharacterPresentationContext &context) {
    if (context._expressions.empty() || context._talkFrames.size() != 4)
        throw Exception("MM8 presentation capture has no native context");
    const auto expression = std::ranges::find(context._expressions, character.portrait, &MM8PresentationExpression::portrait);
    const int64_t elapsed = character.portraitTimePassed.ticks(), duration = character.portraitTimeLength.ticks();
    const TalkAnimation::State talk = character.talkAnimation.captureState();
    if (expression == context._expressions.end() || elapsed < 0 || elapsed > UINT16_MAX || duration < 0 || duration > UINT16_MAX ||
        character.portraitImageIndex < 0 || character.portraitImageIndex >= 56 || talk.elapsed.ticks() < 0 || talk.elapsed.ticks() > INT32_MAX)
        throw Exception("Runtime MM8 presentation exceeds its supported native fields");
    uint32_t nativeFrame = 0;
    if (talk.portrait == PORTRAIT_INVALID) {
        if (talk.elapsed.ticks() != 0 || character.portrait == PORTRAIT_TALK)
            throw Exception("Runtime dormant talk portrait requires a non-talking expression and zero elapsed time");
    } else {
        const auto frame = std::ranges::find(context._talkFrames, talk.portrait, &MM8PresentationTalkFrame::portrait);
        if (frame == context._talkFrames.end() || talk.elapsed >= frame->runtimeAnimationDuration)
            throw Exception("Runtime talk portrait has no native frame binding");
        nativeFrame = frame->nativeFrameIndex;
    }
    return {expression->nativeExpression, static_cast<uint16_t>(elapsed), static_cast<uint16_t>(duration),
            static_cast<uint16_t>(character.portraitImageIndex), static_cast<int32_t>(talk.elapsed.ticks()), nativeFrame};
}
