#include "MM8Paperdoll.h"

#include <algorithm>
#include <array>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Engine/AssetsManager.h"
#include "Engine/MM8/MM8Executable.h"
#include "Engine/MM8/MM8Portraits.h"
#include "Engine/MM8/MM8RosterRules.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/ItemEnumFunctions.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Localization.h"
#include "Engine/Graphics/Renderer/Renderer.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UICharacter.h"

#include "Utility/Exception.h"
#include "Utility/String/Ascii.h"

// SklerosAI implementation. Layer coordinates and roles are documented by GrayFace's public reference:
// https://github.com/GrayFace/MMExtension/tree/9d73c0ff0482bd231ea522f752f4fe9b26640925/Misc/Paper%20Doll/mm8
// The original GOG executable supplies face bindings and body positions, rather than MM7 face aliases.
struct MM8PaperdollFit {
    std::string_view picture;
    int model;
    std::string_view piece;
    std::string_view image;
    Pointi position;
};

static constexpr MM8PaperdollFit fits[] = {
    {"item122", 0, "", "item122v1a", {51, 79}},
    {"item122", 0, "scarf", "item122v1b", {84, 80}},
    {"item122", 1, "", "item122v2a", {47, 90}},
    {"item122", 1, "scarf", "item122v2b", {75, 90}},
    {"item122", 2, "", "item122v1a", {40, 120}},
    {"item122", 2, "scarf", "item122v1b", {68, 120}},
    {"item122", 3, "", "item122v1a", {41, 94}},
    {"item122", 3, "scarf", "item122v1b", {61, 99}},
    {"item123", 0, "", "item123v1a", {54, 81}},
    {"item123", 0, "scarf", "item123v1b", {77, 81}},
    {"item123", 1, "", "item123v2a", {54, 91}},
    {"item123", 1, "scarf", "item123v2b", {67, 91}},
    {"item123", 2, "", "item123v1a", {40, 119}},
    {"item123", 2, "scarf", "item123v1b", {64, 116}},
    {"item123", 3, "", "item123v1a", {39, 94}},
    {"item123", 3, "scarf", "item123v1b", {61, 99}},
    {"item124", 0, "", "item124v1a", {56, 82}},
    {"item124", 0, "scarf", "item124v1b", {76, 76}},
    {"item124", 1, "", "item124v2a", {60, 91}},
    {"item124", 1, "scarf", "item124v2b", {69, 91}},
    {"item124", 2, "", "item124v1a", {40, 115}},
    {"item124", 2, "scarf", "item124v1b", {65, 113}},
    {"item124", 3, "", "item124v1a", {44, 103}},
    {"item124", 3, "scarf", "item124v1b", {65, 99}},
    {"item125", 0, "", "item125v1a", {49, 80}},
    {"item125", 0, "scarf", "item125v1b", {80, 73}},
    {"item125", 1, "", "item125v2a", {55, 93}},
    {"item125", 1, "scarf", "item125v2b", {72, 83}},
    {"item125", 2, "", "item125v1a", {40, 119}},
    {"item125", 2, "scarf", "item125v1b", {65, 114}},
    {"item125", 3, "", "item125v1a", {44, 97}},
    {"item125", 3, "scarf", "item125v1b", {65, 95}},
    {"item126", 0, "", "item126v1a", {57, 82}},
    {"item126", 0, "scarf", "item126v1b", {64, 57}},
    {"item126", 0, "scarf2", "item126v1c", {64, 57}},
    {"item126", 1, "", "item126v2a", {54, 95}},
    {"item126", 1, "scarf", "item126v2b", {51, 64}},
    {"item126", 1, "scarf2", "item126v2c", {51, 64}},
    {"item126", 2, "", "item126v1a", {40, 123}},
    {"item126", 2, "scarf", "item126v1b", {48, 104}},
    {"item126", 2, "scarf2", "item126v1c", {48, 104}},
    {"item126", 3, "", "item126v1a", {44, 88}},
    {"item126", 3, "scarf", "item126v1b", {47, 78}},
    {"item126", 3, "scarf2", "item126v1c", {47, 78}},
    {"item260", 0, "", "item260v1a", {51, 78}},
    {"item260", 0, "scarf", "item260v1b", {81, 64}},
    {"item260", 1, "", "item260v2a", {53, 94}},
    {"item260", 1, "scarf", "item260v2b", {72, 76}},
    {"item260", 2, "", "item260v1a", {40, 120}},
    {"item260", 2, "scarf", "item260v1b", {68, 105}},
    {"item260", 3, "", "item260v1a", {41, 94}},
    {"item260", 3, "scarf", "item260v1b", {61, 84}},
    {"item084", 0, "", "", {0, 0}},
    {"item084", 1, "", "", {0, 0}},
    {"item084", 0, "arm1", "item084v1", {47, 78}},
    {"item084", 0, "arm1f", "item084v1a", {47, 78}},
    {"item084", 1, "arm1", "item084v2", {50, 93}},
    {"item084", 1, "arm1f", "item084v2a", {50, 93}},
    {"item084", 2, "", "item084v3", {44, 108}},
    {"item084", 3, "", "item084v4", {0, 0}},
    {"item085", 0, "", "", {0, 0}},
    {"item085", 1, "", "", {0, 0}},
    {"item085", 0, "arm1", "item085v1", {30, 84}},
    {"item085", 0, "arm1f", "item085v1a", {30, 84}},
    {"item085", 1, "arm1", "item085v2", {60, 95}},
    {"item085", 1, "arm1f", "item085v2a", {60, 95}},
    {"item085", 2, "", "item085v3", {45, 111}},
    {"item085", 3, "", "item085v4", {0, 0}},
    {"item086", 0, "", "", {0, 0}},
    {"item086", 1, "", "", {0, 0}},
    {"item086", 0, "arm1", "item086v1", {29, 72}},
    {"item086", 0, "arm1f", "item086v1a", {29, 72}},
    {"item086", 1, "arm1", "item086v2", {57, 86}},
    {"item086", 1, "arm1f", "item086v2a", {57, 86}},
    {"item086", 2, "", "item086v3", {40, 101}},
    {"item086", 3, "", "item086v4", {0, 0}},
    {"item087", 0, "", "", {0, 0}},
    {"item087", 1, "", "", {0, 0}},
    {"item087", 0, "arm1", "item087v1", {29, 78}},
    {"item087", 0, "arm1f", "item087v1a", {29, 78}},
    {"item087", 1, "arm1", "item087v2", {47, 90}},
    {"item087", 1, "arm1f", "item087v2a", {47, 90}},
    {"item087", 2, "", "item087v3", {29, 107}},
    {"item087", 3, "", "item087v4", {0, 0}},
    {"item088", 0, "", "", {0, 0}},
    {"item088", 1, "", "", {0, 0}},
    {"item088", 0, "arm1", "item088v1", {46, 78}},
    {"item088", 0, "arm1f", "item088v1a", {46, 78}},
    {"item088", 1, "arm1", "item088v2", {42, 88}},
    {"item088", 1, "arm1f", "item088v2a", {42, 88}},
    {"item088", 2, "", "item088v3", {38, 103}},
    {"item088", 3, "", "item088v4", {0, 0}},
    {"item089", 0, "", "", {0, 0}},
    {"item089", 1, "", "", {0, 0}},
    {"item089", 0, "arm1", "item089v1", {61, 82}},
    {"item089", 0, "arm1f", "item089v1a", {61, 82}},
    {"item089", 1, "arm1", "item089v2", {61, 98}},
    {"item089", 1, "arm1f", "item089v2a", {61, 98}},
    {"item089", 2, "", "item089v3", {46, 111}},
    {"item089", 3, "", "item089v4", {0, 0}},
    {"item090", 0, "", "", {0, 0}},
    {"item090", 1, "", "", {0, 0}},
    {"item090", 0, "arm1", "item090v1", {55, 82}},
    {"item090", 0, "arm1f", "item090v1a", {55, 82}},
    {"item090", 1, "arm1", "item090v2", {60, 98}},
    {"item090", 1, "arm1f", "item090v2a", {60, 98}},
    {"item090", 2, "", "item090v3", {45, 116}},
    {"item090", 3, "", "item090v4", {0, 0}},
    {"item091", 0, "", "", {0, 0}},
    {"item091", 1, "", "", {0, 0}},
    {"item091", 0, "arm1", "item091v1", {45, 76}},
    {"item091", 0, "arm1f", "item091v1a", {45, 76}},
    {"item091", 1, "arm1", "item091v2", {56, 89}},
    {"item091", 1, "arm1f", "item091v2a", {56, 89}},
    {"item091", 2, "", "item091v3", {46, 107}},
    {"item091", 3, "", "item091v4", {0, 0}},
    {"item092", 0, "", "", {0, 0}},
    {"item092", 1, "", "", {0, 0}},
    {"item092", 0, "arm1", "item092v1", {49, 76}},
    {"item092", 0, "arm1f", "item092v1a", {49, 76}},
    {"item092", 1, "arm1", "item092v2", {52, 90}},
    {"item092", 1, "arm1f", "item092v2a", {52, 90}},
    {"item092", 2, "", "item092v3", {36, 100}},
    {"item092", 3, "", "item092v4", {0, 0}},
    {"item093", 0, "", "", {0, 0}},
    {"item093", 1, "", "", {0, 0}},
    {"item093", 0, "arm1", "item093v1", {49, 76}},
    {"item093", 0, "arm1f", "item093v1a", {49, 76}},
    {"item093", 1, "arm1", "item093v2", {43, 84}},
    {"item093", 1, "arm1f", "item093v2a", {43, 84}},
    {"item093", 2, "", "item093v3", {28, 105}},
    {"item093", 3, "", "item093v4", {0, 0}},
    {"item094", 0, "", "", {0, 0}},
    {"item094", 1, "", "", {0, 0}},
    {"item094", 0, "arm1", "item094v1", {62, 81}},
    {"item094", 0, "arm1f", "item094v1a", {62, 81}},
    {"item094", 1, "arm1", "item094v2", {52, 94}},
    {"item094", 1, "arm1f", "item094v2a", {52, 94}},
    {"item094", 2, "", "item094v3", {41, 115}},
    {"item095", 0, "", "", {0, 0}},
    {"item095", 1, "", "", {0, 0}},
    {"item095", 0, "arm1", "item095v1", {55, 79}},
    {"item095", 0, "arm1f", "item095v1a", {55, 79}},
    {"item095", 1, "arm1", "item095v2", {51, 91}},
    {"item095", 1, "arm1f", "item095v2a", {51, 91}},
    {"item095", 2, "", "item095v3", {39, 109}},
    {"item096", 0, "", "", {0, 0}},
    {"item096", 1, "", "", {0, 0}},
    {"item096", 0, "arm1", "item096v1", {46, 73}},
    {"item096", 0, "arm1f", "item096v1a", {46, 73}},
    {"item096", 1, "arm1", "item096v2", {47, 90}},
    {"item096", 1, "arm1f", "item096v2a", {47, 90}},
    {"item096", 2, "", "item096v3", {34, 109}},
    {"item097", 0, "", "", {0, 0}},
    {"item097", 1, "", "", {0, 0}},
    {"item097", 0, "arm1", "item097v1", {50, 60}},
    {"item097", 0, "arm1f", "item097v1a", {50, 60}},
    {"item097", 1, "arm1", "item097v2", {54, 65}},
    {"item097", 1, "arm1f", "item097v2a", {54, 65}},
    {"item097", 2, "", "item097v3", {39, 96}},
    {"item098", 0, "", "", {0, 0}},
    {"item098", 1, "", "", {0, 0}},
    {"item098", 0, "arm1", "item098v1", {53, 70}},
    {"item098", 0, "arm1f", "item098v1a", {53, 70}},
    {"item098", 1, "arm1", "item098v2", {48, 82}},
    {"item098", 1, "arm1f", "item098v2a", {48, 82}},
    {"item098", 2, "", "item098v3", {39, 100}},
    {"item251", 0, "", "", {0, 0}},
    {"item251", 1, "", "", {0, 0}},
    {"item251", 0, "arm1", "item251v1", {29, 57}},
    {"item251", 0, "arm1f", "item251v1a", {29, 57}},
    {"item251", 1, "arm1", "item251v2", {47, 70}},
    {"item251", 1, "arm1f", "item251v2a", {47, 70}},
    {"item251", 2, "", "item251v3", {27, 100}},
    {"item251", 3, "", "item251v4", {0, 0}},
    {"item252", 0, "", "", {0, 0}},
    {"item252", 1, "", "", {0, 0}},
    {"item252", 0, "arm1", "item252v1", {29, 68}},
    {"item252", 0, "arm1f", "item252v1a", {29, 68}},
    {"item252", 1, "arm1", "item252v2", {49, 86}},
    {"item252", 1, "arm1f", "item252v2a", {49, 86}},
    {"item252", 2, "", "item252v3", {36, 103}},
    {"item252", 3, "", "item252v4", {0, 0}},
    {"item253", 0, "", "", {0, 0}},
    {"item253", 1, "", "", {0, 0}},
    {"item253", 0, "arm1", "item253v1", {30, 69}},
    {"item253", 0, "arm1f", "item253v1a", {30, 69}},
    {"item253", 1, "arm1", "item253v2", {52, 82}},
    {"item253", 1, "arm1f", "item253v2a", {52, 82}},
    {"item253", 2, "", "item253v3", {32, 107}},
    {"item117", 0, "", "item117v1", {64, 147}},
    {"item117", 1, "", "item117v2", {68, 151}},
    {"item117", 2, "", "item117v1", {55, 194}},
    {"item117", 3, "", "item117v1", {58, 182}},
    {"item118", 0, "", "item118v1", {66, 147}},
    {"item118", 1, "", "item118v2", {70, 154}},
    {"item118", 2, "", "item118v1", {57, 194}},
    {"item118", 3, "", "item118v1", {55, 178}},
    {"item119", 0, "", "item119v1", {63, 146}},
    {"item119", 1, "", "item119v2", {71, 155}},
    {"item119", 2, "", "item119v1", {54, 193}},
    {"item119", 3, "", "item119v1", {52, 185}},
    {"item120", 0, "", "item120v1", {67, 138}},
    {"item120", 1, "", "item120v2", {70, 154}},
    {"item120", 2, "", "item120v1", {58, 190}},
    {"item120", 3, "", "item120v1", {58, 175}},
    {"item121", 0, "", "item121v1", {65, 151}},
    {"item121", 1, "", "item121v2", {72, 153}},
    {"item121", 2, "", "item121v1", {58, 198}},
    {"item121", 3, "", "item121v1", {55, 183}},
    {"item109", 0, "", "item109v1", {87, 28}},
    {"item109", 1, "", "item109v2", {72, 41}},
    {"item109", 3, "", "item109v4", {77, 42}},
    {"item110", 0, "", "item110v1", {79, 24}},
    {"item110", 1, "", "item110v2", {65, 35}},
    {"item110", 3, "", "item110v4", {64, 30}},
    {"item111", 0, "", "item111v1", {85, 27}},
    {"item111", 1, "", "item111v2", {74, 45}},
    {"item111", 3, "", "item111v4", {68, 41}},
    {"item112", 0, "", "item112v1", {57, 8}},
    {"item112", 1, "", "item112v2", {49, 25}},
    {"item112", 3, "", "item112v4", {43, 13}},
    {"item113", 0, "", "item113v1", {77, 18}},
    {"item113", 1, "", "item113v2", {62, 28}},
    {"item113", 3, "", "item113v4", {50, 18}},
    {"item114", 0, "", "item114v1", {85, 26}},
    {"item114", 1, "", "item114v1", {72, 42}},
    {"item114", 3, "", "item114v4", {78, 40}},
    {"item115", 0, "", "item115v1", {78, 14}},
    {"item115", 1, "", "item115v1", {66, 30}},
    {"item115", 3, "", "item115v4", {74, 35}},
    {"item116", 0, "", "item116v1", {88, 30}},
    {"item116", 1, "", "item116v1", {72, 42}},
    {"item116", 3, "", "item116v4", {78, 38}},
    {"item256", 0, "", "item256v1", {77, 6}},
    {"item256", 1, "", "item256v2", {68, 26}},
    {"item256", 3, "", "item256v4", {61, 17}},
    {"item257", 0, "", "item257v1", {83, 30}},
    {"item257", 1, "", "item257v1", {68, 47}},
    {"item257", 3, "", "item257v4", {70, 50}},
    {"item258", 0, "", "item258v1", {81, 0}},
    {"item258", 1, "", "item258v2", {67, -5}},
    {"item258", 3, "", "item258v4", {77, 12}},
    {"item132", 0, "", "item132v1", {46, 261}},
    {"item132", 1, "", "item132v2", {75, 260}},
    {"item132", 3, "", "item132v4", {46, 290}},
    {"item133", 0, "", "item133v1", {40, 255}},
    {"item133", 1, "", "item133v2", {73, 260}},
    {"item133", 3, "", "item133v4", {44, 278}},
    {"item134", 0, "", "item134v1", {31, 250}},
    {"item134", 1, "", "item134v2", {64, 255}},
    {"item134", 3, "", "item134v4", {45, 269}},
    {"item135", 0, "", "item135v1", {30, 250}},
    {"item135", 1, "", "item135v2", {64, 257}},
    {"item135", 3, "", "item135v4", {45, 268}},
    {"item136", 0, "", "item136v1", {26, 241}},
    {"item136", 1, "", "item136v2", {57, 242}},
    {"item136", 3, "", "item136v4", {45, 250}},
    {"item262", 0, "", "item262v1", {41, 254}},
    {"item262", 1, "", "item262v2", {70, 250}},
    {"item262", 3, "", "item262v4", {47, 272}},
};

std::array<MM8PaperdollFace, 30> decodeMM8PaperdollFaces(const mm8::Executable &exe) {
    std::array<MM8PaperdollFace, 30> result;
    const mm8::PortraitRules rules = mm8::decodePortraitRules(exe);
    for (int face = 0; face < 30; ++face) {
        auto name = [&](uint32_t table) {
            const auto value = exe.string(exe.u32(table + face * 4));
            if (!value || value->empty())
                throw Exception("MM8 paperdoll face {} has an invalid image binding", face);
            return std::string(*value);
        };
        MM8PaperdollFace &art = result[face];
        // Native loader 0x43A4D3..0x43A608; body coordinates consumed at 0x43B426..0x43B442.
        art.background = name(0x4FEB10);
        art.body = name(0x4FEDE0);
        art.freeLeftArm = name(0x4FEC00);
        art.closedLeftHand = name(0x4FEC78);
        art.twoHandedLeftArm = name(0x4FECF0);
        art.rightFingers = name(0x4FEE58);
        art.freeRightArm = name(0x4FEED0);
        art.holdingRightArm = name(0x4FEF48);
        art.bodyPosition = {static_cast<int32_t>(exe.u32(0x4F8120 + face * 8)),
                            static_cast<int32_t>(exe.u32(0x4F8124 + face * 8))};
        // Native model selection at 0x43AFaf..0x43AFF4; sex defaults male for faces above 27.
        art.model = face == 20 || face == 21 ? 2 : face == 22 || face == 23 ? 3 :
            face == 24 || face == 25 ? 4 : face < 28 && rules.sexes[face] == SEX_FEMALE ? 1 : 0;
        // The last two native face-table slots have neither supplied portraits nor body/arm art.
        art.suppliedBody = face < 28;
    }
    return result;
}

const std::array<MM8PaperdollFace, 30> &mm8PaperdollFaces() {
    static const auto result = decodeMM8PaperdollFaces(mm8::executable());
    return result;
}

namespace {

constexpr std::array<Pointi, 4> rightFree = {{{29, 110}, {25, 132}, {14, 168}, {8, 159}}};
constexpr std::array<Pointi, 4> leftFree = {{{132, 150}, {129, 148}, {122, 162}, {131, 159}}};

struct WearablePart {
    ItemSlot slot;
    std::string_view nativePiece;
    std::string_view pose;
    std::string_view part;
};

// The renderer and contract collector share these roles, including intentionally absent native sublayers.
constexpr WearablePart wearableParts[] = {
    {ITEM_SLOT_CLOAK, "", "body", "cloak-back"},
    {ITEM_SLOT_ARMOUR, "", "body", "armor"},
    {ITEM_SLOT_BOOTS, "", "body", "boots"},
    {ITEM_SLOT_ARMOUR, "arm1", "right-holding", "sleeve"},
    {ITEM_SLOT_ARMOUR, "arm1f", "right-free", "sleeve"},
    {ITEM_SLOT_BELT, "", "body", "belt"},
    {ITEM_SLOT_CLOAK, "scarf", "body", "cloak-front"},
    {ITEM_SLOT_HELMET, "", "body", "helmet"},
    {ITEM_SLOT_CLOAK, "scarf2", "body", "cloak-collar"},
};

const MM8PaperdollFit *nativeFit(int model, std::string_view picture, std::string_view piece) {
    const MM8PaperdollFit *result = nullptr;
    for (const auto &candidate : fits)
        if (candidate.model == model && candidate.picture == picture && candidate.piece == piece)
            result = &candidate; // Native table's last matching entry remains authoritative.
    return result;
}

mm8::AppearanceFitKey appearanceFit(ItemId id, ItemSlot slot, std::string_view piece = "", bool unavailable = false) {
    const int nativeItem = std::to_underlying(id);
    if (unavailable)
        return {nativeItem, "background", fmt::format("slot-{}", std::to_underlying(slot))};
    if (slot >= ITEM_SLOT_RING1 && slot <= ITEM_SLOT_RING6)
        return {nativeItem, "jewelry-background", fmt::format("ring-{}", std::to_underlying(slot) - std::to_underlying(ITEM_SLOT_RING1) + 1)};
    switch (slot) {
    case ITEM_SLOT_MAIN_HAND: return {nativeItem, "right-holding", "main-hand"};
    case ITEM_SLOT_OFF_HAND: return {nativeItem, "left-closed", "off-hand"};
    case ITEM_SLOT_BOW: return {nativeItem, "body", "stored-bow"};
    case ITEM_SLOT_AMULET: return {nativeItem, "jewelry-background", "amulet"};
    case ITEM_SLOT_GAUNTLETS: return {nativeItem, "jewelry-background", "gauntlets"};
    default: break;
    }
    for (const auto &part : wearableParts)
        if (part.slot == slot && part.nativePiece == piece)
            return {nativeItem, std::string(part.pose), std::string(part.part)};
    throw Exception("MM8 paperdoll layer has no selected appearance fit role");
}

} // namespace

std::vector<MM8PaperdollLayer> makeMM8BarePaperdollLayers(int face) {
    if (face < 0 || face >= mm8::kPortraitCount)
        throw Exception("MM8 bare-body preview needs a native articulated face");
    const auto &art = mm8PaperdollFaces()[face];
    if (!art.suppliedBody || art.model < 0 || art.model >= 4)
        throw Exception("MM8 bare-body preview has no articulated body provider for this face");
    constexpr Pointi origin(467, 23);
    return {
        {art.body, origin + art.bodyPosition, -1, false, false, false, "body"},
        {art.freeRightArm, origin + rightFree[art.model], -1, false, false, false, "right-free"},
        {art.freeLeftArm, origin + leftFree[art.model], -1, false, false, false, "left-free"},
    };
}

mm8::AppearanceModelRequirements makeMM8NativeAppearanceRequirements(GameTitle title,
    const mm8::AppearanceModelRef &model, int templateFace, const ItemTable &items) {
    if (title != GameTitle::MM8 || !mm8::isValidAppearanceModelRef(model) || templateFace < 0 || templateFace >= mm8::kPortraitCount)
        throw Exception("MM8 native appearance requirements need selected MM8 data, a model identity and a native template face");
    const auto &art = mm8PaperdollFaces()[templateFace];
    mm8::AppearanceModelRequirements result;
    result.model = model;
    result.poses = {"background"};
    if (art.suppliedBody) {
        result.poses.push_back("jewelry-background");
        if (art.model != 4)
            for (std::string_view pose : {"body", "right-free", "right-holding", "left-free", "left-two-handed", "left-closed", "right-fingers"})
                result.poses.emplace_back(pose);
    }
    for (ItemId id : items.items.indices()) {
        const auto &definition = items.items[id];
        const auto slot = mm8::equipSlot(definition.type);
        if (!slot || !mm8::canWearByAppearance(templateFace, definition.type))
            continue; // Class caps/artifact rules cannot narrow a body's complete fitting contract.
        if (definition.iconName.empty())
            throw Exception("MM8 selected equippable item {} has no native icon binding", std::to_underlying(id));
        const auto add = [&](ItemSlot target, std::string_view piece = "") {
            result.equipment.push_back(appearanceFit(id, target, piece, !art.suppliedBody));
        };
        if (*slot == ITEM_SLOT_RING1) {
            for (int i = 0; i < 6; ++i)
                add(ringSlot(i));
        } else if (!art.suppliedBody) {
            add(*slot);
        } else if (*slot == ITEM_SLOT_MAIN_HAND || *slot == ITEM_SLOT_OFF_HAND || *slot == ITEM_SLOT_BOW ||
                   *slot == ITEM_SLOT_AMULET || *slot == ITEM_SLOT_GAUNTLETS) {
            add(*slot);
        } else {
            for (const auto &part : wearableParts) {
                if (part.slot != *slot)
                    continue;
                add(*slot, part.nativePiece);
                const auto *fit = nativeFit(art.model, ascii::toLower(definition.iconName), part.nativePiece);
                if (fit ? fit->image.empty() : !part.nativePiece.empty())
                    result.mayHide.push_back(result.equipment.back());
            }
        }
        if (definition.type == ITEM_TYPE_SINGLE_HANDED)
            add(ITEM_SLOT_OFF_HAND); // Any allowed class may unlock an ordinary single-handed weapon's offhand use.
    }
    return result;
}

std::vector<MM8PaperdollLayer> makeMM8PaperdollLayers(const Character &character, bool rings) {
    if (character.uCurrentFace >= mm8PaperdollFaces().size())
        throw Exception("MM8 paperdoll has no appearance provider for face {}", character.uCurrentFace);
    const MM8PaperdollFace &art = mm8PaperdollFaces()[character.uCurrentFace];
    constexpr Pointi origin(467, 23); // Native 0x4F7858 / 0x4F785C.
    std::vector<MM8PaperdollLayer> result;
    auto part = [&](const std::string &image, Pointi position, std::string_view pose) {
        result.push_back({image, origin + position});
        result.back().appearancePose = pose;
    };
    const auto equipped = [&](InventoryConstEntry entry, ItemSlot slot, const std::string &image, Pointi position,
        std::string_view piece = "", bool rotate = false, bool centered = false, bool rectangular = false) {
        result.push_back({image, position, entry.index(), rotate, centered, rectangular});
        result.back().appearanceFit = appearanceFit(entry->itemId, slot, piece, !art.suppliedBody);
    };
    if (!art.suppliedBody) {
        // The UI supplies a neutral panel: the native room art contains decorative weapons that look like gear.
        for (ItemSlot slot : allItemSlots()) {
            if (auto entry = character.inventory.entry(slot)) {
                int cell = std::to_underlying(slot) - std::to_underlying(ITEM_SLOT_FIRST_VALID);
                equipped(entry, slot, entry->GetIconName(), {492 + cell % 4 * 40, 96 + cell / 4 * 54}, "", false, true, true);
            }
        }
        return result;
    }
    part(art.background, {}, "background");
    if (art.model != 4) { // Dragons have their own full-body background, with jewelry handled below.
        const int model = art.model;
        const auto main = character.inventory.entry(ITEM_SLOT_MAIN_HAND);
        const auto off = character.inventory.entry(ITEM_SLOT_OFF_HAND);
        const bool twoHands = main && main->type() == ITEM_TYPE_TWO_HANDED;
        auto item = [&](ItemSlot slot, std::string_view piece = "") {
            auto entry = character.inventory.entry(slot);
            if (!entry)
                return;
            const std::string picture = ascii::toLower(entry->GetIconName());
            const MM8PaperdollFit *fit = nativeFit(model, picture, piece);
            if (fit) {
                if (!fit->image.empty())
                    equipped(entry, slot, std::string(fit->image), origin + fit->position, piece);
            } else if (piece.empty()) {
                equipped(entry, slot, picture, origin + pItemTable->items[entry->itemId].paperdollAnchorOffset, piece);
            }
        };
        if (auto bow = character.inventory.entry(ITEM_SLOT_BOW))
            equipped(bow, ITEM_SLOT_BOW, bow->GetIconName(), origin + Pointi(98, 117) -
                pItemTable->items[bow->itemId].paperdollAnchorOffset);
        item(ITEM_SLOT_CLOAK);
        part(art.body, art.bodyPosition, "body");
        static constexpr std::array<Pointi, 4> rightHolding = {{{27, 117}, {43, 142}, {12, 166}, {3, 156}}};
        static constexpr std::array<Pointi, 4> leftClosed = {{{138, 150}, {129, 148}, {122, 162}, {131, 159}}};
        static constexpr std::array<Pointi, 4> leftTwo = {{{138, 150}, {117, 148}, {119, 161}, {131, 159}}};
        part(main ? art.holdingRightArm : art.freeRightArm, main ? rightHolding[model] : rightFree[model], main ? "right-holding" : "right-free");
        if (!off)
            part(twoHands ? art.twoHandedLeftArm : art.freeLeftArm, twoHands ? leftTwo[model] : leftFree[model], twoHands ? "left-two-handed" : "left-free");
        else if (off->isShield())
            part(art.closedLeftHand, leftClosed[model], "left-closed");
        item(ITEM_SLOT_ARMOUR);
        item(ITEM_SLOT_BOOTS);
        item(ITEM_SLOT_ARMOUR, main ? "arm1" : "arm1f");
        item(ITEM_SLOT_BELT);
        item(ITEM_SLOT_CLOAK, "scarf");
        item(ITEM_SLOT_HELMET);
        item(ITEM_SLOT_CLOAK, "scarf2");
        if (main) {
            static constexpr std::array<Pointi, 4> grip = {{{37, 125}, {51, 149}, {20, 182}, {13, 169}}};
            static constexpr std::array<Pointi, 4> fingers = {{{27, 118}, {43, 142}, {12, 170}, {3, 157}}};
            equipped(main, ITEM_SLOT_MAIN_HAND, main->GetIconName(), origin + grip[model] -
                pItemTable->items[main->itemId].paperdollAnchorOffset);
            part(art.rightFingers, fingers[model], "right-fingers");
        }
        if (off) {
            static constexpr std::array<Pointi, 4> grip = {{{144, 194}, {133, 200}, {145, 232}, {149, 209}}};
            const Pointi anchor = pItemTable->items[off->itemId].paperdollAnchorOffset;
            equipped(off, ITEM_SLOT_OFF_HAND, off->GetIconName(), origin + grip[model] -
                (off->isShield() ? anchor : Pointi(anchor.y, -anchor.x)), "", !off->isShield());
            if (!off->isShield())
                part(art.closedLeftHand, leftClosed[model], "left-closed");
        }
    }
    if (rings) {
        part("backhand", {}, "jewelry-background");
        for (int i = 0; i < 6; ++i)
            if (auto entry = character.inventory.entry(ringSlot(i)))
                equipped(entry, ringSlot(i), entry->GetIconName(), {490 + i % 3 * 48, 202 + i / 3 * 48}, "", false, false, true);
        if (auto entry = character.inventory.entry(ITEM_SLOT_AMULET))
            equipped(entry, ITEM_SLOT_AMULET, entry->GetIconName(), {509, 131}, "", false, true, true);
        if (auto entry = character.inventory.entry(ITEM_SLOT_GAUNTLETS))
            equipped(entry, ITEM_SLOT_GAUNTLETS, entry->GetIconName(), {600, 128}, "", false, true, true);
    }
    result.push_back({"magnif-b", {603, 299}});
    return result;
}

void createMM8CharacterScreenButtons(GUIWindow *window) {
    const std::array<GUIButton **, 5> buttons = {&pCharacterScreen_StatsBtn, &pCharacterScreen_SkillsBtn,
        &pCharacterScreen_InventoryBtn, &pCharacterScreen_AwardsBtn, &pCharacterScreen_ExitBtn};
    constexpr std::array<UIMessageType, 5> messages = {UIMSG_ClickStatsBtn, UIMSG_ClickSkillsBtn,
        UIMSG_ClickInventoryBtn, UIMSG_ClickAwardsBtn, UIMSG_ClickExitCharacterWindowBtn};
    constexpr std::array<InputAction, 5> actions = {INPUT_ACTION_OPEN_STATS, INPUT_ACTION_OPEN_SKILLS,
        INPUT_ACTION_OPEN_INVENTORY, INPUT_ACTION_OPEN_AWARDS, INPUT_ACTION_INVALID};
    constexpr std::array<LstrId, 5> labels = {LSTR_STATS, LSTR_SKILLS, LSTR_INVENTORY, LSTR_AWARDS, LSTR_EXIT_DIALOGUE};
    constexpr std::array<std::string_view, 5> ids = {"Stats", "Skills", "Inventory", "Awards", "Exit"};
    // Native 0x4CC2CE..0x4CC4BA: five 75x26 EnglishD buttons at y340.
    for (int i = 0; i < 5; ++i)
        *buttons[i] = window->CreateButton(fmt::format("CharacterWindow_{}", ids[i]), {11 + 90 * i, 340}, {74, 25},
            BUTTON_TYPE_NORMAL, 0, messages[i], 0, actions[i], localization->str(labels[i]),
            {assets->getLocalizedIcon(fmt::format("but{}U", 20 + i)), assets->getLocalizedIcon(fmt::format("but{}D", 20 + i))});
}

void drawMM8CharacterScreenButtons() {
    constexpr std::array<WindowType, 4> tabs = {WINDOW_CHARACTER_STATS, WINDOW_CHARACTER_SKILLS,
        WINDOW_CHARACTER_INVENTORY, WINDOW_CHARACTER_AWARDS};
    for (int i = 0; i < 5; ++i)
        render->DrawQuad2D(assets->getLocalizedIcon(fmt::format("but{}{}", 20 + i,
            i < 4 && current_character_screen_window == tabs[i] ? "D" : "U")), {11 + 90 * i, 340});
}

int mm8PaperdollItemAt(Pointi position) {
    return mm8PaperdollViewport.contains(position) ? equipmentHitMap.query(position, -1) : -1;
}
