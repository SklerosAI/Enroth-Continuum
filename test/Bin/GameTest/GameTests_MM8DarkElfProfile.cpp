#include <array>
#include <cstddef>
#include <string>
#include <string_view>

#include "Testing/Game/GameTest.h"
#include "MM8DarkElfPromotionTestHelpers.h"

#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Snapshots/MM8SessionSchema.h"
#include "Engine/Snapshots/MM8StagedSession.h"

namespace mm8_metadata_profile {
bool additional50Selected();
bool dayProtection50Selected();
void dayProtection50Write(EngineController &game);
void dayProtection50Read(EngineController &game, bool quick);
void additional50(EngineController &game);
void additional50Read(EngineController &game, bool quick);
} // namespace mm8_metadata_profile

namespace {
using dark_elf_test::activeQuest;
using dark_elf_test::choose;
using dark_elf_test::countItems;
using dark_elf_test::enterFollowup;
using dark_elf_test::followupEvent;
using dark_elf_test::initialEvent;
using dark_elf_test::darkElfHonoraryAward;
using dark_elf_test::initialNpc;
using dark_elf_test::followupNpc;
using dark_elf_test::rescue;
using dark_elf_test::completionQuest;
using dark_elf_test::rescueQuest;
using dark_elf_test::promotedAward;
using dark_elf_test::rescueItem;

class Environment {
 public:
    explicit Environment(EngineController &game) : _game(game),
        _fix(engine->config->gameplay.FixMM8EmptyEventTargets.value()), _damage(engine->config->debug.NoDamage.value()) {
        game.goToMainMenu();
        ASSERT_TRUE(mm8::startupSessionProfile());
        ASSERT_FALSE(mm8::testing::hasLoadGameOverride());
        // The disposable authored pack must match the selected original/GF grammar before any saved body is
        // created or read. Default-on D3 requires both the immediate street and relocated native house sites.
        // An older two-site authored manifest is incompatible; never substitute a native/global fallback.
        const auto *bindings = engine->_mm8SessionResources->promotionQuestBindings();
        ASSERT_NE(bindings, nullptr);
        const auto &profile = mm8::promotionQuestFamilyProfile(mm8::PromotionQuestFamily::DARK_ELF, &engine->_globalEventMap);
        for (const auto &route : {profile.initial, profile.followup}) {
            for (const auto &site : route.sites) {
                const mm8::PromotionQuestScope selected{GameTitle::MM8, EVT_SOURCE_GLOBAL, route.eventId, site.nativeNpcId,
                    site.surface, site.surfaceHouseId, site.npcHouseId, site.loadedMapId, site.topicSlot, std::string(site.mapFilename)};
                EXPECT_EQ(bindings->resolve(selected, engine->_globalEventMap, pack_test::base()).role,
                          mm8::PromotionQuestRole::PROMOTION_QUEST_ROLE_PROMOTE);
            }
        }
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
    const auto &expectedOrder = continued ? pack_test::followupOrder : initial;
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
        EXPECT_FALSE(body._achievedAwardsBits[darkElfHonoraryAward]);
    }
    const std::array<size_t, 4> native = {0, 7, 11, 3};
    for (size_t index = 0; index < native.size(); ++index) {
        const auto &body = pParty->pCharacters.rosterAt(native[index]);
        const bool wasDarkElf = index % 2 == 0;
        EXPECT_FALSE(body.mm8ClassForm);
        EXPECT_EQ(body.classType, wasDarkElf ? CLASS_MM8_PATRIARCH : CLASS_MM8_NECROMANCER);
        EXPECT_EQ(body.experience, 1000 + index * 100 + (wasDarkElf ? 35000 : 25000));
        EXPECT_EQ(body.health, 17 + index);
        EXPECT_EQ(body.mana, 7);
        EXPECT_EQ(body.uBirthYear, 1150);
        EXPECT_EQ(body.uSkillPoints, 37 + index);
        EXPECT_EQ(body.getSkillValue(SKILL_FIRE), CombinedSkillValue(63, MASTERY_GRANDMASTER));
        EXPECT_EQ(body._achievedAwardsBits[promotedAward], wasDarkElf);
        EXPECT_EQ(body._achievedAwardsBits[darkElfHonoraryAward], !wasDarkElf || (continued && native[index] == 0));
    }
    EXPECT_FALSE(pParty->_questBits[activeQuest]);
    EXPECT_TRUE(pParty->_questBits[completionQuest]);
    EXPECT_TRUE(pParty->_questBits[rescueQuest]);
    EXPECT_EQ(pNPCStats->pNPCData[initialNpc].dialogue_2_evt_id, 38);
    EXPECT_EQ(pNPCStats->pNPCData[followupNpc].dialogue_3_evt_id, followupEvent);
    EXPECT_EQ(countItems(), 0);
    assertVacant(pParty->pCharacters.rosterAt(0).inventory.vacantItem(0), 71, 83);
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

GAME_TEST(MM8DarkElfProfile, DISABLED_WriteProfile) {
    if (mm8_metadata_profile::dayProtection50Selected()) {
        ASSERT_NO_FATAL_FAILURE(mm8_metadata_profile::dayProtection50Write(game));
        return;
    }
    if (mm8_metadata_profile::additional50Selected()) {
        ASSERT_NO_FATAL_FAILURE(mm8_metadata_profile::additional50(game));
        return;
    }
    Environment environment(game);
    pack_test::assertOrdinaryProviders(false);
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    createClassProfileHero(game); // Ordinary class/recruit files instantiate the additional bodies through the factory.
    ASSERT_EQ(pParty->pCharacters.rosterSize(), 52u);
    game.runGameRoutine([] {
        for (size_t index = 0; index < pack_test::nativeOrder.size(); ++index) {
            auto &body = pParty->pCharacters.rosterAt(pack_test::nativeOrder[index]);
            ASSERT_FALSE(body.mm8ClassForm);
            body.classType = index % 2 == 0 ? CLASS_MM8_DARK_ELF : CLASS_MM8_NECROMANCER;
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
            body._achievedAwardsBits.reset(promotedAward);
            body._achievedAwardsBits.reset(darkElfHonoraryAward);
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
        auto item = mm8::addItemById(&pParty->pCharacters.rosterAt(0).inventory, rescueItem);
        ASSERT_TRUE(item);
        ASSERT_EQ(item.index(), 0);
        item->maxCharges = 71;
        item->mm8RawRecord->setRawByte(MM8ItemByte::MAX_CHARGES, 71);
        item->mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 83);
        pParty->_questBits.set(activeQuest);
    });
    saveClassProfile(game, true);
    const auto before = Blob::copy(ufs->read("saves/save000.mm8"));
    rescue(game); // Selected native statue input consumes the prepared item and opens the actual street owner.
    game.runGameRoutine([] {
        ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        mm8::setItemIdIntoNull(&pParty->pPickedItem, rescueItem);
        pParty->pPickedItem.maxCharges = 79;
        pParty->pPickedItem.mm8RawRecord->setRawByte(MM8ItemByte::MAX_CHARGES, 79);
        pParty->pPickedItem.mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 89);
        pParty->pPickedItem.Reset(); // Explicit vacant-cursor metadata; the reward has no item-removal step.
    }); // The rescue is complete; these vacant bytes must survive the independent reward invocation.
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    choose(game, initialEvent);
    assertState(false);
    game.goToGame();
    saveClassProfile(game, false);
    assertState(false);
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), before.str());
    assertPacket("save000.mm8", false);
    EXPECT_FALSE(ufs->exists("saves/quicksave0.mm8"));
}

GAME_TEST(MM8DarkElfProfile, DISABLED_ContinueProfile) {
    if (mm8_metadata_profile::dayProtection50Selected()) {
        ASSERT_NO_FATAL_FAILURE(mm8_metadata_profile::dayProtection50Read(game, false));
        return;
    }
    if (mm8_metadata_profile::additional50Selected()) {
        ASSERT_NO_FATAL_FAILURE(mm8_metadata_profile::additional50Read(game, false));
        return;
    }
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
        pack_test::setOrder(pack_test::followupOrder, 1);
        pParty->_questBits.set(activeQuest); // Explicit later quest state; the successful733 invocation clears it.
    });
    enterFollowup(game);
    choose(game, followupEvent);
    assertState(true);
    game.goToGame();
    game.pressAndReleaseKey(PlatformKey::KEY_F5); // Writer made no quicksave: natural first rotation is quicksave0.
    game.tick(5);
    assertPacket("quicksave0.mm8", true);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), source.str());
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), backup.str());
}

GAME_TEST(MM8DarkElfProfile, DISABLED_VerifyRetainedProfile) {
    if (mm8_metadata_profile::dayProtection50Selected()) {
        ASSERT_NO_FATAL_FAILURE(mm8_metadata_profile::dayProtection50Read(game, true));
        return;
    }
    if (mm8_metadata_profile::additional50Selected()) {
        ASSERT_NO_FATAL_FAILURE(mm8_metadata_profile::additional50Read(game, true));
        return;
    }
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
