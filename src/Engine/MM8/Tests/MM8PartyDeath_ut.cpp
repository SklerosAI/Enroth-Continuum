#include <array>
#include <cstdint>
#include <memory>
#include <span>

#include "Testing/Unit/UnitTest.h"

#include "Engine/MM8/MM8PartyDeath.h"
#include "Engine/Party.h"

#include "Utility/Exception.h"

static std::unique_ptr<Party> deadMM8Party() {
    auto party = std::make_unique<Party>();
    party->pCharacters.configureForTitle(GameTitle::MM8);
    party->pCharacters.setActiveRosterIds(std::array<size_t, 5>{0, 49, 7, 12, 28});
    party->playing_time = Time::fromDays(10);
    party->last_regenerated = Time::fromDays(9);
    party->uNumDeaths = 2;
    party->uNumGold = 123;
    party->uNumGoldInBank = 456;
    party->uNumFoodRations = 17;
    party->days_played_without_rest = 6;
    party->uFlags = PARTY_FLAG_WATER_DAMAGE | PARTY_FLAG_BURNING | PARTY_FLAG_ALERT_RED | static_cast<PartyFlag>(0x800);
    party->mm8CarriedSpriteIndex = 12345;
    party->pHirelings[0].name = "separate legacy owner";
    for (Character &member : party->pCharacters.roster()) {
        member.health = -5;
        member.mana = 9;
        member.experience = 1234;
        member.timeToRecovery = 123_ticks;
        member.conditions.set(CONDITION_DEAD, Time::fromTicks(1));
        member.pCharacterBuffs[CHARACTER_BUFF_BLESS].expireTime = Time::fromDays(11);
        member.mm8CharacterBuffs[CHARACTER_BUFF_FIRST_MM8].expireTime = Time::fromDays(11);
    }
    party->pPartyBuffs[PARTY_BUFF_FLY].expireTime = Time::fromDays(11);
    party->setActiveCharacterIndex(-1);
    return party;
}

static void reviveMM8Party(Party *party) {
    mm8::applyPartyDeath(party, [party](const Character &member) {
        EXPECT_FALSE(member.conditions.has(CONDITION_DEAD));
        EXPECT_FALSE(member.pCharacterBuffs[CHARACTER_BUFF_BLESS].Active());
        EXPECT_FALSE(member.mm8CharacterBuffs[CHARACTER_BUFF_FIRST_MM8].Active());
        return 100 + static_cast<int>(party->pCharacters.rosterIdAt(party->pCharacters.activeIndexOf(&member)));
    }, [party](const Character &member) {
        return 50 + static_cast<int>(party->pCharacters.rosterIdAt(party->pCharacters.activeIndexOf(&member)));
    });
}

UNIT_TEST(MM8PartyDeath, PenaltiesReviveOnlyOccupiedBodiesAndKeepIndependentOwners) {
    auto party = deadMM8Party();
    Character *retained = &party->pCharacters.rosterAt(49);
    const auto oldTime = party->last_regenerated;
    reviveMM8Party(party.get());
    EXPECT_EQ(party->uNumDeaths, 3);
    EXPECT_EQ(party->playing_time, Time::fromDays(17));
    EXPECT_EQ(party->last_regenerated, oldTime);
    EXPECT_EQ(party->uNumGold, 0);
    EXPECT_EQ(party->uNumGoldInBank, 456);
    EXPECT_EQ(party->uNumFoodRations, 17);
    EXPECT_EQ(party->days_played_without_rest, 0);
    EXPECT_EQ(party->uFlags, PARTY_FLAG_ALERT_RED);
    EXPECT_EQ(party->mm8CarriedSpriteIndex, -1);
    EXPECT_EQ(party->pHirelings[0].name, "separate legacy owner");
    EXPECT_FALSE(party->pPartyBuffs[PARTY_BUFF_FLY].Active());
    EXPECT_EQ(party->activeCharacterIndex(), 0);
    EXPECT_EQ(&party->pCharacters.rosterAt(49), retained);
    for (size_t index = 0; index < party->pCharacters.rosterSize(); ++index) {
        const Character &member = party->pCharacters.rosterAt(index);
        const bool active = party->pCharacters.activeIndexForRoster(index).has_value();
        EXPECT_EQ(member.health, active ? 100 + static_cast<int>(index) : -5);
        EXPECT_EQ(member.mana, active ? 50 + static_cast<int>(index) : 9);
        EXPECT_EQ(member.conditions.has(CONDITION_DEAD), !active);
        EXPECT_EQ(member.timeToRecovery, 123_ticks);
        EXPECT_EQ(member.experience, 1234);
    }
}

UNIT_TEST(MM8PartyDeath, Quest93SelectsNativeMapAndCameraRatherThanLegacyQuestBits) {
    for (bool ravenshore : {false, true}) {
        auto party = deadMM8Party();
        party->_questBits.set(QBIT_ESCAPED_EMERALD_ISLE, !ravenshore);
        party->_questBits.set(static_cast<QuestBit>(93), ravenshore);
        reviveMM8Party(party.get());
        const auto destination = mm8::partyDeathDestination(ravenshore);
        EXPECT_EQ(destination.mapName, ravenshore ? "out02.odm" : "out01.odm");
        EXPECT_EQ(party->pos, ravenshore ? Vec3f(8315, -15562, 277) : Vec3f(3766, 7649, 545));
        EXPECT_EQ(party->_viewYaw, ravenshore ? 0 : 1248);
        EXPECT_EQ(party->_viewPitch, 0);
        EXPECT_EQ(party->uFallStartZ, party->pos.z);
        EXPECT_EQ(party->velocity, Vec3f());
    }
}

UNIT_TEST(MM8PartyDeath, AdditionalOccupiedBodyIsRevivedWithoutReplacingNativeFifty) {
    auto party = deadMM8Party();
    Character extra;
    extra.name = "additional";
    extra.health = -7;
    extra.conditions.set(CONDITION_DEAD, Time::fromTicks(1));
    const std::array<MM8ForkCharacterBinding, 1> bindings = {{{"test:extra", "test:definition", 1, 50}}};
    party->pCharacters = party->pCharacters.withMM8AdditionalCharacters(std::span(&extra, 1), bindings, std::array<uint8_t, 1>{1});
    party->pCharacters.setActiveRosterIds(std::array<size_t, 2>{50, 49});
    Character *body = &party->pCharacters.rosterAt(50);
    reviveMM8Party(party.get());
    EXPECT_EQ(party->pCharacters.rosterSize(), 51u);
    EXPECT_EQ(&party->pCharacters[0], body);
    EXPECT_EQ(body->health, 150);
    EXPECT_EQ(body->mana, 100);
    EXPECT_EQ(party->pCharacters.rosterAt(0).health, -5);
    EXPECT_TRUE(party->pCharacters.mm8FirstHirePaid(50));
}

UNIT_TEST(MM8PartyDeath, WrongTitleOrAbsentVitalRulesRefusesBeforeMutatingParty) {
    auto party = deadMM8Party();
    EXPECT_THROW(mm8::applyPartyDeath(party.get(), {}, [](const Character &) { return 1; }), Exception);
    EXPECT_EQ(party->uNumDeaths, 2);
    EXPECT_EQ(party->uNumGold, 123);
    party->pCharacters.configureForTitle(GameTitle::MM7);
    EXPECT_THROW(reviveMM8Party(party.get()), Exception);
    EXPECT_EQ(party->uNumDeaths, 2);
    EXPECT_EQ(party->mm8CarriedSpriteIndex, 12345);
}
