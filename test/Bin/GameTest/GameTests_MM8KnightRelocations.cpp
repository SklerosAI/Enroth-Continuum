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

#include "MM8KnightRelocationTestHelpers.h"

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
using knight_relocation_test::Site;
using knight_relocation_test::Subject;
using knight_relocation_test::activeQuest;
using knight_relocation_test::base;
using knight_relocation_test::choose;
using knight_relocation_test::countItems;
using knight_relocation_test::enterHouse;
using knight_relocation_test::expectSubject;
using knight_relocation_test::followupEvent;
using knight_relocation_test::giveItem;
using knight_relocation_test::honorary;
using knight_relocation_test::initialEvent;
using knight_relocation_test::initializeNative;
using knight_relocation_test::loadSiteMap;
using knight_relocation_test::mainNpc;
using knight_relocation_test::moveToCouncil;
using knight_relocation_test::moveToOriginalRoom;
using knight_relocation_test::prepareSite;
using knight_relocation_test::relocatedNpc;
using knight_relocation_test::siteSpec;
using knight_relocation_test::sites;
using knight_relocation_test::visibleQuest;
using knight_relocation_test::knightHonoraryAward;
using knight_relocation_test::order;
using knight_relocation_test::promoted;
using knight_relocation_test::promotedAward;
using knight_relocation_test::provider;
using knight_relocation_test::questItem;
using knight_relocation_test::setIdentity;
using knight_relocation_test::subjects;
using knight_relocation_test::topicButton;
using knight_relocation_test::unbound;

class Fixture {
 public:
    explicit Fixture(EngineController &game, bool registered = false, bool originalOnly = false)
        : _game(game), _fix(engine->config->gameplay.FixMM8EmptyEventTargets.value()),
          _damage(engine->config->debug.NoDamage.value()) {
        createNativePromotionHero(game);
        engine->config->gameplay.FixMM8EmptyEventTargets.setValue(true);
        engine->config->debug.NoDamage.setValue(true); // Late-map access fixture, not travel/combat acceptance.
        if (registered) {
            auto replacement = provider(originalOnly);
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
    return identity == base() || identity == mm8::ClassFormIdentity{4, std::nullopt};
}

void expectInitial(const std::vector<Subject> &before, int remaining = 0) {
    for (size_t roster = 0; roster < before.size(); ++roster) {
        const bool occupied = pParty->pCharacters.activeIndexForRoster(roster).has_value();
        const bool promote = occupied && takesPromotion(before[roster].identity);
        auto identity = before[roster].identity;
        if (promote)
            identity = identity.form ? promoted() : mm8::ClassFormIdentity{5, std::nullopt};
        expectSubject(roster, before[roster], identity, occupied ? (promote ? 50000 : 35000) : 0,
            before[roster].body._achievedAwardsBits[promotedAward] || promote,
            before[roster].body._achievedAwardsBits[knightHonoraryAward] || (occupied && !promote));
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

void expectUnchanged(const std::vector<Subject> &before) {
    for (size_t roster = 0; roster < before.size(); ++roster) {
        expectSubject(roster, before[roster], before[roster].identity, 0,
            before[roster].body._achievedAwardsBits[promotedAward], before[roster].body._achievedAwardsBits[knightHonoraryAward]);
        EXPECT_TRUE(mm8::sameQuestInventorySource(pParty->pCharacters.rosterAt(roster).inventory, before[roster].body.inventory));
    }
}

} // namespace

GAME_TEST(MM8KnightRelocations, OriginalAndRegisteredInitialAndFollowupUseAllThreeActualRelocationSites) {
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
                else pParty->pCharacters.rosterAt(order[4]).classType = CLASS_MM8_KNIGHT;
                const std::array<size_t, 5> later = {order[3], order[1], order[2], order[0], order[4]};
                pack_test::setOrder(later, 1);
            });
            enterHouse(game, site); // Same actual site, with a reordered gate holder and a new fifth source.
            pParty->pCharacters.front()._achievedAwardsBits.reset(promotedAward);
            pParty->pCharacters.front()._achievedAwardsBits.reset(knightHonoraryAward);
            const auto blocked = subjects();
            choose(game, site, followupEvent);
            expectUnchanged(blocked);
            pParty->pCharacters.front()._achievedAwardsBits.set(knightHonoraryAward); // Explicit later-party award fixture.
            const auto later = subjects();
            choose(game, site, followupEvent);
            for (size_t roster = 0; roster < later.size(); ++roster) {
                const auto slot = pParty->pCharacters.activeIndexForRoster(roster);
                const bool promote = slot && *slot > 0 && takesPromotion(later[roster].identity);
                auto identity = later[roster].identity;
                if (promote) identity = identity.form ? promoted() : mm8::ClassFormIdentity{5, std::nullopt};
                expectSubject(roster, later[roster], identity, 0,
                    later[roster].body._achievedAwardsBits[promotedAward] || promote,
                    later[roster].body._achievedAwardsBits[knightHonoraryAward] || (slot && *slot > 0 && !promote));
                EXPECT_TRUE(mm8::sameQuestInventorySource(pParty->pCharacters.rosterAt(roster).inventory, later[roster].body.inventory));
            }
            const auto fifthTarget = registered ? promoted() : mm8::ClassFormIdentity{5, std::nullopt};
            EXPECT_EQ(mm8::characterClassIdentity(pParty->pCharacters.back()), fifthTarget);
        }
    }
}

GAME_TEST(MM8KnightRelocations, IndependentlyPlacedSubstituteUsesFirstColumnFollowupWithoutExperienceOrTopicWrites) {
    for (bool registered : {false, true}) {
        Fixture fixture(game, registered);
        game.runGameRoutine([&] {
            if (registered) initializeMixed();
            else initializeNative();
        });
        prepareSite(game, Site::SUBSTITUTE_ROOM); // Native D16 leave script places the substitute, not a fixture setter.
        enterHouse(game, Site::SUBSTITUTE_ROOM);
        const auto blocked = subjects();
        choose(game, Site::SUBSTITUTE_ROOM, followupEvent);
        expectUnchanged(blocked);
        game.runGameRoutine([] { pParty->pCharacters.front()._achievedAwardsBits.set(knightHonoraryAward); });
        const auto before = subjects();
        choose(game, Site::SUBSTITUTE_ROOM, followupEvent);
        for (size_t roster = 0; roster < before.size(); ++roster) {
            const auto slot = pParty->pCharacters.activeIndexForRoster(roster);
            const bool promote = slot && *slot > 0 && takesPromotion(before[roster].identity);
            auto identity = before[roster].identity;
            if (promote)
                identity = identity.form ? promoted() : mm8::ClassFormIdentity{5, std::nullopt};
            expectSubject(roster, before[roster], identity, 0,
                before[roster].body._achievedAwardsBits[promotedAward] || promote,
                before[roster].body._achievedAwardsBits[knightHonoraryAward] || (slot && *slot > 0 && !promote));
        }
        EXPECT_EQ(pNPCStats->pNPCData[64].dialogue_1_evt_id, followupEvent);
        EXPECT_EQ(pNPCStats->pNPCData[mainNpc].dialogue_3_evt_id, initialEvent);
        EXPECT_EQ(pNPCStats->pNPCData[relocatedNpc].dialogue_3_evt_id, initialEvent);
    }
}

GAME_TEST(MM8KnightRelocations, ExistingOriginalPairDoesNotAuthorizeRegisteredRewardsAtCouncil) {
    Fixture fixture(game, true, true);
    game.runGameRoutine([] { initializeMixed(); giveItem(order[0]); });
    prepareSite(game, Site::RELOCATED_COUNCIL);
    enterHouse(game, Site::RELOCATED_COUNCIL);
    const auto before = subjects();
    choose(game, Site::RELOCATED_COUNCIL, initialEvent);
    expectUnchanged(before);
    EXPECT_EQ(countItems(), 1);
    EXPECT_TRUE(pParty->_questBits[activeQuest]);
    EXPECT_EQ(pNPCStats->pNPCData[relocatedNpc].dialogue_3_evt_id, initialEvent);
    EXPECT_EQ(pNPCStats->pNPCData[64].dialogue_1_evt_id, followupEvent);
}

GAME_TEST(MM8KnightRelocations, IndependentSubstituteTopicMutationStopsFeedbackAfterCompleteRewardPublication) {
    Fixture fixture(game, true);
    game.runGameRoutine([] { initializeMixed(); giveItem(order[0]); });
    prepareSite(game, Site::RELOCATED_COUNCIL);
    enterHouse(game, Site::RELOCATED_COUNCIL);
    const auto before = subjects();
    Feedback feedback([&] {
        expectInitial(before);
        pNPCStats->pNPCData[64].dialogue_1_evt_id = 0;
    });
    choose(game, Site::RELOCATED_COUNCIL, initialEvent);
    EXPECT_EQ(feedback.sounds, 1);
    EXPECT_EQ(pNPCStats->pNPCData[64].dialogue_1_evt_id, 0);
    EXPECT_EQ(mm8::characterClassIdentity(pParty->pCharacters.back()), promoted());
    EXPECT_EQ(pNPCStats->pNPCData[relocatedNpc].dialogue_3_evt_id, followupEvent);
    EXPECT_FALSE(pParty->_questBits[activeQuest]);
}

GAME_TEST(MM8KnightRelocations, DISABLED_SubstituteReplyAndSheetCapture) {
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
    prepareSite(game, Site::SUBSTITUTE_ROOM);
    enterHouse(game, Site::SUBSTITUTE_ROOM);
    game.runGameRoutine([] { pParty->pCharacters.front()._achievedAwardsBits.set(knightHonoraryAward); });
    const auto before = subjects();
    choose(game, Site::SUBSTITUTE_ROOM, followupEvent);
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
