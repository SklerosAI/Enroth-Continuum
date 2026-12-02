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

#include "MM8VampirePromotionTestHelpers.h"

#include "Engine/EngineCallObserver.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8EventFeedback.h"
#include "Engine/MM8/MM8Portraits.h"
#include "Engine/Tables/AwardTable.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/UICharacter.h"
#include "Io/KeyboardActionMapping.h"
#include "OffscreenCaptureForTest.h"
#include "Utility/String/Ascii.h"

namespace {
using vampire_test::Subject;
using vampire_test::activeQuest;
using vampire_test::base;
using vampire_test::choose;
using vampire_test::countItems;
using vampire_test::enterHouse;
using vampire_test::expectSubject;
using vampire_test::followupEvent;
using vampire_test::giveItem;
using vampire_test::honorary;
using vampire_test::initialEvent;
using vampire_test::initializeNative;
using vampire_test::vampireHonoraryAward;
using vampire_test::npcId;
using vampire_test::openInitial;
using vampire_test::order;
using vampire_test::promoted;
using vampire_test::promotedAward;
using vampire_test::provider;
using vampire_test::questItem;
using vampire_test::secondQuestItem;
using vampire_test::setIdentity;
using vampire_test::subjects;
using vampire_test::topicButton;
using vampire_test::unbound;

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
    return identity == base() || identity == mm8::ClassFormIdentity{12, std::nullopt};
}

void expectInitial(const std::vector<Subject> &before, int remaining = 0) {
    for (size_t roster = 0; roster < before.size(); ++roster) {
        const bool occupied = pParty->pCharacters.activeIndexForRoster(roster).has_value();
        const bool promote = occupied && takesPromotion(before[roster].identity);
        auto identity = before[roster].identity;
        if (promote)
            identity = identity.form ? promoted() : mm8::ClassFormIdentity{13, std::nullopt};
        expectSubject(roster, before[roster], identity, occupied ? (promote ? 35000 : 25000) : 0,
            before[roster].body._achievedAwardsBits[promotedAward] || promote,
            before[roster].body._achievedAwardsBits[vampireHonoraryAward] || (occupied && !promote));
    }
    EXPECT_EQ(countItems(), remaining);
    EXPECT_EQ(countItems(secondQuestItem), remaining);
    EXPECT_FALSE(pParty->_questBits[activeQuest]);
    EXPECT_EQ(pNPCStats->pNPCData[npcId].dialogue_2_evt_id, followupEvent);
    EXPECT_EQ(pNPCStats->pNPCData[npcId].dialogue_3_evt_id, 738);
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
        if (call == CALL_PLAY_SOUND && type == typeid(SoundId) && *static_cast<const SoundId *>(data) == mm8::kEventRewardSound) {
            if (++sounds == 1 && _first)
                _first();
        }
    }
    EngineCallObserver *_previous;
    std::function<void()> _first;
};

void expectUnchanged(const std::vector<Subject> &before) {
    for (size_t roster = 0; roster < before.size(); ++roster) {
        expectSubject(roster, before[roster], before[roster].identity, 0,
            before[roster].body._achievedAwardsBits[promotedAward], before[roster].body._achievedAwardsBits[vampireHonoraryAward]);
        EXPECT_TRUE(mm8::sameQuestInventorySource(pParty->pCharacters.rosterAt(roster).inventory, before[roster].body.inventory));
    }
}

} // namespace

GAME_TEST(MM8VampirePromotions, OriginalInitialProcessesOneThroughFiveWithOnePairAndTerminalCleanup) {
    for (size_t count = 1; count <= 5; ++count) {
        SCOPED_TRACE(count);
        Fixture fixture(game);
        game.runGameRoutine([&] {
            initializeNative(std::span(order).first(count));
            giveItem(order[0]);
            giveItem(order[0], secondQuestItem);
        });
        openInitial(game);
        const auto before = subjects();
        const auto gold = pParty->GetGold();
        const auto time = pParty->GetPlayingTime();
        choose(game, initialEvent);
        expectInitial(before); // A single initial gate authorizes the entire loop despite later item exhaustion.
        EXPECT_EQ(pParty->GetGold(), gold);
        EXPECT_EQ(pParty->GetPlayingTime(), time);
    }
}

GAME_TEST(MM8VampirePromotions, FourLateItemPresencePatternsSelectDistinctNativeRepliesBeforeAnyReward) {
    for (bool registered : {false, true}) {
        for (int presence = 0; presence < 4; ++presence) {
            SCOPED_TRACE(fmt::format("registered={} presence={}", registered, presence));
            Fixture fixture(game, registered);
            game.runGameRoutine([&] {
                if (registered) {
                    initializeMixed();
                } else {
                    initializeNative();
                }
                giveItem(order[0]);
                giveItem(order[0], secondQuestItem);
            });
            openInitial(game);
            ASSERT_FALSE(topicButton().empty()); // Native visibility is Q80, not either item.
            game.runGameRoutine([&] {
                auto &inventory = pParty->pCharacters.front().inventory;
                if (!(presence & 1))
                    (void)inventory.take(inventory.find(questItem));
                if (!(presence & 2))
                    (void)inventory.take(inventory.find(secondQuestItem));
            }); // Change presence only AFTER the actual visible offer, to exercise execution-time reads.
            const auto before = subjects();
            Feedback feedback;
            choose(game, initialEvent);
            if (presence == 3) {
                expectInitial(before);
            } else {
                expectUnchanged(before);
                EXPECT_TRUE(pParty->_questBits[activeQuest]);
                EXPECT_EQ(pNPCStats->pNPCData[npcId].dialogue_2_evt_id, initialEvent);
                EXPECT_EQ(pNPCStats->pNPCData[npcId].dialogue_3_evt_id, 738);
                EXPECT_EQ(feedback.sounds, 0);
            }
            constexpr std::array replySteps = {8, 13, 10, 15}; // Neither/first-only/second-only/both, not ordered gates.
            const int reply = engine->_globalEventMap.instruction(initialEvent, replySteps[presence]).data.text_id;
            EXPECT_EQ(current_npc_text, pNPCTopics.at(reply - 1).pText);
        }
    }
}

GAME_TEST(MM8VampirePromotions, RegisteredFirstAndFifthPublishBothItemsAndAliasClearThenCompleteFeedbackAndRefresh) {
    Fixture fixture(game, true);
    game.runGameRoutine([] {
        initializeMixed();
        // The second native item fills14x4 slots. Distribute five pairs across actual party bags.
        for (size_t roster : order) {
            giveItem(roster);
            giveItem(roster, secondQuestItem);
        }
    });
    openInitial(game);
    const auto before = subjects();
    Feedback feedback([&] {
        expectInitial(before, 1); // Three promotions plus the unconditional terminal cleanup consume four pairs.
    });
    choose(game, initialEvent);
    expectInitial(before, 1);
    ASSERT_FALSE(pAwards[promotedAward].pText.empty());
    ASSERT_FALSE(pAwards[vampireHonoraryAward].pText.empty());
    EXPECT_EQ(feedback.sounds, 13); // Three class+XP+award and two XP+award paths; aliased terminal metadata must not retire feedback.
    EXPECT_EQ(mm8::characterClassIdentity(pParty->pCharacters[3]), honorary()); // Same shadow4, distinct explicit role.
    EXPECT_EQ(mm8::characterClassIdentity(pParty->pCharacters[4]), promoted());
    const auto post = makeMM8NpcTopicContext(pNPCStats->pNPCData[npcId], 1);
    ASSERT_TRUE(post);
    ASSERT_TRUE(isCurrentMM8NpcTopicContext(*post));
    EXPECT_EQ(post->eventId, followupEvent);
    ASSERT_FALSE(topicButton().empty()); // Refresh keeps the new739 route available after clearing its old Q80 alias.
    const auto after = subjects();
    choose(game, followupEvent);
    for (size_t roster = 0; roster < after.size(); ++roster) {
        EXPECT_EQ(pParty->pCharacters.rosterAt(roster).experience, after[roster].body.experience);
        EXPECT_TRUE(mm8::sameQuestInventorySource(pParty->pCharacters.rosterAt(roster).inventory, after[roster].body.inventory));
    }
    EXPECT_EQ(countItems(), 1);
    EXPECT_EQ(countItems(secondQuestItem), 1);
}

GAME_TEST(MM8VampirePromotions, RegisteredStaleQuestVisibilityRefusesWhileNativeExecutionKeepsItsOriginalItemOnlyGate) {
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
        ASSERT_FALSE(topicButton().empty());
        pParty->_questBits.reset(activeQuest); // Actual UI action was visible; source bit changed before selection.
        const auto before = subjects();
        const auto reply = current_npc_text;
        Feedback feedback;
        choose(game, initialEvent);
        if (registered) {
            expectUnchanged(before); // Declared stronger registered preflight, not a native eligibility claim.
            EXPECT_EQ(current_npc_text, reply);
            EXPECT_EQ(pNPCStats->pNPCData[npcId].dialogue_2_evt_id, initialEvent);
            EXPECT_EQ(feedback.sounds, 0);
        } else {
            expectInitial(before);
        }
    }
}

GAME_TEST(MM8VampirePromotions, ExplicitPortCompatibilityReusesInactiveNativeZeroForEmptyFixedSlots) {
    for (bool registered : {false, true}) {
        Fixture fixture(game, registered);
        game.runGameRoutine([&] {
            initializeNative(std::span(order).first(1));
            if (registered)
                setIdentity(order[0], base());
            auto &inactive = pParty->pCharacters.rosterAt(0);
            ASSERT_FALSE(pParty->pCharacters.activeIndexForRoster(0));
            inactive.classType = CLASS_MM8_VAMPIRE;
            ASSERT_TRUE(mm8::addItemById(&inactive.inventory, static_cast<ItemId>(1)));
            giveItem(order[0]); giveItem(order[0], secondQuestItem);
            engine->config->gameplay.FixMM8EmptyEventTargets.setValue(false);
        });
        openInitial(game);
        const auto before = subjects();
        choose(game, initialEvent);
        expectSubject(order[0], before[order[0]], registered ? promoted() : mm8::ClassFormIdentity{13, std::nullopt},
            35000, true, false);
        expectSubject(0, before[0], {13, std::nullopt}, 35000 + 3 * 25000, true, true);
        EXPECT_TRUE(mm8::sameQuestInventorySource(pParty->pCharacters.rosterAt(0).inventory, before[0].body.inventory));
        EXPECT_FALSE(pParty->pCharacters.activeIndexForRoster(0));
        EXPECT_EQ(pParty->pCharacters.size(), 1u);
        EXPECT_EQ(pParty->pCharacters.rosterIdAt(0), order[0]);
        EXPECT_EQ(countItems(), 0);
        EXPECT_EQ(countItems(secondQuestItem), 0);
        EXPECT_FALSE(pParty->_questBits[activeQuest]);
        EXPECT_EQ(pNPCStats->pNPCData[npcId].dialogue_2_evt_id, followupEvent);
        EXPECT_EQ(pNPCStats->pNPCData[npcId].dialogue_3_evt_id, 738);
    }
}

GAME_TEST(MM8VampirePromotions, HeldThenUiActiveBagsOwnPerPromotionAndUnconditionalDualCleanup) {
    for (bool registered : {false, true}) {
        Fixture fixture(game, registered);
        game.runGameRoutine([&] {
            initializeNative();
            for (auto &body : pParty->pCharacters)
                body.classType = CLASS_MM8_NECROMANCER;
            if (registered) setIdentity(order[0], base());
            else pParty->pCharacters.front().classType = CLASS_MM8_VAMPIRE;
            giveItem(order[0]);
            giveItem(order[0], secondQuestItem);
            // Place the two full-width items first, leaving the final row for both smaller items.
            for (int item = 0; item < 2; ++item)
                giveItem(order[3], secondQuestItem);
            for (int item = 0; item < 2; ++item)
                giveItem(order[3]);
            giveItem(order[4], secondQuestItem); // A third14x4 item needs another character's bag.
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
            EXPECT_EQ(first, 1); // Held627 for promotion, then active627 for terminal cleanup.
            EXPECT_EQ(second, 0); // Both active612 items serve the two distinct removals.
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

GAME_TEST(MM8VampirePromotions, AllHonoraryRecipientsStillPerformExactlyOneTerminalRemovalPerItem) {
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
            for (size_t roster : std::span(order).first(3)) {
                giveItem(roster);
                giveItem(roster, secondQuestItem);
            }
        });
        openInitial(game);
        const auto before = subjects();
        Feedback feedback([&] { if (registered) expectInitial(before, 2); });
        choose(game, initialEvent);
        expectInitial(before, 2); // Neither per-promotion removal ran; the terminal pair still did.
    }
}

GAME_TEST(MM8VampirePromotions, FollowupUsesActualSlotZeroAwardExcludesItAndPreservesItemsOnRepeat) {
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
                pParty->pCharacters.rosterAt(order[4]).classType = CLASS_MM8_VAMPIRE;
            }
            const std::array<size_t, 5> later = {order[3], order[1], order[2], order[0], order[4]};
            pack_test::setOrder(later, 1);
            pParty->pCharacters.front()._achievedAwardsBits.reset(promotedAward);
            pParty->pCharacters.front()._achievedAwardsBits.reset(vampireHonoraryAward);
            giveItem(order[0]); giveItem(order[0], secondQuestItem);
        });
        enterHouse(game);
        const auto blocked = subjects();
        choose(game, followupEvent);
        expectUnchanged(blocked);
        game.goToGame();
        game.runGameRoutine([] { pParty->pCharacters.front()._achievedAwardsBits.set(vampireHonoraryAward); });
        enterHouse(game);
        for (int repeat = 0; repeat < 2; ++repeat) {
            const auto before = subjects();
            choose(game, followupEvent);
            for (size_t roster = 0; roster < before.size(); ++roster) {
                const auto slot = pParty->pCharacters.activeIndexForRoster(roster);
                const bool promote = slot && *slot > 0 && takesPromotion(before[roster].identity);
                auto identity = before[roster].identity;
                if (promote) identity = identity.form ? promoted() : mm8::ClassFormIdentity{13, std::nullopt};
                expectSubject(roster, before[roster], identity, 0,
                    before[roster].body._achievedAwardsBits[promotedAward] || promote,
                    before[roster].body._achievedAwardsBits[vampireHonoraryAward] || (slot && *slot > 0 && !promote));
                EXPECT_TRUE(mm8::sameQuestInventorySource(pParty->pCharacters.rosterAt(roster).inventory, before[roster].body.inventory));
            }
            EXPECT_EQ(countItems(), 1);
            EXPECT_EQ(countItems(secondQuestItem), 1);
        }
    }
}

GAME_TEST(MM8VampirePromotions, UnknownLastSourceAndStaleOrForeignScopeRefuseBeforeAnyEffects) {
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
    const auto context = makeMM8NpcTopicContext(pNPCStats->pNPCData[npcId], 1);
    ASSERT_TRUE(context);
    for (int variant = 0; variant < 4; ++variant) {
        auto forged = *context;
        if (variant == 0) forged.mm8NpcTopic->nativeNpcId = 74;
        if (variant == 1) forged.mm8NpcTopic->surfaceHouseId = 355;
        if (variant == 2) forged.mm8NpcTopic->loadedMapId = 7;
        if (variant == 3) forged.mm8NpcTopic->topicSlot = 2; // Same NPC, actual Lich738 column must not alias Vampire90.
        runEvent(forged);
        expectUnchanged(bound);
    }
    auto replacement = provider();
    engine->_mm8SessionResources = std::move(replacement);
    runEvent(*context);
    expectUnchanged(bound);
    EXPECT_EQ(feedback.sounds, 0);
    EXPECT_TRUE(pParty->_questBits[activeQuest]);
    EXPECT_EQ(pNPCStats->pNPCData[npcId].dialogue_2_evt_id, initialEvent);
}

GAME_TEST(MM8VampirePromotions, SameOwnerReentryStopsFeedbackAfterCompleteDualItemAndAliasPublication) {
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

GAME_TEST(MM8VampirePromotions, DISABLED_VampirePromotionCapture) {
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
    const int reply = engine->_globalEventMap.instruction(initialEvent, 15).data.text_id;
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
        return line.position == Pointi(26, 18) && line.text.find("Vampire-route promoted") != std::string::npos;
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
