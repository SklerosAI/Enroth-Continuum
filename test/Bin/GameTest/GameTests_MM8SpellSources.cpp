#include <array>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "MM8FirstMapGreetingTestHelpers.h"

#include "Engine/Engine.h"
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
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/UIGame.h"

#include "Utility/Math/TrigLut.h"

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
