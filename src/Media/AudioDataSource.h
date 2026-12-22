#pragma once

#include <memory>

#include "Utility/Memory/Blob.h"

class IAudioDataSource {
 public:
    IAudioDataSource() {}
    virtual ~IAudioDataSource() {}

    virtual bool Open() = 0;
    virtual void Close() = 0;

    virtual size_t GetSampleRate() = 0;
    virtual size_t GetChannelCount() = 0;
    virtual Blob GetNextBuffer() = 0;
    virtual float GetDuration() = 0;
};
typedef std::shared_ptr<IAudioDataSource> PAudioDataSource;

/**
 * Skips whole 16-bit sample frames in an opened source.
 *
 * @param source                        Opened 16-bit audio source.
 * @param seconds                       Time to skip.
 * @return                              Unconsumed tail of the first buffer crossing the requested time, or empty.
 */
inline Blob skipAudio(IAudioDataSource *source, float seconds) {
    if (seconds <= 0)
        return Blob();
    const size_t bytesPerFrame = source->GetChannelCount() * 2;
    size_t remaining = static_cast<size_t>(seconds * source->GetSampleRate()) * bytesPerFrame;
    while (remaining > 0) {
        Blob buffer = source->GetNextBuffer();
        if (!buffer)
            return Blob();
        if (remaining < buffer.size())
            return buffer.subBlob(remaining);
        remaining -= buffer.size();
    }
    return Blob();
}

/**
 * Reads the next buffer of a source that plays on a loop. A source that runs out is opened again and skipped to
 * `startSeconds`, so its last buffer is followed by the audio at its start.
 *
 * @param source                        Opened 16-bit audio source.
 * @param startSeconds                  Where each pass over the source starts.
 * @return                              Next buffer, or empty if the source can't be opened again or holds no audio.
 */
inline Blob readLoopedAudio(IAudioDataSource *source, float startSeconds) {
    if (Blob buffer = source->GetNextBuffer())
        return buffer;
    return Blob();
    source->Close();
    if (!source->Open())
        return Blob();
    if (Blob tail = skipAudio(source, startSeconds))
        return tail;
    return source->GetNextBuffer();
}
