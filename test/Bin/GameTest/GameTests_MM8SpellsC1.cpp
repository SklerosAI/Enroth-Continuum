#include <string>

#include "Testing/Game/GameTest.h"

#include "Application/GameConfig.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/Spells/SpellEnums.h"
#include "Engine/Spells/Spells.h"

#include "GUI/GUIEnums.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIGame.h"

#include "Utility/Math/TrigLut.h"

static constexpr SoundId MM8_SOUND_SPELL_FAIL = static_cast<SoundId>(142);
static constexpr MonsterId MONSTER_LIZARDMAN_SOLDIER = static_cast<MonsterId>(4);

static void createCaster(EngineController &game) {
    // Creates the MM8 hero as a Vampire, who has spell points, and enters the first map.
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
    game.pressGuiButton("PartyCreation_Skill4");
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
    pParty->pCharacters[0].mana = 100;
}

static void clearMonsters(EngineController &game) {
    // Takes the monsters off the first map, so that none raises the alert or is there to aim at.
    for (Actor &actor : pActors)
        actor.aiState = Removed;
    game.tick();
    ASSERT_FALSE(pParty->GetRedOrYellowAlert());
}

static void addSecondMember() {
    // Puts a copy of the hero into the party as a second member, as a recruit joins it.
    const std::array<size_t, 2> roster = {pParty->pCharacters.rosterIdAt(0), pParty->pCharacters.rosterIdAt(0) + 1};
    pParty->pCharacters.setActiveRosterIds(roster);
    pParty->pCharacters[1] = pParty->pCharacters[0];
    GameUI_LoadPlayerPortraitsAndVoices();
}

static void castFromSpellbook(EngineController &game, SpellId spell) {
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_CastSpellFromBook, std::to_underlying(spell), 0);
    game.tick();
}

static TestTape<Duration> buffDurationTape(CommonTapeRecorder &tapes, PartyBuff buff) {
    // Tapes how long the buff lasts from the start of each frame, which is when the cast queue runs.
    return tapes.custom([buff, frameStart = pParty->GetPlayingTime()]() mutable {
        const SpellBuff &effect = pParty->pPartyBuffs[buff];
        const Duration duration = effect.Active() ? effect.expireTime - frameStart : Duration();
        frameStart = pParty->GetPlayingTime();
        return duration;
    });
}

GAME_TEST(MM8SharedSpells1, InvisibilityBelowMaster) {
    // Invisibility below Master hit an assert. MM8 makes the party invisible for 10 minutes per skill point with a
    // power of the mastery times the skill. MM8 has no spellbook page yet, so the cast is the message the spellbook's
    // second click sends.
    for (Mastery mastery : {MASTERY_NOVICE, MASTERY_EXPERT}) {
        test.prepareForNextTest();
        createCaster(game);
        clearMonsters(game);
        pParty->pCharacters[0].setSkillValue(SKILL_AIR, CombinedSkillValue(4, mastery));
        auto powerTape = tapes.custom([] { return pParty->pPartyBuffs[PARTY_BUFF_INVISIBILITY].power; });
        auto durationTape = buffDurationTape(tapes, PARTY_BUFF_INVISIBILITY);
        auto mpTape = charTapes.mp(0);
        auto portraitTape = charTapes.portrait(0);
        test.startTaping();

        castFromSpellbook(game, SPELL_AIR_INVISIBILITY);

        EXPECT_EQ(powerTape, tape(4 * std::to_underlying(mastery)));
        EXPECT_EQ(durationTape, tape(Duration::fromMinutes(40)));
        EXPECT_EQ(mpTape, tape(85));
        EXPECT_CONTAINS(portraitTape, PORTRAIT_CAST_SPELL);
    }
}

GAME_TEST(MM8SharedSpells1, ImmolationBelowMaster) {
    // Immolation below Master hit an assert. MM8 burns around the party for a minute per skill point with the skill as
    // its power. MM8 has no spellbook page yet, so the cast is the message the spellbook's second click sends.
    for (Mastery mastery : {MASTERY_NOVICE, MASTERY_EXPERT}) {
        test.prepareForNextTest();
        createCaster(game);
        pParty->pCharacters[0].setSkillValue(SKILL_FIRE, CombinedSkillValue(4, mastery));
        auto powerTape = tapes.custom([] { return pParty->pPartyBuffs[PARTY_BUFF_IMMOLATION].power; });
        auto durationTape = buffDurationTape(tapes, PARTY_BUFF_IMMOLATION);
        auto mpTape = charTapes.mp(0);
        test.startTaping();

        castFromSpellbook(game, SPELL_FIRE_IMMOLATION);

        EXPECT_EQ(powerTape, tape(4));
        EXPECT_EQ(durationTape, tape(Duration::fromMinutes(4)));
        EXPECT_EQ(mpTape, tape(85));
    }
}

GAME_TEST(MM8SharedSpells1, MeteorShowerBelowMaster) {
    // Meteor Shower below Master hit an assert. MM8 drops 16 meteors as it does at Master. MM8 has no spellbook page
    // yet, so the cast is the message the spellbook's second click sends.
    createCaster(game);
    pParty->pCharacters[0].setSkillValue(SKILL_FIRE, CombinedSkillValue(4, MASTERY_EXPERT));
    auto meteorsTape = tapes.custom([] {
        return std::ranges::count_if(pSpriteObjects, [](const SpriteObject &sprite) {
            return sprite.spriteId != SPRITE_NULL && sprite.uSpellID == SPELL_FIRE_METEOR_SHOWER;
        });
    });
    auto mpTape = charTapes.mp(0);
    test.startTaping();

    castFromSpellbook(game, SPELL_FIRE_METEOR_SHOWER);

    EXPECT_EQ(meteorsTape, tape(16));
    EXPECT_EQ(mpTape, tape(80));
}
