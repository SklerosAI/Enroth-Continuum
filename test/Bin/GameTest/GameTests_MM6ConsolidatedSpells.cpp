#include <array>
#include <cctype>
#include <string>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/MM6/MM6PlayerSpell.h"
#include "Engine/Party.h"
#include "Engine/Spells/MM6SpellRules.h"
#include "Engine/Spells/SpellEnumFunctions.h"
#include "Engine/Spells/Spells.h"
#include "Engine/mm7_data.h"

#include "MM6SideQuests.h"

static constexpr int kCaster = 2;

struct BuffCast {
    SpellId spell;
    PartyBuff buff;
    int power;
    const char *icon;
};

static constexpr std::array<BuffCast, 7> kBuffs = {{
    {static_cast<SpellId>(1), PARTY_BUFF_TORCHLIGHT, 3, ""},
    {static_cast<SpellId>(12), PARTY_BUFF_WIZARD_EYE, 0, "wizeye"},
    {static_cast<SpellId>(3), PARTY_BUFF_RESIST_FIRE, 8, "i2_fire"},
    {static_cast<SpellId>(14), PARTY_BUFF_RESIST_AIR, 8, "i3_ltng"},
    {static_cast<SpellId>(25), PARTY_BUFF_RESIST_WATER, 8, "i4_cold"},
    {mm6::SPELL_PROTECTION_FROM_MAGIC, PARTY_BUFF_PROTECTION_FROM_MAGIC, 8, "i6_magc"},
    {static_cast<SpellId>(69), PARTY_BUFF_RESIST_BODY, 8, "i5_pois"},
}};

static void castFromSpellbook(EngineController &game, SpellId spell) {
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_3);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_C);
    game.tick();
    game.pressGuiButton(fmt::format("SpellBook_School{}", std::to_underlying(magicSchoolForSpell(spell))));
    game.tick();
    const std::string button = fmt::format("SpellBook_Spell{}", spellIndexInMagicSchool(spell));
    game.pressGuiButton(button);
    game.tick();
    game.pressGuiButton(button);
    game.tick(2);
}

static std::string iconName(const DrawnQuad &quad) {
    std::string name = quad.texture;
    while (!name.empty() && std::isdigit(static_cast<unsigned char>(name.back())))
        name.pop_back();
    return name;
}

GAME_TEST(MM6ConsolidatedSpells, SevenPartyBuffsShareOneSession) {
    // MM6 Torch Light, Wizard Eye and the protection spells were turned down as not available, and MM6 Protection from
    // Magic has the ID of MM7 Protection from Earth. No spell points, recovery or effects are reset between casts.
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);
    startMM6SideQuestGame(game);
    Character &caster = pParty->pCharacters[kCaster];
    for (const BuffCast &cast : kBuffs) {
        caster.pActiveSkills[skillForSpell(cast.spell)] = CombinedSkillValue(4, MASTERY_EXPERT);
        caster.bHaveSpell[cast.spell] = true;
        ASSERT_FALSE(pParty->pPartyBuffs[cast.buff].Active());
    }
    caster.mana = 100;
    ASSERT_EQ(caster.timeToRecovery, 0_ticks);
    auto mpTape = charTapes.mp(kCaster);
    auto recoveringTape = charTapes.isRecovering(kCaster);
    auto hpTape = charTapes.hps();
    auto goldTape = tapes.gold();
    auto foodTape = tapes.food();
    auto itemTape = tapes.totalItemCount();
    auto mapTape = tapes.map();
    auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto learnedTape = tapes.custom([&caster] {
        std::vector<bool> learned;
        for (SpellId spell : allRegularSpells())
            learned.push_back(caster.bHaveSpell[spell]);
        return learned;
    });
    auto quadsTape = tapes.hudQuads();
    std::vector<TestTape<Duration>> durations;
    for (const BuffCast &cast : kBuffs) {
        durations.push_back(tapes.custom([buff = cast.buff, frameStart = Time()]() mutable {
            const SpellBuff &effect = pParty->pPartyBuffs[buff];
            const Duration duration = effect.Active() ? effect.expireTime - frameStart : Duration();
            frameStart = pParty->GetPlayingTime();
            return duration;
        }));
    }
    std::array<Time, kBuffs.size()> expiration;
    int spentMana = 0;
    test.startTaping();
    game.tick();

    for (std::size_t i = 0; i < kBuffs.size(); ++i) {
        const BuffCast &cast = kBuffs[i];
        SCOPED_TRACE(fmt::format("cast={} spell={}", i, std::to_underlying(cast.spell)));
        const mm6::SpellManaRecovery rule = mm6::spellManaRecovery(cast.spell, MASTERY_EXPERT);
        castFromSpellbook(game, cast.spell);

        spentMana += rule.mana;
        ASSERT_EQ(mpTape.back(), 100 - spentMana);
        ASSERT_TRUE(pParty->pPartyBuffs[cast.buff].Active());
        EXPECT_EQ(durations[i].max(), Duration::fromHours(4));
        ASSERT_GT(caster.timeToRecovery, 0_ticks);
        EXPECT_LE(caster.timeToRecovery, Duration::fromTicks(rule.recoveryTicks) * debug_combat_recovery_mul * flt_debugrecmod3);
        for (int frame = 0; frame < 100 && caster.timeToRecovery > 0_ticks; ++frame)
            game.tick();
        ASSERT_EQ(caster.timeToRecovery, 0_ticks);
        EXPECT_EQ(recoveringTape.size(), 1 + 2 * (i + 1));
        expiration[i] = pParty->pPartyBuffs[cast.buff].expireTime;

        const auto icons = quadsTape.back().map(iconName);
        for (std::size_t prior = 0; prior <= i; ++prior) {
            const SpellBuff &effect = pParty->pPartyBuffs[kBuffs[prior].buff];
            EXPECT_TRUE(effect.Active());
            EXPECT_EQ(effect.power, kBuffs[prior].power);
            EXPECT_EQ(effect.skillMastery, MASTERY_EXPERT);
            EXPECT_EQ(effect.expireTime, expiration[prior]);
            EXPECT_GT(effect.expireTime, pParty->GetPlayingTime());
            if (kBuffs[prior].icon[0] != '\0')
                EXPECT_CONTAINS(icons, std::string(kBuffs[prior].icon));
        }
        for (std::size_t next = i + 1; next < kBuffs.size(); ++next)
            EXPECT_FALSE(pParty->pPartyBuffs[kBuffs[next].buff].Active());
        EXPECT_EQ(mpTape.back(), 100 - spentMana);
        EXPECT_EQ(hpTape.size(), 1);
        EXPECT_EQ(goldTape.size(), 1);
        EXPECT_EQ(foodTape.size(), 1);
        EXPECT_EQ(itemTape.size(), 1);
        EXPECT_EQ(mapTape.size(), 1);
        EXPECT_EQ(learnedTape.size(), 1);
        EXPECT_EQ(heldTape, tape(ITEM_NULL));
    }
    EXPECT_EQ(mpTape.size(), kBuffs.size() + 1);
    EXPECT_EQ(recoveringTape.back(), false);
}
