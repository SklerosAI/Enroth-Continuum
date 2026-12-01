#include <array>
#include <cstdint>
#include <functional>
#include <limits>
#include <span>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Engine/Objects/Character.h"
#include "Engine/Random/Random.h"
#include "Engine/Snapshots/MM8CharacterPresentation.h"
#include "Engine/Snapshots/MM8CharacterRecord.h"
#include "Engine/Tables/PortraitFrameTable.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"
#include "Utility/ScopedRollback.h"

static std::string bytesOf(const MM8CharacterRecord &record) {
    Blob blob;
    serialize(record, &blob);
    return std::string(blob.str());
}

static MM8CharacterRecord patterned() {
    std::string bytes(MM8CharacterRecord::byteSize, '\0');
    for (size_t i = 0; i < bytes.size(); ++i)
        bytes[i] = static_cast<char>((i * 73 + (i >> 8) + 31) & 255);
    MM8CharacterRecord result;
    deserialize(Blob::fromString(std::move(bytes)), &result);
    return result;
}

static std::vector<MM8PresentationExpression> expressions() {
    return {{600, PORTRAIT_TALK}, {150, PORTRAIT_NORMAL}, {41, PORTRAIT_SLEEP}, {0, PORTRAIT_INVALID}};
}

static std::vector<MM8PresentationTalkFrame> frames() {
    // Deliberately nonidentity synthetic bindings prove the wire index is not cast to a runtime portrait ID.
    return {{24, PORTRAIT_MOUTH_OPEN_A, 40_ticks, 40_ticks}, {21, PORTRAIT_MOUTH_OPEN_O, 16_ticks, 16_ticks},
            {23, PORTRAIT_MOUTH_OPEN_WIDE, 32_ticks, 32_ticks}, {22, PORTRAIT_TALK, 24_ticks, 24_ticks}};
}

static MM8CharacterPresentationContext context() {
    return MM8CharacterPresentationContext(GameTitle::MM8, expressions(), frames());
}

static auto signature(const Character &character) {
    return std::tuple(character.portrait, character.portraitTimePassed.ticks(), character.portraitTimeLength.ticks(),
                      character.portraitImageIndex, character.talkAnimation.captureState());
}

class PresentationRandom : public RandomEngine {
 public:
    int calls = 0;
    float randomFloat() override { ++calls; return 0; }
    int random(int hi) override { return calls++ % hi; }
    int peek(int hi) const override { return calls % hi; }
    void seed(int seed) override { calls = 0; }
};

UNIT_TEST(MM8CharacterPresentation, RawBitsAndOpaqueWordRoundTripWithoutSemanticInterpretation) {
    auto record = patterned();
    const std::string original = bytesOf(record);
    replaceMM8CharacterPresentation(readMM8CharacterPresentation(record), &record);
    EXPECT_EQ(bytesOf(record), original);
    MM8CharacterPresentation fields{65535, 65535, 65535, 65535, INT32_MIN, 0xffffffff};
    replaceMM8CharacterPresentation(fields, &record);
    const auto actual = readMM8CharacterPresentation(record);
    EXPECT_EQ(actual.expression, 65535);
    EXPECT_EQ(actual.elapsed, 65535);
    EXPECT_EQ(actual.duration, 65535);
    EXPECT_EQ(actual.cachedTexture, 65535);
    EXPECT_EQ(actual.talkElapsed, INT32_MIN);
    EXPECT_EQ(actual.talkFrame, 0xffffffff);
    const std::string after = bytesOf(record);
    for (size_t i = 0; i < after.size(); ++i)
        if (!((i >= 0x1C86 && i < 0x1C8E) || (i >= 0x1C90 && i < 0x1C98)))
            EXPECT_EQ(after[i], original[i]) << i;
    EXPECT_EQ(static_cast<unsigned char>(after[0x1C90]), 0);
    EXPECT_EQ(static_cast<unsigned char>(after[0x1C93]), 128);
    EXPECT_THROW(replaceMM8CharacterPresentation(fields, nullptr), Exception);
}

UNIT_TEST(MM8CharacterPresentation, NonTalkingExpressionsPreservePristineDormantState) {
    const auto bindings = context();
    for (const auto &expression : expressions()) {
        if (expression.portrait == PORTRAIT_TALK)
            continue; // Active TALK requires one of the four initialized heads.
        Character character;
        character.name = "Unrelated";
        character.health = 31;
        character.talkAnimation.restoreState({PORTRAIT_MOUTH_OPEN_A, 19_ticks});
        MM8CharacterPresentation fields{expression.nativeExpression, 65535, 65535, 55, 0, 0};
        applyMM8CharacterPresentation(fields, bindings, &character);
        EXPECT_EQ(character.portrait, expression.portrait);
        EXPECT_EQ(character.portraitTimePassed, Duration::fromTicks(65535));
        EXPECT_EQ(character.portraitTimeLength, Duration::fromTicks(65535));
        EXPECT_EQ(character.portraitImageIndex, 55);
        EXPECT_EQ(character.talkAnimation.captureState(), (TalkAnimation::State{PORTRAIT_INVALID, 0_ticks}));
        EXPECT_EQ(character.name, "Unrelated");
        EXPECT_EQ(character.health, 31);
        const auto captured = captureMM8CharacterPresentation(character, bindings);
        EXPECT_EQ(captured.expression, expression.nativeExpression);
        EXPECT_EQ(captured.talkFrame, 0);
        EXPECT_EQ(captured.talkElapsed, 0);
    }
}

UNIT_TEST(MM8CharacterPresentation, CopiedTalkBindingsRestoreEveryHeadWithoutRngOrFrameTableAccess) {
    auto inputExpressions = expressions();
    auto inputFrames = frames();
    MM8CharacterPresentationContext copied(GameTitle::MM8, inputExpressions, inputFrames);
    inputExpressions.clear();
    inputFrames.clear();
    PresentationRandom random;
    ScopedRollback<RandomEngine *> randomGuard(&vrng, &random);
    ScopedRollback<PortraitFrameTable *> tableGuard(&pPortraitFrameTable, nullptr);
    for (const auto &frame : frames()) {
        for (uint16_t expression : {uint16_t{150}, uint16_t{600}}) {
            Character character;
            MM8CharacterPresentation fields{expression, 7, 11, 0, 7, frame.nativeFrameIndex};
            applyMM8CharacterPresentation(fields, copied, &character);
            EXPECT_EQ(character.talkAnimation.captureState(), (TalkAnimation::State{frame.portrait, 7_ticks}));
            const auto captured = captureMM8CharacterPresentation(character, copied);
            EXPECT_EQ(captured.talkFrame, frame.nativeFrameIndex);
            EXPECT_EQ(captured.talkElapsed, 7);
            EXPECT_EQ(captured.expression, expression);
        }
    }
    EXPECT_EQ(random.calls, 0);
}

UNIT_TEST(MM8CharacterPresentation, CapturedPresentationEditsRetainEveryOtherNativeByte) {
    auto original = patterned();
    MM8CharacterPresentation source{150, 10, 18, 55, 7, 21};
    replaceMM8CharacterPresentation(source, &original);
    Character character;
    const auto bindings = context();
    applyMM8CharacterPresentation(readMM8CharacterPresentation(original), bindings, &character);
    character.portrait = PORTRAIT_TALK;
    character.portraitTimePassed = 12_ticks;
    character.portraitTimeLength = 20_ticks;
    character.portraitImageIndex = 1;
    character.talkAnimation.restoreState({PORTRAIT_MOUTH_OPEN_A, 39_ticks});
    auto expected = original;
    replaceMM8CharacterPresentation({600, 12, 20, 1, 39, 24}, &expected);
    replaceMM8CharacterPresentation(captureMM8CharacterPresentation(character, bindings), &original);
    EXPECT_EQ(bytesOf(original), bytesOf(expected));
}

UNIT_TEST(MM8CharacterPresentation, ContextRejectsMissingAmbiguousForeignOrUnsafeFrameDefinitions) {
    auto ex = expressions();
    auto fr = frames();
    EXPECT_THROW((MM8CharacterPresentationContext(GameTitle::MM7, ex, fr)), Exception);
    EXPECT_THROW((MM8CharacterPresentationContext(GameTitle::MM8, {}, fr)), Exception);
    EXPECT_THROW((MM8CharacterPresentationContext(GameTitle::MM8, ex, std::span(fr).first(3))), Exception);
    for (const auto &mutate : std::vector<std::function<void(std::vector<MM8PresentationTalkFrame> *)>>{
            [](auto *f) { (*f)[0].nativeFrameIndex = 0; }, [](auto *f) { (*f)[0].nativeFrameIndex = 25; },
            [](auto *f) { (*f)[0].nativeFrameIndex = 21; }, [](auto *f) { (*f)[0].portrait = PORTRAIT_NORMAL; },
            [](auto *f) { (*f)[0].portrait = PORTRAIT_TALK; }, [](auto *f) { (*f)[0].nativeFrameDuration = 0_ticks; },
            [](auto *f) { (*f)[0].nativeFrameDuration = Duration::fromTicks(-8); },
            [](auto *f) { (*f)[0].nativeFrameDuration = Duration::fromTicks(65536 * 8); },
            [](auto *f) { (*f)[0].runtimeAnimationDuration = 48_ticks; },
            [](auto *f) { (*f)[0].nativeFrameDuration = (*f)[0].runtimeAnimationDuration = 7_ticks; }}) {
        auto bad = frames();
        mutate(&bad);
        EXPECT_THROW((MM8CharacterPresentationContext(GameTitle::MM8, ex, bad)), Exception);
    }
    for (MM8PresentationExpression duplicate : {MM8PresentationExpression{150, PORTRAIT_FEAR}, {999, PORTRAIT_NORMAL}}) {
        auto bad = ex;
        bad.push_back(duplicate);
        EXPECT_THROW((MM8CharacterPresentationContext(GameTitle::MM8, bad, fr)), Exception);
    }
}

UNIT_TEST(MM8CharacterPresentation, LateNativeFailuresNeverPublishScalarOrTalkingState) {
    Character character;
    character.name = "Retained";
    character.health = 42;
    const auto bindings = context();
    const MM8CharacterPresentation valid{150, 1, 2, 3, 7, 21};
    applyMM8CharacterPresentation(valid, bindings, &character);
    const auto before = signature(character);
    for (const auto &mutate : std::vector<std::function<void(MM8CharacterPresentation *)>>{
            [](auto *v) { v->expression = 65535; }, [](auto *v) { v->cachedTexture = 56; },
            [](auto *v) { v->cachedTexture = 65535; }, [](auto *v) { v->talkElapsed = -1; },
            [](auto *v) { v->talkElapsed = INT32_MIN; }, [](auto *v) { v->talkElapsed = INT32_MAX; },
            [](auto *v) { v->talkElapsed = 16; }, [](auto *v) { v->talkFrame = 0; },
            [](auto *v) { v->expression = 600; v->talkFrame = 0; v->talkElapsed = 0; },
            [](auto *v) { v->talkFrame = 25; }, [](auto *v) { v->talkFrame = 0xffffffff; }}) {
        auto invalid = valid;
        mutate(&invalid);
        EXPECT_THROW(applyMM8CharacterPresentation(invalid, bindings, &character), Exception);
        EXPECT_EQ(signature(character), before);
        EXPECT_EQ(character.name, "Retained");
        EXPECT_EQ(character.health, 42);
    }
    EXPECT_THROW(applyMM8CharacterPresentation(valid, bindings, nullptr), Exception);
}

UNIT_TEST(MM8CharacterPresentation, RuntimeFailuresLeaveTheSourceAndOriginalWireUntouched) {
    Character character;
    const auto bindings = context();
    applyMM8CharacterPresentation({600, 1, 2, 3, 7, 21}, bindings, &character);
    for (const auto &mutate : std::vector<std::function<void(Character *)>>{
            [](auto *c) { c->portrait = static_cast<PortraitId>(65535); },
            [](auto *c) { c->portraitTimePassed = Duration::fromTicks(-1); }, [](auto *c) { c->portraitTimePassed = Duration::fromTicks(65536); },
            [](auto *c) { c->portraitTimeLength = Duration::fromTicks(-1); }, [](auto *c) { c->portraitTimeLength = Duration::fromTicks(65536); },
            [](auto *c) { c->portraitImageIndex = -1; }, [](auto *c) { c->portraitImageIndex = 56; },
            [](auto *c) { c->talkAnimation.restoreState({PORTRAIT_INVALID, 1_ticks}); },
            [](auto *c) { c->talkAnimation.restoreState({PORTRAIT_INVALID, 0_ticks}); },
            [](auto *c) { c->talkAnimation.restoreState({PORTRAIT_NORMAL, 0_ticks}); },
            [](auto *c) { c->talkAnimation.restoreState({PORTRAIT_MOUTH_OPEN_O, Duration::fromTicks(-1)}); },
            [](auto *c) { c->talkAnimation.restoreState({PORTRAIT_MOUTH_OPEN_O, Duration::fromTicks(int64_t{INT32_MAX} + 1)}); },
            [](auto *c) { c->talkAnimation.restoreState({PORTRAIT_MOUTH_OPEN_O, 16_ticks}); }}) {
        Character invalid = character;
        mutate(&invalid);
        const auto sourceBefore = signature(invalid);
        auto original = patterned();
        const auto bytesBefore = bytesOf(original);
        auto capture = [&] { replaceMM8CharacterPresentation(captureMM8CharacterPresentation(invalid, bindings), &original); };
        EXPECT_THROW(capture(), Exception);
        EXPECT_EQ(signature(invalid), sourceBefore);
        EXPECT_EQ(bytesOf(original), bytesBefore);
    }
}

UNIT_TEST(MM8CharacterPresentation, ExactTalkStateSeamPreservesLegacyInitAndUpdateBehavior) {
    PresentationRandom random;
    PortraitFrameTable table;
    table.pFrames.resize(5);
    const std::array<PortraitId, 4> ids = {PORTRAIT_TALK, PORTRAIT_MOUTH_OPEN_WIDE, PORTRAIT_MOUTH_OPEN_A, PORTRAIT_MOUTH_OPEN_O};
    for (size_t i = 0; i < ids.size(); ++i) {
        table.pFrames[i + 1].portrait = ids[i];
        table.pFrames[i + 1].animationLength = Duration::fromTicks(8 * (i + 1));
        table.pFrames[i + 1].textureIndex = i + 10;
    }
    ScopedRollback<RandomEngine *> randomGuard(&vrng, &random);
    ScopedRollback tableGuard(&pPortraitFrameTable, &table);
    TalkAnimation animation;
    animation.init();
    EXPECT_EQ(animation.captureState(), (TalkAnimation::State{PORTRAIT_TALK, 0_ticks}));
    animation.update(16_ticks);
    EXPECT_EQ(animation.captureState(), (TalkAnimation::State{PORTRAIT_MOUTH_OPEN_WIDE, 8_ticks}));
    EXPECT_EQ(random.calls, 2);
    const auto captured = animation.captureState();
    const int frame = animation.currentFrameIndex();
    animation.restoreState({PORTRAIT_INVALID, 0_ticks});
    animation.restoreState(captured);
    EXPECT_EQ(animation.currentFrameIndex(), frame);
    EXPECT_EQ(animation.captureState(), captured);
    EXPECT_EQ(random.calls, 2);
}
