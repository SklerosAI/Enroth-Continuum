#pragma once

#include <glad/gl.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Application/GameConfig.h"

#include "Engine/AssetsManager.h"
#include "Engine/Components/Control/EngineController.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Renderer/OpenGLRenderer.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/Party.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Timer.h"

#include "GUI/GUIWindow.h"

#include "Library/Platform/Interface/PlatformWindow.h"

#include "Utility/ScopeGuard.h"
#include "Utility/String/Format.h"

#include "OffscreenCaptureForTest.h"
#include "RendererBitmapIntegrityForTest.h"

/**
 * Optional static-scene GPU benchmark of the legacy and new renderer profiles, enabled by
 * `ENROTH_RENDERER_BENCHMARK=1` together with a validated `ENROTH_RENDERER_STATE_CAPTURE`. See
 * `runRendererBenchmarkIfRequestedForTest`.
 */
namespace renderer_benchmark {
inline constexpr int ROUNDS = 8;
inline constexpr int PROFILES = 2; // 0 legacy, 1 new.
inline constexpr int BLOCK_WARMUP_FRAMES = 24;
inline constexpr int MEASURED_FRAMES = 96;
inline constexpr auto INITIAL_WARMUP = std::chrono::seconds(2);
} // namespace renderer_benchmark

/**
 * @param capture                       Validated `ENROTH_RENDERER_STATE_CAPTURE` PNG path.
 * @param outdoor                       Scene type of the loaded map.
 * @param suffix                        Output kind.
 * @return                              `capture` without `.png`, then `-outdoor-` or `-indoor-` and `suffix`. Empty if
 *                                      a PNG of that name would not be an admitted capture path.
 */
inline std::string rendererCaptureStemForTest(const char *capture, bool outdoor, std::string_view suffix) {
    const std::string_view view(capture);
    if (!view.ends_with(".png"))
        return {};
    std::string stem = fmt::format("{}-{}-{}", view.substr(0, view.size() - 4), outdoor ? "outdoor" : "indoor", suffix);
    if (!isOffscreenCapturePath((stem + ".png").c_str()))
        return {};
    return stem;
}

/** The fixed scene every frame draws: party pose and paused simulation and animation clocks. */
struct RendererBenchmarkSceneForTest {
    Vec3f pos;
    int yaw = 0;
    int pitch = 0;
    Duration gameTime;
    Duration animTime;

    void apply() const {
        pParty->pos = pos;
        pParty->_viewYaw = yaw;
        pParty->_viewPitch = pitch;
        // Zero dt and fixed time: geometry, actor animation frames and HUD reactions match in every frame.
        gameTimer->restorePausedSimulationTime(gameTime);
        animTimer->restorePausedSimulationTime(animTime);
    }
};

/** Observed state of the renderer's world arrays after a profile's storage was rebuilt. */
struct RendererProfileStateForTest {
    int arrays = 0;
    int compressed = 0;
    int mipmapped = 0;
    int nonzeroLodBias = 0;
    float minAnisotropy = 0;
    float maxAnisotropy = 0;

    bool operator==(const RendererProfileStateForTest &) const = default;
};

struct RendererBenchmarkSampleForTest {
    int round = 0;
    int order = 0;
    int profile = 0;
    int sample = 0;
    double submitMs = 0;
    double synchronizedMs = 0;
    double gpuMs = 0;
};

struct RendererBenchmarkRunForTest {
    std::string vendor;
    std::string renderer;
    std::string version;
    GLint queryBits = 0;
    Sizei renderSize;
    Sizei presentSize;
    int mapId = 0;
    std::string mapFile;
    RendererBenchmarkSceneForTest scene;
    std::array<RendererProfileForTest, renderer_benchmark::PROFILES> profiles = {legacyRendererProfileForTest(), newRendererProfileForTest()};
    std::array<int, renderer_benchmark::PROFILES> initialWarmupFrames{};
    std::array<RendererProfileStateForTest, renderer_benchmark::PROFILES> states{};
    std::array<bool, renderer_benchmark::PROFILES> stateRecorded{};
    bool s3tc = false;
    bool anisotropySupported = false;
    float maxAnisotropy = 1;
    int unavailableAfterFinish = 0;
    std::vector<RendererBenchmarkSampleForTest> samples;
};

/**
 * Releases world arrays and cached sprites so the next draw rebuilds them under the current settings, then deletes the
 * queued sprite textures as a presented frame would. Every earlier frame has finished.
 */
inline void releaseRendererStorageForTest(OpenGLRenderer &gl) {
    render->ReleaseTerrain();
    render->ReleaseBSP();
    pSpriteFrameTable->resetLoadedSprites();
    assets->releaseSprites();
    ASSERT_EQ(takeRawGlErrorsForTest(), GL_NO_ERROR) << "GL error pending after releasing renderer storage";
    ASSERT_EQ(OpenGLRendererTestAccess::deleteQueuedTextures(gl), GL_NO_ERROR) << "Deleting queued textures";
}

/** Reads the storage and sampler state of every world array through raw entry points. */
inline void readRendererProfileStateForTest(OpenGLRenderer &gl, RendererProfileStateForTest *state) {
    constexpr GLenum anisotropyToken = 0x84FE;
    GLint active = 0, original = 0;
    glad_glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
    glad_glActiveTexture(GL_TEXTURE0);
    glad_glGetIntegerv(GL_TEXTURE_BINDING_2D_ARRAY, &original);
    MM_AT_SCOPE_EXIT(glad_glBindTexture(GL_TEXTURE_2D_ARRAY, original); glad_glActiveTexture(active));
    *state = {};
    bool first = true;
    for (GLuint texture : gl.worldTextureArraysForTest()) {
        glad_glBindTexture(GL_TEXTURE_2D_ARRAY, texture);
        GLint compressed = GL_FALSE, level1Width = 0, minFilter = 0;
        GLfloat bias = 0, anisotropy = 1;
        glad_glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 0, GL_TEXTURE_COMPRESSED, &compressed);
        glad_glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 1, GL_TEXTURE_WIDTH, &level1Width);
        glad_glGetTexParameteriv(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, &minFilter);
        glad_glGetTexParameterfv(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_LOD_BIAS, &bias);
        if (gl.supportsAnisotropyForTest())
            glad_glGetTexParameterfv(GL_TEXTURE_2D_ARRAY, anisotropyToken, &anisotropy);
        state->arrays++;
        state->compressed += compressed == GL_TRUE;
        state->mipmapped += minFilter == GL_LINEAR_MIPMAP_LINEAR && level1Width > 0;
        state->nonzeroLodBias += bias != 0.0f;
        state->minAnisotropy = first ? anisotropy : std::min(state->minAnisotropy, anisotropy);
        state->maxAnisotropy = first ? anisotropy : std::max(state->maxAnisotropy, anisotropy);
        first = false;
    }
    ASSERT_EQ(takeRawGlErrorsForTest(), GL_NO_ERROR) << "World array state query";
}

/**
 * Draws one frame of the fixed scene: the real ClearTarget, drawWorld, drawHUD, flushAndScale and drawOverlay, with
 * sprites and UI, no screenshot, swap, frame limiter or simulation tick. The previous frame has finished before the
 * timed region starts. `GL_TIME_ELAPSED` brackets the submission. CPU submission ends after `glEndQuery`, the
 * synchronized time after `glFinish`. Query calls and their error checks use raw entry points, since the GLAD debug
 * callbacks would consume the errors.
 */
inline void drawRendererBenchmarkFrameForTest(const RendererBenchmarkSceneForTest &scene, GLuint query, RendererBenchmarkRunForTest *run,
                                              RendererBenchmarkSampleForTest *sample) {
    using steady = std::chrono::steady_clock;
    scene.apply();
    ASSERT_FALSE(window->isVisible());
    glad_glFinish();
    ASSERT_EQ(takeRawGlErrorsForTest(), GL_NO_ERROR) << "GL error pending before a benchmark frame";

    const auto begin = steady::now();
    glad_glBeginQuery(GL_TIME_ELAPSED, query);
    const GLenum beginError = glad_glGetError();
    ASSERT_EQ(beginError, GL_NO_ERROR) << "glBeginQuery(GL_TIME_ELAPSED)";
    render->ClearTarget(Color(0, 0, 0));
    engine->drawWorld();
    engine->drawHUD();
    render->flushAndScale();
    engine->drawOverlay();
    glad_glEndQuery(GL_TIME_ELAPSED);
    const GLenum endError = glad_glGetError();
    const auto submitted = steady::now();
    glad_glFinish();
    const auto finished = steady::now();
    ASSERT_EQ(endError, GL_NO_ERROR) << "glEndQuery(GL_TIME_ELAPSED)";

    GLint available = GL_FALSE;
    glad_glGetQueryObjectiv(query, GL_QUERY_RESULT_AVAILABLE, &available);
    GLuint64 elapsed = 0;
    glad_glGetQueryObjectui64v(query, GL_QUERY_RESULT, &elapsed); // Waits if a driver still reports it unavailable.
    ASSERT_EQ(takeRawGlErrorsForTest(), GL_NO_ERROR) << "GL_TIME_ELAPSED result";
    run->unavailableAfterFinish += available != GL_TRUE;

    sample->submitMs = std::chrono::duration<double, std::milli>(submitted - begin).count();
    sample->synchronizedMs = std::chrono::duration<double, std::milli>(finished - begin).count();
    sample->gpuMs = static_cast<double>(elapsed) / 1e6;
    ASSERT_GT(elapsed, 0u) << "Invalid zero GL_TIME_ELAPSED result";
    // The GPU interval lies inside the synchronized wall interval. Allow clock granularity only.
    ASSERT_LE(sample->gpuMs, sample->synchronizedMs * 1.1 + 0.5)
        << "Invalid GL_TIME_ELAPSED result: " << sample->gpuMs << " GPU ms in " << sample->synchronizedMs << " synchronized ms";
}

/**
 * The whole benchmark, inside one game routine so no simulation tick runs between draws. Restores the caller's
 * settings, pose, timers and game state, and releases the profile storage so the next draw rebuilds it under the
 * caller's settings.
 */
inline void runRendererBenchmarkOnGameThreadForTest(OpenGLRenderer &gl, RendererBenchmarkRunForTest *run) {
    using steady = std::chrono::steady_clock;
    ASSERT_NE(engine->config->graphics.Renderer.value(), RENDERER_OPENGL_ES); // GL_TIME_ELAPSED is desktop GL.
    ASSERT_FALSE(window->isVisible());
    ASSERT_EQ(takeRawGlErrorsForTest(), GL_NO_ERROR) << "GL error pending before the benchmark";

    GameConfig &config = *engine->config;
    {
        GameConfig defaults;
        EXPECT_TRUE(RendererProfileForTest::current(defaults, "defaults").sameSettings(newRendererProfileForTest()))
            << "The new profile must be the shipped defaults";
    }
    run->renderSize = render->GetRenderDimensions();
    run->presentSize = render->GetPresentDimensions();
    ASSERT_EQ(run->renderSize, Sizei(640, 480));
    run->mapId = static_cast<int>(std::to_underlying(engine->_currentLoadedMapId));
    run->mapFile = pMapTable->pInfos[engine->_currentLoadedMapId].fileName;
    run->s3tc = OpenGLRendererTestAccess::supportsS3tc(gl);
    run->anisotropySupported = gl.supportsAnisotropyForTest();
    run->maxAnisotropy = gl.maxAnisotropyForTest();
    auto glString = [](GLenum name) {
        const GLubyte *value = glad_glGetString(name);
        return value ? std::string(reinterpret_cast<const char *>(value)) : std::string();
    };
    run->vendor = glString(GL_VENDOR);
    run->renderer = glString(GL_RENDERER);
    run->version = glString(GL_VERSION);
    glad_glGetQueryiv(GL_TIME_ELAPSED, GL_QUERY_COUNTER_BITS, &run->queryBits);
    ASSERT_EQ(takeRawGlErrorsForTest(), GL_NO_ERROR) << "Device and timer query support";
    ASSERT_GT(run->queryBits, 0) << "GL_TIME_ELAPSED has no counter bits, refusing to report GPU time";

    const RendererProfileForTest caller = RendererProfileForTest::current(config, "caller");
    const Vec3f callerPos = pParty->pos;
    const int callerYaw = pParty->_viewYaw;
    const int callerPitch = pParty->_viewPitch;
    const Timer callerGameTimer = *gameTimer;
    const Timer callerAnimTimer = *animTimer;
    const GameState callerGameState = uGameState;
    const ScreenType callerScreen = current_screen_type;
    GLuint query = 0;
    MM_AT_SCOPE_EXIT(
        if (query)
            glad_glDeleteQueries(1, &query);
        caller.apply(config);
        render->ReleaseTerrain();
        render->ReleaseBSP();
        pSpriteFrameTable->resetLoadedSprites();
        assets->releaseSprites();
        OpenGLRendererTestAccess::deleteQueuedTextures(gl);
        pParty->pos = callerPos;
        pParty->_viewYaw = callerYaw;
        pParty->_viewPitch = callerPitch;
        *gameTimer = callerGameTimer;
        *animTimer = callerAnimTimer;
        uGameState = callerGameState;
        current_screen_type = callerScreen;
        EXPECT_EQ(takeRawGlErrorsForTest(), GL_NO_ERROR) << "Restoring after the benchmark");

    glad_glGenQueries(1, &query);
    ASSERT_EQ(takeRawGlErrorsForTest(), GL_NO_ERROR) << "glGenQueries";
    ASSERT_NE(query, 0u);

    // As drawOffscreenGameFrame draws it. Static camera at the caller's pose.
    uGameState = GAME_STATE_PLAYING;
    current_screen_type = SCREEN_GAME;
    run->scene = {.pos = callerPos, .yaw = callerYaw, .pitch = callerPitch,
                  .gameTime = callerGameTimer.time(), .animTime = callerAnimTimer.time()};

    auto startProfile = [&](int profile) {
        run->profiles[profile].apply(config);
        releaseRendererStorageForTest(gl);
    };
    RendererBenchmarkSampleForTest discarded;

    // Initial warmup of each profile, including its first storage build, driver shader variants and caches.
    for (int profile = 0; profile < renderer_benchmark::PROFILES; profile++) {
        startProfile(profile);
        if (::testing::Test::HasFatalFailure())
            return;
        const auto until = steady::now() + renderer_benchmark::INITIAL_WARMUP;
        int &frames = run->initialWarmupFrames[profile];
        do {
            drawRendererBenchmarkFrameForTest(run->scene, query, run, &discarded);
            if (::testing::Test::HasFatalFailure())
                return;
            frames++;
        } while (steady::now() < until || frames < renderer_benchmark::BLOCK_WARMUP_FRAMES);
    }

    // Counterbalanced rounds: legacy then new in even rounds, new then legacy in odd rounds.
    run->samples.reserve(renderer_benchmark::ROUNDS * renderer_benchmark::PROFILES * renderer_benchmark::MEASURED_FRAMES);
    for (int round = 0; round < renderer_benchmark::ROUNDS; round++) {
        for (int order = 0; order < renderer_benchmark::PROFILES; order++) {
            const int profile = round % 2 == 0 ? order : 1 - order;
            // Storage allocation, upload and mipmap generation happen in the first warmup frame, untimed.
            startProfile(profile);
            if (::testing::Test::HasFatalFailure())
                return;
            for (int i = 0; i < renderer_benchmark::BLOCK_WARMUP_FRAMES; i++) {
                drawRendererBenchmarkFrameForTest(run->scene, query, run, &discarded);
                if (::testing::Test::HasFatalFailure())
                    return;
            }

            RendererProfileStateForTest state;
            readRendererProfileStateForTest(gl, &state);
            if (::testing::Test::HasFatalFailure())
                return;
            EXPECT_GT(state.arrays, 0) << run->profiles[profile].name;
            EXPECT_EQ(state.nonzeroLodBias, 0) << run->profiles[profile].name;
            if (!run->stateRecorded[profile]) {
                run->states[profile] = state;
                run->stateRecorded[profile] = true;
            } else {
                EXPECT_EQ(state, run->states[profile]) << run->profiles[profile].name << ": storage differs between rounds";
            }

            for (int i = 0; i < renderer_benchmark::MEASURED_FRAMES; i++) {
                RendererBenchmarkSampleForTest sample{.round = round, .order = order, .profile = profile, .sample = i};
                drawRendererBenchmarkFrameForTest(run->scene, query, run, &sample);
                if (::testing::Test::HasFatalFailure())
                    return;
                run->samples.push_back(sample);
            }
        }
    }

    // The two profiles really used different storage paths.
    EXPECT_EQ(run->states[0].compressed, 0);
    EXPECT_EQ(run->states[0].mipmapped, 0);
    EXPECT_GT(run->states[1].mipmapped, 0);
}

/**
 * Optional benchmark hook of `checkWorldTextureProfilesForTest`. Does nothing without `ENROTH_RENDERER_BENCHMARK`.
 * With `ENROTH_RENDERER_BENCHMARK=1` it requires `capture`, the validated `ENROTH_RENDERER_STATE_CAPTURE` PNG path, and
 * writes `<capture stem>-<outdoor|indoor>-benchmark.csv` and `...-benchmark-device.txt` after all frames are drawn.
 * Timings only, no FPS or speedups: analysis happens outside.
 *
 * @param game                          Controller that runs the benchmark frames.
 * @param gl                            Renderer whose world texture profiles are measured.
 * @param outdoor                       Whether the current map is outdoors.
 * @param capture                       Validated capture path used to name the benchmark outputs.
 * @param ran                           Set when the benchmark ran and wrote its outputs.
 */
inline void runRendererBenchmarkIfRequestedForTest(EngineController &game, OpenGLRenderer &gl, bool outdoor, const char *capture, bool *ran) {
    *ran = false;
    const char *flag = std::getenv("ENROTH_RENDERER_BENCHMARK");
    if (!flag)
        return;
    ASSERT_EQ(std::string_view(flag), "1");
    ASSERT_NE(capture, nullptr) << "ENROTH_RENDERER_BENCHMARK requires ENROTH_RENDERER_STATE_CAPTURE";
    ASSERT_TRUE(isOffscreenCapturePath(capture));
    const std::string stem = rendererCaptureStemForTest(capture, outdoor, "benchmark");
    ASSERT_FALSE(stem.empty());

    RendererBenchmarkRunForTest run;
    game.runGameRoutine([&] { runRendererBenchmarkOnGameThreadForTest(gl, &run); });
    if (::testing::Test::HasFatalFailure())
        return;
    ASSERT_EQ(run.samples.size(), static_cast<size_t>(renderer_benchmark::ROUNDS * renderer_benchmark::PROFILES * renderer_benchmark::MEASURED_FRAMES));

    // Disk I/O only after every frame was drawn.
    std::ofstream csv(stem + ".csv");
    ASSERT_TRUE(csv.good()) << stem << ".csv";
    csv << "round,order,profile,sample,submit_ms,synchronized_ms,gpu_ms\n";
    for (const RendererBenchmarkSampleForTest &s : run.samples)
        csv << fmt::format("{},{},{},{},{:.9g},{:.9g},{:.9g}\n", s.round, s.order, run.profiles[s.profile].name, s.sample,
                           s.submitMs, s.synchronizedMs, s.gpuMs);
    csv.close();
    ASSERT_TRUE(csv.good()) << stem << ".csv";

    std::ofstream device(stem + "-device.txt");
    ASSERT_TRUE(device.good()) << stem << "-device.txt";
    device << "benchmark=static-scene rendering, fixed camera, fixed simulation and animation time, sprites and UI drawn\n"
           << "scene=" << (outdoor ? "outdoor" : "indoor") << "\n"
           << "map_id=" << run.mapId << "\nmap_file=" << run.mapFile << "\n"
           << fmt::format("camera=party_pos {:.9g},{:.9g},{:.9g} yaw {} pitch {}\n", run.scene.pos.x, run.scene.pos.y,
                          run.scene.pos.z, run.scene.yaw, run.scene.pitch)
           << "vendor=" << run.vendor << "\nrenderer=" << run.renderer << "\nversion=" << run.version << "\n"
           << "timer_query=GL_TIME_ELAPSED\ntimer_query_bits=" << run.queryBits << "\n"
           << "resolution=" << run.renderSize.w << "x" << run.renderSize.h << "\n"
           << "present_resolution=" << run.presentSize.w << "x" << run.presentSize.h << "\n"
           << "window=hidden, no buffer swap\n"
           << "gl_debug_wrappers=GLAD post-call error check on every wrapped GL call, in both profiles\n"
           << "s3tc_available=" << (run.s3tc ? 1 : 0) << "\nanisotropy_available=" << (run.anisotropySupported ? 1 : 0)
           << "\ndevice_max_anisotropy=" << run.maxAnisotropy << "\n"
           << "rounds=" << renderer_benchmark::ROUNDS << "\norder=even rounds legacy,new; odd rounds new,legacy\n"
           << "initial_warmup_seconds_per_profile=" << renderer_benchmark::INITIAL_WARMUP.count() << "\n"
           << "block_warmup_frames=" << renderer_benchmark::BLOCK_WARMUP_FRAMES << "\n"
           << "measured_frames_per_profile_per_round=" << renderer_benchmark::MEASURED_FRAMES << "\n"
           << "measured=ClearTarget,drawWorld,drawHUD,flushAndScale,drawOverlay\n"
           << "excluded=storage release and rebuild (allocation, upload, mipmap generation), warmup, screenshots, disk I/O, swap\n"
           << "submit_ms=CPU steady_clock from glBeginQuery to after glEndQuery, previous frame finished\n"
           << "synchronized_ms=CPU steady_clock from glBeginQuery to after glFinish\n"
           << "gpu_ms=GL_TIME_ELAPSED query result\n"
           << "query_results_unavailable_after_finish=" << run.unavailableAfterFinish << "\n";
    for (int profile = 0; profile < renderer_benchmark::PROFILES; profile++) {
        const RendererProfileForTest &p = run.profiles[profile];
        const RendererProfileStateForTest &state = run.states[profile];
        device << "profile." << p.name << ".settings=" << p.settingsText(",") << "\n"
               << "profile." << p.name << ".initial_warmup_frames=" << run.initialWarmupFrames[profile] << "\n"
               << fmt::format("profile.{}.world_arrays={} compressed={} mipmapped={} nonzero_lod_bias={} anisotropy_min={} anisotropy_max={}\n",
                              p.name, state.arrays, state.compressed, state.mipmapped, state.nonzeroLodBias, state.minAnisotropy,
                              state.maxAnisotropy);
    }
    device.close();
    ASSERT_TRUE(device.good()) << stem << "-device.txt";
    fmt::print("renderer benchmark {}: {} samples written to {}.csv\n", outdoor ? "outdoor" : "indoor", run.samples.size(), stem);
    *ran = true;
}
