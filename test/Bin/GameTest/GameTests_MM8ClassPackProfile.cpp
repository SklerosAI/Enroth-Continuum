#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ClassPackTestHelpers.h"

#include "Engine/AssetsManager.h"
#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/MM8/MM8CustomRecruits.h"
#include "Engine/MM8/MM8MasteryTraining.h"
#include "Engine/MM8/MM8QuestMutationSource.h"
#include "Engine/MM8/MM8SessionCompatibility.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/Snapshots/MM8ClassFormState.h"
#include "Engine/Snapshots/MM8ExtendedRoster.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Snapshots/MM8NpcState.h"
#include "Engine/Snapshots/MM8PartyRecord.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Engine/Snapshots/MM8SessionSchema.h"
#include "Engine/Snapshots/MM8StagedSession.h"
#include "Engine/Spells/SpellEnums.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Timer.h"

#include "GUI/GUIFont.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/UICharacter.h"

#include "Library/Platform/Application/PlatformApplication.h"

#include "Utility/Memory/Blob.h"
#include "Utility/ScopeGuard.h"

namespace {

// All providers come from the exact startup profile's ordinary files. No selected-bundle replacement, form
// attachment setter, fabricated NPC/event, load override or alternative factory appears in this family.
class PackEnvironment {
 public:
    explicit PackEnvironment(EngineController &game) : _game(game), _fix(engine->config->gameplay.FixMM8EmptyEventTargets.value()),
        _damage(engine->config->debug.NoDamage.value()) {
        _game.goToMainMenu();
        ASSERT_TRUE(mm8::startupSessionProfile());
        ASSERT_FALSE(mm8::testing::hasLoadGameOverride());
        engine->config->gameplay.FixMM8EmptyEventTargets.setValue(true);
        engine->config->debug.NoDamage.setValue(true); // Persistence/service isolation, not walking/combat acceptance.
    }
    ~PackEnvironment() {
        _game.goToMainMenu();
        engine->config->gameplay.FixMM8EmptyEventTargets.setValue(_fix);
        engine->config->debug.NoDamage.setValue(_damage);
    }
 private:
    EngineController &_game;
    bool _fix;
    bool _damage;
};

void assertNativeBackup() {
    const MM8StagedSession native(ufs->read("saves/save000.mm8.bak"), engine->_mm8SessionResources->view());
    EXPECT_EQ(native.party().pCharacters.rosterSize(), 50u);
    EXPECT_FALSE(readMM8SessionOwnerFeatures(native.originalPacket()).requiresClassForms);
    for (const auto &character : native.party().pCharacters.roster())
        EXPECT_FALSE(character.mm8ClassForm);
}

void assertClassOwner(const MM8StagedSession &session) {
    EXPECT_TRUE(readMM8SessionOwnerFeatures(session.originalPacket()).requiresClassForms);
    MM8ClassFormState forms;
    decodeMM8ClassFormState(session.originalPacket().read(MM8_CLASS_FORM_STATE_ENTRY), GameTitle::MM8, &forms);
    ASSERT_EQ(forms.characters.size(), 52u);
    const MM8PartyRecord native(session.originalPacket().read("party.bin"));
    MM8ExtendedRoster extra;
    decodeMM8ExtendedRoster(session.originalPacket().read(MM8_EXTENDED_ROSTER_ENTRY), GameTitle::MM8, &extra);
    ASSERT_EQ(extra.characters.size(), 2u);
    for (size_t roster = 0; roster < 52; ++roster) {
        const auto &character = session.party().pCharacters.rosterAt(roster);
        const auto &binding = session.party().pCharacters.mm8BindingForRoster(roster);
        const auto row = std::ranges::find(forms.characters, binding.instanceId, &MM8ClassFormBinding::instanceId);
        ASSERT_NE(row, forms.characters.end());
        const auto identity = mm8::characterClassIdentity(character);
        EXPECT_EQ(row->nativeShadow, identity.nativeShadow);
        EXPECT_EQ(row->form, identity.form);
        EXPECT_EQ(mm8::nativeClass(roster < 50 ? native.character(roster).classType() : extra.characters[roster - 50].body.classType()),
            identity.nativeShadow);
    }
}

void assertVacant(const Item &item, int maximum, int padding) {
    EXPECT_EQ(item.itemId, ITEM_NULL);
    EXPECT_EQ(item.maxCharges, maximum);
    ASSERT_TRUE(item.mm8RawRecord);
    EXPECT_FALSE(item.mm6RawRecord);
    for (size_t byte = 0; byte < MM8ItemRecord::byteSize; ++byte)
        EXPECT_EQ(std::to_integer<int>(item.mm8RawRecord->bytes()[byte]), byte == 25 ? maximum : byte == 27 ? padding : 0) << byte;
}

void assertUnchangedBody(const Character &actual, const Character &before) {
    EXPECT_EQ(actual.classType, before.classType);
    EXPECT_EQ(actual.mm8ClassForm, before.mm8ClassForm);
    EXPECT_EQ(actual.name, before.name);
    EXPECT_EQ(actual.health, before.health);
    EXPECT_EQ(actual.mana, before.mana);
    EXPECT_EQ(actual.experience, before.experience);
    EXPECT_EQ(actual.uLevel, before.uLevel);
    EXPECT_EQ(actual.uBirthYear, before.uBirthYear);
    EXPECT_EQ(actual.uSkillPoints, before.uSkillPoints);
    EXPECT_EQ(actual._achievedAwardsBits, before._achievedAwardsBits);
    EXPECT_TRUE(mm8::sameQuestInventorySource(actual.inventory, before.inventory));
    for (int skill = 0; skill < 39; ++skill)
        EXPECT_EQ(actual.getSkillValue(*mm8::engineSkill(skill)), before.getSkillValue(*mm8::engineSkill(skill)));
    for (int spell = 1; spell <= 132; ++spell)
        if (const auto id = mm8::engineSpell(spell))
            EXPECT_EQ(actual.knowsSpell(*id), before.knowsSpell(*id));
}

void assertPackState(const Party &party, bool followed) {
    ASSERT_EQ(party.pCharacters.rosterSize(), 52u);
    ASSERT_EQ(party.pCharacters.size(), 5u);
    EXPECT_EQ(party.pCharacters.mm8RosterForInstance(pack_test::alphaId), 50u);
    EXPECT_EQ(party.pCharacters.mm8RosterForInstance(pack_test::betaId), 51u);
    EXPECT_FALSE(party.pCharacters.mm8RosterForInstance("test.pack:aardvark"));
    const auto &order = followed ? pack_test::followupOrder : pack_test::initialOrder;
    for (size_t slot = 0; slot < 5; ++slot)
        EXPECT_EQ(party.pCharacters.rosterIdAt(slot), order[slot]);
    EXPECT_EQ(party.GetGold(), followed ? 4271 : 4321);
    EXPECT_FALSE(party._questBits[activePromotionQuest]);
    EXPECT_TRUE(party._questBits[visiblePromotionTopic]);
    EXPECT_TRUE(party.pCharacters.mm8FirstHirePaid(50));
    EXPECT_EQ(party.pCharacters.mm8FirstHirePaid(51), followed);
    const auto &alpha = party.pCharacters.rosterAt(50);
    const auto &beta = party.pCharacters.rosterAt(51);
    EXPECT_EQ(mm8::characterClassIdentity(alpha), pack_test::promoted());
    EXPECT_EQ(mm8::characterClassIdentity(beta), followed ? pack_test::promoted() : pack_test::base());
    EXPECT_EQ(alpha.name, "Alpha");
    EXPECT_EQ(beta.name, "Beta");
    EXPECT_EQ(alpha.uLevel, 4);
    EXPECT_EQ(beta.uLevel, 4);
    EXPECT_EQ(alpha.uBirthYear, 1156);
    EXPECT_EQ(beta.uBirthYear, 1156);
    EXPECT_EQ(alpha.health, 19);
    EXPECT_EQ(alpha.mana, 20);
    EXPECT_EQ(beta.health, 19);
    EXPECT_EQ(beta.mana, 20);
    EXPECT_EQ(alpha.uSkillPoints, 96); //100 minus2+3+4 rank costs, plus5 for the actual level4 training.
    EXPECT_EQ(beta.uSkillPoints, 100);
    EXPECT_EQ(alpha.experience, 56000u); // Explicit6000 training prerequisite, then native50000 reward.
    EXPECT_EQ(beta.experience, 10000u);
    EXPECT_EQ(alpha.getSkillValue(SKILL_FIRE), CombinedSkillValue(4, MASTERY_EXPERT));
    EXPECT_EQ(beta.getSkillValue(SKILL_FIRE), CombinedSkillValue::none());
    EXPECT_TRUE(alpha.knowsSpell(SPELL_FIRE_TORCH_LIGHT));
    EXPECT_FALSE(beta.knowsSpell(SPELL_FIRE_TORCH_LIGHT));
    EXPECT_TRUE(alpha._achievedAwardsBits[promotionAward]);
    EXPECT_EQ(beta._achievedAwardsBits[promotionAward], followed);
    EXPECT_FALSE(alpha._achievedAwardsBits[honoraryAward]); // Follow-up excludes its first occupied member.
    for (size_t roster : {size_t{0}, size_t{7}, size_t{11}, size_t{3}}) {
        const auto &member = party.pCharacters.rosterAt(roster);
        const bool knight = roster == 0 || roster == 11;
        EXPECT_FALSE(member.mm8ClassForm);
        EXPECT_EQ(member.classType, knight ? CLASS_MM8_CHAMPION : CLASS_MM8_NECROMANCER);
        EXPECT_EQ(member.experience, 1000u + roster * 100 + (knight ? 50000 : 35000));
        EXPECT_EQ(member._achievedAwardsBits[promotionAward], knight);
        EXPECT_EQ(member._achievedAwardsBits[honoraryAward], !knight || (followed && roster == 0));
    }
    const auto artifact = alpha.inventory.entry(ITEM_SLOT_MAIN_HAND);
    ASSERT_TRUE(artifact);
    EXPECT_EQ(artifact->itemId, static_cast<ItemId>(504));
    EXPECT_EQ(alpha.getSkillValue(SKILL_AXE), CombinedSkillValue::novice());
    EXPECT_EQ(beta.getSkillValue(SKILL_AXE), CombinedSkillValue::novice());
    EXPECT_EQ(alpha.getSkillValue(SKILL_SWORD), CombinedSkillValue::none());
    const auto vacant = alpha.inventory.vacantItem(0); // The artifact occupies its own retained physical record.
    assertVacant(vacant, 71, 83);
    assertVacant(party.pPickedItem, 79, 89);
}

void assertPacket(std::string_view slot, bool followed) {
    const auto candidate = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), slot,
        engine->_mm8SessionResources->view());
    ASSERT_TRUE(candidate);
    EXPECT_FALSE(candidate->fromBackup);
    assertPackState(candidate->session->party(), followed);
    assertClassOwner(*candidate->session);
    EXPECT_EQ(candidate->session->npcs().records[promotionNpc].dialogue_3_evt_id, recurringPromotionTopic);
    EXPECT_EQ(candidate->session->npcs().records[relocatedPromotionNpc].dialogue_3_evt_id, recurringPromotionTopic);
    const MM8StagedSession baseline(ufs->read("saves/save000.mm8.bak"), engine->_mm8SessionResources->view());
    for (size_t roster = 0; roster < 50; ++roster)
        if (std::ranges::find(pack_test::nativeOrder, roster) == pack_test::nativeOrder.end())
            assertUnchangedBody(candidate->session->party().pCharacters.rosterAt(roster), baseline.party().pCharacters.rosterAt(roster));
}

void assertTopics() {
    EXPECT_EQ(pNPCStats->pNPCData[promotionNpc].dialogue_3_evt_id, recurringPromotionTopic);
    EXPECT_EQ(pNPCStats->pNPCData[relocatedPromotionNpc].dialogue_3_evt_id, recurringPromotionTopic);
}

void initializeNativeParty() {
    for (size_t roster : pack_test::nativeOrder) {
        auto &member = pParty->pCharacters.rosterAt(roster);
        ASSERT_FALSE(member.mm8ClassForm);
        member.classType = roster == 0 || roster == 11 ? CLASS_MM8_KNIGHT : CLASS_MM8_NECROMANCER;
        member.inventory.clear();
        member.conditions.resetAll();
        member.pCharacterBuffs.fill(SpellBuff{});
        member.mm8CharacterBuffs.fill(SpellBuff{});
        member.health = 30;
        member.mana = 0;
        member.experience = 1000 + roster * 100;
        member._achievedAwardsBits.reset(promotionAward);
        member._achievedAwardsBits.reset(honoraryAward);
    }
    pack_test::setOrder(pack_test::nativeOrder, 0);
    pParty->SetGold(100000);
}

void prepareQuestItems() {
    auto &alpha = pParty->pCharacters.rosterAt(50);
    alpha.health = 19; // Explicit wounds restored after service training's legitimate refill.
    alpha.mana = 20;
    pParty->pPartyBuffs.fill(SpellBuff{}); // End the observed TorchLight presentation before the persistence fixture.
    auto item = alpha.inventory.find(promotionItem); // Reserved before the actual artifact equip used physical slot1.
    ASSERT_TRUE(item);
    ASSERT_EQ(item.index(), 0);
    item->maxCharges = 71;
    item->mm8RawRecord->setRawByte(MM8ItemByte::MAX_CHARGES, 71);
    item->mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 83);
    mm8::setItemIdIntoNull(&pParty->pPickedItem, promotionItem);
    pParty->pPickedItem.maxCharges = 79;
    pParty->pPickedItem.mm8RawRecord->setRawByte(MM8ItemByte::MAX_CHARGES, 79);
    pParty->pPickedItem.mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 89);
    pParty->_questBits.set(activePromotionQuest);
    pParty->_questBits.set(visiblePromotionTopic);
    pParty->_questBits.reset(static_cast<QuestBit>(21));
    pParty->_questBits.reset(static_cast<QuestBit>(22));
    pParty->SetGold(4321);
    pParty->SetFood(20);
}

std::pair<int, int> exercisePackServices(EngineController &game) {
    game.goToInventory(4); // Actual fifth portrait/key path; Alpha's registered form came from the admission factory.
    ASSERT_EQ(pParty->pCharacters.rosterIdAt(pParty->activeCharacterIndex()), 50u);
    game.pressGuiButton("CharacterWindow_Stats");
    game.tick();
    ASSERT_EQ(current_character_screen_window, WINDOW_CHARACTER_STATS);
    const std::pair sheetMaxima = {pParty->activeCharacter().GetMaxHealth(), pParty->activeCharacter().GetMaxMana()};
    EXPECT_EQ(localization->className(pParty->activeCharacter()), "Pack arcanist");
    const auto &catalog = *engine->_mm8SessionResources->view().classForms;
    EXPECT_EQ(catalog.resolve(4).rules.masteryCaps[12], 0); // The Knight shadow cannot buy Fire.
    EXPECT_GT(catalog.resolve(4).rules.masteryCaps[1], 0);
    EXPECT_EQ(pParty->activeCharacter().maxSkillMastery(SKILL_FIRE), MASTERY_GRANDMASTER);
    EXPECT_EQ(pParty->activeCharacter().maxSkillMastery(SKILL_SWORD), MASTERY_NONE);
    EXPECT_EQ(pParty->activeCharacter().getSkillValue(SKILL_FIRE), CombinedSkillValue::none());

    pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(139)); // Cures and Curses teaches real Fire.
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_5);
    game.tick();
    pack_test::pressHouseDialogue(game, DIALOGUE_LEARN_SKILLS);
    const auto gold = pParty->GetGold();
    pack_test::pressHouseDialogue(game, DIALOGUE_LEARN_FIRE);
    EXPECT_LT(pParty->GetGold(), gold);
    EXPECT_EQ(pParty->activeCharacter().getSkillValue(SKILL_FIRE), CombinedSkillValue::novice());
    game.goToGame();
    game.goToInventory(4);
    game.pressGuiButton("CharacterWindow_Skills");
    game.tick();
    EXPECT_TRUE(std::ranges::none_of(pGUIWindow_CurrentMenu->vButtons, [](const GUIButton *button) {
        return button->id == "CharacterSkill_1"; // Forbidden Sword has no purchasable learned row.
    }));
    for (int rank = 2; rank <= 4; ++rank) {
        game.pressGuiButton("CharacterSkill_12");
        game.tick();
        EXPECT_EQ(pParty->activeCharacter().getSkillValue(SKILL_FIRE), CombinedSkillValue::novice(rank));
    }
    EXPECT_EQ(pParty->activeCharacter().uSkillPoints, 91);

    int npcId = -1;
    int teacherSlot = -1;
    for (size_t index = 0; index < pNPCStats->pNPCData.size() && npcId < 0; ++index) {
        const auto &npc = pNPCStats->pNPCData[index];
        const std::array events = {npc.dialogue_1_evt_id, npc.dialogue_2_evt_id, npc.dialogue_3_evt_id,
            npc.dialogue_4_evt_id, npc.dialogue_5_evt_id, npc.dialogue_6_evt_id};
        const auto found = std::ranges::find(events, 336u);
        if (found != events.end()) {
            npcId = static_cast<int>(index);
            teacherSlot = static_cast<int>(found - events.begin());
        }
    }
    ASSERT_GE(npcId, 0);
    pack_test::enterOutdoorHouse(game, "out02.odm", pNPCStats->pNPCData[npcId].house);
    const auto npc = std::ranges::find(houseNpcs, &pNPCStats->pNPCData[npcId], &HouseNpcDesc::npc);
    ASSERT_NE(npc, houseNpcs.end());
    const int npcIndex = static_cast<int>(npc - houseNpcs.begin());
    if (currentHouseNpc != npcIndex) {
        game.pressGuiButton(fmt::format("House_Npc{}", npcIndex));
        game.tick();
    }
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_5);
    game.tick();
    pack_test::pressHouseDialogue(game, static_cast<DialogueId>(std::to_underlying(DIALOGUE_SCRIPTED_LINE_1) + teacherSlot));
    const auto beforeTeacher = pParty->GetGold();
    pack_test::pressHouseDialogue(game, DIALOGUE_MASTERY_TEACHER_LEARN);
    EXPECT_EQ(pParty->activeCharacter().getSkillValue(SKILL_FIRE), CombinedSkillValue(4, MASTERY_EXPERT));
    EXPECT_EQ(pParty->GetGold(), beforeTeacher - mm8::masteryTrainingRules().fees[12][0]);
    EXPECT_EQ(pParty->activeCharacter().uSkillPoints, 91);

    game.goToGame();
    EXPECT_FALSE(pParty->pCharacters.rosterAt(50).knowsSpell(SPELL_FIRE_TORCH_LIGHT));
    game.runGameRoutine([&] {
        // Explicit owned book fixture. Its ordinary reading/casting is tested; random guild-stock acquisition is not.
        mm8::setItemIdIntoNull(&pParty->pPickedItem, ITEM_SPELLBOOK_TORCH_LIGHT);
    });
    game.pressAndReleaseButton(BUTTON_RIGHT, mm8HudPortraitPosition(4) + Pointi(31, 40));
    game.tick();
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_TRUE(pParty->pCharacters.rosterAt(50).knowsSpell(SPELL_FIRE_TORCH_LIGHT));
    const int mana = pParty->pCharacters.rosterAt(50).mana;
    game.castSpell(4, SPELL_FIRE_TORCH_LIGHT);
    game.tick(2); // Book confirmation queues casting for the next world frame after closing the window.
    EXPECT_TRUE(pParty->pPartyBuffs[PARTY_BUFF_TORCHLIGHT].Active());
    EXPECT_LT(pParty->pCharacters.rosterAt(50).mana, mana);

    game.goToGame();
    ASSERT_EQ(pParty->pCharacters.rosterAt(50).experience, 6000u); // Ordinary factory progression, not a granted service result.
    game.teleportTo(pMapTable->GetMapInfo("out01.odm"), Vec3f(12872, 4680, 736), 90);
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_5);
    game.tick();
    const int oldLevel = pParty->activeCharacter().uLevel;
    const int oldPoints = pParty->activeCharacter().uSkillPoints;
    const auto beforeTraining = pParty->GetGold();
    const int price = oldLevel * houseTable[window_SpeakInHouse->houseId()].fPriceMultiplier * 7;
    pack_test::pressHouseDialogue(game, DIALOGUE_TRAINING_HALL_TRAIN);
    EXPECT_EQ(pParty->activeCharacter().uLevel, oldLevel + 1);
    EXPECT_EQ(pParty->activeCharacter().uSkillPoints, oldPoints + (oldLevel + 1) / 10 + 5);
    EXPECT_EQ(pParty->GetGold(), beforeTraining - price);
    EXPECT_EQ(pParty->activeCharacter().uSkillPoints, 96);

    game.goToGame();
    game.runGameRoutine([&] {
        // Reserve hand-in physical slot0 before the equipment allocator selects its next free owner.
        auto item = mm8::addItemById(&pParty->pCharacters.rosterAt(50).inventory, promotionItem);
        ASSERT_TRUE(item);
        ASSERT_EQ(item.index(), 0);
        mm8::setItemIdIntoNull(&pParty->pPickedItem, static_cast<ItemId>(504));
    });
    game.goToInventory(4);
    EXPECT_TRUE(pParty->activeCharacter().CanEquip_RaceAndAlignmentCheck(static_cast<ItemId>(504)));
    EXPECT_FALSE(pParty->activeCharacter().CanEquip_RaceAndAlignmentCheck(static_cast<ItemId>(515)));
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(540, 180));
    game.tick();
    const auto artifact = pParty->activeCharacter().inventory.entry(ITEM_SLOT_MAIN_HAND);
    ASSERT_TRUE(artifact);
    EXPECT_EQ(artifact->itemId, static_cast<ItemId>(504));
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    const CharacterInventory equipped = pParty->activeCharacter().inventory;
    game.runGameRoutine([&] { mm8::setItemIdIntoNull(&pParty->pPickedItem, static_cast<ItemId>(515)); });
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(540, 180));
    game.tick();
    EXPECT_EQ(pParty->pPickedItem.itemId, static_cast<ItemId>(515));
    EXPECT_TRUE(mm8::sameQuestInventorySource(pParty->activeCharacter().inventory, equipped));
    game.runGameRoutine([&] { (void)pParty->takeHoldingItem(); }); // Retire this explicit rejected-item fixture.
    game.goToGame();
    return sheetMaxima;
}

} // namespace

GAME_TEST(MM8ClassPackProfile, DISABLED_WriteNativeBaseline) {
    PackEnvironment environment(game);
    ASSERT_TRUE(ufs->exists("mods/mm8/classes.json"));
    ASSERT_NE(engine->_mm8SessionResources->view().customRecruits, nullptr);
    EXPECT_TRUE(engine->_mm8SessionResources->view().customRecruits->instances().empty());
    createClassProfileHero(game);
    ASSERT_EQ(pParty->pCharacters.rosterSize(), 50u);
    saveClassProfile(game, true);
    const auto candidate = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), "save000.mm8",
        engine->_mm8SessionResources->view());
    ASSERT_TRUE(candidate);
    EXPECT_FALSE(candidate->fromBackup);
    EXPECT_EQ(candidate->session->party().pCharacters.rosterSize(), 50u);
    EXPECT_FALSE(readMM8SessionOwnerFeatures(candidate->session->originalPacket()).requiresClassForms);
}

GAME_TEST(MM8ClassPackProfile, DISABLED_WriteProfile) {
    PackEnvironment environment(game);
    pack_test::assertOrdinaryProviders(false);
    const auto nativeBytes = Blob::copy(ufs->read("saves/save000.mm8"));
    loadClassProfile(game, "save000.mm8");
    ASSERT_EQ(pParty->pCharacters.rosterSize(), 50u);
    pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(185));
    game.pressGuiButton("MM8Inn_ConfiguredRecruits");
    game.tick();
    auto text = tapes.drawnTexts();
    test.startTaping();
    pack_test::selectConfigured(game, pack_test::alphaId);
    pack_test::selectConfigured(game, pack_test::betaId);
    test.stopTaping();
    EXPECT_TRUE(std::ranges::any_of(text.flatten(), [](const DrawnText &line) {
        return line.position == Pointi(200, 168) && line.text == "Pack arcanist";
    }));
    game.pressGuiButton("MM8Inn_AddToCampaign");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_SAVEGAME);
    ASSERT_EQ(saveLoadMenu()->selectedSlot().fileName, "save000.mm8");
    game.pressGuiButton("SaveMenu_Save");
    game.tick(8);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_EQ(pParty->pCharacters.rosterSize(), 52u);
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), nativeBytes.str());
    assertNativeBackup();
    const auto admitted = Blob::copy(ufs->read("saves/save000.mm8"));
    {
        const MM8StagedSession admission(admitted, engine->_mm8SessionResources->view());
        assertClassOwner(admission);
        EXPECT_EQ(mm8::characterClassIdentity(admission.party().pCharacters.rosterAt(50)), pack_test::base());
        EXPECT_EQ(mm8::characterClassIdentity(admission.party().pCharacters.rosterAt(51)), pack_test::base());
    }
    game.runGameRoutine(initializeNativeParty);
    pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(185));
    pack_test::selectRetained(game, "Alpha");
    const auto gold = pParty->GetGold();
    game.pressGuiButton("MM8Inn_Hire");
    game.tick();
    ASSERT_EQ(pParty->pCharacters.size(), 5u);
    EXPECT_EQ(pParty->pCharacters.rosterIdAt(4), 50u);
    EXPECT_EQ(pParty->GetGold(), gold - 50);
    EXPECT_TRUE(pParty->pCharacters.mm8FirstHirePaid(50));
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_5);
    game.tick();
    game.pressGuiButton("MM8Inn_Dismiss");
    game.tick();
    game.pressGuiButton("MM8Inn_Dismiss");
    game.tick();
    ASSERT_EQ(pParty->pCharacters.size(), 4u);
    pack_test::selectRetained(game, "Alpha");
    const auto rehireGold = pParty->GetGold();
    game.pressGuiButton("MM8Inn_Hire");
    game.tick();
    EXPECT_EQ(pParty->GetGold(), rehireGold);
    EXPECT_EQ(mm8::characterClassIdentity(pParty->pCharacters.rosterAt(50)), pack_test::base());
    test.startTaping();
    const auto sheetMaxima = exercisePackServices(game);
    test.stopTaping();
    const auto serviceText = text.flatten();
    EXPECT_TRUE(std::ranges::any_of(serviceText, [](const DrawnText &line) {
        return line.position == Pointi(26, 18) && line.text.find("Pack arcanist") != std::string::npos;
    }));
    for (const auto [label, maximum] : {std::pair{LSTR_HIT_POINTS, sheetMaxima.first}, std::pair{LSTR_SPELL_POINTS, sheetMaxima.second}})
        EXPECT_TRUE(std::ranges::any_of(serviceText, [&](const DrawnText &line) {
            return line.position.x == 26 && line.text.starts_with(localization->str(label)) &&
                line.text.find(fmt::format("\t185{}\n", maximum)) != std::string::npos;
        }));
    game.runGameRoutine(prepareQuestItems);
    enterAuthoredPromotionHouse(game);
    const auto time = pParty->GetPlayingTime();
    pressPromotionChoice(game, initialPromotionTopic);
    assertPackState(*pParty, false);
    assertTopics();
    EXPECT_EQ(pParty->GetPlayingTime(), time);
    game.goToGame();
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick(5);
    assertPacket("quicksave0.mm8", false);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), admitted.str());
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), nativeBytes.str());
}

GAME_TEST(MM8ClassPackProfile, DISABLED_ContinueProfile) {
    PackEnvironment environment(game);
    pack_test::assertOrdinaryProviders(true);
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto backup = Blob::copy(ufs->read("saves/save000.mm8.bak"));
    const auto writerQuick = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    loadClassProfile(game, "quicksave0.mm8");
    assertPackState(*pParty, false);
    assertTopics();
    EXPECT_THROW(retainMM8NewSessionBacking(*pParty), Exception);
    pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(185));
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_3); // Native11 is an explicit historical party fixture, now dismissed normally.
    game.tick();
    ASSERT_EQ(pParty->pCharacters.rosterIdAt(pParty->activeCharacterIndex()), 11u);
    game.pressGuiButton("MM8Inn_Dismiss");
    game.tick();
    game.pressGuiButton("MM8Inn_Dismiss");
    game.tick();
    pack_test::selectRetained(game, "Beta"); // Saved factory name wins over the changed startup default.
    game.pressGuiButton("MM8Inn_Hire");
    game.tick();
    EXPECT_TRUE(pParty->pCharacters.mm8FirstHirePaid(51));
    EXPECT_EQ(pParty->GetGold(), 4271);
    game.runGameRoutine([&] { pack_test::setOrder(pack_test::followupOrder, 1); });
    const auto before = std::make_unique<Party>(*pParty);
    enterAuthoredPromotionHouse(game);
    pressPromotionChoice(game, recurringPromotionTopic);
    assertPackState(*pParty, true);
    assertTopics();
    for (size_t roster = 0; roster < 52; ++roster) {
        EXPECT_EQ(pParty->pCharacters.rosterAt(roster).experience, before->pCharacters.rosterAt(roster).experience);
        EXPECT_TRUE(mm8::sameQuestInventorySource(pParty->pCharacters.rosterAt(roster).inventory,
            before->pCharacters.rosterAt(roster).inventory));
    }
    game.goToGame();
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick(5);
    assertPacket("quicksave1.mm8", true); // Ordinary INI-backed rotation advances naturally in this fresh process.
    assertPacket("quicksave0.mm8", false);
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), writerQuick.str());
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), backup.str());
}

GAME_TEST(MM8ClassPackProfile, DISABLED_VerifyRetainedProfile) {
    PackEnvironment environment(game);
    pack_test::assertOrdinaryProviders(true);
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto backup = Blob::copy(ufs->read("saves/save000.mm8.bak"));
    const auto writerQuick = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    const auto quick = Blob::copy(ufs->read("saves/quicksave1.mm8"));
    loadClassProfile(game, "quicksave1.mm8");
    assertPackState(*pParty, true);
    assertTopics();
    assertPacket("quicksave1.mm8", true);
    assertNativeBackup();
    EXPECT_THROW(retainMM8NewSessionBacking(*pParty), Exception);
    const auto retained = retainMM8SessionPacket(*pParty);
    ASSERT_TRUE(retained);
    EXPECT_TRUE(readMM8SessionOwnerFeatures(*retained).requiresClassForms);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), backup.str());
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), writerQuick.str());
    EXPECT_EQ(ufs->read("saves/quicksave1.mm8").str(), quick.str());
}

GAME_TEST(MM8ClassPackProfile, DISABLED_LoadWithoutQuestBindings) {
    PackEnvironment environment(game);
    pack_test::assertOrdinaryProviders(true, false);
    EXPECT_FALSE(ufs->exists("mods/mm8/promotions.json"));
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto backup = Blob::copy(ufs->read("saves/save000.mm8.bak"));
    const auto writerQuick = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    const auto quick = Blob::copy(ufs->read("saves/quicksave1.mm8"));
    loadClassProfile(game, "quicksave1.mm8"); // Quest bindings are not a required saved capability.
    assertPackState(*pParty, true);
    enterAuthoredPromotionHouse(game);
    const auto source = std::make_unique<Party>(*pParty);
    const auto reply = current_npc_text;
    const auto generation = mm8SessionBackingGeneration();
    const auto rng = application->component<EngineRandomComponent>()->captureGameplayState();
    pressPromotionChoice(game, recurringPromotionTopic);
    EXPECT_EQ(current_npc_text, reply);
    EXPECT_EQ(pParty->_questBits, source->_questBits);
    EXPECT_EQ(pParty->GetGold(), source->GetGold());
    EXPECT_EQ(pParty->playing_time, source->playing_time);
    EXPECT_EQ(mm8SessionBackingGeneration(), generation);
    EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), rng);
    for (size_t roster = 0; roster < 52; ++roster)
        assertUnchangedBody(pParty->pCharacters.rosterAt(roster), source->pCharacters.rosterAt(roster));
    EXPECT_TRUE(mm8::sameQuestItemSource(pParty->pPickedItem, source->pPickedItem));
    assertTopics();
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), backup.str());
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), writerQuick.str());
    EXPECT_EQ(ufs->read("saves/quicksave1.mm8").str(), quick.str());
}

namespace {

void refuseRequiredClassPack(EngineController &game) {
    PackEnvironment environment(game);
    // The harness supplies native-compatible recruit defaults and no quest bindings for these four modes.
    // Startup succeeds on those actual files; the selected required-class save is the incompatible object.
    const auto &resources = engine->_mm8SessionResources->view();
    ASSERT_EQ(engine->_mm8SessionResources->promotionQuestBindings(), nullptr);
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto backup = Blob::copy(ufs->read("saves/save000.mm8.bak"));
    const auto writerQuick = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    const auto quick = Blob::copy(ufs->read("saves/quicksave1.mm8"));
    assertNativeBackup(); // Independently prove the older native50 candidate is genuinely usable.
    const auto generation = mm8SessionBackingGeneration();
    const auto screen = current_screen_type;
    const auto clock = gameTimer->time();
    const auto paused = gameTimer->isPaused();
    const auto source = std::make_unique<Party>(*pParty);
    const auto bindings = pParty->pCharacters.mm8Bindings();
    const auto rng = application->component<EngineRandomComponent>()->captureGameplayState();
    EXPECT_THROW(mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), "save000.mm8", resources),
        mm8::SessionCompatibilityError);
    EXPECT_THROW(mm8::writeSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), "save000.mm8",
        std::span(reinterpret_cast<const uint8_t *>(primary.data()), primary.size()), resources), mm8::SessionCompatibilityError);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), backup.str());
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), writerQuick.str());
    EXPECT_EQ(ufs->read("saves/quicksave1.mm8").str(), quick.str());
    EXPECT_EQ(mm8SessionBackingGeneration(), generation);
    EXPECT_EQ(current_screen_type, screen);
    EXPECT_EQ(gameTimer->time(), clock);
    EXPECT_EQ(gameTimer->isPaused(), paused);
    EXPECT_EQ(pParty->playing_time, source->playing_time);
    EXPECT_EQ(pParty->_questBits, source->_questBits);
    EXPECT_EQ(pParty->GetGold(), source->GetGold());
    EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), rng);
    const auto &actualBindings = pParty->pCharacters.mm8Bindings();
    ASSERT_EQ(actualBindings.size(), bindings.size());
    for (size_t row = 0; row < bindings.size(); ++row) {
        EXPECT_EQ(actualBindings[row].instanceId, bindings[row].instanceId);
        EXPECT_EQ(actualBindings[row].definitionId, bindings[row].definitionId);
        EXPECT_EQ(actualBindings[row].definitionVersion, bindings[row].definitionVersion);
        EXPECT_EQ(actualBindings[row].rosterIndex, bindings[row].rosterIndex);
    }
    ASSERT_EQ(pParty->pCharacters.rosterSize(), source->pCharacters.rosterSize());
    ASSERT_EQ(pParty->pCharacters.size(), source->pCharacters.size());
    for (size_t slot = 0; slot < pParty->pCharacters.size(); ++slot)
        EXPECT_EQ(pParty->pCharacters.rosterIdAt(slot), source->pCharacters.rosterIdAt(slot));
    for (size_t roster = 0; roster < pParty->pCharacters.rosterSize(); ++roster)
        assertUnchangedBody(pParty->pCharacters.rosterAt(roster), source->pCharacters.rosterAt(roster));
    EXPECT_TRUE(mm8::sameQuestItemSource(pParty->pPickedItem, source->pPickedItem));
}

} // namespace

GAME_TEST(MM8ClassPackProfile, DISABLED_RefuseMissingProvider) {
    EXPECT_FALSE(ufs->exists("mods/mm8/classes.json"));
    refuseRequiredClassPack(game);
}
GAME_TEST(MM8ClassPackProfile, DISABLED_RefuseMissingForm) {
    ASSERT_NE(engine->_mm8SessionResources->view().classForms, nullptr);
    EXPECT_TRUE(engine->_mm8SessionResources->view().classForms->registeredForms().empty());
    refuseRequiredClassPack(game);
}
GAME_TEST(MM8ClassPackProfile, DISABLED_RefuseVersion) {
    ASSERT_NE(engine->_mm8SessionResources->view().classForms, nullptr);
    const auto &catalog = *engine->_mm8SessionResources->view().classForms;
    EXPECT_THROW(catalog.resolve(4, pack_test::base().form), Exception);
    EXPECT_NO_THROW(catalog.resolve(4, mm8::ClassFormRef{"test.pack:base", 12}));
    refuseRequiredClassPack(game);
}
GAME_TEST(MM8ClassPackProfile, DISABLED_RefuseShadow) {
    ASSERT_NE(engine->_mm8SessionResources->view().classForms, nullptr);
    const auto &catalog = *engine->_mm8SessionResources->view().classForms;
    EXPECT_THROW(catalog.resolve(4, pack_test::base().form), Exception);
    EXPECT_NO_THROW(catalog.resolve(6, pack_test::base().form));
    refuseRequiredClassPack(game);
}
