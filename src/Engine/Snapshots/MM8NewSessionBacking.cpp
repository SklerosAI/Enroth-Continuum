#include "MM8NewSessionBacking.h"

#include <array>
#include <string>

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"

MM8PartyRecord makeMM8NewSessionBacking(GameTitle title, const MM8PartyHeader &retainedHeader) {
    if (title != GameTitle::MM8 || retainedHeader.opaqueFirst != 25 || retainedHeader.opaqueLast != 0)
        throw Exception("Fresh native MM8 backing requires its own title and reset-phase header provenance");

    // MM8-Rel.exe 0x492245..0x492250 clears [44, 598132); the first 44 bytes retain configured dimensions.
    MM8PartyRecord result(Blob::fromString(std::string(MM8PartyRecord::byteSize, '\0')));
    replaceMM8PartyHeader(retainedHeader, &result);
    const std::array<int, 1> initialMembers = {0};
    result.setActiveRosterIndexes(initialMembers); // Native reset 0x49225F..0x492281.
    return result;
}
