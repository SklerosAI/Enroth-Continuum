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
