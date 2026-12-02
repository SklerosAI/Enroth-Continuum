#include <cstdlib>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8TrollPromotionTestHelpers.h"

#include "Engine/EngineCallObserver.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8EventFeedback.h"
#include "GUI/UI/UICharacter.h"
#include "Io/KeyboardActionMapping.h"
#include "OffscreenCaptureForTest.h"

namespace {
using troll_test::Subject;
using troll_test::activeQuest;
using troll_test::base;
using troll_test::choose;
using troll_test::enterHouse;
using troll_test::expectSubject;
using troll_test::followupEvent;
using troll_test::followupNpc;
using troll_test::honorary;
using troll_test::initialEvent;
using troll_test::initialNpc;
using troll_test::initializeNative;
using troll_test::order;
using troll_test::postEvent;
using troll_test::promoted;
using troll_test::promotedAward;
using troll_test::provider;
using troll_test::recruitQuest;
using troll_test::scope;
using troll_test::selectNpc;
using troll_test::setIdentity;
using troll_test::subjects;
using troll_test::topicButton;
using troll_test::trollHonoraryAward;
using troll_test::unbound;
using troll_test::visibleQuest;

class Fixture {
 public:
    explicit Fixture(EngineController &game, bool registered = false)
        : _game(game), _fix(engine->config->gameplay.FixMM8EmptyEventTargets.value()),
          _damage(engine->config->debug.NoDamage.value()) {
        createNativePromotionHero(game);
        engine->config->gameplay.FixMM8EmptyEventTargets.setValue(true);
        engine->config->debug.NoDamage.setValue(true); // Authored-room access fixture, not campaign travel/combat.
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
    setIdentity(order[0], base()); // Registered4->5 belongs here only by its explicit Troll binding.
    setIdentity(order[3], honorary()); // Registered shadow6 still takes its explicit honorary policy.
    setIdentity(order[4], base());
}

bool takesPromotion(const mm8::ClassFormIdentity &identity) {
    return identity == base() || identity == mm8::ClassFormIdentity{6, std::nullopt};
}

void expectNoRecruitment(size_t size = 5) {
    EXPECT_EQ(pParty->pCharacters.size(), size);
    EXPECT_EQ(pParty->pCharacters.rosterSize(), 50u);
    EXPECT_FALSE(pParty->pCharacters.activeIndexForRoster(12));
    EXPECT_FALSE(pParty->_questBits[recruitQuest]);
    EXPECT_FALSE(pNPCStats->pNPCData[initialNpc].Hired());
    EXPECT_FALSE(pParty->pCharacters.mm8FirstHirePaid(12));
}

void expectInitial(const std::vector<Subject> &before, bool visibility = true) {
    for (size_t roster = 0; roster < before.size(); ++roster) {
        const bool occupied = pParty->pCharacters.activeIndexForRoster(roster).has_value();
        const bool promote = occupied && takesPromotion(before[roster].identity);
        auto identity = before[roster].identity;
        if (promote)
            identity = identity.form ? promoted() : mm8::ClassFormIdentity{7, std::nullopt};
        expectSubject(roster, before[roster], identity, occupied ? (promote ? 35000 : 25000) : 0,
            before[roster].body._achievedAwardsBits[promotedAward] || promote,
            before[roster].body._achievedAwardsBits[trollHonoraryAward] || (occupied && !promote));
    }
    EXPECT_FALSE(pParty->_questBits[activeQuest]);
    EXPECT_EQ(pParty->_questBits[visibleQuest], visibility);
    EXPECT_EQ(pNPCStats->pNPCData[initialNpc].dialogue_2_evt_id, postEvent);
    EXPECT_EQ(pNPCStats->pNPCData[followupNpc].dialogue_1_evt_id, followupEvent);
}

void expectUnchanged(const std::vector<Subject> &before) {
    for (size_t roster = 0; roster < before.size(); ++roster)
        expectSubject(roster, before[roster], before[roster].identity, 0,
            before[roster].body._achievedAwardsBits[promotedAward], before[roster].body._achievedAwardsBits[trollHonoraryAward]);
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

bool hasOfferButton(DialogueId topic) {
    return pDialogueWindow && std::ranges::any_of(pDialogueWindow->vButtons, [topic](const GUIButton *button) {
        return button->msg == UIMSG_SelectHouseNPCDialogueOption && button->msg_param == std::to_underlying(topic);
    });
}

} // namespace

GAME_TEST(MM8TrollPromotions, OriginalInitialProcessesOneThroughFiveWithoutItemsOrAnActiveQuestRequirement) {
    for (size_t count = 1; count <= 5; ++count) {
        Fixture fixture(game);
        game.runGameRoutine([&] {
            initializeNative(std::span(order).first(count));
            if (count % 2)
                pParty->_questBits.reset(activeQuest); // Q68 is cleanup state, not a native reward prerequisite.
        });
        enterHouse(game);
        const auto before = subjects();
        const auto gold = pParty->GetGold();
        const auto time = pParty->GetPlayingTime();
        choose(game, initialEvent);
        expectInitial(before);
        expectNoRecruitment(count);
        EXPECT_EQ(pParty->GetGold(), gold);
        EXPECT_EQ(pParty->GetPlayingTime(), time);
    }
}

GAME_TEST(MM8TrollPromotions, RegisteredFirstAndFifthPublishAllRewardsAndFenceBothTopicSitesWithoutItemWrites) {
    Fixture fixture(game, true);
    game.runGameRoutine([] {
        initializeMixed();
        pParty->_questBits.reset(activeQuest);
        ASSERT_TRUE(mm8::addItemById(&pParty->pCharacters.front().inventory, static_cast<ItemId>(1)));
    });
    enterHouse(game);
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_5);
    game.tick();
    ASSERT_EQ(pParty->activeCharacterIndex(), 4);
    game.runGameRoutine([] {
        ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        mm8::setItemIdIntoNull(&pParty->pPickedItem, static_cast<ItemId>(626));
        pParty->pPickedItem.maxCharges = 79;
        pParty->pPickedItem.mm8RawRecord->setRawByte(MM8ItemByte::MAX_CHARGES, 79);
        pParty->pPickedItem.mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 89);
    }); // Held-source fixture is established after every navigation/portrait input.
    const Item held = pParty->pPickedItem;
    const auto before = subjects();
    Feedback feedback([&] {
        expectInitial(before);
        expectNoRecruitment();
        EXPECT_TRUE(mm8::sameQuestItemSource(pParty->pPickedItem, held));
    });
    choose(game, initialEvent);
    expectInitial(before);
    expectNoRecruitment();
    EXPECT_TRUE(mm8::sameQuestItemSource(pParty->pPickedItem, held));
    EXPECT_GT(feedback.sounds, 0);
}

GAME_TEST(MM8TrollPromotions, LateVisibilityLossIsNativeExecutionCompatibleButRegisteredStrongPreflightRefuses) {
    for (bool registered : {false, true}) {
        Fixture fixture(game, registered);
        game.runGameRoutine([&] {
            if (registered) {
                initializeMixed();
            } else {
                initializeNative();
            }
            pParty->_questBits.reset(visibleQuest);
        });
        enterHouse(game);
        EXPECT_TRUE(topicButton().empty());
        game.goToGame();
        pParty->_questBits.set(visibleQuest);
        enterHouse(game);
        ASSERT_FALSE(topicButton().empty());
        pParty->_questBits.reset(visibleQuest); // Actual offer was visible; stale registered actions recheck Q69.
        const auto before = subjects();
        const std::string reply = current_npc_text;
        Feedback feedback;
        choose(game, initialEvent);
        if (registered) {
            expectUnchanged(before);
            EXPECT_EQ(current_npc_text, reply);
            EXPECT_EQ(feedback.sounds, 0);
            EXPECT_EQ(pNPCStats->pNPCData[initialNpc].dialogue_2_evt_id, initialEvent);
            EXPECT_TRUE(pParty->_questBits[activeQuest]);
        } else {
            expectInitial(before, false); // Native execution itself does not reapply its visibility-only Q69.
        }
        EXPECT_EQ(pNPCStats->pNPCData[followupNpc].dialogue_1_evt_id, followupEvent);
    }
}

GAME_TEST(MM8TrollPromotions, DifferentNpcFollowupUsesHonoraryGateAndReorderedSlotZeroExclusionThenRepeatAwards) {
    Fixture fixture(game);
    game.runGameRoutine([] { initializeNative(); });
    enterHouse(game);
    choose(game, initialEvent);
    game.goToGame();
    game.runGameRoutine([] {
        const std::array<size_t, 5> later = {order[1], order[0], order[2], order[3], order[4]};
        pack_test::setOrder(later, 0);
        for (auto &body : pParty->pCharacters)
            body.classType = CLASS_MM8_TROLL; // Explicit later native progression fixture.
        pParty->pCharacters.front()._achievedAwardsBits.reset(promotedAward);
        pParty->pCharacters.front()._achievedAwardsBits.reset(trollHonoraryAward);
    });
    enterHouse(game, true);
    const auto blocked = subjects();
    choose(game, followupEvent);
    expectUnchanged(blocked);
    game.goToGame();
    pParty->pCharacters.front()._achievedAwardsBits.set(trollHonoraryAward);
    enterHouse(game, true);
    const auto before = subjects();
    choose(game, followupEvent);
    for (size_t roster = 0; roster < before.size(); ++roster) {
        const auto slot = pParty->pCharacters.activeIndexForRoster(roster);
        const bool promote = slot && *slot > 0;
        expectSubject(roster, before[roster], promote ? mm8::ClassFormIdentity{7, std::nullopt} : before[roster].identity, 0,
            before[roster].body._achievedAwardsBits[promotedAward] || promote,
            before[roster].body._achievedAwardsBits[trollHonoraryAward]);
    }
    const auto repeated = subjects();
    choose(game, followupEvent);
    for (size_t roster = 0; roster < repeated.size(); ++roster) {
        const auto slot = pParty->pCharacters.activeIndexForRoster(roster);
        expectSubject(roster, repeated[roster], repeated[roster].identity, 0,
            repeated[roster].body._achievedAwardsBits[promotedAward],
            repeated[roster].body._achievedAwardsBits[trollHonoraryAward] || (slot && *slot > 0));
    }
    EXPECT_EQ(pNPCStats->pNPCData[initialNpc].dialogue_2_evt_id, postEvent);
    EXPECT_EQ(pNPCStats->pNPCData[followupNpc].dialogue_1_evt_id, followupEvent);
}

GAME_TEST(MM8TrollPromotions, RegisteredFollowupTargetsTheOtherNpcAndPromotesAnExactFifthSourceOnly) {
    Fixture fixture(game, true);
    game.runGameRoutine([] { initializeMixed(); });
    enterHouse(game);
    choose(game, initialEvent);
    game.goToGame();
    game.runGameRoutine([] {
        setIdentity(order[4], base());
        const std::array<size_t, 5> later = {order[3], order[1], order[2], order[0], order[4]};
        pack_test::setOrder(later, 1); // First exact honorary-shadow6 body owns the award gate but remains excluded.
    });
    enterHouse(game, true);
    const auto before = subjects();
    Feedback feedback;
    choose(game, followupEvent);
    for (size_t roster = 0; roster < before.size(); ++roster) {
        const auto slot = pParty->pCharacters.activeIndexForRoster(roster);
        const bool promote = slot && *slot > 0 && takesPromotion(before[roster].identity);
        auto identity = before[roster].identity;
        if (promote) identity = identity.form ? promoted() : mm8::ClassFormIdentity{7, std::nullopt};
        expectSubject(roster, before[roster], identity, 0,
            before[roster].body._achievedAwardsBits[promotedAward] || promote,
            before[roster].body._achievedAwardsBits[trollHonoraryAward] || (slot && *slot > 0 && !promote));
    }
    EXPECT_EQ(mm8::characterClassIdentity(pParty->pCharacters.front()), honorary());
    EXPECT_EQ(mm8::characterClassIdentity(pParty->pCharacters.back()), promoted());
    EXPECT_EQ(pNPCStats->pNPCData[initialNpc].dialogue_2_evt_id, postEvent);
}

GAME_TEST(MM8TrollPromotions, UnknownFifthSourceAndForeignOrStaleNpcContextsRefuseBeforeEffects) {
    Fixture fixture(game, true);
    game.runGameRoutine([] { initializeMixed(); setIdentity(order[4], unbound()); });
    enterHouse(game);
    const auto before = subjects();
    Feedback feedback;
    choose(game, initialEvent);
    expectUnchanged(before);
    EXPECT_EQ(feedback.sounds, 0);
    EXPECT_EQ(pNPCStats->pNPCData[initialNpc].dialogue_2_evt_id, initialEvent);
    setIdentity(order[4], base()); // Subsequent scope/generation controls have a fully eligible, bound party.
    const auto beforeContext = subjects();
    const auto selected = makeMM8NpcTopicContext(pNPCStats->pNPCData[initialNpc], 1);
    ASSERT_TRUE(selected);
    selectNpc(game, true);
    runEvent(*selected); // Actual other NPC is now selected; the saved initial scope must not alias it.
    expectUnchanged(beforeContext);
    const auto other = makeMM8NpcTopicContext(pNPCStats->pNPCData[followupNpc], 0);
    ASSERT_TRUE(other);
    auto forged = *other;
    forged.eventId = initialEvent;
    forged.mm8NpcTopic->expectedEventId = initialEvent;
    runEvent(forged);
    expectUnchanged(beforeContext);
    selectNpc(game, false);
    const auto oldGeneration = makeMM8NpcTopicContext(pNPCStats->pNPCData[initialNpc], 1);
    ASSERT_TRUE(oldGeneration);
    auto next = provider();
    engine->_mm8SessionResources = std::move(next);
    runEvent(*oldGeneration);
    expectUnchanged(beforeContext);
    EXPECT_EQ(feedback.sounds, 0);
}

GAME_TEST(MM8TrollPromotions, ReplacementGenerationOrOtherNpcTopicMutationStopsOldFeedbackAfterTerminalPublication) {
    for (bool replacement : {false, true}) {
        Fixture fixture(game, true);
        game.runGameRoutine([] { initializeMixed(); });
        enterHouse(game);
        const auto before = subjects();
        Feedback feedback([&] {
            expectInitial(before);
            if (replacement) {
                auto next = provider();
                engine->_mm8SessionResources = std::move(next);
            } else {
                pNPCStats->pNPCData[followupNpc].dialogue_1_evt_id = 0; // Change the OTHER observed topic site.
            }
        });
        choose(game, initialEvent);
        for (size_t roster = 0; roster < before.size(); ++roster) {
            const bool occupied = pParty->pCharacters.activeIndexForRoster(roster).has_value();
            const bool promote = occupied && takesPromotion(before[roster].identity);
            auto identity = before[roster].identity;
            if (promote) identity = identity.form ? promoted() : mm8::ClassFormIdentity{7, std::nullopt};
            expectSubject(roster, before[roster], identity, occupied ? (promote ? 35000 : 25000) : 0,
                before[roster].body._achievedAwardsBits[promotedAward] || promote,
                before[roster].body._achievedAwardsBits[trollHonoraryAward] || (occupied && !promote));
        }
        EXPECT_EQ(feedback.sounds, 1);
        EXPECT_EQ(pNPCStats->pNPCData[initialNpc].dialogue_2_evt_id, postEvent);
        EXPECT_EQ(pNPCStats->pNPCData[followupNpc].dialogue_1_evt_id, replacement ? followupEvent : 0);
        expectNoRecruitment();
    }
}

GAME_TEST(MM8TrollPromotions, PostPromotion612OpensActualRecruitOfferWithoutAutomaticRegistrationAndEscapeCancels) {
    for (bool registered : {false, true}) {
        Fixture fixture(game, registered);
        game.runGameRoutine([&] { if (registered) initializeMixed(); else initializeNative(); });
        enterHouse(game);
        choose(game, initialEvent);
        const auto beforeOffer = subjects();
        expectNoRecruitment();
        choose(game, postEvent);
        ASSERT_TRUE(hasOfferButton(DIALOGUE_MM8_RECRUIT_JOIN));
        ASSERT_TRUE(hasOfferButton(DIALOGUE_MM8_RECRUIT_DECLINE));
        EXPECT_EQ(current_npc_text, pNPCTopics[197 + 2 * 12].pText);
        expectUnchanged(beforeOffer);
        expectNoRecruitment();
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE); // Decline would itself register; cancel instead.
        game.tick(2);
        expectUnchanged(beforeOffer);
        expectNoRecruitment();
    }
}

GAME_TEST(MM8TrollPromotions, DISABLED_TrollPromotionCapture) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *path = std::getenv("MM8_OFFSCREEN_CAPTURE_PATH");
    ASSERT_NE(path, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(path));
    Fixture fixture(game, true);
    const bool noVideo = engine->config->debug.NoVideo.value();
    ScopeGuard restore([&] { engine->config->debug.NoVideo.setValue(noVideo); });
    engine->config->debug.NoVideo.setValue(false);
    game.runGameRoutine([] { initializeMixed(); });
    enterHouse(game);
    const auto before = subjects();
    choose(game, initialEvent);
    expectInitial(before);
    expectNoRecruitment();
    choose(game, postEvent);
    ASSERT_TRUE(hasOfferButton(DIALOGUE_MM8_RECRUIT_JOIN));
    ASSERT_TRUE(hasOfferButton(DIALOGUE_MM8_RECRUIT_DECLINE));
    ASSERT_NE(pMovie_Track, nullptr); // Actual selected room playback, not a black NoVideo fixture surface.
    auto text = tapes.drawnTexts();
    test.startTaping();
    writeOffscreenCapture(path, drawOffscreenGameFrame(game, true));
    game.tick();
    test.stopTaping();
    const auto offerText = text.flatten();
    const auto prose = [](std::string value) {
        std::erase_if(value, [](char c) { return c == ' ' || c == '\r' || c == '\n' || c == '\t'; });
        return value;
    };
    const auto expectedOffer = prose(pNPCTopics[197 + 2 * 12].pText);
    ASSERT_FALSE(expectedOffer.empty());
    EXPECT_TRUE(std::ranges::any_of(offerText, [&](const DrawnText &line) {
        return prose(line.text).find(expectedOffer) != std::string::npos;
    }));
    EXPECT_EQ(houseNpcs.at(currentHouseNpc).npc, &pNPCStats->pNPCData[initialNpc]);
    EXPECT_EQ(pNPCStats->pNPCData[followupNpc].dialogue_1_evt_id, followupEvent);
    expectNoRecruitment();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    game.goToGame();
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_5);
    game.tick();
    game.pressAndReleaseKey(keyboardActionMapping->keyFor(INPUT_ACTION_OPEN_INVENTORY));
    game.tick(2);
    game.pressGuiButton("CharacterWindow_Stats");
    game.tick();
    test.startTaping();
    game.tick();
    test.stopTaping();
    const auto drawn = text.flatten();
    EXPECT_TRUE(std::ranges::any_of(drawn, [](const DrawnText &line) {
        return line.position == Pointi(16, 33) && line.text.find("Troll-route promoted") != std::string::npos;
    }));
    EXPECT_EQ(pParty->activeCharacter().health, before[order[4]].body.health);
    EXPECT_EQ(pParty->activeCharacter().mana, before[order[4]].body.mana);
    EXPECT_FALSE(window->isVisible());
}
