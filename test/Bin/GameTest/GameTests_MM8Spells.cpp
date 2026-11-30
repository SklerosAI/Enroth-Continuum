#include <string>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Spells/SpellEnums.h"

#include "GUI/GUIEnums.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/GUIWindow.h"

#include "Utility/Math/TrigLut.h"

static constexpr SoundId MM8_SOUND_SPELL_FAIL = static_cast<SoundId>(142);

static void createMindVampire(EngineController &game) {
    // Creates the MM8 hero as a Vampire who also takes Mind Magic, and enters the first map.
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (int face = 0; face < 12; face++) { // Up to the first Vampire face.
        game.pressGuiButton("PartyCreation_FaceNext");
        game.tick();
    }
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_V, PlatformKey::KEY_L, PlatformKey::KEY_A, PlatformKey::KEY_D}) {
        game.pressAndReleaseKey(key);
        game.tick();
    }
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    game.pressGuiButton("PartyCreation_Skill4"); // Mind Magic, after Dagger, Axe, Shield and Leather.
    game.tick();
    game.pressGuiButton("PartyCreation_Skill0");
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
    game.tick(2);
    ASSERT_EQ(pParty->pCharacters[0].classType, CLASS_MM8_VAMPIRE);
    ASSERT_TRUE(pParty->pCharacters[0].knowsSpell(SPELL_MIND_TELEPATHY));
    ASSERT_TRUE(pParty->pCharacters[0].knowsSpell(SPELL_VAMPIRE_LIFEDRAIN));
}

static void castFromSpellbook(EngineController &game, SpellId spell) {
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_CastSpellFromBook, std::to_underlying(spell), 0);
    game.tick();
}

GAME_TEST(MM8Spells, SharedSpellPaysMM8Cost) {
    // MM8 Telepathy cost MM7's 4 spell points instead of MM8's 1, and played Mind Blast's sound. MM8 has no spellbook
    // page yet, so the cast is the message the spellbook's second click sends.
    createMindVampire(game);
    const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    const int monster = game.spawnMonster(pParty->pos + ahead * 600, static_cast<MonsterId>(4), SPAWN_DUMMY)->id; // A Lizardman Soldier.
    auto mpTape = charTapes.mp(0);
    auto recoveringTape = charTapes.isRecovering(0);
    auto portraitTape = charTapes.portrait(0);
    auto soundsTape = tapes.sounds();
    test.startTaping();

    castFromSpellbook(game, SPELL_MIND_TELEPATHY);
    game.pointMouseAtActor(monster);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();

    EXPECT_EQ(mpTape.delta(), -1);
    EXPECT_EQ(recoveringTape, tape(false, true));
    EXPECT_CONTAINS(portraitTape, PORTRAIT_CAST_SPELL);
    EXPECT_CONTAINS(soundsTape.flatten(), static_cast<SoundId>(15000));
    EXPECT_MISSES(soundsTape.flatten(), static_cast<SoundId>(15030));
}

GAME_TEST(MM8Spells, RacialSpellWithoutSpellPoints) {
    // A Vampire short of spell points for Lifedrain hit the cast switch's assert. MM8 plays the fail sound with no
    // text and spends nothing, and the recovery stays at what picking the target set. MM8 has no spellbook page yet, so
    // the cast is the message the spellbook's second click sends.
    createMindVampire(game);
    pParty->pCharacters[0].mana = 4; // Lifedrain costs 5.
    const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    const int monster = game.spawnMonster(pParty->pos + ahead * 600, static_cast<MonsterId>(4), SPAWN_DUMMY)->id; // A Lizardman Soldier.
    auto monsterHpTape = actorTapes.hp(monster);
    auto mpTape = charTapes.mp(0);
    auto recoveryTape = charTapes.custom(0, [](const Character &character) { return character.timeToRecovery; });
    auto portraitTape = charTapes.portrait(0);
    auto soundsTape = tapes.sounds();
    auto statusTape = tapes.statusBar();
    test.startTaping();

    castFromSpellbook(game, SPELL_VAMPIRE_LIFEDRAIN);
    game.pointMouseAtActor(monster);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();

    EXPECT_EQ(mpTape, tape(4));
    EXPECT_EQ(monsterHpTape.size(), 1);
    EXPECT_EQ(recoveryTape.max(), 300_ticks);
    EXPECT_MISSES(portraitTape, PORTRAIT_CAST_SPELL);
    EXPECT_CONTAINS(soundsTape.flatten(), MM8_SOUND_SPELL_FAIL);
    EXPECT_MISSES(soundsTape.flatten(), static_cast<SoundId>(20000));
    EXPECT_EQ(statusTape, tape(std::string("Select Target"), std::string("Lizardman Soldier"))); // The picker's text, then the monster under the cursor.
}
