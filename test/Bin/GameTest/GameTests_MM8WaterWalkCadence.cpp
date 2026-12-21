#include <cstdint>

#include "Testing/Game/GameTest.h"
#include "MM8FortuneTestHelpers.h"
#include "MM8ItemEffectTestHelpers.h"
#include "MM8OreTestHelpers.h"

#include "Engine/Graphics/Outdoor.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/Timer.h"
#include "Utility/ScopeGuard.h"
#include "Utility/Exception.h"

namespace water_cadence {
Vec3f openWater() {
    // Accepted original deep-water geometry, not a supplied surface or a manually asserted standing-water flag.
    for (int y = 1; y < 127; ++y) {
        for (int x = 1; x < 127; ++x) {
            bool open = true;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx)
                    open = open && pOutdoor->pTerrain.isWaterByGrid(Pointi(x + dx, y + dy));
            if (open) {
                const Vec2i corner = gridToWorld(Pointi(x, y));
                const Vec3f position(corner.x + 256, corner.y - 256, 0);
                return {position.x, position.y, pOutdoor->pTerrain.heightByPos(position)};
            }
        }
    }
    throw Exception("No original open-water footprint for the cadence fixture");
}
} // namespace water_cadence

GAME_TEST(MM8WaterWalkCadence, ActualBookAndWaterPhysicsDebitEveryTwentyMinutesOnlyWithFixAcrossNaturalClockBoundaries) {
    ASSERT_TRUE(engine->config->gameplay.FixWaterWalkManaDrain.value());
    const bool oldFix = engine->config->gameplay.FixWaterWalkManaDrain.value();
    const bool oldActors = engine->config->debug.NoActors.value();
    const bool oldDamage = engine->config->debug.NoDamage.value();
    const bool oldMagic = engine->config->debug.AllMagic.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixWaterWalkManaDrain.setValue(oldFix);
        engine->config->debug.NoActors.setValue(oldActors); engine->config->debug.NoDamage.setValue(oldDamage);
        engine->config->debug.AllMagic.setValue(oldMagic));
    engine->config->debug.NoActors.setValue(false);
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game, CLASS_MM8_NECROMANCER));
    for (Actor &actor : pActors)
        actor.aiState = Removed; // Declared encounter isolation, not an acquired cleared island.
    engine->config->debug.NoActors.setValue(true);
    engine->config->debug.NoDamage.setValue(true);
    engine->config->debug.AllMagic.setValue(false);
    const Vec3f land = pParty->pos;
    const Vec3f water = water_cadence::openWater();
    auto &hero = pParty->pCharacters[0];
    hero.classType = CLASS_MM8_LICH; // Declared legal Water GM progression fixture, not quest credit.
    hero.inventory.clear();
    hero.setSkillValue(SKILL_REGENERATION, CombinedSkillValue::none());
    hero.pCharacterBuffs.fill(SpellBuff{});
    hero.mm8CharacterBuffs.fill(SpellBuff{});
    hero.setSpellKnown(SPELL_WATER_WATER_WALK, true);
    int rows = 0;
    for (bool fixed : {false, true}) {
        engine->config->gameplay.FixWaterWalkManaDrain.setValue(fixed);
        for (int state : {0, 1, 2}) { // Master on water, Master on land, GM on water.
            SCOPED_TRACE(fmt::format("fixed{} source-state{}", fixed, state));
            game.goToGame();
            pParty->pPartyBuffs.fill(SpellBuff{});
            game.teleportTo(engine->_currentLoadedMapId, land, 0);
            hero.conditions.resetAll();
            hero.health = hero.GetMaxHealth();
            hero.mana = hero.GetMaxMana();
            hero.timeToRecovery = 0_ticks;
            hero.setSkillValue(SKILL_WATER, CombinedSkillValue(10, state == 2 ? MASTERY_GRANDMASTER : MASTERY_MASTER));
            game.castSpell(0, SPELL_WATER_WATER_WALK); // Ordinary native spellbook select and confirm.
            game.tick(); // Confirm queues the cast. Let the ordinary consumer apply it on the next frame.
            ASSERT_TRUE(pParty->WaterWalkActive());
            ASSERT_EQ(pParty->pPartyBuffs[PARTY_BUFF_WATER_WALK].isGM, state == 2);
            game.teleportTo(engine->_currentLoadedMapId, state == 1 ? land : water + Vec3f(0, 0, 1), 0);
            game.tick(4); // Ordinary collision, not a fixture assignment to STANDING_ON_WATER.
            ASSERT_EQ(static_cast<bool>(pParty->uFlags & PARTY_FLAG_STANDING_ON_WATER), state != 1);
            const int64_t period = Duration::fromMinutes(fixed ? 20 : 5).ticks();
            // Avoid sampling exactly on a debit edge. No clock field is replaced during setup or observation.
            for (int frame = 0; frame < 4 && pParty->GetPlayingTime().ticks() % period == 0; ++frame)
                game.tick();
            const Time start = pParty->GetPlayingTime();
            const Time finish = start + Duration::fromMinutes(20);
            int64_t nextBoundary = (start.ticks() / period + 1) * period;
            const int mana = hero.mana;
            ASSERT_GE(mana, 8); // No insufficient-mana clamp can hide the four native debits.
            const int health = hero.health;
            const auto owned = ore_test::ownedItems(*pParty);
            int expectedDebits = 0;
            int frames = 0;
            for (; frames < 60000 && pParty->GetPlayingTime() < finish; ++frames) {
                game.tick(); // Advance the real game loop across every elapsed scheduler boundary.
                const int64_t now = pParty->GetPlayingTime().ticks();
                while (now > nextBoundary) { // Native scheduler accounts for the half-open [old,new) interval.
                    ++expectedDebits;
                    nextBoundary += period;
                }
                EXPECT_EQ(hero.mana, mana - (state == 0 ? expectedDebits : 0));
                ASSERT_TRUE(pParty->WaterWalkActive());
                ASSERT_EQ(static_cast<bool>(pParty->uFlags & PARTY_FLAG_STANDING_ON_WATER), state != 1);
            }
            ASSERT_GE(pParty->GetPlayingTime(), finish);
            EXPECT_GE(expectedDebits, fixed ? 1 : 4);
            EXPECT_LE(expectedDebits, fixed ? 2 : 5); // At most one ordinary frame can cross the far boundary.
            EXPECT_EQ(hero.health, health);
            EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
            ++rows;
        }
    }
    EXPECT_EQ(rows, 6);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_water_cadence_clock_journeys", rows);
}
