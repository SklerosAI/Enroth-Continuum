#include "MM8MonsterPalettes.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "Utility/Sha256.h"
#include "Utility/String/Ascii.h"

using Rule = mm8::PaletteRecolourRule;

struct PaletteHsv {
    double h = 0; // Degrees.
    double s = 0;
    double v = 0;
};

struct MonsterPaletteVariant {
    int family = 0; // Variants of one family are recoloured together or not at all.
    int sourceId = 0; // Palette the recolour starts from.
    int targetId = 0; // Palette id of the result, also the variant's sprite number.
    int frameId = 0; // Palette the variant's sprite frames name in the original `dsft.bin`.
    std::span<const Rule> rules;
};

static constexpr Rule ratFeet = {.minSaturation = 0.45, .hueLow = 340, .hueHigh = 45, .hueShift = -12, .saturationScale = 1.6, .valueScale = 0.8, .stop = true};
static constexpr std::array wereratA = {ratFeet, Rule{.minSaturation = 0.12, .hueShift = 80, .saturationScale = 0.75}};
static constexpr std::array wereratB = {ratFeet};
static constexpr std::array wereratC = {ratFeet, Rule{.minSaturation = 0.12, .hueShift = -75, .saturationScale = 0.9, .valueScale = 0.8}};

static constexpr std::array dragonA = {Rule{.minSaturation = 0.2, .hueShift = -6, .saturationScale = 1.05, .valueScale = 0.88}};
static constexpr std::array dragonB = {Rule{.minSaturation = 0.2, .hueShift = -120, .saturationScale = 0.8, .valueScale = 0.78},
                                Rule{.maxSaturation = 0.2, .valueScale = 0.85}};
static constexpr std::array dragonC = {Rule{.minSaturation = 0.2, .hueShift = -110, .saturationScale = 0.85, .valueScale = 0.42},
                                Rule{.maxSaturation = 0.2, .valueScale = 0.5}};
static constexpr std::array wimpyDragonA = {Rule{.minSaturation = 0.2, .hueShift = 125, .saturationScale = 0.75}};
static constexpr std::array wimpyDragonB = {Rule{.minSaturation = 0.2, .hueShift = 58, .saturationScale = 0.6, .valueScale = 0.95}};

static constexpr Rule flameCore = {.maxValue = 0.75, .stop = true};
static constexpr Rule flameMiddle = {.maxValue = 0.92, .saturationScale = 0.85, .stop = true};
static constexpr std::array fireA = {flameCore, flameMiddle, Rule{.minSaturation = 0.1, .hueShift = 104, .saturationScale = 0.45, .valueOffset = 0.05}};
static constexpr std::array fireB = {flameCore, flameMiddle, Rule{.minSaturation = 0.1, .hueShift = -169, .saturationScale = 0.45, .valueOffset = 0.05}};
static constexpr std::array fireC = {flameCore, flameMiddle, Rule{.minSaturation = 0.1, .hueShift = -109, .saturationScale = 0.45, .valueOffset = 0.05}};

static constexpr std::array waterC = {Rule{.minSaturation = 0.1, .hueShift = 67}};
static constexpr std::array airA = {Rule{.hue = 125, .saturationOffset = 0.22}};
static constexpr std::array airC = {Rule{.hue = 272, .saturationOffset = 0.28, .valueScale = 0.8}};

static constexpr std::array direWolfA = {Rule{.hue = 110, .saturationScale = 0, .saturationOffset = 0.2}};
static constexpr std::array direWolfC = {Rule{.minSaturation = 0.3, .hueLow = 70, .hueHigh = 170, .hue = 0, .saturationOffset = 0.6, .valueOffset = 0.4, .stop = true},
                                  Rule{.hue = 272, .saturationScale = 0, .saturationOffset = 0.15, .valueScale = 0.5}};

static constexpr std::array serpentmanA = {Rule{.minSaturation = 0.12, .hueShift = 85, .saturationScale = 0.85}};
static constexpr std::array serpentmanB = {Rule{.minSaturation = 0.12, .hueShift = -161, .saturationScale = 0.9}};
static constexpr std::array serpentmanC = {Rule{.minSaturation = 0.12, .hueShift = -101, .valueScale = 0.85}};

static constexpr std::array wispA = {Rule{.hue = 125, .saturationOffset = 0.35}};
static constexpr std::array wispB = {Rule{.saturationScale = 0}};
static constexpr std::array wispC = {Rule{.hue = 272, .saturationOffset = 0.45}};

static constexpr std::array unicornA = {Rule{.hue = 125, .saturationScale = 0.45, .valueScale = 1.1}};
static constexpr std::array unicornC = {Rule{.hue = 262, .saturationScale = 1.2, .valueScale = 0.72}};

// Crystal Dragon and Crystal Walker share one rule per tier. Their original hues are 2 degrees apart.
static constexpr std::array crystalDragonA = {Rule{.hueShift = 154, .saturationScale = 1.1, .valueScale = 0.95}};
static constexpr std::array crystalDragonB = {Rule{.hueShift = -119, .saturationScale = 1.1, .valueScale = 0.95}};
static constexpr std::array crystalDragonC = {Rule{.hueShift = -59, .saturationScale = 1.1, .valueScale = 0.95}};
static constexpr std::array crystalWalkerA = {Rule{.hueShift = 156, .saturationScale = 1.1, .valueScale = 0.95}};
static constexpr std::array crystalWalkerB = {Rule{.hueShift = -117, .saturationScale = 1.1, .valueScale = 0.95}};
static constexpr std::array crystalWalkerC = {Rule{.hueShift = -57, .saturationScale = 1.1, .valueScale = 0.95}};

static constexpr std::array thunderbirdA = {Rule{.minSaturation = 0.2, .hueLow = 15, .hueHigh = 110, .hueShift = 70, .saturationScale = 0.8}};
static constexpr std::array thunderbirdC = {Rule{.minSaturation = 0.2, .hueLow = 15, .hueHigh = 110, .hueShift = -145, .saturationScale = 0.9, .valueScale = 0.85}};

static constexpr std::array tritonC = {Rule{.minSaturation = 0.12, .hueShift = -83}};

// Entries 8 to 92 are the shell, where Bethesda's three Dragon Turtle palettes differ.
static constexpr std::array dragonTurtleA = {Rule{.minSaturation = 0.15, .firstIndex = 8, .lastIndex = 92, .hueShift = 11}};
static constexpr std::array dragonTurtleB = {Rule{.minSaturation = 0.15, .firstIndex = 8, .lastIndex = 92, .hueShift = 70, .saturationScale = 1.3}};
static constexpr std::array dragonTurtleC = {Rule{.minSaturation = 0.15, .firstIndex = 8, .lastIndex = 92, .hueShift = -148}};

static constexpr std::array boulderA = {Rule{.hue = 115, .saturationOffset = 0.1}};
static constexpr std::array boulderC = {Rule{.hue = 272, .saturationOffset = 0.2, .valueScale = 0.8}};

// Entries 132 to 235 are the hair. Wimpy Plane Guardians draw with the same three palettes.
static constexpr std::array planeGuardianA = {Rule{.minSaturation = 0.2, .firstIndex = 132, .lastIndex = 235, .hueShift = 103}};
static constexpr std::array planeGuardianB = {Rule{.minSaturation = 0.2, .firstIndex = 132, .lastIndex = 235, .hueShift = 104}};
static constexpr std::array planeGuardianC = {Rule{.minSaturation = 0.2, .firstIndex = 132, .lastIndex = 235, .hueShift = -77}};

static constexpr std::array nightmareA = {Rule{.minSaturation = 0.12, .hueShift = 46}};
static constexpr std::array nightmareB = {Rule{.minSaturation = 0.12, .hueShift = -50}};
static constexpr std::array nightmareC = {Rule{.minSaturation = 0.12, .hueShift = -90}};

// Entries 7 to 71 are the cloak.
static constexpr std::array etherKnightA = {Rule{.minSaturation = 0.12, .firstIndex = 7, .lastIndex = 71, .hueShift = 59}};
static constexpr std::array etherKnightB = {Rule{.minSaturation = 0.12, .firstIndex = 7, .lastIndex = 71, .hueShift = -54, .saturationScale = 1.4}};
static constexpr std::array etherKnightC = {Rule{.minSaturation = 0.12, .firstIndex = 7, .lastIndex = 71, .hueShift = -81}};

static constexpr std::array boneDragonA = {Rule{.hue = 120, .saturationScale = 0, .saturationOffset = 0.22}};
static constexpr std::array boneDragonC = {Rule{.hue = 272, .saturationScale = 0, .saturationOffset = 0.32, .valueScale = 0.72}};

// Tiers A, B and C turn green, blue and purple. Dragon and Wimpy Dragon form one six-step ladder by monster level.
// Variants that keep their original colours aren't listed.
static constexpr std::array<MonsterPaletteVariant, 51> variants = {{
    {1, 452, 453, 452, wereratA},
    {1, 452, 454, 452, wereratB},
    {1, 452, 455, 452, wereratC},
    {2, 492, 493, 492, dragonA},
    {2, 492, 494, 492, dragonB},
    {2, 492, 495, 492, dragonC},
    {3, 492, 653, 492, wimpyDragonA},
    {3, 492, 654, 492, wimpyDragonB},
    {4, 496, 497, 496, fireA},
    {4, 496, 498, 496, fireB},
    {4, 496, 499, 496, fireC},
    {5, 502, 501, 501, {}}, // A and B swap palettes.
    {5, 501, 502, 502, {}},
    {5, 501, 503, 501, waterC}, // The original pal503 is unused.
    {6, 508, 509, 508, airA},
    {6, 508, 511, 508, airC},
    {7, 512, 513, 512, direWolfA}, // The original pal513 and pal515 are unused.
    {7, 512, 515, 512, direWolfC},
    {8, 524, 525, 524, serpentmanA},
    {8, 524, 526, 524, serpentmanB},
    {8, 524, 527, 524, serpentmanC},
    {9, 528, 529, 528, wispA},
    {9, 528, 530, 528, wispB},
    {9, 528, 531, 528, wispC},
    {10, 544, 545, 544, unicornA},
    {10, 544, 547, 544, unicornC},
    {11, 548, 549, 548, crystalDragonA},
    {11, 548, 550, 548, crystalDragonB},
    {11, 548, 551, 548, crystalDragonC},
    {12, 553, 553, 553, thunderbirdA},
    {12, 555, 555, 555, thunderbirdC},
    {13, 579, 579, 579, tritonC},
    {14, 581, 581, 581, dragonTurtleA},
    {14, 582, 582, 582, dragonTurtleB},
    {14, 583, 583, 583, dragonTurtleC},
    {15, 588, 589, 588, boulderA},
    {15, 588, 591, 588, boulderC},
    {16, 593, 593, 593, planeGuardianA},
    {16, 594, 594, 594, planeGuardianB},
    {16, 595, 595, 595, planeGuardianC},
    {17, 596, 597, 596, crystalWalkerA},
    {17, 596, 598, 596, crystalWalkerB},
    {17, 596, 599, 596, crystalWalkerC},
    {18, 601, 601, 601, nightmareA},
    {18, 602, 602, 602, nightmareB},
    {18, 603, 603, 603, nightmareC},
    {19, 605, 605, 605, etherKnightA},
    {19, 606, 606, 606, etherKnightB},
    {19, 607, 607, 607, etherKnightC},
    {20, 616, 617, 616, boneDragonA},
    {20, 616, 619, 616, boneDragonC},
}};

// SHA-256 of the 768 RGB bytes of each original palette a recolour starts from.
static constexpr std::array<std::pair<int, std::string_view>, 29> originalHashes = {{
    {452, "deceb34eea5b0d114689b6b64dc25a4bd51c33847b507b70b3d3caba6dfb2fe0"},
    {492, "50993c3c3fb7dedc27e6f5c3e30a4de70625621970bbe866a212d27326a1fe78"},
    {496, "818f29eea56f6658742b6cc71df2dd0dbd8adb6d685b72345c650c730488da59"},
    {501, "7f2e58e33849c04840f585e791d54e96759f1accaf4910b3930f3ff8357eb05e"},
    {502, "6ea0b31ab618d9e9a753833c327c812bb450f91d1a161cf48a5623ade1e4b5cc"},
    {508, "80a28c8844e74e226ebd374fe4f09e8138716b79785addfa16588412e3568b7a"},
    {512, "470bd3a75308a977e7fdc87be37141c94b95a8c96dd731b8eff86c488f0b9d1b"},
    {524, "97a6635e2eba51c467d79e8e22904b2591c40419a693e0877976457942189b40"},
    {528, "7e22e6226490e49b6c603b5965dcd714c15de28d40831cddbd3980bcd831f74c"},
    {544, "a8fcffaaf31cf66a0fc354df03cbb7ac609b3800d3a4e1d9d110d409739a3594"},
    {548, "ae8ed9513d3a770b65eebd854b5e523d56cc5265c06d4eea6dc13e15ab7b2f1b"},
    {553, "7523bbb7ef8009aed60d3e937b46578cc554787dd894ff4597ac64ec4be2701f"},
    {555, "dcb027bfde09b4db5c7874cc8bb19107d066841eff0d0f5aed9e2c771d1d625f"},
    {579, "8e20f618b0c9b115c00cb6fff15aaf9a5b265fc825b172fe705fc382f3c2d283"},
    {581, "42f13a379226729be0dbe5891b35d026bbf0f7a8f406ae410852e5cef1199ccf"},
    {582, "44e45121d82c5e911eba926e9a832be1bf9d0478b23968a9d76a9b982feca22c"},
    {583, "3898a1fdf4d56321d0c000ca4d568274707e1ba600fc0ab2e741d83f398a91d8"},
    {588, "cba7ed62640e9b51dc7c39e93c76acdea7b15342281d95b94415586f4e8e333a"},
    {593, "9add82a83518dc44e01e91a5e66e75d7f902a964700928f8fe979e444d241c25"},
    {594, "cc1adf7714bc64aa999deaa345a5c6dd7b0044d7578e3a5012cb661e0c550f05"},
    {595, "16c6e1654609b929d75e31c81a8ce0c76766062721e89e29c5ed0b4632b1d9e4"},
    {596, "a2409e57d42d07e9f206bdaef022aa68e86657e6d2059bf30003f15e5a85c6b2"},
    {601, "7ca7420a88d044446ef8886929dec102ae3ad7e777889e8ae0aaa6a67fa2fc26"},
    {602, "960588da53c2e1541e9a16b298fb2b832a3aeb64bf250cf3dadc549a5f650b8c"},
    {603, "81595d6b50b9cc92b048c2a6dd86ef83b49f114e18b86f8d856a072264c78823"},
    {605, "751b82d0e421eb4cecc7d9a1260e493be6b77f055851d9f7facd15dfd5ce306b"},
    {606, "c50d948b102fb7ab9688f83274c40f7ab4ea64e680fb4c1771337d7e52a106da"},
    {607, "fd78a21ea4de4545c002bb1c490d4c409e4caa4f500dfe31e83e65fb04a6cc06"},
    {616, "397cfb807ed1195d047870c6e2da26137d7272d3841e62614efb5e613835d93c"},
}};

// SHA-256 of the 768 RGB bytes of the unused original palettes at recoloured ids. No original palette exists at the
// other recoloured ids that differ from their source.
static constexpr std::array<std::pair<int, std::string_view>, 3> originalTargetHashes = {{
    {503, "0aefb206e769f42ec45dfa01224c952f02dcdde12c80bd565cf20f0599290e99"},
    {513, "af9fedf97eff2252aba78766f7f45d72905467d8c1cefdf465e2404a2b161ae4"},
    {515, "27d5073e8675e5a2c81588cd22d81691e89c1a7d8db8cce06e9ccf194d09edb9"},
}};

// dsft.bin is two 32-bit counts followed by 60-byte SpriteFrame_MM7 records.
static constexpr size_t frameTableHeaderSize = 8;
static constexpr size_t frameSize = 60;
static constexpr size_t frameNameSize = 12;
static constexpr size_t framePaletteOffset = 50;

static unsigned byte(std::string_view bytes, size_t offset) {
    return static_cast<unsigned char>(bytes[offset]);
}

static unsigned word(std::string_view bytes, size_t offset) {
    return byte(bytes, offset) | (byte(bytes, offset + 1) << 8);
}

static unsigned dword(std::string_view bytes, size_t offset) {
    return word(bytes, offset) | (word(bytes, offset + 2) << 16);
}

/**
 * @param x                             Dividend.
 * @param m                             Positive divisor.
 * @return                              `x` modulo `m` with the sign of `m`, as Python's `%` computes it for floats.
 */
static double pythonModulo(double x, double m) {
    double result = std::fmod(x, m);
    if (result == 0)
        return 0;
    if (result < 0)
        result += m;
    return result;
}

/**
 * @param value                         Value to clamp.
 * @return                              `value` clamped to [0, 1], as Python's `min(1, max(0, value))`.
 */
static double clamp01(double value) {
    const double atLeastZero = value > 0 ? value : 0;
    return atLeastZero < 1 ? atLeastZero : 1;
}

static PaletteHsv toHsv(Color color) {
    const double r = color.r / 255.0;
    const double g = color.g / 255.0;
    const double b = color.b / 255.0;
    const double maxc = std::max({r, g, b});
    const double minc = std::min({r, g, b});
    if (minc == maxc)
        return {0, 0, maxc};
    const double range = maxc - minc;
    const double rc = (maxc - r) / range;
    const double gc = (maxc - g) / range;
    const double bc = (maxc - b) / range;
    double h = 0;
    if (r == maxc) {
        h = bc - gc;
    } else if (g == maxc) {
        h = 2.0 + rc - bc;
    } else {
        h = 4.0 + gc - rc;
    }
    return {pythonModulo(h / 6.0, 1.0) * 360, range / maxc, maxc};
}

static uint8_t toByte(double channel) {
    return static_cast<uint8_t>(std::trunc(channel * 255 + 0.5)); // Python's int() truncates.
}

static Color toColor(const PaletteHsv &hsv, uint8_t alpha) {
    const double v = hsv.v;
    if (hsv.s == 0)
        return Color(toByte(v), toByte(v), toByte(v), alpha);
    const double h6 = hsv.h / 360 * 6.0;
    const int sector = static_cast<int>(h6);
    const double f = h6 - sector;
    const double p = v * (1.0 - hsv.s);
    const double q = v * (1.0 - hsv.s * f);
    const double t = v * (1.0 - hsv.s * (1.0 - f));
    switch (sector % 6) {
    case 0: return Color(toByte(v), toByte(t), toByte(p), alpha);
    case 1: return Color(toByte(q), toByte(v), toByte(p), alpha);
    case 2: return Color(toByte(p), toByte(v), toByte(t), alpha);
    case 3: return Color(toByte(p), toByte(q), toByte(v), alpha);
    case 4: return Color(toByte(t), toByte(p), toByte(v), alpha);
    default: return Color(toByte(v), toByte(p), toByte(q), alpha);
    }
}

static bool selects(const Rule &rule, int index, const PaletteHsv &hsv) {
    if (hsv.s < rule.minSaturation || hsv.s > rule.maxSaturation || hsv.v < rule.minValue || hsv.v > rule.maxValue)
        return false;
    const bool inBand = rule.hueLow <= rule.hueHigh ? rule.hueLow <= hsv.h && hsv.h <= rule.hueHigh : hsv.h >= rule.hueLow || hsv.h <= rule.hueHigh;
    return inBand && index >= rule.firstIndex && index <= rule.lastIndex;
}

static std::string rgbBytes(const Palette &palette) {
    std::string result;
    result.reserve(palette.colors.size() * 3);
    for (Color color : palette.colors) {
        result.push_back(static_cast<char>(color.r));
        result.push_back(static_cast<char>(color.g));
        result.push_back(static_cast<char>(color.b));
    }
    return result;
}

/**
 * @param name                          Name of the first frame of a sprite group in `dsft.bin`.
 * @return                              The number in a monster sprite group name like `m453a`, or 0 for other groups.
 */
static int monsterSpriteNumber(std::string_view name) {
    if (name.size() != 5 || ascii::toLower(name[0]) != 'm' || !ascii::isLower(ascii::toLower(name[4])))
        return 0;
    int result = 0;
    for (char c : name.substr(1, 3)) {
        if (c < '0' || c > '9')
            return 0;
        result = result * 10 + (c - '0');
    }
    return result;
}

/**
 * @param table                         The decompressed `dsft.bin`.
 * @param callback                      Called with the monster sprite number of each frame's group, see
 *                                      `monsterSpriteNumber()`, and the offset of the frame in `table`.
 * @return                              Whether `table` holds as many frames as its header says.
 */
static bool forEachFrame(std::string_view table, const std::function<void(int, size_t)> &callback) {
    if (table.size() < frameTableHeaderSize)
        return false;
    const size_t frameCount = dword(table, 0);
    if (frameCount > (table.size() - frameTableHeaderSize) / frameSize)
        return false;
    int group = 0;
    for (size_t i = 0; i < frameCount; i++) {
        const size_t offset = frameTableHeaderSize + i * frameSize;
        std::string_view name = table.substr(offset, frameNameSize);
        name = name.substr(0, name.find('\0'));
        if (!name.empty())
            group = monsterSpriteNumber(name); // Frames without a name continue the group before them.
        callback(group, offset);
    }
    return true;
}

/**
 * @param variant                       Variant to check.
 * @param originalPalette               Returns the installed palette with the given id.
 * @param groupPalettes                 Palette ids named by the frames of each sprite group in the installed `dsft.bin`.
 * @return                              Whether the install leaves the variant's palette id and frames as MM8 ships them.
 */
static bool variantAsShipped(const MonsterPaletteVariant &variant, const std::function<std::optional<Palette>(int)> &originalPalette,
                             const std::unordered_map<int, std::unordered_set<int>> &groupPalettes) {
    if (variant.targetId != variant.sourceId && !std::ranges::contains(originalHashes, variant.targetId, &std::pair<int, std::string_view>::first)) {
        const std::optional<Palette> installed = originalPalette(variant.targetId);
        const auto original = std::ranges::find(originalTargetHashes, variant.targetId, &std::pair<int, std::string_view>::first);
        if (original == originalTargetHashes.end() ? installed.has_value() : !installed || sha256(rgbBytes(*installed)) != original->second)
            return false; // A mod's own palette at this id.
    }
    const auto pos = groupPalettes.find(variant.targetId);
    if (pos == groupPalettes.end())
        return true;
    if (variant.targetId != variant.frameId)
        return !pos->second.contains(variant.targetId); // A mod pointed these frames at its own palette.
    return variant.targetId == variant.sourceId || std::ranges::all_of(pos->second, [&](int id) { return id == variant.targetId; });
}

Palette mm8::recolourPalette(const Palette &palette, std::span<const PaletteRecolourRule> rules) {
    Palette result = palette;
    for (int i = 1; i < 256; i++) {
        PaletteHsv entry = toHsv(palette.colors[i]);
        for (const Rule &rule : rules) {
            if (!selects(rule, i, entry))
                continue;
            entry.h = pythonModulo(rule.hue.value_or(entry.h) + rule.hueShift, 360);
            entry.s = clamp01(entry.s * rule.saturationScale + rule.saturationOffset);
            entry.v = clamp01(entry.v * rule.valueScale + rule.valueOffset);
            if (rule.stop)
                break;
        }
        result.colors[i] = toColor(entry, palette.colors[i].a);
    }
    return result;
}

std::unordered_map<int, Palette> mm8::monsterPalettes(GameTitle title, std::string_view frameTable,
                                                       const std::function<std::optional<Palette>(int)> &originalPalette) {
    std::unordered_map<int, Palette> result;
    if (title != GameTitle::MM8)
        return result;
    std::unordered_map<int, std::unordered_set<int>> groupPalettes;
    const auto collectPalette = [&](int group, size_t offset) { groupPalettes[group].insert(word(frameTable, offset + framePaletteOffset)); };
    if (!forEachFrame(frameTable, collectPalette))
        return result;
    std::unordered_map<int, Palette> originals;
    for (const auto &[id, hash] : originalHashes)
        if (std::optional<Palette> palette = originalPalette(id); palette && sha256(rgbBytes(*palette)) == hash)
            originals.emplace(id, *palette);
    for (const MonsterPaletteVariant &variant : variants) {
        const bool recognized = std::ranges::all_of(variants, [&](const MonsterPaletteVariant &other) {
            return other.family != variant.family ||
                   (originals.contains(other.sourceId) && variantAsShipped(other, originalPalette, groupPalettes));
        });
        if (recognized)
            result.emplace(variant.targetId, recolourPalette(originals.at(variant.sourceId), variant.rules));
    }
    return result;
}

std::optional<std::string> mm8::repointMonsterFrames(GameTitle title, std::string_view filename, std::string_view original,
                                                     const std::unordered_map<int, Palette> &palettes) {
    if (title != GameTitle::MM8 || !ascii::noCaseEquals(filename, "dsft.bin") || original.size() < frameTableHeaderSize)
        return std::nullopt;
    std::unordered_map<int, int> framePalettes;
    for (const MonsterPaletteVariant &variant : variants)
        if (variant.frameId != variant.targetId && palettes.contains(variant.targetId))
            framePalettes.emplace(variant.targetId, variant.frameId);
    if (framePalettes.empty())
        return std::nullopt;

    std::string result(original);
    bool changed = false;
    const bool complete = forEachFrame(original, [&](int group, size_t offset) {
        const auto pos = framePalettes.find(group);
        if (pos == framePalettes.end() || static_cast<int>(word(original, offset + framePaletteOffset)) != pos->second)
            return;
        result[offset + framePaletteOffset] = static_cast<char>(group & 0xFF);
        result[offset + framePaletteOffset + 1] = static_cast<char>(group >> 8);
        changed = true;
    });
    if (!complete || !changed)
        return std::nullopt;
    return result;
}
