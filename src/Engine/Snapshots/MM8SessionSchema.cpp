#include "MM8SessionSchema.h"

#include <string>
#include <string_view>

#include "Utility/Exception.h"

static constexpr std::string_view sessionSchema("EC8S\x01\0\0\0\x08\0\0\0\x01\0\0\0", 16);

Blob makeMM8SessionSchema(GameTitle title) {
    if (title != GameTitle::MM8)
        throw Exception("MM8 session schema requires the MM8 title");
    return Blob::fromString(std::string(sessionSchema));
}

void requireMM8SessionSchema(const Blob &bytes, GameTitle title) {
    if (title != GameTitle::MM8 || bytes.str() != sessionSchema)
        throw Exception("Unsupported MM8 session schema or required extension owner");
}
