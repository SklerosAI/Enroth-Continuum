#include <array>
#include <algorithm>
#include <functional>
#include <string>
#include <vector>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8OreTestHelpers.h"

#include "Engine/Engine.h"
#include "Engine/EngineCallObserver.h"
#include "Engine/Graphics/TurnBasedOverlay.h"
#include "Engine/Timer.h"
#include "Engine/Spells/CastSpellInfo.h"
#include "Engine/Spells/SpellEnumFunctions.h"
#include "Engine/TurnEngine/TurnEngine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8WorldSource.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Spells/SpellEnums.h"

#include "GUI/GUIWindow.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/UISpell.h"

#include "Utility/Math/TrigLut.h"
#include "Utility/ScopeGuard.h"

static constexpr MonsterId MM8_MONSTER_LIZARDMAN_SOLDIER = static_cast<MonsterId>(4);
static constexpr ItemId MM8_ITEM_SCROLL_MIND_BLAST = static_cast<ItemId>(358);
static constexpr ItemId MM8_ITEM_SCROLL_SUMMON_WISP = static_cast<ItemId>(381);
static constexpr ItemId MM8_ITEM_BOOK_SUMMON_WISP = static_cast<ItemId>(481);
static constexpr SoundId MM8_SOUND_SUMMON_WISP = static_cast<SoundId>(17040);

static void createHero(EngineController &game) {
    // Creates the MM8 hero as a Vampire through the creation screen, and enters the first map.
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (int face = 0; face < 28 && pParty->pCharacters[0].classType != CLASS_MM8_VAMPIRE; face++) {
        game.pressGuiButton("PartyCreation_FaceNext");
        game.tick();
    }
    ASSERT_EQ(pParty->pCharacters[0].classType, CLASS_MM8_VAMPIRE);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_V, PlatformKey::KEY_L, PlatformKey::KEY_A, PlatformKey::KEY_D}) {
        game.pressAndReleaseKey(key);
        game.tick();
    }
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    game.pressGuiButton("PartyCreation_Skill0");
    game.tick();
    game.pressGuiButton("PartyCreation_Skill1");
    game.tick();
    while (CharacterCreation_GetUnspentAttributePointCount() > 0) {
        const int before = CharacterCreation_GetUnspentAttributePointCount();
        for (Attribute stat : allStatAttributes()) {
            game.pressGuiButton(fmt::format("PartyCreation_Plus{}", std::to_underlying(stat)));
            game.tick();
            if (CharacterCreation_GetUnspentAttributePointCount() < before)
                break;
        }
        ASSERT_LT(CharacterCreation_GetUnspentAttributePointCount(), before);
    }
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
}

static void clearMonsters(EngineController &game) {
    // Takes the monsters off the first map, so that only the ones a test spawns are there to aim at.
    for (Actor &actor : pActors)
        actor.aiState = Removed;
    game.tick();
}

static int spawnDummyAhead(EngineController &game, float distance) {
    const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    const int id = game.spawnMonster(pParty->pos + ahead * distance, MM8_MONSTER_LIZARDMAN_SOLDIER, SPAWN_DUMMY)->id;
    game.tick(); // The monster shows up on screen.
    return id;
}

static TestMultiTape<SpellId> spellSpritesTape(CommonTapeRecorder &tapes) {
    // Observe the hero's casts. Native first-map cannonballs may already be airborne in this component fixture.
    const Pid caster = mm8::worldCharacterSource(pParty->pCharacters, 0);
    return tapes.custom([caster] {
        AccessibleVector<SpellId> result;
        for (const SpriteObject &sprite : pSpriteObjects)
            if (sprite.uObjectDescID != 0 && sprite.spriteId != SPRITE_NULL && sprite.uSpellID != SPELL_NONE && sprite.spell_caster_pid == caster)
                result.push_back(sprite.uSpellID);
        return result;
    });
}

static void fiveMemberParty() {
    // Fills the party with copies of the hero from roster records that aren't adjacent, as recruits would.
    const Character prototype = pParty->pCharacters[0];
    constexpr std::array<size_t, 5> members = {0, 49, 7, 12, 28};
    for (size_t roster : members)
        if (roster != 0)
            pParty->pCharacters.rosterAt(roster) = prototype;
    pParty->pCharacters.setActiveRosterIds(members);
    pParty->setActiveCharacterIndex(0);
    GameUI_LoadPlayerPortraitsAndVoices();
}

static void holdItem(EngineController &game, ItemId item) {
    game.runGameRoutine([item] { mm8::setItemIdIntoNull(&pParty->pPickedItem, item); });
}

static void useHeldItemOnPortrait(EngineController &game, int slot) {
    game.pressAndReleaseButton(BUTTON_RIGHT, mm8HudPortraitPosition(slot) + Pointi(31, 40));
    game.tick();
}

static int summonCount() {
    int result = 0;
    for (const Actor &actor : pActors)
        if (actor.aiState != Removed && actor.summonerId)
            result++;
    return result;
}

static int wandCharges(int characterIndex) {
    // Charges of the wand in the character's hand, -1 with no wand there.
    InventoryConstEntry wand = pParty->pCharacters[characterIndex].inventory.entry(ITEM_SLOT_MAIN_HAND);
    return wand && wand->isWand() ? wand->numCharges : -1;
}

GAME_TEST(MM8SpellSources, WandsCastTheirNativeSpells) {
    // MM8 wands cast the spell of the MM7 wand with the same item number, and the ones past MM7's last wand read past
    // its table. A wand casts its own spell at the monster for a charge, without spell points.
    struct Case { ItemId wand; SpellId spell; };
    for (const Case &c : {Case{static_cast<ItemId>(152), SPELL_FIRE_FIRE_BOLT},    // Witch's Wand of Fire.
                          Case{static_cast<ItemId>(160), SPELL_MIND_MIND_BLAST},   // Shaman's Wand of Mind.
                          Case{static_cast<ItemId>(176), SPELL_FIRE_INCINERATE}}) { // Necrotic Wand of Incineration.
        SCOPED_TRACE(std::to_underlying(c.wand));
        test.prepareForNextTest();
        createHero(game);
        clearMonsters(game);
        Character &hero = pParty->pCharacters[0];
        if (InventoryEntry held = hero.inventory.entry(ITEM_SLOT_MAIN_HAND))
            hero.inventory.take(held);
        Item wand(c.wand);
        wand.numCharges = 5;
        wand.maxCharges = 5;
        ASSERT_TRUE(hero.inventory.equip(ITEM_SLOT_MAIN_HAND, wand));
        const int dummy = spawnDummyAhead(game, 300);
        auto spellsTape = spellSpritesTape(tapes);
        auto chargesTape = tapes.custom([] { return wandCharges(0); });
        auto hpTape = actorTapes.hp(dummy);
        auto mpTape = charTapes.mp(0);
        auto recoveringTape = charTapes.isRecovering(0);
        test.startTaping();
        game.tick();

        game.pointMouseAtActor(dummy);
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick(5); // The spell flies to the monster.

        const auto cast = spellsTape.flatten();
        EXPECT_CONTAINS(cast, c.spell);
        EXPECT_EQ(cast.count(c.spell), cast.size());
        EXPECT_EQ(chargesTape, tape(5, 4));
        EXPECT_LT(hpTape.delta(), 0);
        EXPECT_EQ(mpTape.delta(), 0);
        EXPECT_EQ(recoveringTape.frontBack(), tape(false, true));
    }
}

GAME_TEST(MM8SpellSources, EmptyWandBreaksOnTheNextAttack) {
    // An MM8 wand at 0 charges stayed whole in the hand. It neither vanished as in the original nor broke as in the
    // GrayFace patch.
    for (bool destroyEmpty : {false, true}) {
        SCOPED_TRACE(destroyEmpty);
        test.prepareForNextTest();
        createHero(game);
        clearMonsters(game);
        engine->config->gameplay.DestroyDischargedWands.setValue(destroyEmpty);
        Character &hero = pParty->pCharacters[0];
        if (InventoryEntry held = hero.inventory.entry(ITEM_SLOT_MAIN_HAND))
            hero.inventory.take(held);
        Item wand(static_cast<ItemId>(152)); // Witch's Wand of Fire.
        wand.numCharges = 1;
        wand.maxCharges = 5;
        ASSERT_TRUE(hero.inventory.equip(ITEM_SLOT_MAIN_HAND, wand));
        const int dummy = spawnDummyAhead(game, 300);
        auto chargesTape = tapes.custom([] { return wandCharges(0); });
        auto brokenTape = tapes.custom([] {
            InventoryConstEntry held = pParty->pCharacters[0].inventory.entry(ITEM_SLOT_MAIN_HAND);
            return held && held->IsBroken();
        });
        test.startTaping();
        game.tick();

        game.pointMouseAtActor(dummy);
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
        for (int i = 0; i < 1000 && hero.timeToRecovery > 0_ticks; i++)
            game.tick(); // The hero recovers from the wand cast.
        ASSERT_EQ(hero.timeToRecovery, 0_ticks);
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();

        if (destroyEmpty) {
            EXPECT_EQ(chargesTape, tape(1, -1));
            EXPECT_EQ(brokenTape, tape(false));
        } else {
            EXPECT_EQ(chargesTape, tape(1, 0));
            EXPECT_EQ(brokenTape, tape(false, true));
        }
    }
}

GAME_TEST(MM8SpellSources, SummonWispScrollSummonsForTheFifthMember) {
    // An MM8 Summon Wisp scroll cast MM7's Summon Elemental, which MM8 has no spell number for, and the cast threw. The
    // fifth member reads it from the portrait and summons a wisp without spell points. A reader who can't act keeps
    // the scroll.
    for (bool canAct : {true, false}) {
        SCOPED_TRACE(canAct);
        test.prepareForNextTest();
        createHero(game);
        clearMonsters(game);
        fiveMemberParty();
        Character &reader = pParty->pCharacters[4];
        reader.mana = 7;
        if (!canAct) {
            reader.health = 0;
            reader.conditions.set(CONDITION_UNCONSCIOUS, pParty->GetPlayingTime());
        }
        holdItem(game, MM8_ITEM_SCROLL_SUMMON_WISP);
        auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
        auto summonsTape = tapes.custom([] { return summonCount(); });
        auto mpTape = charTapes.mp(4);
        auto recoveringTape = charTapes.isRecovering(4);
        auto soundsTape = tapes.sounds();
        auto statusTape = tapes.statusBar();
        test.startTaping();
        game.tick();

        useHeldItemOnPortrait(game, 4);
        game.tick(); // The scroll casts on the frame after the click.

        EXPECT_EQ(mpTape, tape(7));
        if (canAct) {
            EXPECT_EQ(heldTape, tape(MM8_ITEM_SCROLL_SUMMON_WISP, ITEM_NULL));
            EXPECT_EQ(summonsTape, tape(0, 1));
            EXPECT_EQ(recoveringTape, tape(false, true));
            EXPECT_CONTAINS(soundsTape.flatten(), MM8_SOUND_SUMMON_WISP);
        } else {
            EXPECT_EQ(heldTape, tape(MM8_ITEM_SCROLL_SUMMON_WISP));
            EXPECT_EQ(summonsTape, tape(0));
            EXPECT_EQ(recoveringTape, tape(false));
            EXPECT_CONTAINS(statusTape, localization->format(LSTR_THAT_PLAYER_IS_S, localization->characterConditionName(CONDITION_UNCONSCIOUS)));
        }
    }
}

GAME_TEST(MM8SpellSources, MindBlastScrollAsksForItsTarget) {
    // An MM8 Mind Blast scroll cast Telepathy. It asks for a monster and hits it with Mind Blast without spell points.
    // Escape at the target prompt gives the scroll back and costs nothing.
    for (bool cancel : {false, true}) {
        SCOPED_TRACE(cancel);
        test.prepareForNextTest();
        createHero(game);
        clearMonsters(game);
        pParty->pCharacters[0].mana = 7;
        const int dummy = spawnDummyAhead(game, 300);
        holdItem(game, MM8_ITEM_SCROLL_MIND_BLAST);
        auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
        auto spellsTape = spellSpritesTape(tapes);
        auto hpTape = actorTapes.hp(dummy);
        auto mpTape = charTapes.mp(0);
        auto recoveringTape = charTapes.isRecovering(0);
        test.startTaping();
        game.tick();

        useHeldItemOnPortrait(game, 0);
        game.tick(); // The target prompt opens on the frame after the click.
        ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
        if (cancel) {
            game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
            game.tick();
        } else {
            game.pointMouseAtActor(dummy);
            game.pressAndReleaseButton(BUTTON_LEFT);
            game.tick(5); // The spell flies to the monster.
        }

        EXPECT_EQ(mpTape, tape(7));
        if (cancel) {
            EXPECT_EQ(heldTape, tape(MM8_ITEM_SCROLL_MIND_BLAST, ITEM_NULL, MM8_ITEM_SCROLL_MIND_BLAST));
            EXPECT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
            EXPECT_EQ(spellsTape.flatten().size(), 0);
            EXPECT_EQ(hpTape.size(), 1);
            EXPECT_EQ(recoveringTape, tape(false));
        } else {
            const auto cast = spellsTape.flatten();
            EXPECT_EQ(heldTape, tape(MM8_ITEM_SCROLL_MIND_BLAST, ITEM_NULL));
            EXPECT_CONTAINS(cast, SPELL_MIND_MIND_BLAST);
            EXPECT_EQ(cast.count(SPELL_MIND_MIND_BLAST), cast.size());
            EXPECT_LT(hpTape.delta(), 0);
            EXPECT_EQ(recoveringTape.frontBack(), tape(false, true));
        }
    }
}

GAME_TEST(MM8SpellSources, LearnedMindBlastBookHitsWithItsNativeFlightAndImpact) {
    createHero(game);
    clearMonsters(game);
    Character &hero = pParty->pCharacters[0];
    // A declared learned-spell fixture; casting still goes through the actual MM8 spellbook buttons and target prompt.
    hero.setSkillValue(SKILL_MIND, CombinedSkillValue(4, MASTERY_NOVICE));
    hero.setSpellKnown(SPELL_MIND_MIND_BLAST);
    hero.mana = 100;
    const int dummy = spawnDummyAhead(game, 300);
    auto hp = actorTapes.hp(dummy);
    auto mp = charTapes.mp(0);
    auto recovering = charTapes.isRecovering(0);
    auto sounds = tapes.sounds();
    auto nativeObjects = tapes.custom([] {
        AccessibleVector<SpriteId> result;
        for (const SpriteObject &sprite : pSpriteObjects)
            if (sprite.spriteId != SPRITE_NULL && sprite.uSpellID == SPELL_MIND_MIND_BLAST)
                result.push_back(sprite.spriteId);
        return result;
    });
    test.startTaping();
    game.tick();
    game.castSpell(0, SPELL_MIND_MIND_BLAST);
    game.tick();
    ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
    game.pointMouseAtActor(dummy);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick(5);
    EXPECT_LT(hp.delta(), 0);
    EXPECT_EQ(mp.delta(), -4);
    EXPECT_EQ(recovering.frontBack(), tape(false, true));
    EXPECT_CONTAINS(nativeObjects.flatten(), static_cast<SpriteId>(6030));
    EXPECT_CONTAINS(nativeObjects.flatten(), static_cast<SpriteId>(6031));
    EXPECT_CONTAINS(sounds.flatten(), static_cast<SoundId>(15030));
    // Native impact requests 15031, whose owned sounds.txt row is /Unused; sounds() records playable entries only.
}

GAME_TEST(MM8SpellSources, SummonWispBookNeedsExpertLight) {
    // An MM8 Summon Wisp book taught MM7's Summon Elemental, which MM8 has no spell number for. It teaches Summon Wisp
    // to a reader with Expert Light, and a Novice keeps the book and learns nothing.
    for (Mastery mastery : {MASTERY_EXPERT, MASTERY_NOVICE}) {
        SCOPED_TRACE(std::to_underlying(mastery));
        test.prepareForNextTest();
        createHero(game);
        pParty->pCharacters[0].setSkillValue(SKILL_LIGHT, CombinedSkillValue(1, mastery));
        holdItem(game, MM8_ITEM_BOOK_SUMMON_WISP);
        auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
        auto knowsTape = charTapes.custom(0, [](const Character &character) {
            return std::pair(character.knowsSpell(SPELL_LIGHT_SUMMON_WISP), character.knowsSpell(SPELL_LIGHT_SUMMON_ELEMENTAL));
        });
        auto recoveringTape = charTapes.isRecovering(0);
        auto statusTape = tapes.statusBar();
        test.startTaping();
        game.tick();

        useHeldItemOnPortrait(game, 0);

        if (mastery == MASTERY_EXPERT) {
            EXPECT_EQ(heldTape, tape(MM8_ITEM_BOOK_SUMMON_WISP, ITEM_NULL));
            EXPECT_EQ(knowsTape, tape(std::pair(false, false), std::pair(true, false)));
        } else {
            EXPECT_EQ(heldTape, tape(MM8_ITEM_BOOK_SUMMON_WISP));
            EXPECT_EQ(knowsTape, tape(std::pair(false, false)));
            EXPECT_EQ(recoveringTape, tape(false));
            EXPECT_CONTAINS(statusTape, localization->format(LSTR_YOU_DONT_HAVE_THE_SKILL_TO_LEARN_S, pParty->pPickedItem.GetDisplayName()));
        }
    }
}


namespace cast_conservation_test {
std::string bytes(const MM8ItemRecord &record) {
    return std::string(reinterpret_cast<const char *>(record.bytes().data()), record.bytes().size());
}

std::vector<MM8ItemRecord> items() {
    std::vector<MM8ItemRecord> result;
    for (const auto &body : ore_test::ownedItems(*pParty))
        result.insert(result.end(), body.begin(), body.end());
    if (pParty->pPickedItem.itemId != ITEM_NULL)
        result.push_back(ore_test::nativeItem(pParty->pPickedItem));
    for (const auto &sprite : pSpriteObjects)
        if (sprite.uObjectDescID && sprite.containing_item.itemId != ITEM_NULL)
            result.push_back(ore_test::nativeItem(sprite.containing_item));
    std::ranges::sort(result, {}, bytes);
    return result;
}

std::vector<MM8ItemRecord> world() {
    std::vector<MM8ItemRecord> result;
    for (const auto &sprite : pSpriteObjects)
        if (sprite.uObjectDescID && sprite.containing_item.itemId != ITEM_NULL)
            result.push_back(ore_test::nativeItem(sprite.containing_item));
    std::ranges::sort(result, {}, bytes);
    return result;
}

struct Costs {
    std::array<int, 50> mana;
    std::array<Duration, 50> recovery;
    bool operator==(const Costs &) const = default;
};

Costs costs() {
    Costs result;
    for (size_t roster = 0; roster < 50; ++roster) {
        const auto &body = pParty->pCharacters.rosterAt(roster);
        result.mana[roster] = body.mana;
        result.recovery[roster] = body.timeToRecovery;
    }
    return result;
}

MM8ItemRecord source(int id) {
    MM8ItemRecord result;
    result.setRawDword(MM8ItemDword::NUMBER, id);
    result.setRawDword(MM8ItemDword::FLAGS, 0x80000005u);
    result.setRawByte(MM8ItemByte::OWNER, 13);
    result.setRawByte(MM8ItemByte::PADDING, 0xD8);
    return result;
}

void hold(const MM8ItemRecord &record) {
    Item item;
    applyMM8WorldItem(record, mm8::liveInventoryContext(), &item);
    pParty->setHoldingItem(item);
}

void fillQueue() {
    // Declared OE pending-state fixture. Native4263CA clears prior slots, so this is not native saturation credit.
    for (int index = 0; index < 10; ++index)
        ASSERT_TRUE(pushSpellOrRangedAttack(SPELL_FIRE_TORCH_LIGHT, 0, SCROLL_OR_NPC_SPELL_SKILL_VALUE,
            ON_CAST_TargetIsParty | ON_CAST_NoRecoverySpell | ON_CAST_CastViaScroll));
    ASSERT_FALSE(pushSpellOrRangedAttack(SPELL_FIRE_TORCH_LIGHT, 0, SCROLL_OR_NPC_SPELL_SKILL_VALUE,
        ON_CAST_TargetIsParty | ON_CAST_NoRecoverySpell | ON_CAST_CastViaScroll));
    ASSERT_TRUE(CastSpellInfoHelpers::hasPendingSpellCastForSave());
}

class Boundary : public EngineCallObserver {
 public:
    Boundary(UIMessageType message, std::function<void()> action) : _old(engine->callObserver), _message(message), _action(std::move(action)) {
        engine->callObserver = this;
    }
    ~Boundary() override {
        if (_armed)
            restore();
        engine->callObserver = _old;
    }
    void trigger() {
        ++hits;
        _armed = true;
        gameTimer->setPaused(true);
        _action();
        engine->_messageQueue->addMessageCurrentFrame(UIMSG_0); // Sentinel runs immediately after the measured consumer.
    }
    int hits = 0;

 private:
    void restore() {
        pParty->bTurnBasedModeOn = false;
        pTurnEngine->turn_stage = TE_NONE;
        turnBasedOverlay.reset();
        gameTimer->setPaused(true);
        _armed = false;
    }
    void notify(EngineCall call, const std::type_info &type, const void *data) override {
        if (call != CALL_PROCESS_UIMSG || type != typeid(UIMessageType))
            return;
        const auto message = *static_cast<const UIMessageType *>(data);
        if (message == UIMSG_0 && _armed) {
            restore(); // Declared partial phases never escape admission into turn AI, HUD or overlay.
            return;
        }
        if (message == _message && hits == 0)
            trigger();
    }
    EngineCallObserver *_old;
    UIMessageType _message;
    std::function<void()> _action;
    bool _armed = false;
};

void reset(EngineController &game, int caster, bool full) {
    pParty->bTurnBasedModeOn = false;
    pTurnEngine->turn_stage = TE_NONE;
    CastSpellInfoHelpers::cancelSpellCastInProgress();
    CastSpellInfoHelpers::castSpell();
    game.goToGame();
    gameTimer->setPaused(true); // Ordinary menu/cancel closure can unpause the clock between declared rows.
    pParty->takeHoldingItem();
    pSpriteObjects.clear(); // Explicit isolated cast scene before each measured ownership baseline.
    pParty->setActiveCharacterIndex(caster);
    for (auto &body : pParty->pCharacters) {
        body.inventory.clear();
        body.classType = CLASS_MM8_NECROMANCER;
        body.mm8ClassForm.reset();
        body.conditions.resetAll();
        body.health = 100;
        body.mana = 127;
        body.timeToRecovery = 0_ticks;
        for (Skill skill : {SKILL_FIRE, SKILL_BODY, SKILL_MIND})
            body.setSkillValue(skill, CombinedSkillValue(5, MASTERY_MASTER));
        for (SpellId spell : {SPELL_FIRE_FIRE_BOLT, SPELL_FIRE_FIRE_AURA, SPELL_BODY_CURE_WEAKNESS})
            body.setSpellKnown(spell);
        if (full)
            while (mm8::addItemById(&body.inventory, static_cast<ItemId>(200), 1)) {}
    }
}
} // namespace cast_conservation_test

GAME_TEST(MM8SpellSources, ActualCancellationAndRejectedQueueBoundariesConserveEveryPhysicalSourceAndCost) {
    namespace cc = cast_conservation_test;
    ASSERT_NO_FATAL_FAILURE(createHero(game));
    fiveMemberParty();
    engine->config->debug.NoActors.setValue(true);
    engine->config->debug.NoDamage.setValue(true);
    engine->config->debug.AllMagic.setValue(false);
    engine->config->gameplay.MM8MonsterLootRerollInGame.setValue(false);
    engine->config->gameplay.MM8OtherLootRerollInGame.setValue(false);
    for (Actor &actor : pActors)
        actor.aiState = Removed;
    const bool wasPaused = gameTimer->isPaused();
    gameTimer->setPaused(true);
    MM_AT_SCOPE_EXIT({
        pParty->bTurnBasedModeOn = false;
        pTurnEngine->turn_stage = TE_NONE;
        gameTimer->setPaused(wasPaused);
    });
    struct Target { SpellId spell; int scroll; };
    constexpr std::array<Target, 3> targets = {{{SPELL_FIRE_FIRE_BOLT, 301}, {SPELL_BODY_CURE_WEAKNESS, 366}, {SPELL_FIRE_FIRE_AURA, 303}}};
    int cancelRows = 0;
    for (const auto target : targets) {
        for (bool scroll : {false, true}) {
            for (int caster : {0, 4}) {
                for (int conflict : {0, 1, 2}) {
                    SCOPED_TRACE(fmt::format("cancel spell{} scroll{} caster{} conflict{}", std::to_underlying(target.spell), scroll, caster, conflict));
                    ASSERT_NO_FATAL_FAILURE(cc::reset(game, caster, conflict == 2));
                    if (target.spell == SPELL_BODY_CURE_WEAKNESS)
                        for (auto &body : pParty->pCharacters)
                            body.classType = CLASS_MM8_PRIEST_OF_LIGHT;
                    const auto original = cc::source(target.scroll);
                    if (scroll) {
                        cc::hold(original);
                        useHeldItemOnPortrait(game, caster);
                        game.tick(2);
                    } else {
                        game.castSpell(caster, target.spell);
                        game.tick();
                    }
                    ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
                    ASSERT_TRUE(CastSpellInfoHelpers::hasPendingSpellCastForSave());
                    if (scroll)
                        EXPECT_EQ(ore_test::nativeItem(pGUIWindow_CastTargetedSpell->spellInfo()->scroll), original);
                    if (conflict)
                        cc::hold(cc::source(2)); // Independent held owner arrives after the target picker owns its source.
                    auto expected = cc::items();
                    if (scroll)
                        expected.push_back(original);
                    std::ranges::sort(expected, {}, cc::bytes);
                    auto expectedBags = ore_test::ownedItems(*pParty);
                    auto expectedWorld = cc::world();
                    if (scroll && conflict == 1)
                        expectedBags[pParty->pCharacters.rosterIdAt(pParty->activeCharacterIndex())].push_back(cc::source(2));
                    if (scroll && conflict == 2)
                        expectedWorld.push_back(cc::source(2));
                    std::ranges::sort(expectedWorld, {}, cc::bytes);
                    const auto beforeCosts = cc::costs();
                    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
                    game.tick(2);
                    EXPECT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
                    EXPECT_FALSE(CastSpellInfoHelpers::hasPendingSpellCastForSave());
                    EXPECT_EQ(cc::items(), expected);
                    EXPECT_EQ(ore_test::ownedItems(*pParty), expectedBags);
                    EXPECT_EQ(cc::world(), expectedWorld);
                    EXPECT_EQ(cc::costs(), beforeCosts);
                    if (scroll)
                        EXPECT_EQ(ore_test::nativeItem(pParty->pPickedItem), original);
                    CastSpellInfoHelpers::cancelSpellCastInProgress();
                    EXPECT_EQ(cc::items(), expected); // Repeated cancellation cannot republish the queued owner.
                    ++cancelRows;
                }
            }
        }
    }
    int rejectRows = 0;
    for (int caster : {0, 4}) {
        for (int kind : {0, 1, 2, 3}) { // Learned quick key, deferred actor scroll, immediate item scroll, equipped wand.
            for (int rejection : {0, 1, 2}) { // Wait, movement, declared full OE queue.
                SCOPED_TRACE(fmt::format("reject caster{} kind{} boundary{}", caster, kind, rejection));
                ASSERT_NO_FATAL_FAILURE(cc::reset(game, caster, false));
                auto &body = pParty->pCharacters[caster];
                body.uQuickSpell = SPELL_FIRE_FIRE_BOLT;
                if (kind == 1 || kind == 2) {
                    cc::hold(cc::source(kind == 1 ? 301 : 303));
                } else {
                    cc::hold(cc::source(2));
                }
                if (kind == 3) {
                    Item wand;
                    applyMM8WorldItem(cc::source(152), mm8::liveInventoryContext(), &wand);
                    wand.numCharges = wand.maxCharges = 2;
                    ASSERT_TRUE(body.inventory.equip(ITEM_SLOT_MAIN_HAND, wand));
                }
                const auto before = cc::items();
                const auto beforeBags = ore_test::ownedItems(*pParty);
                const auto beforeWorld = cc::world();
                const auto beforeCosts = cc::costs();
                const auto inject = [&] {
                    if (rejection == 2) {
                        cc::fillQueue();
                    } else {
                        pParty->bTurnBasedModeOn = true;
                        pTurnEngine->turn_stage = rejection == 0 ? TE_WAIT : TE_MOVEMENT;
                    }
                };
                const UIMessageType message = kind == 0 ? UIMSG_CastQuickSpell : kind == 1 ? UIMSG_SpellScrollUse :
                    kind == 2 ? UIMSG_0 : UIMSG_Attack;
                cc::Boundary boundary(message, inject); // Declared state changes at the real consumer, never replace user input.
                if (kind == 2)
                    boundary.trigger(); // Item-target admission is synchronous with the actual portrait mouse event.
                if (kind == 1 || kind == 2) {
                    useHeldItemOnPortrait(game, caster);
                } else {
                    gameTimer->setPaused(false); // Paused input deliberately ignores gameplay attack/quick keys.
                    game.pressAndReleaseKey(kind == 0 ? PlatformKey::KEY_S : PlatformKey::KEY_A);
                }
                game.tick(3);
                EXPECT_EQ(boundary.hits, 1);
                EXPECT_EQ(cc::items(), before);
                EXPECT_EQ(ore_test::ownedItems(*pParty), beforeBags);
                EXPECT_EQ(cc::world(), beforeWorld);
                EXPECT_EQ(cc::costs(), beforeCosts);
                EXPECT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
                EXPECT_FALSE(CastSpellInfoHelpers::hasPendingSpellCastForSave());
                ++rejectRows;
            }
        }
    }
    int wandRows = 0;
    for (int caster : {0, 4}) {
        for (bool destroyEmpty : {false, true}) {
            for (int charges : {1, 2}) {
                for (bool rejected : {true, false}) {
                    SCOPED_TRACE(fmt::format("wand caster{} destroy{} charges{} rejected{}", caster, destroyEmpty, charges, rejected));
                    ASSERT_NO_FATAL_FAILURE(cc::reset(game, caster, false));
                    engine->config->gameplay.DestroyDischargedWands.setValue(destroyEmpty);
                    auto &body = pParty->pCharacters[caster];
                    Item wand;
                    applyMM8WorldItem(cc::source(152), mm8::liveInventoryContext(), &wand);
                    wand.numCharges = wand.maxCharges = charges;
                    ASSERT_TRUE(body.inventory.equip(ITEM_SLOT_MAIN_HAND, wand));
                    cc::hold(cc::source(2));
                    const auto original = ore_test::nativeItem(*body.inventory.entry(ITEM_SLOT_MAIN_HAND));
                    auto expected = cc::items();
                    auto expectedBags = ore_test::ownedItems(*pParty);
                    const auto expectedWorld = cc::world();
                    const auto beforeCosts = cc::costs();
                    if (!rejected) {
                        const bool removed = destroyEmpty && charges == 1;
                        auto changed = original;
                        changed.setRawDword(MM8ItemDword::CHARGES, charges - 1);
                        const auto replace = [&](auto *records) {
                            const auto found = std::ranges::find(*records, original);
                            ASSERT_NE(found, records->end());
                            if (removed)
                                records->erase(found);
                            else
                                *found = changed;
                        };
                        ASSERT_NO_FATAL_FAILURE(replace(&expected));
                        ASSERT_NO_FATAL_FAILURE(replace(&expectedBags[pParty->pCharacters.rosterIdAt(caster)]));
                        std::ranges::sort(expected, {}, cc::bytes);
                    }
                    cc::Boundary boundary(UIMSG_Attack, [&] {
                        if (rejected)
                            cc::fillQueue();
                    });
                    gameTimer->setPaused(false);
                    game.pressAndReleaseKey(PlatformKey::KEY_A);
                    game.tick(2);
                    EXPECT_EQ(boundary.hits, 1);
                    EXPECT_EQ(cc::items(), expected);
                    EXPECT_EQ(ore_test::ownedItems(*pParty), expectedBags);
                    EXPECT_EQ(cc::world(), expectedWorld);
                    EXPECT_EQ(ore_test::nativeItem(pParty->pPickedItem), cc::source(2));
                    EXPECT_EQ(cc::costs().mana, beforeCosts.mana);
                    if (rejected) {
                        EXPECT_EQ(cc::costs(), beforeCosts);
                    } else {
                        EXPECT_GT(body.timeToRecovery, 0_ticks);
                        EXPECT_TRUE(std::ranges::any_of(pSpriteObjects, [](const auto &sprite) {
                            return sprite.uSpellID == SPELL_FIRE_FIRE_BOLT;
                        }));
                    }
                    EXPECT_FALSE(CastSpellInfoHelpers::hasPendingSpellCastForSave());
                    ++wandRows;
                }
            }
        }
    }
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_cancel_owner_capacity_rows", cancelRows);
    testing::Test::RecordProperty("actual_rejected_queue_boundary_rows", rejectRows);
    testing::Test::RecordProperty("actual_last_charge_saturation_and_admitted_controls", wandRows);
    EXPECT_EQ(cancelRows, 36);
    EXPECT_EQ(rejectRows, 24);
    EXPECT_EQ(wandRows, 16);
}
