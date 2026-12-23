#include <fmt/printf.h>

#include <algorithm>
#include <array>
#include <string>
#include <string_view>

#include "Testing/Game/GameTest.h"
#include "MM8FortuneTestHelpers.h"
#include "MM8RecoveryTestHelpers.h"

#include "Application/GameConfig.h"
#include "Engine/Data/TileData.h"
#include "Engine/Data/TileEnums.h"
#include "Engine/Graphics/BSPModel.h"
#include "Engine/Graphics/LocationFunctions.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Localization.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Party.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"
#include "GUI/UI/UIRest.h"
#include "Utility/Exception.h"
#include "Utility/ScopeGuard.h"

static Vec3f findOpenLiquid(bool burning) {
    for (int y = 24; y < 104; ++y) {
        for (int x = 24; x < 104; ++x) {
            bool matches = true;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx) {
                    const auto &tile = pOutdoor->pTerrain.tileDataByGrid({x + dx, y + dy});
                    matches &= bool(tile.flags & TILE_WATER) && bool(tile.flags & TILE_BURN) == burning;
                }
            if (!matches)
                continue;
            const Vec2i corner = gridToWorld({x, y});
            Vec3f point(corner.x + 256, corner.y - 256, 0);
            if (std::ranges::any_of(pOutdoor->pBModels, [point](const BSPModel &model) {
                    const BBoxi &box = model.boundingBox;
                    return box.x1 - 768 <= point.x && point.x <= box.x2 + 768 && box.y1 - 768 <= point.y && point.y <= box.y2 + 768;
                }))
                continue;
            point.z = pOutdoor->pTerrain.heightByPos(point) + 1;
            return point;
        }
    }
    throw Exception("No open native liquid patch");
}

static void clearActors() {
    for (Actor &actor : pActors)
        actor.aiState = Removed;
}

GAME_TEST(MM8Round52GrayFacePlay, RestWorksOnTheShipyardAndSafeWaterButRefusesLiquidHazards) {
    // Rest refused safe water even when the party was supported.
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    const bool previous = engine->config->gameplay.FixMM8RestOnWater.value();
    ScopeGuard restore([&] { engine->config->gameplay.FixMM8RestOnWater.setValue(previous); });
    clearActors();

    auto screen = tapes.screen();
    auto status = tapes.statusBar();
    auto flags = tapes.custom([] { return pParty->uFlags; });
    auto hazardDeadline = tapes.custom([] { return pParty->_6FC_water_lava_timer; });
    auto deadline = tapes.custom([] { return pParty->GetPlayingTime() + remainingRestTime; });

    const Vec3f dock(17532, 20224, 265); // Dagger Wound shipyard model 105, floor face 11.
    ASSERT_TRUE(pOutdoor->pTerrain.isWaterByPos(dock));
    bool wet = true;
    int floor = -1;
    EXPECT_EQ(ODM_GetFloorLevel(dock, &wet, &floor), 264);
    ASSERT_GE(floor, 0);
    ASSERT_FALSE(wet);
    game.teleportTo(engine->_currentLoadedMapId, dock, 0);

    test.startTaping();
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick();
    ASSERT_EQ(screen.back(), SCREEN_REST);
    const Time before = deadline.back();
    game.pressGuiButton("Rest_Wait5Minutes");
    game.tick();
    EXPECT_EQ(deadline.back(), before + Duration::fromMinutes(5));
    for (int frame = 0; frame < 64 && remainingRestTime; ++frame)
        game.tick();
    ASSERT_EQ(remainingRestTime, 0_ticks);
    game.goToGame();
    test.stopTaping();

    const Vec3f sea = findOpenLiquid(false);
    auto &walk = pParty->pPartyBuffs[PARTY_BUFF_WATER_WALK];
    ASSERT_TRUE(walk.Apply(pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_GRANDMASTER, 1, 0, 0));
    walk.isGM = true;
    for (bool fixed : {false, true}) {
        SCOPED_TRACE(fixed);
        engine->config->gameplay.FixMM8RestOnWater.setValue(fixed);
        game.teleportTo(engine->_currentLoadedMapId, sea, 0);
        test.startTaping();
        game.tick();
        ASSERT_TRUE(flags.back() & PARTY_FLAG_STANDING_ON_WATER);
        ASSERT_FALSE(flags.back() & (PARTY_FLAG_AIRBORNE | PARTY_FLAG_WATER_DAMAGE | PARTY_FLAG_BURNING));
        game.pressAndReleaseKey(PlatformKey::KEY_R);
        game.tick();
        EXPECT_EQ(screen.back(), fixed ? SCREEN_REST : SCREEN_GAME);
        if (!fixed)
            EXPECT_EQ(status.back(), localization->str(LSTR_YOU_CANT_REST_HERE));
        test.stopTaping();
        game.goToGame();
    }
    walk.Reset();

    for (bool burning : {false, true}) {
        SCOPED_TRACE(burning);
        if (burning) {
            game.teleportTo(pMapTable->GetMapInfo("out04.odm"), {0, 0, 0}, 0);
            clearActors();
        }
        const Vec3f liquid = burning ? findOpenLiquid(true) : sea;
        game.teleportTo(engine->_currentLoadedMapId, liquid, 0);
        const PartyFlag hazard = burning ? PARTY_FLAG_BURNING : PARTY_FLAG_WATER_DAMAGE;
        const PlatformKey forward = engine->config->keybindings.Forward.value();
        game.pressKey(forward);
        for (int frame = 0; frame < 64 && !(pParty->uFlags & hazard); ++frame)
            game.tick();
        game.releaseKey(forward);
        test.startTaping();
        game.tick();
        ASSERT_TRUE(flags.back() & hazard);
        const Time beforeDamage = hazardDeadline.back();
        for (int frame = 0; frame < 16 && hazardDeadline.back() == beforeDamage; ++frame)
            game.tick();
        ASSERT_NE(hazardDeadline.back(), beforeDamage);
        game.pressAndReleaseKey(PlatformKey::KEY_R);
        game.tick();
        EXPECT_EQ(screen.back(), SCREEN_GAME);
        EXPECT_EQ(status.back(), localization->str(LSTR_YOU_CANT_REST_HERE));
        test.stopTaping();
    }
}

static bool drewText(const AccessibleVector<DrawnText> &frame, std::string_view expected) {
    return std::ranges::any_of(frame, [expected](const DrawnText &part) { return part.text.find(expected) != std::string::npos; });
}

static void openStatTooltip(EngineController &game, Pointi point) {
    game.moveMouse(point);
    game.tick();
    game.pressButton(BUTTON_RIGHT);
    game.tick();
}

static std::string recoveryText(int ticks) {
    return fmt::sprintf(localization->str(LSTR_FMT_RECOVERY_TIME_D), ticks); // NOLINT(build/include_what_you_use)
}

GAME_TEST(MM8Round52GrayFacePlay, AttackAndShootTooltipsShowRecoveryForTheEquippedWeapon) {
    // Attack and Shoot show recovery, and Shoot shows unavailable with no ranged weapon.
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    auto &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    hero._stats.fill(13);
    hero._statBonuses.fill(0);
    hero.setSkillValue(SKILL_ARMSMASTER, CombinedSkillValue::none());
    hero.setSkillValue(SKILL_UNARMED, CombinedSkillValue::none());
    hero.setSkillValue(SKILL_BOW, CombinedSkillValue(4, MASTERY_EXPERT));
    pParty->pPartyBuffs.fill(SpellBuff{});
    hero.pCharacterBuffs.fill(SpellBuff{});
    hero.mm8CharacterBuffs.fill(SpellBuff{});

    ItemId bow = ITEM_NULL;
    for (ItemId id : pItemTable->items.indices())
        if (pItemTable->items[id].type == ITEM_TYPE_BOW && pItemTable->items[id].rarity == RARITY_COMMON) {
            bow = id;
            break;
        }
    ASSERT_NE(bow, ITEM_NULL);

    auto text = tapes.drawnTexts();
    game.goToInventory(0);
    game.pressGuiButton("CharacterWindow_Stats");
    game.tick();
    test.startTaping();
    game.tick();
    openStatTooltip(game, {300, 150});
    EXPECT_TRUE(drewText(text.back(), localization->str(LSTR_ATTACK_BONUS)));
    EXPECT_TRUE(drewText(text.back(), recoveryText(100)));
    game.releaseButton(BUTTON_RIGHT);
    game.tick();
    openStatTooltip(game, {300, 183});
    EXPECT_TRUE(drewText(text.back(), localization->str(LSTR_SHOOT_BONUS)));
    EXPECT_TRUE(drewText(text.back(), localization->str(LSTR_RECOVERY_TIME_NA)));
    game.releaseButton(BUTTON_RIGHT);
    game.tick();
    test.stopTaping();
    game.goToGame();

    ASSERT_TRUE(mm8::addItemById(&hero.inventory, bow, std::to_underlying(ITEM_IDENTIFIED)));
    ASSERT_NO_FATAL_FAILURE(mm8_recovery_test::equip(game, bow));
    game.goToInventory(0);
    game.pressGuiButton("CharacterWindow_Stats");
    game.tick();
    test.startTaping();
    game.tick();
    openStatTooltip(game, {300, 183});
    EXPECT_TRUE(drewText(text.back(), recoveryText(96)));
    game.releaseButton(BUTTON_RIGHT);
    game.tick();
}

static void checkNumericReputation(EngineController &game, TestController &test, CommonTapeRecorder &tapes, bool supportsNumber) {
    const bool previous = engine->config->gameplay.FixNumericReputation.value();
    ScopeGuard restore([&] { engine->config->gameplay.FixNumericReputation.setValue(previous); });
    auto text = tapes.drawnTexts();
    auto screen = tapes.screen();
    struct Row { int stored; const char *number; LstrId adjective; };
    const std::array rows = {Row{17, "(-17)", LSTR_REPUTATION_UNFRIENDLY}, Row{-23, "(23)", LSTR_REPUTATION_FRIENDLY},
        Row{0, "(0)", LSTR_REPUTATION_NEUTRAL}};
    for (bool fixed : {true, false}) {
        engine->config->gameplay.FixNumericReputation.setValue(fixed);
        for (const Row &row : rows) {
            SCOPED_TRACE(row.stored);
            currentLocationInfo().reputation = row.stored;
            test.startTaping();
            game.tick();
            game.pressAndReleaseKey(engine->config->keybindings.QuickReference.value());
            game.tick();
            ASSERT_EQ(screen.back(), SCREEN_QUICK_REFERENCE);
            const auto &frame = text.back();
            const auto line = std::ranges::find_if(frame, [](const DrawnText &part) {
                return part.text.starts_with(localization->str(LSTR_REPUTATION));
            });
            ASSERT_NE(line, frame.end());
            EXPECT_NE(line->text.find(localization->str(row.adjective)), std::string::npos);
            EXPECT_EQ(line->text.find(row.number) != std::string::npos, fixed && supportsNumber);
            test.stopTaping();
            game.goToGame();
        }
    }
}

GAME_TEST(MM8Round52GrayFacePlay, QuickReferenceShowsSignedNumericReputation) {
    // The reputation adjective hid both the exact value and the size of any change.
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    ASSERT_NO_FATAL_FAILURE(checkNumericReputation(game, test, tapes, true));
}

GAME_TEST(MM7GrayFacePlay, QuickReferenceShowsTheNativeReputationAdjective) {
    // MM7 Quick Reference should show the reputation adjective alone.
    game.startNewGame();
    ASSERT_NO_FATAL_FAILURE(checkNumericReputation(game, test, tapes, false));
}
