#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdlib>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "MM8MinotaurPromotionTestHelpers.h"

#include "Engine/EngineCallObserver.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8EventFeedback.h"
#include "Engine/MM8/MM8Portraits.h"
#include "Engine/SpellFxRenderer.h"
#include "Engine/Tables/QuestTable.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/UICharacter.h"
#include "Io/KeyboardActionMapping.h"
#include "OffscreenCaptureForTest.h"
#include "Utility/String/Ascii.h"

namespace {
using minotaur_test::Subject;
using minotaur_test::activeQuest;
using minotaur_test::base;
using minotaur_test::choose;
using minotaur_test::completedQuest;
using minotaur_test::countItems;
using minotaur_test::enterHouse;
using minotaur_test::expectSubject;
using minotaur_test::followupEvent;
using minotaur_test::giveItem;
using minotaur_test::honorary;
using minotaur_test::initialEvent;
using minotaur_test::initializeNative;
using minotaur_test::minotaurHonoraryAward;
using minotaur_test::npcId;
using minotaur_test::openInitial;
using minotaur_test::order;
using minotaur_test::promoted;
using minotaur_test::promotedAward;
using minotaur_test::provider;
using minotaur_test::questItem;
using minotaur_test::secondQuestItem;
using minotaur_test::setIdentity;
using minotaur_test::subjects;
using minotaur_test::topicButton;
using minotaur_test::unbound;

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
    return identity == base() || identity == mm8::ClassFormIdentity{8, std::nullopt};
}

void expectInitial(const std::vector<Subject> &before, int remaining = 0) {
    for (size_t roster = 0; roster < before.size(); ++roster) {
        const bool occupied = pParty->pCharacters.activeIndexForRoster(roster).has_value();
        const bool promote = occupied && takesPromotion(before[roster].identity);
        auto identity = before[roster].identity;
        if (promote)
            identity = identity.form ? promoted() : mm8::ClassFormIdentity{9, std::nullopt};
        expectSubject(roster, before[roster], identity, occupied ? (promote ? 35000 : 25000) : 0,
            before[roster].body._achievedAwardsBits[promotedAward] || promote,
            before[roster].body._achievedAwardsBits[minotaurHonoraryAward] || (occupied && !promote));
    }
    EXPECT_EQ(countItems(), remaining);
    EXPECT_EQ(countItems(secondQuestItem), remaining);
    EXPECT_TRUE(pParty->_questBits[completedQuest]);
    EXPECT_FALSE(pParty->_questBits[activeQuest]);
    EXPECT_EQ(pNPCStats->pNPCData[npcId].dialogue_1_evt_id, followupEvent);
}

class Feedback : public EngineCallObserver {
 public:
    explicit Feedback(std::function<void()> first = {}) : _previous(engine->callObserver), _first(std::move(first)) {
        engine->callObserver = this;
    }
    ~Feedback() override { engine->callObserver = _previous; }
    int sounds = 0;
    int newQuestReactions = 0;
    int questCarrier = -1;

 private:
    void notify(EngineCall call, const std::type_info &type, const void *data) override {
        if (call == CALL_PLAY_SPEECH && type == typeid(SpeechId) && *static_cast<const SpeechId *>(data) == SPEECH_QUEST_GOT) {
            ++newQuestReactions;
            _awaitingQuestAnimation = true;
            // Presentation-only probe: isolate which occupied portrait receives the following new-quest animation.
            for (auto &animation : engine->spell_fx_renedrer->pCharacterBuffs)
                animation.bRender = false;
        }
        if (call == CALL_PLAY_SOUND && type == typeid(SoundId) && *static_cast<const SoundId *>(data) == mm8::kEventRewardSound) {
            if (_awaitingQuestAnimation) {
                for (size_t slot = 0; slot < engine->spell_fx_renedrer->pCharacterBuffs.size(); ++slot)
                    if (engine->spell_fx_renedrer->pCharacterBuffs[slot].bRender) {
                        EXPECT_EQ(questCarrier, -1);
                        questCarrier = static_cast<int>(slot);
                    }
                _awaitingQuestAnimation = false;
            }
            if (++sounds == 1 && _first)
                _first();
        }
    }
    EngineCallObserver *_previous;
    std::function<void()> _first;
    bool _awaitingQuestAnimation = false;
};

void expectUnchanged(const std::vector<Subject> &before) {
    for (size_t roster = 0; roster < before.size(); ++roster) {
        expectSubject(roster, before[roster], before[roster].identity, 0,
            before[roster].body._achievedAwardsBits[promotedAward], before[roster].body._achievedAwardsBits[minotaurHonoraryAward]);
        EXPECT_TRUE(mm8::sameQuestInventorySource(pParty->pCharacters.rosterAt(roster).inventory, before[roster].body.inventory));
    }
}

} // namespace

GAME_TEST(MM8MinotaurPromotions, OriginalInitialProcessesOneThroughFiveWithOnePairAndTerminalCleanup) {
    for (size_t count = 1; count <= 5; ++count) {
        SCOPED_TRACE(count);
        Fixture fixture(game);
        game.runGameRoutine([&] {
            initializeNative(std::span(order).first(count));
            giveItem(order[0]);
            giveItem(order[0], secondQuestItem);
        });
        openInitial(game);
        ASSERT_TRUE(pQuestTable[completedQuest].empty()); // Selected native metadata sets Q87 silently.
        bFlashQuestBook = false;
        const auto before = subjects();
        const auto gold = pParty->GetGold();
        const auto time = pParty->GetPlayingTime();
        choose(game, initialEvent);
        expectInitial(before); // A single initial gate authorizes the entire loop despite later item exhaustion.
        EXPECT_FALSE(bFlashQuestBook);
        EXPECT_EQ(pParty->GetGold(), gold);
        EXPECT_EQ(pParty->GetPlayingTime(), time);
    }
}

GAME_TEST(MM8MinotaurPromotions, VisibilityUsesSecondItemButExecutionChecksFirstThenSecondWithoutRewards) {
    for (bool registered : {false, true}) {
        for (int missing : {0, 1, 2}) {
            SCOPED_TRACE(fmt::format("registered={} missing={}", registered, missing));
            Fixture fixture(game, registered);
            game.runGameRoutine([&] { if (registered) {
                initializeMixed();
            } else {
                initializeNative();
            } });
            openInitial(game);
            EXPECT_TRUE(topicButton().empty()); // Item732 alone owns native visibility, not Q76 or item541.
            game.goToGame();
            game.runGameRoutine([] { giveItem(order[0]); giveItem(order[0], secondQuestItem); });
            enterHouse(game);
            ASSERT_FALSE(topicButton().empty());
            game.runGameRoutine([&] {
                auto &inventory = pParty->pCharacters.front().inventory;
                if (missing != 2)
                    (void)inventory.take(inventory.find(questItem));
                if (missing != 1)
                    (void)inventory.take(inventory.find(secondQuestItem));
            }); // Late source loss leaves the actual drawn button available for its execution-time recheck.
            const auto before = subjects();
            Feedback feedback;
            choose(game, initialEvent);
            expectUnchanged(before);
            EXPECT_TRUE(pParty->_questBits[activeQuest]);
            EXPECT_FALSE(pParty->_questBits[completedQuest]);
            EXPECT_EQ(pNPCStats->pNPCData[npcId].dialogue_1_evt_id, initialEvent);
            EXPECT_EQ(feedback.sounds, 0);
            const int step = missing == 2 ? 10 : 7;
            const int reply = engine->_globalEventMap.instruction(initialEvent, step).data.text_id;
            EXPECT_EQ(current_npc_text, pNPCTopics.at(reply - 1).pText);
        }
    }
}

GAME_TEST(MM8MinotaurPromotions, RegisteredFirstAndFifthPublishBothItemsCompletionAndAllRewardsBeforeFeedback) {
    Fixture fixture(game, true);
    game.runGameRoutine([] {
        initializeMixed();
        for (int pair = 0; pair < 5; ++pair) {
            giveItem(order[0]);
            giveItem(order[0], secondQuestItem);
        }
    });
    openInitial(game);
    bFlashQuestBook = false;
    const auto before = subjects();
    Feedback feedback([&] {
        expectInitial(before, 1); // Three promotions plus the unconditional terminal cleanup consume four pairs.
        EXPECT_FALSE(bFlashQuestBook); // Q87's selected native text is empty.
    });
    choose(game, initialEvent);
    expectInitial(before, 1);
    EXPECT_GT(feedback.sounds, 0);
    EXPECT_EQ(mm8::characterClassIdentity(pParty->pCharacters[3]), honorary()); // Same shadow4, distinct explicit role.
    EXPECT_EQ(mm8::characterClassIdentity(pParty->pCharacters[4]), promoted());
}

GAME_TEST(MM8MinotaurPromotions, HeldThenUiActiveBagsOwnPerPromotionAndUnconditionalDualCleanup) {
    for (bool registered : {false, true}) {
        Fixture fixture(game, registered);
        game.runGameRoutine([&] {
            initializeNative();
            for (auto &body : pParty->pCharacters)
                body.classType = CLASS_MM8_NECROMANCER;
            if (registered) setIdentity(order[0], base());
            else pParty->pCharacters.front().classType = CLASS_MM8_MINOTAUR;
            giveItem(order[0]);
            giveItem(order[0], secondQuestItem);
            for (int item = 0; item < 3; ++item)
                giveItem(order[3], secondQuestItem);
            for (int item = 0; item < 2; ++item)
                giveItem(order[3]);
        });
        openInitial(game);
        game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_4);
        game.tick();
        ASSERT_EQ(pParty->activeCharacterIndex(), 3);
        game.runGameRoutine([] {
            ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
            mm8::setItemIdIntoNull(&pParty->pPickedItem, questItem);
            pParty->pPickedItem.maxCharges = 79;
            pParty->pPickedItem.mm8RawRecord->setRawByte(MM8ItemByte::MAX_CHARGES, 79);
            pParty->pPickedItem.mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 89);
        }); // Seed AFTER door and portrait input, which would otherwise stow the held source.
        ASSERT_EQ(pParty->pPickedItem.itemId, questItem);
        const auto before = subjects();
        const auto terminalItems = [&] {
            EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
            EXPECT_EQ(pParty->pPickedItem.maxCharges, 79);
            ASSERT_TRUE(pParty->pPickedItem.mm8RawRecord);
            EXPECT_EQ(std::to_integer<int>(pParty->pPickedItem.mm8RawRecord->bytes()[27]), 89);
            EXPECT_TRUE(mm8::sameQuestInventorySource(pParty->pCharacters.front().inventory, before[order[0]].body.inventory));
            int first = 0, second = 0;
            for (auto item : pParty->pCharacters[3].inventory.entries()) {
                first += item->itemId == questItem;
                second += item->itemId == secondQuestItem;
            }
            EXPECT_EQ(first, 1); // Held541 for promotion, then active541 for terminal cleanup.
            EXPECT_EQ(second, 1); // Active732 for each of the two distinct removals.
        };
        Feedback feedback([&] {
            if (registered) {
                expectInitial(before, 2);
                terminalItems();
            }
        });
        choose(game, initialEvent);
        expectInitial(before, 2);
        terminalItems();
    }
}

GAME_TEST(MM8MinotaurPromotions, AllHonoraryRecipientsStillPerformExactlyOneTerminalRemovalPerItem) {
    for (bool registered : {false, true}) {
        Fixture fixture(game, registered);
        game.runGameRoutine([&] {
            initializeNative();
            for (auto &body : pParty->pCharacters)
                body.classType = CLASS_MM8_NECROMANCER;
            if (registered) {
                setIdentity(order[0], honorary());
                setIdentity(order[4], honorary());
            }
            for (int pair = 0; pair < 3; ++pair) {
                giveItem(order[0]);
                giveItem(order[0], secondQuestItem);
            }
        });
        openInitial(game);
        const auto before = subjects();
        Feedback feedback([&] { if (registered) expectInitial(before, 2); });
        choose(game, initialEvent);
        expectInitial(before, 2); // Neither per-promotion removal ran; the terminal pair still did.
    }
}

GAME_TEST(MM8MinotaurPromotions, FollowupUsesActualSlotZeroAwardExcludesItAndPreservesItemsOnRepeat) {
    for (bool registered : {false, true}) {
        Fixture fixture(game, registered);
        game.runGameRoutine([&] {
            if (registered) {
                initializeMixed();
            } else {
                initializeNative();
            }
            giveItem(order[0]); giveItem(order[0], secondQuestItem);
        });
        openInitial(game);
        choose(game, initialEvent);
        game.goToGame();
        game.runGameRoutine([&] {
            if (registered) {
                setIdentity(order[3], honorary());
                setIdentity(order[4], base());
            } else {
                pParty->pCharacters.rosterAt(order[3]).classType = CLASS_MM8_NECROMANCER;
                pParty->pCharacters.rosterAt(order[4]).classType = CLASS_MM8_MINOTAUR;
            }
            const std::array<size_t, 5> later = {order[3], order[1], order[2], order[0], order[4]};
            pack_test::setOrder(later, 1);
            pParty->pCharacters.front()._achievedAwardsBits.reset(promotedAward);
            pParty->pCharacters.front()._achievedAwardsBits.reset(minotaurHonoraryAward);
            giveItem(order[0]); giveItem(order[0], secondQuestItem);
        });
        enterHouse(game);
        const auto blocked = subjects();
        choose(game, followupEvent);
        expectUnchanged(blocked);
        game.goToGame();
        game.runGameRoutine([] { pParty->pCharacters.front()._achievedAwardsBits.set(minotaurHonoraryAward); });
        enterHouse(game);
        for (int repeat = 0; repeat < 2; ++repeat) {
            const auto before = subjects();
            choose(game, followupEvent);
            for (size_t roster = 0; roster < before.size(); ++roster) {
                const auto slot = pParty->pCharacters.activeIndexForRoster(roster);
                const bool promote = slot && *slot > 0 && takesPromotion(before[roster].identity);
                auto identity = before[roster].identity;
                if (promote) identity = identity.form ? promoted() : mm8::ClassFormIdentity{9, std::nullopt};
                expectSubject(roster, before[roster], identity, 0,
                    before[roster].body._achievedAwardsBits[promotedAward] || promote,
                    before[roster].body._achievedAwardsBits[minotaurHonoraryAward] || (slot && *slot > 0 && !promote));
                EXPECT_TRUE(mm8::sameQuestInventorySource(pParty->pCharacters.rosterAt(roster).inventory, before[roster].body.inventory));
            }
            EXPECT_EQ(countItems(), 1);
            EXPECT_EQ(countItems(secondQuestItem), 1);
        }
    }
}

GAME_TEST(MM8MinotaurPromotions, UnknownLastSourceAndStaleOrForeignScopeRefuseBeforeAnyEffects) {
    Fixture fixture(game, true);
    game.runGameRoutine([] {
        initializeMixed(); setIdentity(order[4], unbound());
        giveItem(order[0]); giveItem(order[0], secondQuestItem);
    });
    openInitial(game);
    const auto before = subjects();
    const auto reply = current_npc_text;
    Feedback feedback;
    choose(game, initialEvent);
    expectUnchanged(before);
    EXPECT_EQ(current_npc_text, reply);
    setIdentity(order[4], base());
    const auto bound = subjects();
    const auto context = makeMM8NpcTopicContext(pNPCStats->pNPCData[npcId], 0);
    ASSERT_TRUE(context);
    for (int variant = 0; variant < 3; ++variant) {
        auto forged = *context;
        if (variant == 0) forged.mm8NpcTopic->nativeNpcId = 72;
        if (variant == 1) forged.mm8NpcTopic->surfaceHouseId = 404;
        if (variant == 2) forged.mm8NpcTopic->loadedMapId = 34;
        runEvent(forged);
        expectUnchanged(bound);
    }
    auto replacement = provider();
    engine->_mm8SessionResources = std::move(replacement);
    runEvent(*context);
    expectUnchanged(bound);
    EXPECT_EQ(feedback.sounds, 0);
    EXPECT_TRUE(pParty->_questBits[activeQuest]);
    EXPECT_FALSE(pParty->_questBits[completedQuest]);
    EXPECT_EQ(pNPCStats->pNPCData[npcId].dialogue_1_evt_id, initialEvent);
}

GAME_TEST(MM8MinotaurPromotions, SameOwnerReentryStopsFeedbackAfterCompleteDualItemAndQuestPublication) {
    Fixture fixture(game, true);
    game.runGameRoutine([] { initializeMixed(); giveItem(order[0]); giveItem(order[0], secondQuestItem); });
    openInitial(game);
    const auto before = subjects();
    Feedback feedback([&] {
        expectInitial(before);
        const auto original = engine->_localEventMap;
        ScopeGuard restore([&] { engine->_localEventMap = original; });
        // Synthetic observer reentry only; the selected promotion program itself remains unmodified.
        const std::string exitRecord = {char(5), char(0x09), char(0x07), char(0), char(std::to_underlying(EVENT_Exit)), char(0)};
        engine->_localEventMap = EvtProgram::load(Blob::fromString(exitRecord), GameTitle::MM8);
        runEvent(EvtContext(EVT_SOURCE_MAP, 1801));
    });
    choose(game, initialEvent);
    expectInitial(before);
    EXPECT_EQ(feedback.sounds, 1);
}

GAME_TEST(MM8MinotaurPromotions, NewCompletionFeedbackUsesExactFinalSelectorAndSuppressesEmptyOrAlreadyKnownText) {
    for (bool registered : {false, true}) {
        for (int layout = 0; layout < 3; ++layout) {
            for (int textMode = 0; textMode < 3; ++textMode) {
                SCOPED_TRACE(fmt::format("registered={} layout={} textMode={}", registered, layout, textMode));
                Fixture fixture(game, registered);
                const auto originalText = pQuestTable[completedQuest];
                ScopeGuard restoreText([&] { pQuestTable[completedQuest] = originalText; });
                // Explicit metadata counterexample; ordinary selected Q87 is empty and tested separately above.
                pQuestTable[completedQuest] = textMode ? "Synthetic completion feedback probe" : "";
                game.runGameRoutine([&] {
                    if (registered) {
                        initializeMixed();
                    } else {
                        initializeNative();
                    }
                    if (layout == 1) {
                        if (registered) setIdentity(order[4], honorary());
                        else pParty->pCharacters.back().classType = CLASS_MM8_NECROMANCER;
                    }
                    if (layout == 2)
                        pack_test::setOrder(std::span(order).first(4), 0);
                    pParty->_questBits.set(completedQuest, textMode == 2);
                    giveItem(order[0]); giveItem(order[0], secondQuestItem);
                });
                openInitial(game);
                bFlashQuestBook = false;
                const auto before = subjects();
                const bool newFeedback = textMode == 1;
                Feedback feedback([&] {
                    if (registered) {
                        expectInitial(before);
                        EXPECT_EQ(bFlashQuestBook, newFeedback); // Terminal bit/flash precede every callback.
                    }
                });
                choose(game, initialEvent);
                expectInitial(before);
                EXPECT_EQ(bFlashQuestBook, newFeedback);
                EXPECT_EQ(feedback.newQuestReactions, newFeedback ? 1 : 0);
                EXPECT_EQ(feedback.questCarrier, newFeedback ? (layout == 1 ? 4 : 0) : -1);
            }
        }
    }
}

GAME_TEST(MM8MinotaurPromotions, DISABLED_MinotaurPromotionCapture) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *path = std::getenv("MM8_OFFSCREEN_CAPTURE_PATH");
    ASSERT_NE(path, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(path));
    Fixture fixture(game, true);
    const bool noVideo = engine->config->debug.NoVideo.value();
    ScopeGuard restoreVideo([&] { engine->config->debug.NoVideo.setValue(noVideo); });
    engine->config->debug.NoVideo.setValue(false);
    game.runGameRoutine([] { initializeMixed(); giveItem(order[0]); giveItem(order[0], secondQuestItem); });
    openInitial(game);
    ASSERT_NE(pMovie_Track, nullptr);
    const auto before = subjects();
    choose(game, initialEvent);
    expectInitial(before);
    const int reply = engine->_globalEventMap.instruction(initialEvent, 12).data.text_id;
    EXPECT_EQ(current_npc_text, pNPCTopics.at(reply - 1).pText);
    game.goToGame();
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_5);
    game.tick();
    ASSERT_EQ(pParty->activeCharacterIndex(), 4);
    game.pressAndReleaseKey(keyboardActionMapping->keyFor(INPUT_ACTION_OPEN_INVENTORY));
    game.tick(2);
    game.pressGuiButton("CharacterWindow_Stats");
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_CHARACTERS);
    ASSERT_EQ(current_character_screen_window, WINDOW_CHARACTER_STATS);
    auto text = tapes.drawnTexts();
    auto quads = tapes.hudQuads();
    test.startTaping();
    writeOffscreenCapture(path, drawOffscreenGameFrame(game, true));
    game.tick();
    test.stopTaping();
    EXPECT_TRUE(std::ranges::any_of(text.flatten(), [](const DrawnText &line) {
        return line.position == Pointi(26, 18) && line.text.find("Minotaur-route promoted") != std::string::npos;
    }));
    const auto stem = ascii::toLower(mm8::portraitRules().stems.at(before[order[4]].body.uCurrentFace));
    EXPECT_TRUE(std::ranges::any_of(quads.flatten(), [&](const DrawnQuad &quad) {
        return quad.position == mm8HudPortraitPosition(4) && quad.texture.starts_with(stem);
    }));
    EXPECT_EQ(mm8::characterClassIdentity(pParty->activeCharacter()), promoted());
    EXPECT_EQ(pParty->activeCharacter().health, before[order[4]].body.health);
    EXPECT_EQ(pParty->activeCharacter().mana, before[order[4]].body.mana);
    EXPECT_EQ(pParty->activeCharacter().GetMaxMana(), 0);
    EXPECT_FALSE(window->isVisible());
    EXPECT_FALSE(window->grabsMouse());
}
