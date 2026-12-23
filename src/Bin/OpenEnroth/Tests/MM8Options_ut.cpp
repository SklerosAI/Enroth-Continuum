#include <exception>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <string>
#include <vector>

#include "Testing/Unit/UnitTest.h"

#include "Application/Startup/GameStarterOptions.h"
#include "Bin/OpenEnroth/OpenEnrothOptions.h"

#include "Utility/System/Fs.h"

#ifndef EC_MM8_ONLY
#error "MM8Options_ut.cpp tests the title-locked MM8 parser and needs an EC_MM8_ONLY options target"
#endif

// Pure command-line parse checks for the title-locked MM8 helper. Every case runs from an empty current folder under
// the configured temporary directory, so a '.portable' file next to the test runner can't leak in. Data folders are
// empty fixtures: parsing checks only that they exist, and no game data or session is opened here.
class MM8Options : public testing::Test {
 protected:
    void SetUp() override {
        _previousCwd = std::filesystem::current_path();
        fs::mkdirs(_data);
        fs::mkdirs(_profile);
        fs::mkdirs(_cwd);
        std::filesystem::current_path(std::filesystem::path(_cwd.native()));
        _portableCwd = fs::cwd(); // What the parser sees, after any platform aliasing of the temp folder.
    }

    void TearDown() override {
        std::filesystem::current_path(_previousCwd);
    }

    static OpenEnrothOptions parse(std::initializer_list<std::string> args) {
        std::vector<std::string> storage = {"MM8"};
        storage.insert(storage.end(), args);
        std::vector<char *> argv;
        for (std::string &arg : storage)
            argv.push_back(arg.data());
        argv.push_back(nullptr);
        return OpenEnrothOptions::parse(static_cast<int>(storage.size()), argv.data());
    }

    static void writePortableMarker() {
        std::ofstream marker(".portable");
        marker.close();
        ASSERT_TRUE(fs::exists(".portable"));
    }

    static void expectProfileSession(const OpenEnrothOptions &options) {
        EXPECT_EQ(options.gameTitle, GameTitle::MM8);
        EXPECT_TRUE(options.mm8SessionPreview);
        EXPECT_FALSE(options.ramFsUserData);
        EXPECT_FALSE(options.userPath.isEmpty());
        EXPECT_NO_THROW(validateGameStarterOptions(options));
    }

    Path _root = fs::tmp() / "enroth-mm8-options-ut";
    ScopedTestFolder _folder{_root};
    Path _data = _root / "external-data";
    Path _profile = _root / "profile";
    Path _cwd = _root / "launch";
    Path _portableCwd;

 private:
    std::filesystem::path _previousCwd;
};

UNIT_TEST_FIXTURE(MM8Options, DefaultLaunchIsRamPreviewWithoutProfile) {
    const OpenEnrothOptions options = parse({"--data-path", _data.str()});
    EXPECT_EQ(options.gameTitle, GameTitle::MM8);
    EXPECT_TRUE(options.mm8SessionPreview);
    EXPECT_TRUE(options.ramFsUserData);
    EXPECT_TRUE(options.userPath.isEmpty());
    EXPECT_EQ(options.dataPath, _data);
    EXPECT_NO_THROW(validateGameStarterOptions(options));
}

UNIT_TEST_FIXTURE(MM8Options, ExplicitUserPathSelectsSeparateProfile) {
    const OpenEnrothOptions options = parse({"--data-path", _data.str(), "--user-path", _profile.str()});
    expectProfileSession(options);
    EXPECT_EQ(options.userPath, _profile);
    EXPECT_EQ(options.dataPath, _data);
}

UNIT_TEST_FIXTURE(MM8Options, UnfinishedRuntimeRequiresPreviewAdmission) {
    // Ordinary MM8 startup stays refused until the campaign runtime is approved.
    for (bool ramOnly : {true, false}) {
        OpenEnrothOptions options = ramOnly ? parse({"--data-path", _data.str()}) :
            parse({"--data-path", _data.str(), "--user-path", _profile.str()});
        ASSERT_TRUE(options.mm8SessionPreview);
        EXPECT_NO_THROW(validateGameStarterOptions(options));
        options.mm8SessionPreview = false;
        EXPECT_THROW_MESSAGE(validateGameStarterOptions(options), "MM8 runtime is not implemented yet");
    }
}

UNIT_TEST_FIXTURE(MM8Options, PortableFlagWithExternalDataUsesCurrentFolderAsProfile) {
    // Regression: RAM mode used to be fixed before --portable filled in the user path, so validation refused this.
    const OpenEnrothOptions options = parse({"--portable", "--data-path", _data.str()});
    expectProfileSession(options);
    EXPECT_EQ(options.userPath, _portableCwd);
    EXPECT_EQ(options.dataPath, _data);
}

UNIT_TEST_FIXTURE(MM8Options, PortableMarkerFileActsLikePortableFlag) {
    writePortableMarker();
    const OpenEnrothOptions options = parse({"--data-path", _data.str()});
    expectProfileSession(options);
    EXPECT_EQ(options.userPath, _portableCwd);
    EXPECT_EQ(options.dataPath, _data);
}

UNIT_TEST_FIXTURE(MM8Options, ExplicitPathsOutrankPortableDefaults) {
    const OpenEnrothOptions both = parse({"--portable", "--data-path", _data.str(), "--user-path", _profile.str()});
    expectProfileSession(both);
    EXPECT_EQ(both.userPath, _profile);
    EXPECT_EQ(both.dataPath, _data);

    const OpenEnrothOptions profileOnly = parse({"--portable", "--user-path", _profile.str()});
    expectProfileSession(profileOnly);
    EXPECT_EQ(profileOnly.userPath, _profile);
    EXPECT_EQ(profileOnly.dataPath, _portableCwd);

    writePortableMarker();
    const OpenEnrothOptions marked = parse({"--data-path", _data.str(), "--user-path", _profile.str()});
    expectProfileSession(marked);
    EXPECT_EQ(marked.userPath, _profile);
    EXPECT_EQ(marked.dataPath, _data);
}

UNIT_TEST_FIXTURE(MM8Options, PortableWithoutPathsTakesCurrentFolderForBoth) {
    // Parse tuple only. Profile/data separation is the MM8 profile owner's runtime check, not the parser's.
    const OpenEnrothOptions options = parse({"--portable"});
    EXPECT_FALSE(options.ramFsUserData);
    EXPECT_EQ(options.userPath, _portableCwd);
    EXPECT_EQ(options.dataPath, _portableCwd);
}

UNIT_TEST_FIXTURE(MM8Options, MissingDataWithoutPortableStaysRefused) {
    const OpenEnrothOptions options = parse({});
    EXPECT_TRUE(options.ramFsUserData);
    EXPECT_TRUE(options.dataPath.isEmpty());
    EXPECT_TRUE(options.userPath.isEmpty());
    EXPECT_THROW_MESSAGE(validateGameStarterOptions(options), "requires explicit MM8 data");

    const OpenEnrothOptions profileOnly = parse({"--user-path", _profile.str()});
    EXPECT_FALSE(profileOnly.ramFsUserData);
    EXPECT_TRUE(profileOnly.dataPath.isEmpty());
    EXPECT_THROW_MESSAGE(validateGameStarterOptions(profileOnly), "requires explicit MM8 data");
}

UNIT_TEST_FIXTURE(MM8Options, NoPortableIsNotADeclaredOption) {
    // The parser declares only --portable. An undeclared negation is a parse error, not a silent default.
    EXPECT_THROW((void)parse({"--no-portable", "--data-path", _data.str()}), std::exception);
}

UNIT_TEST_FIXTURE(MM8Options, ForeignTitlesAreRejected) {
    for (const char *title : {"mm6", "mm7"}) {
        EXPECT_THROW_MESSAGE((void)parse({"--game", title, "--data-path", _data.str()}), "only accepts --game mm8");
        EXPECT_THROW_MESSAGE((void)parse({"--game", title, "--portable", "--data-path", _data.str()}), "only accepts --game mm8");
    }
    const OpenEnrothOptions own = parse({"--game", "mm8", "--data-path", _data.str()});
    EXPECT_EQ(own.gameTitle, GameTitle::MM8);
}

UNIT_TEST_FIXTURE(MM8Options, TraceSubcommandsStayRefused) {
    for (const char *subcommand : {"play", "retrace"}) {
        EXPECT_THROW_MESSAGE((void)parse({"--data-path", _data.str(), subcommand, "trace.json"}), "MM8 trace playback is unavailable");
        EXPECT_THROW_MESSAGE((void)parse({"--portable", "--data-path", _data.str(), subcommand, "trace.json"}), "MM8 trace playback is unavailable");
    }
}

UNIT_TEST_FIXTURE(MM8Options, HelpDescribesRamPreviewAndPortableProfile) {
    testing::internal::CaptureStdout();
    const OpenEnrothOptions options = parse({"--help"});
    const std::string help = testing::internal::GetCapturedStdout();
    EXPECT_TRUE(options.helpPrinted);
    // Single tokens only, so CLI11 line wrapping can't split a needle.
    EXPECT_CONTAINS(help, "RAM-only");
    EXPECT_CONTAINS(help, "--portable");
    EXPECT_CONTAINS(help, "'.portable'");
    EXPECT_MISSES(help, "environment");
}
