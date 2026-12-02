#include <cstdlib>
#include <functional>

#include "Testing/Game/GameTest.h"

#include "MM8ClericPromotionTestHelpers.h"

#include "Engine/EngineCallObserver.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8EventFeedback.h"
#include "Engine/MM8/MM8Portraits.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/UICharacter.h"
#include "Io/KeyboardActionMapping.h"
#include "OffscreenCaptureForTest.h"
#include "Utility/String/Ascii.h"

namespace {
using namespace cleric_test;

class Fixture {
 public:
    Fixture(EngineController &game, bool registered = false)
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

} // namespace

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
                if (held)
                    mm8::setItemIdIntoNull(&pParty->pPickedItem, questItem);
            });
            openInitial(game);
            game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_4); // Actual UI active member differs from EVT's slot0.
            game.tick();
            ASSERT_EQ(pParty->activeCharacterIndex(), 3);
            const auto before = subjects();
            const auto terminalItems = [&] {
                EXPECT_TRUE(mm8::sameQuestInventorySource(pParty->pCharacters[0].inventory, before[order[0]].body.inventory));
                if (held)
                    EXPECT_TRUE(mm8::sameQuestInventorySource(pParty->pCharacters[3].inventory, before[order[3]].body.inventory));
                else
                    EXPECT_FALSE(pParty->pCharacters[3].inventory.find(questItem));
                EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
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
    EXPECT_TRUE(std::ranges::any_of(drawn, [](const DrawnText &line) {
        return line.position == Pointi(26, 18) && line.text.find("Cleric-route promoted") != std::string::npos;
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
