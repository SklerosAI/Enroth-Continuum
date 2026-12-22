#include <array>
#include <cstddef>
#include <string>
#include <string_view>

#include "Testing/Game/GameTest.h"
#include "MM8LichPromotionTestHelpers.h"

#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Snapshots/MM8SessionSchema.h"
#include "Engine/Snapshots/MM8StagedSession.h"

namespace {
using lich_test::activeQuest;
using lich_test::choose;
using lich_test::countItems;
using lich_test::enterHouse;
using lich_test::followupEvent;
using lich_test::initialEvent;
using lich_test::lichHonoraryAward;
using lich_test::initialNpc;
using lich_test::followupNpc;
using lich_test::openInitial;
using lich_test::promotedAward;
using lich_test::questItem;
using lich_test::jar;

class Environment {
 public:
    explicit Environment(EngineController &game) : _game(game),
        _fix(engine->config->gameplay.FixMM8EmptyEventTargets.value()), _damage(engine->config->debug.NoDamage.value()) {
        game.goToMainMenu();
        ASSERT_TRUE(mm8::startupSessionProfile());
        ASSERT_FALSE(mm8::testing::hasLoadGameOverride());
        engine->config->gameplay.FixMM8EmptyEventTargets.setValue(true);
        engine->config->debug.NoDamage.setValue(true); // Storage/input isolation, not late-map combat acceptance.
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

void assertVacant(const Item &item, int maximum, int padding) {
    EXPECT_EQ(item.itemId, ITEM_NULL);
    EXPECT_EQ(item.maxCharges, maximum);
    ASSERT_TRUE(item.mm8RawRecord);
    EXPECT_FALSE(item.mm6RawRecord);
    for (size_t byte = 0; byte < MM8ItemRecord::byteSize; ++byte)
        EXPECT_EQ(std::to_integer<int>(item.mm8RawRecord->bytes()[byte]), byte == 25 ? maximum : byte == 27 ? padding : 0);
}

void assertState(bool continued) {
    const std::array<size_t, 5> initial = {0, 7, 11, 3, 50};
    const std::array<size_t, 5> later = {50, 7, 0, 3, 51};
    const auto &expectedOrder = continued ? later : initial;
    ASSERT_EQ(pParty->pCharacters.rosterSize(), 52u);
    ASSERT_EQ(pParty->pCharacters.size(), 5u);
    for (size_t slot = 0; slot < 5; ++slot)
        EXPECT_EQ(pParty->pCharacters.rosterIdAt(slot), expectedOrder[slot]);
    EXPECT_EQ(mm8::characterClassIdentity(pParty->pCharacters.rosterAt(50)), pack_test::promoted());
    EXPECT_EQ(mm8::characterClassIdentity(pParty->pCharacters.rosterAt(51)), continued ? pack_test::promoted() : pack_test::base());
    EXPECT_TRUE(pParty->pCharacters.mm8FirstHirePaid(50));
    EXPECT_EQ(pParty->pCharacters.mm8FirstHirePaid(51), continued);
    for (size_t roster : {size_t{50}, size_t{51}}) {
        const auto &body = pParty->pCharacters.rosterAt(roster);
        EXPECT_EQ(body.name, roster == 50 ? "Alpha" : "Beta"); // Reader factory defaults do not retrofit saved bodies.
        EXPECT_EQ(body.uLevel, roster == 50 ? 3 : 4);
        EXPECT_EQ(body.experience, roster == 50 ? 41000u : 10000u);
        EXPECT_EQ(body.health, 19);
        EXPECT_EQ(body.mana, 20);
        EXPECT_EQ(body.uBirthYear, 1156);
        EXPECT_EQ(body.uSkillPoints, 100);
        EXPECT_EQ(body.uCurrentFace, 0);
        EXPECT_EQ(body.uVoiceID, 0);
        EXPECT_EQ(body.getSkillValue(SKILL_AXE), CombinedSkillValue(1, MASTERY_NOVICE));
        EXPECT_FALSE(body.getSkillValue(SKILL_FIRE));
        EXPECT_FALSE(body.knowsSpell(*mm8::engineSpell(2)));
        EXPECT_EQ(body._achievedAwardsBits[promotedAward], roster == 50 || continued);
        EXPECT_FALSE(body._achievedAwardsBits[lichHonoraryAward]);
    }
    const std::array<size_t, 4> native = {0, 7, 11, 3};
    for (size_t index = 0; index < native.size(); ++index) {
        const auto &body = pParty->pCharacters.rosterAt(native[index]);
        const bool wasNecromancer = index % 2 == 0;
        EXPECT_FALSE(body.mm8ClassForm);
        EXPECT_EQ(body.classType, wasNecromancer ? CLASS_MM8_LICH : CLASS_MM8_CLERIC);
        EXPECT_EQ(body.experience, 1000 + index * 100 + (wasNecromancer ? 35000 : 25000));
        EXPECT_EQ(body.health, 17 + index);
        EXPECT_EQ(body.mana, 7);
        EXPECT_EQ(body.uBirthYear, 1150);
        EXPECT_EQ(body.uSkillPoints, 37 + index);
        EXPECT_EQ(body.getSkillValue(SKILL_FIRE), CombinedSkillValue(63, MASTERY_GRANDMASTER));
        const int originalFace = index == 2 ? 1 : 0;
        const int originalVoice = index == 2 ? 0 : 1;
        EXPECT_EQ(body.uCurrentFace, wasNecromancer ? (index == 2 ? 27 : 26) : originalFace);
        EXPECT_EQ(body.uVoiceID, wasNecromancer ? body.uCurrentFace : originalVoice);
        EXPECT_EQ(body.uPrevFace, wasNecromancer ? originalFace : 4);
        EXPECT_EQ(body.uPrevVoiceID, wasNecromancer ? originalVoice : 5);
        EXPECT_EQ(mm8::resistanceWord(body.sResFireBase), wasNecromancer ? 20 : 3);
        EXPECT_EQ(mm8::resistanceWord(body.sResMindBase), wasNecromancer ? 65000 : 7);
        EXPECT_EQ(mm8::resistanceWord(body.sResBodyBase), wasNecromancer ? 65000 : 8);

        EXPECT_EQ(body._achievedAwardsBits[promotedAward], wasNecromancer);
        EXPECT_EQ(body._achievedAwardsBits[lichHonoraryAward], !wasNecromancer || (continued && native[index] == 0));
    }
    EXPECT_FALSE(pParty->_questBits[activeQuest]);
    EXPECT_EQ(pNPCStats->pNPCData[initialNpc].dialogue_1_evt_id, 742);
    EXPECT_EQ(pNPCStats->pNPCData[followupNpc].dialogue_3_evt_id, followupEvent);
    EXPECT_EQ(countItems(), 0);
    EXPECT_EQ(countItems(jar), 0);
    assertVacant(pParty->pCharacters.rosterAt(50).inventory.vacantItem(0), 71, 83);
    assertVacant(pParty->pCharacters.rosterAt(50).inventory.vacantItem(1), 73, 85);
    assertVacant(pParty->pPickedItem, 79, 89);
    EXPECT_EQ(pParty->GetGold(), continued ? 4321 : 10000);
}

void assertPacket(std::string_view file, bool continued) {
    const MM8StagedSession staged(ufs->read(fmt::format("saves/{}", file)), engine->_mm8SessionResources->view());
    EXPECT_TRUE(readMM8SessionOwnerFeatures(staged.originalPacket()).requiresClassForms);
    EXPECT_EQ(staged.party().pCharacters.rosterSize(), 52u);
    EXPECT_EQ(mm8::characterClassIdentity(staged.party().pCharacters.rosterAt(50)), pack_test::promoted());
    EXPECT_EQ(mm8::characterClassIdentity(staged.party().pCharacters.rosterAt(51)), continued ? pack_test::promoted() : pack_test::base());
}

} // namespace

GAME_TEST(MM8LichProfile, DISABLED_WriteProfile) {
    Environment environment(game);
    pack_test::assertOrdinaryProviders(false);
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    createClassProfileHero(game); // Ordinary class/recruit files instantiate the additional bodies through the factory.
    ASSERT_EQ(pParty->pCharacters.rosterSize(), 52u);
    game.runGameRoutine([] {
        for (size_t index = 0; index < pack_test::nativeOrder.size(); ++index) {
            auto &body = pParty->pCharacters.rosterAt(pack_test::nativeOrder[index]);
            ASSERT_FALSE(body.mm8ClassForm);
            body.classType = index % 2 == 0 ? CLASS_MM8_NECROMANCER : CLASS_MM8_CLERIC;
            body.conditions.resetAll();
            body.inventory.clear();
            body.pCharacterBuffs.fill(SpellBuff{});
            body.mm8CharacterBuffs.fill(SpellBuff{});
            body.health = 17 + index;
            body.mana = 7;
            body.uLevel = 10;
            body.experience = 1000 + 100 * index;
            body.uBirthYear = 1150;
            body.uSkillPoints = 37 + index;
            body.setSkillValue(SKILL_FIRE, CombinedSkillValue(63, MASTERY_GRANDMASTER));
            body.setSkillValue(SKILL_REGENERATION, CombinedSkillValue::none());
            body.uCurrentFace = index == 2 ? 1 : 0;
            body.uVoiceID = index == 2 ? 0 : 1;
            body.uSex = index == 2 ? SEX_FEMALE : SEX_MALE;
            body.uPrevFace = 4;
            body.uPrevVoiceID = 5;
            body.sResFireBase = 3;
            body.sResMindBase = 7;
            body.sResBodyBase = 8;
            body._achievedAwardsBits.reset(promotedAward);
            body._achievedAwardsBits.reset(lichHonoraryAward);
        }
        pParty->SetGold(10000, true);
        pack_test::setOrder(pack_test::nativeOrder, 0); // Explicit native party/progression fixture; forms remain factory-owned.
    });
    pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(185));
    pack_test::selectRetained(game, "Alpha");
    game.pressGuiButton("MM8Inn_Hire");
    game.tick();
    ASSERT_EQ(pParty->pCharacters.rosterIdAt(4), 50u);
    EXPECT_EQ(pParty->GetGold(), 10000);
    game.goToGame();
    game.runGameRoutine([] {
        auto item = mm8::addItemById(&pParty->pCharacters.rosterAt(50).inventory, questItem);
        ASSERT_TRUE(item);
        ASSERT_EQ(item.index(), 0);
        item->maxCharges = 71;
        item->mm8RawRecord->setRawByte(MM8ItemByte::MAX_CHARGES, 71);
        item->mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 83);
        auto second = mm8::addItemById(&pParty->pCharacters.rosterAt(50).inventory, jar);
        ASSERT_TRUE(second);
        ASSERT_EQ(second.index(), 1);
        second->maxCharges = 73;
        second->mm8RawRecord->setRawByte(MM8ItemByte::MAX_CHARGES, 73);
        second->mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 85);
    });
    openInitial(game); // Actual original86 ->89 at NPC74/house355/topic0, separate from NPC75 follow-up738.
    game.goToGame();
    saveClassProfile(game, true);
    const auto before = Blob::copy(ufs->read("saves/save000.mm8"));
    enterHouse(game);
    game.runGameRoutine([] {
        ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        mm8::setItemIdIntoNull(&pParty->pPickedItem, jar);
        pParty->pPickedItem.maxCharges = 79;
        pParty->pPickedItem.mm8RawRecord->setRawByte(MM8ItemByte::MAX_CHARGES, 79);
        pParty->pPickedItem.mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 89);
    }); // Late held-source fixture after house input; no stowing before the exact invocation boundary.
    ASSERT_EQ(pParty->pPickedItem.itemId, jar);
    choose(game, initialEvent);
    assertState(false);
    game.goToGame();
    saveClassProfile(game, false);
    assertState(false);
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), before.str());
    assertPacket("save000.mm8", false);
    EXPECT_FALSE(ufs->exists("saves/quicksave0.mm8"));
}

GAME_TEST(MM8LichProfile, DISABLED_ContinueProfile) {
    Environment environment(game);
    pack_test::assertOrdinaryProviders(true);
    const auto source = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto backup = Blob::copy(ufs->read("saves/save000.mm8.bak"));
    loadClassProfile(game, "save000.mm8");
    assertState(false);
    pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(185));
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_3);
    game.tick();
    game.pressGuiButton("MM8Inn_Dismiss");
    game.tick();
    game.pressGuiButton("MM8Inn_Dismiss");
    game.tick();
    ASSERT_EQ(pParty->pCharacters.size(), 4u);
    game.runGameRoutine([] { pParty->SetGold(4321, true); }); // Explicit later-party resource fixture, not a quest reward.
    pack_test::selectRetained(game, "Beta");
    game.pressGuiButton("MM8Inn_Hire");
    game.tick();
    ASSERT_EQ(pParty->pCharacters.size(), 5u);
    EXPECT_TRUE(pParty->pCharacters.mm8FirstHirePaid(51));
    EXPECT_EQ(pParty->GetGold(), 4321);
    game.goToGame();
    game.runGameRoutine([] {
        const std::array<size_t, 5> later = {50, 7, 0, 3, 51};
        pack_test::setOrder(later, 1); // New fifth source satisfies the original final jar branch.
    });
    enterHouse(game, true);
    game.runGameRoutine([] {
        mm8::setItemIdIntoNull(&pParty->pPickedItem, jar);
        pParty->pPickedItem.maxCharges = 79;
        pParty->pPickedItem.mm8RawRecord->setRawByte(MM8ItemByte::MAX_CHARGES, 79);
        pParty->pPickedItem.mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 89);
    }); // Late held-source fixture after original house input.
    choose(game, followupEvent);
    assertState(true);
    game.goToGame();
    game.pressAndReleaseKey(PlatformKey::KEY_F5); // Writer made no quicksave: natural first rotation is quicksave0.
    game.tick(5);
    assertPacket("quicksave0.mm8", true);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), source.str());
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), backup.str());
}

GAME_TEST(MM8LichProfile, DISABLED_VerifyRetainedProfile) {
    Environment environment(game);
    pack_test::assertOrdinaryProviders(true);
    const auto source = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto backup = Blob::copy(ufs->read("saves/save000.mm8.bak"));
    const auto quick = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    loadClassProfile(game, "quicksave0.mm8"); // No identity/provider/learning/party setter after this fresh load.
    assertState(true);
    assertPacket("quicksave0.mm8", true);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), source.str());
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), backup.str());
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), quick.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
}
