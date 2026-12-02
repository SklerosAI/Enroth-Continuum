#include <cstddef>
#include <cstdlib>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "MM8PromotionTestHelpers.h"

#include "Engine/AssetsManager.h"
#include "Engine/Data/SoundEnums.h"
#include "Engine/EngineCallObserver.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8CharacterClass.h"
#include "Engine/MM8/MM8ClassForms.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8EventFeedback.h"
#include "Engine/MM8/MM8PromotionBindings.h"
#include "Engine/MM8/MM8QuestMutationSource.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Tables/HostilityTable.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/ObjectTable.h"
#include "Engine/Tables/OverlayTable.h"
#include "Engine/Tables/PortraitFrameTable.h"

#include "GUI/GUIFont.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/UIBranchlessDialogue.h"
#include "GUI/UI/UICharacter.h"
#include "GUI/UI/UIDialogue.h"

#include "Io/KeyboardActionMapping.h"

#include "Media/MediaPlayer.h"

#include "Utility/Memory/Blob.h"

#include "OffscreenCaptureForTest.h"

namespace {

// Explicit copied-provider fixtures, not production classes or quest acquisition. All positive journeys use the
// complete selected native global program and actual D16 door/NPC19/house179/topic-button input without rewriting it.
mm8::ClassFormIdentity scopedBase() { return {4, mm8::ClassFormRef{"test.quest:base", 3}}; }
mm8::ClassFormIdentity scopedPromoted() { return {5, mm8::ClassFormRef{"test.quest:promoted", 3}}; }
mm8::ClassFormIdentity scopedHonorary() { return {4, mm8::ClassFormRef{"test.quest:honorary", 3}}; }
mm8::ClassFormIdentity scopedUnbound() { return {4, mm8::ClassFormRef{"test.quest:unbound", 3}}; }

mm8::PromotionQuestScope nativePromotionScope(int event) {
    mm8::PromotionQuestScope scope;
    scope.eventId = event;
    scope.nativeNpcId = promotionNpc;
    scope.surfaceHouseId = std::to_underlying(promotionHouse);
    scope.npcHouseId = scope.surfaceHouseId;
    scope.loadedMapId = 27;
    scope.topicSlot = 2;
    scope.mapFilename = "d16.blv";
    return scope;
}

std::unique_ptr<MM8SessionResourceBundle> scopedPromotionProvider(bool bindings = true) {
    const auto &native = engine->_mm8SessionResources->view();
    if (!native.classForms)
        throw Exception("Scoped promotion fixture requires selected native class rules");
    mm8::ClassFormNativeContext copied;
    copied.combat = native.classForms->combatRules();
    copied.effectiveRankCaps = native.classForms->resolve(0).rules.effectiveRankCaps;
    for (int cls = 0; cls < mm8::kClassCount; ++cls) {
        const auto &rules = native.classForms->resolve(cls).rules;
        copied.classes.hpBase[cls] = rules.hpBase;
        copied.classes.hpPerLevel[cls] = rules.hpPerLevel;
        copied.classes.spBase[cls] = rules.spBase;
        copied.classes.spPerLevel[cls] = rules.spPerLevel;
        copied.classes.manaAttribute[cls] = rules.manaAttribute;
        copied.classes.startingStats[cls] = rules.startingStats;
        copied.classes.masteryCaps[cls] = rules.masteryCaps;
        if (cls % 2 == 0)
            copied.classes.startingSkills[cls / 2] = rules.startingSkills;
        copied.names[cls] = rules.name;
        copied.descriptions[cls] = rules.description;
    }
    mm8::ClassFormDefinition base{scopedBase(), native.classForms->resolve(4).rules};
    base.rules.name = "Synthetic quest source";
    base.promotions.push_back({scopedPromoted()});
    mm8::ClassFormDefinition promoted{scopedPromoted(), native.classForms->resolve(5).rules};
    promoted.rules.name = "Synthetic quest target";
    // Make an accidental class-change heal/default grant obvious while retaining the original wounded resources.
    promoted.rules.hpBase = 1;
    promoted.rules.hpPerLevel = 1;
    promoted.rules.spBase = 0;
    promoted.rules.spPerLevel = 0;
    promoted.rules.manaAttribute = mm8::ManaAttribute::None;
    mm8::ClassFormDefinition honorary{scopedHonorary(), native.classForms->resolve(4).rules};
    honorary.rules.name = "Synthetic explicit honorary";
    mm8::ClassFormDefinition unbound{scopedUnbound(), native.classForms->resolve(4).rules};
    unbound.rules.name = "Synthetic unbound source";
    const std::array forms = {base, promoted, honorary, unbound};
    const mm8::ClassFormCatalog catalog(GameTitle::MM8, copied, forms);
    std::array<mm8::PromotionQuestBindingDefinition, 2> definitions;
    for (size_t index = 0; index < definitions.size(); ++index) {
        definitions[index].scope = nativePromotionScope(index == 0 ? initialPromotionTopic : recurringPromotionTopic);
        definitions[index].participants = {
            {scopedBase(), mm8::PromotionQuestRole::PROMOTION_QUEST_ROLE_PROMOTE, scopedPromoted()},
            {scopedPromoted(), mm8::PromotionQuestRole::PROMOTION_QUEST_ROLE_HONORARY, std::nullopt},
            {scopedHonorary(), mm8::PromotionQuestRole::PROMOTION_QUEST_ROLE_HONORARY, std::nullopt},
        };
    }
    const Blob games = dfs->read("data/games.lod");
    MM8SessionResourceInputs inputs{games, native.portraits, *pItemTable, *pMapTable, *pPortraitFrameTable, *pNPCStats,
        *pOverlayTable, *pMonsterStats, *pMonsterList, *pObjectTable, *pSpriteFrameTable, *pSpellStats, *pHostilityTable};
    inputs.additionalNpcDomains = native.additionalNpcDomains;
    inputs.forkContext = native.forkContext;
    inputs.customRecruits = native.customRecruits;
    inputs.classForms = &catalog;
    if (bindings) {
        inputs.promotionQuestBindings = definitions;
        inputs.promotionQuestProgram = &engine->_globalEventMap;
    }
    return std::make_unique<MM8SessionResourceBundle>(GameTitle::MM8, inputs);
}

class ScopedPromotionFixture {
 public:
    explicit ScopedPromotionFixture(EngineController &game, bool bindings = true)
        : _game(game), _oldFix(engine->config->gameplay.FixMM8EmptyEventTargets.value()) {
        createNativePromotionHero(game);
        auto replacement = scopedPromotionProvider(bindings);
        _previous = std::move(engine->_mm8SessionResources);
        engine->_mm8SessionResources = std::move(replacement);
        engine->config->gameplay.FixMM8EmptyEventTargets.setValue(true);
    }
    ~ScopedPromotionFixture() {
        _game.goToMainMenu();
        engine->_mm8SessionResources = std::move(_previous);
        engine->config->gameplay.FixMM8EmptyEventTargets.setValue(_oldFix);
    }
 private:
    EngineController &_game;
    bool _oldFix;
    std::unique_ptr<MM8SessionResourceBundle> _previous;
};

void setScopedIdentity(size_t roster, const mm8::ClassFormIdentity &identity) {
    auto &character = pParty->pCharacters.rosterAt(roster);
    character.classType = *mm8::engineClass(identity.nativeShadow);
    character.mm8ClassForm = identity.form;
}

void initializeScopedSubjects(std::span<const size_t> occupied) {
    initializePromotionSubjects(occupied);
    // Same Knight wire shadow has deliberately different meanings: this must never infer a promotion from4→5.
    if (occupied.size() >= 3)
        setScopedIdentity(occupied[2], scopedBase());
    else
        setScopedIdentity(occupied.front(), scopedBase());
    if (occupied.size() == 5)
        setScopedIdentity(occupied[4], scopedHonorary());
}

struct ScopedSubject {
    NativePromotionSubject state;
    mm8::ClassFormIdentity identity;
    CharacterInventory inventory;
};

std::vector<ScopedSubject> scopedSubjects() {
    const auto native = snapshotPromotionSubjects();
    std::vector<ScopedSubject> result;
    for (size_t roster = 0; roster < native.size(); ++roster) {
        const auto &character = pParty->pCharacters.rosterAt(roster);
        result.push_back({native[roster], mm8::characterClassIdentity(character), character.inventory});
    }
    return result;
}

void expectScopedSubject(size_t roster, const ScopedSubject &before, const mm8::ClassFormIdentity &identity,
                         uint64_t xp, bool promoted, bool honorary) {
    SCOPED_TRACE(roster);
    const auto &character = pParty->pCharacters.rosterAt(roster);
    EXPECT_EQ(mm8::characterClassIdentity(character), identity);
    EXPECT_EQ(character.experience, before.state.experience + xp);
    EXPECT_EQ(character._achievedAwardsBits[promotionAward], promoted);
    EXPECT_EQ(character._achievedAwardsBits[honoraryAward], honorary);
    EXPECT_EQ(character.health, before.state.health);
    EXPECT_EQ(character.mana, before.state.mana);
    EXPECT_EQ(character.uSkillPoints, before.state.skillPoints);
    EXPECT_EQ(character.uBirthYear, before.state.birthYear);
    for (int skill = 0; skill < 39; ++skill)
        EXPECT_EQ(character.getSkillValue(*mm8::engineSkill(skill)), before.state.learned[skill]);
    for (int spell = 1; spell <= 132; ++spell)
        if (const auto engineSpell = mm8::engineSpell(spell))
            EXPECT_EQ(character.knowsSpell(*engineSpell), before.state.spells[spell - 1]);
}

bool takesPromotion(const mm8::ClassFormIdentity &identity) {
    return identity == scopedBase() || identity == mm8::ClassFormIdentity{4, std::nullopt};
}

void expectScopedInitial(const std::vector<ScopedSubject> &before, int remainingItems = 0) {
    for (size_t roster = 0; roster < before.size(); ++roster) {
        const bool occupied = pParty->pCharacters.activeIndexForRoster(roster).has_value();
        const bool promote = occupied && takesPromotion(before[roster].identity);
        auto identity = before[roster].identity;
        if (promote)
            identity = identity.form ? scopedPromoted() : mm8::ClassFormIdentity{5, std::nullopt};
        expectScopedSubject(roster, before[roster], identity, occupied ? (promote ? 50000 : 35000) : 0,
            before[roster].state.promoted || promote, before[roster].state.honorary || (occupied && !promote));
    }
    EXPECT_EQ(countPromotionItems(), remainingItems); // Cleanup becomes a no-op after the available items are exhausted.
    EXPECT_FALSE(pParty->_questBits[activePromotionQuest]);
    EXPECT_EQ(pNPCStats->pNPCData[promotionNpc].dialogue_3_evt_id, recurringPromotionTopic);
    EXPECT_EQ(pNPCStats->pNPCData[relocatedPromotionNpc].dialogue_3_evt_id, recurringPromotionTopic);
}

std::string initialReply() {
    const int step = pParty->_questBits[static_cast<QuestBit>(22)] ? 12 : 10;
    const int text = engine->_globalEventMap.instruction(initialPromotionTopic, step).data.text_id;
    return pNPCTopics.at(text - 1).pText; // Selected native text is inspected only at runtime, never embedded here.
}

class QuestFeedbackObserver : public EngineCallObserver {
 public:
    explicit QuestFeedbackObserver(std::function<void()> first = {}) : _previous(engine->callObserver), _first(std::move(first)) {
        engine->callObserver = this;
    }
    ~QuestFeedbackObserver() override { engine->callObserver = _previous; }
    int questSounds = 0;
 private:
    void notify(EngineCall call, const std::type_info &type, const void *data) override {
        if (call != CALL_PLAY_SOUND || type != typeid(SoundId) || *static_cast<const SoundId *>(data) != mm8::kEventRewardSound)
            return;
        if (++questSounds == 1 && _first)
            _first();
    }
    EngineCallObserver *_previous;
    std::function<void()> _first;
};

} // namespace

GAME_TEST(MM8ScopedPromotions, AuthoredInitialMixedPartyCommitsEveryTerminalFieldBeforeFirstFeedback) {
    ScopedPromotionFixture fixture(game);
    game.runGameRoutine([&] { initializeScopedSubjects(promotionRosterOrder); givePromotionItem(); });
    enterAuthoredPromotionHouse(game);
    const auto before = scopedSubjects();
    const auto reply = initialReply();
    ASSERT_FALSE(reply.empty());
    const auto time = pParty->GetPlayingTime();
    const auto gold = pParty->GetGold();
    QuestFeedbackObserver observer([&] {
        expectScopedInitial(before);
        EXPECT_EQ(current_npc_text, reply);
        EXPECT_EQ(pParty->GetPlayingTime(), time);
        EXPECT_EQ(pParty->GetGold(), gold);
    });
    pressPromotionChoice(game, initialPromotionTopic);
    EXPECT_GT(observer.questSounds, 0);
    expectScopedInitial(before);
    EXPECT_EQ(current_npc_text, reply);
    EXPECT_EQ(pParty->GetPlayingTime(), time);
    EXPECT_EQ(pParty->GetGold(), gold);
    // The honorary form deliberately retains the same Knight shadow as the promoted custom source.
    EXPECT_EQ(mm8::characterClassIdentity(pParty->pCharacters.rosterAt(28)), scopedHonorary());
    EXPECT_EQ(mm8::characterClassIdentity(pParty->pCharacters.rosterAt(49)), scopedPromoted());
}

GAME_TEST(MM8ScopedPromotions, AuthoredInitialOneThroughFiveOccupiedIncludesLastCustomMemberWithoutGhostRewards) {
    for (size_t count = 1; count <= 5; ++count) {
        SCOPED_TRACE(count);
        ScopedPromotionFixture fixture(game);
        game.runGameRoutine([&] {
            initializeScopedSubjects(std::span(promotionRosterOrder).first(count));
            setScopedIdentity(promotionRosterOrder[count - 1], scopedBase());
            givePromotionItem();
        });
        enterAuthoredPromotionHouse(game);
        const auto before = scopedSubjects();
        pressPromotionChoice(game, initialPromotionTopic);
        expectScopedInitial(before);
        ASSERT_EQ(pParty->pCharacters.size(), count);
        for (size_t slot = 0; slot < count; ++slot)
            EXPECT_EQ(pParty->pCharacters.rosterIdAt(slot), promotionRosterOrder[slot]);
    }
}

GAME_TEST(MM8ScopedPromotions, AuthoredFollowupExcludesSlotZeroAndRepeatsWithoutExperienceOrItemConsumption) {
    ScopedPromotionFixture fixture(game);
    game.runGameRoutine([&] { initializeScopedSubjects(promotionRosterOrder); givePromotionItem(); });
    enterAuthoredPromotionHouse(game);
    pressPromotionChoice(game, initialPromotionTopic);
    game.goToGame();
    game.runGameRoutine([&] {
        setScopedIdentity(12, scopedBase());
        setScopedIdentity(49, scopedBase());
        pParty->pCharacters.rosterAt(0).classType = CLASS_MM8_KNIGHT;
        pParty->pCharacters.setActiveRosterIds(std::array<size_t, 5>{12, 28, 0, 7, 49});
        pParty->setActiveCharacterIndex(0);
        for (size_t slot = 0; slot < 5; ++slot)
            GameUI_ReloadPlayerPortraits(slot, pParty->pCharacters[slot].uCurrentFace);
        givePromotionItem();
    });
    enterAuthoredPromotionHouse(game);
    const auto before = scopedSubjects();
    const Item held = pParty->pPickedItem;
    pressPromotionChoice(game, recurringPromotionTopic);
    for (size_t roster = 0; roster < before.size(); ++roster) {
        const auto slot = pParty->pCharacters.activeIndexForRoster(roster);
        const bool target = slot && *slot > 0;
        const bool promote = target && takesPromotion(before[roster].identity);
        auto identity = before[roster].identity;
        if (promote)
            identity = identity.form ? scopedPromoted() : mm8::ClassFormIdentity{5, std::nullopt};
        expectScopedSubject(roster, before[roster], identity, 0, before[roster].state.promoted || promote,
            before[roster].state.honorary || (target && !promote));
        EXPECT_TRUE(mm8::sameQuestInventorySource(pParty->pCharacters.rosterAt(roster).inventory, before[roster].inventory));
    }
    EXPECT_EQ(mm8::characterClassIdentity(pParty->pCharacters.rosterAt(12)), scopedBase());
    EXPECT_EQ(mm8::characterClassIdentity(pParty->pCharacters.rosterAt(49)), scopedPromoted());
    EXPECT_EQ(countPromotionItems(), 1);
    EXPECT_TRUE(mm8::sameQuestItemSource(pParty->pPickedItem, held));
    const auto repeated = scopedSubjects();
    pressPromotionChoice(game, recurringPromotionTopic);
    for (size_t roster = 0; roster < repeated.size(); ++roster) {
        const auto slot = pParty->pCharacters.activeIndexForRoster(roster);
        // As in the original native quest, an already promoted later member can gain honorary on a repeat;
        // the invariant here is no XP, no identity rollback and no item consumption, not award suppression.
        expectScopedSubject(roster, repeated[roster], repeated[roster].identity, 0,
            repeated[roster].state.promoted, repeated[roster].state.honorary || (slot && *slot > 0));
        EXPECT_TRUE(mm8::sameQuestInventorySource(pParty->pCharacters.rosterAt(roster).inventory, repeated[roster].inventory));
    }
    EXPECT_EQ(countPromotionItems(), 1);
}

GAME_TEST(MM8ScopedPromotions, AuthoredLateRefusalsLeaveEarlierNativeAndCustomRewardsUntouched) {
    // Each refusal reaches the actual displayed house button. None replaces a positive test's native program.
    // Invalid catalog declarations are covered by pure admission tests; these are live dispatch/source refusals.
    for (int refusal = 0; refusal < 6; ++refusal) {
        SCOPED_TRACE(refusal);
        ScopedPromotionFixture fixture(game, refusal != 1); //1: valid class provider, no quest binding opt-in.
        game.runGameRoutine([&] { initializeScopedSubjects(promotionRosterOrder); givePromotionItem(); });
        enterAuthoredPromotionHouse(game);
        const auto button = promotionChoiceButton();
        ASSERT_FALSE(button.empty());
        auto &programStep = const_cast<EvtInstruction &>(engine->_globalEventMap.instruction(initialPromotionTopic, 50));
        const int oldTarget = programStep.target_step;
        const int textId = engine->_globalEventMap.instruction(initialPromotionTopic, 10).data.text_id;
        std::string oldText = pNPCTopics.at(textId - 1).pText;
        auto &item = *pParty->pCharacters.back().inventory.find(promotionItem);
        const auto itemOwner = item.mm8RawRecord;
        const HouseId oldHouse = pNPCStats->pNPCData[promotionNpc].house;
        ScopeGuard restoreSources([&] {
            programStep.target_step = oldTarget;
            pNPCTopics.at(textId - 1).pText = std::move(oldText);
            item.mm8RawRecord = itemOwner;
            pNPCStats->pNPCData[promotionNpc].house = oldHouse;
        });
        game.runGameRoutine([&] {
            if (refusal == 0)
                setScopedIdentity(promotionRosterOrder.back(), scopedUnbound()); // Late fifth, valid class/unknown binding.
            if (refusal == 2)
                ++programStep.target_step; // Same selected program owner, altered last recipient branch after offer.
            if (refusal == 3)
                pNPCTopics.at(textId - 1).pText.clear(); // Selected success text absent, not an invented replacement.
            if (refusal == 4)
                item.mm8RawRecord.reset(); // Positive native item loses its retained source owner before input.
            if (refusal == 5)
                pNPCStats->pNPCData[promotionNpc].house = static_cast<HouseId>(180); // Same NPC/body, wrong live scope.
        });
        const auto before = scopedSubjects();
        const Item held = pParty->pPickedItem;
        const auto reply = current_npc_text;
        const auto otherTopic = pNPCStats->pNPCData[relocatedPromotionNpc].dialogue_3_evt_id;
        QuestFeedbackObserver observer;
        game.pressGuiButton(button);
        game.tick(2);
        for (size_t roster = 0; roster < before.size(); ++roster) {
            expectScopedSubject(roster, before[roster], before[roster].identity, 0,
                before[roster].state.promoted, before[roster].state.honorary);
            EXPECT_TRUE(mm8::sameQuestInventorySource(pParty->pCharacters.rosterAt(roster).inventory, before[roster].inventory));
        }
        EXPECT_TRUE(mm8::sameQuestItemSource(pParty->pPickedItem, held));
        EXPECT_TRUE(pParty->_questBits[activePromotionQuest]);
        EXPECT_EQ(pNPCStats->pNPCData[promotionNpc].dialogue_3_evt_id, initialPromotionTopic);
        EXPECT_EQ(pNPCStats->pNPCData[relocatedPromotionNpc].dialogue_3_evt_id, otherTopic);
        EXPECT_EQ(current_npc_text, reply);
        EXPECT_EQ(countPromotionItems(), 1);
        EXPECT_EQ(observer.questSounds, 0);
    }
}

GAME_TEST(MM8ScopedPromotions, AuthoredCompatibilityFallbackEvolvesRegisteredStorageZeroEvenWhenInactive) {
    for (bool inactiveZero : {false, true}) {
        SCOPED_TRACE(inactiveZero);
        ScopedPromotionFixture fixture(game);
        engine->config->gameplay.FixMM8EmptyEventTargets.setValue(false);
        const size_t occupied = inactiveZero ? 7 : 0;
        game.runGameRoutine([&] {
            initializeScopedSubjects(std::span(&occupied, 1));
            setScopedIdentity(0, scopedBase());
            givePromotionItem();
        });
        enterAuthoredPromotionHouse(game);
        const auto before = scopedSubjects();
        QuestFeedbackObserver observer;
        pressPromotionChoice(game, initialPromotionTopic);
        for (size_t roster = 0; roster < before.size(); ++roster) {
            const bool selected = roster == occupied || roster == 0;
            const uint64_t xp = roster == 0 ? (inactiveZero ? 50000 + 3 * 35000 : 50000 + 4 * 35000) :
                (roster == occupied ? 50000 : 0);
            expectScopedSubject(roster, before[roster], selected ? scopedPromoted() : before[roster].identity, xp,
                before[roster].state.promoted || selected, before[roster].state.honorary || roster == 0);
        }
        EXPECT_GT(observer.questSounds, 0);
        EXPECT_EQ(pParty->pCharacters.rosterIdAt(0), occupied);
        EXPECT_EQ(pParty->pCharacters.activeIndexForRoster(0).has_value(), !inactiveZero);
        EXPECT_EQ(countPromotionItems(), 0);
        EXPECT_FALSE(pParty->_questBits[activePromotionQuest]);
        EXPECT_EQ(pNPCStats->pNPCData[promotionNpc].dialogue_3_evt_id, recurringPromotionTopic);
        EXPECT_EQ(pNPCStats->pNPCData[relocatedPromotionNpc].dialogue_3_evt_id, recurringPromotionTopic);
    }
}

GAME_TEST(MM8ScopedPromotions, AuthoredItemCleanupUsesNativeCursorPriorityAndRetainsVacantBackingAfterExhaustion) {
    for (int supply = 0; supply < 3; ++supply) {
        SCOPED_TRACE(supply);
        ScopedPromotionFixture fixture(game);
        int itemIndex = -1;
        size_t itemRoster = 0;
        Item heldBefore;
        const bool inventoryFirst = supply != 0;
        const bool spareHeld = supply == 2;
        game.runGameRoutine([&] {
            initializeScopedSubjects(std::span(promotionRosterOrder).first(spareHeld ? 2 : 3));
            if (inventoryFirst) {
                // Supply2 has one promoted member and both sources: the first occupied inventory must win and
                // leave the held item byte-for-byte intact. Supply1 has two promotions and exhausts both owners.
                auto item = mm8::addItemById(&pParty->pCharacters.front().inventory, promotionItem);
                ASSERT_TRUE(item);
                itemIndex = item.index();
                itemRoster = pParty->pCharacters.rosterIdAt(0);
                item->maxCharges = 71;
                item->mm8RawRecord->setRawByte(MM8ItemByte::MAX_CHARGES, 71);
                item->mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 83);
            }
            mm8::setItemIdIntoNull(&pParty->pPickedItem, promotionItem);
            pParty->pPickedItem.maxCharges = 79;
            pParty->pPickedItem.mm8RawRecord->setRawByte(MM8ItemByte::MAX_CHARGES, 79);
            pParty->pPickedItem.mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 89);
            heldBefore = pParty->pPickedItem;
        });
        enterAuthoredPromotionHouse(game);
        const auto before = scopedSubjects();
        QuestFeedbackObserver observer([&] { expectScopedInitial(before, spareHeld ? 1 : 0); });
        pressPromotionChoice(game, initialPromotionTopic);
        expectScopedInitial(before, spareHeld ? 1 : 0);
        // Inspect the native reset contract independently: only MAX and padding survive, not production Reset().
        auto expectVacantOwner = [](const Item &item, int maximum, int padding) {
            EXPECT_EQ(item.itemId, ITEM_NULL);
            EXPECT_EQ(item.maxCharges, maximum);
            EXPECT_FALSE(item.mm6RawRecord);
            ASSERT_TRUE(item.mm8RawRecord);
            for (size_t byte = 0; byte < MM8ItemRecord::byteSize; ++byte)
                EXPECT_EQ(std::to_integer<int>(item.mm8RawRecord->bytes()[byte]),
                    byte == 25 ? maximum : byte == 27 ? padding : 0) << byte;
        };
        if (spareHeld)
            EXPECT_TRUE(mm8::sameQuestItemSource(pParty->pPickedItem, heldBefore));
        else
            expectVacantOwner(pParty->pPickedItem, 79, 89);
        if (inventoryFirst)
            expectVacantOwner(pParty->pCharacters.rosterAt(itemRoster).inventory.vacantItem(itemIndex), 71, 83);
        EXPECT_GT(observer.questSounds, 0);
    }
}

GAME_TEST(MM8ScopedPromotions, FirstFeedbackCanOpenANewRealModalWithoutOldConversationRestorationOrFurtherFeedback) {
    ScopedPromotionFixture fixture(game);
    const bool oldNoDamage = engine->config->debug.NoDamage.value();
    ScopeGuard restoreDamage([&] { engine->config->debug.NoDamage.setValue(oldNoDamage); });
    engine->config->debug.NoDamage.setValue(true); // Isolate post-close ownership ticks from unrelated map combat.
    game.runGameRoutine([&] { initializeScopedSubjects(promotionRosterOrder); givePromotionItem(); });
    enterAuthoredPromotionHouse(game);
    const auto before = scopedSubjects();
    GUIWindow_BranchlessDialogue *newModal = nullptr;
    QuestFeedbackObserver observer([&] {
        expectScopedInitial(before);
        // Synthetic observer side effect, after actual native button input and terminal publication. This invokes
        // the real modal owner API, without replacing Party, provider, script, NPC data or a window with a fake object.
        startBranchlessDialogue(EVENT_Invalid, std::nullopt);
        newModal = pGUIWindow_BranchlessDialogue.get();
        ASSERT_NE(newModal, nullptr);
        current_npc_text = "Synthetic observer-owned modal";
    });
    const auto button = promotionChoiceButton();
    ASSERT_FALSE(button.empty());
    game.pressGuiButton(button);
    game.tick(2);
    expectScopedInitial(before);
    ASSERT_NE(newModal, nullptr);
    EXPECT_EQ(pGUIWindow_BranchlessDialogue.get(), newModal);
    EXPECT_EQ(current_npc_text, "Synthetic observer-owned modal");
    EXPECT_EQ(observer.questSounds, 1); // The committed quest is durable; obsolete feedback delivery must stop.
    releaseBranchlessDialogue();
    ASSERT_EQ(pGUIWindow_BranchlessDialogue, nullptr);
    ASSERT_EQ(window_SpeakInHouse, nullptr);
    ASSERT_EQ(pDialogueWindow, nullptr);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    expectScopedInitial(before);
    game.tick(2); // A surviving HOUSE would dereference the retired dialogue on its next Update.
    expectScopedInitial(before);
    EXPECT_EQ(observer.questSounds, 1);
}

GAME_TEST(MM8ScopedPromotions, StaleGenericModalCannotRetireANewerNativeDialogueOrReplacementModal) {
    for (bool replacementModal : {false, true}) {
        SCOPED_TRACE(replacementModal);
        ScopedPromotionFixture fixture(game);
        const bool oldNoDamage = engine->config->debug.NoDamage.value();
        ScopeGuard restoreDamage([&] { engine->config->debug.NoDamage.setValue(oldNoDamage); });
        engine->config->debug.NoDamage.setValue(true);
        game.runGameRoutine([&] { initializeScopedSubjects(promotionRosterOrder); givePromotionItem(); });
        enterAuthoredPromotionHouse(game);
        const auto original = makeMM8NpcTopicContext(pNPCStats->pNPCData[promotionNpc], 2);
        ASSERT_TRUE(original);
        ASSERT_TRUE(original->mm8NpcTopic);
        const auto oldEpoch = original->mm8NpcTopic->conversationGeneration;
        const auto before = scopedSubjects();
        QuestFeedbackObserver observer([&] {
            expectScopedInitial(before);
            startBranchlessDialogue(EVENT_Invalid, std::nullopt);
        });
        const auto button = promotionChoiceButton();
        ASSERT_FALSE(button.empty());
        game.pressGuiButton(button);
        game.tick(2); // The quest itself always enters by the actual selected native NPC button.
        ASSERT_NE(pGUIWindow_BranchlessDialogue, nullptr);
        ASSERT_EQ(observer.questSounds, 1);
        game.runGameRoutine([&] {
            // Explicit synthetic owner-race fixture after actual quest input: retire the matching house, then use
            // the real dialogue owner API for native NPC65. No NPC data, EVT, Party or provider is replaced.
            pMediaPlayer->Unload();
            window_SpeakInHouse.reset();
            DialogueEnding();
            current_screen_type = SCREEN_GAME;
            initializeNPCDialogue(relocatedPromotionNpc, 0);
        });
        ASSERT_EQ(current_screen_type, SCREEN_NPC_DIALOGUE);
        ASSERT_NE(dynamic_cast<GUIWindow_Dialogue *>(pDialogueWindow.get()), nullptr);
        GUIWindow *newDialogue = pDialogueWindow.get();
        const auto newer = makeMM8NpcTopicContext(pNPCStats->pNPCData[relocatedPromotionNpc], 2);
        ASSERT_TRUE(newer);
        ASSERT_TRUE(newer->mm8NpcTopic);
        ASSERT_EQ(newer->mm8NpcTopic->surface, MM8NpcTopicSurface::STREET);
        ASSERT_NE(newer->mm8NpcTopic->conversationGeneration, oldEpoch);
        ASSERT_TRUE(isCurrentMM8NpcTopicContext(*newer));
        if (replacementModal) {
            game.runGameRoutine([&] {
                auto stale = std::move(pGUIWindow_BranchlessDialogue);
                startBranchlessDialogue(EVENT_Invalid, std::nullopt);
                GUIWindow_BranchlessDialogue *replacement = pGUIWindow_BranchlessDialogue.get();
                ASSERT_NE(replacement, nullptr);
                stale.reset(); // Older overlay destruction cannot restore HOUSE over a newer real modal.
                EXPECT_EQ(pGUIWindow_BranchlessDialogue.get(), replacement);
                EXPECT_EQ(current_screen_type, SCREEN_BRANCHLESS_NPC_DIALOG);
                EXPECT_EQ(pDialogueWindow.get(), newDialogue);
                EXPECT_TRUE(isCurrentMM8NpcConversation(newer->mm8NpcTopic->conversationGeneration));
                EXPECT_FALSE(isCurrentMM8NpcConversation(oldEpoch));
            });
            releaseBranchlessDialogue(); // Close only the replacement and its still-owned new street conversation.
            EXPECT_EQ(pDialogueWindow, nullptr);
            EXPECT_EQ(current_screen_type, SCREEN_GAME);
        } else {
            releaseBranchlessDialogue(); // Stale older modal closes while the newer street screen owns the UI.
            EXPECT_EQ(current_screen_type, SCREEN_NPC_DIALOGUE);
            EXPECT_EQ(pDialogueWindow.get(), newDialogue);
            EXPECT_EQ(speakingNpcId, relocatedPromotionNpc);
            EXPECT_TRUE(isCurrentMM8NpcTopicContext(*newer));
        }
        EXPECT_EQ(pGUIWindow_BranchlessDialogue, nullptr);
        EXPECT_EQ(window_SpeakInHouse, nullptr);
        expectScopedInitial(before);
        game.tick(2);
        expectScopedInitial(before);
        EXPECT_EQ(observer.questSounds, 1);
        if (!replacementModal) {
            EXPECT_EQ(pDialogueWindow.get(), newDialogue);
            EXPECT_TRUE(isCurrentMM8NpcTopicContext(*newer));
        }
    }
}

GAME_TEST(MM8ScopedPromotions, AuthoredMissingItemAndFollowupAwardProduceOnlyTheSelectedNativeReply) {
    ScopedPromotionFixture fixture(game);
    game.runGameRoutine([&] { initializeScopedSubjects(promotionRosterOrder); givePromotionItem(); });
    enterAuthoredPromotionHouse(game);
    game.runGameRoutine([&] {
        const auto item = pParty->pCharacters.back().inventory.find(promotionItem);
        ASSERT_TRUE(item);
        (void)pParty->pCharacters.back().inventory.take(item); // Offer was drawn while the hand-in item existed.
    });
    const auto before = scopedSubjects();
    const auto otherTopic = pNPCStats->pNPCData[relocatedPromotionNpc].dialogue_3_evt_id;
    const int missingText = engine->_globalEventMap.instruction(initialPromotionTopic, 7).data.text_id;
    {
        QuestFeedbackObserver observer;
        pressPromotionChoice(game, initialPromotionTopic);
        for (size_t roster = 0; roster < before.size(); ++roster) {
            expectScopedSubject(roster, before[roster], before[roster].identity, 0,
                before[roster].state.promoted, before[roster].state.honorary);
            EXPECT_TRUE(mm8::sameQuestInventorySource(pParty->pCharacters.rosterAt(roster).inventory, before[roster].inventory));
        }
        EXPECT_EQ(current_npc_text, pNPCTopics.at(missingText - 1).pText);
        EXPECT_TRUE(pParty->_questBits[activePromotionQuest]);
        EXPECT_EQ(pNPCStats->pNPCData[promotionNpc].dialogue_3_evt_id, initialPromotionTopic);
        EXPECT_EQ(pNPCStats->pNPCData[relocatedPromotionNpc].dialogue_3_evt_id, otherTopic);
        EXPECT_EQ(observer.questSounds, 0);
    }
    game.runGameRoutine([&] { givePromotionItem(); });
    pressPromotionChoice(game, initialPromotionTopic);
    expectScopedInitial(before);
    game.goToGame();
    game.runGameRoutine([&] {
        pParty->pCharacters.front()._achievedAwardsBits.reset(promotionAward);
        pParty->pCharacters.front()._achievedAwardsBits.reset(honoraryAward);
        setScopedIdentity(promotionRosterOrder.back(), scopedBase());
        givePromotionItem();
    });
    enterAuthoredPromotionHouse(game);
    const auto blocked = scopedSubjects();
    const int awardText = engine->_globalEventMap.instruction(recurringPromotionTopic, 3).data.text_id;
    QuestFeedbackObserver observer;
    pressPromotionChoice(game, recurringPromotionTopic);
    for (size_t roster = 0; roster < blocked.size(); ++roster) {
        expectScopedSubject(roster, blocked[roster], blocked[roster].identity, 0,
            blocked[roster].state.promoted, blocked[roster].state.honorary);
        EXPECT_TRUE(mm8::sameQuestInventorySource(pParty->pCharacters.rosterAt(roster).inventory, blocked[roster].inventory));
    }
    EXPECT_EQ(current_npc_text, pNPCTopics.at(awardText - 1).pText);
    EXPECT_FALSE(pParty->_questBits[activePromotionQuest]);
    EXPECT_EQ(countPromotionItems(), 1);
    EXPECT_EQ(observer.questSounds, 0);
}


GAME_TEST(MM8ScopedPromotions, DISABLED_AuthoredPromotionReplyAndRegisteredSheetCapture) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM8);
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *replyPath = std::getenv("MM8_OFFSCREEN_CAPTURE_PATH");
    ASSERT_NE(replyPath, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(replyPath));
    const std::string replyFilename(replyPath);
    const std::string sheetPath = replyFilename.substr(0, replyFilename.size() - 4) + "-sheet.png";
    ASSERT_TRUE(isOffscreenCapturePath(sheetPath.c_str()));
    ASSERT_NE(replyFilename, sheetPath);

    ScopedPromotionFixture fixture(game); // Ordinary creation finishes before enabling actual native room playback.
    const bool oldNoVideo = engine->config->debug.NoVideo.value();
    const bool oldNoDamage = engine->config->debug.NoDamage.value();
    ScopeGuard restorePresentation([&] {
        engine->config->debug.NoVideo.setValue(oldNoVideo);
        engine->config->debug.NoDamage.setValue(oldNoDamage);
    });
    engine->config->debug.NoVideo.setValue(false);
    engine->config->debug.NoDamage.setValue(true); // Presentation fixture, not acceptance of the late-map combat route.
    game.runGameRoutine([&] { initializeScopedSubjects(promotionRosterOrder); givePromotionItem(); });
    enterAuthoredPromotionHouse(game);
    const auto before = scopedSubjects();
    const auto reply = initialReply();
    ASSERT_FALSE(reply.empty());
    pressPromotionChoice(game, initialPromotionTopic);
    expectScopedInitial(before);
    ASSERT_EQ(current_npc_text, reply);
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("d16.blv"));
    ASSERT_NE(window_SpeakInHouse, nullptr);
    ASSERT_EQ(window_SpeakInHouse->houseId(), promotionHouse);
    ASSERT_EQ(houseNpcs.at(currentHouseNpc).npc, &pNPCStats->pNPCData[promotionNpc]);
    ASSERT_NE(pMovie_Track, nullptr); // Actual selected house movie, not the harness's black NoVideo surface.
    ASSERT_EQ(pParty->pCharacters.size(), 5u);

    auto quads = tapes.hudQuads();
    auto text = tapes.drawnTexts();
    test.startTaping();
    writeOffscreenCapture(replyPath, drawOffscreenGameFrame(game, true));
    game.tick(); // Drain the draw observers at the ordinary test sampling boundary while this house still owns UI.
    test.stopTaping();
    const auto houseQuads = quads.flatten();
    for (int slot = 0; slot < 5; ++slot)
        EXPECT_TRUE(std::ranges::any_of(houseQuads, [slot](const DrawnQuad &quad) {
            return quad.position == mm8HudPortraitPosition(slot) && quad.texture.starts_with("pc");
        })) << slot;
    // Check the actual submitted wrapped reply, not a second call to the production wrapping function.
    ASSERT_NE(ui_leather_mm7, nullptr);
    const auto leather = std::ranges::find(houseQuads, ui_leather_mm7->name(), &DrawnQuad::texture);
    ASSERT_NE(leather, houseQuads.end());
    GUIFont *replyFont = assets->pFontArrus.get();
    ASSERT_NE(replyFont, nullptr);
    // This selected native reply fits the normal Arrus body font; no small-font fallback obscures its metrics.
    ASSERT_LE(replyFont->CalcTextHeight(reply, ui_leather_mm7->width(), 12) + 7, 344);
    const auto withoutWhitespace = [](std::string value) {
        std::erase_if(value, [](char c) { return c == ' ' || c == '\n' || c == '\r' || c == '\t'; });
        return value;
    };
    const auto houseText = text.flatten();
    const auto drawnReply = std::ranges::find_if(houseText, [&](const DrawnText &line) {
        return line.position.x == 12 && line.position.y < 352 &&
            withoutWhitespace(line.text) == withoutWhitespace(reply);
    });
    ASSERT_NE(drawnReply, houseText.end()); // Complete native content survives wrapping, without truncation.
    EXPECT_NE(drawnReply->text.find('\n'), std::string::npos);
    const int panelRight = leather->position.x + ui_leather_mm7->width();
    std::string_view remaining(drawnReply->text);
    while (!remaining.empty()) {
        const size_t end = remaining.find_first_of("\r\n");
        const auto line = remaining.substr(0, end);
        ASSERT_EQ(line.find('\t'), std::string_view::npos); // This prose fixture has no separate table columns.
        EXPECT_LE(drawnReply->position.x + replyFont->GetLineWidth(line), panelRight);
        if (end == std::string_view::npos)
            break;
        remaining.remove_prefix(end + 1);
    }
    EXPECT_EQ(current_screen_type, SCREEN_HOUSE);
    EXPECT_EQ(current_npc_text, reply);
    EXPECT_FALSE(window->isVisible());
    EXPECT_FALSE(window->grabsMouse());

    game.goToGame();
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_3); // Actual occupied portrait3 is the custom quest participant.
    game.tick();
    ASSERT_EQ(pParty->activeCharacterIndex(), 2);
    ASSERT_EQ(pParty->pCharacters.rosterIdAt(2), promotionRosterOrder[2]);
    const auto &promoted = pParty->pCharacters[2];
    ASSERT_EQ(mm8::characterClassIdentity(promoted), scopedPromoted());
    const auto &rules = mm8::characterClassForm(promoted).rules;
    ASSERT_EQ(localization->className(promoted), rules.name);
    ASSERT_EQ(rules.hpBase, 1);
    ASSERT_EQ(rules.hpPerLevel, 1);
    ASSERT_EQ(promoted.GetMaxMana(), 0);
    // OPEN_STATS is a tab action inside the character screen; its world key can instead open the spellbook.
    game.pressAndReleaseKey(keyboardActionMapping->keyFor(INPUT_ACTION_OPEN_INVENTORY));
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_CHARACTERS);
    ASSERT_NE(dynamic_cast<GUIWindow_CharacterRecord *>(pGUIWindow_CurrentMenu.get()), nullptr);
    ASSERT_EQ(current_character_screen_window, WINDOW_CHARACTER_INVENTORY);
    game.pressGuiButton("CharacterWindow_Stats");
    game.tick();
    ASSERT_EQ(current_character_screen_window, WINDOW_CHARACTER_STATS);
    test.startTaping();
    writeOffscreenCapture(sheetPath.c_str(), drawOffscreenGameFrame(game, true));
    game.tick();
    test.stopTaping();
    const auto sheetText = text.flatten();
    EXPECT_TRUE(std::ranges::any_of(sheetText, [&](const DrawnText &line) {
        return line.position == Pointi(26, 18) && line.text.find(rules.name) != std::string::npos;
    }));
    for (const auto [label, maximum] : {std::pair{LSTR_HIT_POINTS, promoted.GetMaxHealth()},
                                      std::pair{LSTR_SPELL_POINTS, promoted.GetMaxMana()}})
        EXPECT_TRUE(std::ranges::any_of(sheetText, [&](const DrawnText &line) {
            return line.position.x == 26 && line.text.starts_with(localization->str(label)) &&
                line.text.find(fmt::format("\t185{}\n", maximum)) != std::string::npos;
        })) << std::to_underlying(label);
    EXPECT_EQ(promoted.health, before[promotionRosterOrder[2]].state.health);
    EXPECT_EQ(promoted.mana, before[promotionRosterOrder[2]].state.mana);
    EXPECT_FALSE(window->isVisible());
    EXPECT_FALSE(window->grabsMouse());
}
