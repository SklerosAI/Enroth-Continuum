#pragma once
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Snapshots/MM8SaveEnvelope.h"

#include <array>
#include <memory>
#include <vector>

#include "MM8ProfileTestHelpers.h"
#include "Engine/MM8/MM8CharacterClass.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/Snapshots/MM8CharacterBuffs.h"
#include "Engine/Snapshots/MM8PartyBuffs.h"
#include "Engine/Snapshots/MM8PartyRecord.h"
#include "Engine/Snapshots/MM8StagedSession.h"
#include "Engine/Spells/Spells.h"
#include "GUI/UI/UIGame.h"

namespace hour_of_power_test {
inline constexpr auto spell = SPELL_LIGHT_HOUR_OF_POWER;
inline constexpr std::array<PartyBuff, 4> partyKeys = {PARTY_BUFF_HASTE, PARTY_BUFF_HEROISM, PARTY_BUFF_SHIELD, PARTY_BUFF_STONE_SKIN};
inline constexpr std::array<int, 4> nativeKeys = {8, 9, 14, 15};
inline constexpr int blessKey = 1;
inline constexpr std::array<size_t, 3> actors = {7, 28, 49};

struct Receipt {
    std::array<MM8PartyBuff, 4> party;
    std::vector<MM8CharacterBuff> bless; // All retained native bodies, not just occupied positions.
    bool operator==(const Receipt &) const = default;
};

inline Receipt live(const Party &party) {
    Receipt result;
    for (size_t i = 0; i < partyKeys.size(); ++i) {
        const SpellBuff &buff = party.pPartyBuffs[partyKeys[i]];
        result.party[i] = {buff.expireTime.ticks(), buff.power, static_cast<uint64_t>(std::to_underlying(buff.skillMastery)),
                           buff.overlayId, static_cast<uint64_t>(buff.caster + 1), buff.isGM};
    }
    for (const auto &body : party.pCharacters.roster())
        result.bless.push_back(captureMM8CharacterBuffs(body).buffs[blessKey]);
    return result;
}

inline Receipt saved(std::string_view slot) {
    const MM8StagedSession session(ufs->read(fmt::format("saves/{}", slot)), engine->_mm8SessionResources->view());
    const MM8PartyRecord record(session.originalPacket().read("party.bin"));
    const auto native = readMM8PartyBuffs(record);
    Receipt result;
    for (size_t i = 0; i < nativeKeys.size(); ++i)
        result.party[i] = native.buffs[nativeKeys[i]];
    for (int roster = 0; roster < MM8PartyRecord::rosterSize; ++roster)
        result.bless.push_back(readMM8CharacterBuffs(record.character(roster)).buffs[blessKey]);
    return result;
}

inline void order(std::array<size_t, 3> selected) {
    pParty->pCharacters.setActiveRosterIds(selected); // Declared noncontiguous occupancy; not a recruit acquisition claim.
    pParty->setActiveCharacterIndex(0);
    for (size_t slot = 0; slot < selected.size(); ++slot)
        GameUI_ReloadPlayerPortraits(slot, pParty->pCharacters[slot].uCurrentFace);
}

inline void prepare(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_EQ(pParty->pCharacters.rosterSize(), 50u);
    engine->config->debug.NoDamage.setValue(true); // Isolate real book input from unrelated first-map damage.
    ASSERT_FALSE(engine->config->debug.AllMagic.value());
    for (size_t roster : actors) {
        auto &body = pParty->pCharacters.rosterAt(roster);
        // Explicit native-compatible spell/progression fixtures. Original retained bindings and native faces stay intact.
        body.classType = CLASS_MM8_PRIEST_OF_LIGHT;
        body.mm8ClassForm.reset();
        body.inventory.clear();
        body.conditions.resetAll();
        body.pCharacterBuffs.fill(SpellBuff{});
        body.mm8CharacterBuffs.fill(SpellBuff{});
        for (int native = 0; native < mm8::kSkillCount; ++native)
            body.setSkillValue(*mm8::engineSkill(native), CombinedSkillValue::none());
        for (int native = 1; native <= 99; ++native)
            body.setSpellKnown(*mm8::engineSpell(native), false);
        body.uLevel = 40;
        body._stats[ATTRIBUTE_INTELLIGENCE] = 100;
        body._statBonuses[ATTRIBUTE_INTELLIGENCE] = 0;
        body.health = body.GetMaxHealth();
        body.mana = body.GetMaxMana();
        body.setSpellKnown(spell, true);
        body.timeToRecovery = 0_ticks;
    }
    order(actors);
    // An inactive weak protagonist must not suppress Haste for the occupied party.
    pParty->pCharacters.rosterAt(0).conditions.set(CONDITION_WEAK, pParty->GetPlayingTime());
}

inline Duration otherDuration(Mastery mastery, int rank) {
    return Duration::fromMinutes(1 + (mastery == MASTERY_GRANDMASTER ? 75 : 60) * rank);
}
inline Duration hasteDuration(Mastery mastery, int rank) {
    return Duration::fromHours(1) + Duration::fromMinutes((mastery == MASTERY_GRANDMASTER ? 20 : 12) * rank);
}

struct CastWindow { Time earliest; Time latest; };
inline CastWindow castInput(EngineController &game, int slot, int rank, Mastery mastery) {
    auto &body = pParty->pCharacters[slot];
    body.setSkillValue(SKILL_LIGHT, CombinedSkillValue(rank, mastery)); // Declared source strength; effect is real book input.
    for (int frame = 0; frame < 1000 && body.timeToRecovery > 0_ticks; ++frame)
        game.tick();
    ASSERT_EQ(body.timeToRecovery, 0_ticks);
    ASSERT_TRUE(body.knowsSpell(spell));
    const int fee = pSpellDatas[spell].mana_per_skill[mastery];
    ASSERT_GE(body.mana, fee);
    const int before = body.mana;
    const Time earliest = pParty->GetPlayingTime();
    game.castSpell(slot, spell); // Actual book button, school, selection and confirm; no queue injection.
    game.tick();
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_EQ(body.mana, before - fee);
    EXPECT_GT(body.timeToRecovery, 0_ticks);
    return {earliest, pParty->GetPlayingTime()};
}

inline void cast(EngineController &game, int slot, int rank, Mastery mastery, bool weak) {
    const Receipt before = live(*pParty);
    const size_t source = pParty->pCharacters.rosterIdAt(slot);
    const auto window = castInput(game, slot, rank, mastery);
    const auto after = live(*pParty);
    const Time applied = Time::fromTicks(after.party[1].expireTimeTicks) - otherDuration(mastery, rank);
    EXPECT_GE(applied, window.earliest);
    EXPECT_LE(applied, window.latest);
    const uint16_t power = rank + 5;
    const uint64_t overlay = source + 1;
    for (size_t i = 0; i < partyKeys.size(); ++i) {
        if (i == 0 && weak) {
            EXPECT_EQ(after.party[i], before.party[i]); // Weakness suppresses the complete Haste write, including metadata.
            continue;
        }
        const auto &buff = after.party[i];
        const auto duration = i == 0 ? hasteDuration(mastery, rank) : otherDuration(mastery, rank);
        EXPECT_EQ(buff.expireTimeTicks, (applied + duration).ticks());
        EXPECT_EQ(buff.power, i == 2 ? 0u : power);
        EXPECT_EQ(buff.mastery, std::to_underlying(mastery));
        EXPECT_EQ(buff.overlayId, overlay); // Retained native source+1, never current occupied slot+1.
        EXPECT_EQ(buff.caster, 0u); // Literal native byte0; semantic external/absent, not the source identity.
        EXPECT_EQ(buff.flags, 0u);
        EXPECT_EQ(pParty->pPartyBuffs[partyKeys[i]].caster, -1);
    }
    ASSERT_EQ(after.bless.size(), 50u);
    for (size_t roster = 0; roster < after.bless.size(); ++roster) {
        if (!pParty->pCharacters.activeIndexForRoster(roster)) {
            EXPECT_EQ(after.bless[roster], before.bless[roster]);
            continue;
        }
        EXPECT_EQ(after.bless[roster], (MM8CharacterBuff{(applied + otherDuration(mastery, rank)).ticks(), power,
            static_cast<uint16_t>(std::to_underlying(mastery)), 0, 0, 0}));
    }
}

inline void exercise(EngineController &game) {
    prepare(game);
    cast(game, 1, 7, MASTERY_MASTER, false); // Occupied1 is retained28, so overlay29.
    order({49, 7, 28});
    pParty->pCharacters.rosterAt(49).conditions.set(CONDITION_WEAK, pParty->GetPlayingTime());
    cast(game, 1, 10, MASTERY_GRANDMASTER, true); // Noncaster weak49 blocks only Haste; source7 stores overlay8 elsewhere.
    pParty->pCharacters.rosterAt(49).conditions.reset(CONDITION_WEAK);
    cast(game, 0, 11, MASTERY_GRANDMASTER, false); // Accepted reapplication replaces all four source words with50.
}
} // namespace hour_of_power_test
