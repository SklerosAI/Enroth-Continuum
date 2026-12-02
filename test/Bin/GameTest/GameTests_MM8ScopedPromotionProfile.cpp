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
#include "MM8ScopedPromotionTestHelpers.h"

#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/MM8/MM8CharacterClass.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8CustomRecruits.h"
#include "Engine/MM8/MM8QuestMutationSource.h"
#include "Engine/MM8/MM8SessionCompatibility.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/Objects/Monsters.h"
#include "Engine/Snapshots/MM8ClassFormState.h"
#include "Engine/Snapshots/MM8ExtendedRoster.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8ItemSnapshot.h"
#include "Engine/Snapshots/MM8NpcState.h"
#include "Engine/Snapshots/MM8PartyRecord.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Engine/Snapshots/MM8SessionSchema.h"
#include "Engine/Snapshots/MM8StagedSession.h"
#include "Engine/Timer.h"
#include "Library/Platform/Application/PlatformApplication.h"
#include "Utility/ScopeGuard.h"

namespace {

// Exact disabled disposable-profile controls only. Prerequisites, occupancy and initial form attachments are
// explicit fixtures; promotions themselves enter through the actual native door/NPC/topic input, never a setter.
constexpr std::string_view questAlpha = "test.class:alpha";
constexpr std::string_view questBeta = "test.class:beta";
constexpr std::array<size_t, 5> initialOrder = {0, 7, 50, 11, 3};
constexpr std::array<size_t, 5> followupOrder = {50, 51, 7, 0, 3};
constexpr std::array<size_t, 7> fixtureRows = {0, 3, 7, 11, 49, 50, 51};

enum class QuestProfileProvider { WRITER, READER, MISSING_PROVIDER, MISSING_FORM, WRONG_VERSION, WRONG_SHADOW };

std::unique_ptr<MM8SessionResourceBundle> questProfileProvider(QuestProfileProvider mode) {
    const auto &native = engine->_mm8SessionResources->view();
    if (!native.classForms || !native.customRecruits || !mm8::startupSessionProfile() ||
        mm8::testing::hasLoadGameOverride() || !ufs->exists(mm8::customRecruitManifestPath))
        throw Exception("Scoped promotion profile requires its exact admitted native-compatible disposable profile");
    auto forms = scopedPromotionForms(*native.classForms);
    // Preserve raw historical GM learning even when the promoted form permits zero effective ranks.
    for (auto &form : forms) {
        form.rules.masteryCaps[*mm8::nativeSkill(SKILL_FIRE)] = 4;
        form.rules.effectiveRankCaps[*mm8::nativeSkill(SKILL_FIRE)] = form.identity == scopedPromoted() ? 0 : 2;
    }
    if (mode == QuestProfileProvider::READER) {
        auto unused = forms.front();
        unused.identity = {0, mm8::ClassFormRef{"test.quest:aardvark-form", 3}};
        unused.promotions.clear();
        std::ranges::reverse(forms);
        forms.insert(forms.begin(), std::move(unused));
    } else if (mode == QuestProfileProvider::MISSING_FORM) {
        forms.clear();
    } else if (mode == QuestProfileProvider::WRONG_VERSION || mode == QuestProfileProvider::WRONG_SHADOW) {
        for (auto &form : forms) {
            if (mode == QuestProfileProvider::WRONG_VERSION)
                ++form.identity.form->version;
            else
                form.identity.nativeShadow += 2;
            for (auto &edge : form.promotions) {
                if (mode == QuestProfileProvider::WRONG_VERSION)
                    ++edge.target.form->version;
                else
                    edge.target.nativeShadow += 2;
            }
        }
    }
    const mm8::ClassFormCatalog classes(GameTitle::MM8, copyProfileNativeClasses(*native.classForms), forms);
    const bool bindings = mode == QuestProfileProvider::WRITER || mode == QuestProfileProvider::READER;
    // Invalid class-provider controls omit quest bindings so refusal tests saved-class compatibility, not an
    // invalid bundle constructor. Quest bindings intentionally are not a required persisted capability.
    return scopedPromotionProviderFromCatalog(mode == QuestProfileProvider::MISSING_PROVIDER ? nullptr : &classes, bindings);
}

class QuestProfileFixture {
 public:
    QuestProfileFixture(EngineController &game, QuestProfileProvider mode)
        : _game(game), _fix(engine->config->gameplay.FixMM8EmptyEventTargets.value()),
          _noDamage(engine->config->debug.NoDamage.value()) {
        _game.goToMainMenu();
        auto replacement = questProfileProvider(mode);
        _previous = std::move(engine->_mm8SessionResources);
        engine->_mm8SessionResources = std::move(replacement);
        engine->config->gameplay.FixMM8EmptyEventTargets.setValue(true);
        engine->config->debug.NoDamage.setValue(true); // Isolate owned-field persistence from unrelated world combat.
    }
    ~QuestProfileFixture() {
        _game.goToMainMenu();
        _game.runGameRoutine([&] {
            for (auto &character : pParty->pCharacters.roster())
                character.mm8ClassForm.reset();
            engine->_mm8SessionResources = std::move(_previous);
            engine->config->gameplay.FixMM8EmptyEventTargets.setValue(_fix);
            engine->config->debug.NoDamage.setValue(_noDamage);
        });
    }

 private:
    EngineController &_game;
    bool _fix;
    bool _noDamage;
    std::unique_ptr<MM8SessionResourceBundle> _previous;
};

void assertQuestProfileProvider(bool reader) {
    const auto &resources = engine->_mm8SessionResources->view();
    ASSERT_TRUE(resources.classForms);
    ASSERT_TRUE(resources.customRecruits);
    ASSERT_TRUE(engine->_mm8SessionResources->promotionQuestBindings());
    const auto alpha = resources.customRecruits->findDefinition("test.class:knight");
    ASSERT_TRUE(alpha);
    EXPECT_EQ(alpha->identity.definitionVersion, 1u);
    EXPECT_EQ(alpha->level, reader ? 20 : 3);
    EXPECT_EQ(alpha->name, reader ? "Changed class Alpha" : "Profile class Alpha");
    EXPECT_EQ(resources.customRecruits->instances().size(), reader ? 3u : 2u);
    EXPECT_EQ(resources.classForms->registeredForms().size(), reader ? 5u : 4u);
    if (reader)
        EXPECT_EQ(resources.customRecruits->instances().front().instanceId, "test.class:aardvark");
}

void setQuestProfileOrder(std::span<const size_t> order, size_t active) {
    pParty->pCharacters.setActiveRosterIds(order);
    pParty->setActiveCharacterIndex(active);
    for (size_t slot = 0; slot < pParty->pCharacters.size(); ++slot)
        GameUI_ReloadPlayerPortraits(slot, pParty->pCharacters[slot].uCurrentFace);
}

int fixtureHealth(size_t roster) {
    return roster == 49 ? 23 : roster == 50 ? 19 : roster == 51 ? 21 : 17 + roster % 5;
}

int fixtureMana(size_t roster) { return 3 + roster % 7; }
uint64_t fixtureExperience(size_t roster) { return 1000 + roster * 100; }
std::string fixtureName(size_t roster) { return fmt::format("Quest body {}", roster); }

void initializeQuestProfile() {
    ASSERT_EQ(pParty->pCharacters.rosterSize(), 52u);
    ASSERT_EQ(pParty->pCharacters.mm8RosterForInstance(questAlpha), 50u);
    ASSERT_EQ(pParty->pCharacters.mm8RosterForInstance(questBeta), 51u);
    pParty->pPartyBuffs.fill(SpellBuff{});
    for (size_t roster : fixtureRows) {
        auto &character = pParty->pCharacters.rosterAt(roster);
        character.inventory.clear();
        character.conditions.resetAll();
        character.pCharacterBuffs.fill(SpellBuff{});
        character.mm8CharacterBuffs.fill(SpellBuff{});
        character._stats.fill(13);
        character._statBonuses.fill(0);
        character.uLevel = 10;
        character.sLevelModifier = 0;
        character.sAgeModifier = 0;
        character.uBirthYear = 1150;
        character.uSkillPoints = 37 + roster;
        character.experience = fixtureExperience(roster);
        character.health = fixtureHealth(roster);
        character.mana = fixtureMana(roster);
        character.name = fixtureName(roster);
        character._achievedAwardsBits.reset(promotionAward);
        character._achievedAwardsBits.reset(honoraryAward);
        for (int skill = 0; skill < 39; ++skill)
            character.setSkillValue(*mm8::engineSkill(skill), CombinedSkillValue::none());
        character.setSkillValue(SKILL_BODYBUILDING, CombinedSkillValue(3, MASTERY_EXPERT));
        character.setSkillValue(SKILL_MEDITATION, CombinedSkillValue(2, MASTERY_EXPERT));
        character.setSkillValue(SKILL_FIRE, CombinedSkillValue(63, MASTERY_GRANDMASTER));
        for (int spell = 1; spell <= 132; ++spell)
            if (const auto engineSpell = mm8::engineSpell(spell))
                character.setSpellKnown(*engineSpell, spell == 2);
        const auto identity = roster == 3 ? scopedHonorary() : roster >= 49 ? scopedBase() :
            mm8::ClassFormIdentity{roster == 7 ? 0 : 4, std::nullopt};
        character.classType = *mm8::engineClass(identity.nativeShadow);
        character.mm8ClassForm = identity.form;
    }
    Item ringFields(static_cast<ItemId>(798));
    ringFields.SetIdentified();
    Item ring;
    createMM8GeneratedItem(ringFields, {ringFields.itemId, pItemTable->items[ringFields.itemId].type}, &ring);
    ASSERT_TRUE(pParty->pCharacters.rosterAt(0).inventory.equip(ITEM_SLOT_RING1, ring));
    auto item = mm8::addItemById(&pParty->pCharacters.rosterAt(50).inventory, promotionItem);
    ASSERT_TRUE(item);
    ASSERT_EQ(item.index(), 0); // Explicit physical owner checked after native reset, including vacant bytes.
    item->maxCharges = 71;
    item->mm8RawRecord->setRawByte(MM8ItemByte::MAX_CHARGES, 71);
    item->mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 83);
    mm8::setItemIdIntoNull(&pParty->pPickedItem, promotionItem);
    pParty->pPickedItem.maxCharges = 79;
    pParty->pPickedItem.mm8RawRecord->setRawByte(MM8ItemByte::MAX_CHARGES, 79);
    pParty->pPickedItem.mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 89);
    // One initial item gate; three eligible recipients exhaust the two supplied owners, then silently find none.
    pParty->_questBits.set(activePromotionQuest);
    pParty->_questBits.set(visiblePromotionTopic);
    pParty->_questBits.reset(static_cast<QuestBit>(21));
    pParty->_questBits.reset(static_cast<QuestBit>(22));
    pParty->architectRingClaimed = true;
    pParty->pCharacters.rosterAt(50).architectAlchemyTraining = true;
    pParty->pCharacters.setMM8FirstHirePaid(50, true);
    pParty->pCharacters.setMM8FirstHirePaid(51, false);
    pParty->SetGold(4321);
    pParty->SetFood(20);
    setQuestProfileOrder(initialOrder, 0);
}

void expectVacantQuestItem(const Item &item, int maximum, int padding) {
    EXPECT_EQ(item.itemId, ITEM_NULL);
    EXPECT_EQ(item.maxCharges, maximum);
    EXPECT_FALSE(item.mm6RawRecord);
    ASSERT_TRUE(item.mm8RawRecord);
    for (size_t byte = 0; byte < MM8ItemRecord::byteSize; ++byte)
        EXPECT_EQ(std::to_integer<int>(item.mm8RawRecord->bytes()[byte]),
            byte == std::to_underlying(MM8ItemByte::MAX_CHARGES) ? maximum :
            byte == std::to_underlying(MM8ItemByte::PADDING) ? padding : 0);
}

mm8::ClassFormIdentity expectedQuestIdentity(size_t roster, bool followed) {
    if (roster == 3)
        return scopedHonorary();
    if (roster == 49 || (roster == 51 && !followed))
        return scopedBase();
    if (roster == 50 || (roster == 51 && followed))
        return scopedPromoted();
    return {roster == 7 ? 0 : 5, std::nullopt};
}

void assertQuestProfileState(const Party &party, bool followed) {
    ASSERT_EQ(party.pCharacters.rosterSize(), 52u);
    ASSERT_EQ(party.pCharacters.size(), 5u);
    EXPECT_EQ(party.pCharacters.mm8RosterForInstance(questAlpha), 50u);
    EXPECT_EQ(party.pCharacters.mm8RosterForInstance(questBeta), 51u);
    EXPECT_FALSE(party.pCharacters.mm8RosterForInstance("test.class:aardvark"));
    const auto &order = followed ? followupOrder : initialOrder;
    for (size_t slot = 0; slot < order.size(); ++slot)
        EXPECT_EQ(party.pCharacters.rosterIdAt(slot), order[slot]);
    EXPECT_FALSE(party.pCharacters.activeIndexForRoster(49));
    EXPECT_FALSE(party.pCharacters.activeIndexForRoster(followed ? 11 : 51));
    EXPECT_TRUE(party.pCharacters.mm8FirstHirePaid(50));
    EXPECT_FALSE(party.pCharacters.mm8FirstHirePaid(51));
    EXPECT_TRUE(party.architectRingClaimed);
    EXPECT_TRUE(party.pCharacters.rosterAt(50).architectAlchemyTraining);
    EXPECT_EQ(party.GetGold(), 4321);
    EXPECT_FALSE(party._questBits[activePromotionQuest]);
    EXPECT_TRUE(party._questBits[visiblePromotionTopic]);
    EXPECT_FALSE(party._questBits[static_cast<QuestBit>(22)]);
    for (size_t roster : fixtureRows) {
        SCOPED_TRACE(roster);
        const auto &character = party.pCharacters.rosterAt(roster);
        EXPECT_EQ(mm8::characterClassIdentity(character), expectedQuestIdentity(roster, followed));
        const uint64_t reward = roster == 0 || roster == 11 || roster == 50 ? 50000 : roster == 3 || roster == 7 ? 35000 : 0;
        EXPECT_EQ(character.experience, fixtureExperience(roster) + reward);
        EXPECT_EQ(character._achievedAwardsBits[promotionAward], roster == 0 || roster == 11 || roster == 50 || (followed && roster == 51));
        EXPECT_EQ(character._achievedAwardsBits[honoraryAward], roster == 3 || roster == 7 || (followed && roster == 0));
        EXPECT_EQ(character.health, fixtureHealth(roster));
        EXPECT_EQ(character.mana, fixtureMana(roster));
        EXPECT_EQ(character.uLevel, 10);
        EXPECT_EQ(character.uBirthYear, 1150);
        EXPECT_EQ(character.uSkillPoints, 37 + roster);
        EXPECT_EQ(character.name, fixtureName(roster));
        for (int skill = 0; skill < 39; ++skill) {
            const Skill engineSkill = *mm8::engineSkill(skill);
            const auto expected = engineSkill == SKILL_FIRE ? CombinedSkillValue(63, MASTERY_GRANDMASTER) :
                engineSkill == SKILL_BODYBUILDING ? CombinedSkillValue(3, MASTERY_EXPERT) :
                engineSkill == SKILL_MEDITATION ? CombinedSkillValue(2, MASTERY_EXPERT) : CombinedSkillValue::none();
            EXPECT_EQ(character.getSkillValue(engineSkill), expected);
        }
        for (int spell = 1; spell <= 132; ++spell)
            if (const auto engineSpell = mm8::engineSpell(spell))
                EXPECT_EQ(character.knowsSpell(*engineSpell), spell == 2);
        if (roster != 0)
            EXPECT_EQ(character.inventory.size(), 0);
    }
    const auto ring = party.pCharacters.rosterAt(0).inventory.entry(ITEM_SLOT_RING1);
    ASSERT_TRUE(ring);
    EXPECT_EQ(ring->itemId, static_cast<ItemId>(798));
    EXPECT_EQ(party.pCharacters.rosterAt(0).getSkillValue(SKILL_ALCHEMY), CombinedSkillValue::none());
    expectVacantQuestItem(party.pCharacters.rosterAt(50).inventory.vacantItem(0), 71, 83);
    expectVacantQuestItem(party.pPickedItem, 79, 89);
}

void assertQuestLiveRules(bool followed, size_t expectedActive) {
    assertQuestProfileState(*pParty, followed);
    ASSERT_TRUE(pParty->hasActiveCharacter());
    EXPECT_EQ(pParty->activeCharacterIndex(), expectedActive);
    const auto &hero = pParty->pCharacters.rosterAt(0);
    EXPECT_EQ(hero.getActualSkillValue(SKILL_ALCHEMY), CombinedSkillValue(15, MASTERY_GRANDMASTER));
    for (size_t roster : {size_t{49}, size_t{50}, size_t{51}}) {
        const auto &character = pParty->pCharacters.rosterAt(roster);
        const bool promoted = roster == 50 || (roster == 51 && followed);
        EXPECT_EQ(character.getActualSkillValue(SKILL_FIRE), promoted ? CombinedSkillValue::none() : CombinedSkillValue(2, MASTERY_GRANDMASTER));
        if (promoted)
            EXPECT_GT(character.health, character.GetMaxHealth()); // No clamp/heal to the new form's small maximum.
    }
    EXPECT_EQ(pNPCStats->pNPCData[promotionNpc].dialogue_3_evt_id, recurringPromotionTopic);
    EXPECT_EQ(pNPCStats->pNPCData[relocatedPromotionNpc].dialogue_3_evt_id, recurringPromotionTopic);
}

void assertUntouchedQuestRows(const Party &party, const Party &backup, bool everyRow = false) {
    ASSERT_EQ(party.pCharacters.rosterSize(), backup.pCharacters.rosterSize());
    for (size_t roster = 0; roster < party.pCharacters.rosterSize(); ++roster) {
        if (!everyRow && std::ranges::find(fixtureRows, roster) != fixtureRows.end())
            continue;
        SCOPED_TRACE(roster);
        const auto &actual = party.pCharacters.rosterAt(roster);
        const auto &original = backup.pCharacters.rosterAt(roster);
        EXPECT_EQ(actual.classType, original.classType);
        EXPECT_EQ(actual.mm8ClassForm, original.mm8ClassForm);
        EXPECT_EQ(actual.name, original.name);
        EXPECT_EQ(actual.health, original.health);
        EXPECT_EQ(actual.mana, original.mana);
        EXPECT_EQ(actual.experience, original.experience);
        EXPECT_EQ(actual.uLevel, original.uLevel);
        EXPECT_EQ(actual.uBirthYear, original.uBirthYear);
        EXPECT_EQ(actual.uSkillPoints, original.uSkillPoints);
        EXPECT_EQ(actual._achievedAwardsBits, original._achievedAwardsBits);
        EXPECT_TRUE(mm8::sameQuestInventorySource(actual.inventory, original.inventory));
        for (int skill = 0; skill < 39; ++skill)
            EXPECT_EQ(actual.getSkillValue(*mm8::engineSkill(skill)), original.getSkillValue(*mm8::engineSkill(skill)));
        for (int spell = 1; spell <= 132; ++spell)
            if (const auto engineSpell = mm8::engineSpell(spell))
                EXPECT_EQ(actual.knowsSpell(*engineSpell), original.knowsSpell(*engineSpell));
    }
}

void assertQuestPacket(std::string_view slot, bool followed) {
    const auto candidate = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), slot,
        engine->_mm8SessionResources->view());
    ASSERT_TRUE(candidate);
    EXPECT_FALSE(candidate->fromBackup);
    const auto &session = *candidate->session;
    assertQuestProfileState(session.party(), followed);
    EXPECT_EQ(session.npcs().records[promotionNpc].dialogue_3_evt_id, recurringPromotionTopic);
    EXPECT_EQ(session.npcs().records[relocatedPromotionNpc].dialogue_3_evt_id, recurringPromotionTopic);
    const MM8StagedSession backup(ufs->read("saves/save000.mm8.bak"), engine->_mm8SessionResources->view());
    assertUntouchedQuestRows(session.party(), backup.party());
    EXPECT_TRUE(readMM8SessionOwnerFeatures(session.originalPacket()).requiresClassForms);
    MM8ClassFormState forms;
    decodeMM8ClassFormState(session.originalPacket().read(MM8_CLASS_FORM_STATE_ENTRY), GameTitle::MM8, &forms);
    ASSERT_EQ(forms.characters.size(), 52u);
    const MM8PartyRecord nativeBodies(session.originalPacket().read("party.bin"));
    MM8ExtendedRoster extra;
    decodeMM8ExtendedRoster(session.originalPacket().read(MM8_EXTENDED_ROSTER_ENTRY), GameTitle::MM8, &extra);
    ASSERT_EQ(extra.characters.size(), 2u);
    for (size_t roster = 0; roster < 52; ++roster) {
        SCOPED_TRACE(roster);
        const auto &binding = session.party().pCharacters.mm8BindingForRoster(roster);
        const auto saved = std::ranges::find(forms.characters, binding.instanceId, &MM8ClassFormBinding::instanceId);
        ASSERT_NE(saved, forms.characters.end());
        const auto identity = mm8::characterClassIdentity(session.party().pCharacters.rosterAt(roster));
        EXPECT_EQ(saved->nativeShadow, identity.nativeShadow);
        EXPECT_EQ(saved->form, identity.form);
        const auto &body = roster < 50 ? nativeBodies.character(roster) : extra.characters[roster - 50].body;
        EXPECT_EQ(mm8::nativeClass(body.classType()), identity.nativeShadow);
    }
}

void closeQuestHouse(EngineController &game) {
    game.goToGame();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_EQ(window_SpeakInHouse, nullptr);
    ASSERT_EQ(pDialogueWindow, nullptr);
}

} // namespace

GAME_TEST(MM8ScopedPromotionProfile, DISABLED_WriteProfile) {
    QuestProfileFixture fixture(game, QuestProfileProvider::WRITER);
    assertQuestProfileProvider(false);
    createClassProfileHero(game); // Independent of the native-only creator's fifty-body assertion.
    ASSERT_EQ(pParty->pCharacters.rosterSize(), 52u);
    saveClassProfile(game, true);
    {
        const auto baseline = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), "save000.mm8",
            engine->_mm8SessionResources->view());
        ASSERT_TRUE(baseline);
        EXPECT_FALSE(baseline->fromBackup);
        EXPECT_FALSE(readMM8SessionOwnerFeatures(baseline->session->originalPacket()).requiresClassForms);
        EXPECT_EQ(baseline->session->party().pCharacters.rosterSize(), 52u);
    }
    game.runGameRoutine(initializeQuestProfile);
    enterAuthoredPromotionHouse(game);
    pressPromotionChoice(game, initialPromotionTopic);
    assertQuestLiveRules(false, 0);
    closeQuestHouse(game);
    saveClassProfile(game, false);
    assertQuestPacket("save000.mm8", false);
    const MM8StagedSession backup(ufs->read("saves/save000.mm8.bak"), engine->_mm8SessionResources->view());
    EXPECT_FALSE(readMM8SessionOwnerFeatures(backup.originalPacket()).requiresClassForms);
    EXPECT_EQ(backup.party().pCharacters.rosterSize(), 52u);
}

GAME_TEST(MM8ScopedPromotionProfile, DISABLED_ContinueProfile) {
    QuestProfileFixture fixture(game, QuestProfileProvider::READER);
    assertQuestProfileProvider(true);
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto backup = Blob::copy(ufs->read("saves/save000.mm8.bak"));
    loadClassProfile(game, "save000.mm8");
    assertQuestLiveRules(false, 0);
    EXPECT_THROW(retainMM8NewSessionBacking(*pParty), Exception);
    game.runGameRoutine([&] { setQuestProfileOrder(followupOrder, 1); });
    enterAuthoredPromotionHouse(game);
    pressPromotionChoice(game, recurringPromotionTopic);
    assertQuestLiveRules(true, 1);
    closeQuestHouse(game);
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick(5);
    ASSERT_TRUE(ufs->exists("saves/quicksave0.mm8"));
    assertQuestPacket("quicksave0.mm8", true);
    assertQuestPacket("save000.mm8", false);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), backup.str());
}

GAME_TEST(MM8ScopedPromotionProfile, DISABLED_VerifyRetainedProfile) {
    QuestProfileFixture fixture(game, QuestProfileProvider::READER);
    assertQuestProfileProvider(true);
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto backup = Blob::copy(ufs->read("saves/save000.mm8.bak"));
    const auto quick = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    loadClassProfile(game, "quicksave0.mm8");
    assertQuestLiveRules(true, 0); // Reload selects the first member who can act; selection is live UI state.
    EXPECT_THROW(retainMM8NewSessionBacking(*pParty), Exception);
    const auto retained = retainMM8SessionPacket(*pParty);
    ASSERT_TRUE(retained);
    EXPECT_TRUE(readMM8SessionOwnerFeatures(*retained).requiresClassForms);
    assertQuestPacket("quicksave0.mm8", true);
    assertQuestPacket("save000.mm8", false);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), backup.str());
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), quick.str());
}

namespace {

void refuseQuestProfile(EngineController &game, QuestProfileProvider mode) {
    QuestProfileFixture fixture(game, mode);
    const auto &resources = engine->_mm8SessionResources->view();
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto backup = Blob::copy(ufs->read("saves/save000.mm8.bak"));
    const MM8StagedSession usableBackup(backup, resources);
    EXPECT_FALSE(readMM8SessionOwnerFeatures(usableBackup.originalPacket()).requiresClassForms);
    EXPECT_EQ(usableBackup.party().pCharacters.rosterSize(), 52u);
    const auto generation = mm8SessionBackingGeneration();
    const auto playingTime = pParty->playing_time;
    const auto clock = gameTimer->time();
    const auto paused = gameTimer->isPaused();
    const auto screen = current_screen_type;
    const auto bindings = pParty->pCharacters.mm8Bindings();
    const auto source = std::make_unique<Party>(*pParty);
    const auto rng = application->component<EngineRandomComponent>()->captureGameplayState();
    EXPECT_THROW(mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), "save000.mm8", resources),
        mm8::SessionCompatibilityError);
    EXPECT_THROW(mm8::writeSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), "save000.mm8",
        std::span(reinterpret_cast<const uint8_t *>(primary.data()), primary.size()), resources), mm8::SessionCompatibilityError);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), backup.str());
    EXPECT_EQ(mm8SessionBackingGeneration(), generation);
    EXPECT_EQ(pParty->playing_time, playingTime);
    EXPECT_EQ(gameTimer->time(), clock);
    EXPECT_EQ(gameTimer->isPaused(), paused);
    EXPECT_EQ(current_screen_type, screen);
    const auto &actualBindings = pParty->pCharacters.mm8Bindings();
    ASSERT_EQ(actualBindings.size(), bindings.size());
    for (size_t index = 0; index < bindings.size(); ++index) {
        EXPECT_EQ(actualBindings[index].instanceId, bindings[index].instanceId);
        EXPECT_EQ(actualBindings[index].definitionId, bindings[index].definitionId);
        EXPECT_EQ(actualBindings[index].definitionVersion, bindings[index].definitionVersion);
        EXPECT_EQ(actualBindings[index].rosterIndex, bindings[index].rosterIndex);
    }
    ASSERT_EQ(pParty->pCharacters.size(), source->pCharacters.size());
    for (size_t slot = 0; slot < source->pCharacters.size(); ++slot)
        EXPECT_EQ(pParty->pCharacters.rosterIdAt(slot), source->pCharacters.rosterIdAt(slot));
    ASSERT_EQ(pParty->hasActiveCharacter(), source->hasActiveCharacter());
    if (source->hasActiveCharacter())
        EXPECT_EQ(pParty->activeCharacterIndex(), source->activeCharacterIndex());
    EXPECT_EQ(pParty->_questBits, source->_questBits);
    EXPECT_EQ(pParty->GetGold(), source->GetGold());
    EXPECT_EQ(pParty->architectRingClaimed, source->architectRingClaimed);
    EXPECT_TRUE(mm8::sameQuestItemSource(pParty->pPickedItem, source->pPickedItem));
    assertUntouchedQuestRows(*pParty, *source, true);
    EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), rng);
}

} // namespace

GAME_TEST(MM8ScopedPromotionProfile, DISABLED_RefuseMissingProvider) {
    refuseQuestProfile(game, QuestProfileProvider::MISSING_PROVIDER);
}
GAME_TEST(MM8ScopedPromotionProfile, DISABLED_RefuseMissingForm) {
    refuseQuestProfile(game, QuestProfileProvider::MISSING_FORM);
}
GAME_TEST(MM8ScopedPromotionProfile, DISABLED_RefuseVersion) {
    refuseQuestProfile(game, QuestProfileProvider::WRONG_VERSION);
}
GAME_TEST(MM8ScopedPromotionProfile, DISABLED_RefuseShadow) {
    refuseQuestProfile(game, QuestProfileProvider::WRONG_SHADOW);
}
