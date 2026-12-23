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

#include "MM8DragonPromotionTestHelpers.h"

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
using dragon_test::Site;
using dragon_test::Subject;
using dragon_test::activeQuest;
using dragon_test::base;
using dragon_test::choose;
using dragon_test::countItems;
using dragon_test::enterHouse;
using dragon_test::expectSubject;
using dragon_test::followupEvent;
using dragon_test::giveItem;
using dragon_test::honorary;
using dragon_test::initialEvent;
using dragon_test::initializeNative;
using dragon_test::loadSiteMap;
using dragon_test::mainNpc;
using dragon_test::moveToCouncil;
using dragon_test::moveToCave;
using dragon_test::prepareSite;
using dragon_test::relocatedNpc;
using dragon_test::siteSpec;
using dragon_test::sites;
using dragon_test::visibleQuest;
using dragon_test::dragonHonoraryAward;
using dragon_test::order;
using dragon_test::promoted;
using dragon_test::promotedAward;
using dragon_test::provider;
using dragon_test::questItem;
using dragon_test::setIdentity;
using dragon_test::subjects;
using dragon_test::topicButton;
using dragon_test::unbound;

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

void prepareVictoryCertificate(EngineController &game) {
    game.runGameRoutine([] {
        initializeMixed();
        pParty->pCharacters.front().name = "Certificate captain";
        pParty->pCharacters.front().experience = 365000;
        pParty->pCharacters[1].name = "Other member";
        pParty->pCharacters[1].experience = 99000000;
    });
    moveToCouncil(game);
    game.runGameRoutine([] { pParty->playing_time = Time::fromTicks(0x21c00) + Duration::fromDays(30); });
}

void expectVictoryCertificate(const AccessibleVector<std::string> &lines) {
    const auto &captain = pParty->pCharacters.front();
    EXPECT_CONTAINS(lines, localization->str(LSTR_CONGRATULATIONS));
    EXPECT_CONTAINS(lines, localization->format(LSTR_S_THE_LEVEL_U_S, captain.name, captain.GetBaseLevel(), localization->className(captain)));
    auto withoutWhitespace = [](std::string text) {
        std::erase_if(text, ascii::isSpace);
        return text;
    };
    const std::string narrative = withoutWhitespace(localization->str(static_cast<LstrId>(676)));
    ASSERT_FALSE(narrative.empty());
    EXPECT_TRUE(std::ranges::any_of(lines, [&](const std::string &line) { return withoutWhitespace(line) == narrative; }));
    EXPECT_CONTAINS(lines, fmt::format("{} 0 {}, 1 {}, 2 {} ", localization->str(LSTR_TOTAL_TIME), localization->str(LSTR_YEARS),
        localization->str(LSTR_MONTH), localization->str(LSTR_DAYS)));
    EXPECT_TRUE(std::ranges::none_of(lines, [](const std::string &line) { return line.contains("Other member"); }));
    EXPECT_CONTAINS(lines, localization->format(LSTR_YOUR_SCORE_LU, 12166));
}

bool takesPromotion(const mm8::ClassFormIdentity &identity) {
    return identity == base() || identity == mm8::ClassFormIdentity{14, std::nullopt};
}

void expectInitial(const std::vector<Subject> &before, int remaining = 0) {
    for (size_t roster = 0; roster < before.size(); ++roster) {
        const bool occupied = pParty->pCharacters.activeIndexForRoster(roster).has_value();
        const bool promote = occupied && takesPromotion(before[roster].identity);
        auto identity = before[roster].identity;
        if (promote)
            identity = identity.form ? promoted() : mm8::ClassFormIdentity{15, std::nullopt};
        expectSubject(roster, before[roster], identity, occupied ? (promote ? 35000 : 25000) : 0,
            before[roster].body._achievedAwardsBits[promotedAward] || promote,
            before[roster].body._achievedAwardsBits[dragonHonoraryAward] || (occupied && !promote));
    }
    EXPECT_EQ(countItems(), remaining);
    EXPECT_FALSE(pParty->_questBits[activeQuest]);
    EXPECT_TRUE(pParty->_questBits[visibleQuest]);
    EXPECT_EQ(pNPCStats->pNPCData[mainNpc].dialogue_3_evt_id, followupEvent);
    EXPECT_EQ(pNPCStats->pNPCData[relocatedNpc].dialogue_3_evt_id, followupEvent);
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

class QuestRecipientProbe : public EngineCallObserver {
 public:
    QuestRecipientProbe() : _previous(engine->callObserver) { engine->callObserver = this; }
    ~QuestRecipientProbe() override { engine->callObserver = _previous; }
    int reactions = 0;

 private:
    void notify(EngineCall call, const std::type_info &type, const void *data) override {
        if (call != CALL_PLAY_SPEECH || type != typeid(SpeechId) || *static_cast<const SpeechId *>(data) != SPEECH_AWARD_GOT)
            return;
        ++reactions;
        // Presentation-only probe. Native award reactions choose WideSmile and reset their actual receiver's elapsed
        // timer after this notification. Reset all presentation timers before EACH reaction to identify the last one.
        for (auto &body : pParty->pCharacters) {
            body.portrait = PORTRAIT_NORMAL;
            body.portraitTimePassed = Duration::fromRealtimeSeconds(1000);
            body.portraitTimeLength = Duration::fromRealtimeSeconds(3600);
        }
    }
    EngineCallObserver *_previous;
};

void expectUnchanged(const std::vector<Subject> &before) {
    for (size_t roster = 0; roster < before.size(); ++roster) {
        expectSubject(roster, before[roster], before[roster].identity, 0,
            before[roster].body._achievedAwardsBits[promotedAward], before[roster].body._achievedAwardsBits[dragonHonoraryAward]);
        EXPECT_TRUE(mm8::sameQuestInventorySource(pParty->pCharacters.rosterAt(roster).inventory, before[roster].body.inventory));
    }
}

} // namespace

GAME_TEST(MM8DragonPromotions, OriginalMainQuestHandlesOneThroughFiveWithOneItemAndNoTerminalRemoval) {
    for (size_t count = 1; count <= 5; ++count) {
        SCOPED_TRACE(count);
        Fixture fixture(game);
        game.runGameRoutine([&] { initializeNative(std::span(order).first(count)); giveItem(order[0]); });
        prepareSite(game, Site::MAIN_CAVE);
        enterHouse(game, Site::MAIN_CAVE);
        const auto before = subjects();
        choose(game, Site::MAIN_CAVE, initialEvent);
        expectInitial(before); // One possession gate; per-promotion shortages exhaust silently.
    }
}

GAME_TEST(MM8DragonPromotions, OriginalAndRegisteredInitialAndFollowupUseAllThreeActualRelocationSites) {
    for (bool registered : {false, true}) {
        for (Site site : sites) {
            SCOPED_TRACE(fmt::format("registered={} site={}", registered, static_cast<int>(site)));
            Fixture fixture(game, registered);
            game.runGameRoutine([&] {
                if (registered) {
                    initializeMixed();
                } else {
                    initializeNative();
                }
                giveItem(order[0]);
            });
            prepareSite(game, site); // Native leave/reload scripts, never direct NPC.house/topic assignments.
            enterHouse(game, site);
            const auto before = subjects(); // Story XP, when present, was independently checked before this snapshot.
            Feedback feedback([&] { if (registered) expectInitial(before); });
            choose(game, site, initialEvent);
            expectInitial(before);
            EXPECT_EQ(feedback.sounds, 13);
            const auto post = makeMM8NpcTopicContext(pNPCStats->pNPCData[siteSpec(site).npc], 2);
            ASSERT_TRUE(post);
            ASSERT_TRUE(isCurrentMM8NpcTopicContext(*post));
            EXPECT_EQ(post->eventId, followupEvent);
            EXPECT_EQ(post->mm8NpcTopic->nativeNpcId, siteSpec(site).npc);
            EXPECT_EQ(post->mm8NpcTopic->surfaceHouseId, std::to_underlying(siteSpec(site).house));
            game.goToGame();
            game.runGameRoutine([&] {
                if (registered) setIdentity(order[4], base());
                else pParty->pCharacters.rosterAt(order[4]).classType = CLASS_MM8_DRAGON;
                const std::array<size_t, 5> later = {order[3], order[1], order[2], order[0], order[4]};
                pack_test::setOrder(later, 1);
            });
            enterHouse(game, site); // Same actual site, with a reordered gate holder and a new fifth source.
            pParty->pCharacters.front()._achievedAwardsBits.reset(promotedAward);
            pParty->pCharacters.front()._achievedAwardsBits.reset(dragonHonoraryAward);
            const auto blocked = subjects();
            choose(game, site, followupEvent);
            expectUnchanged(blocked);
            pParty->pCharacters.front()._achievedAwardsBits.set(dragonHonoraryAward); // Explicit later-party award fixture.
            const auto later = subjects();
            choose(game, site, followupEvent);
            for (size_t roster = 0; roster < later.size(); ++roster) {
                const auto slot = pParty->pCharacters.activeIndexForRoster(roster);
                const bool promote = slot && *slot > 0 && takesPromotion(later[roster].identity);
                auto identity = later[roster].identity;
                if (promote) identity = identity.form ? promoted() : mm8::ClassFormIdentity{15, std::nullopt};
                expectSubject(roster, later[roster], identity, 0,
                    later[roster].body._achievedAwardsBits[promotedAward] || promote,
                    later[roster].body._achievedAwardsBits[dragonHonoraryAward] || (slot && *slot > 0 && !promote));
                EXPECT_TRUE(mm8::sameQuestInventorySource(pParty->pCharacters.rosterAt(roster).inventory, later[roster].body.inventory));
            }
            const auto fifthTarget = registered ? promoted() : mm8::ClassFormIdentity{15, std::nullopt};
            EXPECT_EQ(mm8::characterClassIdentity(pParty->pCharacters.back()), fifthTarget);

            // Second ordinary followup press at the same actual site, same game, no new fixtures. The admitted
            // followup grammar (MM8PromotionBindings.cpp:500-544) has no topic or quest write, so the topic remains
            // and choose() requires its live button and current context. Slot zero keeps the explicit honorary
            // gate above. Every later occupant is now outside the source role, so a repeat may only add honorary.
            const auto repeated = subjects();
            const int repeatedItems = countItems();
            const bool repeatedActive = pParty->_questBits[activeQuest];
            const bool repeatedVisible = pParty->_questBits[visibleQuest];
            const auto repeatedGold = pParty->GetGold();
            const auto repeatedBank = pParty->GetBankGold();
            const auto repeatedFood = pParty->GetFood();
            for (size_t roster = 0; roster < repeated.size(); ++roster) {
                const auto slot = pParty->pCharacters.activeIndexForRoster(roster);
                ASSERT_FALSE(slot && *slot > 0 && takesPromotion(repeated[roster].identity)); // Nothing left to promote.
            }
            choose(game, site, followupEvent);
            for (size_t roster = 0; roster < repeated.size(); ++roster) {
                const auto slot = pParty->pCharacters.activeIndexForRoster(roster);
                expectSubject(roster, repeated[roster], repeated[roster].identity, 0,
                    repeated[roster].body._achievedAwardsBits[promotedAward],
                    repeated[roster].body._achievedAwardsBits[dragonHonoraryAward] || (slot && *slot > 0));
                EXPECT_TRUE(mm8::sameQuestInventorySource(pParty->pCharacters.rosterAt(roster).inventory, repeated[roster].body.inventory));
            }
            EXPECT_EQ(mm8::characterClassIdentity(pParty->pCharacters.back()), fifthTarget);
            EXPECT_EQ(countItems(), repeatedItems);
            EXPECT_EQ(pParty->_questBits[activeQuest], repeatedActive);
            EXPECT_EQ(pParty->_questBits[visibleQuest], repeatedVisible);
            EXPECT_EQ(pParty->GetGold(), repeatedGold);
            EXPECT_EQ(pParty->GetBankGold(), repeatedBank);
            EXPECT_EQ(pParty->GetFood(), repeatedFood);
            EXPECT_EQ(pNPCStats->pNPCData[mainNpc].dialogue_3_evt_id, followupEvent);
            EXPECT_EQ(pNPCStats->pNPCData[relocatedNpc].dialogue_3_evt_id, followupEvent);
            EXPECT_EQ(pNPCStats->pNPCData[siteSpec(site).npc].house, siteSpec(site).house);
            EXPECT_FALSE(topicButton().empty());
            const int successReply = engine->_globalEventMap.instruction(followupEvent, 5).data.text_id;
            EXPECT_EQ(current_npc_text, pNPCTopics.at(successReply - 1).pText); // Not the step3 missing-award reply.
        }
    }
}

GAME_TEST(MM8DragonPromotions, QuestSubtractionReactionAlwaysReturnsToFirstOccupiedAfterAnyFifthBranch) {
    for (bool registered : {false, true}) {
        for (int fifth = 0; fifth < 3; ++fifth) {
            Fixture fixture(game, registered);
            game.runGameRoutine([&] {
                if (registered) {
                    initializeMixed();
                } else {
                    initializeNative();
                }
                if (fifth == 1) {
                    if (registered) setIdentity(order[4], honorary());
                    else pParty->pCharacters.back().classType = CLASS_MM8_NECROMANCER;
                }
                if (fifth == 2)
                    pack_test::setOrder(std::span(order).first(4), 0);
                giveItem(order[0]);
            });
            prepareSite(game, Site::MAIN_CAVE);
            enterHouse(game, Site::MAIN_CAVE);
            QuestRecipientProbe probe;
            choose(game, Site::MAIN_CAVE, initialEvent);
            EXPECT_EQ(probe.reactions, fifth == 2 ? 5 : 6); // Each new award, then the one quest-subtract reaction.
            for (size_t slot = 0; slot < pParty->pCharacters.size(); ++slot) {
                if (slot == 0)
                    EXPECT_LT(pParty->pCharacters[slot].portraitTimePassed, Duration::fromRealtimeSeconds(1000));
                else
                    EXPECT_GE(pParty->pCharacters[slot].portraitTimePassed, Duration::fromRealtimeSeconds(1000));
            }
        }
    }
}

GAME_TEST(MM8DragonPromotions, BothStoryBitsSelectExactlyTwoSuccessRepliesWithoutActiveQuestEligibility) {
    for (bool registered : {false, true}) {
        for (int bits = 0; bits < 4; ++bits) {
            SCOPED_TRACE(fmt::format("registered={} bits={}", registered, bits));
            Fixture fixture(game, registered);
            game.runGameRoutine([&] {
                if (registered) {
                    initializeMixed();
                } else {
                    initializeNative();
                }
                giveItem(order[0]);
            });
            prepareSite(game, Site::MAIN_CAVE);
            enterHouse(game, Site::MAIN_CAVE);
            pParty->_questBits.set(static_cast<QuestBit>(21), bits & 1);
            pParty->_questBits.set(static_cast<QuestBit>(22), bits & 2);
            pParty->_questBits.reset(activeQuest); // Cleanup state, not either native reward or registered preflight eligibility.
            const auto before = subjects();
            choose(game, Site::MAIN_CAVE, initialEvent);
            expectInitial(before);
            const int reply = engine->_globalEventMap.instruction(initialEvent, bits == 1 ? 13 : 11).data.text_id;
            EXPECT_EQ(current_npc_text, pNPCTopics.at(reply - 1).pText);
        }
    }
}

GAME_TEST(MM8DragonPromotions, LateItemLossAndRegisteredStaleVisibilityRefuseBeforeRewards) {
    for (bool registered : {false, true}) {
        for (bool loseVisibility : {false, true}) {
            Fixture fixture(game, registered);
            game.runGameRoutine([&] {
                if (registered) {
                    initializeMixed();
                } else {
                    initializeNative();
                }
                giveItem(order[0]);
            });
            prepareSite(game, Site::MAIN_CAVE);
            enterHouse(game, Site::MAIN_CAVE);
            ASSERT_FALSE(topicButton().empty());
            if (loseVisibility) {
                pParty->_questBits.reset(visibleQuest);
            } else {
                auto &inventory = pParty->pCharacters.front().inventory;
                (void)inventory.take(inventory.find(questItem));
            }
            const auto before = subjects();
            const auto oldReply = current_npc_text;
            Feedback feedback;
            choose(game, Site::MAIN_CAVE, initialEvent);
            if (loseVisibility && !registered) {
                // Native execution checks the item only; stronger registered stale-action refusal is explicit.
                for (size_t roster = 0; roster < before.size(); ++roster) {
                    const auto slot = pParty->pCharacters.activeIndexForRoster(roster);
                    const bool promote = slot && takesPromotion(before[roster].identity);
                    expectSubject(roster, before[roster], promote ? mm8::ClassFormIdentity{15, std::nullopt} : before[roster].identity,
                        slot ? (promote ? 35000 : 25000) : 0, before[roster].body._achievedAwardsBits[promotedAward] || promote,
                        before[roster].body._achievedAwardsBits[dragonHonoraryAward] || (slot && !promote));
                }
                EXPECT_FALSE(pParty->_questBits[visibleQuest]);
            } else {
                expectUnchanged(before);
                EXPECT_EQ(feedback.sounds, 0);
                EXPECT_EQ(pNPCStats->pNPCData[mainNpc].dialogue_3_evt_id, initialEvent);
                EXPECT_EQ(pNPCStats->pNPCData[relocatedNpc].dialogue_3_evt_id, initialEvent);
                if (loseVisibility) {
                    EXPECT_EQ(current_npc_text, oldReply);
                } else {
                    const int reply = engine->_globalEventMap.instruction(initialEvent, 7).data.text_id;
                    EXPECT_EQ(current_npc_text, pNPCTopics.at(reply - 1).pText);
                }
            }
        }
    }
}

GAME_TEST(MM8DragonPromotions, SurplusAndHonoraryItemsProveThereIsNoExtraTerminalCleanup) {
    for (bool registered : {false, true}) {
        for (bool onlyHonorary : {false, true}) {
            Fixture fixture(game, registered);
            game.runGameRoutine([&] {
                if (registered && !onlyHonorary) {
                    initializeMixed();
                } else {
                    initializeNative();
                }
                if (onlyHonorary) {
                    for (auto &body : pParty->pCharacters)
                        body.classType = CLASS_MM8_NECROMANCER;
                    if (registered) {
                        setIdentity(order[0], honorary());
                        setIdentity(order[4], honorary());
                    }
                }
                for (size_t roster : order)
                    giveItem(roster); // Distributed native geometry; no overfilled single-bag setup.
            });
            prepareSite(game, Site::MAIN_CAVE);
            enterHouse(game, Site::MAIN_CAVE);
            const auto before = subjects();
            Feedback feedback([&] { if (registered) expectInitial(before, onlyHonorary ? 5 : 2); });
            choose(game, Site::MAIN_CAVE, initialEvent);
            expectInitial(before, onlyHonorary ? 5 : 2);
        }
    }
}

GAME_TEST(MM8DragonPromotions, HeldItemTakesOnlyOneRemovalBeforeAnyActiveBagOrFirstBagCopy) {
    for (bool registered : {false, true}) {
        Fixture fixture(game, registered);
        game.runGameRoutine([&] {
            initializeNative();
            for (auto &body : pParty->pCharacters)
                body.classType = CLASS_MM8_NECROMANCER;
            if (registered) setIdentity(order[0], base());
            else pParty->pCharacters.front().classType = CLASS_MM8_DRAGON;
            giveItem(order[0]); giveItem(order[3]);
        });
        prepareSite(game, Site::MAIN_CAVE);
        enterHouse(game, Site::MAIN_CAVE);
        game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_4);
        game.tick();
        game.runGameRoutine([] {
            ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
            mm8::setItemIdIntoNull(&pParty->pPickedItem, questItem);
            pParty->pPickedItem.maxCharges = 79;
            pParty->pPickedItem.mm8RawRecord->setRawByte(MM8ItemByte::MAX_CHARGES, 79);
            pParty->pPickedItem.mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 89);
        }); // After all navigation and portrait selection, which otherwise stows held items.
        const auto before = subjects();
        choose(game, Site::MAIN_CAVE, initialEvent);
        expectInitial(before, 2);
        EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        EXPECT_EQ(pParty->pPickedItem.maxCharges, 79);
        EXPECT_EQ(std::to_integer<int>(pParty->pPickedItem.mm8RawRecord->bytes()[27]), 89);
        for (size_t roster : order)
            EXPECT_TRUE(mm8::sameQuestInventorySource(pParty->pCharacters.rosterAt(roster).inventory, before[roster].body.inventory));
    }
}

GAME_TEST(MM8DragonPromotions, OldMainContextAndForgedOtherSitesRefuseAfterActualRelocation) {
    Fixture fixture(game, true);
    game.runGameRoutine([] { initializeMixed(); giveItem(order[0]); });
    prepareSite(game, Site::MAIN_CAVE);
    enterHouse(game, Site::MAIN_CAVE);
    const auto main = makeMM8NpcTopicContext(pNPCStats->pNPCData[mainNpc], 2);
    ASSERT_TRUE(main);
    moveToCouncil(game);
    enterHouse(game, Site::RELOCATED_COUNCIL);
    const auto before = subjects();
    Feedback feedback;
    runEvent(*main);
    expectUnchanged(before);
    const auto current = makeMM8NpcTopicContext(pNPCStats->pNPCData[relocatedNpc], 2);
    ASSERT_TRUE(current);
    for (int variant = 0; variant < 4; ++variant) {
        auto forged = *current;
        if (variant == 0) forged.mm8NpcTopic->nativeNpcId = mainNpc;
        if (variant == 1) forged.mm8NpcTopic->surfaceHouseId = 178;
        if (variant == 2) forged.mm8NpcTopic->loadedMapId = 28;
        if (variant == 3) forged.mm8NpcTopic->surface = MM8NpcTopicSurface::STREET;
        runEvent(forged);
        expectUnchanged(before);
    }
    auto replacement = provider();
    engine->_mm8SessionResources = std::move(replacement);
    runEvent(*current);
    expectUnchanged(before);
    EXPECT_EQ(feedback.sounds, 0);
}

GAME_TEST(MM8DragonPromotions, UnknownLastExactFormRefusesTheWholeInvocationAtEveryActualSite) {
    for (Site site : sites) {
        Fixture fixture(game, true);
        game.runGameRoutine([] { initializeMixed(); setIdentity(order[4], unbound()); giveItem(order[0]); });
        prepareSite(game, site);
        enterHouse(game, site);
        const auto before = subjects();
        const auto reply = current_npc_text;
        Feedback feedback;
        choose(game, site, initialEvent);
        expectUnchanged(before);
        EXPECT_EQ(current_npc_text, reply);
        EXPECT_TRUE(pParty->_questBits[activeQuest]);
        EXPECT_EQ(pNPCStats->pNPCData[mainNpc].dialogue_3_evt_id, initialEvent);
        EXPECT_EQ(pNPCStats->pNPCData[relocatedNpc].dialogue_3_evt_id, initialEvent);
        EXPECT_EQ(feedback.sounds, 0);
    }
}

GAME_TEST(MM8DragonPromotions, StoryBitMutationOrNoEffectReentryStopsFeedbackAfterTerminalPublication) {
    for (bool reenter : {false, true}) {
        Fixture fixture(game, true);
        game.runGameRoutine([] { initializeMixed(); giveItem(order[0]); });
        prepareSite(game, Site::MAIN_CAVE);
        enterHouse(game, Site::MAIN_CAVE);
        const auto before = subjects();
        Feedback feedback([&] {
            expectInitial(before);
            if (reenter) {
                // Synthetic observer reentry into the UNCHANGED original trigger at step0: it stops without effects.
                ASSERT_EQ(engine->_localEventMap.instruction(10, 0).opcode, EVENT_OnMapLeave);
                runEvent(EvtContext(EVT_SOURCE_MAP, 10));
            } else {
                pParty->_questBits.set(static_cast<QuestBit>(21)); // Both story inputs belong to the exact source fence.
            }
        });
        choose(game, Site::MAIN_CAVE, initialEvent);
        expectInitial(before);
        EXPECT_EQ(feedback.sounds, 1);
    }
}

GAME_TEST(MM8DragonPromotions, DISABLED_DragonPromotionCapture) {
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
    game.runGameRoutine([] { initializeMixed(); giveItem(order[0]); });
    prepareSite(game, Site::MAIN_CAVE);
    enterHouse(game, Site::MAIN_CAVE);
    ASSERT_NE(pMovie_Track, nullptr);
    const auto before = subjects();
    choose(game, Site::MAIN_CAVE, initialEvent);
    expectInitial(before);
    game.goToGame(); // Remain on D17; no departure may re-relocate NPC66 while capturing this site.
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_5);
    game.tick();
    game.pressAndReleaseKey(keyboardActionMapping->keyFor(INPUT_ACTION_OPEN_INVENTORY));
    game.tick(2);
    game.pressGuiButton("CharacterWindow_Stats");
    game.tick();
    ASSERT_EQ(current_character_screen_window, WINDOW_CHARACTER_STATS);
    auto text = tapes.drawnTexts();
    auto quads = tapes.hudQuads();
    test.startTaping();
    writeOffscreenCapture(path, drawOffscreenGameFrame(game, true));
    game.tick();
    test.stopTaping();
    EXPECT_TRUE(std::ranges::any_of(text.flatten(), [](const DrawnText &line) {
        return line.position == Pointi(16, 33) && line.text.find("Dragon-route promoted") != std::string::npos;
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

GAME_TEST(MM8DragonPromotions, VictoryCertificateDrawsTheHeroAndScore) {
    // The certificate scores the first party member before the epilogue awards experience.
    Fixture fixture(game, true);
    prepareVictoryCertificate(game);
    auto text = tapes.allGUIWindowsText();
    test.startTaping();
    game.tick();
    moveToCave(game, [&] { expectVictoryCertificate(text.flatten()); });
    test.stopTaping();
}

GAME_TEST(MM8DragonPromotions, DISABLED_VictoryCertificateCapture) {
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *path = std::getenv("MM8_OFFSCREEN_CAPTURE_PATH");
    ASSERT_NE(path, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(path));
    Fixture fixture(game, true);
    prepareVictoryCertificate(game);
    auto text = tapes.allGUIWindowsText();
    test.startTaping();
    game.tick();
    moveToCave(game, [&] {
        writeOffscreenCapture(path, drawOffscreenGameFrame(game, true));
        expectVictoryCertificate(text.flatten());
    });
    test.stopTaping();
    EXPECT_FALSE(window->isVisible());
    EXPECT_FALSE(window->grabsMouse());
}
