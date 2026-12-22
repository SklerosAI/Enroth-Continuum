#include <array>
#include <cstdint>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "Testing/Unit/MM8TestData.h"
#include "Testing/Unit/UnitTest.h"

#include "GUI/MM8HudLayout.h"

#include "Library/Image/Pcx.h"
#include "Library/Lod/LodReader.h"
#include "Library/LodFormats/LodFormats.h"

#include "Utility/Memory/Blob.h"
#include "Utility/String/Format.h"

class MM8HudData {
 public:
    explicit MM8HudData(const MM8TestData &data) {
        _icons.open(data.read("data/icons.lod"));
        _language.open(data.read("data/englishd.lod"));
        _exe = data.read("mm8-rel.exe");
    }

    bool exists(std::string_view name, MM8HudArchive archive) const {
        return archive == MM8_HUD_ARCHIVE_LANGUAGE ? _language.exists(name) : _icons.exists(name);
    }

    bool existsAnywhere(std::string_view name) const {
        return _icons.exists(name) || _language.exists(name);
    }

    Sizei size(std::string_view name, MM8HudArchive archive = MM8_HUD_ARCHIVE_ICONS) const {
        Blob entry = archive == MM8_HUD_ARCHIVE_LANGUAGE ? lod::convertLanguageEntry(_language.read(name)) : _icons.read(name);
        if (lod::detectImage(entry))
            return lod::decodeImage(entry).image.size();
        return pcx::decode(lod::decodeMaybeCompressed(entry)).size();
    }

    Recti rect(const MM8HudImage &image) const {
        return Recti(image.position, size(image.name, image.archive));
    }

    Recti rect(std::string_view name, Pointi position) const {
        return Recti(position, size(name));
    }

    bool exeHasString(std::string_view name) const {
        std::string needle;
        needle.push_back('\0');
        needle.append(name);
        needle.push_back('\0');
        return std::string_view(static_cast<const char *>(_exe.data()), _exe.size()).find(needle) != std::string_view::npos;
    }

    template<class T>
    T exeData(uint32_t address) const {
        T result;
        std::memcpy(&result, exeBytes(address, sizeof(T)), sizeof(T));
        return result;
    }

    int exeImmediate(uint32_t address) const {
        // The immediate operand of the instruction at `address`. Only the encodings the HUD code uses are decoded.
        const auto *code = static_cast<const uint8_t *>(exeBytes(address, 7));
        if (code[0] == 0x68 || (code[0] >= 0xB8 && code[0] <= 0xBF)) // push imm32, mov reg, imm32.
            return exeData<int32_t>(address + 1);
        if (code[0] == 0x6A) // push imm8.
            return static_cast<int8_t>(code[1]);
        if (code[0] == 0x83) // add or sub reg, imm8.
            return static_cast<int8_t>(code[2]);
        if (code[0] == 0xC7 && code[1] == 0x45) // mov dword ptr [ebp + disp8], imm32.
            return exeData<int32_t>(address + 3);
        ADD_FAILURE() << fmt::format("Unexpected opcode {:#04x} at {:#x}", code[0], address);
        return 0;
    }

 private:
    const void *exeBytes(uint32_t address, size_t size) const {
        // MM8-Rel.exe's sections sit at the same offsets in the file as in memory, from image base 0x400000.
        size_t offset = address - 0x400000;
        if (address < 0x400000 || offset + size > _exe.size())
            throw std::out_of_range(fmt::format("Address {:#x} is outside MM8-Rel.exe", address));
        return static_cast<const uint8_t *>(_exe.data()) + offset;
    }

 private:
    LodReader _icons;
    LodReader _language;
    Blob _exe;
};

static std::vector<MM8HudImage> placedImages() {
    std::vector<MM8HudImage> result = {mm8HudTopBar, mm8HudBaseBar, mm8HudFoodGoldBackground, mm8HudCompassCover, mm8HudMinimapFrame,
                                       mm8HudLeftBuffPanel.base, mm8HudRightBuffPanel.base, mm8MainMenuBackground};
    for (const MM8HudImage &cover : mm8HudEmptySlotCovers)
        result.push_back(cover);
    return result;
}

static std::vector<std::string_view> iconNames() {
    std::vector<std::string_view> result = {mm8HudCompassStrip, mm8HudPortraitDead, mm8HudPortraitEradicated, mm8HudPortraitMask, mm8HudMistformShimmer,
                                            mm8HudSelectionRing, mm8HudAlertResources.green, mm8HudAlertResources.yellow,
                                            mm8HudAlertResources.red, mm8HudBuffMarker, mm8HudVitalBarResources.mana,
                                            mm8HudVitalBarResources.green, mm8HudVitalBarResources.yellow,
                                            mm8HudVitalBarResources.red, mm8HudVitalBarResources.frame};
    for (std::string_view arrow : mm8HudMinimapArrows)
        result.push_back(arrow);
    for (const MM8HudButton &button : {mm8HudTopBarButtons[0], mm8HudTopBarButtons[1], mm8HudTopBarButtons[2], mm8HudTopBarButtons[3],
                                       mm8HudMapPlusButton, mm8HudMapMinusButton})
        for (std::string_view name : {button.normal, button.pressed, button.hover})
            if (!name.empty())
                result.push_back(name);
    for (const MM8HudBuffPanel *panel : {&mm8HudLeftBuffPanel, &mm8HudRightBuffPanel})
        for (int i = 0; i < panel->count; i++)
            result.push_back(panel->overlays[i]);
    return result;
}

UNIT_TEST(MM8HudLayout, ImagesExistAndDecode) {
    // Every image the MM8 HUD descriptor names is in the archive MM8-Rel.exe reads it from, and decodes.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;
    const MM8HudData hud(*data);

    for (const MM8HudImage &image : placedImages()) {
        ASSERT_TRUE(hud.exists(image.name, image.archive)) << image.name;
        EXPECT_NO_THROW((void) hud.size(image.name, image.archive)) << image.name;
    }
    for (std::string_view name : iconNames()) {
        ASSERT_TRUE(hud.exists(name, MM8_HUD_ARCHIVE_ICONS)) << name;
        EXPECT_NO_THROW((void) hud.size(name)) << name;
    }
    for (const MM8HudButton &button : mm8MainMenuButtons) {
        for (std::string_view name : {button.normal, button.pressed, button.hover}) {
            ASSERT_TRUE(hud.exists(name, mm8MainMenuButtonArchive)) << name;
            EXPECT_EQ(hud.size(name, mm8MainMenuButtonArchive), Sizei(106, 32)) << name;
        }
    }

    for (int face = 1; face <= mm8HudPortraitFaceSetCount; face++) {
        for (int frame = 1; frame <= mm8HudPortraitFrameCount; frame++) {
            std::string name = fmt::format(fmt::runtime(mm8HudPortraitFrameFormat), face, frame);
            ASSERT_TRUE(hud.exists(name, MM8_HUD_ARCHIVE_ICONS)) << name;
            EXPECT_EQ(hud.size(name), Sizei(59, 79)) << name;
        }
    }
    EXPECT_FALSE(hud.existsAnywhere(fmt::format(fmt::runtime(mm8HudPortraitFrameFormat), mm8HudPortraitFaceSetCount + 1, 1)));
}

UNIT_TEST(MM8HudLayout, AbsentNames) {
    // The MM7 HUD names that MM8 lacks are in neither MM8 archive, and MM8-Rel.exe still asks for some of them.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;
    const MM8HudData hud(*data);

    for (std::string_view name : mm8HudAbsentRequests) {
        EXPECT_FALSE(hud.existsAnywhere(name)) << name;
        EXPECT_TRUE(hud.exeHasString(name)) << name;
    }
    for (std::string_view name : mm8HudMm7ImagesWithoutCounterpart)
        EXPECT_FALSE(hud.existsAnywhere(name)) << name;
    EXPECT_TRUE(hud.exists("pending", MM8_HUD_ARCHIVE_ICONS));
}

UNIT_TEST(MM8HudLayout, NamesComeFromExe) {
    // MM8-Rel.exe spells every literal HUD image name the descriptor uses, and builds the rest from formats.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;
    const MM8HudData hud(*data);

    for (const MM8HudImage &image : placedImages())
        if (image.name != "asiL00" && image.name != "asiR00")
            EXPECT_TRUE(hud.exeHasString(image.name)) << image.name;
    for (std::string_view name : iconNames())
        if (!name.starts_with("asi"))
            EXPECT_TRUE(hud.exeHasString(name)) << name;
    for (const MM8HudButton &button : mm8MainMenuButtons)
        for (std::string_view name : {button.normal, button.pressed, button.hover})
            EXPECT_TRUE(hud.exeHasString(name)) << name;
    EXPECT_TRUE(hud.exeHasString("asiL%02d"));
    EXPECT_TRUE(hud.exeHasString("asiR%02d"));
    EXPECT_TRUE(hud.exeHasString("pc01-"));
    EXPECT_TRUE(hud.exeHasString("pc30-"));
    EXPECT_TRUE(hud.exeHasString("%s%02d"));
}

UNIT_TEST(MM8HudLayout, PositionsComeFromExe) {
    // Every HUD position in the descriptor is the one MM8-Rel.exe draws at.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;
    const MM8HudData hud(*data);

    for (int i = 0; i < mm8HudPartySlotCount; i++) {
        EXPECT_EQ(hud.exeData<int16_t>(0x4FF9E0 + 2 * i), mm8HudPartySlotX[i]);
        EXPECT_EQ(hud.exeData<int32_t>(0x4F59A4 + 4 * i), mm8HudVitalFramePositions[i].x);
        EXPECT_EQ(hud.exeData<int32_t>(0x4F59A4 + 4 * i) + 1, mm8HudHealthBarPositions[i].x);
        EXPECT_EQ(hud.exeData<int32_t>(0x4F59B8 + 4 * i) + 1, mm8HudManaBarPositions[i].x);
        EXPECT_EQ(mm8HudVitalFramePositions[i].y, hud.exeImmediate(0x4CA584));
        EXPECT_EQ(mm8HudHealthBarPositions[i].y, hud.exeImmediate(0x41B70A));
        EXPECT_EQ(mm8HudManaBarPositions[i].y, hud.exeImmediate(0x41B70A));
        EXPECT_EQ(mm8HudAlertPosition(i), Pointi(mm8HudPartySlotX[i] - hud.exeImmediate(0x4CAA53), hud.exeImmediate(0x4CAA4E)));
        EXPECT_EQ(mm8HudBuffMarkerPosition(i), Pointi(mm8HudPartySlotX[i] + hud.exeImmediate(0x4CA503), hud.exeImmediate(0x4CA4FE)));
    }
    EXPECT_EQ(mm8HudPortraitY, hud.exeImmediate(0x4CA444));
    EXPECT_EQ(mm8HudPartySlotX[0], hud.exeImmediate(0x4CA800));
    EXPECT_EQ(mm8HudPortraitY, hud.exeImmediate(0x4CA807));
    EXPECT_EQ(mm8HudPortraitHitSize, Sizei(hud.exeImmediate(0x4CA6C1), hud.exeImmediate(0x4CA6C4)));

    const std::array<uint32_t, 4> coverX = {{0x4CA647, 0x4CA624, 0x4CA601, 0x4CA5DE}};
    for (size_t i = 0; i < coverX.size(); i++)
        EXPECT_EQ(mm8HudEmptySlotCovers[i].position, Pointi(hud.exeImmediate(coverX[i]), hud.exeImmediate(0x4CA5AC)));

    EXPECT_EQ(mm8HudViewport, Recti(Pointi(hud.exeImmediate(0x46407D), hud.exeImmediate(0x464076)),
                                    Pointi(hud.exeImmediate(0x464071) + 1, hud.exeImmediate(0x46406C) + 1))); // Inclusive corners.
    EXPECT_EQ(mm8HudBaseBar.position.y, hud.exeImmediate(0x4CA3A2));
    EXPECT_EQ(mm8HudBaseBar.position.y, hud.exeImmediate(0x4C972B));
    EXPECT_EQ(mm8HudMinimapFrame.position, Pointi(hud.exeImmediate(0x4C982E), hud.exeImmediate(0x4C972B)));
    EXPECT_EQ(mm8HudMinimapRect, Recti(Pointi(hud.exeImmediate(0x4C9758), hud.exeImmediate(0x4C9749)),
                                       Pointi(hud.exeImmediate(0x4C9753), hud.exeImmediate(0x4C974E))));
    EXPECT_EQ(mm8HudCompassClipRect, Recti(Pointi(hud.exeImmediate(0x4C978C), hud.exeImmediate(0x4C978A)), Pointi(hud.exeImmediate(0x4C9785), hud.exeImmediate(0x4C9783))));
    EXPECT_EQ(mm8HudCompassCover.position, Pointi(hud.exeImmediate(0x4C9802) - hud.size(mm8HudCompassCover.name).w / 2, hud.exeImmediate(0x4C97E9)));
    EXPECT_EQ(mm8HudCompassPosition(0), Pointi(hud.exeImmediate(0x4C97B6), hud.exeImmediate(0x4C97B4)));
    EXPECT_EQ(mm8HudFoodGoldBackground.position, Pointi(hud.exeImmediate(0x41B478), hud.exeImmediate(0x41B476)));
    EXPECT_EQ(mm8HudFoodTextPosition, Pointi(hud.exeImmediate(0x41B4C6), hud.exeImmediate(0x41B4C4)));
    EXPECT_EQ(mm8HudGoldTextPosition, Pointi(hud.exeImmediate(0x41B4F4), hud.exeImmediate(0x41B4C4)));
    EXPECT_EQ(mm8HudStatusTextPosition, Pointi(hud.exeImmediate(0x41C041), hud.exeImmediate(0x41C02F)));
    EXPECT_EQ(mm8HudStatusTextWidth, hud.exeImmediate(0x41BF52));

    const std::array<uint32_t, 4> buttonX = {{0x4C9BEF, 0x4C9C9B, 0x4C9D47, 0x4C9DF3}};
    for (size_t i = 0; i < buttonX.size(); i++)
        EXPECT_EQ(mm8HudTopBarButtons[i].position, Pointi(hud.exeImmediate(buttonX[i]), hud.exeImmediate(0x4C9BF6)));
    EXPECT_EQ(mm8HudMapPlusButton.position, Pointi(hud.exeImmediate(0x4C9E80), hud.exeImmediate(0x4C9E87)));
    EXPECT_EQ(mm8HudMapMinusButton.position, Pointi(hud.exeImmediate(0x4C9F2D), hud.exeImmediate(0x4C9F34)));

    const std::array<std::array<uint32_t, 2>, 4> menuButtons = {{{{0x4C7514, 0x4C751B}}, {{0x4C7587, 0x4C758E}},
                                                                 {{0x4C75FA, 0x4C7601}}, {{0x4C766A, 0x4C7671}}}};
    for (size_t i = 0; i < menuButtons.size(); i++)
        EXPECT_EQ(mm8MainMenuButtons[i].position, Pointi(hud.exeImmediate(menuButtons[i][0]), hud.exeImmediate(menuButtons[i][1])));

    for (int i = 0; i < mm8HudLeftBuffPanel.count; i++)
        EXPECT_EQ(hud.exeData<uint8_t>(0x4F84F0 + i), mm8HudLeftBuffPanel.buffs[i]);
    for (int i = 0; i < mm8HudRightBuffPanel.count; i++)
        EXPECT_EQ(hud.exeData<uint8_t>(0x4F84FC + i), mm8HudRightBuffPanel.buffs[i]);
}

UNIT_TEST(MM8HudLayout, FrameTilesScreen) {
    // The MM8 bars span the screen, leave the 3D view between them, and the top bar's pieces sit side by side.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;
    const MM8HudData hud(*data);

    const Recti top = hud.rect(mm8HudTopBar);
    const Recti base = hud.rect(mm8HudBaseBar);
    EXPECT_EQ(top, Recti(0, 0, 640, 29));
    EXPECT_EQ(base, Recti(0, 367, 640, 114)); // One row past the screen.
    EXPECT_FALSE(top.intersects(base));
    EXPECT_EQ(hud.rect(mm8HudMinimapFrame), Recti(482, 367, 159, 113)); // One column past the screen.
    EXPECT_TRUE(hud.rect(mm8HudMinimapFrame).contains(mm8HudMinimapRect));
    for (const MM8HudButton &button : {mm8HudMapPlusButton, mm8HudMapMinusButton})
        EXPECT_TRUE(hud.rect(mm8HudMinimapFrame).contains(hud.rect(button.normal, button.position)));
    EXPECT_EQ(mm8HudMinimapArrows.size(), 8u);
    for (std::string_view arrow : mm8HudMinimapArrows)
        EXPECT_EQ(hud.size(arrow), Sizei(7, 7));

    // Left to right along the top bar: buff panel, food and gold, compass, four buttons, buff panel. The third button's
    // art runs 5 pixels under the fourth.
    std::vector<Recti> row = {hud.rect(mm8HudLeftBuffPanel.base), hud.rect(mm8HudFoodGoldBackground), hud.rect(mm8HudCompassCover)};
    for (const MM8HudButton &button : mm8HudTopBarButtons)
        row.push_back(hud.rect(button.normal, button.position));
    row.push_back(hud.rect(mm8HudRightBuffPanel.base));
    for (size_t i = 1; i < row.size(); i++) {
        if (i == 6) {
            EXPECT_EQ(row[i - 1].x + row[i - 1].w, row[i].x + 5);
        } else {
            EXPECT_LE(row[i - 1].x + row[i - 1].w, row[i].x) << i;
        }
    }
    EXPECT_EQ(row.front().x, 0);
    EXPECT_EQ(row.back().x + row.back().w, 640);
    for (size_t i = 1; i + 1 < row.size(); i++)
        EXPECT_TRUE(top.contains(row[i])) << i;
    for (const MM8HudButton &button : mm8HudTopBarButtons)
        EXPECT_EQ(hud.size(button.normal), hud.size(button.pressed)) << button.normal;
    for (const MM8HudBuffPanel *panel : {&mm8HudLeftBuffPanel, &mm8HudRightBuffPanel})
        for (int i = 0; i < panel->count; i++)
            EXPECT_EQ(hud.size(panel->overlays[i]), hud.size(panel->base.name)) << panel->overlays[i];

    const Sizei strip = hud.size(mm8HudCompassStrip);
    EXPECT_EQ(strip, Sizei(325, 9));
    const Recti cover = hud.rect(mm8HudCompassCover);
    EXPECT_LE(cover.x, mm8HudCompassClipRect.x);
    EXPECT_GE(cover.x + cover.w, mm8HudCompassClipRect.x + mm8HudCompassClipRect.w);
    for (int yaw = 0; yaw < 2048; yaw++) {
        const Recti compass(mm8HudCompassPosition(yaw), strip);
        ASSERT_LE(compass.x, mm8HudCompassClipRect.x) << yaw;
        ASSERT_GE(compass.x + compass.w, mm8HudCompassClipRect.x + mm8HudCompassClipRect.w) << yaw;
    }
}

UNIT_TEST(MM8HudLayout, CompassRounding) {
    // MM8 rounds the compass offset half to even.
    EXPECT_EQ(mm8HudCompassPosition(0), Pointi(51, 10));
    EXPECT_EQ(mm8HudCompassPosition(64), Pointi(59, 10)); // 7.5 rounds up.
    EXPECT_EQ(mm8HudCompassPosition(192), Pointi(73, 10)); // 22.5 rounds down.
    EXPECT_EQ(mm8HudCompassPosition(2047), Pointi(291, 10));
}

UNIT_TEST(MM8HudLayout, PartySlots) {
    // MM8 has five distinct party slots, and each slot's portrait, ring, gem, marker and bars fit their places.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;
    const MM8HudData hud(*data);

    const Recti screen(0, 0, 640, 480);
    const Recti base = hud.rect(mm8HudBaseBar);
    const Recti view(0, hud.rect(mm8HudTopBar).h, 640, mm8HudBaseBar.position.y - hud.rect(mm8HudTopBar).h);
    const Recti minimap = hud.rect(mm8HudMinimapFrame);
    std::vector<Recti> slots;
    for (int i = 0; i < mm8HudPartySlotCount; i++) {
        const Recti slot(mm8HudPortraitPosition(i), mm8HudPortraitHitSize);
        EXPECT_TRUE(screen.contains(slot)) << i;
        EXPECT_FALSE(slot.intersects(view)) << i;
        EXPECT_FALSE(slot.intersects(minimap)) << i;
        for (const Recti &other : slots)
            EXPECT_FALSE(slot.intersects(other)) << i;
        slots.push_back(slot);

        for (std::string_view face : {mm8HudPortraitDead, mm8HudPortraitEradicated, mm8HudPortraitMask, mm8HudSelectionRing})
            EXPECT_TRUE(slot.contains(hud.rect(face, slot.topLeft()))) << i << face;

        const Recti frame = hud.rect(mm8HudVitalBarResources.frame, mm8HudVitalFramePositions[i]);
        EXPECT_EQ(frame.size(), Sizei(10, 51));
        EXPECT_EQ(frame.y + frame.h, 480);
        EXPECT_FALSE(frame.intersects(slot)) << i;
        EXPECT_FALSE(frame.intersects(minimap)) << i;
        const Recti mana = hud.rect(mm8HudVitalBarResources.mana, mm8HudManaBarPositions[i]);
        EXPECT_TRUE(frame.contains(mana)) << i;
        for (std::string_view health : {mm8HudVitalBarResources.green, mm8HudVitalBarResources.yellow, mm8HudVitalBarResources.red}) {
            const Recti bar = hud.rect(health, mm8HudHealthBarPositions[i]);
            EXPECT_EQ(bar.size(), Sizei(3, 49));
            EXPECT_TRUE(frame.contains(bar)) << i << health;
            EXPECT_FALSE(bar.intersects(mana)) << i << health;
        }

        for (std::string_view gem : {mm8HudAlertResources.green, mm8HudAlertResources.yellow, mm8HudAlertResources.red}) {
            const Recti alert = hud.rect(gem, mm8HudAlertPosition(i));
            EXPECT_EQ(alert.y + alert.h, 481) << i << gem; // One row past the screen.
            EXPECT_TRUE(alert.intersects(slot)) << i << gem;
        }
        const Recti marker = hud.rect(mm8HudBuffMarker, mm8HudBuffMarkerPosition(i));
        EXPECT_TRUE(base.contains(marker)) << i;
        EXPECT_TRUE(marker.intersects(slot)) << i;
    }
    for (int i = 1; i < mm8HudPartySlotCount; i++) {
        const Recti cover = hud.rect(mm8HudEmptySlotCovers[i - 1]);
        EXPECT_EQ(cover.y + cover.h, 480) << i;
        EXPECT_TRUE(cover.contains(hud.rect(mm8HudPortraitDead, slots[i].topLeft()))) << i;
        EXPECT_FALSE(cover.intersects(slots[i - 1])) << i;
    }
}

UNIT_TEST(MM8HudLayout, FortuneSwitchesPreserveNativePartyAndMapSurfaces) {
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;
    const MM8HudData hud(*data);
    const Recti stoneStrip(482, 389, 16, 40);
    EXPECT_FALSE(mm8HudFortuneSwitchRects[0].intersects(mm8HudFortuneSwitchRects[1]));
    for (const Recti &rect : mm8HudFortuneSwitchRects) {
        EXPECT_TRUE(stoneStrip.contains(rect));
        EXPECT_FALSE(rect.intersects(mm8HudMinimapRect));
        for (int i = 0; i < mm8HudPartySlotCount; ++i) {
            EXPECT_FALSE(rect.intersects(Recti(mm8HudPortraitPosition(i), mm8HudPortraitHitSize)));
            EXPECT_FALSE(rect.intersects(hud.rect(mm8HudVitalBarResources.frame, mm8HudVitalFramePositions[i])));
            EXPECT_FALSE(rect.intersects(hud.rect(mm8HudAlertResources.green, mm8HudAlertPosition(i))));
            EXPECT_FALSE(rect.intersects(hud.rect(mm8HudBuffMarker, mm8HudBuffMarkerPosition(i))));
        }
        EXPECT_FALSE(rect.intersects(hud.rect(mm8HudMapPlusButton.normal, mm8HudMapPlusButton.position)));
        EXPECT_FALSE(rect.intersects(hud.rect(mm8HudMapMinusButton.normal, mm8HudMapMinusButton.position)));
    }
}

UNIT_TEST(MM8HudLayout, MainMenu) {
    // The MM8 title screen fills the screen, and its four buttons stack without overlap on its right side.
    const std::unique_ptr<MM8TestData> data = MM8TestData::open();
    if (!data)
        GTEST_SKIP() << mm8TestDataMissing;
    const MM8HudData hud(*data);

    EXPECT_EQ(hud.rect(mm8MainMenuBackground), Recti(0, 0, 640, 480));
    for (size_t i = 0; i < mm8MainMenuButtons.size(); i++) {
        const Recti button(mm8MainMenuButtons[i].position, hud.size(mm8MainMenuButtons[i].normal, mm8MainMenuButtonArchive));
        EXPECT_TRUE(hud.rect(mm8MainMenuBackground).contains(button)) << i;
        if (i > 0)
            EXPECT_LE(mm8MainMenuButtons[i - 1].position.y + button.h, button.y) << i;
    }
}
