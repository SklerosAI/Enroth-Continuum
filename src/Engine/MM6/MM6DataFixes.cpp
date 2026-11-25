#include "MM6DataFixes.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "Utility/Sha256.h"
#include "Utility/String/Ascii.h"

struct MM6DataByteEdit {
    size_t offset;
    size_t erase;
    std::span<const std::uint8_t> replacement;
};

struct MM6DataFilePatch {
    std::string_view filename;
    std::string_view sourceHash;
    std::span<const MM6DataByteEdit> edits;
};

constexpr std::array<std::uint8_t, 1> kFile0Bytes0 = {
    0x01,
};
constexpr std::array<std::uint8_t, 1> kFile0Bytes1 = {
    0x02,
};
constexpr std::array<MM6DataByteEdit, 2> kFile0Edits = {{
    {1304, 1, kFile0Bytes0},
    {4658, 1, kFile0Bytes1},
}};

constexpr std::array<std::uint8_t, 1> kFile1Bytes0 = {
    0x0a,
};
constexpr std::array<std::uint8_t, 1> kFile1Bytes1 = {
    0x0c,
};
constexpr std::array<std::uint8_t, 6> kFile1Bytes2 = {
    0x05, 0x2a, 0x00, 0x05, 0x07, 0x02,
};
constexpr std::array<std::uint8_t, 1> kFile1Bytes3 = {
    0x06,
};
constexpr std::array<std::uint8_t, 10> kFile1Bytes5 = {
    0x12, 0x73, 0x01, 0x00, 0x00, 0x00, 0x09, 0x2a, 0x00, 0x08,
};
constexpr std::array<std::uint8_t, 1> kFile1Bytes6 = {
    0x09,
};
constexpr std::array<std::uint8_t, 13> kFile1Bytes7 = {
    0x0a, 0x07, 0x02, 0x05, 0x2a, 0x00, 0x0b, 0x01, 0x00, 0x05, 0x2a, 0x00, 0x0c,
};
constexpr std::array<MM6DataByteEdit, 9> kFile1Edits = {{
    {990, 1, kFile1Bytes0},
    {1001, 1, kFile1Bytes1},
    {1028, 0, kFile1Bytes2},
    {1031, 1, kFile1Bytes3},
    {1038, 6, {}},
    {1048, 0, kFile1Bytes5},
    {1057, 1, kFile1Bytes6},
    {1063, 1, kFile1Bytes7},
    {1954, 50, {}},
}};

constexpr std::array<std::uint8_t, 11> kFile2Bytes0 = {
    0x0e, 0x6b, 0x01, 0x00, 0x00, 0x00, 0x02, 0x0a, 0x26, 0x00, 0x01,
};
constexpr std::array<std::uint8_t, 1> kFile2Bytes1 = {
    0x06,
};
constexpr std::array<std::uint8_t, 20> kFile2Bytes2 = {
    0x09, 0x26, 0x00, 0x03, 0x12, 0x10, 0x0e, 0x00, 0x00, 0x00, 0x09, 0x26, 0x00, 0x04, 0x12, 0x6b,
    0x01, 0x00, 0x00, 0x00,
};
constexpr std::array<std::uint8_t, 1> kFile2Bytes3 = {
    0x05,
};
constexpr std::array<std::uint8_t, 1> kFile2Bytes4 = {
    0x06,
};
constexpr std::array<std::uint8_t, 1> kFile2Bytes5 = {
    0x09,
};
constexpr std::array<std::uint8_t, 11> kFile2Bytes6 = {
    0x0e, 0x0c, 0x28, 0x00, 0x00, 0x00, 0x07, 0x0a, 0x2b, 0x00, 0x01,
};
constexpr std::array<std::uint8_t, 1> kFile2Bytes7 = {
    0x03,
};
constexpr std::array<std::uint8_t, 1> kFile2Bytes8 = {
    0x02,
};
constexpr std::array<std::uint8_t, 7> kFile2Bytes9 = {
    0x07, 0x05, 0x2b, 0x00, 0x03, 0x07, 0x07,
};
constexpr std::array<std::uint8_t, 1> kFile2Bytes10 = {
    0x04,
};
constexpr std::array<std::uint8_t, 1> kFile2Bytes11 = {
    0x05,
};
constexpr std::array<std::uint8_t, 1> kFile2Bytes12 = {
    0x06,
};
constexpr std::array<std::uint8_t, 1> kFile2Bytes13 = {
    0x07,
};
constexpr std::array<MM6DataByteEdit, 14> kFile2Edits = {{
    {618, 0, kFile2Bytes0},
    {624, 11, kFile2Bytes1},
    {641, 0, kFile2Bytes2},
    {644, 1, kFile2Bytes3},
    {650, 1, kFile2Bytes4},
    {652, 1, kFile2Bytes5},
    {711, 0, kFile2Bytes6},
    {717, 1, kFile2Bytes7},
    {721, 1, kFile2Bytes8},
    {728, 1, kFile2Bytes9},
    {732, 1, kFile2Bytes10},
    {742, 1, kFile2Bytes11},
    {752, 7, kFile2Bytes12},
    {764, 1, kFile2Bytes13},
}};

constexpr std::array<std::uint8_t, 7> kFile3Bytes0 = {
    0x02, 0x0a, 0x1d, 0x00, 0x01, 0x0e, 0x10,
};
constexpr std::array<std::uint8_t, 4> kFile3Bytes1 = {
    0x00, 0x00, 0x00, 0x06,
};
constexpr std::array<std::uint8_t, 3> kFile3Bytes2 = {
    0x02, 0x12, 0x6c,
};
constexpr std::array<std::uint8_t, 7> kFile3Bytes3 = {
    0x00, 0x00, 0x00, 0x09, 0x1d, 0x00, 0x03,
};
constexpr std::array<std::uint8_t, 1> kFile3Bytes4 = {
    0x04,
};
constexpr std::array<std::uint8_t, 1> kFile3Bytes5 = {
    0x05,
};
constexpr std::array<std::uint8_t, 1> kFile3Bytes6 = {
    0x06,
};
constexpr std::array<std::uint8_t, 2> kFile3Bytes7 = {
    0x0c, 0x2f,
};
constexpr std::array<std::uint8_t, 1> kFile3Bytes9 = {
    0x00,
};
constexpr std::array<MM6DataByteEdit, 10> kFile3Edits = {{
    {451, 0, kFile3Bytes0},
    {452, 0, kFile3Bytes1},
    {455, 0, kFile3Bytes2},
    {456, 0, kFile3Bytes3},
    {465, 1, kFile3Bytes4},
    {471, 1, kFile3Bytes5},
    {477, 1, kFile3Bytes6},
    {896, 2, kFile3Bytes7},
    {914, 1, {}},
    {918, 0, kFile3Bytes9},
}};

constexpr std::array<std::uint8_t, 1> kFile4Bytes0 = {
    0x0b,
};
constexpr std::array<MM6DataByteEdit, 1> kFile4Edits = {{
    {612, 1, kFile4Bytes0},
}};

constexpr std::array<std::uint8_t, 1> kFile5Bytes0 = {
    0x09,
};
constexpr std::array<std::uint8_t, 5> kFile5Bytes1 = {
    0x12, 0x70, 0x00, 0x00, 0x00,
};
constexpr std::array<std::uint8_t, 18> kFile5Bytes2 = {
    0x70, 0x04, 0x00, 0x00, 0x00, 0x20, 0x05, 0x18, 0x00, 0x0f, 0x23, 0x03, 0x0a, 0x18, 0x00, 0x10,
    0x0e, 0x70,
};
constexpr std::array<std::uint8_t, 1> kFile5Bytes3 = {
    0x16,
};
constexpr std::array<std::uint8_t, 1> kFile5Bytes4 = {
    0x02,
};
constexpr std::array<std::uint8_t, 1> kFile5Bytes5 = {
    0x70,
};
constexpr std::array<std::uint8_t, 7> kFile5Bytes7 = {
    0x16, 0x05, 0x18, 0x00, 0x13, 0x23, 0x01,
};
constexpr std::array<std::uint8_t, 1> kFile5Bytes8 = {
    0x14,
};
constexpr std::array<std::uint8_t, 1> kFile5Bytes9 = {
    0x01,
};
constexpr std::array<std::uint8_t, 1> kFile5Bytes10 = {
    0x16,
};
constexpr std::array<std::uint8_t, 1> kFile5Bytes11 = {
    0x00,
};
constexpr std::array<std::uint8_t, 1> kFile5Bytes12 = {
    0x1d,
};
constexpr std::array<std::uint8_t, 2> kFile5Bytes13 = {
    0x02, 0x04,
};
constexpr std::array<std::uint8_t, 14> kFile5Bytes14 = {
    0x1d, 0x0a, 0x18, 0x00, 0x18, 0x0e, 0x02, 0x05, 0x00, 0x00, 0x00, 0x1d, 0x0a, 0x18,
};
constexpr std::array<std::uint8_t, 35> kFile5Bytes15 = {
    0x0e, 0x02, 0x0f, 0x00, 0x00, 0x00, 0x1d, 0x0a, 0x18, 0x00, 0x1a, 0x0e, 0x02, 0x10, 0x00, 0x00,
    0x00, 0x1d, 0x0a, 0x18, 0x00, 0x1b, 0x0e, 0x02, 0x11, 0x00, 0x00, 0x00, 0x1d, 0x05, 0x18, 0x00,
    0x1c, 0x24, 0x1e,
};
constexpr std::array<std::uint8_t, 1> kFile5Bytes16 = {
    0x1d,
};
constexpr std::array<std::uint8_t, 1> kFile5Bytes18 = {
    0x1e,
};
constexpr std::array<std::uint8_t, 2> kFile5Bytes19 = {
    0x70, 0x01,
};
constexpr std::array<std::uint8_t, 2> kFile5Bytes20 = {
    0x1f, 0x24,
};
constexpr std::array<std::uint8_t, 1> kFile5Bytes21 = {
    0x05,
};
constexpr std::array<std::uint8_t, 1> kFile5Bytes23 = {
    0x21,
};
constexpr std::array<std::uint8_t, 1> kFile5Bytes24 = {
    0x22,
};
constexpr std::array<MM6DataByteEdit, 25> kFile5Edits = {{
    {1006, 1, kFile5Bytes0},
    {1010, 1, kFile5Bytes1},
    {1017, 1, kFile5Bytes2},
    {1022, 22, kFile5Bytes3},
    {1049, 1, kFile5Bytes4},
    {1055, 0, kFile5Bytes5},
    {1056, 1, {}},
    {1060, 1, kFile5Bytes7},
    {1064, 1, kFile5Bytes8},
    {1067, 0, kFile5Bytes9},
    {1070, 12, kFile5Bytes10},
    {1087, 1, kFile5Bytes11},
    {1098, 1, kFile5Bytes12},
    {1104, 1, kFile5Bytes13},
    {1108, 0, kFile5Bytes14},
    {1110, 0, kFile5Bytes15},
    {1113, 1, kFile5Bytes16},
    {1120, 28, {}},
    {1151, 1, kFile5Bytes18},
    {1153, 2, kFile5Bytes19},
    {1161, 7, kFile5Bytes20},
    {1169, 18, kFile5Bytes21},
    {1190, 124, {}},
    {1319, 1, kFile5Bytes23},
    {1329, 1, kFile5Bytes24},
}};

constexpr std::array<std::uint8_t, 1> kFile6Bytes0 = {
    0x06,
};
constexpr std::array<std::uint8_t, 1> kFile6Bytes1 = {
    0x09,
};
constexpr std::array<std::uint8_t, 2> kFile6Bytes2 = {
    0x12, 0x7d,
};
constexpr std::array<std::uint8_t, 2> kFile6Bytes3 = {
    0x00, 0x00,
};
constexpr std::array<std::uint8_t, 17> kFile6Bytes4 = {
    0x01, 0x00, 0x0a, 0x24, 0x00, 0x06, 0x0e, 0x7d, 0x01, 0x00, 0x00, 0x00, 0x01, 0x05, 0x24, 0x00,
    0x07,
};
constexpr std::array<MM6DataByteEdit, 5> kFile6Edits = {{
    {1756, 1, kFile6Bytes0},
    {1783, 1, kFile6Bytes1},
    {1787, 0, kFile6Bytes2},
    {1788, 0, kFile6Bytes3},
    {1793, 0, kFile6Bytes4},
}};

constexpr std::array<std::uint8_t, 58> kFile7Bytes0 = {
    0x05, 0x30, 0x00, 0x08, 0x01, 0x00, 0x05, 0x30, 0x00, 0x09, 0x25, 0x00, 0x0a, 0x30, 0x00, 0x0a,
    0x0e, 0x9a, 0x01, 0x00, 0x00, 0x00, 0x0c, 0x0a, 0x30, 0x00, 0x0b, 0x0e, 0x10, 0x05, 0x00, 0x00,
    0x00, 0x0e, 0x05, 0x30, 0x00, 0x0c, 0x45, 0x08, 0x05, 0x30, 0x00, 0x0d, 0x01, 0x00, 0x05, 0x30,
    0x00, 0x0e, 0x45, 0x05, 0x05, 0x30, 0x00, 0x0f, 0x01, 0x00,
};
constexpr std::array<MM6DataByteEdit, 1> kFile7Edits = {{
    {1134, 0, kFile7Bytes0},
}};

constexpr std::array<std::uint8_t, 1> kFile8Bytes0 = {
    0x02,
};
constexpr std::array<std::uint8_t, 11> kFile8Bytes1 = {
    0x0a, 0x23, 0x00, 0x04, 0x0e, 0xd5, 0x24, 0x00, 0x00, 0x00, 0x03,
};
constexpr std::array<std::uint8_t, 1> kFile8Bytes2 = {
    0x05,
};
constexpr std::array<std::uint8_t, 1> kFile8Bytes3 = {
    0x06,
};
constexpr std::array<std::uint8_t, 1> kFile8Bytes4 = {
    0x07,
};
constexpr std::array<MM6DataByteEdit, 6> kFile8Edits = {{
    {340, 1, kFile8Bytes0},
    {590, 0, kFile8Bytes1},
    {593, 1, kFile8Bytes2},
    {603, 1, kFile8Bytes3},
    {613, 1, kFile8Bytes4},
    {619, 16, {}},
}};

constexpr std::array<std::uint8_t, 1> kFile9Bytes0 = {
    0x0f,
};
constexpr std::array<std::uint8_t, 1> kFile9Bytes2 = {
    0xae,
};
constexpr std::array<std::uint8_t, 1> kFile9Bytes3 = {
    0x71,
};
constexpr std::array<std::uint8_t, 1> kFile9Bytes4 = {
    0x05,
};
constexpr std::array<std::uint8_t, 2> kFile9Bytes5 = {
    0x24, 0x3f,
};
constexpr std::array<std::uint8_t, 1> kFile9Bytes6 = {
    0x05,
};
constexpr std::array<std::uint8_t, 2> kFile9Bytes7 = {
    0x24, 0x3f,
};
constexpr std::array<std::uint8_t, 1> kFile9Bytes8 = {
    0x05,
};
constexpr std::array<std::uint8_t, 2> kFile9Bytes9 = {
    0x24, 0x3f,
};
constexpr std::array<std::uint8_t, 1> kFile9Bytes10 = {
    0x05,
};
constexpr std::array<std::uint8_t, 2> kFile9Bytes11 = {
    0x24, 0x3f,
};
constexpr std::array<std::uint8_t, 1> kFile9Bytes12 = {
    0x05,
};
constexpr std::array<std::uint8_t, 2> kFile9Bytes13 = {
    0x24, 0x3f,
};
constexpr std::array<std::uint8_t, 1> kFile9Bytes14 = {
    0x05,
};
constexpr std::array<std::uint8_t, 2> kFile9Bytes15 = {
    0x24, 0x3f,
};
constexpr std::array<std::uint8_t, 1> kFile9Bytes16 = {
    0x43,
};
constexpr std::array<std::uint8_t, 92> kFile9Bytes20 = {
    0x05, 0x2e, 0x00, 0x3e, 0x01, 0x00, 0x0a, 0x2e, 0x00, 0x3f, 0x0e, 0x09, 0x19, 0x00, 0x00, 0x00,
    0x0c, 0x08, 0x2e, 0x00, 0x40, 0x1e, 0xac, 0x01, 0x00, 0x00, 0x09, 0x2e, 0x00, 0x41, 0x12, 0xcd,
    0x72, 0x00, 0x00, 0x00, 0x05, 0x2e, 0x00, 0x42, 0x01, 0x00, 0x0a, 0x2e, 0x00, 0x43, 0x0e, 0x0c,
    0x24, 0x00, 0x00, 0x00, 0x3d, 0x0a, 0x2e, 0x00, 0x44, 0x0e, 0x11, 0x20, 0x02, 0x00, 0x00, 0x3a,
    0x0a, 0x2e, 0x00, 0x45, 0x0e, 0x11, 0x40, 0x00, 0x00, 0x00, 0x36, 0x0a, 0x2e, 0x00, 0x46, 0x0e,
    0x11, 0x41, 0x00, 0x00, 0x00, 0x36, 0x05, 0x2e, 0x00, 0x47, 0x24, 0x32,
};
constexpr std::array<std::uint8_t, 15> kFile9Bytes21 = {
    0x04, 0x0a, 0x69, 0x00, 0x01, 0x0e, 0xe0, 0x0a, 0x00, 0x00, 0x00, 0x08, 0x08, 0x69, 0x00,
};
constexpr std::array<std::uint8_t, 5> kFile9Bytes22 = {
    0x1e, 0xb6, 0x00, 0x00, 0x00,
};
constexpr std::array<std::uint8_t, 1> kFile9Bytes23 = {
    0x03,
};
constexpr std::array<std::uint8_t, 1> kFile9Bytes24 = {
    0x00,
};
constexpr std::array<std::uint8_t, 11> kFile9Bytes25 = {
    0x04, 0x12, 0xaf, 0x28, 0x00, 0x00, 0x00, 0x09, 0x69, 0x00, 0x05,
};
constexpr std::array<std::uint8_t, 1> kFile9Bytes26 = {
    0x06,
};
constexpr std::array<std::uint8_t, 1> kFile9Bytes28 = {
    0x0b,
};
constexpr std::array<std::uint8_t, 10> kFile9Bytes29 = {
    0x12, 0xaf, 0x14, 0x00, 0x00, 0x00, 0x09, 0x69, 0x00, 0x09,
};
constexpr std::array<std::uint8_t, 1> kFile9Bytes30 = {
    0x0a,
};
constexpr std::array<std::uint8_t, 3> kFile9Bytes31 = {
    0x0b, 0x23, 0x00,
};
constexpr std::array<std::uint8_t, 4> kFile9Bytes33 = {
    0x0e, 0x11, 0xd6, 0x01,
};
constexpr std::array<std::uint8_t, 1> kFile9Bytes34 = {
    0x14,
};
constexpr std::array<std::uint8_t, 1> kFile9Bytes35 = {
    0x23,
};
constexpr std::array<std::uint8_t, 1> kFile9Bytes37 = {
    0x14,
};
constexpr std::array<std::uint8_t, 3> kFile9Bytes38 = {
    0x23, 0x02, 0x0a,
};
constexpr std::array<std::uint8_t, 1> kFile9Bytes39 = {
    0x0e,
};
constexpr std::array<std::uint8_t, 1> kFile9Bytes40 = {
    0x14,
};
constexpr std::array<std::uint8_t, 2> kFile9Bytes41 = {
    0x23, 0x03,
};
constexpr std::array<std::uint8_t, 1> kFile9Bytes42 = {
    0xd6,
};
constexpr std::array<std::uint8_t, 1> kFile9Bytes43 = {
    0x18,
};
constexpr std::array<std::uint8_t, 43> kFile9Bytes44 = {
    0xd6, 0x01, 0x00, 0x00, 0x09, 0x69, 0x00, 0x15, 0x11, 0xaf, 0x01, 0x00, 0x00, 0x00, 0x0a, 0x69,
    0x00, 0x16, 0x0e, 0xaf, 0x0b, 0x00, 0x00, 0x00, 0x0b, 0x05, 0x69, 0x00, 0x17, 0x01, 0x00, 0x05,
    0x69, 0x00, 0x18, 0x23, 0x00, 0x0a, 0x69, 0x00, 0x19, 0x0e, 0x11,
};
constexpr std::array<std::uint8_t, 1> kFile9Bytes45 = {
    0x21,
};
constexpr std::array<std::uint8_t, 3> kFile9Bytes46 = {
    0x1a, 0x23, 0x01,
};
constexpr std::array<std::uint8_t, 95> kFile9Bytes47 = {
    0x1b, 0x0e, 0x11, 0xd7, 0x01, 0x00, 0x00, 0x21, 0x05, 0x69, 0x00, 0x1c, 0x23, 0x02, 0x0a, 0x69,
    0x00, 0x1d, 0x0e, 0x11, 0xd7, 0x01, 0x00, 0x00, 0x21, 0x05, 0x69, 0x00, 0x1e, 0x23, 0x03, 0x0a,
    0x69, 0x00, 0x1f, 0x0e, 0x11, 0xd7, 0x01, 0x00, 0x00, 0x21, 0x05, 0x69, 0x00, 0x20, 0x24, 0x25,
    0x09, 0x69, 0x00, 0x21, 0x11, 0x11, 0xd7, 0x01, 0x00, 0x00, 0x09, 0x69, 0x00, 0x22, 0x11, 0xaf,
    0x03, 0x00, 0x00, 0x00, 0x0a, 0x69, 0x00, 0x23, 0x0e, 0xaf, 0x0b, 0x00, 0x00, 0x00, 0x18, 0x05,
    0x69, 0x00, 0x24, 0x01, 0x00, 0x05, 0x69, 0x00, 0x25, 0x23, 0x00, 0x0a, 0x69, 0x00, 0x26,
};
constexpr std::array<std::uint8_t, 1> kFile9Bytes48 = {
    0x2e,
};
constexpr std::array<std::uint8_t, 54> kFile9Bytes49 = {
    0x27, 0x23, 0x01, 0x0a, 0x69, 0x00, 0x28, 0x0e, 0x11, 0xdd, 0x01, 0x00, 0x00, 0x2e, 0x05, 0x69,
    0x00, 0x29, 0x23, 0x02, 0x0a, 0x69, 0x00, 0x2a, 0x0e, 0x11, 0xdd, 0x01, 0x00, 0x00, 0x2e, 0x05,
    0x69, 0x00, 0x2b, 0x23, 0x03, 0x0a, 0x69, 0x00, 0x2c, 0x0e, 0x11, 0xdd, 0x01, 0x00, 0x00, 0x2e,
    0x05, 0x69, 0x00, 0x2d, 0x01, 0x00,
};
constexpr std::array<std::uint8_t, 1> kFile9Bytes50 = {
    0x2e,
};
constexpr std::array<std::uint8_t, 21> kFile9Bytes51 = {
    0x09, 0x69, 0x00, 0x2f, 0x11, 0xaf, 0x05, 0x00, 0x00, 0x00, 0x0a, 0x69, 0x00, 0x30, 0x0e, 0xaf,
    0x0b, 0x00, 0x00, 0x00, 0x25,
};
constexpr std::array<std::uint8_t, 1> kFile9Bytes52 = {
    0x31,
};
constexpr std::array<std::uint8_t, 11> kFile9Bytes53 = {
    0x0a, 0x7c, 0x01, 0x22, 0x0e, 0x10, 0xc8, 0x00, 0x00, 0x00, 0x20,
};
constexpr std::array<std::uint8_t, 1> kFile9Bytes54 = {
    0x23,
};
constexpr std::array<MM6DataByteEdit, 55> kFile9Edits = {{
    {3298, 1, kFile9Bytes0},
    {3324, 11, {}},
    {3340, 1, kFile9Bytes2},
    {3350, 1, kFile9Bytes3},
    {3371, 1, kFile9Bytes4},
    {3375, 21, kFile9Bytes5},
    {3407, 1, kFile9Bytes6},
    {3411, 21, kFile9Bytes7},
    {3443, 1, kFile9Bytes8},
    {3447, 21, kFile9Bytes9},
    {3479, 1, kFile9Bytes10},
    {3483, 21, kFile9Bytes11},
    {3515, 1, kFile9Bytes12},
    {3519, 21, kFile9Bytes13},
    {3551, 1, kFile9Bytes14},
    {3555, 21, kFile9Bytes15},
    {3622, 1, kFile9Bytes16},
    {3648, 28, {}},
    {3701, 11, {}},
    {3737, 11, {}},
    {3782, 0, kFile9Bytes20},
    {8016, 0, kFile9Bytes21},
    {8017, 0, kFile9Bytes22},
    {8020, 0, kFile9Bytes23},
    {8021, 2, kFile9Bytes24},
    {8026, 1, kFile9Bytes25},
    {8036, 1, kFile9Bytes26},
    {8045, 23, {}},
    {8070, 1, kFile9Bytes28},
    {8075, 0, kFile9Bytes29},
    {8084, 1, kFile9Bytes30},
    {8093, 0, kFile9Bytes31},
    {8094, 9, {}},
    {8106, 2, kFile9Bytes33},
    {8110, 1, kFile9Bytes34},
    {8115, 0, kFile9Bytes35},
    {8116, 1, {}},
    {8127, 1, kFile9Bytes37},
    {8132, 3, kFile9Bytes38},
    {8138, 1, kFile9Bytes39},
    {8144, 0, kFile9Bytes40},
    {8148, 2, kFile9Bytes41},
    {8156, 1, kFile9Bytes42},
    {8166, 1, kFile9Bytes43},
    {8173, 0, kFile9Bytes44},
    {8177, 0, kFile9Bytes45},
    {8180, 3, kFile9Bytes46},
    {8186, 1, kFile9Bytes47},
    {8193, 1, kFile9Bytes48},
    {8197, 3, kFile9Bytes49},
    {8203, 1, kFile9Bytes50},
    {8210, 0, kFile9Bytes51},
    {8213, 7, kFile9Bytes52},
    {23616, 0, kFile9Bytes53},
    {23619, 1, kFile9Bytes54},
}};

constexpr std::array<std::uint8_t, 6> kFile10Bytes0 = {
    0x05, 0x64, 0x00, 0x01, 0x45, 0x00,
};
constexpr std::array<std::uint8_t, 1> kFile10Bytes1 = {
    0x02,
};
constexpr std::array<std::uint8_t, 1> kFile10Bytes2 = {
    0x04,
};
constexpr std::array<std::uint8_t, 1> kFile10Bytes3 = {
    0x03,
};
constexpr std::array<std::uint8_t, 1> kFile10Bytes4 = {
    0x04,
};
constexpr std::array<std::uint8_t, 1> kFile10Bytes5 = {
    0x05,
};
constexpr std::array<std::uint8_t, 1> kFile10Bytes6 = {
    0x06,
};
constexpr std::array<std::uint8_t, 1> kFile10Bytes7 = {
    0x07,
};
constexpr std::array<std::uint8_t, 1> kFile10Bytes8 = {
    0x08,
};
constexpr std::array<MM6DataByteEdit, 9> kFile10Edits = {{
    {1025, 0, kFile10Bytes0},
    {1028, 1, kFile10Bytes1},
    {1035, 1, kFile10Bytes2},
    {1039, 1, kFile10Bytes3},
    {1045, 1, kFile10Bytes4},
    {1052, 1, kFile10Bytes5},
    {1059, 1, kFile10Bytes6},
    {1066, 1, kFile10Bytes7},
    {1073, 1, kFile10Bytes8},
}};

constexpr std::array<std::uint8_t, 1> kFile11Bytes0 = {
    0x06,
};
constexpr std::array<std::uint8_t, 2> kFile11Bytes1 = {
    0x0f, 0x02,
};
constexpr std::array<std::uint8_t, 1> kFile11Bytes2 = {
    0x09,
};
constexpr std::array<std::uint8_t, 1> kFile11Bytes4 = {
    0x02,
};
constexpr std::array<std::uint8_t, 1> kFile11Bytes5 = {
    0x03,
};
constexpr std::array<std::uint8_t, 1> kFile11Bytes6 = {
    0x04,
};
constexpr std::array<std::uint8_t, 1> kFile11Bytes7 = {
    0x05,
};
constexpr std::array<std::uint8_t, 1> kFile11Bytes8 = {
    0x06,
};
constexpr std::array<std::uint8_t, 1> kFile11Bytes9 = {
    0x12,
};
constexpr std::array<std::uint8_t, 1> kFile11Bytes10 = {
    0x00,
};
constexpr std::array<std::uint8_t, 1> kFile11Bytes11 = {
    0x12,
};
constexpr std::array<std::uint8_t, 1> kFile11Bytes12 = {
    0x01,
};
constexpr std::array<std::uint8_t, 2> kFile11Bytes13 = {
    0x12, 0x00,
};
constexpr std::array<std::uint8_t, 1> kFile11Bytes15 = {
    0x12,
};
constexpr std::array<std::uint8_t, 1> kFile11Bytes16 = {
    0x03,
};
constexpr std::array<std::uint8_t, 1> kFile11Bytes17 = {
    0x12,
};
constexpr std::array<std::uint8_t, 1> kFile11Bytes18 = {
    0x04,
};
constexpr std::array<std::uint8_t, 4> kFile11Bytes19 = {
    0x12, 0x00, 0x05, 0x0f,
};
constexpr std::array<std::uint8_t, 18> kFile11Bytes20 = {
    0x05, 0x12, 0x00, 0x06, 0x01, 0x00, 0x05, 0x12, 0x00, 0x07, 0x25, 0x00, 0x05, 0x12, 0x00, 0x08,
    0x24, 0x00,
};
constexpr std::array<MM6DataByteEdit, 21> kFile11Edits = {{
    {62, 1, kFile11Bytes0},
    {66, 2, kFile11Bytes1},
    {69, 5, kFile11Bytes2},
    {77, 7, {}},
    {93, 1, kFile11Bytes4},
    {103, 1, kFile11Bytes5},
    {113, 1, kFile11Bytes6},
    {123, 1, kFile11Bytes7},
    {133, 1, kFile11Bytes8},
    {137, 1, kFile11Bytes9},
    {139, 1, kFile11Bytes10},
    {147, 1, kFile11Bytes11},
    {149, 1, kFile11Bytes12},
    {157, 0, kFile11Bytes13},
    {158, 2, {}},
    {167, 1, kFile11Bytes15},
    {169, 1, kFile11Bytes16},
    {177, 1, kFile11Bytes17},
    {179, 1, kFile11Bytes18},
    {187, 0, kFile11Bytes19},
    {189, 4, kFile11Bytes20},
}};

constexpr std::array<std::uint8_t, 6> kFile12Bytes0 = {
    0x05, 0xcd, 0x00, 0x00, 0x04, 0x00,
};
constexpr std::array<std::uint8_t, 6> kFile12Bytes1 = {
    0x05, 0x5a, 0x00, 0x00, 0x04, 0x00,
};
constexpr std::array<MM6DataByteEdit, 2> kFile12Edits = {{
    {21, 0, kFile12Bytes0},
    {99, 0, kFile12Bytes1},
}};

constexpr std::array<std::uint8_t, 1> kFile13Bytes0 = {
    0x42,
};
constexpr std::array<std::uint8_t, 1> kFile13Bytes1 = {
    0x42,
};
constexpr std::array<std::uint8_t, 1> kFile13Bytes2 = {
    0x07,
};
constexpr std::array<MM6DataByteEdit, 3> kFile13Edits = {{
    {427, 1, kFile13Bytes0},
    {433, 1, kFile13Bytes1},
    {523, 1, kFile13Bytes2},
}};

constexpr std::array<std::uint8_t, 6> kFile14Bytes0 = {
    0x05, 0x5a, 0x00, 0x00, 0x04, 0x00,
};
constexpr std::array<MM6DataByteEdit, 1> kFile14Edits = {{
    {86, 0, kFile14Bytes0},
}};

constexpr std::array<std::uint8_t, 2> kFile15Bytes0 = {
    0x00, 0x04,
};
constexpr std::array<std::uint8_t, 6> kFile15Bytes1 = {
    0x05, 0x5a, 0x00, 0x00, 0x04, 0x00,
};
constexpr std::array<std::uint8_t, 6> kFile15Bytes2 = {
    0x05, 0x5b, 0x00, 0x00, 0x04, 0x00,
};
constexpr std::array<std::uint8_t, 6> kFile15Bytes3 = {
    0x05, 0x5c, 0x00, 0x00, 0x04, 0x00,
};
constexpr std::array<std::uint8_t, 6> kFile15Bytes4 = {
    0x05, 0x5d, 0x00, 0x00, 0x04, 0x00,
};
constexpr std::array<std::uint8_t, 1> kFile15Bytes5 = {
    0x08,
};
constexpr std::array<std::uint8_t, 1> kFile15Bytes6 = {
    0x08,
};
constexpr std::array<MM6DataByteEdit, 7> kFile15Edits = {{
    {610, 2, kFile15Bytes0},
    {637, 0, kFile15Bytes1},
    {691, 0, kFile15Bytes2},
    {745, 0, kFile15Bytes3},
    {799, 0, kFile15Bytes4},
    {1198, 1, kFile15Bytes5},
    {1209, 1, kFile15Bytes6},
}};

constexpr std::array<std::uint8_t, 6> kFile16Bytes0 = {
    0x05, 0x3b, 0x00, 0x00, 0x04, 0x00,
};
constexpr std::array<std::uint8_t, 52> kFile16Bytes1 = {
    0x05, 0x44, 0x00, 0x08, 0x01, 0x00, 0x05, 0x44, 0x00, 0x09, 0x25, 0x00, 0x0a, 0x44, 0x00, 0x0a,
    0x0e, 0x6a, 0x01, 0x00, 0x00, 0x00, 0x0c, 0x0a, 0x44, 0x00, 0x0b, 0x0e, 0x10, 0x30, 0x01, 0x00,
    0x00, 0x0e, 0x05, 0x44, 0x00, 0x0c, 0x45, 0x02, 0x05, 0x44, 0x00, 0x0d, 0x01, 0x00, 0x05, 0x44,
    0x00, 0x0e, 0x45, 0x01,
};
constexpr std::array<std::uint8_t, 1> kFile16Bytes2 = {
    0x05,
};
constexpr std::array<std::uint8_t, 2> kFile16Bytes4 = {
    0x07, 0x05,
};
constexpr std::array<std::uint8_t, 1> kFile16Bytes5 = {
    0x01,
};
constexpr std::array<std::uint8_t, 2> kFile16Bytes6 = {
    0x05, 0x49,
};
constexpr std::array<std::uint8_t, 3> kFile16Bytes7 = {
    0x06, 0x07, 0x09,
};
constexpr std::array<std::uint8_t, 1> kFile16Bytes8 = {
    0x07,
};
constexpr std::array<std::uint8_t, 1> kFile16Bytes10 = {
    0x11,
};
constexpr std::array<std::uint8_t, 1> kFile16Bytes11 = {
    0xdc,
};
constexpr std::array<std::uint8_t, 22> kFile16Bytes12 = {
    0x0a, 0x49, 0x00, 0x0a, 0x0e, 0x6b, 0x01, 0x00, 0x00, 0x00, 0x06, 0x0a, 0x49, 0x00, 0x0b, 0x0e,
    0x10, 0xdc, 0x00, 0x00, 0x00, 0x06,
};
constexpr std::array<std::uint8_t, 15> kFile16Bytes13 = {
    0x0c, 0x07, 0x08, 0x05, 0x49, 0x00, 0x0d, 0x01, 0x00, 0x05, 0x49, 0x00, 0x0e, 0x25, 0x00,
};
constexpr std::array<std::uint8_t, 43> kFile16Bytes14 = {
    0x49, 0x00, 0x0f, 0x0e, 0x10, 0xdd, 0x00, 0x00, 0x00, 0x11, 0x05, 0x49, 0x00, 0x10, 0x01, 0x00,
    0x0a, 0x49, 0x00, 0x11, 0x0e, 0x6b, 0x01, 0x00, 0x00, 0x00, 0x10, 0x0a, 0x49, 0x00, 0x12, 0x0e,
    0x10, 0xdc, 0x00, 0x00, 0x00, 0x10, 0x05, 0x49, 0x00, 0x13, 0x45,
};
constexpr std::array<std::uint8_t, 6> kFile16Bytes15 = {
    0x05, 0x5a, 0x00, 0x00, 0x04, 0x00,
};
constexpr std::array<std::uint8_t, 1> kFile16Bytes16 = {
    0x06,
};
constexpr std::array<std::uint8_t, 6> kFile16Bytes17 = {
    0x05, 0x5b, 0x00, 0x00, 0x04, 0x00,
};
constexpr std::array<MM6DataByteEdit, 18> kFile16Edits = {{
    {2990, 0, kFile16Bytes0},
    {3195, 0, kFile16Bytes1},
    {3283, 1, kFile16Bytes2},
    {3287, 6, {}},
    {3294, 1, kFile16Bytes4},
    {3298, 3, kFile16Bytes5},
    {3302, 0, kFile16Bytes6},
    {3303, 2, kFile16Bytes7},
    {3308, 1, kFile16Bytes8},
    {3315, 6, {}},
    {3325, 1, kFile16Bytes10},
    {3327, 1, kFile16Bytes11},
    {3337, 0, kFile16Bytes12},
    {3340, 0, kFile16Bytes13},
    {3341, 1, kFile16Bytes14},
    {3387, 0, kFile16Bytes15},
    {3414, 1, kFile16Bytes16},
    {3441, 0, kFile16Bytes17},
}};

constexpr std::array<std::uint8_t, 6> kFile17Bytes0 = {
    0x05, 0x5a, 0x00, 0x00, 0x04, 0x00,
};
constexpr std::array<MM6DataByteEdit, 1> kFile17Edits = {{
    {292, 0, kFile17Bytes0},
}};

constexpr std::array<std::uint8_t, 6> kFile18Bytes0 = {
    0x05, 0x4e, 0x00, 0x00, 0x04, 0x00,
};
constexpr std::array<std::uint8_t, 6> kFile18Bytes1 = {
    0x05, 0x5a, 0x00, 0x00, 0x04, 0x00,
};
constexpr std::array<std::uint8_t, 6> kFile18Bytes2 = {
    0x05, 0x5b, 0x00, 0x00, 0x04, 0x00,
};
constexpr std::array<MM6DataByteEdit, 3> kFile18Edits = {{
    {1122, 0, kFile18Bytes0},
    {1278, 0, kFile18Bytes1},
    {1332, 0, kFile18Bytes2},
}};

constexpr std::array<std::uint8_t, 6> kFile19Bytes0 = {
    0x05, 0x96, 0x00, 0x00, 0x04, 0x00,
};
constexpr std::array<std::uint8_t, 6> kFile19Bytes1 = {
    0x05, 0x97, 0x00, 0x00, 0x04, 0x00,
};
constexpr std::array<std::uint8_t, 6> kFile19Bytes2 = {
    0x05, 0x98, 0x00, 0x00, 0x04, 0x00,
};
constexpr std::array<std::uint8_t, 6> kFile19Bytes3 = {
    0x05, 0x99, 0x00, 0x00, 0x04, 0x00,
};
constexpr std::array<MM6DataByteEdit, 4> kFile19Edits = {{
    {2436, 0, kFile19Bytes0},
    {2490, 0, kFile19Bytes1},
    {2543, 0, kFile19Bytes2},
    {2600, 0, kFile19Bytes3},
}};

constexpr std::array<std::uint8_t, 1> kFile20Bytes0 = {
    0x45,
};
constexpr std::array<std::uint8_t, 1> kFile20Bytes1 = {
    0x45,
};
constexpr std::array<std::uint8_t, 6> kFile20Bytes2 = {
    0x05, 0x5a, 0x00, 0x00, 0x04, 0x00,
};
constexpr std::array<std::uint8_t, 6> kFile20Bytes3 = {
    0x05, 0x5b, 0x00, 0x00, 0x04, 0x00,
};
constexpr std::array<MM6DataByteEdit, 4> kFile20Edits = {{
    {2874, 1, kFile20Bytes0},
    {2880, 1, kFile20Bytes1},
    {3074, 0, kFile20Bytes2},
    {3128, 0, kFile20Bytes3},
}};

constexpr std::array<std::uint8_t, 6> kFile21Bytes0 = {
    0x05, 0x96, 0x00, 0x00, 0x04, 0x00,
};
constexpr std::array<std::uint8_t, 6> kFile21Bytes1 = {
    0x05, 0x97, 0x00, 0x00, 0x04, 0x00,
};
constexpr std::array<std::uint8_t, 6> kFile21Bytes2 = {
    0x05, 0x98, 0x00, 0x00, 0x04, 0x00,
};
constexpr std::array<MM6DataByteEdit, 3> kFile21Edits = {{
    {1404, 0, kFile21Bytes0},
    {1458, 0, kFile21Bytes1},
    {1512, 0, kFile21Bytes2},
}};

constexpr std::array<std::uint8_t, 6> kFile22Bytes0 = {
    0x05, 0x5a, 0x00, 0x00, 0x04, 0x00,
};
constexpr std::array<MM6DataByteEdit, 1> kFile22Edits = {{
    {2933, 0, kFile22Bytes0},
}};

constexpr std::array<std::uint8_t, 6> kFile23Bytes0 = {
    0x05, 0x5a, 0x00, 0x00, 0x04, 0x00,
};
constexpr std::array<std::uint8_t, 6> kFile23Bytes1 = {
    0x05, 0x5b, 0x00, 0x00, 0x04, 0x00,
};
constexpr std::array<std::uint8_t, 6> kFile23Bytes2 = {
    0x05, 0x5c, 0x00, 0x00, 0x04, 0x00,
};
constexpr std::array<std::uint8_t, 6> kFile23Bytes3 = {
    0x05, 0x5d, 0x00, 0x00, 0x04, 0x00,
};
constexpr std::array<std::uint8_t, 6> kFile23Bytes4 = {
    0x05, 0x5e, 0x00, 0x00, 0x04, 0x00,
};
constexpr std::array<MM6DataByteEdit, 5> kFile23Edits = {{
    {1288, 0, kFile23Bytes0},
    {1342, 0, kFile23Bytes1},
    {1396, 0, kFile23Bytes2},
    {1450, 0, kFile23Bytes3},
    {1503, 0, kFile23Bytes4},
}};

constexpr std::array<std::uint8_t, 6> kFile24Bytes0 = {
    0x05, 0x5a, 0x00, 0x00, 0x04, 0x00,
};
constexpr std::array<MM6DataByteEdit, 1> kFile24Edits = {{
    {336, 0, kFile24Bytes0},
}};

constexpr std::array<std::uint8_t, 6> kFile25Bytes0 = {
    0x05, 0x5a, 0x00, 0x00, 0x04, 0x00,
};
constexpr std::array<MM6DataByteEdit, 1> kFile25Edits = {{
    {900, 0, kFile25Bytes0},
}};

constexpr std::array<std::uint8_t, 6> kFile26Bytes0 = {
    0x05, 0x65, 0x00, 0x00, 0x04, 0x00,
};
constexpr std::array<std::uint8_t, 6> kFile26Bytes1 = {
    0x05, 0x66, 0x00, 0x00, 0x04, 0x00,
};
constexpr std::array<std::uint8_t, 6> kFile26Bytes2 = {
    0x05, 0x67, 0x00, 0x00, 0x04, 0x00,
};
constexpr std::array<MM6DataByteEdit, 3> kFile26Edits = {{
    {1149, 0, kFile26Bytes0},
    {1203, 0, kFile26Bytes1},
    {1257, 0, kFile26Bytes2},
}};

constexpr std::array<std::uint8_t, 58> kFile27Bytes0 = {
    0x05, 0x29, 0x00, 0x0c, 0x01, 0x00, 0x05, 0x29, 0x00, 0x0d, 0x25, 0x00, 0x05, 0x29, 0x00, 0x0e,
    0x45, 0x00, 0x0a, 0x29, 0x00, 0x0f, 0x0e, 0x85, 0x01, 0x00, 0x00, 0x00, 0x11, 0x0a, 0x29, 0x00,
    0x10, 0x0e, 0x10, 0x2a, 0x00, 0x00, 0x00, 0x13, 0x05, 0x29, 0x00, 0x11, 0x45, 0x06, 0x05, 0x29,
    0x00, 0x12, 0x01, 0x00, 0x05, 0x29, 0x00, 0x13, 0x45, 0x01,
};
constexpr std::array<MM6DataByteEdit, 1> kFile27Edits = {{
    {2725, 0, kFile27Bytes0},
}};

constexpr std::array<std::uint8_t, 12> kFile28Bytes0 = {
    0x05, 0x48, 0x00, 0x00, 0x04, 0x02, 0x05, 0x48, 0x00, 0x00, 0x07, 0x0e,
};
constexpr std::array<MM6DataByteEdit, 1> kFile28Edits = {{
    {2787, 0, kFile28Bytes0},
}};

constexpr std::array<std::uint8_t, 2> kFile29Bytes0 = {
    0xba, 0x0e,
};
constexpr std::array<std::uint8_t, 2> kFile29Bytes1 = {
    0x7d, 0x1d,
};
constexpr std::array<std::uint8_t, 1> kFile29Bytes2 = {
    0x04,
};
constexpr std::array<MM6DataByteEdit, 3> kFile29Edits = {{
    {884, 2, kFile29Bytes0},
    {888, 2, kFile29Bytes1},
    {897, 1, kFile29Bytes2},
}};

constexpr std::array<std::uint8_t, 1> kFile30Bytes0 = {
    0x6a,
};
constexpr std::array<std::uint8_t, 1> kFile30Bytes1 = {
    0x6a,
};
constexpr std::array<MM6DataByteEdit, 2> kFile30Edits = {{
    {619, 1, kFile30Bytes0},
    {630, 1, kFile30Bytes1},
}};

constexpr std::array<std::uint8_t, 1> kFile31Bytes0 = {
    0x13,
};
constexpr std::array<std::uint8_t, 1> kFile31Bytes1 = {
    0x09,
};
constexpr std::array<std::uint8_t, 1> kFile31Bytes3 = {
    0x13,
};
constexpr std::array<std::uint8_t, 1> kFile31Bytes4 = {
    0x14,
};
constexpr std::array<std::uint8_t, 1> kFile31Bytes5 = {
    0x05,
};
constexpr std::array<MM6DataByteEdit, 6> kFile31Edits = {{
    {240, 1, kFile31Bytes0},
    {382, 1, kFile31Bytes1},
    {386, 11, {}},
    {406, 1, kFile31Bytes3},
    {415, 1, kFile31Bytes4},
    {1280, 1, kFile31Bytes5},
}};

constexpr std::array<std::uint8_t, 1> kFile32Bytes0 = {
    0x00,
};
constexpr std::array<MM6DataByteEdit, 1> kFile32Edits = {{
    {1032, 1, kFile32Bytes0},
}};

constexpr std::array<std::uint8_t, 1> kFile33Bytes0 = {
    0x08,
};
constexpr std::array<MM6DataByteEdit, 1> kFile33Edits = {{
    {42, 1, kFile33Bytes0},
}};

constexpr std::array<std::uint8_t, 1> kTable0Bytes0 = {{0x50}};
constexpr std::array<std::uint8_t, 1> kTable0Bytes2 = {{0x79}};
constexpr std::array<std::uint8_t, 6> kTable0Bytes3 = {{0x20, 0x74, 0x6f, 0x74, 0x61, 0x6c}};
constexpr std::array<std::uint8_t, 1> kTable0Bytes4 = {{0x73}};
constexpr std::array<MM6DataByteEdit, 7> kTable0Edits = {{
    {7150, 2, kTable0Bytes0},
    {7154, 2, {}},
    {7157, 2, kTable0Bytes2},
    {8848, 0, kTable0Bytes3},
    {10850, 0, kTable0Bytes4},
    {10851, 1, {}},
    {11056, 1, {}},
}};

constexpr std::array<std::uint8_t, 1> kTable1Bytes2 = {{0x74}};
constexpr std::array<std::uint8_t, 1> kTable1Bytes4 = {{0x67}};
constexpr std::array<std::uint8_t, 1> kTable1Bytes5 = {{0x79}};
constexpr std::array<MM6DataByteEdit, 8> kTable1Edits = {{
    {81, 1, {}},
    {3216, 1, {}},
    {3390, 1, kTable1Bytes2},
    {5908, 1, {}},
    {5911, 2, kTable1Bytes4},
    {5965, 0, kTable1Bytes5},
    {5966, 1, {}},
    {6023, 1, {}},
}};

constexpr std::array<MM6DataByteEdit, 2> kTable2Edits = {{
    {86232, 1, {}},
    {86237, 1, {}},
}};


constexpr std::array<MM6DataFilePatch, 37> kPatches = {{
    {"cd2.evt", "e9c437f85c8917aa289999308bbc5c03d7cf04abe8cb93f2b6b524305b8a705e", kFile0Edits},
    {"d04.evt", "c9e17a3f790663a38c981cbc88271010189edbb189e324008cf9acb392c15a14", kFile1Edits},
    {"d06.evt", "9c7c4f4bec6727d52bb8958396110da846b19ebc42193b7992c980fb80fb1ec6", kFile2Edits},
    {"d10.evt", "c0dd1f4a2aff51f70bc9e2ce4d5a1b4d71a938219e8956a7f3c97bae1ce26c6d", kFile3Edits},
    {"d11.evt", "cd32b589bb009f33b9ebe8ead5a0d77f04abc47287ca4f54b7bc77de68aa1d20", kFile4Edits},
    {"d13.evt", "930bf902567fee4b7a308472fa0dd6d085429ccaae9391e7d406168d6e7cefcd", kFile5Edits},
    {"d16.evt", "1b9d3b44c5d9bcbaea8b51590df06a153597c550966101f783f84ea87c3f1969", kFile6Edits},
    {"d18.evt", "2db3fa6c4a2ec304ac0672d19434f3aa8868e3e605fc64cd08d462b43a30a6ea", kFile7Edits},
    {"d19.evt", "cdfe8e434ada3dd7ce9009f3cd8e57bc84c4d341855415067fe47cf329f30742", kFile8Edits},
    {"global.evt", "069f4e58d10615da8073df23d562184e9024a60b21fd5a93dcd13ef2a26d7bad", kFile9Edits},
    {"hive.evt", "a952bcfebeae8a38b722cd636d843a507f816aacbc5bba1a2ec6cd2ab7cb053e", kFile10Edits},
    {"oracle.evt", "1b474962ce2d4188afa975ce34670466ff059c551e45d5abf6ecd9e318d20814", kFile11Edits},
    {"outa1.evt", "1521188a08bdd81e0bd6eac09d94feab0f44bdb0edd5dde47e3bbf7fc33695a4", kFile12Edits},
    {"outa2.evt", "4f1b44e27c8048cc716fb90488436f060d38d09d61855c645951cee745d47dbd", kFile13Edits},
    {"outa3.evt", "9b842bb678468e7bbaf406a7f377e91e14cf15ab5c34756721f3ca7a64855a7d", kFile14Edits},
    {"outb1.evt", "837180b0d351ced4fab11adb1bb6fa6ee52cec84621ca35546017566c6d3ad97", kFile15Edits},
    {"outb2.evt", "f72f69e0c97b623de97923b778abe09bd1b4824b66bec90673a93868e7ae149c", kFile16Edits},
    {"outb3.evt", "46857c32a81e2697ab9823080e5c8970521c412b1dc72c15e10fb0148f43b03e", kFile17Edits},
    {"outc1.evt", "c6f924be123430e8c43322e4391e925d4c474a16c7f9511e444b9a3d431eb5cc", kFile18Edits},
    {"outc2.evt", "8b9c977fd54a283cfd67778c10004aecec0e00a0efed56fdf9b73c13a2127ee7", kFile19Edits},
    {"outc3.evt", "7a2cfad5a4fb8c4c010ea8aca349354cfdc8d6db9060213cbbe774ecea103dd1", kFile20Edits},
    {"outd1.evt", "c54e951f9011a332eb149a1afb8a5697a891fa516b917e711385ffcd7ce65b9c", kFile21Edits},
    {"outd2.evt", "8e6995d1ee110d8ca7b23760d9cf1b16c4d5d74874c7bd76f8700a389386103b", kFile22Edits},
    {"outd3.evt", "f36f93d5625b0a2350ce17b5d965a6d6d06574e78bc2afab2f2fe65bdb79bf9b", kFile23Edits},
    {"oute1.evt", "f4f5b68f5c186eb86b9d0c7b8dc6ffe7b12bc776e44bfc5df7e169c90e5d7a28", kFile24Edits},
    {"oute2.evt", "953d0d662a6bf155d978d3939b9b2cc318513502c22f0d7d54596fb04d5dee66", kFile25Edits},
    {"oute3.evt", "1795e070ae245625d9b05b830c7e26fd607b1faca6bb23ea95d4c50053542de4", kFile26Edits},
    {"pyramid.evt", "10d85ca682f3bbe1a77a1f682c710950450a5e0e064082415c6a3a1347b40041", kFile27Edits},
    {"sci-fi.evt", "1f637d582f52334398af325a31549c417c4c5447bb415335628ad84a09d4e0c2", kFile28Edits},
    {"sewer.evt", "decc212d1f3a698c6c58831042efc80ea8eecf78593758bb11f9aabfa25c80b4", kFile29Edits},
    {"t3.evt", "f8f6ce163ad4ae6d8cc7faf3e5fc95fc1406d32564a5e60c0f898c8daed8352f", kFile30Edits},
    {"t5.evt", "cd5f08f68d90e0710e6a1e08b95431eb0203cdcf44912ac6f962ff76d7a3955e", kFile31Edits},
    {"t7.evt", "bb6e5566af12da257947c632a2d5f5ce566ed11da9ff4f46f6094ba09d3ba256", kFile32Edits},
    {"zarena.evt", "1e9c3e04d3890df2392452f53e03b5393b447331efed3d31ead732aadaca5ca9", kFile33Edits},
    {"global.txt", "05502a477e097cc36de5d91bce7b03d7aac95df5ff6746ceb90a8e73da129906", kTable0Edits},
    {"npcnames.txt", "0336fb2a718182a53ebec8c13bb6a9092128bb52566def231cb35075661ae84e", kTable1Edits},
    {"proftext.txt", "230620a489c14c4256b94392aa0cb8e7204cbe22f6a0e5dbad065e2163c12b0b", kTable2Edits},
}};

std::optional<std::string> mm6::patchedDataFile(GameTitle gameTitle, std::string_view filename, std::string_view original, bool enabled) {
    if (gameTitle != GameTitle::MM6 || !enabled)
        return std::nullopt;
    const auto patch = std::ranges::find_if(kPatches, [filename](const MM6DataFilePatch &candidate) {
        return std::ranges::equal(candidate.filename, filename, [](char expected, char actual) { return expected == ascii::toLower(actual); });
    });
    if (patch == kPatches.end() || sha256(original) != patch->sourceHash)
        return std::nullopt;

    std::string result;
    result.reserve(original.size());
    size_t cursor = 0;
    for (const MM6DataByteEdit &edit : patch->edits) {
        assert(edit.offset >= cursor && edit.offset <= original.size());
        assert(edit.erase <= original.size() - edit.offset);
        result.append(original.substr(cursor, edit.offset - cursor));
        if (!edit.replacement.empty())
            result.append(reinterpret_cast<const char *>(edit.replacement.data()), edit.replacement.size());
        cursor = edit.offset + edit.erase;
    }
    result.append(original.substr(cursor));
    return result;
}
