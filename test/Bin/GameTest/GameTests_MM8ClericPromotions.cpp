#include <algorithm>
#include <array>
#include <cstdlib>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "MM8ClericPromotionTestHelpers.h"

#include "Engine/EngineCallObserver.h"
#include "Engine/AssetsManager.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8EventFeedback.h"
#include "Engine/MM8/MM8Portraits.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/GUIFont.h"
#include "GUI/UI/UICharacter.h"
#include "Io/KeyboardActionMapping.h"
#include "OffscreenCaptureForTest.h"
#include "Utility/String/Ascii.h"

namespace {
using cleric_test::activeQuest;
using cleric_test::base;
using cleric_test::choose;
using cleric_test::clericHonoraryAward;
using cleric_test::countItems;
using cleric_test::enterHouse;
using cleric_test::expectSubject;
using cleric_test::followupEvent;
using cleric_test::giveItem;
using cleric_test::honorary;
using cleric_test::house;
using cleric_test::initialEvent;
using cleric_test::initializeNative;
using cleric_test::npcId;
using cleric_test::openInitial;
using cleric_test::order;
using cleric_test::promoted;
using cleric_test::promotedAward;
using cleric_test::provider;
using cleric_test::questItem;
using cleric_test::setIdentity;
using cleric_test::Subject;
using cleric_test::subjects;
using cleric_test::topicButton;
using cleric_test::unbound;

class Fixture {
 public:
    explicit Fixture(EngineController &game, bool registered = false)
        : _game(game), _fix(engine->config->gameplay.FixMM8EmptyEventTargets.value()),
          _damage(engine->config->debug.NoDamage.value()) {
        createNativePromotionHero(game);
        engine->config->gameplay.FixMM8EmptyEventTargets.setValue(true);
        engine->config->debug.NoDamage.setValue(true); // Late-map access fixture, not travel/combat acceptance.
        if (registered) {
            auto replacement = provider();
            _previous = std::move(engine->_mm8SessionResources);
            engine->_mm8SessionResources = std::move(replacement);
        }
    }
    ~Fixture() {
        _game.goToMainMenu();
        if (_previous)
            engine->_mm8SessionResources = std::move(_previous);
        engine->config->gameplay.FixMM8EmptyEventTargets.setValue(_fix);
        engine->config->debug.NoDamage.setValue(_damage);
    }

 private:
    EngineController &_game;
    bool _fix;
    bool _damage;
    std::unique_ptr<MM8SessionResourceBundle> _previous;
};

void initializeMixed() {
    initializeNative();
    setIdentity(order[0], base());
    setIdentity(order[3], honorary()); // Same wire shadow4 as the source, explicitly not a promotion.
    setIdentity(order[4], base()); // Fifth fixed participant is also registered.
}

bool takesPromotion(const mm8::ClassFormIdentity &identity) {
    return identity == base() || identity == mm8::ClassFormIdentity{2, std::nullopt};
}

void expectInitial(const std::vector<Subject> &before, int remaining = 0) {
    for (size_t roster = 0; roster < before.size(); ++roster) {
        const bool occupied = pParty->pCharacters.activeIndexForRoster(roster).has_value();
        const bool promote = occupied && takesPromotion(before[roster].identity);
        auto identity = before[roster].identity;
        if (promote)
            identity = identity.form ? promoted() : mm8::ClassFormIdentity{3, std::nullopt};
        expectSubject(roster, before[roster], identity, occupied ? (promote ? 35000 : 25000) : 0,
            before[roster].body._achievedAwardsBits[promotedAward] || promote,
            before[roster].body._achievedAwardsBits[clericHonoraryAward] || (occupied && !promote));
    }
    EXPECT_EQ(countItems(), remaining);
    EXPECT_FALSE(pParty->_questBits[activeQuest]);
    EXPECT_EQ(pNPCStats->pNPCData[npcId].dialogue_3_evt_id, followupEvent);
}

class Feedback : public EngineCallObserver {
 public:
    explicit Feedback(std::function<void()> first = {}) : _previous(engine->callObserver), _first(std::move(first)) {
        engine->callObserver = this;
    }
    ~Feedback() override { engine->callObserver = _previous; }
    int sounds = 0;
 private:
    void notify(EngineCall call, const std::type_info &type, const void *data) override {
        if (call == CALL_PLAY_SOUND && type == typeid(SoundId) && *static_cast<const SoundId *>(data) == mm8::kEventRewardSound)
            if (++sounds == 1 && _first)
                _first();
    }
    EngineCallObserver *_previous;
    std::function<void()> _first;
};

void expectUnchanged(const std::vector<Subject> &before) {
    for (size_t roster = 0; roster < before.size(); ++roster) {
        expectSubject(roster, before[roster], before[roster].identity, 0,
            before[roster].body._achievedAwardsBits[promotedAward], before[roster].body._achievedAwardsBits[clericHonoraryAward]);
        EXPECT_TRUE(mm8::sameQuestInventorySource(pParty->pCharacters.rosterAt(roster).inventory, before[roster].body.inventory));
    }
}

std::string withoutHeaderColors(std::string_view text) {
    std::string result;
    for (size_t index = 0; index < text.size(); ++index) {
        if (text[index] == '\f') {
            EXPECT_LE(index + 6, text.size());
            index += 5;
        } else {
            result += text[index];
        }
    }
    return result;
}

std::string expectHeaderBounds(const std::vector<DrawnText> &drawn, bool fullClass) {
    const auto line = std::find_if(drawn.rbegin(), drawn.rend(), [](const DrawnText &text) {
        return text.position == Pointi(16, 33) && text.text.find("\r190") != std::string::npos;
    });
    EXPECT_NE(line, drawn.rend());
    if (line == drawn.rend())
        return {};
    const auto marker = line->text.find("\r190");
    const auto title = withoutHeaderColors(std::string_view(line->text).substr(0, marker));
    const auto points = withoutHeaderColors(std::string_view(line->text).substr(marker + 4,
        line->text.find('\n', marker) - marker - 4));
    const auto &body = pParty->activeCharacter();
    EXPECT_EQ(points, fmt::format("{}: {}", localization->str(LSTR_SKILL_POINTS), body.uSkillPoints));
    for (char c : title)
        EXPECT_TRUE(static_cast<unsigned char>(c) >= 32 && c != 127);
    auto *font = assets->pFontArrus.get();
    const auto frame = pGUIWindow_CurrentMenu->frameRect;
    // Match actual DrawText coordinates, including its last margin digit and color-suffixed glyph spacing.
    const int pointsLeft = frame.x + frame.w - 1 - 190 - font->GetLineWidth(std::string_view(line->text).substr(marker + 3));
    EXPECT_LE(line->position.x + font->GetLineWidth(std::string_view(line->text).substr(0, marker)) + 8, pointsLeft);
    if (fullClass)
        EXPECT_NE(title.find(localization->className(body)), std::string::npos);
    return title;
}

std::unique_ptr<MM8SessionResourceBundle> headerProvider(std::string_view name) {
    const auto &resources = engine->_mm8SessionResources->view();
    std::vector<mm8::ClassFormDefinition> definitions;
    for (const auto &identity : {base(), promoted(), honorary(), unbound()})
        definitions.push_back(resources.classForms->resolve(identity.nativeShadow, identity.form));
    definitions.front().rules.name = name;
    const mm8::ClassFormCatalog forms(GameTitle::MM8, copyProfileNativeClasses(*resources.classForms), definitions);
    const Blob games = dfs->read("data/games.lod");
    MM8SessionResourceInputs inputs{games, resources.portraits, *pItemTable, *pMapTable, *pPortraitFrameTable, *pNPCStats,
        *pOverlayTable, *pMonsterStats, *pMonsterList, *pObjectTable, *pSpriteFrameTable, *pSpellStats, *pHostilityTable};
    inputs.additionalNpcDomains = resources.additionalNpcDomains;
    inputs.forkContext = resources.forkContext;
    inputs.customRecruits = resources.customRecruits;
    inputs.classForms = &forms;
    return std::make_unique<MM8SessionResourceBundle>(GameTitle::MM8, inputs);
}

} // namespace

GAME_TEST(MM8ClericPromotions, StatsHeaderFitsNameAndResolvedClassBesideSkillPointsWithoutRenderControls) {
    Fixture fixture(game, true);
    game.runGameRoutine(initializeMixed); // Initialize native subjects once, then retain their registered identities.
    auto text = tapes.drawnTexts();
    for (bool longClass : {false, true}) {
        SCOPED_TRACE(longClass);
        game.goToGame();
        const std::string className = longClass ? std::string(100, 'W') + "\r180\t999\f00000\n" : "Cleric-route source";
        auto replacement = headerProvider(className); // Copied display-text fixture, never immutable catalog mutation.
        engine->_mm8SessionResources = std::move(replacement);
        game.runGameRoutine([&] {
            auto &body = pParty->pCharacters[4];
            body.name = std::string(80, 'W') + "\r000\t999\f00000\n";
            if (longClass)
                body.uSkillPoints = 1234567890;
        });
        game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_5);
        game.tick();
        ASSERT_EQ(pParty->activeCharacterIndex(), 4);
        game.pressAndReleaseKey(keyboardActionMapping->keyFor(INPUT_ACTION_OPEN_INVENTORY));
        game.tick(2);
        game.pressGuiButton("CharacterWindow_Stats");
        game.tick();
        ASSERT_EQ(current_character_screen_window, WINDOW_CHARACTER_STATS);
        test.startTaping();
        game.tick();
        test.stopTaping();
        const auto title = expectHeaderBounds(text.flatten(), !longClass);
        EXPECT_NE(title.find("..."), std::string::npos);
        if (longClass)
            EXPECT_EQ(title.find(std::string(100, 'W')), std::string::npos);
    }
}

GAME_TEST(MM8ClericPromotions, OriginalInitialQuestHandlesOneThroughFiveNativeRecipientsAndExhaustedHandIn) {
    for (size_t count = 1; count <= 5; ++count) {
        SCOPED_TRACE(count);
        Fixture fixture(game);
        game.runGameRoutine([&] {
            initializeNative(std::span(order).first(count));
            giveItem(order[0]); // One hand-in authorizes the native loop; later cleanup may find nothing.
        });
        openInitial(game);
        const auto before = subjects();
        const auto gold = pParty->GetGold();
        const auto time = pParty->GetPlayingTime();
        choose(game, initialEvent);
        expectInitial(before);
        EXPECT_EQ(pParty->GetGold(), gold);
        EXPECT_EQ(pParty->GetPlayingTime(), time);
    }
}

GAME_TEST(MM8ClericPromotions, OriginalVisibilityAndExecutionRecheckTheItemWithoutPartialRewards) {
    for (bool registered : {false, true}) {
        SCOPED_TRACE(registered);
        Fixture fixture(game, registered);
        game.runGameRoutine([&] {
            if (registered)
                initializeMixed();
            else
                initializeNative();
        });
        openInitial(game);
        EXPECT_TRUE(topicButton().empty()); // Original81 visibility is item626, not a quest-bit check.
        game.goToGame();
        game.runGameRoutine([] { giveItem(order[0]); });
        enterHouse(game);
        ASSERT_FALSE(topicButton().empty());
        game.runGameRoutine([] {
            auto &inventory = pParty->pCharacters.front().inventory;
            ASSERT_TRUE(inventory.find(questItem));
            (void)inventory.take(inventory.find(questItem)); // Remove AFTER the actual offer was drawn.
        });
        const auto before = subjects();
        Feedback feedback;
        choose(game, initialEvent);
        expectUnchanged(before);
        EXPECT_EQ(feedback.sounds, 0);
        EXPECT_TRUE(pParty->_questBits[activeQuest]);
        EXPECT_EQ(pNPCStats->pNPCData[npcId].dialogue_3_evt_id, initialEvent);
        const int reply = engine->_globalEventMap.instruction(initialEvent, 6).data.text_id;
        EXPECT_EQ(current_npc_text, pNPCTopics.at(reply - 1).pText);
    }
}

GAME_TEST(MM8ClericPromotions, OriginalFollowupChecksSlotZeroAwardExcludesItAndRepeatsWithoutExperienceOrItems) {
    Fixture fixture(game);
    game.runGameRoutine([] { initializeNative(); giveItem(order[0]); });
    openInitial(game);
    choose(game, initialEvent);
    game.goToGame();
    game.runGameRoutine([] {
        for (size_t slot = 0; slot < 5; ++slot)
            pParty->pCharacters[slot].classType = CLASS_MM8_CLERIC; // Explicit later-party progression fixture.
        pParty->pCharacters.front()._achievedAwardsBits.reset(promotedAward);
        pParty->pCharacters.front()._achievedAwardsBits.reset(clericHonoraryAward);
        giveItem(order[0]);
    });
    enterHouse(game);
    const auto blocked = subjects();
    choose(game, followupEvent);
    expectUnchanged(blocked);
    EXPECT_EQ(countItems(), 1);
    game.goToGame();
    game.runGameRoutine([] { pParty->pCharacters.front()._achievedAwardsBits.set(clericHonoraryAward); });
    enterHouse(game);
    const auto before = subjects();
    choose(game, followupEvent);
    for (size_t roster = 0; roster < before.size(); ++roster) {
        const auto slot = pParty->pCharacters.activeIndexForRoster(roster);
        const bool promote = slot && *slot > 0;
        expectSubject(roster, before[roster], promote ? mm8::ClassFormIdentity{3, std::nullopt} : before[roster].identity, 0,
            before[roster].body._achievedAwardsBits[promotedAward] || promote,
            before[roster].body._achievedAwardsBits[clericHonoraryAward]);
    }
    EXPECT_EQ(pParty->pCharacters.front().classType, CLASS_MM8_CLERIC);
    EXPECT_EQ(countItems(), 1);
    const auto repeated = subjects();
    choose(game, followupEvent);
    for (size_t roster = 0; roster < repeated.size(); ++roster) {
        const auto slot = pParty->pCharacters.activeIndexForRoster(roster);
        expectSubject(roster, repeated[roster], repeated[roster].identity, 0,
            repeated[roster].body._achievedAwardsBits[promotedAward],
            repeated[roster].body._achievedAwardsBits[clericHonoraryAward] || (slot && *slot > 0));
    }
    EXPECT_EQ(countItems(), 1);
}

GAME_TEST(MM8ClericPromotions, RumorTopicsFollowWhetherAnyMemberHoldsAClericAward) {
    // Stephen offers his other rumors until any member, not only the first, holds the Cleric of the Sun promotion or
    // the returned Prophecies award, and then offers the one about the promoted cleric instead.
    Fixture fixture(game);
    game.runGameRoutine([] { initializeNative(); });
    auto shown = tapes.custom([] {
        std::vector<int> events;
        if (!pDialogueWindow)
            return events;
        const NPCData &npc = pNPCStats->pNPCData[npcId];
        const std::array slots = {npc.dialogue_1_evt_id, npc.dialogue_2_evt_id, npc.dialogue_3_evt_id,
                                  npc.dialogue_4_evt_id, npc.dialogue_5_evt_id, npc.dialogue_6_evt_id};
        for (size_t slot = 0; slot < slots.size(); ++slot) {
            const int option = std::to_underlying(DIALOGUE_SCRIPTED_LINE_1) + static_cast<int>(slot);
            if (std::ranges::any_of(pDialogueWindow->vButtons, [option](const GUIButton *button) {
                    return button->msg == UIMSG_SelectHouseNPCDialogueOption && button->msg_param == option;
                }))
                events.push_back(static_cast<int>(slots[slot]));
        }
        return events;
    });
    test.startTaping();
    game.tick();

    for (const auto &[holder, award] : {std::pair(-1, promotedAward), std::pair(3, promotedAward), std::pair(4, clericHonoraryAward)}) {
        SCOPED_TRACE(holder);
        game.runGameRoutine([holder, award] {
            for (Character &member : pParty->pCharacters) {
                member._achievedAwardsBits.reset(promotedAward);
                member._achievedAwardsBits.reset(clericHonoraryAward);
            }
            if (holder >= 0)
                pParty->pCharacters[holder]._achievedAwardsBits.set(award);
        });
        ASSERT_NO_FATAL_FAILURE(enterHouse(game));
        game.goToGame();
    }
    test.stopTaping();

    const std::vector<int> none;
    const std::vector<int> otherRumors = {80, 78, 77};
    const std::vector<int> clericRumor = {78, 76};
    EXPECT_EQ(shown, tape(none, otherRumors, none, clericRumor, none, clericRumor, none));
}

GAME_TEST(MM8ClericPromotions, RegisteredFirstAndFifthCommitAllTerminalFieldsBeforeFirstFeedbackWithoutShadowAliases) {
    Fixture fixture(game, true);
    game.runGameRoutine([] { initializeMixed(); giveItem(order[0]); });
    openInitial(game);
    const auto before = subjects();
    Feedback feedback([&] { expectInitial(before); });
    choose(game, initialEvent);
    expectInitial(before);
    EXPECT_GT(feedback.sounds, 0);
    EXPECT_EQ(mm8::characterClassIdentity(pParty->pCharacters[3]), honorary());
    EXPECT_EQ(mm8::characterClassIdentity(pParty->pCharacters[4]), promoted());
}

GAME_TEST(MM8ClericPromotions, RegisteredFollowupPreservesFirstSlotAndRequiresItsActualAward) {
    Fixture fixture(game, true);
    game.runGameRoutine([] { initializeMixed(); giveItem(order[0]); });
    openInitial(game);
    choose(game, initialEvent);
    game.goToGame();
    game.runGameRoutine([] {
        setIdentity(order[0], base()); // Same exact source later, but followup never targets slot0.
        setIdentity(order[4], base());
        pParty->pCharacters.front()._achievedAwardsBits.reset(promotedAward);
        pParty->pCharacters.front()._achievedAwardsBits.reset(clericHonoraryAward);
    });
    enterHouse(game);
    const auto blocked = subjects();
    choose(game, followupEvent);
    expectUnchanged(blocked);
    game.goToGame();
    game.runGameRoutine([] { pParty->pCharacters.front()._achievedAwardsBits.set(promotedAward); });
    enterHouse(game);
    const auto before = subjects();
    Feedback feedback([&] {
        EXPECT_EQ(mm8::characterClassIdentity(pParty->pCharacters[0]), base());
        EXPECT_EQ(mm8::characterClassIdentity(pParty->pCharacters[4]), promoted());
    });
    choose(game, followupEvent);
    for (size_t roster = 0; roster < before.size(); ++roster) {
        const auto slot = pParty->pCharacters.activeIndexForRoster(roster);
        const bool promote = slot && *slot > 0 && takesPromotion(before[roster].identity);
        auto identity = before[roster].identity;
        if (promote)
            identity = identity.form ? promoted() : mm8::ClassFormIdentity{3, std::nullopt};
        expectSubject(roster, before[roster], identity, 0,
            before[roster].body._achievedAwardsBits[promotedAward] || promote,
            before[roster].body._achievedAwardsBits[clericHonoraryAward] || (slot && *slot > 0 && !promote));
    }
    EXPECT_EQ(countItems(), 0);
}

GAME_TEST(MM8ClericPromotions, SameOwnerNoEffectReentryStopsRegisteredFeedbackAfterCompletePublication) {
    Fixture fixture(game, true);
    game.runGameRoutine([] { initializeMixed(); giveItem(order[0]); });
    openInitial(game);
    const auto before = subjects();
    Feedback feedback([&] {
        expectInitial(before); // This whole invocation is terminal before any callback, unlike native VM timing.
        const auto original = engine->_localEventMap;
        ScopeGuard restore([&] { engine->_localEventMap = original; });
        // Synthetic callback only: an Exit-only LOCAL event restores its exact program before returning.
        // Same NPC/map/window/resources/terminal fields cannot hide that another dispatch actually occurred.
        const std::string exitRecord = {char(5), char(0x09), char(0x07), char(0), char(std::to_underlying(EVENT_Exit)), char(0)};
        engine->_localEventMap = EvtProgram::load(Blob::fromString(exitRecord), GameTitle::MM8);
        runEvent(EvtContext(EVT_SOURCE_MAP, 1801));
    });
    choose(game, initialEvent);
    expectInitial(before);
    EXPECT_EQ(feedback.sounds, 1);
    EXPECT_EQ(current_screen_type, SCREEN_HOUSE);
    EXPECT_EQ(window_SpeakInHouse->houseId(), house);
}

GAME_TEST(MM8ClericPromotions, UnboundLastRegisteredSourceRefusesBeforeAnyEarlierQuestEffect) {
    Fixture fixture(game, true);
    game.runGameRoutine([] { initializeMixed(); setIdentity(order[4], unbound()); giveItem(order[0]); });
    openInitial(game);
    const auto before = subjects();
    const std::string reply = current_npc_text;
    Feedback feedback;
    choose(game, initialEvent);
    expectUnchanged(before);
    EXPECT_EQ(countItems(), 1);
    EXPECT_TRUE(pParty->_questBits[activeQuest]);
    EXPECT_EQ(pNPCStats->pNPCData[npcId].dialogue_3_evt_id, initialEvent);
    EXPECT_EQ(current_npc_text, reply);
    EXPECT_EQ(feedback.sounds, 0);
}


GAME_TEST(MM8ClericPromotions, HeldThenUiActiveInventoryPrecedesFirstOccupiedBagInNativeAndRegisteredRoutes) {
    for (bool registered : {false, true}) {
        for (bool held : {false, true}) {
            SCOPED_TRACE(fmt::format("registered={} held={}", registered, held));
            Fixture fixture(game, registered);
            game.runGameRoutine([&] {
                initializeNative();
                for (auto &body : pParty->pCharacters)
                    body.classType = CLASS_MM8_NECROMANCER;
                if (registered)
                    setIdentity(order[0], base());
                else
                    pParty->pCharacters.front().classType = CLASS_MM8_CLERIC;
                giveItem(order[0]);
                giveItem(order[3]);
                for (const auto [slot, maximum, padding] : {std::array{0, 71, 83}, std::array{3, 73, 85}}) {
                    auto item = pParty->pCharacters[slot].inventory.find(questItem);
                    ASSERT_TRUE(item);
                    ASSERT_TRUE(item->mm8RawRecord);
                    item->maxCharges = maximum;
                    item->mm8RawRecord->setRawByte(MM8ItemByte::MAX_CHARGES, maximum);
                    item->mm8RawRecord->setRawByte(MM8ItemByte::PADDING, padding);
                }
            });
            openInitial(game);
            game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_4); // Actual UI active member differs from EVT's slot0.
            game.tick();
            ASSERT_EQ(pParty->activeCharacterIndex(), 3);
            // House navigation and portrait selection stow held items. Seed this owner only AFTER those inputs.
            game.runGameRoutine([&] {
                ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
                if (held) {
                    mm8::setItemIdIntoNull(&pParty->pPickedItem, questItem);
                    pParty->pPickedItem.maxCharges = 79;
                    pParty->pPickedItem.mm8RawRecord->setRawByte(MM8ItemByte::MAX_CHARGES, 79);
                    pParty->pPickedItem.mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 89);
                }
            });
            ASSERT_EQ(pParty->pPickedItem.itemId, held ? questItem : ITEM_NULL);
            ASSERT_EQ(countItems(), held ? 3 : 2);
            const auto before = subjects();
            const auto terminalItems = [&] {
                EXPECT_TRUE(mm8::sameQuestInventorySource(pParty->pCharacters[0].inventory, before[order[0]].body.inventory));
                if (held)
                    EXPECT_TRUE(mm8::sameQuestInventorySource(pParty->pCharacters[3].inventory, before[order[3]].body.inventory));
                else
                    EXPECT_FALSE(pParty->pCharacters[3].inventory.find(questItem));
                EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
                if (held) {
                    EXPECT_EQ(pParty->pPickedItem.maxCharges, 79);
                    ASSERT_TRUE(pParty->pPickedItem.mm8RawRecord);
                    for (size_t byte = 0; byte < MM8ItemRecord::byteSize; ++byte)
                        EXPECT_EQ(std::to_integer<int>(pParty->pPickedItem.mm8RawRecord->bytes()[byte]),
                            byte == 25 ? 79 : byte == 27 ? 89 : 0) << byte;
                }
            };
            Feedback feedback([&] {
                if (registered) {
                    expectInitial(before, 2 - !held);
                    terminalItems(); // All item and class/reward patches precede the first registered-route sound.
                }
            });
            choose(game, initialEvent);
            expectInitial(before, 2 - !held);
            terminalItems();
        }
    }
}


GAME_TEST(MM8ClericPromotions, NativeAndRegisteredCleanupUsesUiActiveGridOrderRatherThanPhysicalSlots) {
    for (bool registered : {false, true}) {
        Fixture fixture(game, registered);
        game.runGameRoutine([&] {
            initializeNative();
            for (auto &body : pParty->pCharacters)
                body.classType = CLASS_MM8_NECROMANCER;
            if (registered)
                setIdentity(order[0], base());
            else
                pParty->pCharacters.front().classType = CLASS_MM8_CLERIC;
            giveItem(order[0]);
            auto &inventory = pParty->pCharacters[3].inventory;
            auto inserted = mm8::addItemById(&inventory, questItem);
            ASSERT_TRUE(inserted);
            const Item seed = inventory.take(inserted);
            const auto definition = mm8::liveInventoryContext().definition(questItem);
            const InventoryItemGeometry geometry{questItem, definition.footprint};
            const Pointi late(inventory.gridSize().w - geometry.size.w, inventory.gridSize().h - geometry.size.h);
            ASSERT_TRUE(inventory.tryRestoreAt(0, late, seed, geometry));
            ASSERT_TRUE(inventory.tryRestoreAt(9, Pointi(0, 0), seed, geometry));
        });
        openInitial(game);
        game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_4);
        game.tick();
        ASSERT_EQ(pParty->activeCharacterIndex(), 3);
        const auto before = subjects();
        choose(game, initialEvent);
        expectInitial(before, 2);
        EXPECT_TRUE(mm8::sameQuestInventorySource(pParty->pCharacters[0].inventory, before[order[0]].body.inventory));
        EXPECT_FALSE(pParty->pCharacters[3].inventory.entry(9));
        EXPECT_TRUE(pParty->pCharacters[3].inventory.entry(0));
    }
}

GAME_TEST(MM8ClericPromotions, DISABLED_ClericPromotionCapture) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *path = std::getenv("MM8_OFFSCREEN_CAPTURE_PATH");
    ASSERT_NE(path, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(path));
    Fixture fixture(game, true);
    game.runGameRoutine([] { initializeMixed(); giveItem(order[0]); });
    openInitial(game);
    const auto before = subjects();
    choose(game, initialEvent);
    expectInitial(before);
    game.goToGame();
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_5);
    game.tick();
    ASSERT_EQ(pParty->activeCharacterIndex(), 4);
    ASSERT_EQ(mm8::characterClassIdentity(pParty->activeCharacter()), promoted());
    game.pressAndReleaseKey(keyboardActionMapping->keyFor(INPUT_ACTION_OPEN_INVENTORY));
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_CHARACTERS);
    game.pressGuiButton("CharacterWindow_Stats");
    game.tick();
    ASSERT_EQ(current_character_screen_window, WINDOW_CHARACTER_STATS);
    auto text = tapes.drawnTexts();
    auto quads = tapes.hudQuads();
    test.startTaping();
    writeOffscreenCapture(path, drawOffscreenGameFrame(game, true));
    game.tick();
    test.stopTaping();
    const auto drawn = text.flatten();
    const auto title = expectHeaderBounds(drawn, true);
    EXPECT_NE(title.find("..."), std::string::npos); // Shorten the native character name, retaining this full class.
    EXPECT_TRUE(std::ranges::any_of(drawn, [](const DrawnText &line) {
        return line.position == Pointi(16, 33) && line.text.find("Cleric-route promoted") != std::string::npos;
    }));
    const auto hud = quads.flatten();
    const auto stem = ascii::toLower(mm8::portraitRules().stems.at(before[order[4]].body.uCurrentFace));
    EXPECT_TRUE(std::ranges::any_of(hud, [&](const DrawnQuad &quad) {
        return quad.position == mm8HudPortraitPosition(4) && quad.texture.starts_with(stem);
    }));
    EXPECT_EQ(pParty->activeCharacter().health, before[order[4]].body.health);
    EXPECT_EQ(pParty->activeCharacter().mana, before[order[4]].body.mana);
    EXPECT_EQ(pParty->activeCharacter().GetMaxMana(), 0);
    EXPECT_FALSE(window->isVisible());
    EXPECT_FALSE(window->grabsMouse());
}
