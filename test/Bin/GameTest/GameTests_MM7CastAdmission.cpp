#include <algorithm>
#include <iterator>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineCallObserver.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/Party.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/Item.h"
#include "Engine/Random/Random.h"
#include "Engine/Spells/CastSpellInfo.h"
#include "Engine/Spells/SpellEnumFunctions.h"
#include "Engine/Timer.h"
#include "Engine/TurnEngine/TurnEngine.h"

#include "GUI/GUIWindow.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/UI/UISpell.h"

#include "GameTestCommon.h"

namespace {
// Fill with non-targeted, non-projectile casts; leave them pending until the admission under test.
void fillCastQueue() {
    for (int i = 0; i < 10; ++i)
        pushSpellOrRangedAttack(SPELL_LIGHT_DAY_OF_THE_GODS, 0, SCROLL_OR_NPC_SPELL_SKILL_VALUE, ON_CAST_TargetIsParty);
}

// Exercise the real deferred message after its user action was admitted, at the point the queue can change.
class ScopedScrollRejectionObserver : public EngineCallObserver {
 public:
    explicit ScopedScrollRejectionObserver(bool fullQueue) : _previous(engine->callObserver), _fullQueue(fullQueue) {
        engine->callObserver = this;
    }
    ~ScopedScrollRejectionObserver() override { engine->callObserver = _previous; }
    int scrollMessages = 0;

 private:
    void notify(EngineCall call, const std::type_info &type, const void *data) override {
        if (call != CALL_PROCESS_UIMSG || type != typeid(UIMessageType) ||
            *static_cast<const UIMessageType *>(data) != UIMSG_SpellScrollUse)
            return;
        ++scrollMessages;
        if (_fullQueue) {
            fillCastQueue();
        } else {
            pParty->bTurnBasedModeOn = true;
            pTurnEngine->turn_stage = TE_WAIT;
        }
    }
    EngineCallObserver *_previous;
    bool _fullQueue;
};

int partyItemCount(ItemId item) {
    int count = pParty->pPickedItem.itemId == item;
    for (const Character &character : pParty->pCharacters)
        count += std::ranges::distance(character.inventory.entries(item));
    return count;
}

void drainCastQueue() {
    pParty->bTurnBasedModeOn = false;
    pTurnEngine->turn_stage = TE_NONE;
    CastSpellInfoHelpers::castSpell();
}
} // namespace

GAME_TEST(MM7CastAdmission, HourOfPowerUsesItsOwnArmorAndMaximumStoneskin) {
    game.startNewGame();
    ASSERT_FALSE(pActors.empty());
    Character &character = pParty->pCharacters[0];
    Actor &actor = pActors[0];
    const Time expiry = pParty->GetPlayingTime() + Duration::fromHours(1);
    for (int stoneskin : {0, 80, 180}) {
        for (int shield : {0, 300}) {
            SCOPED_TRACE(fmt::format("stoneskin={}, shield={}", stoneskin, shield));
            for (int distance : {0, 1, 2, 3}) {
                for (int seed = 0; seed < 128; ++seed) {
                    actor.monsterInfo.ac = 10;
                    actor.buffs[ACTOR_BUFF_HOUR_OF_POWER].Reset();
                    actor.buffs[ACTOR_BUFF_SHIELD].Reset();
                    actor.buffs[ACTOR_BUFF_STONESKIN].Reset();
                    actor.buffs[ACTOR_BUFF_STONESKIN].Apply(expiry, MASTERY_MASTER, std::max(120, stoneskin), 0, -1);
                    grng->seed(seed);
                    const bool expected = character.characterHitOrMiss(&actor, distance, 0);

                    actor.buffs[ACTOR_BUFF_STONESKIN].Reset();
                    if (stoneskin)
                        actor.buffs[ACTOR_BUFF_STONESKIN].Apply(expiry, MASTERY_MASTER, stoneskin, 0, -1);
                    actor.buffs[ACTOR_BUFF_HOUR_OF_POWER].Apply(expiry, MASTERY_MASTER, 120, 0, -1);
                    if (shield)
                        actor.buffs[ACTOR_BUFF_SHIELD].Apply(expiry, MASTERY_MASTER, shield, 0, -1);
                    grng->seed(seed);
                    EXPECT_EQ(character.characterHitOrMiss(&actor, distance, 0), expected);
                }
            }
        }
    }
}

GAME_TEST(MM7CastAdmission, RejectedScrollRetainsSourceAtEveryQueueBoundary) {
    for (ItemId scrollId : {ITEM_SCROLL_FIRE_BOLT, ITEM_SCROLL_FIRE_AURA, ITEM_SCROLL_WIZARD_EYE}) {
        for (int rejection : {0, 1, 2}) { // Wait, movement, full queue.
            SCOPED_TRACE(fmt::format("scroll={}, rejection={}", std::to_underlying(scrollId), rejection));
            test.prepareForNextTest();
            game.startNewGame();
            if (rejection == 2) {
                fillCastQueue();
            } else {
                pParty->bTurnBasedModeOn = true;
                pTurnEngine->turn_stage = rejection == 0 ? TE_WAIT : TE_MOVEMENT;
            }
            pParty->setHoldingItem(Item(scrollId));
            // Both deferred portrait scrolls and immediate item scrolls transfer this item to the queue API.
            pushScrollSpell(spellForScroll(scrollId), 0, pParty->takeHoldingItem());
            EXPECT_EQ(pParty->pPickedItem.itemId, scrollId);
            EXPECT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
            EXPECT_EQ(CastSpellInfoHelpers::hasPendingSpellCastForSave(), rejection == 2);
            drainCastQueue();
        }
    }
}

GAME_TEST(MM7CastAdmission, RejectedItemScrollUseRetainsSource) {
    for (bool fullQueue : {false, true}) {
        SCOPED_TRACE(fullQueue);
        test.prepareForNextTest();
        game.startNewGame();
        if (fullQueue) {
            fillCastQueue();
        } else {
            pParty->bTurnBasedModeOn = true;
            pTurnEngine->turn_stage = TE_WAIT;
        }
        pParty->setHoldingItem(Item(ITEM_SCROLL_FIRE_AURA));
        pParty->pCharacters[0].useItem(0, true);
        EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_SCROLL_FIRE_AURA);
        EXPECT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
        drainCastQueue();
    }
}

GAME_TEST(MM7CastAdmission, RejectedWandKeepsChargeAndLastChargeWand) {
    for (int rejection : {0, 1, 2}) {
        SCOPED_TRACE(rejection);
        test.prepareForNextTest();
        game.startNewGame();
        pParty->setActiveCharacterIndex(0);
        Character &character = pParty->pCharacters[0];
        Item wand(ITEM_WAND_OF_FIRE);
        wand.numCharges = 1;
        wand.maxCharges = 1;
        character.inventory.equip(ITEM_SLOT_MAIN_HAND, wand);
        engine->config->gameplay.DestroyDischargedWands.setValue(true);
        if (rejection == 2) {
            fillCastQueue();
        } else {
            pParty->bTurnBasedModeOn = true;
            pTurnEngine->turn_stage = rejection == 0 ? TE_WAIT : TE_MOVEMENT;
        }
        character._42ECB5_CharacterAttacksActor();
        InventoryEntry equipped = character.inventory.entry(ITEM_SLOT_MAIN_HAND);
        EXPECT_TRUE(equipped);
        if (equipped) {
            EXPECT_EQ(equipped->itemId, ITEM_WAND_OF_FIRE);
            EXPECT_EQ(equipped->numCharges, 1);
        }
        EXPECT_EQ(CastSpellInfoHelpers::hasPendingSpellCastForSave(), rejection == 2);
        drainCastQueue();
    }
}

GAME_TEST(MM7CastAdmission, AdmittedWandSpendsExactlyOneCharge) {
    game.startNewGame();
    pParty->setActiveCharacterIndex(0);
    Character &character = pParty->pCharacters[0];
    Item wand(ITEM_WAND_OF_FIRE);
    wand.numCharges = 2;
    wand.maxCharges = 2;
    character.inventory.equip(ITEM_SLOT_MAIN_HAND, wand);
    character._42ECB5_CharacterAttacksActor();
    InventoryEntry equipped = character.inventory.entry(ITEM_SLOT_MAIN_HAND);
    ASSERT_TRUE(equipped);
    EXPECT_EQ(equipped->numCharges, 1);
    EXPECT_TRUE(CastSpellInfoHelpers::hasPendingSpellCastForSave());
    drainCastQueue();
}

GAME_TEST(MM7CastAdmission, DeferredPortraitScrollRejectsChangedQueueWithoutConsuming) {
    for (ItemId scrollId : {ITEM_SCROLL_FIRE_BOLT, ITEM_SCROLL_WIZARD_EYE}) {
        for (bool fullQueue : {false, true}) {
            SCOPED_TRACE(fmt::format("scroll={}, full={}", std::to_underlying(scrollId), fullQueue));
            test.prepareForNextTest();
            game.startNewGame();
            ScopedScrollRejectionObserver rejection(fullQueue);
            gameTimer->setPaused(true); // The message loop still runs; invalid partial turn fixtures never run AI.
            pParty->setHoldingItem(Item(scrollId));
            pParty->pCharacters[0].useItem(0, true);
            ASSERT_EQ(rejection.scrollMessages, 0);
            game.tick(2); // Swap next-frame messages, then execute the real Game.cpp message handler.
            EXPECT_EQ(rejection.scrollMessages, 1);
            EXPECT_EQ(pParty->pPickedItem.itemId, scrollId);
            EXPECT_EQ(partyItemCount(scrollId), 1);
            EXPECT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
            drainCastQueue();
            gameTimer->setPaused(false);
        }
    }
}

GAME_TEST(MM7CastAdmission, ReplacingPendingScrollPreservesBothSourcesExactlyOnce) {
    game.startNewGame();
    pParty->setHoldingItem(Item(ITEM_SCROLL_FIRE_BOLT));
    pushScrollSpell(SPELL_FIRE_FIRE_BOLT, 0, pParty->takeHoldingItem());
    ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
    EXPECT_EQ(pGUIWindow_CastTargetedSpell->spellInfo()->scroll.itemId, ITEM_SCROLL_FIRE_BOLT);
    pParty->setHoldingItem(Item(ITEM_SCROLL_CURE_WEAKNESS));
    pushScrollSpell(SPELL_BODY_CURE_WEAKNESS, 0, pParty->takeHoldingItem());
    ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
    EXPECT_EQ(pGUIWindow_CastTargetedSpell->spellInfo()->scroll.itemId, ITEM_SCROLL_CURE_WEAKNESS);
    EXPECT_EQ(partyItemCount(ITEM_SCROLL_FIRE_BOLT), 1);
    EXPECT_EQ(partyItemCount(ITEM_SCROLL_CURE_WEAKNESS), 0); // Owned only by the pending cast.
    CastSpellInfoHelpers::cancelSpellCastInProgress();
    EXPECT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
    EXPECT_EQ(partyItemCount(ITEM_SCROLL_FIRE_BOLT), 1);
    EXPECT_EQ(partyItemCount(ITEM_SCROLL_CURE_WEAKNESS), 1);
    CastSpellInfoHelpers::cancelSpellCastInProgress();
    EXPECT_EQ(partyItemCount(ITEM_SCROLL_FIRE_BOLT), 1);
    EXPECT_EQ(partyItemCount(ITEM_SCROLL_CURE_WEAKNESS), 1);
}

GAME_TEST(MM7CastAdmission, AttackAndPassKeysKeepPausedTargetingUntilEscape) {
    for (ItemId scrollId : {ITEM_SCROLL_FIRE_BOLT, ITEM_SCROLL_CURE_WEAKNESS}) {
        for (PlatformKey key : {PlatformKey::KEY_A, PlatformKey::KEY_B}) {
            SCOPED_TRACE(fmt::format("scroll={}, key={}", std::to_underlying(scrollId), std::to_underlying(key)));
            test.prepareForNextTest();
            game.startNewGame();
            pParty->setActiveCharacterIndex(0);
            pParty->setHoldingItem(Item(scrollId));
            pushScrollSpell(spellForScroll(scrollId), 0, pParty->takeHoldingItem());
            ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
            ASSERT_TRUE(gameTimer->isPaused());
            ASSERT_EQ(current_screen_type, SCREEN_GAME);
            game.pressKey(key);
            game.tick();
            game.releaseKey(key);
            game.tick();
            // Paused input only admits its own action set. Attack and Pass do not cancel or consume the source.
            ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
            EXPECT_EQ(pGUIWindow_CastTargetedSpell->spellInfo()->scroll.itemId, scrollId);
            EXPECT_TRUE(CastSpellInfoHelpers::hasPendingSpellCastForSave());
            EXPECT_EQ(partyItemCount(scrollId), 0);
            game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
            game.tick();
            EXPECT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
            EXPECT_FALSE(CastSpellInfoHelpers::hasPendingSpellCastForSave());
            EXPECT_EQ(partyItemCount(scrollId), 1);
        }
    }
}

GAME_TEST(MM7CastAdmission, QueuedAttackCancelsTargetingAndRefundsExactlyOnce) {
    for (ItemId scrollId : {ITEM_SCROLL_FIRE_BOLT, ITEM_SCROLL_CURE_WEAKNESS}) {
        SCOPED_TRACE(std::to_underlying(scrollId));
        test.prepareForNextTest();
        game.startNewGame();
        pParty->setActiveCharacterIndex(0);
        pParty->setHoldingItem(Item(scrollId));
        pushScrollSpell(spellForScroll(scrollId), 0, pParty->takeHoldingItem());
        ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
        // This is a queued action boundary; normal A input is ignored while the targeting timer is paused.
        engine->_messageQueue->addMessageCurrentFrame(UIMSG_Attack);
        game.tick();
        EXPECT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
        EXPECT_FALSE(CastSpellInfoHelpers::hasPendingSpellCastForSave());
        EXPECT_EQ(partyItemCount(scrollId), 1);
        CastSpellInfoHelpers::cancelSpellCastInProgress();
        EXPECT_EQ(partyItemCount(scrollId), 1);
    }
}

GAME_TEST(MM7CastAdmission, ControlClickStealCancelsTargetingAndRefundsExactlyOnce) {
    for (ItemId scrollId : {ITEM_SCROLL_FIRE_BOLT, ITEM_SCROLL_CURE_WEAKNESS}) {
        SCOPED_TRACE(std::to_underlying(scrollId));
        test.prepareForNextTest();
        engine->config->debug.NoActors.setValue(true);
        game.startNewGame();
        prepareForBattleTest();
        engine->config->debug.NoActors.setValue(false);
        Actor *target = game.spawnMonster(pParty->pos + Vec3f(0, 200, 0), MONSTER_PEASANT_DWARF_MALE_A_A,
                                          SPAWN_FRIENDLY | SPAWN_STATIONARY);
        pParty->setActiveCharacterIndex(0);
        pParty->pCharacters[0].setSkillValue(SKILL_STEALING, CombinedSkillValue(10, MASTERY_GRANDMASTER));
        pParty->pCharacters[0].timeToRecovery = 0_ticks;
        pParty->setHoldingItem(Item(scrollId));
        pushScrollSpell(spellForScroll(scrollId), 0, pParty->takeHoldingItem());
        ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
        game.pointMouseAtActor(target->id);
        game.pressKey(PlatformKey::KEY_CONTROL);
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.releaseKey(PlatformKey::KEY_CONTROL);
        game.tick();
        EXPECT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
        EXPECT_FALSE(CastSpellInfoHelpers::hasPendingSpellCastForSave());
        EXPECT_EQ(partyItemCount(scrollId), 1);
        CastSpellInfoHelpers::cancelSpellCastInProgress();
        EXPECT_EQ(partyItemCount(scrollId), 1);
    }
}

GAME_TEST(MM7CastAdmission, EscapeRemovesCanceledScrollFromQueue) {
    for (ItemId scrollId : {ITEM_SCROLL_FIRE_BOLT, ITEM_SCROLL_CURE_WEAKNESS, ITEM_SCROLL_FIRE_AURA}) {
        SCOPED_TRACE(std::to_underlying(scrollId));
        test.prepareForNextTest();
        game.startNewGame();
        pParty->setActiveCharacterIndex(0);
        pParty->setHoldingItem(Item(scrollId));
        pushScrollSpell(spellForScroll(scrollId), 0, pParty->takeHoldingItem());
        ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
        ASSERT_TRUE(CastSpellInfoHelpers::hasPendingSpellCastForSave());
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
        EXPECT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
        EXPECT_EQ(partyItemCount(scrollId), 1);
        EXPECT_FALSE(CastSpellInfoHelpers::hasPendingSpellCastForSave());
        CastSpellInfoHelpers::cancelSpellCastInProgress();
        EXPECT_EQ(partyItemCount(scrollId), 1);
    }
}

GAME_TEST(MM7CastAdmission, InventoryEscapeKeepsTargetUntilSecondEscape) {
    game.startNewGame();
    pParty->setActiveCharacterIndex(0);
    pParty->setHoldingItem(Item(ITEM_SCROLL_FIRE_BOLT));
    pushScrollSpell(SPELL_FIRE_FIRE_BOLT, 0, pParty->takeHoldingItem());
    ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
    // Exercise the queued inventory boundary while a targeted cast is already pending.
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_OpenInventory);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_CHARACTERS);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
    EXPECT_TRUE(CastSpellInfoHelpers::hasPendingSpellCastForSave());
    EXPECT_EQ(partyItemCount(ITEM_SCROLL_FIRE_BOLT), 0);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    EXPECT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
    EXPECT_FALSE(CastSpellInfoHelpers::hasPendingSpellCastForSave());
    EXPECT_EQ(partyItemCount(ITEM_SCROLL_FIRE_BOLT), 1);
}

GAME_TEST(MM7CastAdmission, PickedCharacterTargetStillResolvesAndConsumesScroll) {
    game.startNewGame();
    pParty->setActiveCharacterIndex(0);
    pParty->pCharacters[1].SetCondition(CONDITION_WEAK, false);
    pParty->setHoldingItem(Item(ITEM_SCROLL_CURE_WEAKNESS));
    pushScrollSpell(SPELL_BODY_CURE_WEAKNESS, 0, pParty->takeHoldingItem());
    ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
    game.pressGuiButton("CastSpell_Character2");
    game.tick(2);
    EXPECT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
    EXPECT_FALSE(pParty->pCharacters[1].conditions.has(CONDITION_WEAK));
    EXPECT_FALSE(CastSpellInfoHelpers::hasPendingSpellCastForSave());
    EXPECT_EQ(partyItemCount(ITEM_SCROLL_CURE_WEAKNESS), 0);
}

namespace {

void expectAdmittedParalyzeWandState(const Character &caster, int initialCharges, bool destroyEmpty) {
    constexpr ItemId wandId = ITEM_ARCANE_WAND_OF_PARALYZING;
    const bool destroyed = destroyEmpty && initialCharges == 1;
    const auto equipped = caster.inventory.entry(ITEM_SLOT_MAIN_HAND);
    EXPECT_EQ(static_cast<bool>(equipped), !destroyed);
    EXPECT_EQ(partyItemCount(wandId), destroyed ? 0 : 1);
    if (equipped) {
        EXPECT_EQ(equipped->itemId, wandId);
        EXPECT_EQ(equipped->numCharges, initialCharges - 1);
    }
}

}  // namespace

GAME_TEST(MM7CastAdmission, AdmittedNoTargetWandAttemptSpendsChargeWithoutRefund) {
    for (bool destroyEmpty : {false, true}) {
        for (int initialCharges : {1, 2}) {
            SCOPED_TRACE(fmt::format("destroy={}, charges={}", destroyEmpty, initialCharges));
            test.prepareForNextTest();
            engine->config->debug.NoActors.setValue(true);
            game.startNewGame();
            ASSERT_TRUE(pActors.empty());
            pParty->setActiveCharacterIndex(3); // The ordinary new-game Sorcerer has nonzero mana.
            Character &caster = pParty->pCharacters[3];
            ASSERT_EQ(caster.classType, CLASS_SORCERER);
            ASSERT_TRUE(caster.CanAct());
            ASSERT_EQ(caster.timeToRecovery, 0_ticks);
            ASSERT_GT(caster.mana, 0);
            caster.inventory.clear();
            Item wand(ITEM_ARCANE_WAND_OF_PARALYZING);
            wand.numCharges = wand.maxCharges = initialCharges;
            caster.inventory.equip(ITEM_SLOT_MAIN_HAND, wand);
            engine->config->gameplay.DestroyDischargedWands.setValue(destroyEmpty);
            const int originalMana = caster.mana;
            const auto statusTape = tapes.statusBar();
            test.startTaping();
            ASSERT_FALSE(CastSpellInfoHelpers::hasPendingSpellCastForSave());

            // Run the normal queued attack handler and its same-frame cast resolution.
            // Do not call pushSpellOrRangedAttack or manufacture a pending cast.
            engine->_messageQueue->addMessageCurrentFrame(UIMSG_Attack);
            game.tick();

            EXPECT_CONTAINS(statusTape, "Spell failed");
            EXPECT_TRUE(pActors.empty()); // No target or actor effect was created.
            EXPECT_EQ(caster.mana, originalMana);
            EXPECT_GT(caster.timeToRecovery, 0_ticks); // The admitted attempt reached failure recovery.
            EXPECT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
            EXPECT_FALSE(CastSpellInfoHelpers::hasPendingSpellCastForSave());
            expectAdmittedParalyzeWandState(caster, initialCharges, destroyEmpty);

            game.tick(2); // Resolution must not refund or spend another charge on a later frame.
            EXPECT_EQ(caster.mana, originalMana);
            EXPECT_FALSE(CastSpellInfoHelpers::hasPendingSpellCastForSave());
            expectAdmittedParalyzeWandState(caster, initialCharges, destroyEmpty);
        }
    }
}

GAME_TEST(MM7CastAdmission, AdmittedImmuneTargetWandAttemptSpendsChargeWithoutEffect) {
    for (bool destroyEmpty : {false, true}) {
        for (int initialCharges : {1, 2}) {
            SCOPED_TRACE(fmt::format("destroy={}, charges={}", destroyEmpty, initialCharges));
            test.prepareForNextTest();
            engine->config->debug.NoActors.setValue(true);
            game.startNewGame();
            ASSERT_TRUE(pActors.empty());
            game.teleportTo(MAP_EMERALD_ISLAND, pParty->pos, 90);
            engine->config->debug.NoActors.setValue(false);
            // A shipped Light-immune species, with its original resistance and level.
            // The friendly/stationary fixture prevents unrelated incoming attacks.
            Actor *target = game.spawnMonster(pParty->pos + Vec3f(0, 300, 0), MONSTER_ANGEL_A,
                                              SPAWN_STATIONARY | SPAWN_FRIENDLY);
            ASSERT_GE(target->monsterInfo.resLight, 200);
            ASSERT_TRUE(target->CanBeDamaged());
            ASSERT_TRUE(target->buffs[ACTOR_BUFF_PARALYZED].Inactive());
            game.pointMouseAtActor(target->id);
            ASSERT_EQ(engine->PickMouseForTargeting().pid, Pid(OBJECT_Actor, target->id));
            pParty->setActiveCharacterIndex(3);
            Character &caster = pParty->pCharacters[3];
            ASSERT_EQ(caster.classType, CLASS_SORCERER);
            ASSERT_TRUE(caster.CanAct());
            ASSERT_EQ(caster.timeToRecovery, 0_ticks);
            ASSERT_GT(caster.mana, 0);
            caster.inventory.clear();
            Item wand(ITEM_ARCANE_WAND_OF_PARALYZING);
            wand.numCharges = wand.maxCharges = initialCharges;
            caster.inventory.equip(ITEM_SLOT_MAIN_HAND, wand);
            engine->config->gameplay.DestroyDischargedWands.setValue(destroyEmpty);
            const int originalMana = caster.mana;
            const int originalHp = target->hp;
            ASSERT_FALSE(CastSpellInfoHelpers::hasPendingSpellCastForSave());

            engine->_messageQueue->addMessageCurrentFrame(UIMSG_Attack);
            game.tick();

            EXPECT_EQ(target->hp, originalHp);
            EXPECT_TRUE(target->buffs[ACTOR_BUFF_PARALYZED].Inactive());
            EXPECT_EQ(caster.mana, originalMana);
            EXPECT_GT(caster.timeToRecovery, 0_ticks);
            EXPECT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
            EXPECT_FALSE(CastSpellInfoHelpers::hasPendingSpellCastForSave());
            expectAdmittedParalyzeWandState(caster, initialCharges, destroyEmpty);

            game.tick(2);
            EXPECT_EQ(target->hp, originalHp);
            EXPECT_TRUE(target->buffs[ACTOR_BUFF_PARALYZED].Inactive());
            EXPECT_EQ(caster.mana, originalMana);
            EXPECT_FALSE(CastSpellInfoHelpers::hasPendingSpellCastForSave());
            expectAdmittedParalyzeWandState(caster, initialCharges, destroyEmpty);
        }
    }
}
