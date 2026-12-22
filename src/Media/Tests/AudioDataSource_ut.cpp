#include <string>

#include "Testing/Unit/UnitTest.h"

#include "Media/AudioDataSource.h"

class FakeAudioDataSource : public IAudioDataSource {
 public:
    explicit FakeAudioDataSource(int buffers = 10) : _buffers(buffers) {}

    virtual bool Open() override {
        _opens++;
        _next = 0;
        return true;
    }
    virtual void Close() override {}
    virtual size_t GetSampleRate() override { return 100; }
    virtual size_t GetChannelCount() override { return 2; }
    virtual Blob GetNextBuffer() override {
        if (_next == _buffers)
            return Blob();
        _next++;
        return Blob::fromString(std::string(100, static_cast<char>(_next))); // A quarter of a second each.
    }
    virtual float GetDuration() override { return _buffers / 4.0f; }

    int next() const { return _next; }
    int opens() const { return _opens; }

 private:
    int _buffers = 0;
    int _next = 0;
    int _opens = 0;
};

UNIT_TEST(AudioDataSource, SkipDropsBuffersBeforeTheStart) {
    // Skipping to a buffer boundary must leave the next buffer unconsumed.
    FakeAudioDataSource source;
    EXPECT_FALSE(skipAudio(&source, 1.0f));
    EXPECT_EQ(source.next(), 4);
    EXPECT_EQ(source.GetNextBuffer().str()[0], 5);

    FakeAudioDataSource shortSource;
    EXPECT_FALSE(skipAudio(&shortSource, 10.0f));
    EXPECT_FALSE(shortSource.GetNextBuffer());
}

UNIT_TEST(AudioDataSource, SkipKeepsThePartialBuffer) {
    // A start within a decoded buffer must keep the audio after that sample.
    FakeAudioDataSource source;
    Blob tail = skipAudio(&source, 0.375f);
    EXPECT_EQ(source.next(), 2);
    ASSERT_EQ(tail.size(), 52);
    EXPECT_EQ(tail.str()[0], 2);
    EXPECT_EQ(source.GetNextBuffer().str()[0], 3);

    FakeAudioDataSource unskipped;
    EXPECT_FALSE(skipAudio(&unskipped, 0));
    EXPECT_EQ(unskipped.next(), 0);
    EXPECT_FALSE(skipAudio(&unskipped, -1));
    EXPECT_EQ(unskipped.next(), 0);
}

UNIT_TEST(AudioDataSource, LoopedReadStartsOverAfterTheLastBuffer) {
    // A looping track plays its last buffer and then its start again, from the start time it was asked to play from.
    FakeAudioDataSource source;
    for (int buffer = 1; buffer <= 10; buffer++)
        EXPECT_EQ(readLoopedAudio(&source, 0).str()[0], buffer);
    EXPECT_EQ(source.opens(), 0);
    EXPECT_EQ(readLoopedAudio(&source, 0).str()[0], 1);
    EXPECT_EQ(source.opens(), 1);
    EXPECT_EQ(readLoopedAudio(&source, 0).str()[0], 2);

    FakeAudioDataSource offset;
    for (int buffer = 1; buffer <= 10; buffer++)
        EXPECT_EQ(readLoopedAudio(&offset, 0.375f).str()[0], buffer);
    Blob tail = readLoopedAudio(&offset, 0.375f);
    ASSERT_EQ(tail.size(), 52);
    EXPECT_EQ(tail.str()[0], 2);
    EXPECT_EQ(readLoopedAudio(&offset, 0.375f).str()[0], 3);

    FakeAudioDataSource silent(0);
    EXPECT_FALSE(readLoopedAudio(&silent, 0));
    EXPECT_EQ(silent.opens(), 1);
}
