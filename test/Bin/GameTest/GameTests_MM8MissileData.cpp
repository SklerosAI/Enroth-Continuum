#include <array>
#include <cstdlib>
#include <string>
#include <tuple>

#include "Testing/Game/GameTest.h"
#include "MM8MissileDataTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Engine/Graphics/Renderer/NullRenderer.h"

namespace md = missile_data_test;

GAME_TEST(MM8MissileMitigation, NativeLayersStackAndOnlyFunctionalEquippedSourcesContribute) {
    ASSERT_NO_FATAL_FAILURE(md::begin(game));
    // All damage/gear/buffs are declared fixtures; actual native AI windup, projectile collision and receiving own the hit.
    for (const auto &[personal, shielding, storm, gm, broken, backpack, damage] : {
            std::tuple{false, false, false, false, false, false, 255},
            std::tuple{true, false, false, false, false, false, 127},
            std::tuple{false, true, true, false, false, false, 63},
            std::tuple{true, true, true, false, false, false, 31},
            std::tuple{true, true, true, true, false, false, 15},
            std::tuple{true, true, true, true, true, false, 127},
            std::tuple{true, true, true, true, false, true, 127}}) {
        SCOPED_TRACE(damage);
        ASSERT_NO_FATAL_FAILURE(md::mitigationGear(personal, shielding, storm, gm, broken, backpack));
        ASSERT_NO_FATAL_FAILURE(md::arrow(game, damage));
    }
    // The party Shield buff is the same layer as the personal one, and MM8 has no MM7 artifact aliases in this path.
    ASSERT_NO_FATAL_FAILURE(md::mitigationGear(true, false, false, false));
    pParty->pPartyBuffs[PARTY_BUFF_SHIELD].Apply(pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_NOVICE, 0, 0, -1);
    ASSERT_NO_FATAL_FAILURE(md::arrow(game, 127));
}

GAME_TEST(MM8MissileMitigation, ShieldSpellHalvesArrowDamage) {
    // The Shield spell showed its icon but arrows still did full damage, only the Shield potion halved them.
    for (bool fix : {true, false}) {
        SCOPED_TRACE(fix);
        test.prepareForNextTest();
        engine->config->gameplay.FixMM8ShieldSpell.setValue(fix);
        ASSERT_NO_FATAL_FAILURE(md::begin(game));
        ASSERT_NO_FATAL_FAILURE(md::mitigationGear(false, false, false, false));
        engine->config->debug.AllMagic.setValue(true);
        auto shieldTape = tapes.custom([] { return pParty->pPartyBuffs[PARTY_BUFF_SHIELD].Active(); });
        test.startTaping();
        game.castSpell(0, SPELL_AIR_SHIELD);
        game.tick();
        ASSERT_NO_FATAL_FAILURE(md::arrow(game, fix ? 127 : 255));
        test.stopTaping();
        EXPECT_EQ(shieldTape, tape(false, true));
    }
}

GAME_TEST(MM8JuggernautRadius, NativeDruidCirclePortalAdmitsTheCorrectedActorAndBlocksTheOriginalRadius) {
    MM_AT_SCOPE_EXIT(md::policies(true, true));
    for (bool fixed : {false, true}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(md::begin(game, fixed, true));
        for (int row : {157, 158, 159})
            EXPECT_EQ(pMonsterList->monsters[static_cast<MonsterId>(row)].monsterRadius, fixed ? 166 : 175);
        ASSERT_NO_FATAL_FAILURE(md::doorwayMap(game, fixed));
        ASSERT_NO_FATAL_FAILURE(md::chase(game, fixed));
    }
}

GAME_TEST(MM8TrashPerception, NativeHeapChecksTheSelectedSkillForDiseaseButGrantsOneRewardInEitherPolicy) {
    MM_AT_SCOPE_EXIT(md::policies(true, true));
    struct Policy {
        bool trash;
        bool skills;
        bool checksPerception;
    };
    // Without the event skill fix a Perception check always fails, so the trash fix leaves the heaps on Repair.
    for (const Policy &policy : {Policy{false, true, false}, Policy{true, true, true}, Policy{true, false, false}}) {
        for (const auto &[perception, repair] : {std::pair{true, false}, std::pair{false, true}}) {
            SCOPED_TRACE(policy.trash);
            SCOPED_TRACE(policy.skills);
            SCOPED_TRACE(perception);
            test.prepareForNextTest();
            ASSERT_NO_FATAL_FAILURE(md::begin(game, true, policy.trash, policy.skills));
            ASSERT_NO_FATAL_FAILURE(md::collectTrash(game, policy.checksPerception, perception, repair));
        }
    }
    // The two corrected message operands need their real branch feedback, not only a parsed-byte check.
    for (bool fixed : {false, true}) {
        for (int branch : {1, 2}) {
            SCOPED_TRACE(branch);
            test.prepareForNextTest();
            ASSERT_NO_FATAL_FAILURE(md::begin(game, true, fixed));
            ASSERT_NO_FATAL_FAILURE(md::collectTrash(game, fixed, false, false, branch));
        }
    }
}

GAME_TEST(MM8MissileData, DISABLED_NativeWorldCapture) {
    const char *path = std::getenv("ENROTH_MM8_MISSILE_DATA_CAPTURE");
    if (!path)
        GTEST_SKIP() << "ENROTH_MM8_MISSILE_DATA_CAPTURE is not set";
    ASSERT_TRUE(isOffscreenCapturePath(path));
    ASSERT_EQ(render->GetRenderDimensions(), Sizei(640, 480));
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    MM_AT_SCOPE_EXIT(md::policies(true, true));
    const std::string stem = std::string(path).substr(0, std::string(path).size() - 4);
    for (bool fixed : {false, true}) {
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(md::begin(game, fixed, true));
        ASSERT_NO_FATAL_FAILURE(md::doorwayMap(game, fixed));
        ASSERT_NO_FATAL_FAILURE(md::chase(game, fixed));
        writeOffscreenCapture((stem + (fixed ? "-fixed-door.png" : "-native-door.png")).c_str(), drawOffscreenGameFrame(game));
    }
    test.prepareForNextTest();
    ASSERT_NO_FATAL_FAILURE(md::begin(game));
    ASSERT_NO_FATAL_FAILURE(md::trashMap(game));
    md::perception(false, false);
    ASSERT_NO_FATAL_FAILURE(md::clickTrash(game));
    writeOffscreenCapture((stem + "-trash.png").c_str(), drawOffscreenGameFrame(game));
}
