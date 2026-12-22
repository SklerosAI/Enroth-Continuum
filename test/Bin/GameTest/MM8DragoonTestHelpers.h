#pragma once

#include <algorithm>
#include <array>
#include <string>
#include <utility>
#include <vector>

#include "MM8MinotaurConsumerTestHelpers.h"
#include "MM8PromotionTestHelpers.h"
#include "Engine/MM8/MM8CreationItems.h"
#include "Engine/MM8/MM8Dragoon.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "GUI/UI/UICharacter.h"

namespace dragoon_test {
inline constexpr int airSpellNumber = 13; // Native Feather Fall, distinct from creation's first Air spell.
inline constexpr int waterSpellNumber = 25; // Native Water Protection, distinct from creation's first Water spell.
inline constexpr HouseId elementalGuild = static_cast<HouseId>(139);

inline void begin(EngineController &game) {
    ASSERT_TRUE(mm8::mods::dragoonClassEnabled(GameTitle::MM8));
    game.goToMainMenu();
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (int face = 0; face < 30 && pParty->pCharacters[0].classType != CLASS_MM8_KNIGHT; ++face) {
        game.pressGuiButton("PartyCreation_FaceNext");
        game.tick();
    }
    ASSERT_EQ(pParty->pCharacters[0].classType, CLASS_MM8_KNIGHT);
    const size_t limit = engine->_mm8SessionResources->view().classForms->playerCreationForms().size() + mm8::kClassCount + 1;
    for (size_t i = 0; i < limit && mm8::characterClassIdentity(pParty->pCharacters[0]) != mm8::dragoonClass(false); ++i) {
        game.pressGuiButton("PartyCreation_ClassNext");
        game.tick();
    }
    ASSERT_EQ(mm8::characterClassIdentity(pParty->pCharacters[0]), mm8::dragoonClass(false));
}

inline void chooseOptional(EngineController &game, Skill skill) {
    auto &hero = pParty->pCharacters[0];
    ASSERT_EQ(hero.getSkillValue(skill), CombinedSkillValue::none());
    // The complete Dragoon optional set has nine entries and therefore one native skill page.
    int row = 0;
    for (; row < 9 && hero.GetSkillIdxByOrder(row + 4) != skill; ++row) {}
    ASSERT_LT(row, 9);
    game.pressGuiButton(fmt::format("PartyCreation_Skill{}", row));
    game.tick();
    ASSERT_EQ(hero.getSkillValue(skill), CombinedSkillValue::novice());
}

inline void finish(EngineController &game, bool chooseWater = false) {
    auto &hero = pParty->pCharacters[0];
    ASSERT_EQ(mm8::characterClassIdentity(hero), mm8::dragoonClass(false));
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_D, PlatformKey::KEY_R, PlatformKey::KEY_A, PlatformKey::KEY_G})
        game.pressAndReleaseKey(key);
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    chooseOptional(game, chooseWater ? SKILL_WATER : SKILL_BOW);
    chooseOptional(game, SKILL_PLATE);
    for (int attempt = 0; attempt < 80 && CharacterCreation_GetUnspentAttributePointCount(); ++attempt) {
        const int before = CharacterCreation_GetUnspentAttributePointCount();
        for (Attribute stat : allStatAttributes()) {
            game.pressGuiButton(fmt::format("PartyCreation_Plus{}", std::to_underlying(stat)));
            game.tick();
            if (CharacterCreation_GetUnspentAttributePointCount() < before)
                break;
        }
        ASSERT_LT(CharacterCreation_GetUnspentAttributePointCount(), before);
    }
    ASSERT_EQ(CharacterCreation_GetUnspentAttributePointCount(), 0);
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    ASSERT_EQ(mm8::characterClassIdentity(pParty->pCharacters[0]), mm8::dragoonClass(false));
    ASSERT_FALSE(engine->config->debug.AllMagic.value());
    engine->config->debug.NoDamage.setValue(true); // Isolates consumer fixtures; not an ordinary combat-difficulty claim.
}

inline void create(EngineController &game) {
    begin(game);
    finish(game);
}

inline void equipStartingSpearAndPlate(EngineController &game) {
    game.goToInventory(0);
    for (const auto &[skill, slot] : {std::pair{SKILL_SPEAR, ITEM_SLOT_MAIN_HAND}, std::pair{SKILL_PLATE, ITEM_SLOT_ARMOUR}}) {
        auto &hero = pParty->pCharacters[0];
        auto entries = hero.inventory.entries();
        const auto found = std::ranges::find_if(entries, [skill](auto entry) {
            return entry.zone() == INVENTORY_ZONE_GRID && entry->skill() == skill;
        });
        ASSERT_NE(found, entries.end());
        const auto entry = *found;
        const ItemId id = entry->itemId;
        const auto count = hero.inventory.size();
        const Pointi cell = characterInventoryGridOrigin(GameTitle::MM8) + entry.geometry().topLeft() * 32 + Pointi(16, 16);
        game.pressAndReleaseButton(BUTTON_LEFT, cell);
        game.tick();
        ASSERT_EQ(pParty->pPickedItem.itemId, id);
        game.pressAndReleaseButton(BUTTON_LEFT, {540, 180}); // Native body paperdoll destination.
        game.tick();
        ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        ASSERT_TRUE(hero.inventory.entry(slot));
        EXPECT_EQ(hero.inventory.entry(slot)->itemId, id);
        EXPECT_EQ(hero.inventory.size(), count);
    }
    game.goToGame();
}

inline void learnWater(EngineController &game) {
    auto &hero = pParty->pCharacters[0];
    ASSERT_EQ(hero.getSkillValue(SKILL_WATER), CombinedSkillValue::none());
    ASSERT_EQ(hero.maxSkillMastery(SKILL_WATER), MASTERY_EXPERT);
    enterGuild(game, "out01.odm", elementalGuild);
    pressGuildOption(game, DIALOGUE_LEARN_SKILLS);
    ASSERT_TRUE(minotaur_consumer_test::hasOption(DIALOGUE_LEARN_WATER));
    EXPECT_FALSE(minotaur_consumer_test::hasOption(DIALOGUE_LEARN_FIRE));
    const int fee = PriceCalculator::skillLearningCostForPlayer(&hero, houseTable[elementalGuild]);
    ASSERT_GT(fee, 0);
    pParty->SetGold(fee - 1);
    pressGuildOption(game, DIALOGUE_LEARN_WATER);
    EXPECT_EQ(pParty->GetGold(), fee - 1);
    EXPECT_EQ(hero.getSkillValue(SKILL_WATER), CombinedSkillValue::none());
    // The refused skill topic queues its native Escape during drawing. Wait for the rebuilt learning menu.
    game.tick(2);
    ASSERT_TRUE(window_SpeakInHouse);
    ASSERT_EQ(window_SpeakInHouse->currentDialogue(), DIALOGUE_LEARN_SKILLS);
    ASSERT_TRUE(minotaur_consumer_test::hasOption(DIALOGUE_LEARN_WATER));
    EXPECT_EQ(pParty->GetGold(), fee - 1);
    EXPECT_EQ(hero.getSkillValue(SKILL_WATER), CombinedSkillValue::none());
    pParty->SetGold(fee);
    pressGuildOption(game, DIALOGUE_LEARN_WATER);
    EXPECT_EQ(pParty->GetGold(), 0);
    EXPECT_EQ(hero.getSkillValue(SKILL_WATER), CombinedSkillValue::novice());
    EXPECT_EQ(hero.getSkillValue(SKILL_FIRE), CombinedSkillValue::none());
    game.tick(2);
    ASSERT_TRUE(window_SpeakInHouse);
    ASSERT_EQ(window_SpeakInHouse->currentDialogue(), DIALOGUE_LEARN_SKILLS);
    EXPECT_FALSE(minotaur_consumer_test::hasOption(DIALOGUE_LEARN_WATER));
    game.goToGame();
}

inline void buyAndLearn(EngineController &game, Skill skill, int nativeSpell) {
    ASSERT_TRUE(skill == SKILL_AIR || skill == SKILL_WATER);
    auto &hero = pParty->pCharacters[0];
    const SpellId spell = *mm8::engineSpell(nativeSpell);
    ASSERT_EQ(skillForSpell(spell), skill);
    ASSERT_FALSE(hero.knowsSpell(spell));
    const DialogueId shelf = skill == SKILL_AIR ? DIALOGUE_GUILD_BUY_AIR_BOOKS : DIALOGUE_GUILD_BUY_WATER_BOOKS;
    enterGuild(game, "out01.odm", elementalGuild);
    pressGuildOption(game, shelf); // Native shelf generation/deadline occurs before the single-slot content fixture.
    const int school = *mm8::nativeSkill(skill) - 12;
    auto &stock = pParty->mm8SpellBooksInGuilds.at(std::to_underlying(elementalGuild) - std::to_underlying(HOUSE_FIRST_MAGIC_GUILD)).at(school);
    const ItemId bookId = static_cast<ItemId>(399 + nativeSpell);
    stock[0].Reset();
    mm8::setItemIdIntoNull(&stock[0], bookId, std::to_underlying(ITEM_IDENTIFIED)); // Explicit stock, not natural-book-roll evidence.
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    pressGuildOption(game, shelf);
    const Item book = stock[0];
    std::vector<std::pair<int, MM8ItemRecord>> previousBooks;
    for (const auto entry : hero.inventory.entries(bookId))
        previousBooks.emplace_back(entry.index(), captureMM8WorldItem(*entry, mm8::liveInventoryContext()));
    const int fee = PriceCalculator::itemBuyingPriceForPlayer(&hero, book.GetValue(), houseTable[elementalGuild].fPriceMultiplier);
    ASSERT_GT(fee, 0);
    pParty->SetGold(fee - 1);
    clickFirstBook(game, book);
    EXPECT_EQ(pParty->GetGold(), fee - 1);
    EXPECT_EQ(stock[0].itemId, bookId);
    EXPECT_EQ(std::ranges::distance(hero.inventory.entries(bookId)), previousBooks.size());
    pParty->SetGold(fee);
    clickFirstBook(game, book);
    EXPECT_EQ(pParty->GetGold(), 0);
    EXPECT_EQ(stock[0].itemId, ITEM_NULL);
    EXPECT_EQ(std::ranges::distance(hero.inventory.entries(bookId)), previousBooks.size() + 1);
    auto entries = hero.inventory.entries(bookId);
    const auto bought = std::ranges::find_if(entries, [&](auto entry) {
        return std::ranges::none_of(previousBooks, [&](const auto &old) { return old.first == entry.index(); });
    });
    ASSERT_NE(bought, entries.end());
    const int boughtIndex = (*bought).index();
    game.goToGame();
    game.goToInventory(0);
    const auto entry = hero.inventory.entry(boughtIndex);
    ASSERT_TRUE(entry);
    const Pointi cell = characterInventoryGridOrigin(GameTitle::MM8) + entry.geometry().topLeft() * 32 + Pointi(16, 16);
    game.pressAndReleaseButton(BUTTON_LEFT, cell);
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, bookId);
    game.pressAndReleaseButton(BUTTON_RIGHT, mm8HudPortraitPosition(0) + Pointi(31, 40));
    game.tick();
    EXPECT_TRUE(hero.knowsSpell(spell));
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_FALSE(hero.inventory.entry(boughtIndex));
    EXPECT_EQ(std::ranges::distance(hero.inventory.entries(bookId)), previousBooks.size());
    // Air's native starting book can share this ID. Consume only the newly purchased physical record.
    for (const auto &[index, raw] : previousBooks) {
        const auto old = hero.inventory.entry(index);
        ASSERT_TRUE(old);
        EXPECT_EQ(captureMM8WorldItem(*old, mm8::liveInventoryContext()), raw);
    }
    game.goToGame();
}

inline void cast(EngineController &game, int nativeSpell) {
    const SpellId spell = *mm8::engineSpell(nativeSpell);
    minotaur_consumer_test::cast(game, spell); // Shared ordinary book open/tab/select/confirm and native-cost checks.
    if (nativeSpell == airSpellNumber)
        EXPECT_TRUE(pParty->pPartyBuffs[PARTY_BUFF_FEATHER_FALL].Active());
    if (nativeSpell == waterSpellNumber)
        EXPECT_TRUE(pParty->pPartyBuffs[PARTY_BUFF_RESIST_WATER].Active());
}

inline void promoteFixture(EngineController &game) {
    game.runGameRoutine([] {
        const auto roster = pParty->pCharacters.rosterIdAt(0);
        const std::array request = {mm8::CharacterClassTransitionRequest{
            pParty->pCharacters.mm8BindingForRoster(roster).instanceId,
            mm8::characterClassIdentity(pParty->pCharacters[0]), mm8::dragoonClass(true)}};
        auto transaction = mm8::prepareCharacterClassPromotions(request);
        ASSERT_TRUE(transaction.commit()); // Explicit trainer-consumer setup only, never native quest evidence.
    });
}

inline void promoteNativeKnight(EngineController &game) {
    ASSERT_EQ(mm8::characterClassIdentity(pParty->pCharacters[0]), mm8::dragoonClass(false));
    ASSERT_NE(engine->_mm8SessionResources->promotionQuestBindings(), nullptr);
    // Explicit native prerequisites and original scene placement, not natural quest-item/alliance acquisition.
    pParty->_questBits.set(activePromotionQuest);
    pParty->_questBits.set(visiblePromotionTopic);
    pParty->_questBits.reset(static_cast<QuestBit>(21));
    pParty->_questBits.reset(static_cast<QuestBit>(22));
    ASSERT_EQ(countPromotionItems(), 0);
    givePromotionItem();
    const auto xp = pParty->pCharacters[0].experience;
    const auto mana = pParty->pCharacters[0].mana;
    const auto health = pParty->pCharacters[0].health;
    const auto gold = pParty->GetGold();
    const auto stats = pParty->pCharacters[0]._stats;
    std::array<CombinedSkillValue, mm8::kSkillCount> learned;
    for (int native = 0; native < mm8::kSkillCount; ++native)
        learned[native] = pParty->pCharacters[0].getSkillValue(*mm8::engineSkill(native));
    enterAuthoredPromotionHouse(game);
    pressPromotionChoice(game, initialPromotionTopic); // Original native58 program, NPC19 and exact slot2.
    auto &hero = pParty->pCharacters[0];
    EXPECT_EQ(mm8::characterClassIdentity(hero), mm8::dragoonClass(true));
    EXPECT_EQ(hero.experience, xp + 50000);
    EXPECT_TRUE(hero._achievedAwardsBits[promotionAward]);
    EXPECT_EQ(hero.mana, mana);
    EXPECT_EQ(hero.health, health);
    EXPECT_EQ(hero._stats, stats);
    for (int native = 0; native < mm8::kSkillCount; ++native)
        EXPECT_EQ(hero.getSkillValue(*mm8::engineSkill(native)), learned[native]);
    EXPECT_EQ(pParty->GetGold(), gold);
    EXPECT_EQ(countPromotionItems(), 0);
    EXPECT_FALSE(pParty->_questBits[activePromotionQuest]);
    EXPECT_EQ(pNPCStats->pNPCData[promotionNpc].dialogue_3_evt_id, recurringPromotionTopic);
    game.goToGame();
}

using minotaur_consumer_test::askTeacher;
using minotaur_consumer_test::learnLabel;
} // namespace dragoon_test
