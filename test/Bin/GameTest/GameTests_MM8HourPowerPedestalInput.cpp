#include <algorithm>
#include <array>
#include <cstdint>
#include <tuple>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8HourOfPowerTestHelpers.h"
#include "MM8EnvironmentTestHelpers.h"

#include "Application/GameConfig.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/mm7_data.h"
#include "Engine/Timer.h"
#include "Engine/Evt/EvtEnums.h"
#include "Engine/Evt/EvtInstruction.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Evt/MM8EvtRules.h"
#include "Engine/MM8/MM8ClassRules.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8MasteryTraining.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Party.h"
#include "Engine/Random/Random.h"
#include "Engine/Spells/SpellBuff.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/UI/UIRest.h"

#include "Utility/ScopeGuard.h"

// GF-K1 (Hour of Power's Haste part) and GF-H1 (Heroism pedestal cast Haste) consumer probes. Each case initializes
// one game, acts only through the actual spellbook, rest dialog and world click, and reads effects passively.
// Existing payload/metadata proof stays in MM8HourOfPower, MM8HourOfPowerProfile and MM8StrongerBuffs; these cases
// add the Haste consumer, lifecycle and cross-source outcomes, and the authored Heroism event consumer.
namespace hour_power_pedestal_test {

using Fields = std::tuple<int64_t, int, Mastery, int, int, bool>;

Fields fields(PartyBuff key) {
    const SpellBuff &buff = pParty->pPartyBuffs[key];
    return {buff.expireTime.ticks(), buff.power, buff.skillMastery, buff.overlayId, buff.caster, buff.isGM};
}

// Independent expected rules, not read from the producer under test.
// Fire Haste, Expert: one hour plus one minute per rank (MM8FireAirBuffConsumers' retained original branch formula).
Duration expertFireHasteDuration(int rank) {
    return Duration::fromMinutes(60 + rank);
}

// Independent event producer, not the player spellbook: official bare1.1 code at0x446B74..0x446BC4 uses
// (rank+12)*300seconds for Novice/Expert, (rank+4)*900 for Master, (rank+1)*3600 for Grandmaster,
// and rank+5 power. The separate GF0x446BBA changes only destination buff8(Haste) to9(Heroism).
Duration heroismEventDuration(Mastery mastery, int rank) {
    if (mastery == MASTERY_GRANDMASTER)
        return Duration::fromHours(rank + 1);
    return Duration::fromMinutes(mastery == MASTERY_MASTER ? (rank + 4) * 15 : (rank + 12) * 5);
}

void readyFireHasteSource(Character &body) {
    // Declared source fixture: a native class whose training cap admits Expert Fire, a declared rank and the learned
    // spell. Acquisition of those belongs to the class/guild owners. The effect is still selected and paid in the book.
    for (int native = 0; native < mm8::kClassCount; ++native) {
        if (mm8::masteryTrainingRules().caps[native][*mm8::nativeSkill(SKILL_FIRE)] >= std::to_underlying(MASTERY_EXPERT)) {
            body.classType = *mm8::engineClass(native);
            body.mm8ClassForm.reset();
            break;
        }
    }
    ASSERT_GE(body.maxSkillMastery(SKILL_FIRE), MASTERY_EXPERT);
    body.setSkillValue(SKILL_FIRE, CombinedSkillValue(1, MASTERY_EXPERT));
    body.setSpellKnown(SPELL_FIRE_HASTE, true);
    body.timeToRecovery = 0_ticks;
}

void waitPast(EngineController &game, Time deadline) {
    // Ordinary rest-dialog waiting in five-minute steps. Until the deadline Haste must stay in force and nobody may be
    // weak, so the later weakness can only come from Haste's own expiry.
    const bool noActors = engine->config->debug.NoActors.value();
    MM_AT_SCOPE_EXIT(engine->config->debug.NoActors.setValue(noActors));
    engine->config->debug.NoActors.setValue(true); // Declared random-encounter suppression during the wait.
    game.goToGame();
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_REST);
    for (int step = 0; step < 48 && pParty->GetPlayingTime() <= deadline; ++step) {
        game.pressGuiButton("Rest_Wait5Minutes");
        game.tick();
        for (int frame = 0; frame < 200 && remainingRestTime; ++frame)
            game.tick();
        ASSERT_EQ(remainingRestTime, 0_ticks);
        if (pParty->GetPlayingTime() < deadline) {
            EXPECT_TRUE(pParty->pPartyBuffs[PARTY_BUFF_HASTE].Active());
            for (const Character &body : pParty->pCharacters)
                EXPECT_FALSE(body.conditions.has(CONDITION_WEAK));
        }
    }
    ASSERT_GT(pParty->GetPlayingTime(), deadline);
    game.goToGame();
    game.tick(2);
}

struct AuthoredHeroism {
    int eventId = 0;
    int decorationRow = 0;
    Mastery mastery = MASTERY_NONE;
    int level = 0;
};

std::vector<AuthoredHeroism> authoredHeroismEvents() {
    // The tracked MM8 decoration rule binds rows 205..216 one to one to global events 531..542 (MM8EvtRules_ut), and
    // no authored ChangeEvent retargets those events. Only the authored global program decides which of them casts
    // Heroism; no event, row or map identity is supplied here.
    const int heroism = mm8::nativeSpellNumber(SPELL_SPIRIT_HEROISM).value();
    std::vector<AuthoredHeroism> result;
    for (int row = 205; row <= 216; ++row) {
        const int eventId = mm8DecorationGlobalEvent(static_cast<DecorationId>(row), *grng);
        EXPECT_EQ(eventId, row - 205 + 531);
        if (!engine->_globalEventMap.hasEvent(eventId))
            continue;
        for (const EvtInstruction &ir : engine->_globalEventMap.function(eventId))
            if (ir.opcode == EVENT_CastSpell && std::to_underlying(ir.data.spell_descr.spell_id) == heroism)
                result.push_back({eventId, row, ir.data.spell_descr.spell_mastery, static_cast<int>(ir.data.spell_descr.spell_level)});
    }
    return result;
}

} // namespace hour_power_pedestal_test

GAME_TEST(MM8HourPowerPedestalInput, HourOfPowerHasteRecoveryCrossSourceRefusalExpiryWeaknessAndWeakRecastThroughActualInput) {
    namespace hp = hour_power_pedestal_test;
    namespace hop = hour_of_power_test;
    // Declared fixtures: the existing native-compatible Priest of Light bodies 7/28/49 occupying slots 0..2 with an
    // inactive weak protagonist (hop::prepare), a Fire Haste source on occupied2, and removed map actors so the
    // ordinary rest dialog is admitted. Every effect below comes from actual book, rest and time input.
    ASSERT_NO_FATAL_FAILURE(hop::prepare(game));
    ASSERT_NO_FATAL_FAILURE(hp::readyFireHasteSource(pParty->pCharacters[2]));
    for (auto &actor : pActors)
        actor.aiState = Removed;
    ASSERT_EQ(pParty->pCharacters.size(), 3u);
    ASSERT_FALSE(pParty->pPartyBuffs[PARTY_BUFF_HASTE].Active());
    const Duration minimum = Duration::fromTicks(engine->config->gameplay.MinRecoveryMelee.value());
    std::array<Duration, 3> ordinary;
    for (size_t slot = 0; slot < ordinary.size(); ++slot) {
        ordinary[slot] = pParty->pCharacters[slot].GetAttackRecoveryTime(false);
        ASSERT_GE(ordinary[slot], minimum + 25_ticks); // The 25-tick Haste reduction stays above the melee floor.
        ASSERT_FALSE(pParty->pCharacters[slot].conditions.has(CONDITION_WEAK));
    }

    // One passive observer registration spans every actual action in this one initialized game. The independent
    // oracle is the native25tick Haste decrement scaled by the ordinary action multipliers, never the recovery getter.
    auto recovery = charTapes.custom(0, [](const Character &body) { return body.timeToRecovery; });
    auto actualMeleeDebit = [&](Duration *debit) {
        game.goToGame();
        pParty->pCharacters[0].timeToRecovery = 0_ticks; // Declared ready action after paid spells, not elapsed recovery.
        pParty->setActiveCharacterIndex(0); // Declared action owner; the A key still performs the real dispatch.
        ASSERT_TRUE(pParty->pCharacters[0].CanAct());
        const size_t offset = recovery.size();
        test.startTaping();
        game.tick(); // Seed the tape with one ordinary no-action frame.
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick(2);
        test.stopTaping();
        const std::vector<Duration> row(recovery.begin() + offset, recovery.end());
        ASSERT_FALSE(row.empty());
        *debit = *std::max_element(row.begin(), row.end());
        EXPECT_GT(*debit, 0_ticks);
    };
    Duration baselineDebit = 0_ticks;
    ASSERT_NO_FATAL_FAILURE(actualMeleeDebit(&baselineDebit));
    const Duration hasteDebitReduction = 25_ticks * debug_combat_recovery_mul * flt_debugrecmod3;

    // 1. Actual Master rank-3 Hour of Power from occupied1 (retained28). Its Haste part is applied and consumed.
    const auto first = hop::castInput(game, 1, 3, MASTERY_MASTER);
    const SpellBuff &haste = pParty->pPartyBuffs[PARTY_BUFF_HASTE];
    ASSERT_TRUE(haste.Active());
    EXPECT_GE(haste.expireTime, first.earliest + hop::hasteDuration(MASTERY_MASTER, 3));
    EXPECT_LE(haste.expireTime, first.latest + hop::hasteDuration(MASTERY_MASTER, 3));
    EXPECT_EQ(haste.power, 8);
    EXPECT_EQ(haste.skillMastery, MASTERY_MASTER);
    EXPECT_EQ(haste.overlayId, 29);
    for (size_t slot = 0; slot < ordinary.size(); ++slot)
        EXPECT_EQ(pParty->pCharacters[slot].GetAttackRecoveryTime(false), ordinary[slot] - 25_ticks) << slot;
    Duration hastedDebit = 0_ticks;
    ASSERT_NO_FATAL_FAILURE(actualMeleeDebit(&hastedDebit));
    const Duration debitTolerance = gameTimer->dt() * 2; // One frame of sampling skew on each of the two debits.
    ASSERT_GT(hasteDebitReduction, debitTolerance * 2); // An unchanged debit cannot fit this comparison window.
    EXPECT_GE(hastedDebit, baselineDebit - hasteDebitReduction - debitTolerance);
    EXPECT_LE(hastedDebit, baselineDebit - hasteDebitReduction + debitTolerance);
    EXPECT_LT(hastedDebit, baselineDebit);
    const Time hasteEnd = haste.expireTime;
    const auto composite = hop::live(*pParty);
    // Declared ordering prerequisite: at rank 3 the other four effects outlive Haste, so Haste-only outcomes below
    // can't be masked by composite fields expiring together.
    for (size_t index = 1; index < composite.party.size(); ++index)
        ASSERT_GT(Time::fromTicks(composite.party[index].expireTimeTicks), hasteEnd + Duration::fromMinutes(30)) << index;

    // 2. Actual Expert rank-1 Fire Haste from occupied2: shorter and not stronger, so it is paid but leaves the
    //    composite-produced Haste payload and source overlay intact in the selected runtime mode.
    {
        Character &fire = pParty->pCharacters[2];
        const auto before = hp::fields(PARTY_BUFF_HASTE);
        const int mana = fire.mana;
        const int fee = pSpellDatas[SPELL_FIRE_HASTE].mana_per_skill[MASTERY_EXPERT];
        ASSERT_GE(mana, fee);
        ASSERT_EQ(fire.timeToRecovery, 0_ticks);
        game.castSpell(2, SPELL_FIRE_HASTE); // Actual book school, selection and confirmation.
        game.tick(2);
        ASSERT_LT(pParty->GetPlayingTime() + hp::expertFireHasteDuration(1), hasteEnd);
        EXPECT_EQ(current_screen_type, SCREEN_GAME);
        EXPECT_EQ(fire.mana, mana - fee);
        EXPECT_GT(fire.timeToRecovery, 0_ticks);
        EXPECT_EQ(hp::fields(PARTY_BUFF_HASTE), before);
        for (size_t slot = 0; slot < ordinary.size(); ++slot)
            EXPECT_EQ(pParty->pCharacters[slot].GetAttackRecoveryTime(false), ordinary[slot] - 25_ticks) << slot;
    }

    // 3. Ordinary waiting past Haste's own deadline. Haste alone ends: every occupied member becomes weak, the
    //    recovery reduction disappears, and the four longer composite effects keep their exact payloads.
    ASSERT_NO_FATAL_FAILURE(hp::waitPast(game, hasteEnd));
    EXPECT_FALSE(haste.Active());
    EXPECT_EQ(haste.power, 0);
    EXPECT_EQ(haste.overlayId, 0);
    const auto afterExpiry = hop::live(*pParty);
    for (size_t index = 1; index < composite.party.size(); ++index) {
        EXPECT_GT(Time::fromTicks(afterExpiry.party[index].expireTimeTicks), pParty->GetPlayingTime()) << index;
        EXPECT_EQ(afterExpiry.party[index], composite.party[index]) << index;
    }
    EXPECT_EQ(afterExpiry.bless, composite.bless);
    for (size_t slot = 0; slot < ordinary.size(); ++slot) {
        EXPECT_TRUE(pParty->pCharacters[slot].conditions.has(CONDITION_WEAK)) << slot;
        EXPECT_EQ(pParty->pCharacters[slot].GetAttackRecoveryTime(false), ordinary[slot]) << slot;
    }

    Duration expiredDebit = 0_ticks;
    ASSERT_NO_FATAL_FAILURE(actualMeleeDebit(&expiredDebit));
    EXPECT_GE(expiredDebit, baselineDebit - debitTolerance);
    EXPECT_LE(expiredDebit, baselineDebit + debitTolerance);

    // 4. Actual recast from occupied0 (retained7) while the expiry weakness remains: the existing composite rule
    //    applies the other four with the new source and suppresses the whole Haste write, so no reduction returns.
    ASSERT_NO_FATAL_FAILURE(hop::cast(game, 0, 3, MASTERY_MASTER, true));
    EXPECT_FALSE(haste.Active());
    EXPECT_EQ(pParty->pPartyBuffs[PARTY_BUFF_HEROISM].overlayId, 8);
    for (size_t slot = 0; slot < ordinary.size(); ++slot) {
        EXPECT_TRUE(pParty->pCharacters[slot].conditions.has(CONDITION_WEAK)) << slot;
        EXPECT_EQ(pParty->pCharacters[slot].GetAttackRecoveryTime(false), ordinary[slot]) << slot;
    }
    Duration weakRecastDebit = 0_ticks;
    ASSERT_NO_FATAL_FAILURE(actualMeleeDebit(&weakRecastDebit));
    EXPECT_GE(weakRecastDebit, baselineDebit - debitTolerance);
    EXPECT_LE(weakRecastDebit, baselineDebit + debitTolerance);
    testing::Test::RecordProperty("new_game_initializations", 1);
    testing::Test::RecordProperty("actual_A_key_melee_debits", 4);
    testing::Test::RecordProperty("recovery_oracle", "baseline_vs_literal25tick_Haste_delta_not_GetAttackRecoveryTime");
}

GAME_TEST(MM8HourPowerPedestalInput, AuthoredHeroismPedestalClickWritesHeroismAndNeverHaste) {
    namespace hp = hour_power_pedestal_test;
    // Declared fixture: original outdoor placement is row211 on out07. No authored geometry is injected;
    // the loaded original map must still contain exactly that visible global decoration and accept a real click.
    const bool oldDamage = engine->config->debug.NoDamage.value();
    MM_AT_SCOPE_EXIT(engine->config->debug.NoDamage.setValue(oldDamage));
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    engine->config->debug.NoDamage.setValue(true);
    const std::vector<hp::AuthoredHeroism> authored = hp::authoredHeroismEvents();
    ASSERT_EQ(authored.size(), 1u) << "Declared original global-provider prerequisite: one Heroism pedestal program";
    const hp::AuthoredHeroism pedestal = authored.front();
    ASSERT_EQ(pedestal.eventId, 537);
    ASSERT_EQ(pedestal.decorationRow, 211);
    ASSERT_EQ(pedestal.mastery, MASTERY_GRANDMASTER); // Raw byte 3: the script Mastery field stores mastery - 1.
    ASSERT_EQ(pedestal.level, 5);
    const MapId map = pMapTable->GetMapInfo("out07.odm");
    ASSERT_NE(map, MAP_INVALID);
    game.teleportTo(map, Vec3f(0, 0, 1000), 0); // Spatial prerequisite, not campaign/route credit.
    game.goToGame();
    for (auto &actor : pActors)
        actor.aiState = Removed; // Declared encounter isolation after complete original map load.
    ASSERT_EQ(engine->_currentLoadedMapId, map);
    int decoration = -1;
    int matchingPlacements = 0;
    for (size_t i = 0; i < pLevelDecorations.size(); ++i) {
        const LevelDecoration &level = pLevelDecorations[i];
        if (std::to_underlying(level.uDecorationDescID) == pedestal.decorationRow &&
            !(level.uFlags & LEVEL_DECORATION_INVISIBLE)) {
            decoration = static_cast<int>(i);
            ++matchingPlacements;
        }
    }
    ASSERT_EQ(matchingPlacements, 1) << "Declared original outdoor placement prerequisite";
    ASSERT_NE(decoration, -1);
    ASSERT_EQ(decorationEvent(decoration), pedestal.eventId);

    Character &hero = pParty->pCharacters[0];
    hero.timeToRecovery = 0_ticks; // Declared ready actor after the search; not an observed outcome.
    ASSERT_FALSE(pParty->pPartyBuffs[PARTY_BUFF_HEROISM].Active());
    ASSERT_FALSE(pParty->pPartyBuffs[PARTY_BUFF_HASTE].Active());
    const auto hasteBefore = hp::fields(PARTY_BUFF_HASTE);
    const int meleeBonus = hero.GetMagicalBonus(ATTRIBUTE_MELEE_DMG_BONUS);
    const Duration recovery = hero.GetAttackRecoveryTime(false);
    const auto weakBefore = hero.conditions.has(CONDITION_WEAK);

    // Observers registered once for the single click.
    auto hasteTape = tapes.custom([] { return pParty->pPartyBuffs[PARTY_BUFF_HASTE].Active(); });
    auto heroismTape = tapes.custom([] { return static_cast<int>(pParty->pPartyBuffs[PARTY_BUFF_HEROISM].power); });
    test.startTaping();
    game.tick();
    const Time earliest = pParty->GetPlayingTime();
    clickDecoration(game, decoration);
    const Time latest = pParty->GetPlayingTime();
    test.stopTaping();

    const SpellBuff &heroism = pParty->pPartyBuffs[PARTY_BUFF_HEROISM];
    const int power = pedestal.level + 5;
    EXPECT_EQ(hasteTape, tape(false)); // No sampled frame publishes the wrong Haste effect.
    EXPECT_EQ(hp::fields(PARTY_BUFF_HASTE), hasteBefore);
    EXPECT_EQ(heroismTape, tape(0, power));
    ASSERT_TRUE(heroism.Active());
    EXPECT_EQ(heroism.skillMastery, pedestal.mastery);
    EXPECT_GE(heroism.expireTime, earliest + hp::heroismEventDuration(pedestal.mastery, pedestal.level));
    EXPECT_LE(heroism.expireTime, latest + hp::heroismEventDuration(pedestal.mastery, pedestal.level));
    EXPECT_EQ(hero.GetMagicalBonus(ATTRIBUTE_MELEE_DMG_BONUS), meleeBonus + power); // Heroism's own consumer.
    EXPECT_EQ(hero.GetAttackRecoveryTime(false), recovery); // Haste's consumer stays disengaged.
    EXPECT_EQ(hero.conditions.has(CONDITION_WEAK), weakBefore);
    EXPECT_EQ(decorationEvent(decoration), pedestal.eventId);
    testing::Test::RecordProperty("new_game_initializations", 1);
    testing::Test::RecordProperty("actual_authored_Heroism_pedestal_clicks", 1);
    testing::Test::RecordProperty("provider_scope", "declared_original_global_event537_row211_outdoor_placement");
}
