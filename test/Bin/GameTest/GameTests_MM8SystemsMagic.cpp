#include <array>
#include <string>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ItemEffectTestHelpers.h"
#include "MM8SystemsActionLedger.h"
#include "Engine/MM8/MM8ClassRules.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8Skills.h"
#include "GUI/UI/UIRest.h"

namespace systems_magic {
constexpr std::array<size_t, 5> order = {0, 49, 7, 12, 28};
struct Row { SpellId spell; Skill skill; PartyBuff buff; Attribute resistance; };
constexpr std::array rows = {
    Row{SPELL_FIRE_PROTECTION_FROM_FIRE, SKILL_FIRE, PARTY_BUFF_RESIST_FIRE, ATTRIBUTE_RESIST_FIRE},
    Row{SPELL_AIR_PROTECTION_FROM_AIR, SKILL_AIR, PARTY_BUFF_RESIST_AIR, ATTRIBUTE_RESIST_AIR},
    Row{SPELL_WATER_PROTECTION_FROM_WATER, SKILL_WATER, PARTY_BUFF_RESIST_WATER, ATTRIBUTE_RESIST_WATER},
    Row{SPELL_EARTH_PROTECTION_FROM_EARTH, SKILL_EARTH, PARTY_BUFF_RESIST_EARTH, ATTRIBUTE_RESIST_EARTH},
    Row{SPELL_MIND_PROTECTION_FROM_MIND, SKILL_MIND, PARTY_BUFF_RESIST_MIND, ATTRIBUTE_RESIST_MIND}
};
struct Buff {
    Time expiry;
    int power;
    Mastery mastery;
    int overlay;
    int caster;
    bool gm;
    bool operator==(const Buff &) const = default;
};
Buff state(PartyBuff key) {
    const auto &buff = pParty->pPartyBuffs[key];
    return {buff.expireTime, buff.power, buff.skillMastery, buff.overlayId, buff.caster, buff.isGM};
}
void prepare(const Row &row, int slot, int rank, Mastery mastery) {
    auto &body = pParty->pCharacters[slot];
    bool eligible = false;
    for (int clazz = 0; clazz < mm8::kClassCount; ++clazz) {
        if (mm8::classRules().masteryCaps[clazz][*mm8::nativeSkill(row.skill)] < std::to_underlying(mastery))
            continue;
        body.classType = *mm8::engineClass(clazz);
        body.mm8ClassForm.reset();
        eligible = true;
        break;
    }
    ASSERT_TRUE(eligible);
    body.setSkillValue(row.skill, CombinedSkillValue(rank, mastery));
    body.setSpellKnown(row.spell);
    body.uLevel = 40;
    body._stats[ATTRIBUTE_INTELLIGENCE] = 100;
    body._stats[ATTRIBUTE_PERSONALITY] = 100;
    body.mana = body.GetMaxMana();
    body.health = body.GetMaxHealth();
    body.conditions.resetAll();
}
void recover(EngineController &game, int slot) {
    game.goToGame();
    for (int frame = 0; frame < 1000 && pParty->pCharacters[slot].timeToRecovery > 0_ticks; ++frame)
        game.tick();
    ASSERT_EQ(pParty->pCharacters[slot].timeToRecovery, 0_ticks);
}
void expires(EngineController &game, Time deadline) {
    game.goToGame();
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_REST);
    for (int hour = 0; hour < 8 && pParty->GetPlayingTime() <= deadline; ++hour) {
        game.pressGuiButton("Rest_Wait1Hour");
        game.tick();
        for (int frame = 0; frame < 200 && remainingRestTime; ++frame)
            game.tick();
        ASSERT_EQ(remainingRestTime, 0_ticks);
    }
    ASSERT_GT(pParty->GetPlayingTime(), deadline);
    game.goToGame();
}
}  // namespace systems_magic

GAME_TEST(MM8SystemsMagic, FiveResistanceSchoolsScaleReplaceRefuseAndExpireThroughOneInitializedGame) {
    ASSERT_NO_FATAL_FAILURE(effect_test::create(game));
    const Character prototype = pParty->pCharacters[0];
    for (size_t roster : systems_magic::order)
        if (roster != 0)
            pParty->pCharacters.rosterAt(roster) = prototype;
    pParty->pCharacters.setActiveRosterIds(systems_magic::order);
    GameUI_LoadPlayerPortraitsAndVoices();
    ::testing::Test::RecordProperty("initialized_games", 1);
    int id = 201;
    for (const auto &row : systems_magic::rows) {
        SCOPED_TRACE(std::to_underlying(row.spell));
        pParty->pPartyBuffs[row.buff].Reset();
        for (Mastery mastery : {MASTERY_NOVICE, MASTERY_EXPERT, MASTERY_MASTER}) {
            SCOPED_TRACE(std::to_underlying(mastery));
            ASSERT_NO_FATAL_FAILURE(systems_magic::recover(game, 4));
            ASSERT_NO_FATAL_FAILURE(systems_magic::prepare(row, 4, 7, mastery));
            const int fee = pSpellDatas[row.spell].mana_per_skill[mastery];
            auto mana = tapes.custom([] { return pParty->pCharacters[4].mana; });
            auto power = tapes.custom([row] { return systems_magic::state(row.buff).power; });
            auto resistance = tapes.custom([row] { return pParty->pCharacters[4].GetActualResistance(row.resistance); });
            const int base = pParty->pCharacters[4].GetBaseResistance(row.resistance);
            const int funded = pParty->pCharacters[4].mana;
            const Time earliest = pParty->GetPlayingTime();
            test.startTaping();
            game.tick();
            game.castSpell(4, row.spell);
            game.tick();
            const auto buff = systems_magic::state(row.buff);
            EXPECT_EQ(mana.frontBack(), tape(funded, funded - fee));
            EXPECT_EQ(buff.power, 7 * std::to_underlying(mastery));
            EXPECT_EQ(power.back(), 7 * std::to_underlying(mastery));
            EXPECT_EQ(resistance.back(), base + 7 * std::to_underlying(mastery));
            EXPECT_EQ(buff.mastery, mastery);
            EXPECT_EQ(buff.overlay, 29);
            EXPECT_EQ(buff.caster, -1);
            EXPECT_FALSE(buff.gm);
            EXPECT_GE(buff.expiry, earliest + Duration::fromHours(7));
            EXPECT_LE(buff.expiry, pParty->GetPlayingTime() + Duration::fromHours(7));
            EXPECT_GT(pParty->pCharacters[4].timeToRecovery, 0_ticks);
            test.stopTaping();
            systemsAction(id++, fmt::format("resistance spell{} paid mastery{} rank7 actual resistance consumer", std::to_underlying(row.spell), std::to_underlying(mastery)));
        }
        ASSERT_NO_FATAL_FAILURE(systems_magic::recover(game, 1));
        ASSERT_NO_FATAL_FAILURE(systems_magic::prepare(row, 1, 1, MASTERY_NOVICE));
        const auto original = systems_magic::state(row.buff);
        const int funded = pParty->pCharacters[1].mana;
        auto state = tapes.custom([row] { return systems_magic::state(row.buff); });
        auto mana = tapes.custom([] { return pParty->pCharacters[1].mana; });
        test.startTaping();
        game.tick();
        game.castSpell(1, row.spell);
        game.tick();
        EXPECT_EQ(state, tape(original));
        EXPECT_EQ(mana.frontBack(), tape(funded, funded - pSpellDatas[row.spell].mana_per_skill[MASTERY_NOVICE]));
        EXPECT_GT(pParty->pCharacters[1].timeToRecovery, 0_ticks);
        test.stopTaping();
        systemsAction(id++, fmt::format("resistance spell{} paid weaker second-owner recast preserves original payload and source", std::to_underlying(row.spell)));
        auto power = tapes.custom([row] { return systems_magic::state(row.buff).power; });
        auto actual = tapes.custom([row] { return pParty->pCharacters[4].GetActualResistance(row.resistance); });
        const int base = pParty->pCharacters[4].GetBaseResistance(row.resistance);
        test.startTaping();
        game.tick();
        ASSERT_NO_FATAL_FAILURE(systems_magic::expires(game, original.expiry));
        EXPECT_EQ(power.frontBack(), tape(21, 0));
        EXPECT_EQ(actual.frontBack(), tape(base + 21, base));
        EXPECT_FALSE(pParty->pPartyBuffs[row.buff].Active());
        test.stopTaping();
        systemsAction(id++, fmt::format("resistance spell{} actual wait expires protection and derived resistance", std::to_underlying(row.spell)));
    }
    EXPECT_EQ(id, 226);
}
