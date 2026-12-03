#include <array>
#include <cstdlib>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8EnvironmentTestHelpers.h"
#include "MM8ProfileTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Evt/EvtEnums.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/EntitySnapshots.h"
#include "Engine/Snapshots/MM8StagedSession.h"
#include "Engine/Tables/MapTable.h"

#include "Utility/Exception.h"

static constexpr int emptyBarrel = 268;
static constexpr int mightBarrel = 269;
static constexpr int mightBarrelAutonote = 33;
static constexpr int luckWell = 102;
static constexpr int luckWellAutonote = 246;
static constexpr DecorationId beaconType = static_cast<DecorationId>(201);
static constexpr int firstContest = 543; // Contests 543 to 549 keep their wins in character bits 31 to 37.
static constexpr int firstContestBit = 31;
static constexpr int obelisk = 150;
static constexpr int obeliskAutonote = 25;
static constexpr QuestBit obeliskBit = static_cast<QuestBit>(186);

/** Everything the profile's events change, as the live game or a saved file holds it. */
struct EnvironmentReceipt {
    int might = 0;
    int luck = 0;
    int skillPoints = 0;
    std::array<bool, 7> contestWins = {};
    bool mightNote = false;
    bool luckNote = false;
    bool obeliskNote = false;
    bool obeliskDone = false;
    std::array<unsigned char, 75> mapVars = {};
    std::array<unsigned char, 125> decorVars = {};
    bool operator==(const EnvironmentReceipt &) const = default;
};

static EnvironmentReceipt receiptOf(const Party &party, const std::array<unsigned char, 75> &mapVars,
                                    const std::array<unsigned char, 125> &decorVars) {
    const Character &hero = party.pCharacters[0];
    EnvironmentReceipt result;
    result.might = hero._stats[ATTRIBUTE_MIGHT];
    result.luck = hero._stats[ATTRIBUTE_LUCK];
    result.skillPoints = hero.uSkillPoints;
    for (int i = 0; i < std::ssize(result.contestWins); i++)
        result.contestWins[i] = hero._characterEventBits.test(firstContestBit + i);
    result.mightNote = party.hasAutonote(mightBarrelAutonote);
    result.luckNote = party.hasAutonote(luckWellAutonote);
    result.obeliskNote = party.hasAutonote(obeliskAutonote);
    result.obeliskDone = party._questBits.test(obeliskBit);
    result.mapVars = mapVars;
    result.decorVars = decorVars;
    return result;
}

static EnvironmentReceipt liveReceipt() {
    return receiptOf(*pParty, engine->_persistentVariables.mapVars, engine->_persistentVariables.decorVars);
}

static EnvironmentReceipt savedReceipt(std::string_view name) {
    const auto &resources = engine->_mm8SessionResources->view();
    auto candidate = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), name, resources);
    if (!candidate || candidate->fromBackup)
        throw Exception("Environment event proof requires its valid primary slot, not backup fallback");
    const OutdoorDelta_MM8 *delta = candidate->session->outdoorDelta();
    if (!delta)
        throw Exception("Environment event proof expects a save made outdoors");
    return receiptOf(candidate->session->party(), delta->eventVariables.mapVars, delta->eventVariables.decorVars);
}

static EnvironmentReceipt withObeliskClue(EnvironmentReceipt receipt) {
    receipt.obeliskNote = true;
    receipt.obeliskDone = true;
    return receipt;
}

static int barrelOnTheTempleIsland() {
    return decorationAt(Vec3f(3744, 14632, 544));
}

static bool isHidden(int decoration) {
    return pLevelDecorations[decoration].uFlags & LEVEL_DECORATION_INVISIBLE;
}

static void quicksave(EngineController &game) {
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    for (int frame = 0; frame < 16 && !ufs->exists("saves/quicksave0.mm8"); ++frame)
        game.tick();
    ASSERT_TRUE(ufs->exists("saves/quicksave0.mm8"));
}

GAME_TEST(MM8EnvironmentEventsProfile, DISABLED_WriteProfile) {
    // An emptied barrel, a luck well drink and a beacon contest win must reach an ordinary Save menu save.
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    createClassProfileHero(game);
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
    Character &hero = pParty->pCharacters[0];
    const int barrel = barrelOnTheTempleIsland();
    const int barrelSlot = pLevelDecorations[barrel].eventVarId;
    engine->_persistentVariables.decorVars[barrelSlot] = decorationEventState(mightBarrel); // Barrel fixture.
    pLevelDecorations[barrel].uFlags &= ~LEVEL_DECORATION_INVISIBLE; // The map load hides a barrel that rolled empty.
    hero._stats[ATTRIBUTE_LUCK] = 14; // Luck fixture, two below the well's limit.
    const int beacon = decorationOfType(beaconType);
    const int contest = decorationEvent(beacon);
    ASSERT_GE(contest, firstContest);
    ASSERT_LE(contest, firstContest + 6);

    const EnvironmentReceipt before = liveReceipt();
    ASSERT_FALSE(before.mightNote);
    ASSERT_FALSE(before.luckNote);
    ASSERT_EQ(before.contestWins, (std::array<bool, 7>{}));
    EnvironmentReceipt expected = before;
    expected.might += 2;
    expected.mightNote = true;
    expected.luck = 16;
    expected.luckNote = true;
    expected.skillPoints += 3;
    expected.contestWins[contest - firstContest] = true;
    expected.decorVars[barrelSlot] = decorationEventState(emptyBarrel);

    auto statusTape = tapes.statusBar();
    test.startTaping();
    game.tick();
    clickDecoration(game, barrel);
    clickEventFace(game, luckWell);
    for (Attribute stat : allStatAttributes()) // Stat fixture, enough to win any of the contests.
        if (hero.GetActualStat(stat) < 25)
            hero._statBonuses[stat] += 25 - hero.GetActualStat(stat);
    clickDecoration(game, beacon);
    test.stopTaping();

    const std::string barrelText = statusTexts(EVT_SOURCE_GLOBAL, mightBarrel).at(0);
    const std::string wellText = statusTexts(EVT_SOURCE_MAP, luckWell).at(0);
    const auto contestTexts = statusTexts(EVT_SOURCE_GLOBAL, contest);
    EXPECT_CONTAINS(statusTape, barrelText);
    EXPECT_CONTAINS(statusTape, wellText);
    EXPECT_MISSES(statusTape, contestTexts.at(0));
    EXPECT_CONTAINS(statusTape, contestTexts.at(1));
    EXPECT_EQ(decorationEvent(barrel), emptyBarrel);
    EXPECT_FALSE(isHidden(barrel));
    EXPECT_EQ(liveReceipt(), expected);
    saveClassProfile(game, true);
    EXPECT_EQ(savedReceipt("save000.mm8"), expected);
    EXPECT_EQ(liveReceipt(), expected);
    EXPECT_FALSE(ufs->exists("saves/quicksave0.mm8"));
}

GAME_TEST(MM8EnvironmentEventsProfile, DISABLED_ContinueProfile) {
    // A fresh process loads the spent barrel, well and contest from the ordinary save. The barrel is gone, the well and
    // the beacon refuse, and the obelisk's clue quicksaves on the same timeline.
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const EnvironmentReceipt saved = savedReceipt("save000.mm8");
    ASSERT_FALSE(saved.obeliskNote);
    ASSERT_FALSE(saved.obeliskDone);
    const EnvironmentReceipt expected = withObeliskClue(saved);
    loadClassProfile(game, "save000.mm8");
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
    EXPECT_EQ(liveReceipt(), saved);
    const int barrel = barrelOnTheTempleIsland();
    const int beacon = decorationOfType(beaconType);
    const int contest = decorationEvent(beacon);
    ASSERT_GE(contest, firstContest);
    ASSERT_LE(contest, firstContest + 6);
    ASSERT_TRUE(saved.contestWins[contest - firstContest]);
    EXPECT_EQ(decorationEvent(barrel), emptyBarrel);
    EXPECT_TRUE(isHidden(barrel)); // MM8 stores an empty barrel as the zero byte that also marks a removed decoration.

    const std::vector<std::string> wellTexts = statusTexts(EVT_SOURCE_MAP, luckWell);
    const std::vector<std::string> contestTexts = statusTexts(EVT_SOURCE_GLOBAL, contest);
    const std::string clue = statusTexts(EVT_SOURCE_MAP, obelisk).at(0);
    ASSERT_EQ(wellTexts.size(), 2); // The gain, then the refusal.
    ASSERT_EQ(contestTexts.size(), 3); // The failure, the win, then the refusal of a second win.
    auto luckTape = charTapes.custom(0, [](const Character &character) { return character._stats[ATTRIBUTE_LUCK]; });
    auto pointsTape = charTapes.custom(0, [](const Character &character) { return character.uSkillPoints; });
    auto obeliskTape = tapes.questBit(obeliskBit);
    auto statusTape = tapes.statusBar();
    test.startTaping();
    game.tick();
    EXPECT_THROW(clickDecoration(game, barrel), Exception);
    clickEventFace(game, luckWell);
    clickDecoration(game, beacon);
    clickEventFace(game, obelisk);
    test.stopTaping();

    EXPECT_EQ(luckTape, tape(saved.luck));
    EXPECT_EQ(pointsTape, tape(saved.skillPoints));
    EXPECT_EQ(obeliskTape, tape(false, true));
    EXPECT_CONTAINS(statusTape, wellTexts[1]);
    EXPECT_CONTAINS(statusTape, contestTexts[2]);
    EXPECT_CONTAINS(statusTape, clue);
    EXPECT_MISSES(statusTape, wellTexts[0]);
    EXPECT_MISSES(statusTape, contestTexts[1]);
    EXPECT_EQ(liveReceipt(), expected);
    quicksave(game);
    EXPECT_EQ(savedReceipt("quicksave0.mm8"), expected);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
}

GAME_TEST(MM8EnvironmentEventsProfile, DISABLED_VerifyRetainedProfile) {
    // Another fresh process reloads the quicksave with the barrel, well and contest still spent and the obelisk's clue
    // kept, and rewrites no save.
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto quick = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    const EnvironmentReceipt expected = withObeliskClue(savedReceipt("save000.mm8"));
    EXPECT_EQ(savedReceipt("quicksave0.mm8"), expected);
    loadClassProfile(game, "quicksave0.mm8");
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
    EXPECT_EQ(liveReceipt(), expected);
    const int barrel = barrelOnTheTempleIsland();
    EXPECT_EQ(decorationEvent(barrel), emptyBarrel);
    EXPECT_TRUE(isHidden(barrel));
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), quick.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
}

// The same declared camera is used by the optional RAM fixture and the ordinary retained-profile view.
static void aimAtProfileBarrel(EngineController &game, int barrel) {
    const Vec3f target = pLevelDecorations[barrel].vPosition + Vec3f(0, 0, 40);
    const Vec3f stand = pLevelDecorations[barrel].vPosition + Vec3f(-350, 0, 0);
    const Vec3f delta = target - stand - Vec3f(0, 0, pParty->eyeLevel);
    const int pitch = std::clamp<int>(std::lround(std::atan2(delta.z, delta.xy().length()) * 180 / std::numbers::pi), -40, 40);
    game.teleportTo(engine->_currentLoadedMapId, stand, 0, pitch);
    game.moveMouse({620, 460});
    game.tick();
}

static std::vector<std::pair<std::string, std::string>> environmentCaptureSaveBytes() {
    std::vector<std::pair<std::string, std::string>> result;
    for (std::string_view name : {"save000.mm8", "save000.mm8.bak", "autosave.mm8", "autosave.mm8.bak",
                                 "quicksave0.mm8", "quicksave0.mm8.bak", "quicksave1.mm8", "quicksave1.mm8.bak"}) {
        const std::string path = fmt::format("saves/{}", name);
        if (ufs->exists(path))
            result.emplace_back(path, std::string(ufs->read(path).str()));
    }
    return result;
}

static const char *environmentCapturePath() {
    if (window->isVisible() || window->grabsMouse() || dynamic_cast<NullRenderer *>(render))
        throw Exception("Environment capture requires the hidden non-grabbing offscreen renderer");
    const char *path = std::getenv("MM8_ENVIRONMENT_CAPTURE_PATH");
    if (!path || !isOffscreenCapturePath(path))
        throw Exception("Environment capture needs a guarded normalized PNG destination");
    return path;
}

GAME_TEST(MM8EnvironmentEvents, DISABLED_CaptureNativeFullBarrel) {
    // Independent RAM-only view fixture, not a rewrite or reconstruction of the retained profile.
    const char *path = environmentCapturePath();
    ASSERT_FALSE(mm8::startupSessionProfile());
    createClassProfileHero(game);
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
    const int barrel = barrelOnTheTempleIsland();
    engine->_persistentVariables.decorVars[pLevelDecorations[barrel].eventVarId] = decorationEventState(mightBarrel);
    pLevelDecorations[barrel].uFlags &= ~LEVEL_DECORATION_INVISIBLE;
    EXPECT_EQ(decorationEvent(barrel), mightBarrel);
    EXPECT_FALSE(isHidden(barrel));
    aimAtProfileBarrel(game, barrel);
    writeOffscreenCapture(path, drawOffscreenGameFrame(game));
    EXPECT_EQ(decorationEvent(barrel), mightBarrel);
    EXPECT_FALSE(isHidden(barrel));
}

GAME_TEST(MM8EnvironmentEventsProfile, DISABLED_CaptureRetainedProfile) {
    // The ordinary quicksave restores the native invisible spent barrel. Camera changes never click it or save.
    const char *path = environmentCapturePath();
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto saves = environmentCaptureSaveBytes();
    const EnvironmentReceipt expected = withObeliskClue(savedReceipt("save000.mm8"));
    EXPECT_EQ(savedReceipt("quicksave0.mm8"), expected);
    loadClassProfile(game, "quicksave0.mm8");
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
    EXPECT_EQ(liveReceipt(), expected);
    const int barrel = barrelOnTheTempleIsland();
    EXPECT_EQ(decorationEvent(barrel), emptyBarrel);
    EXPECT_TRUE(isHidden(barrel));
    aimAtProfileBarrel(game, barrel);
    writeOffscreenCapture(path, drawOffscreenGameFrame(game));
    EXPECT_EQ(liveReceipt(), expected);
    EXPECT_EQ(decorationEvent(barrel), emptyBarrel);
    EXPECT_TRUE(isHidden(barrel));
    EXPECT_EQ(environmentCaptureSaveBytes(), saves);
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
}
