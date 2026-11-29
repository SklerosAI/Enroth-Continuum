#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <string_view>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Graphics/Renderer/Renderer.h"

#include "GUI/GUIProgressBar.h"
#include "GUI/LoadingScreenResources.h"

#include "Library/Image/Png.h"
#include "Library/Json/Json.h"

#include "Utility/Streams/FileOutputStream.h"
#include "Utility/String/Format.h"
#include "Utility/System/Path.h"

#include "MM6SideQuests.h"

TEST(MM6LoadingAnimationRules, NativePhasesAndTruncatedProgressCoordinates) {
    auto expect = [](int current, int maximum, std::string_view texture, Pointi position) {
        const auto frame = mm6LoadingOverlay(current, maximum, 29);
        ASSERT_TRUE(frame);
        EXPECT_EQ(frame->texture, texture);
        EXPECT_EQ(frame->position, position);
    };
    // Original MM6.exe 0x438e20: precomposited poses and an unscaled 29px fireball, with truncation toward zero.
    expect(0, 8, "womover.pcx", {122, 151});
    expect(1, 8, "womover2.pcx", {122, 151});
    expect(2, 8, "fireball", {254, 175});
    expect(3, 8, "fireball", {303, 177});
    expect(6, 8, "fireball", {450, 183});
    expect(7, 8, "demover.pcx", {449, 56});
    expect(8, 8, "demover2.pcx", {449, 56});
    expect(2, 20, "fireball", {219, 173});
    expect(17, 20, "fireball", {435, 182});
    expect(18, 20, "fireball", {450, 183});
    expect(19, 20, "demover.pcx", {449, 56});
    expect(20, 20, "demover2.pcx", {449, 56});
    expect(2, 4, "fireball", {450, 183});
    EXPECT_FALSE(mm6LoadingOverlay(0, 0, 29));
}

GAME_TEST(MM6LoadingAnimation, FirstMapRendersFlightAndBothImpactPhases) {
    auto quads = tapes.hudQuads();
    test.startTaping();
    startMM6SideQuestGame(game); // Actual creation -> first-map preparation uses the production Progress callbacks.
    const auto all = quads.flatten();
    EXPECT_CONTAINS(all, (DrawnQuad{"loading.pcx", {0, 0}}));
    EXPECT_CONTAINS(all, (DrawnQuad{"womover.pcx", {122, 151}}));
    EXPECT_CONTAINS(all, (DrawnQuad{"womover2.pcx", {122, 151}}));
    EXPECT_CONTAINS(all, (DrawnQuad{"fireball", {254, 175}}));
    EXPECT_CONTAINS(all, (DrawnQuad{"fireball", {450, 183}}));
    EXPECT_CONTAINS(all, (DrawnQuad{"demover.pcx", {449, 56}}));
    EXPECT_CONTAINS(all, (DrawnQuad{"demover2.pcx", {449, 56}}));
    EXPECT_FALSE(pGameLoadingUI_ProgressBar->IsActive());
}

GAME_TEST(MM6LoadingAnimation, EarlyReleaseShowsFinalPoseAndNextLoadRestarts) {
    auto quads = tapes.hudQuads();
    test.startTaping();
    bool completed = false;
    game.runGameRoutine([&] {
        pGameLoadingUI_ProgressBar->Initialize(GUIProgressBar::TYPE_Fullscreen);
        pGameLoadingUI_ProgressBar->Progress();
        pGameLoadingUI_ProgressBar->Release(); // Native Release completes an unfinished animation before freeing it.
        pGameLoadingUI_ProgressBar->Initialize(GUIProgressBar::TYPE_Fullscreen);
        pGameLoadingUI_ProgressBar->Release();
        completed = true;
    });
    for (int tick = 0; tick < 128 && !completed; ++tick)
        game.tick();
    ASSERT_TRUE(completed);
    const auto all = quads.flatten();
    EXPECT_GE(std::ranges::count(all, DrawnQuad{"womover.pcx", {122, 151}}), 2);
    EXPECT_GE(std::ranges::count(all, DrawnQuad{"demover2.pcx", {449, 56}}), 2);
    EXPECT_FALSE(pGameLoadingUI_ProgressBar->IsActive());
}

GAME_TEST(MM6LoadingAnimation, DISABLED_HiddenGlNativeProgressFrames) {
    const char *value = std::getenv("MM6_LOADING_CAPTURE_ROOT");
    ASSERT_TRUE(value && *value);
    const std::filesystem::path root(value);
    ASSERT_TRUE(root.is_absolute() && root.lexically_normal() == root);
    ASSERT_TRUE(std::string(value).starts_with("/private/tmp/mm6-loading-audit/"));
    ASSERT_TRUE(std::filesystem::is_directory(root) && !std::filesystem::is_symlink(root));
    ASSERT_EQ(std::filesystem::canonical(root), root);
    ASSERT_EQ(std::filesystem::status(root).permissions() &
              (std::filesystem::perms::group_all | std::filesystem::perms::others_all), std::filesystem::perms::none);
    ASSERT_TRUE(std::filesystem::is_empty(root));
    ASSERT_GE(std::filesystem::space(root).available, 10ULL * 1024 * 1024 * 1024);
    ASSERT_FALSE(window->isVisible());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr) << "Capture requires hidden real OpenGL";
    bool completed = false;
    size_t totalBytes = 0;
    Json manifest = {{"complete", false}, {"passed", false},
                     {"context", "synthetic progress samples drawn by the actual production loading renderer"},
                     {"maximum", 8}, {"frames", Json::array()}};
    game.runGameRoutine([&] {
        pGameLoadingUI_ProgressBar->Initialize(GUIProgressBar::TYPE_Fullscreen);
        pGameLoadingUI_ProgressBar->Reset(8);
        for (int current = 0; current <= 8; ++current) {
            render->ClearTarget(Color(0, 0, 0));
            pGameLoadingUI_ProgressBar->Draw(false);
            render->flushAndScale();
            RgbaImage frame = render->MakeFullScreenshot();
            if (frame.size() != Sizei(640, 480) || window->isVisible())
                throw std::runtime_error("Loading capture must remain hidden at native640x480");
            Blob bytes = png::encode(frame);
            totalBytes += bytes.size();
            if (totalBytes > 16 * 1024 * 1024)
                throw std::runtime_error("Loading capture exceeded its nine-frame/16MiB write bound");
            const std::string filename = fmt::format("native-progress-{:02}.png", current);
            FileOutputStream output{Path((root / filename).string())};
            output.write(bytes);
            output.close();
            const auto overlay = mm6LoadingOverlay(current, 8, 29);
            manifest["frames"].push_back({{"current", current}, {"image", filename}, {"texture", overlay->texture},
                                           {"x", overlay->position.x}, {"y", overlay->position.y}});
            if (current < 8)
                pGameLoadingUI_ProgressBar->Progress();
        }
        pGameLoadingUI_ProgressBar->Release();
        completed = true;
    });
    for (int tick = 0; tick < 128 && !completed; ++tick)
        game.tick();
    ASSERT_TRUE(completed);
    ASSERT_EQ(manifest["frames"].size(), 9);
    manifest["complete"] = true;
    manifest["passed"] = true;
    const std::string serialized = manifest.dump(2) + "\n";
    FileOutputStream output{Path((root / "manifest.json").string())};
    output.write(serialized.data(), serialized.size());
    output.close();
}
