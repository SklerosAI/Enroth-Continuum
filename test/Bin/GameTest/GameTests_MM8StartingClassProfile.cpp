#include <algorithm>
#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8CreationTestHelpers.h"

#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Snapshots/MM8SessionSchema.h"
#include "Engine/Snapshots/MM8StagedSession.h"

#include "GUI/MM8HudLayout.h"

namespace {

class Environment {
 public:
    explicit Environment(EngineController &game) : _game(game),
        _fix(engine->config->gameplay.FixMM8EmptyEventTargets.value()), _damage(engine->config->debug.NoDamage.value()) {
        game.goToMainMenu();
        ASSERT_TRUE(mm8::startupSessionProfile());
        ASSERT_FALSE(mm8::testing::hasLoadGameOverride());
        const auto &catalog = *engine->_mm8SessionResources->view().classForms;
        EXPECT_EQ(catalog.resolve(4, pack_test::base().form).identity, pack_test::base());
        EXPECT_EQ(catalog.resolve(5, pack_test::promoted().form).identity, pack_test::promoted());
        engine->config->gameplay.FixMM8EmptyEventTargets.setValue(true);
        engine->config->debug.NoDamage.setValue(true); // Storage and input isolation, not combat/travel acceptance.
    }
    ~Environment() {
        _game.goToMainMenu();
        engine->config->gameplay.FixMM8EmptyEventTargets.setValue(_fix);
        engine->config->debug.NoDamage.setValue(_damage);
    }
 private:
    EngineController &_game;
    bool _fix;
    bool _damage;
};

void assertVacancy(const Item &item, int maximum, int padding) {
    EXPECT_EQ(item.itemId, ITEM_NULL);
    EXPECT_EQ(item.maxCharges, maximum);
    ASSERT_TRUE(item.mm8RawRecord);
    for (size_t byte = 0; byte < MM8ItemRecord::byteSize; ++byte)
        EXPECT_EQ(std::to_integer<int>(item.mm8RawRecord->bytes()[byte]), byte == 25 ? maximum : byte == 27 ? padding : 0);
}

void assertState(bool promoted) {
    ASSERT_EQ(pParty->pCharacters.rosterSize(), 52u);
    ASSERT_EQ(pParty->pCharacters.size(), 2u);
    EXPECT_EQ(pParty->pCharacters.rosterIdAt(0), 0u);
    EXPECT_EQ(pParty->pCharacters.rosterIdAt(1), 50u);
    const auto &hero = pParty->pCharacters.rosterAt(0);
    EXPECT_EQ(mm8::characterClassIdentity(hero), promoted ? pack_test::promoted() : pack_test::base());
    EXPECT_EQ(hero.name, "a");
    EXPECT_EQ(hero.uCurrentFace, 1);
    EXPECT_EQ(hero.uVoiceID, 1);
    EXPECT_EQ(hero.uBirthYear, 1152);
    EXPECT_EQ(hero.uLevel, 3);
    EXPECT_EQ(hero.experience, promoted ? 55000u : 5000u);
    EXPECT_EQ(hero.uSkillPoints, 20);
    EXPECT_EQ(hero.health, 19);
    EXPECT_EQ(hero.mana, 13);
    const std::array stats = {24, 12, 11, 11, 11, 11, 11};
    for (Attribute stat : allStatAttributes())
        EXPECT_EQ(hero._stats[stat], stats[std::to_underlying(stat)]);
    for (int skill = 0; skill < mm8::kSkillCount; ++skill)
        EXPECT_EQ(hero.getSkillValue(*mm8::engineSkill(skill)),
            skill == 3 || skill == 12 || skill == 13 || skill == 14 ? CombinedSkillValue::novice() : CombinedSkillValue::none());
    EXPECT_TRUE(hero.knowsSpell(*mm8::engineSpell(1)));
    const auto &alpha = pParty->pCharacters.rosterAt(50);
    EXPECT_EQ(mm8::characterClassIdentity(alpha), promoted ? pack_test::promoted() : pack_test::base());
    EXPECT_EQ(alpha.name, "Alpha");
    EXPECT_EQ(alpha.uLevel, 3);
    EXPECT_EQ(alpha.experience, promoted ? 56000u : 6000u);
    EXPECT_EQ(alpha.health, 19);
    EXPECT_EQ(alpha.mana, 20);
    EXPECT_TRUE(pParty->pCharacters.mm8FirstHirePaid(50));
    EXPECT_FALSE(pParty->pCharacters.mm8FirstHirePaid(51));
    EXPECT_EQ(hero._achievedAwardsBits[promotionAward], promoted);
    EXPECT_EQ(alpha._achievedAwardsBits[promotionAward], promoted);
    EXPECT_FALSE(hero._achievedAwardsBits[honoraryAward]);
    EXPECT_FALSE(alpha._achievedAwardsBits[honoraryAward]);
    EXPECT_EQ(pParty->_questBits[activePromotionQuest], !promoted);
    EXPECT_TRUE(pParty->_questBits[visiblePromotionTopic]);
    EXPECT_EQ(pNPCStats->pNPCData[promotionNpc].dialogue_3_evt_id, promoted ? recurringPromotionTopic : initialPromotionTopic);
    EXPECT_EQ(pNPCStats->pNPCData[relocatedPromotionNpc].dialogue_3_evt_id, promoted ? recurringPromotionTopic : initialPromotionTopic);
    EXPECT_EQ(pParty->GetGold(), 9950);
    EXPECT_EQ(countPromotionItems(), promoted ? 0 : 1);
    if (promoted) {
        int vacancies = 0;
        for (int index = 0; index < hero.inventory.capacity(); ++index) {
            if (std::ranges::any_of(hero.inventory.entries(), [index](auto entry) {
                return entry.index() == index;
            }))
                continue;
            const auto item = hero.inventory.vacantItem(index);
            if (item.maxCharges == 71) {
                assertVacancy(item, 71, 83);
                ++vacancies;
            }
        }
        EXPECT_EQ(vacancies, 1);
        assertVacancy(pParty->pPickedItem, 79, 89);
    }
}

void assertPacket(std::string_view filename, bool promoted) {
    const MM8StagedSession staged(ufs->read(fmt::format("saves/{}", filename)), engine->_mm8SessionResources->view());
    EXPECT_TRUE(readMM8SessionOwnerFeatures(staged.originalPacket()).requiresClassForms);
    EXPECT_EQ(mm8::characterClassIdentity(staged.party().pCharacters.rosterAt(0)), promoted ? pack_test::promoted() : pack_test::base());
}

} // namespace

GAME_TEST(MM8StartingClassProfile, DISABLED_WriteProfile) {
    Environment environment(game);
    ASSERT_EQ(engine->_mm8SessionResources->view().classForms->playerCreationForms(), (std::vector<mm8::ClassFormIdentity>{pack_test::base()}));
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    game.pressGuiButton("PartyCreation_ClassNext");
    game.tick();
    ASSERT_EQ(mm8::characterClassIdentity(pParty->pCharacters.rosterAt(0)), pack_test::base());
    creation_test::finish(game); // Real name, paged skills, stat buttons and first-map startup; no class setter.
    ASSERT_EQ(mm8::characterClassIdentity(pParty->pCharacters.rosterAt(0)), pack_test::base());
    ASSERT_TRUE(pParty->pCharacters.rosterAt(0).knowsSpell(SPELL_FIRE_TORCH_LIGHT));
    const int mana = pParty->pCharacters.rosterAt(0).mana;
    game.castSpell(0, SPELL_FIRE_TORCH_LIGHT);
    game.tick(2);
    EXPECT_LT(pParty->pCharacters.rosterAt(0).mana, mana);
    EXPECT_TRUE(pParty->pPartyBuffs[PARTY_BUFF_TORCHLIGHT].Active());
    pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(185));
    pack_test::selectRetained(game, "Alpha");
    game.pressGuiButton("MM8Inn_Hire");
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
    game.tick();
    EXPECT_TRUE(std::ranges::none_of(window_SpeakInHouse->vButtons, [](const GUIButton *button) { return button->id == "MM8Inn_Dismiss"; }));
    game.goToGame();
    saveClassProfile(game, true);
    const auto before = Blob::copy(ufs->read("saves/save000.mm8"));
    game.runGameRoutine([] {
        auto &hero = pParty->pCharacters.rosterAt(0);
        hero.uLevel = 3;
        hero.experience = 5000;
        hero.uSkillPoints = 20;
        hero.health = 19;
        hero.mana = 13;
        pParty->SetGold(9950, true); // Explicit later resource/progression fixture, not creation or quest rewards.
        auto item = mm8::addItemById(&hero.inventory, promotionItem);
        ASSERT_TRUE(item);
        item->maxCharges = 71;
        item->mm8RawRecord->setRawByte(MM8ItemByte::MAX_CHARGES, 71);
        item->mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 83);
        pParty->_questBits.set(activePromotionQuest);
        pParty->_questBits.set(visiblePromotionTopic);
        pParty->_questBits.reset(static_cast<QuestBit>(21));
        pParty->_questBits.reset(static_cast<QuestBit>(22));
    });
    saveClassProfile(game, false);
    assertState(false);
    assertPacket("save000.mm8", false);
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), before.str());
}

GAME_TEST(MM8StartingClassProfile, DISABLED_ContinueProfile) {
    Environment environment(game);
    EXPECT_TRUE(engine->_mm8SessionResources->view().classForms->playerCreationForms().empty());
    const auto source = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto backup = Blob::copy(ufs->read("saves/save000.mm8.bak"));
    loadClassProfile(game, "save000.mm8");
    assertState(false); // New creation eligibility and changed starting defaults do not retrofit a saved protagonist.
    enterAuthoredPromotionHouse(game);
    game.runGameRoutine([] {
        mm8::setItemIdIntoNull(&pParty->pPickedItem, promotionItem);
        pParty->pPickedItem.maxCharges = 79;
        pParty->pPickedItem.mm8RawRecord->setRawByte(MM8ItemByte::MAX_CHARGES, 79);
        pParty->pPickedItem.mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 89);
    });
    pressPromotionChoice(game, initialPromotionTopic);
    assertState(true);
    game.goToGame();
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick(5);
    assertPacket("quicksave0.mm8", true);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), source.str());
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), backup.str());
}

GAME_TEST(MM8StartingClassProfile, DISABLED_VerifyRetainedProfile) {
    Environment environment(game);
    EXPECT_TRUE(engine->_mm8SessionResources->view().classForms->playerCreationForms().empty());
    const auto source = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto backup = Blob::copy(ufs->read("saves/save000.mm8.bak"));
    const auto quick = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    loadClassProfile(game, "quicksave0.mm8");
    assertState(true); // No body, form, learning, provider or occupancy setter after this fresh read.
    assertPacket("quicksave0.mm8", true);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), source.str());
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), backup.str());
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), quick.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
}
