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

#include "MM8LichPromotionTestHelpers.h"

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
using lich_test::Subject;
using lich_test::activeQuest;
using lich_test::base;
using lich_test::choose;
using lich_test::countItems;
using lich_test::enterHouse;
using lich_test::expectSubject;
using lich_test::followupEvent;
using lich_test::giveItem;
using lich_test::honorary;
using lich_test::initialEvent;
using lich_test::initializeNative;
using lich_test::lichHonoraryAward;
using lich_test::initialNpc;
using lich_test::followupNpc;
using lich_test::openInitial;
using lich_test::order;
using lich_test::promoted;
using lich_test::promotedAward;
using lich_test::provider;
using lich_test::questItem;
using lich_test::jar;
using lich_test::setIdentity;
using lich_test::subjects;
using lich_test::topicButton;
using lich_test::unbound;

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
    return identity == base() || identity == mm8::ClassFormIdentity{0, std::nullopt};
}

void expectInitial(const std::vector<Subject> &before, int remaining = 0) {
    for (size_t roster = 0; roster < before.size(); ++roster) {
        const bool occupied = pParty->pCharacters.activeIndexForRoster(roster).has_value();
        const bool promote = occupied && takesPromotion(before[roster].identity);
        auto identity = before[roster].identity;
        if (promote)
            identity = identity.form ? promoted() : mm8::ClassFormIdentity{1, std::nullopt};
        expectSubject(roster, before[roster], identity, occupied ? (promote ? 35000 : 25000) : 0,
            before[roster].body._achievedAwardsBits[promotedAward] || promote,
            before[roster].body._achievedAwardsBits[lichHonoraryAward] || (occupied && !promote));
    }
    EXPECT_EQ(countItems(), remaining);
    EXPECT_EQ(countItems(jar), remaining);
    EXPECT_FALSE(pParty->_questBits[activeQuest]);
    EXPECT_EQ(pNPCStats->pNPCData[initialNpc].dialogue_1_evt_id, 742);
    EXPECT_EQ(pNPCStats->pNPCData[followupNpc].dialogue_3_evt_id, followupEvent);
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
            before[roster].body._achievedAwardsBits[promotedAward], before[roster].body._achievedAwardsBits[lichHonoraryAward]);
        EXPECT_TRUE(mm8::sameQuestInventorySource(pParty->pCharacters.rosterAt(roster).inventory, before[roster].body.inventory));
    }
}

} // namespace

GAME_TEST(MM8LichPromotions, NativeAndRegisteredInitialOneThroughFiveUseOneSharedJarWithoutReservation) {
    for (bool registered : {false, true}) {
        for (size_t count = 1; count <= 5; ++count) {
            SCOPED_TRACE(fmt::format("registered={} count={}", registered, count));
            Fixture fixture(game, registered);
            game.runGameRoutine([&] {
                initializeNative(std::span(order).first(count));
                if (registered) {
                    setIdentity(order[0], base());
                    setIdentity(order[3], honorary());
                    setIdentity(order[4], base());
                }
                giveItem(order[0]);
            });
            openInitial(game);
            game.runGameRoutine([] { mm8::setItemIdIntoNull(&pParty->pPickedItem, jar); }); // Late held-source fixture.
            const auto before = subjects();
            Feedback feedback([&] {
                if (registered)
                    expectInitial(before); // All native scalars, registered forms and rewards precede first feedback.
            });
            choose(game, initialEvent);
            expectInitial(before);
            EXPECT_GT(feedback.sounds, 0);
        }
    }
}

GAME_TEST(MM8LichPromotions, OriginalFourthJarBypassesFifthAndFollowupHonoraryFifthFallsIntoMissingReply) {
    for (bool registered : {false, true}) {
        for (bool fourthPromotes : {false, true}) {
            SCOPED_TRACE(fmt::format("registered={} fourth={}", registered, fourthPromotes));
            Fixture fixture(game, registered);
            game.runGameRoutine([&] {
                for (size_t roster : order)
                    pParty->pCharacters.rosterAt(roster).mm8ClassForm.reset(); // Explicit second progression fixture.
                initializeNative();
                for (size_t roster : order)
                    setIdentity(roster, {2, std::nullopt});
                if (registered)
                    setIdentity(order[0], honorary());
                setIdentity(order[3], fourthPromotes ? (registered ? base() : mm8::ClassFormIdentity{0, std::nullopt}) :
                    mm8::ClassFormIdentity{2, std::nullopt});
                // Fifth is promotable without its own jar. A successful fourth check skips that selected-body check.
                setIdentity(order[4], registered ? base() : mm8::ClassFormIdentity{0, std::nullopt});
                giveItem(order[0]);
                giveItem(order[3], jar);
            });
            openInitial(game);
            auto before = subjects();
            choose(game, initialEvent);
            if (fourthPromotes) {
                expectInitial(before);
            } else {
                expectUnchanged(before);
                EXPECT_TRUE(pParty->_questBits[activeQuest]);
                EXPECT_EQ(current_npc_text, pNPCTopics[113].pText);
            }
            game.goToGame();
            game.runGameRoutine([&] {
                for (size_t roster : order)
                    pParty->pCharacters.rosterAt(roster).mm8ClassForm.reset(); // Explicit second progression fixture.
                initializeNative();
                for (size_t roster : order)
                    setIdentity(roster, {2, std::nullopt});
                if (registered)
                    setIdentity(order[0], honorary());
                pParty->pCharacters[0]._achievedAwardsBits.set(lichHonoraryAward);
                if (fourthPromotes) {
                    setIdentity(order[3], registered ? base() : mm8::ClassFormIdentity{0, std::nullopt});
                    giveItem(order[3], jar);
                }
            });
            enterHouse(game, true);
            before = subjects();
            choose(game, followupEvent);
            if (fourthPromotes) {
                for (size_t slot = 0; slot < order.size(); ++slot) {
                    const bool changed = slot == 3;
                    auto identity = before[order[slot]].identity;
                    if (changed)
                        identity = registered ? promoted() : mm8::ClassFormIdentity{1, std::nullopt};
                    expectSubject(order[slot], before[order[slot]], identity, 0, changed,
                        slot != 3 && (slot > 0 || before[order[slot]].body._achievedAwardsBits[lichHonoraryAward]));
                }
                // Post-success repeat: a second ordinary topic press in this same game, with no fixture in between.
                // The checked 738 shape has no topic write. The now-promoted fourth and non-source fifth fall to the
                // same step-25 missing-jar reply as the else branch, so nothing is re-promoted, re-awarded or consumed.
                const auto repeated = subjects();
                const Item held = pParty->pPickedItem;
                const int questItems = countItems();
                const int jars = countItems(jar);
                const bool questActive = pParty->_questBits[activeQuest];
                const auto initialTopic = pNPCStats->pNPCData[initialNpc].dialogue_1_evt_id;
                std::vector<size_t> rosterOrder;
                for (size_t slot = 0; slot < pParty->pCharacters.size(); ++slot)
                    rosterOrder.push_back(pParty->pCharacters.rosterIdAt(slot));
                Feedback quiet;
                choose(game, followupEvent); // Requires the retained NPC75 slot-2 738 button, then presses it.
                expectUnchanged(repeated);
                EXPECT_EQ(quiet.sounds, 0);
                EXPECT_EQ(current_npc_text, pNPCTopics[113].pText);
                EXPECT_TRUE(mm8::sameQuestItemSource(pParty->pPickedItem, held));
                EXPECT_EQ(countItems(), questItems);
                EXPECT_EQ(countItems(jar), jars);
                EXPECT_EQ(pParty->_questBits[activeQuest], questActive);
                EXPECT_EQ(pNPCStats->pNPCData[initialNpc].dialogue_1_evt_id, initialTopic);
                EXPECT_EQ(pNPCStats->pNPCData[followupNpc].dialogue_3_evt_id, followupEvent);
                ASSERT_EQ(pParty->pCharacters.size(), rosterOrder.size());
                for (size_t slot = 0; slot < rosterOrder.size(); ++slot)
                    EXPECT_EQ(pParty->pCharacters.rosterIdAt(slot), rosterOrder[slot]);
            } else {
                expectUnchanged(before); // Fifth honorary jump reaches the original missing reply, even with no necromancers.
                EXPECT_EQ(current_npc_text, pNPCTopics[113].pText);
            }
        }
    }
}

GAME_TEST(MM8LichPromotions, MissingPrerequisitesAndUnboundFinalParticipantRefuseBeforeReward) {
    Fixture fixture(game, true);
    game.runGameRoutine(initializeMixed);
    openInitial(game);
    const auto before = subjects();
    choose(game, initialEvent);
    expectUnchanged(before);
    EXPECT_EQ(current_npc_text, pNPCTopics[114].pText); // Missing party quest item comes before any jar check.
    game.runGameRoutine([] { giveItem(order[1]); });
    const auto missingJar = subjects();
    choose(game, initialEvent);
    EXPECT_EQ(current_npc_text, pNPCTopics[113].pText); // A jar elsewhere in the party is not a selected-body jar.
    expectUnchanged(missingJar);
    game.runGameRoutine([] {
        mm8::setItemIdIntoNull(&pParty->pPickedItem, jar);
        setIdentity(order[4], unbound());
    });
    const auto blocked = subjects();
    choose(game, initialEvent);
    expectUnchanged(blocked);
    EXPECT_EQ(countItems(), 1);
    EXPECT_EQ(countItems(jar), 1);
    EXPECT_EQ(pNPCStats->pNPCData[initialNpc].dialogue_1_evt_id, initialEvent);
    game.runGameRoutine([] { setIdentity(order[4], base()); });
    const auto accepted = subjects();
    choose(game, initialEvent);
    expectInitial(accepted);
}

GAME_TEST(MM8LichPromotions, NativeTransformationSourceMutationAtFirstFeedbackStopsTheOldTailAfterAtomicReward) {
    Fixture fixture(game, true);
    game.runGameRoutine([] {
        initializeMixed();
        giveItem(order[1]);
    });
    openInitial(game);
    game.runGameRoutine([] { mm8::setItemIdIntoNull(&pParty->pPickedItem, jar); });
    const auto before = subjects();
    Feedback observer([&] {
        expectInitial(before);
        pParty->pCharacters.rosterAt(order[2]).uPrevFace = 17;
    });
    choose(game, initialEvent);
    EXPECT_EQ(observer.sounds, 1);
    EXPECT_EQ(pParty->pCharacters.rosterAt(order[2]).uPrevFace, 17);
    EXPECT_EQ(mm8::characterClassIdentity(pParty->pCharacters.rosterAt(order[4])), promoted());
    EXPECT_FALSE(pParty->_questBits[activeQuest]);
    EXPECT_EQ(countItems(), 0);
}

GAME_TEST(MM8LichPromotions, DISABLED_PromotionReplyAndSheetCapture) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *path = std::getenv("MM8_OFFSCREEN_CAPTURE_PATH");
    const char *sheet = std::getenv("MM8_OFFSCREEN_REPLY_CAPTURE_PATH");
    ASSERT_NE(path, nullptr);
    ASSERT_NE(sheet, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(path));
    ASSERT_TRUE(isOffscreenCapturePath(sheet));
    Fixture fixture(game, true);
    const bool noVideo = engine->config->debug.NoVideo.value();
    ScopeGuard restore([&] { engine->config->debug.NoVideo.setValue(noVideo); });
    engine->config->debug.NoVideo.setValue(false);
    game.runGameRoutine([] { initializeMixed(); });
    game.runGameRoutine([] { giveItem(order[1]); });
    openInitial(game);
    game.runGameRoutine([] { mm8::setItemIdIntoNull(&pParty->pPickedItem, jar); });
    const auto before = subjects();
    choose(game, initialEvent);
    expectInitial(before);
    ASSERT_NE(pMovie_Track, nullptr); // Native room playback must be present in the inspected frame.
    writeOffscreenCapture(path, drawOffscreenGameFrame(game, true));
    game.goToGame();
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_5);
    game.tick();
    game.pressAndReleaseKey(keyboardActionMapping->keyFor(INPUT_ACTION_OPEN_INVENTORY));
    game.tick(2);
    game.pressGuiButton("CharacterWindow_Stats");
    game.tick();
    writeOffscreenCapture(sheet, drawOffscreenGameFrame(game, true));
    EXPECT_EQ(mm8::characterClassIdentity(pParty->activeCharacter()), promoted());
    EXPECT_EQ(pParty->activeCharacter().health, before[order[4]].body.health);
    EXPECT_EQ(pParty->activeCharacter().mana, before[order[4]].body.mana);
    EXPECT_FALSE(window->isVisible());
    EXPECT_FALSE(window->grabsMouse());
}

GAME_TEST(MM8LichPromotions, OriginalPostRewardTopicRemainsDistinctFromFollowupAndOpensOnlyItsOwnRecruitProgression) {
    Fixture fixture(game, true);
    game.runGameRoutine([] {
        initializeMixed();
        giveItem(order[1]);
        pParty->_questBits.reset(static_cast<QuestBit>(37));
    });
    openInitial(game);
    game.runGameRoutine([] { mm8::setItemIdIntoNull(&pParty->pPickedItem, jar); });
    choose(game, initialEvent);
    const auto rewarded = subjects();
    choose(game, 742);
    expectUnchanged(rewarded);
    EXPECT_EQ(current_npc_text, pNPCTopics[936].pText);
    EXPECT_EQ(pNPCStats->pNPCData[initialNpc].dialogue_1_evt_id, 742);
    game.runGameRoutine([] { pParty->_questBits.set(static_cast<QuestBit>(37)); }); // Explicit original recruit prerequisite.
    choose(game, 742);
    expectUnchanged(rewarded);
    EXPECT_EQ(current_npc_text, pNPCTopics[937].pText);
    EXPECT_EQ(pNPCStats->pNPCData[initialNpc].dialogue_1_evt_id, 625);
    EXPECT_EQ(pNPCStats->pNPCData[followupNpc].dialogue_3_evt_id, followupEvent);
    EXPECT_EQ(pNPCStats->pNPCData[followupNpc].dialogue_2_evt_id, 83); // Vampire offer remains independently authored.
}
