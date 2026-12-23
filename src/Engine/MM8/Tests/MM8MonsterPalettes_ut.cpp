#include <array>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "Testing/Unit/MM8TestData.h"
#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8MonsterPalettes.h"
#include "Library/Image/Palette.h"
#include "Library/Lod/LodReader.h"
#include "Library/LodFormats/LodFormats.h"
#include "Library/LodFormats/LodImage.h"
#include "Utility/Sha256.h"
#include "Utility/String/Format.h"

using Rule = mm8::PaletteRecolourRule;

// SHA-256 of the 768 RGB bytes of each recoloured palette, computed independently with Python's colorsys.
static constexpr std::array<std::pair<int, std::string_view>, 51> recolouredHashes = {{
    {453, "5cb6d1149b83fccb3e923306e74ed2afe448755bf7dc689bbb29b5c60857bebd"}, // Wererat A
    {454, "00ab52f3397993c898c448236302574b096fa3ef04ce1636da0b2c86dfe6663f"}, // Wererat B
    {455, "2f42de80acb9e48a926ac4c391d9ba5a27727bf8de3e92f4b7e2ea15a8a486bb"}, // Wererat C
    {493, "d830044b5ccbe9e926ce4c8fd7711f8e9b149d384bd8035b6b0d0f5a74669e31"}, // Dragon A
    {494, "bc9852d8f99e7ca1ef7ab7ccdc6338c2efa2e186e920a578806034691af34271"}, // Dragon B
    {495, "6165121f05bb0bbfdc5eea14c667a9b9bf689a31593cfe12b14d4a13ac8f23f6"}, // Dragon C
    {497, "c6f2b4d38e14089958769c3d3fdc47608caa6f7bd97904d751df51b8572303d2"}, // Fire Elemental A
    {498, "5755de85bfdf8eb247b291a0c264fe0b3a817ecd02a268308301221e95e2dcb1"}, // Fire Elemental B
    {499, "31e5411155c2c3da0ffd795e41d58f34d79a9d651620838a01d3a7d64210dcca"}, // Fire Elemental C
    {501, "6ea0b31ab618d9e9a753833c327c812bb450f91d1a161cf48a5623ade1e4b5cc"}, // Water Elemental A
    {502, "7f2e58e33849c04840f585e791d54e96759f1accaf4910b3930f3ff8357eb05e"}, // Water Elemental B
    {503, "7c6f61867d3b58d4f4f6d4e8d135ad3179aab1e6d86a1af8a8fde179a974ef18"}, // Water Elemental C
    {509, "057312c17be2525704e63def2df64287b2881a81c153ffc3374bba383cef8a56"}, // Air Elemental A
    {511, "0e4336d84493b701a1b48e07626054b0640f3e64106979eeb88dabe63ca8c0c9"}, // Air Elemental C
    {513, "816794add6d51379502dfd947ef4d258406585156a2f259105c264e04149140c"}, // Dire Wolf A
    {515, "fe3fe638135c4b98b1f8474006bc5d66d42b0ac6612729c9e7dfacf0ac53b5ca"}, // Dire Wolf C
    {525, "05518fe836f87f9efd7f71c4d76868ab94642abc0e88618b0d4ffd5abe9473fa"}, // Serpentman A
    {526, "31dffd48e4786fd3010622807418cde06cdd16ddebfb69ff51d014466ccbfde1"}, // Serpentman B
    {527, "cb24c285279d292e495a07d9ebeec41d664180a29dec4f71f9f30b29cda800c0"}, // Serpentman C
    {529, "d989ef72c8044d69bf679944c2bcf5fd73797fc76a986dbb55b0e341bd485007"}, // Will o' Wisp A
    {530, "b93ae24d8b79f3128e4815ef71f54dbda84b6658d3238b7b51aa8b45ed727d0d"}, // Will o' Wisp B
    {531, "937e7b3720774ed2bdb71200838da895b726333281b642000f57942b30ef31bb"}, // Will o' Wisp C
    {545, "05f12c29b942ca4a9d7277fc9ca9bd5b6e4b471df887f6d4154ebbc0a5cc410d"}, // Unicorn A
    {547, "31a3a669af26366314706550ae8d7675b671674f15f954ce8feba1eadb6cad4e"}, // Unicorn C
    {549, "225d6fc4d7f25e0c19b2030ba898e3a09cb87cc5c57a9ef880cd9cbf19bab5df"}, // Crystal Dragon A
    {550, "37ec2cd024f64747edda31006bd45b39d856cb9a67d8bd455c246cdd1549b4c0"}, // Crystal Dragon B
    {551, "5b1438c1fa890c3801513ff5862b5fd91ca12741e6d136da35c07dea7f329ddf"}, // Crystal Dragon C
    {553, "7ee7c7fb6b1916f8c9e7e8c0b517ea4057d8d468d4a1eb4c842f1e898bb3ec29"}, // Thunderbird A
    {555, "cdf72657a63ce81a7a8ad125d60b4b6b4a70d980cb2aeb057b6411b7f002048e"}, // Thunderbird C
    {579, "74fe8437971140643efe03d5de3794a638b10c8cf2dad922353c0c07a5f6b6ec"}, // Triton C
    {581, "1d0f851d7f4fb7bf996972757eab61a88b91648a520575c5b8833bcc081a24d4"}, // Dragon Turtle A
    {582, "8e4bd719e1c8764a3fcd46e84e466ef901386134dc30d9a8edc7fa1c012feb2d"}, // Dragon Turtle B
    {583, "b216d0a897c15faa3478160803931166043b50cf7cfc5c123919d0a83b1f0441"}, // Dragon Turtle C
    {589, "ab7154a980199f1cae815e5a23db5f3f8e892d9826e74a181829bef24948ded0"}, // Malevolent Boulder A
    {591, "e27955847215f8851e278f64394bc25dc774080fab73000fdbf1690c402924c3"}, // Malevolent Boulder C
    {593, "fd66e0cfe767014e5ccb642d354799ba7703bd1a680111c7297706ea79399fe7"}, // Plane Guardian A
    {594, "d967050c153e86c5b47537f7af45dee5193c41df5c8c4dd2e4723fc162293f54"}, // Plane Guardian B
    {595, "8905ddca72ae6d3c746b4fe21b1e6493c09bd02efd58a1600afc69001888fc60"}, // Plane Guardian C
    {597, "ff0bfa4f985c02f0818c62536823bdc1c98add1efce8518eb6ddb63835d897b5"}, // Crystal Walker A
    {598, "2e9da317a87170e9c635fa7950460bd71a19663a4e41a81a1094a70e5d9615dd"}, // Crystal Walker B
    {599, "d161d3482ab19cee1212cf601d4e5683d8b443d12070c35e608f32dad61ac4f3"}, // Crystal Walker C
    {601, "f67de3ce3b7fa96eb6bd15cfa2729125c2b187ddee7cdce9d9d16f38494a1d94"}, // Nightmare A
    {602, "dc725448ca0e0d5b2bf28c829d876b607c9cc8086b840acc8b10e6a26ee31631"}, // Nightmare B
    {603, "12bd2351e7b531c1f1fdc9251c745d2d33f43257cc3851ec3dc82dce411084a3"}, // Nightmare C
    {605, "9bba238cd8f921c5a8799eb7fd35539312e1126ab212344308709390c0485bc9"}, // Ether Knight A
    {606, "5a0b72bfbe99c06a6a847f230bad2166c00174ef6ba55f095001361cb00b67ae"}, // Ether Knight B
    {607, "03660e03acc519a9e8ad16cd64370fe3f1116eaa6c5640d60780c1f4d1029719"}, // Ether Knight C
    {617, "39f9c2d58ba03d79b651e2825cd2f25bb5c668c3a81420611c912c00e7f6f65b"}, // Bone Dragon A
    {619, "437bd028b82d2e08e95a0264a907d9079e37c313ba4db5770343626c712dac8b"}, // Bone Dragon C
    {653, "34785f779511c53f12576f1ab7e72ad80f3dcaca860403bd7c9b78a47244d0c8"}, // Wimpy Dragon A
    {654, "88c4ed125c2c3c729f5b0d6dd3af5b115d8b7cf734ea5fcf7c9aea66ca15f6e7"}, // Wimpy Dragon B
}};

static Palette makePalette(std::initializer_list<std::pair<int, Color>> entries) {
    Palette result;
    for (const auto &[index, color] : entries)
        result.colors[index] = color;
    return result;
}

static std::string rgbBytes(const Palette &palette) {
    std::string result;
    for (Color color : palette.colors) {
        result.push_back(static_cast<char>(color.r));
        result.push_back(static_cast<char>(color.g));
        result.push_back(static_cast<char>(color.b));
    }
    return result;
}

static std::optional<Palette> lodPalette(const LodReader &bitmaps, int paletteId) {
    const std::string name = fmt::format("pal{:03}", paletteId);
    if (!bitmaps.exists(name))
        return std::nullopt;
    return lod::decodeImage(bitmaps.read(name)).palette;
}

static void appendFrame(std::string *table, std::string_view name, int paletteId) {
    std::string frame(60, '\0');
    frame.replace(0, name.size(), name);
    frame[50] = static_cast<char>(paletteId & 0xFF);
    frame[51] = static_cast<char>(paletteId >> 8);
    *table += frame;
}

static int framePalette(std::string_view table, int frame) {
    const size_t offset = 8 + frame * 60 + 50;
    return static_cast<unsigned char>(table[offset]) | (static_cast<unsigned char>(table[offset + 1]) << 8);
}

UNIT_TEST(MM8MonsterPalettes, HueShiftTurnsTheSelectedEntries) {
    // A rule turns the hue of the entries it selects. Entry 0 and greys below the saturation floor stay as they are.
    const Palette original = makePalette({{0, Color(255, 0, 0)}, {1, Color(255, 0, 0)}, {2, Color(128, 128, 128)}, {3, Color(200, 100, 50)}});
    const std::array rules = {Rule{.minSaturation = 0.2, .hueShift = 120}};
    const Palette result = mm8::recolourPalette(original, rules);
    EXPECT_EQ(result.colors[0], Color(255, 0, 0));
    EXPECT_EQ(result.colors[1], Color(0, 255, 0));
    EXPECT_EQ(result.colors[2], Color(128, 128, 128));
    EXPECT_EQ(result.colors[3], Color(50, 200, 100));
    EXPECT_EQ(rgbBytes(mm8::recolourPalette(original, {})), rgbBytes(original));
}

UNIT_TEST(MM8MonsterPalettes, SaturationAndValueAreScaledAndClamped) {
    // Saturation and value are scaled, offset and clamped to [0, 1].
    const Palette original = makePalette({{1, Color(255, 0, 0)}, {2, Color(200, 100, 50)}, {3, Color(200, 100, 50)}});
    const std::array rules = {Rule{.firstIndex = 1, .lastIndex = 1, .saturationScale = 0.5, .valueScale = 0.5},
                              Rule{.firstIndex = 2, .lastIndex = 2, .saturationOffset = 2, .valueOffset = -2},
                              Rule{.firstIndex = 3, .lastIndex = 3, .saturationScale = 3, .valueOffset = 1}};
    const Palette result = mm8::recolourPalette(original, rules);
    EXPECT_EQ(result.colors[1], Color(128, 64, 64));
    EXPECT_EQ(result.colors[2], Color(0, 0, 0));
    EXPECT_EQ(result.colors[3], Color(255, 85, 0));
}

UNIT_TEST(MM8MonsterPalettes, StoppedEntriesSkipLaterRules) {
    // Entries a stop rule selects are left out of every later rule, the others go on to it.
    const Palette original = makePalette({{1, Color(64, 0, 0)}, {2, Color(255, 0, 0)}});
    const std::array rules = {Rule{.maxValue = 0.5, .stop = true}, Rule{.hueShift = 240}};
    const Palette result = mm8::recolourPalette(original, rules);
    EXPECT_EQ(result.colors[1], Color(64, 0, 0));
    EXPECT_EQ(result.colors[2], Color(0, 0, 255));
}

UNIT_TEST(MM8MonsterPalettes, LaterRulesSeeEarlierResults) {
    // Each rule selects by the colour the rules before it left.
    const Palette original = makePalette({{1, Color(255, 0, 0)}, {2, Color(0, 0, 255)}});
    const std::array rules = {Rule{.hueShift = 120}, Rule{.hueLow = 100, .hueHigh = 140, .hueShift = 120}};
    const Palette result = mm8::recolourPalette(original, rules);
    EXPECT_EQ(result.colors[1], Color(0, 0, 255));
    EXPECT_EQ(result.colors[2], Color(255, 0, 0));
}

UNIT_TEST(MM8MonsterPalettes, IndexRangeAndHueBandLimitTheRule) {
    // A rule only selects entries inside its index range and its hue band, and a band can wrap past 360.
    const Palette reds = makePalette({{1, Color(255, 0, 0)}, {2, Color(255, 0, 0)}, {3, Color(255, 0, 0)}, {4, Color(255, 0, 0)}});
    const std::array middle = {Rule{.firstIndex = 2, .lastIndex = 3, .hueShift = 120}};
    const Palette shifted = mm8::recolourPalette(reds, middle);
    EXPECT_EQ(shifted.colors[1], Color(255, 0, 0));
    EXPECT_EQ(shifted.colors[2], Color(0, 255, 0));
    EXPECT_EQ(shifted.colors[3], Color(0, 255, 0));
    EXPECT_EQ(shifted.colors[4], Color(255, 0, 0));

    const Palette warm = makePalette({{1, Color(255, 0, 42)}, {2, Color(255, 128, 0)}, {3, Color(255, 255, 0)}}); // Hues 350, 30 and 60.
    const std::array band = {Rule{.hueLow = 340, .hueHigh = 45, .hue = 240}};
    const Palette banded = mm8::recolourPalette(warm, band);
    EXPECT_EQ(banded.colors[1], Color(0, 0, 255));
    EXPECT_EQ(banded.colors[2], Color(0, 0, 255));
    EXPECT_EQ(banded.colors[3], Color(255, 255, 0));
}

UNIT_TEST(MM8MonsterPalettes, CrystalShiftsLandOnOneColour) {
    // Crystal Dragon and Crystal Walker of one tier look like one material although their originals are 2 degrees apart.
    const Palette dragon = makePalette({{1, Color(240, 0, 8)}}); // Hue 358.
    const Palette walker = makePalette({{1, Color(240, 0, 16)}}); // Hue 356.
    const std::array dragonRules = {Rule{.hueShift = 154, .saturationScale = 1.1, .valueScale = 0.95}};
    const std::array walkerRules = {Rule{.hueShift = 156, .saturationScale = 1.1, .valueScale = 0.95}};
    EXPECT_EQ(mm8::recolourPalette(dragon, dragonRules).colors[1], Color(0, 228, 122));
    EXPECT_EQ(mm8::recolourPalette(walker, walkerRules).colors[1], Color(0, 228, 122));
}

UNIT_TEST(MM8MonsterPalettes, UnrecognizedPalettesAreLeftAlone) {
    // Only the exact original palettes are recoloured. Other palettes and other titles get nothing.
    const Palette grey = makePalette({{1, Color(128, 128, 128)}});
    const std::string table(8, '\0');
    for (GameTitle title : {GameTitle::MM6, GameTitle::MM7, GameTitle::MM8}) {
        EXPECT_TRUE(mm8::monsterPalettes(title, table, [&](int) { return std::optional<Palette>(grey); }).empty());
        EXPECT_TRUE(mm8::monsterPalettes(title, table, [](int) { return std::optional<Palette>(); }).empty());
    }
}

UNIT_TEST(MM8MonsterPalettes, FramesOfARecolouredVariantNameItsPalette) {
    // A recoloured variant's frames name its own palette. Frames of other groups or other palettes stay as they are.
    std::string table(8, '\0');
    table[0] = 7;
    appendFrame(&table, "m453a", 452);
    appendFrame(&table, "", 452);
    appendFrame(&table, "", 460);
    appendFrame(&table, "m452a", 452);
    appendFrame(&table, "m454a", 452);
    appendFrame(&table, "m593a", 593);
    appendFrame(&table, "M453W", 452);
    const std::unordered_map<int, Palette> palettes = {{453, Palette()}, {593, Palette()}};

    const std::optional<std::string> result = mm8::repointMonsterFrames(GameTitle::MM8, "DSFT.BIN", table, palettes);
    ASSERT_TRUE(result);
    EXPECT_EQ(result->size(), table.size());
    const std::array<int, 7> expected = {453, 453, 460, 452, 452, 593, 453};
    for (int frame = 0; frame < 7; frame++)
        EXPECT_EQ(framePalette(*result, frame), expected[frame]) << "frame " << frame;
    for (size_t i = 0; i < table.size(); i++)
        if (i < 8 || ((i - 8) % 60 != 50 && (i - 8) % 60 != 51))
            EXPECT_EQ((*result)[i], table[i]) << "at " << i;

    EXPECT_FALSE(mm8::repointMonsterFrames(GameTitle::MM8, "dsft.bin", *result, palettes));
    EXPECT_FALSE(mm8::repointMonsterFrames(GameTitle::MM8, "dsft.bin", table, {}));
    EXPECT_FALSE(mm8::repointMonsterFrames(GameTitle::MM8, "dtft.bin", table, palettes));
    EXPECT_FALSE(mm8::repointMonsterFrames(GameTitle::MM7, "dsft.bin", table, palettes));
}

UNIT_TEST(MM8MonsterPalettes, RecognizesTheOriginalPalettes) {
    // The A, B and C variants of MM8 monster families shared one palette or looked alike.
    auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;
    LodReader bitmaps;
    bitmaps.open(data->read("data/bitmaps.lod"));
    auto original = [&](int paletteId) { return lodPalette(bitmaps, paletteId); };
    const std::string table(data->textData("dsft.bin").str());

    const std::unordered_map<int, Palette> palettes = mm8::monsterPalettes(GameTitle::MM8, table, original);
    EXPECT_EQ(palettes.size(), recolouredHashes.size());
    for (const auto &[paletteId, hash] : recolouredHashes) {
        ASSERT_TRUE(palettes.contains(paletteId)) << "pal" << paletteId;
        EXPECT_EQ(sha256(rgbBytes(palettes.at(paletteId))), hash) << "pal" << paletteId;
    }

    EXPECT_TRUE(mm8::monsterPalettes(GameTitle::MM7, table, original).empty());
    EXPECT_TRUE(mm8::monsterPalettes(GameTitle::MM8, table.substr(0, table.size() / 2), original).empty());
    const std::unordered_map<int, Palette> withoutWererats = mm8::monsterPalettes(GameTitle::MM8, table, [&](int paletteId) {
        std::optional<Palette> result = original(paletteId);
        if (paletteId == 452)
            result->colors[5].r ^= 1;
        return result;
    });
    EXPECT_EQ(withoutWererats.size(), recolouredHashes.size() - 3);
    for (int paletteId : {453, 454, 455})
        EXPECT_FALSE(withoutWererats.contains(paletteId)) << "pal" << paletteId;
}

UNIT_TEST(MM8MonsterPalettes, RepointsTheFramesOfTheOriginalTable) {
    // The A, B and C variants of MM8 monster families drew their sprite frames with one shared palette.
    auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;
    LodReader bitmaps;
    bitmaps.open(data->read("data/bitmaps.lod"));
    const std::string original(data->textData("dsft.bin").str());
    const std::unordered_map<int, Palette> palettes =
        mm8::monsterPalettes(GameTitle::MM8, original, [&](int paletteId) { return lodPalette(bitmaps, paletteId); });

    const std::optional<std::string> fixed = mm8::repointMonsterFrames(GameTitle::MM8, "dsft.bin", original, palettes);
    ASSERT_TRUE(fixed);
    ASSERT_EQ(fixed->size(), original.size());
    const int frameCount = static_cast<unsigned char>(original[0]) | (static_cast<unsigned char>(original[1]) << 8);
    int changed = 0;
    for (int frame = 0; frame < frameCount; frame++) {
        if (framePalette(*fixed, frame) == framePalette(original, frame))
            continue;
        EXPECT_TRUE(palettes.contains(framePalette(*fixed, frame))) << "frame " << frame;
        changed++;
    }
    EXPECT_EQ(changed, 1230);
    const size_t framesEnd = 8 + static_cast<size_t>(frameCount) * 60;
    for (size_t i = 0; i < framesEnd; i++)
        if (i < 8 || ((i - 8) % 60 != 50 && (i - 8) % 60 != 51))
            ASSERT_EQ((*fixed)[i], original[i]) << "at " << i;
    EXPECT_EQ(fixed->substr(framesEnd), original.substr(framesEnd));
    EXPECT_FALSE(mm8::repointMonsterFrames(GameTitle::MM8, "dsft.bin", *fixed, palettes));

    std::unordered_map<int, Palette> withoutWererats = palettes;
    for (int paletteId : {453, 454, 455})
        withoutWererats.erase(paletteId);
    const std::optional<std::string> partial = mm8::repointMonsterFrames(GameTitle::MM8, "dsft.bin", original, withoutWererats);
    ASSERT_TRUE(partial);
    int partiallyChanged = 0;
    for (int frame = 0; frame < frameCount; frame++)
        partiallyChanged += framePalette(*partial, frame) != framePalette(original, frame);
    EXPECT_EQ(partiallyChanged, 1230 - 3 * 34);
}

UNIT_TEST(MM8MonsterPalettes, AModPaletteAtARecolouredIdKeepsItsFamilyAsSupplied) {
    // A palette a mod ships at a recoloured id, new or in place of an unused original, is served as the mod supplies it.
    auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;
    LodReader bitmaps;
    bitmaps.open(data->read("data/bitmaps.lod"));
    const std::string table(data->textData("dsft.bin").str());
    const Palette modded = makePalette({{1, Color(10, 20, 30)}});
    for (const auto &[moddedId, family] : {std::pair{454, std::array{453, 454, 455}}, std::pair{503, std::array{501, 502, 503}}}) {
        SCOPED_TRACE(moddedId);
        const std::unordered_map<int, Palette> palettes = mm8::monsterPalettes(GameTitle::MM8, table, [&](int paletteId) {
            return paletteId == moddedId ? std::optional<Palette>(modded) : lodPalette(bitmaps, paletteId);
        });
        EXPECT_EQ(palettes.size(), recolouredHashes.size() - 3);
        for (int paletteId : family)
            EXPECT_FALSE(palettes.contains(paletteId)) << "pal" << paletteId;
    }
}

static std::string repointGroups(std::string_view original, std::initializer_list<std::pair<std::string_view, int>> groups) {
    // Points every frame of each named sprite group at the given palette.
    std::string result(original);
    const int frameCount = static_cast<unsigned char>(original[0]) | (static_cast<unsigned char>(original[1]) << 8);
    std::string_view group;
    for (int frame = 0; frame < frameCount; frame++) {
        const size_t offset = 8 + frame * 60;
        if (result[offset] != '\0')
            group = std::string_view(result).substr(offset, 4);
        for (const auto &[prefix, paletteId] : groups) {
            if (group != prefix)
                continue;
            result[offset + 50] = static_cast<char>(paletteId & 0xFF);
            result[offset + 51] = static_cast<char>(paletteId >> 8);
        }
    }
    return result;
}

UNIT_TEST(MM8MonsterPalettes, FramesAModRepointedKeepTheirFamilyAsSupplied) {
    // A frame table that already swaps the Water Elemental A and B palettes, or points the Wererat B frames at pal454,
    // is not recoloured on top.
    auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;
    LodReader bitmaps;
    bitmaps.open(data->read("data/bitmaps.lod"));
    const std::string original(data->textData("dsft.bin").str());
    for (const auto &[table, family] : {std::pair{repointGroups(original, {{"m501", 502}, {"m502", 501}}), std::array{501, 502, 503}},
                                        std::pair{repointGroups(original, {{"m454", 454}}), std::array{453, 454, 455}}}) {
        SCOPED_TRACE(family[0]);
        const std::unordered_map<int, Palette> palettes =
            mm8::monsterPalettes(GameTitle::MM8, table, [&](int paletteId) { return lodPalette(bitmaps, paletteId); });
        EXPECT_EQ(palettes.size(), recolouredHashes.size() - 3);
        for (int paletteId : family)
            EXPECT_FALSE(palettes.contains(paletteId)) << "pal" << paletteId;
    }
}

UNIT_TEST(MM8MonsterPalettes, FramesAModPointedAtAnotherPaletteKeepTheirFamilyAsSupplied) {
    // Wererat A frames a mod pointed at the Dragon palette left the rest of the Wererats recoloured, and Thunderbird A
    // frames pointed elsewhere left Thunderbird C recoloured.
    auto data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;
    LodReader bitmaps;
    bitmaps.open(data->read("data/bitmaps.lod"));
    const std::string original(data->textData("dsft.bin").str());
    for (const auto &[group, family] : {std::pair{std::string_view("m453"), std::vector{453, 454, 455}},
                                        std::pair{std::string_view("m553"), std::vector{553, 555}}}) {
        SCOPED_TRACE(group);
        const std::string table = repointGroups(original, {{group, 492}});
        const std::unordered_map<int, Palette> palettes =
            mm8::monsterPalettes(GameTitle::MM8, table, [&](int paletteId) { return lodPalette(bitmaps, paletteId); });
        EXPECT_EQ(palettes.size(), recolouredHashes.size() - family.size());
        for (int paletteId : family)
            EXPECT_FALSE(palettes.contains(paletteId)) << "pal" << paletteId;
    }
}
