#include "Compression.h"

#include <zlib.h>

#include <cassert>
#include <cstring>
#include <algorithm>
#include <memory>
#include <new>
#include <utility>

#include "Utility/Exception.h"
#include "Utility/Memory/FreeDeleter.h"

namespace zlib {

/**
 * @param buffer                        Buffer from `malloc`.
 * @param size                          Bytes of the buffer that hold data.
 * @param allocatedSize                 Size of the buffer.
 * @return                              Blob of the first `size` bytes, in a shrunk buffer when the system can shrink
 *                                      it, otherwise in the original one.
 */
static Blob shrinkToBlob(std::unique_ptr<void, FreeDeleter> buffer, size_t size, size_t allocatedSize) {
    if (size == 0)
        return Blob();
    if (size < allocatedSize) {
        void *original = buffer.release();
        void *shrunk = realloc(original, size);
        buffer.reset(shrunk ? shrunk : original); // A failed realloc leaves the original buffer allocated.
    }
    return Blob::fromMalloc(std::move(buffer), size);
}

Blob compress(const Blob &source) {
    size_t allocatedSize = source.size();
    uLongf destLen;
    std::unique_ptr<void, FreeDeleter> dest;
    int res = Z_BUF_ERROR;
    while (res == Z_BUF_ERROR) {
        if (dest) {
            dest.reset();
            allocatedSize *= 2;
        }
        dest.reset(malloc(allocatedSize));
        if (!dest)
            throw std::bad_alloc();
        destLen = allocatedSize;
        res = ::compress(static_cast<Bytef *>(dest.get()), &destLen, static_cast<const Bytef *>(source.data()), source.size());
    }
    assert(res == Z_OK);

    return shrinkToBlob(std::move(dest), destLen, allocatedSize);
}

Blob uncompress(const Blob &source, size_t sizeHint) {
    size_t allocatedSize = sizeHint ? sizeHint : source.size() * 4;
    uLongf destLen;
    std::unique_ptr<void, FreeDeleter> dest;
    int res = Z_BUF_ERROR;
    while (res == Z_BUF_ERROR) {
        if (dest) {
            dest.reset();
            allocatedSize *= 2;
        }
        dest.reset(malloc(allocatedSize));
        if (!dest)
            throw std::bad_alloc();
        destLen = allocatedSize;
        res = ::uncompress(static_cast<Bytef *>(dest.get()), &destLen, static_cast<const Bytef *>(source.data()), source.size());
    }

    if (res == Z_MEM_ERROR)
        throw std::bad_alloc();
    if (res != Z_OK)
        throw Exception("Decompression error for '{}': {}", source.displayPath(), zError(res));

    return shrinkToBlob(std::move(dest), destLen, allocatedSize);
}

Blob uncompressBestEffort(const Blob &source, size_t sizeHint) {
    // Use raw deflate mode (inflateInit2 with negative window bits) so we can skip the
    // 2-byte zlib header and feed all remaining bytes directly as deflate input, without
    // expecting or verifying a trailing Adler-32 checksum. This recovers data from entries
    // where the zlib framing is corrupt or absent but the deflate content itself is valid.
    if (source.size() < 2)
        return Blob();

    z_stream stream = {};
    stream.next_in = const_cast<Bytef *>(static_cast<const Bytef *>(source.data())) + 2; // skip zlib header
    stream.avail_in = static_cast<uInt>(source.size() - 2);

    if (inflateInit2(&stream, -MAX_WBITS) != Z_OK)
        return Blob();

    size_t allocatedSize = sizeHint ? sizeHint : source.size() * 4;
    std::unique_ptr<void, FreeDeleter> dest(malloc(allocatedSize));
    stream.next_out = static_cast<Bytef *>(dest.get());
    stream.avail_out = static_cast<uInt>(allocatedSize);

    int res;
    do {
        if (stream.avail_out == 0) {
            uLong prevTotal = stream.total_out;
            allocatedSize *= 2;
            dest.reset(realloc(dest.release(), allocatedSize));
            stream.next_out = static_cast<Bytef *>(dest.get()) + prevTotal;
            stream.avail_out = static_cast<uInt>(allocatedSize - prevTotal);
        }
        res = inflate(&stream, Z_NO_FLUSH);
    } while (res == Z_OK);

    uLong outputSize = stream.total_out;
    inflateEnd(&stream);

    if (outputSize == 0)
        return Blob();

    return shrinkToBlob(std::move(dest), outputSize, allocatedSize).withDisplayPath(source.displayPath());
}

};  // namespace zlib
