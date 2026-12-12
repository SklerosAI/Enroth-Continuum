#pragma once

#include <array>
#include <string_view>
#include <vector>

#include "MM8GFPresentationTestHelpers.h"
#include "Engine/MM8/MM8PersonalBuffs.h"
#include "GUI/MM8HudLayout.h"

namespace age_mm8_test {
inline constexpr std::array<size_t, 4> owners = {0, 7, 11, 49};

inline void setAge(Character &body, int calendarAge, int temporaryAge) {
    body.uBirthYear = pParty->GetPlayingTime().toYears() + gameStartingYear - calendarAge;
    body.sAgeModifier = temporaryAge; // Declared ageing prerequisite; not a monster ageing acquisition claim.
}
inline void seed(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(gf_mm8_test::create(game, CLASS_MM8_NECROMANCER));
    pack_test::setOrder(std::array<size_t, 3>{0, 7, 11}, 0); // Explicit retained occupancy;49 stays inactive.
    for (size_t owner : owners) {
        auto &body = pParty->pCharacters.rosterAt(owner);
        for (Attribute stat : allStatAttributes()) {
            body._stats[stat] = 101;
            body._statBonuses[stat] = 0;
        }
        body._statBonuses[ATTRIBUTE_MIGHT] = 3; // Additive permanent bonus must not be age/condition scaled.
        body.conditions.resetAll();
        body.conditions.set(CONDITION_INSANE, pParty->GetPlayingTime()); // Native Might200% makes truncation decisive.
        body.pCharacterBuffs[CHARACTER_BUFF_STRENGTH].Reset();
        ASSERT_TRUE(mm8::applyPersonalBuff(&body.pCharacterBuffs[CHARACTER_BUFF_STRENGTH],
            pParty->GetPlayingTime() + Duration::fromDays(30), MASTERY_MASTER, 7));
        body.health = 1;
        body.mana = 0;
    }
    setAge(pParty->pCharacters.rosterAt(0), 50, 50);
    setAge(pParty->pCharacters.rosterAt(7), 49, 1);
    setAge(pParty->pCharacters.rosterAt(11), 100, 50);
    setAge(pParty->pCharacters.rosterAt(49), 150, 0);
    MM8ItemRecord record; // Unrelated supplied pack item proves raw preservation across drinking and files.
    record.setRawDword(MM8ItemDword::NUMBER, 1);
    record.setRawDword(MM8ItemDword::FLAGS, 0x80000001);
    record.setRawByte(MM8ItemByte::PADDING, 0xD2);
    record.setRawByte(MM8ItemByte::OWNER, 13);
    Item item;
    applyMM8WorldItem(record, mm8::liveInventoryContext(), &item);
    ASSERT_TRUE(pParty->pCharacters.rosterAt(0).inventory.tryAdd(item));
}
inline void expectAge(const Character &body, int actualAge) {
    EXPECT_EQ(body.GetActualAge(), actualAge);
    int scaledMight = 0;
    switch (actualAge) {
    case 49: scaledMight = 202; break;
    case 50: scaledMight = 150; break;
    case 100: scaledMight = 80; break;
    case 150: scaledMight = 20; break;
    default: FAIL() << "Unexpected declared age fixture " << actualAge;
    }
    EXPECT_EQ(body.GetActualMight(), scaledMight + 3 + 7 + body.GetItemsBonus(ATTRIBUTE_MIGHT));
    EXPECT_EQ(body._stats[ATTRIBUTE_MIGHT], 101);
    EXPECT_EQ(body._statBonuses[ATTRIBUTE_MIGHT], 3);
    EXPECT_TRUE(body.conditions.has(CONDITION_INSANE));
    EXPECT_EQ(body.pCharacterBuffs[CHARACTER_BUFF_STRENGTH].power, 7);
}
inline void expectBodies(const Party &party, bool primaryDrank, bool secondDrank) {
    const auto &first = party.pCharacters.rosterAt(0);
    const auto &second = party.pCharacters.rosterAt(7);
    ASSERT_NO_FATAL_FAILURE(expectAge(first, primaryDrank ? 50 : 100));
    ASSERT_NO_FATAL_FAILURE(expectAge(second, secondDrank ? 49 : 50));
    ASSERT_NO_FATAL_FAILURE(expectAge(party.pCharacters.rosterAt(11), 150));
    ASSERT_NO_FATAL_FAILURE(expectAge(party.pCharacters.rosterAt(49), 150));
    EXPECT_EQ(first.sAgeModifier, primaryDrank ? 0 : 50);
    EXPECT_EQ(second.sAgeModifier, secondDrank ? 0 : 1);
    EXPECT_EQ(party.pCharacters.rosterAt(11).sAgeModifier, 50);
    EXPECT_EQ(party.pCharacters.rosterAt(49).sAgeModifier, 0);
    for (size_t owner : owners) {
        EXPECT_EQ(party.pCharacters.rosterAt(owner).health, 1);
        EXPECT_EQ(party.pCharacters.rosterAt(owner).mana, 0);
    }
}
inline void drink(EngineController &game, size_t recipient) {
    game.goToGame();
    auto &supplierBody = pParty->pCharacters.rosterAt(0);
    for (int frame = 0; frame < 1200 && supplierBody.timeToRecovery > 0_ticks; ++frame)
        game.tick();
    ASSERT_EQ(supplierBody.timeToRecovery, 0_ticks);
    std::vector<int> ages, births;
    for (const auto &body : pParty->pCharacters.roster()) {
        ages.push_back(body.sAgeModifier);
        births.push_back(body.uBirthYear);
    }
    const auto before = ore_test::ownedItems(*pParty);
    const int gold = pParty->GetGold();
    MM8ItemRecord record; // Explicit native Rejuvenation source, not a brewing/acquisition claim.
    record.setRawDword(MM8ItemDword::NUMBER, std::to_underlying(ITEM_POTION_REJUVENATION));
    record.setRawDword(MM8ItemDword::ENCHANTMENT, 17);
    record.setRawDword(MM8ItemDword::FLAGS, 0x80000001);
    record.setRawByte(MM8ItemByte::PADDING, 0xD3);
    record.setRawByte(MM8ItemByte::OWNER, 13);
    Item item;
    applyMM8WorldItem(record, mm8::liveInventoryContext(), &item);
    const auto source = pParty->pCharacters.rosterAt(0).inventory.tryAdd(item);
    ASSERT_TRUE(source);
    const auto supplier = pParty->pCharacters.activeIndexForRoster(0);
    const auto target = pParty->pCharacters.activeIndexForRoster(recipient);
    ASSERT_TRUE(supplier);
    ASSERT_TRUE(target);
    game.goToInventory(*supplier);
    const Pointi cell = characterInventoryGridOrigin(GameTitle::MM8) + source.geometry().topLeft() * 32 + Pointi(16, 16);
    game.pressAndReleaseButton(BUTTON_LEFT, cell);
    game.tick();
    ASSERT_EQ(ore_test::nativeItem(pParty->pPickedItem), record);
    game.pressAndReleaseButton(BUTTON_RIGHT, mm8HudPortraitPosition(*target) + Pointi(31, 40));
    game.tick();
    auto consumed = record;
    consumed.reset();
    EXPECT_EQ(ore_test::nativeItem(pParty->pPickedItem), consumed);
    EXPECT_EQ(ore_test::ownedItems(*pParty), before);
    EXPECT_EQ(pParty->GetGold(), gold);
    for (size_t owner = 0; owner < ages.size(); ++owner) {
        EXPECT_EQ(pParty->pCharacters.rosterAt(owner).sAgeModifier, owner == recipient ? 0 : ages[owner]);
        EXPECT_EQ(pParty->pCharacters.rosterAt(owner).uBirthYear, births[owner]);
    }
    EXPECT_GT(pParty->pCharacters.rosterAt(0).timeToRecovery, 0_ticks);
    game.goToGame();
}
} // namespace age_mm8_test
