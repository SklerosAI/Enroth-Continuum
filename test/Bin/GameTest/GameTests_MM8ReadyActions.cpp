#include <array>
#include <cstdlib>
#include <string>

#include "Testing/Game/GameTest.h"
#include "MM8ReadyPortalTestHelpers.h"
#include "OffscreenCaptureForTest.h"
#include "Media/Audio/SoundList.h"

namespace rt = ready_portal_test;
namespace {
void prepare(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(rt::create(game));
    pack_test::setOrder(std::array<size_t, 5>{0, 7, 11, 28, 49}, 0); // Declared occupied retained records, not recruitment.
    for (auto &body : pParty->pCharacters) {
        body.conditions.resetAll();
        body.health = body.GetMaxHealth();
        body.timeToRecovery = 5000_ticks; // Recovering but CanAct=true; no unconscious-selection claim.
    }
    pParty->pCharacters.rosterAt(0).timeToRecovery = 0_ticks; // The only ready owner makes the dispatch recipient unambiguous.
    pParty->pCharacters.rosterAt(0)._stats[ATTRIBUTE_ACCURACY] = 30000;
}
void click(EngineController &game, size_t owner) {
    const auto slot = pParty->pCharacters.activeIndexForRoster(owner);
    ASSERT_TRUE(slot);
    game.pressAndReleaseButton(BUTTON_LEFT, mm8HudPortraitPosition(*slot) + Pointi(31, 40));
    game.tick();
}
} // namespace
GAME_TEST(MM8ReadyActions, RecoveringPortraitsRemainInspectableAcrossFivePositionsAndAttackChoosesOnlyReadyOwner) {
    ASSERT_NO_FATAL_FAILURE(prepare(game));
    const bool old = engine->config->gameplay.FixMM8InactivePlayersActing.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8InactivePlayersActing.setValue(old));
    engine->config->gameplay.FixMM8InactivePlayersActing.setValue(true);
    constexpr std::array<size_t, 5> order = {7, 11, 28, 49, 0};
    for (size_t offset = 0; offset < order.size(); ++offset) {
        auto rotated = order;
        std::rotate(rotated.begin(), rotated.begin() + offset, rotated.end());
        pack_test::setOrder(rotated, std::ranges::find(rotated, size_t(0)) - rotated.begin());
        ASSERT_NO_FATAL_FAILURE(click(game, 7));
        ASSERT_NO_FATAL_FAILURE(rt::selected(7));
        ASSERT_NO_FATAL_FAILURE(click(game, 7));
        ASSERT_NE(dynamic_cast<GUIWindow_CharacterRecord *>(pGUIWindow_CurrentMenu.get()), nullptr);
        ASSERT_NO_FATAL_FAILURE(rt::selected(7));
        game.goToGame();
    }
    pack_test::setOrder(std::array<size_t, 5>{11, 7, 49, 0, 28}, 3);
    ASSERT_NO_FATAL_FAILURE(click(game, 7));
    ASSERT_NO_FATAL_FAILURE(rt::selected(7));
    const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    const int target = game.spawnMonster(pParty->pos + ahead * 150, static_cast<MonsterId>(4), SPAWN_DUMMY)->id;
    pActors[target].hp = 10000;
    pActors[target].monsterInfo.hp = 10000;
    pActors[target].monsterInfo.ac = 0;
    const auto recovering = pParty->pCharacters.rosterAt(7).timeToRecovery;
    const auto mana = pParty->pCharacters.rosterAt(7).mana;
    auto actions = tapes.uiMessages();
    test.startTaping();
    game.tick();
    game.pointMouseAtActor(target);
    game.pressAndReleaseKey(PlatformKey::KEY_A);
    game.tick();
    EXPECT_CONTAINS(actions.flatten(), UIMSG_Attack);
    EXPECT_GT(pParty->pCharacters.rosterAt(0).timeToRecovery, 0_ticks); // Actual action belongs to the ready retained owner.
    EXPECT_LE(pParty->pCharacters.rosterAt(7).timeToRecovery, recovering);
    EXPECT_GT(pParty->pCharacters.rosterAt(7).timeToRecovery, recovering - 64_ticks); // No replacement attack recovery on inspected owner.
    EXPECT_EQ(pParty->pCharacters.rosterAt(7).mana, mana);
    test.stopTaping();

    auto swings = tapes.sounds();
    pParty->pCharacters.rosterAt(7).inventory.clear();
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        for (auto &body : pParty->pCharacters)
            body.timeToRecovery = 5000_ticks;
        engine->config->gameplay.FixMM8InactivePlayersActing.setValue(true);
        ASSERT_NO_FATAL_FAILURE(click(game, 7));
        ASSERT_NO_FATAL_FAILURE(rt::selected(7));
        engine->config->gameplay.FixMM8InactivePlayersActing.setValue(fixed);
        auto hp = actorTapes.hp(target);
        auto items = tapes.custom([] { return ore_test::ownedItems(*pParty); });
        test.startTaping();
        game.tick();
        ASSERT_NO_FATAL_FAILURE(rt::selected(7));
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
        test.stopTaping();
        if (fixed) {
            EXPECT_MISSES(swings.flatten(), SOUND_swing_with_blunt_weapon01);
            EXPECT_EQ(hp, tape(hp.front()));
        } else {
            EXPECT_CONTAINS(swings.flatten(), SOUND_swing_with_blunt_weapon01);
        }
        EXPECT_EQ(items, tape(items.front()));
    }
    engine->config->gameplay.FixMM8InactivePlayersActing.setValue(true);
    pParty->pCharacters.rosterAt(0).timeToRecovery = 0_ticks;
    ASSERT_NO_FATAL_FAILURE(click(game, 0));
    ASSERT_NO_FATAL_FAILURE(rt::selected(0));
    engine->config->gameplay.FixMM8InactivePlayersActing.setValue(false);
    ASSERT_NO_FATAL_FAILURE(click(game, 7));
    ASSERT_NO_FATAL_FAILURE(rt::selected(0)); // Exact native recovering-portrait refusal comparator.
}

GAME_TEST(MM8ReadyActions, DISABLED_RecoveringPortraitCapture) {
    const char *capture = std::getenv("ENROTH_MM8_READY_ACTION_CAPTURE");
    ASSERT_NE(capture, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(capture));
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    ASSERT_FALSE(application->window()->isVisible());
    ASSERT_NO_FATAL_FAILURE(prepare(game));
    const bool old = engine->config->gameplay.FixMM8InactivePlayersActing.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8InactivePlayersActing.setValue(old));
    engine->config->gameplay.FixMM8InactivePlayersActing.setValue(true);
    ASSERT_NO_FATAL_FAILURE(click(game, 7));
    ASSERT_NO_FATAL_FAILURE(rt::selected(7));
    for (const char *name : {"selected", "stats"}) {
        if (std::string_view(name) == "stats") {
            ASSERT_NO_FATAL_FAILURE(click(game, 7));
            ASSERT_NE(dynamic_cast<GUIWindow_CharacterRecord *>(pGUIWindow_CurrentMenu.get()), nullptr);
        }
        const auto frame = drawOffscreenGameFrame(game, true);
        EXPECT_EQ(frame.size(), Sizei(640, 480));
        const Path path = Path(capture).parent() / (std::string(Path(capture).stem()) + "-" + name + ".png");
        ASSERT_TRUE(isOffscreenCapturePath(path.str().c_str()));
        writeOffscreenCapture(path.str().c_str(), frame);
    }
}
