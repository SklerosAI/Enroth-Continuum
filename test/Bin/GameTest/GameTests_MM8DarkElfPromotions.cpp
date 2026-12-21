#include <algorithm>
#include <array>
#include <cstdlib>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8DarkElfPromotionTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Engine/EngineCallObserver.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/MM8/MM8EventFeedback.h"
#include "GUI/UI/UICharacter.h"
#include "Io/KeyboardActionMapping.h"

namespace {
using dark_elf_test::Subject;
using dark_elf_test::activeQuest;
using dark_elf_test::base;
using dark_elf_test::choose;
using dark_elf_test::completionQuest;
using dark_elf_test::darkElfHonoraryAward;
using dark_elf_test::enterFollowup;
using dark_elf_test::expectSubject;
using dark_elf_test::followupEvent;
using dark_elf_test::followupNpc;
using dark_elf_test::honorary;
using dark_elf_test::initialEvent;
using dark_elf_test::initialNpc;
using dark_elf_test::initializeNative;
using dark_elf_test::order;
using dark_elf_test::postEvent;
using dark_elf_test::promoted;
using dark_elf_test::promotedAward;
using dark_elf_test::provider;
using dark_elf_test::rescue;
using dark_elf_test::rescueQuest;
using dark_elf_test::setIdentity;
using dark_elf_test::subjects;
using dark_elf_test::unbound;

class Fixture {
 public:
    explicit Fixture(EngineController &game, bool registered = false)
        : _game(game), _fix(engine->config->gameplay.FixMM8EmptyEventTargets.value()), _damage(engine->config->debug.NoDamage.value()) {
        createNativePromotionHero(game);
        engine->config->gameplay.FixMM8EmptyEventTargets.setValue(true);
        engine->config->debug.NoDamage.setValue(true); // Access/input fixture, not Murmurwoods combat acceptance.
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

void initializeMixed(std::span<const size_t> occupied = order) {
    initializeNative(occupied);
    setIdentity(order[0], base());
    setIdentity(order[3], honorary());
    setIdentity(order[4], base());
}

bool takesPromotion(const mm8::ClassFormIdentity &identity) {
    return identity == base() || identity == mm8::ClassFormIdentity{10, std::nullopt};
}

void expectInitial(const std::vector<Subject> &before) {
    for (size_t roster = 0; roster < before.size(); ++roster) {
        const bool occupied = pParty->pCharacters.activeIndexForRoster(roster).has_value();
        const bool promote = occupied && takesPromotion(before[roster].identity);
        auto identity = before[roster].identity;
        if (promote)
            identity = identity.form ? promoted() : mm8::ClassFormIdentity{11, std::nullopt};
        expectSubject(roster, before[roster], identity, occupied ? (promote ? 35000 : 25000) : 0,
            before[roster].body._achievedAwardsBits[promotedAward] || promote,
            before[roster].body._achievedAwardsBits[darkElfHonoraryAward] || (occupied && !promote));
        EXPECT_TRUE(mm8::sameQuestInventorySource(pParty->pCharacters.rosterAt(roster).inventory, before[roster].body.inventory));
    }
    EXPECT_FALSE(pParty->_questBits[activeQuest]);
    EXPECT_TRUE(pParty->_questBits[completionQuest]);
    EXPECT_TRUE(pParty->_questBits[rescueQuest]);
    EXPECT_EQ(pNPCStats->pNPCData[initialNpc].dialogue_2_evt_id, postEvent);
    EXPECT_EQ(pNPCStats->pNPCData[followupNpc].dialogue_3_evt_id, followupEvent);
}

void expectUnchanged(const std::vector<Subject> &before) {
    for (size_t roster = 0; roster < before.size(); ++roster)
        expectSubject(roster, before[roster], before[roster].identity, 0,
            before[roster].body._achievedAwardsBits[promotedAward], before[roster].body._achievedAwardsBits[darkElfHonoraryAward]);
}

class Feedback : public EngineCallObserver {
 public:
    explicit Feedback(std::function<void()> first = {}) : _previous(engine->callObserver), _first(std::move(first)) { engine->callObserver = this; }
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
} // namespace

GAME_TEST(MM8DarkElfPromotions, SelectedRescueRequiresItsItemAndInitialRewardKeepsTheStreetOwnerForOneThroughFive) {
    for (bool registered : {false, true}) {
        for (size_t members = 1; members <= 5; ++members) {
            SCOPED_TRACE(fmt::format("registered={} members={}", registered, members));
            Fixture fixture(game, registered);
            game.runGameRoutine([&] {
                if (registered) {
                    initializeMixed(std::span(order).first(members));
                } else {
                    initializeNative(std::span(order).first(members));
                }
            });
            rescue(game, false);
            ASSERT_EQ(current_screen_type, SCREEN_GAME);
            rescue(game);
            ASSERT_EQ(current_screen_type, SCREEN_NPC_DIALOGUE);
            const auto before = subjects();
            Feedback feedback([&] { if (registered) expectInitial(before); });
            choose(game, initialEvent);
            expectInitial(before);
            const auto post = makeMM8NpcTopicContext(pNPCStats->pNPCData[initialNpc], 1);
            ASSERT_TRUE(post);
            EXPECT_EQ(post->eventId, postEvent);
            EXPECT_EQ(post->mm8NpcTopic->surface, MM8NpcTopicSurface::STREET);
            EXPECT_EQ(post->mm8NpcTopic->nativeNpcId, initialNpc);
            const auto rewarded = subjects();
            choose(game, postEvent); // Actual38 is an ordinary reply, never a repeat25 or the other NPC's733.
            expectUnchanged(rewarded);
        }
    }
}

GAME_TEST(MM8DarkElfPromotions, SeparateHouseFollowupGatesOnFirstAwardThenClearsQuestBeforePromotingNewFifth) {
    for (bool registered : {false, true}) {
        Fixture fixture(game, registered);
        game.runGameRoutine([&] {
            if (registered) {
                initializeMixed();
            } else {
                initializeNative();
            }
        });
        rescue(game);
        choose(game, initialEvent);
        game.goToGame();
        game.runGameRoutine([&] {
            if (registered) {
                setIdentity(order[4], base());
            } else {
                pParty->pCharacters.rosterAt(order[4]).classType = CLASS_MM8_DARK_ELF;
            }
            const std::array<size_t, 5> later = {order[3], order[1], order[2], order[0], order[4]};
            pack_test::setOrder(later, 1);
            pParty->pCharacters.front()._achievedAwardsBits.reset(promotedAward);
            pParty->pCharacters.front()._achievedAwardsBits.reset(darkElfHonoraryAward);
            pParty->_questBits.set(activeQuest);
        });
        enterFollowup(game);
        const auto refused = subjects();
        choose(game, followupEvent);
        expectUnchanged(refused);
        EXPECT_TRUE(pParty->_questBits[activeQuest]);
        pParty->pCharacters.front()._achievedAwardsBits.set(darkElfHonoraryAward);
        const auto before = subjects();
        choose(game, followupEvent);
        EXPECT_FALSE(pParty->_questBits[activeQuest]);
        for (size_t roster = 0; roster < before.size(); ++roster) {
            const auto slot = pParty->pCharacters.activeIndexForRoster(roster);
            const bool promote = slot && *slot > 0 && takesPromotion(before[roster].identity);
            auto identity = before[roster].identity;
            if (promote)
                identity = identity.form ? promoted() : mm8::ClassFormIdentity{11, std::nullopt};
            expectSubject(roster, before[roster], identity, 0,
                before[roster].body._achievedAwardsBits[promotedAward] || promote,
                before[roster].body._achievedAwardsBits[darkElfHonoraryAward] || (slot && *slot > 0 && !promote));
        }
        EXPECT_EQ(mm8::characterClassIdentity(pParty->pCharacters.back()), registered ? promoted() : mm8::ClassFormIdentity(11, std::nullopt));

        // Post-success repeat: a second ordinary press of the same house 733 button in this same game. Both checked 733
        // grammars have no visibility gate or topic write, and success gates only on the first member's award, so the
        // topic stays. Every slot>0 body is now non-source. Only a missing award20 may be added, nothing else.
        const auto repeat = subjects();
        std::vector<std::optional<size_t>> slots;
        int honorary0 = 0;
        int promoted0 = 0;
        int gained = 0;
        for (size_t roster = 0; roster < repeat.size(); ++roster) {
            slots.push_back(pParty->pCharacters.activeIndexForRoster(roster));
            honorary0 += repeat[roster].body._achievedAwardsBits[darkElfHonoraryAward];
            promoted0 += repeat[roster].body._achievedAwardsBits[promotedAward];
            if (slots.back() && *slots.back() > 0) {
                EXPECT_FALSE(takesPromotion(repeat[roster].identity));
                gained += !repeat[roster].body._achievedAwardsBits[darkElfHonoraryAward];
            }
        }
        EXPECT_FALSE(repeat[order[4]].body._achievedAwardsBits[darkElfHonoraryAward]); // New fifth received only award19.
        const auto *resources = engine->_mm8SessionResources.get();
        const auto generation = resources ? resources->generation() : 0;
        const int initialTopic = pNPCStats->pNPCData[initialNpc].dialogue_2_evt_id;
        const HouseId initialHouse = pNPCStats->pNPCData[initialNpc].house;
        const bool completed = pParty->_questBits[completionQuest];
        const bool rescued = pParty->_questBits[rescueQuest];
        const ItemId held = pParty->pPickedItem.itemId;
        const int rescueItems = dark_elf_test::countItems();
        auto activeTape = tapes.custom([] { return static_cast<bool>(pParty->_questBits[activeQuest]); });
        auto completionTape = tapes.custom([] { return static_cast<bool>(pParty->_questBits[completionQuest]); });
        auto rescueTape = tapes.custom([] { return static_cast<bool>(pParty->_questBits[rescueQuest]); });
        auto honoraryTape = tapes.custom([] {
            int count = 0;
            for (const auto &body : pParty->pCharacters.roster())
                count += body._achievedAwardsBits[darkElfHonoraryAward];
            return count;
        });
        auto promotionTape = tapes.custom([] {
            int count = 0;
            for (const auto &body : pParty->pCharacters.roster())
                count += body._achievedAwardsBits[promotedAward];
            return count;
        });
        auto experienceTape = tapes.totalExperience();
        auto itemTape = tapes.totalItemCount();
        auto goldTape = tapes.gold();
        auto foodTape = tapes.food();
        auto screenTape = tapes.screen();
        test.startTaping();
        game.tick(); // Prime the passive tapes with a pre-press frame. No input.
        choose(game, followupEvent); // Ordinary repeat press. Its helper asserts the visible current 733 button.
        test.stopTaping();
        EXPECT_EQ(activeTape, tape(false));
        EXPECT_EQ(completionTape, tape(completed));
        EXPECT_EQ(rescueTape, tape(rescued));
        EXPECT_EQ(honoraryTape, gained ? tape(honorary0, honorary0 + gained) : tape(honorary0));
        EXPECT_EQ(promotionTape, tape(promoted0));
        EXPECT_EQ(experienceTape, tape(experienceTape.front()));
        EXPECT_EQ(itemTape, tape(itemTape.front()));
        EXPECT_EQ(goldTape, tape(goldTape.front()));
        EXPECT_EQ(foodTape, tape(foodTape.front()));
        EXPECT_EQ(screenTape, tape(SCREEN_HOUSE));
        for (size_t roster = 0; roster < repeat.size(); ++roster) {
            const auto slot = pParty->pCharacters.activeIndexForRoster(roster);
            EXPECT_EQ(slot, slots[roster]);
            expectSubject(roster, repeat[roster], repeat[roster].identity, 0, repeat[roster].body._achievedAwardsBits[promotedAward],
                repeat[roster].body._achievedAwardsBits[darkElfHonoraryAward] || (slot && *slot > 0));
            EXPECT_TRUE(mm8::sameQuestInventorySource(pParty->pCharacters.rosterAt(roster).inventory, repeat[roster].body.inventory));
        }
        EXPECT_EQ(pParty->pPickedItem.itemId, held);
        EXPECT_EQ(dark_elf_test::countItems(), rescueItems);
        EXPECT_EQ(pNPCStats->pNPCData[followupNpc].dialogue_3_evt_id, followupEvent);
        EXPECT_EQ(pNPCStats->pNPCData[initialNpc].dialogue_2_evt_id, initialTopic);
        EXPECT_EQ(pNPCStats->pNPCData[initialNpc].house, initialHouse);
        EXPECT_EQ(houseNpcs.at(currentHouseNpc).npc, &pNPCStats->pNPCData[followupNpc]);
        EXPECT_EQ(engine->_mm8SessionResources.get(), resources);
        if (resources)
            EXPECT_EQ(resources->generation(), generation);
        EXPECT_EQ(mm8::characterClassIdentity(pParty->pCharacters.back()), registered ? promoted() : mm8::ClassFormIdentity(11, std::nullopt));
    }
}

GAME_TEST(MM8DarkElfPromotions, ForgedHouseAndUnboundLastBodyCannotRewardTheRescuedStreetParty) {
    Fixture fixture(game, true);
    game.runGameRoutine([] { initializeMixed(); });
    rescue(game);
    const auto context = makeMM8NpcTopicContext(pNPCStats->pNPCData[initialNpc], 1);
    ASSERT_TRUE(context);
    auto forged = *context;
    forged.mm8NpcTopic->surface = MM8NpcTopicSurface::HOUSE;
    forged.mm8NpcTopic->surfaceHouseId = 304;
    auto before = subjects();
    game.runGameRoutine([&] {
        const auto denied = runEventWithResult(forged);
        EXPECT_TRUE(denied.scopedPromotionHandled); // A denial stops the ordinary UI tail without a refresh receipt.
        EXPECT_FALSE(denied.postContext);
    });
    expectUnchanged(before);
    EXPECT_TRUE(pParty->_questBits[activeQuest]);
    game.runGameRoutine([] { setIdentity(order[4], unbound()); });
    before = subjects();
    choose(game, initialEvent);
    expectUnchanged(before);
    EXPECT_TRUE(pParty->_questBits[activeQuest]);
    EXPECT_EQ(pNPCStats->pNPCData[initialNpc].dialogue_2_evt_id, initialEvent);
    game.runGameRoutine([] { setIdentity(order[4], base()); });
    before = subjects();
    choose(game, initialEvent);
    expectInitial(before);
}

GAME_TEST(MM8DarkElfPromotions, SecondaryCompletionMutationStopsOldFeedbackAfterWholeRewardPublication) {
    Fixture fixture(game, true);
    game.runGameRoutine([] { initializeMixed(); });
    rescue(game);
    const auto before = subjects();
    Feedback feedback([&] {
        expectInitial(before);
        pParty->_questBits.reset(rescueQuest);
    });
    choose(game, initialEvent);
    EXPECT_EQ(feedback.sounds, 1);
    EXPECT_FALSE(pParty->_questBits[rescueQuest]);
    EXPECT_FALSE(pParty->_questBits[activeQuest]);
    EXPECT_EQ(mm8::characterClassIdentity(pParty->pCharacters.back()), promoted());
}

GAME_TEST(MM8DarkElfPromotions, DISABLED_RescueReplyAndSheetCapture) {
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
    game.runGameRoutine([] { initializeMixed(); });
    rescue(game);
    const auto before = subjects();
    choose(game, initialEvent);
    expectInitial(before);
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
