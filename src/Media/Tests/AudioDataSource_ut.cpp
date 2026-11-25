#include <string>

#include "Testing/Unit/UnitTest.h"

#include "Media/AudioDataSource.h"

class FakeAudioDataSource : public IAudioDataSource {
 public:
    virtual bool Open() override { return true; }
    virtual void Close() override {}
    virtual size_t GetSampleRate() override { return 100; }
    virtual size_t GetChannelCount() override { return 2; }
    virtual Blob GetNextBuffer() override {
        if (_next == 10)
            return Blob();
        _next++;
        return Blob::fromString(std::string(100, static_cast<char>(_next))); // A quarter of a second each.
    }
    virtual float GetDuration() override { return 2.5f; }

    int next() const { return _next; }

 private:
    int _next = 0;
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
