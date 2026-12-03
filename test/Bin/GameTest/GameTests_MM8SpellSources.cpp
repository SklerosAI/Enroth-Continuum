#include <utility>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/Spells/SpellEnums.h"

#include "GUI/GUIWindow.h"

#include "Utility/Math/TrigLut.h"

static constexpr MonsterId MM8_MONSTER_LIZARDMAN_SOLDIER = static_cast<MonsterId>(4);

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
    for (int i = 0; i < 30 && current_screen_type != SCREEN_NPC_DIALOGUE; i++) // The first map greets the party.
        game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_NPC_DIALOGUE);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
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
    return tapes.custom([] {
        AccessibleVector<SpellId> result;
        for (const SpriteObject &sprite : pSpriteObjects)
            if (sprite.spriteId != SPRITE_NULL && sprite.uSpellID != SPELL_NONE)
                result.push_back(sprite.uSpellID);
        return result;
    });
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
