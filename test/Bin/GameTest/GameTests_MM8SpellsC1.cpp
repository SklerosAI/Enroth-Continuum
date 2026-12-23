#include <algorithm>
#include <array>
#include <cstdint>
#include <cmath>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8FortuneTestHelpers.h"
#include "MM8ItemEffectTestHelpers.h"
#include "MM8ChestTestHelpers.h"
#include "Engine/AttackList.h"
#include "Engine/Random/Random.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "MM8MissileDataTestHelpers.h"
#include "Engine/MM8/MM8MasteryTraining.h"
#include "Engine/MM8/MM8Skills.h"

#include "Application/GameConfig.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/mm7_data.h"
#include "Engine/MM8/MM8WorldSource.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Spells/SpellEnums.h"
#include "Engine/Spells/Spells.h"

#include "GUI/GUIEnums.h"
#include "GUI/GUIButton.h"
#include "GUI/UI/UIInventory.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIGame.h"

#include "Utility/Math/TrigLut.h"
#include "Utility/ScopedRollback.h"
#include "Utility/ScopeGuard.h"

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

static void castFromSpellbook(EngineController &game, SpellId spell, int casterIndex = 0) {
    // Declared learned-spell fixture for this message-level effect control.
    pParty->pCharacters[casterIndex].setSpellKnown(spell);
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_CastSpellFromBook, std::to_underlying(spell), casterIndex);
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

GAME_TEST(MM8SharedSpells1, InvisibilityNearHostiles) {
    // Invisibility near hostile monsters set half the spell's recovery. MM8 turns it down with no recovery and spends
    // nothing. MM8 has no spellbook page yet, so the cast is the message the spellbook's second click sends.
    createCaster(game);
    ASSERT_TRUE(pParty->GetRedOrYellowAlert()); // The first map starts with monsters in sight.
    pParty->pCharacters[0].setSkillValue(SKILL_AIR, CombinedSkillValue(4, MASTERY_MASTER));
    auto mpTape = charTapes.mp(0);
    auto recoveringTape = charTapes.isRecovering(0);
    auto portraitTape = charTapes.portrait(0);
    auto statusTape = tapes.statusBar();
    auto soundsTape = tapes.sounds();
    auto invisibleTape = tapes.custom([] { return pParty->pPartyBuffs[PARTY_BUFF_INVISIBILITY].Active(); });
    test.startTaping();

    castFromSpellbook(game, SPELL_AIR_INVISIBILITY);

    EXPECT_EQ(mpTape, tape(100));
    EXPECT_EQ(recoveringTape, tape(false));
    EXPECT_MISSES(portraitTape, PORTRAIT_CAST_SPELL);
    EXPECT_EQ(statusTape, tape(std::string("There are hostile creatures nearby!")));
    EXPECT_CONTAINS(soundsTape.flatten(), MM8_SOUND_SPELL_FAIL);
    EXPECT_EQ(invisibleTape, tape(false));
}

GAME_TEST(MM8SharedSpells1, FlyWithoutSpellPoints) {
    // Fly cast by a member with no spell points set half the spell's recovery with the cast reaction. MM8 sets the
    // whole recovery without it. MM8 has no spellbook page yet, so the cast is the message the spellbook's second click
    // sends.
    createCaster(game);
    Character &caster = pParty->pCharacters[0];
    caster.classType = CLASS_MM8_KNIGHT; // A Knight has no spell points.
    ASSERT_EQ(caster.GetMaxMana(), 0);
    caster.setSkillValue(SKILL_AIR, CombinedSkillValue(4, MASTERY_MASTER));
    auto mpTape = charTapes.mp(0);
    auto recoveryTape = charTapes.custom(0, [](const Character &character) { return character.timeToRecovery; });
    auto portraitTape = charTapes.portrait(0);
    auto statusTape = tapes.statusBar();
    auto soundsTape = tapes.sounds();
    auto flyTape = tapes.custom([] { return pParty->pPartyBuffs[PARTY_BUFF_FLY].Active(); });
    test.startTaping();

    castFromSpellbook(game, SPELL_AIR_FLY);

    EXPECT_EQ(mpTape, tape(100));
    EXPECT_EQ(recoveryTape.max(), 520_ticks); // Fly's whole Master recovery of 533, less the cast frame's recovery pass.
    EXPECT_MISSES(portraitTape, PORTRAIT_CAST_SPELL);
    EXPECT_CONTAINS(statusTape, std::string("Spell failed"));
    EXPECT_CONTAINS(soundsTape.flatten(), MM8_SOUND_SPELL_FAIL);
    EXPECT_EQ(flyTape, tape(false));
}

GAME_TEST(MM8SharedSpells1, ImplosionWithoutTarget) {
    // Implosion with no monster to aim at cost nothing and set half the spell's recovery. MM8 spends the spell points
    // and sets no recovery.
    createCaster(game);
    clearMonsters(game);
    pParty->pCharacters[0].setSkillValue(SKILL_AIR, CombinedSkillValue(4, MASTERY_MASTER));
    pParty->pCharacters[0].setSpellKnown(SPELL_AIR_IMPLOSION);
    auto mpTape = charTapes.mp(0);
    auto recoveringTape = charTapes.isRecovering(0);
    auto statusTape = tapes.statusBar();
    auto soundsTape = tapes.sounds();
    test.startTaping();

    game.castQuickSpell(0, SPELL_AIR_IMPLOSION);

    EXPECT_EQ(mpTape.back(), 80);
    EXPECT_EQ(recoveringTape, tape(false));
    EXPECT_CONTAINS(statusTape, std::string("Spell failed"));
    EXPECT_CONTAINS(soundsTape.flatten(), MM8_SOUND_SPELL_FAIL);
}

GAME_TEST(MM8SharedSpells1, SlowWithoutTarget) {
    // Slow with no monster to aim at cost nothing and failed. MM8 spends the spell points and recovers as from a cast
    // that slowed nothing.
    createCaster(game);
    clearMonsters(game);
    pParty->pCharacters[0].setSkillValue(SKILL_EARTH, CombinedSkillValue(4, MASTERY_NOVICE));
    pParty->pCharacters[0].setSpellKnown(SPELL_EARTH_SLOW);
    auto mpTape = charTapes.mp(0);
    auto recoveringTape = charTapes.isRecovering(0);
    auto portraitTape = charTapes.portrait(0);
    auto statusTape = tapes.statusBar();
    auto soundsTape = tapes.sounds();
    test.startTaping();

    game.castQuickSpell(0, SPELL_EARTH_SLOW);

    EXPECT_EQ(mpTape.back(), 98);
    EXPECT_EQ(recoveringTape.back(), true);
    EXPECT_CONTAINS(portraitTape, PORTRAIT_CAST_SPELL);
    EXPECT_MISSES(statusTape, std::string("Spell failed"));
    EXPECT_MISSES(soundsTape.flatten(), MM8_SOUND_SPELL_FAIL);
}

GAME_TEST(MM8SharedSpells1, HasteWithWeakCaster) {
    // Haste with a weak member said "Spell failed" and played the fail sound. MM8 spends the spell points and sets the
    // recovery without a word. MM8 has no spellbook page yet, so the cast is the message the spellbook's second click
    // sends.
    createCaster(game);
    Character &caster = pParty->pCharacters[0];
    caster.conditions.set(CONDITION_WEAK, pParty->GetPlayingTime());
    caster.setSkillValue(SKILL_FIRE, CombinedSkillValue(4, MASTERY_EXPERT));
    auto mpTape = charTapes.mp(0);
    auto recoveringTape = charTapes.isRecovering(0);
    auto portraitTape = charTapes.portrait(0);
    auto statusTape = tapes.statusBar();
    auto soundsTape = tapes.sounds();
    auto hasteTape = tapes.custom([] { return pParty->pPartyBuffs[PARTY_BUFF_HASTE].Active(); });
    test.startTaping();

    castFromSpellbook(game, SPELL_FIRE_HASTE);

    EXPECT_EQ(mpTape.back(), 95);
    EXPECT_EQ(recoveringTape.back(), true);
    EXPECT_MISSES(portraitTape, PORTRAIT_CAST_SPELL);
    EXPECT_MISSES(statusTape, std::string("Spell failed"));
    EXPECT_MISSES(soundsTape.flatten(), MM8_SOUND_SPELL_FAIL);
    EXPECT_EQ(hasteTape, tape(false));
}

GAME_TEST(MM8SharedSpells1, HasteWithDeadWeakMember) {
    // A weak member who was also dead made Haste fail. With the GrayFace fix MM8 hastes the party, without it the dead
    // member still stops the spell. MM8 has no spellbook page yet, so the cast is the message the spellbook's second
    // click sends.
    for (bool fix : {true, false}) {
        test.prepareForNextTest();
        engine->config->gameplay.FixHasteDeadWeakMembers.setValue(fix);
        createCaster(game);
        addSecondMember();
        pParty->pCharacters[1].conditions.set(CONDITION_WEAK, pParty->GetPlayingTime());
        pParty->pCharacters[1].conditions.set(CONDITION_DEAD, pParty->GetPlayingTime());
        pParty->pCharacters[0].setSkillValue(SKILL_FIRE, CombinedSkillValue(4, MASTERY_EXPERT));
        auto hasteTape = tapes.custom([] { return pParty->pPartyBuffs[PARTY_BUFF_HASTE].Active(); });
        auto mpTape = charTapes.mp(0);
        test.startTaping();

        castFromSpellbook(game, SPELL_FIRE_HASTE);

        EXPECT_EQ(hasteTape, tape(fix));
        EXPECT_EQ(mpTape.back(), 95);
    }
}

GAME_TEST(MM8SharedSpells1, TownPortalFailedRoll) {
    // A Town Portal that lost its roll spent the spell points. MM8 spends nothing and sets no recovery. MM8 has no
    // spellbook page yet, so the cast is the message the spellbook's second click sends.
    createCaster(game);
    clearMonsters(game);
    pParty->pCharacters[0].setSkillValue(SKILL_WATER, CombinedSkillValue(1, MASTERY_MASTER)); // A 10% chance.
    auto mpTape = charTapes.mp(0);
    auto recoveringTape = charTapes.isRecovering(0);
    auto statusTape = tapes.statusBar();
    auto soundsTape = tapes.sounds();
    auto screenTape = tapes.screen();
    test.startTaping();

    castFromSpellbook(game, SPELL_WATER_TOWN_PORTAL);

    EXPECT_EQ(mpTape, tape(100));
    EXPECT_EQ(recoveringTape, tape(false));
    EXPECT_CONTAINS(statusTape, std::string("Spell failed"));
    EXPECT_CONTAINS(soundsTape.flatten(), MM8_SOUND_SPELL_FAIL);
    EXPECT_EQ(screenTape, tape(SCREEN_GAME));
}

GAME_TEST(MM8SharedSpells1, MassDistortionDamage) {
    // Mass Distortion took 25% of a monster's hit points whatever the skill, MM8 takes 25% plus 2% per skill point.
    // MM8 has no spellbook page yet, so the cast is the message the spellbook's second click sends.
    createCaster(game);
    pParty->pCharacters[0].setSkillValue(SKILL_EARTH, CombinedSkillValue(10, MASTERY_GRANDMASTER));
    const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    const int target = game.spawnMonster(pParty->pos + ahead * 600, MONSTER_LIZARDMAN_SOLDIER, SPAWN_DUMMY)->id;
    const int bystander = game.spawnMonster(pParty->pos + ahead * 900, MONSTER_LIZARDMAN_SOLDIER, SPAWN_DUMMY)->id;
    auto targetHpTape = actorTapes.hp(target);
    auto bystanderHpTape = actorTapes.hp(bystander);
    auto mpTape = charTapes.mp(0);
    test.startTaping();

    castFromSpellbook(game, SPELL_EARTH_MASS_DISTORTION);
    game.pointMouseAtActor(target);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();

    EXPECT_EQ(targetHpTape, tape(13, 8));
    EXPECT_EQ(bystanderHpTape, tape(13));
    EXPECT_EQ(mpTape.back(), 70);
}

GAME_TEST(MM8SharedSpells1, HardCodedSpellDamage) {
    // Fire Spike rolled d6 per point at Novice and Expert, Inferno rolled 1d2 per point and Death Blossom rolled 1d1
    // per point below Grandmaster. MM8 rolls d8, and hard-codes 12 and 20 plus 2 per point.
    createCaster(game);
    bool rolledAboveSix = false;
    for (int i = 0; i < 100; i++) {
        const int damage = CalcSpellDamage(SPELL_FIRE_FIRE_SPIKE, 1, MASTERY_EXPERT, 0);
        EXPECT_GE(damage, 1);
        EXPECT_LE(damage, 8);
        rolledAboveSix |= damage > 6;
    }
    EXPECT_TRUE(rolledAboveSix);
    EXPECT_EQ(CalcSpellDamage(SPELL_FIRE_INFERNO, 7, MASTERY_MASTER, 0), 26);
    EXPECT_EQ(CalcSpellDamage(SPELL_EARTH_DEATH_BLOSSOM, 7, MASTERY_MASTER, 0), 34);
}

GAME_TEST(MM8SharedSpells1, WaterWalkNovice) {
    // Novice Water Walk lasted MM6's 5 minutes per skill point, MM8's lasts 10 like Expert. MM8 has no spellbook page
    // yet, so the cast is the message the spellbook's second click sends.
    createCaster(game);
    pParty->pCharacters[0].setSkillValue(SKILL_WATER, CombinedSkillValue(4, MASTERY_NOVICE));
    auto durationTape = buffDurationTape(tapes, PARTY_BUFF_WATER_WALK);
    test.startTaping();

    castFromSpellbook(game, SPELL_WATER_WATER_WALK);

    EXPECT_EQ(durationTape, tape(Duration::fromMinutes(40)));
}

GAME_TEST(MM8SharedSpells1, StoneToFleshNovice) {
    // Novice Stone to Flesh cured only MM6's 3 minutes of stone per skill point, MM8's cures an hour per point like
    // Expert. MM8 has no spellbook page yet, so the cast is the message the spellbook's second click sends.
    createCaster(game);
    addSecondMember();
    pParty->pCharacters[1].conditions.set(CONDITION_PETRIFIED, pParty->GetPlayingTime() - Duration::fromMinutes(30));
    pParty->pCharacters[0].setSkillValue(SKILL_EARTH, CombinedSkillValue(1, MASTERY_NOVICE));
    auto stonedTape = charTapes.custom(1, [](const Character &character) { return character.conditions.has(CONDITION_PETRIFIED); });
    test.startTaping();

    castFromSpellbook(game, SPELL_EARTH_STONE_TO_FLESH);
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_2);
    game.tick();

    EXPECT_EQ(stonedTape, tape(true, false));
}

GAME_TEST(MM8SharedSpells1, FlyPower) {
    // Fly had power 0 at every mastery. MM8 stores 1 and keeps 0 for Grandmaster flight, which drains no spell points.
    // MM8 has no spellbook page yet, so the cast is the message the spellbook's second click sends.
    for (Mastery mastery : {MASTERY_MASTER, MASTERY_GRANDMASTER}) {
        test.prepareForNextTest();
        createCaster(game);
        pParty->pCharacters[0].setSkillValue(SKILL_AIR, CombinedSkillValue(4, mastery));
        auto flyTape = tapes.custom([] { return std::pair(pParty->pPartyBuffs[PARTY_BUFF_FLY].Active(), pParty->pPartyBuffs[PARTY_BUFF_FLY].power); });
        test.startTaping();

        castFromSpellbook(game, SPELL_AIR_FLY);

        EXPECT_EQ(flyTape, tape(std::pair(true, mastery == MASTERY_GRANDMASTER ? 0 : 1)));
        EXPECT_FALSE(pParty->pPartyBuffs[PARTY_BUFF_FLY].isGM);
    }
}

GAME_TEST(MM8SharedSpells1, FireSpikeLimit) {
    // A Novice could keep 3 Fire Spikes out. MM8 refuses only when more than the maximum are out, so a fourth goes down
    // and a fifth fails. MM8 has no spellbook page yet, so the cast is the message the spellbook's second click sends.
    createCaster(game);
    clearMonsters(game);
    pParty->pCharacters[0].setSkillValue(SKILL_FIRE, CombinedSkillValue(1, MASTERY_NOVICE));
    auto spikesTape = tapes.custom([] {
        return std::ranges::count_if(pSpriteObjects, [](const SpriteObject &sprite) {
            return sprite.spriteId != SPRITE_NULL && sprite.uSpellID == SPELL_FIRE_FIRE_SPIKE;
        });
    });
    auto statusTape = tapes.statusBar();
    test.startTaping();

    for (int i = 0; i < 5; i++)
        castFromSpellbook(game, SPELL_FIRE_FIRE_SPIKE);

    EXPECT_EQ(spikesTape, tape(1, 2, 3, 4));
    EXPECT_EQ(statusTape.back(), "Spell failed");
}

GAME_TEST(MM8SharedSpells1, ImplosionAtFeet) {
    // Implosion burst at the middle of the monster, MM8 bursts it at the monster's feet. MM8 has no spellbook page yet,
    // so the cast is the message the spellbook's second click sends.
    createCaster(game);
    pParty->pCharacters[0].setSkillValue(SKILL_AIR, CombinedSkillValue(4, MASTERY_MASTER));
    const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    const int target = game.spawnMonster(pParty->pos + ahead * 600, MONSTER_LIZARDMAN_SOLDIER, SPAWN_DUMMY)->id;
    auto heightTape = tapes.custom([target] {
        for (const SpriteObject &sprite : pSpriteObjects)
            if (sprite.spriteId != SPRITE_NULL && sprite.uSpellID == SPELL_AIR_IMPLOSION)
                return sprite.vPosition.z - pActors[target].pos.z;
        return -1.0f;
    });
    auto hpTape = actorTapes.hp(target);
    test.startTaping();

    castFromSpellbook(game, SPELL_AIR_IMPLOSION);
    game.pointMouseAtActor(target);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();

    EXPECT_CONTAINS(heightTape, 0.0f);
    EXPECT_LT(hpTape.back(), hpTape.front());
}

GAME_TEST(MM8SharedSpells1, AcidBurstLaunchHeight) {
    // Acid Burst left the party at a third of its height, MM8 launches it at half.
    createCaster(game);
    clearMonsters(game);
    pParty->pCharacters[0].setSkillValue(SKILL_WATER, CombinedSkillValue(4, MASTERY_EXPERT));
    pParty->pCharacters[0].setSpellKnown(SPELL_WATER_ACID_BURST);
    auto heightTape = tapes.custom([] {
        for (const SpriteObject &sprite : pSpriteObjects)
            if (sprite.spriteId != SPRITE_NULL && sprite.uSpellID == SPELL_WATER_ACID_BURST)
                return sprite.vPosition.z - pParty->pos.z;
        return -1.0f;
    });
    test.startTaping();

    game.castQuickSpell(0, SPELL_WATER_ACID_BURST);

    EXPECT_EQ(heightTape.back(), pParty->height / 2);
}

GAME_TEST(MM8SharedSpells1, RechargeFullWand) {
    // Recharging a wand that wouldn't gain charges said "Wand already charged". MM8 recharges it to the spell's share
    // of its maximum, which can lower it, here half plus 1% of 10 charges. MM8 has no spellbook page yet, so the cast
    // is the message the spellbook's second click sends.
    createCaster(game);
    Character &caster = pParty->pCharacters[0];
    caster.setSkillValue(SKILL_WATER, CombinedSkillValue(1, MASTERY_EXPERT));
    caster.inventory.clear();
    Item wand(static_cast<ItemId>(152)); // A Witch's Wand of Fire.
    wand.numCharges = 10;
    wand.maxCharges = 10;
    const Item &charged = *caster.inventory.add(Pointi(0, 0), wand);
    auto chargesTape = tapes.custom([&charged] { return std::pair(charged.numCharges, charged.maxCharges); });
    auto statusTape = tapes.statusBar();
    auto recoveringTape = charTapes.isRecovering(0);
    test.startTaping();

    castFromSpellbook(game, SPELL_WATER_RECHARGE_ITEM);
    game.pressAndReleaseButton(BUTTON_LEFT, 22, 48);
    game.tick();

    EXPECT_EQ(chargesTape, tape(std::pair(10, 10), std::pair(5, 5)));
    EXPECT_MISSES(statusTape, std::string("Wand already charged"));
    EXPECT_EQ(recoveringTape.back(), true);
}

GAME_TEST(MM8SharedSpells1, EnchantItemCheapItem) {
    // Enchant Item below Master hit an assert. On an item worth less than 450 gold MM8 breaks it at Novice, says it
    // isn't good enough and recovers, and at Expert only says "Spell failed", with no recovery. MM8 has no spellbook
    // page yet, so the cast is the message the spellbook's second click sends.
    for (Mastery mastery : {MASTERY_NOVICE, MASTERY_EXPERT}) {
        test.prepareForNextTest();
        createCaster(game);
        Character &caster = pParty->pCharacters[0];
        caster.setSkillValue(SKILL_WATER, CombinedSkillValue(10, mastery));
        caster.inventory.clear();
        const Item &jerkin = *caster.inventory.add(Pointi(0, 0), Item(static_cast<ItemId>(84))); // A Leather Jerkin, worth 150 gold.
        auto brokenTape = tapes.custom([&jerkin] { return jerkin.IsBroken(); });
        auto enchantedTape = tapes.custom([&jerkin] { return jerkin.standardEnchantment.has_value() || jerkin.specialEnchantment != ITEM_ENCHANTMENT_NULL; });
        auto mpTape = charTapes.mp(0);
        auto recoveringTape = charTapes.isRecovering(0);
        auto statusTape = tapes.statusBar();
        test.startTaping();

        castFromSpellbook(game, SPELL_WATER_ENCHANT_ITEM);
        game.pressAndReleaseButton(BUTTON_LEFT, 22, 48);
        game.tick();

        EXPECT_EQ(brokenTape.back(), mastery == MASTERY_NOVICE);
        EXPECT_EQ(enchantedTape, tape(false));
        EXPECT_EQ(mpTape.back(), 85);
        EXPECT_EQ(recoveringTape.back(), mastery == MASTERY_NOVICE);
        EXPECT_EQ(statusTape.back(), mastery == MASTERY_NOVICE ? "Item is not of high enough quality" : "Spell failed");
    }
}

GAME_TEST(MM8SharedSpells1, EnchantItemNovice) {
    // Enchant Item below Master hit an assert. At Novice MM8 gives an item worth 450 gold or more a standard bonus with
    // the strength of treasure level 3, 3 to 8. MM8 has no spellbook page yet, so the cast is the message the
    // spellbook's second click sends.
    createCaster(game);
    Character &caster = pParty->pCharacters[0];
    caster.setSkillValue(SKILL_WATER, CombinedSkillValue(10, MASTERY_NOVICE)); // A sure roll.
    caster.inventory.clear();
    const Item &leather = *caster.inventory.add(Pointi(0, 0), Item(static_cast<ItemId>(87))); // Regnan Leather, worth 750 gold.
    auto bonusTape = tapes.custom([&leather] { return std::pair(leather.standardEnchantment.has_value(), leather.standardEnchantmentStrength); });
    auto recoveringTape = charTapes.isRecovering(0);
    test.startTaping();

    castFromSpellbook(game, SPELL_WATER_ENCHANT_ITEM);
    game.pressAndReleaseButton(BUTTON_LEFT, 22, 48);
    game.tick();

    ASSERT_TRUE(bonusTape.back().first);
    EXPECT_GE(bonusTape.back().second, 3);
    EXPECT_LE(bonusTape.back().second, 8);
    EXPECT_EQ(leather.specialEnchantment, ITEM_ENCHANTMENT_NULL);
    EXPECT_EQ(recoveringTape.back(), true);
}

GAME_TEST(MM8SharedSpells1, NativeFlyPowerUsesFullWordAndWrappedDwordDrain) {
    createCaster(game);
    clearMonsters(game);
    game.runGameRoutine([&] {
        struct Case { uint16_t power; int intervals; int mana; int remaining; bool flying; bool bypass; };
        const std::array cases = {
            Case{0, 2, 100, 100, true, false}, Case{1, 2, 100, 98, true, false},
            Case{2, 2, 100, 96, true, false}, Case{32768, 2, 70000, 4464, true, false},
            Case{65535, 65537, 100, 101, true, false}, // Low32 product is FFFFFFFF, not a saturated wide drain.
            Case{2, 2, 3, 0, false, false}, Case{2, 2, 4, 0, true, false},
            Case{1, 2, 100, 100, true, true},
        };
        for (const Case &c : cases) {
            SCOPED_TRACE(c.power);
            SCOPED_TRACE(c.intervals);
            pParty->last_regenerated = Time::fromHours(9);
            pParty->playing_time = pParty->last_regenerated + Duration::fromMinutes(5 * c.intervals);
            SpellBuff &fly = pParty->pPartyBuffs[PARTY_BUFF_FLY];
            fly = SpellBuff();
            fly.Apply(pParty->GetPlayingTime() + Duration::fromDays(1), MASTERY_MASTER, c.power, 0, 0);
            fly.isGM = c.bypass;
            pParty->pCharacters[0].mana = c.mana;
            pParty->bFlying = true;
            pParty->uFlags = static_cast<PartyFlag>(0x40) | PARTY_FLAG_LANDING;
            RegeneratePartyHealthMana();
            EXPECT_EQ(pParty->pCharacters[0].mana, c.remaining);
            EXPECT_EQ(static_cast<bool>(pParty->bFlying), c.flying);
            EXPECT_EQ(static_cast<bool>(pParty->uFlags & static_cast<PartyFlag>(0x40)), c.flying);
            EXPECT_TRUE(pParty->uFlags & PARTY_FLAG_LANDING);
        }
        pParty->bFlying = false;
    });
}

GAME_TEST(MM8SharedSpells1, FlyAndWaterWalkRetainFlagsAcrossAcceptedAndRefusedMasterRecasts) {
    createCaster(game);
    clearMonsters(game);
    for (SpellId spell : {SPELL_AIR_FLY, SPELL_WATER_WATER_WALK}) {
        const Skill skill = spell == SPELL_AIR_FLY ? SKILL_AIR : SKILL_WATER;
        const PartyBuff key = spell == SPELL_AIR_FLY ? PARTY_BUFF_FLY : PARTY_BUFF_WATER_WALK;
        for (bool refuse : {false, true}) {
            SCOPED_TRACE(std::to_underlying(spell));
            SCOPED_TRACE(refuse);
            Character &caster = pParty->pCharacters[0];
            caster.setSkillValue(skill, CombinedSkillValue(4, MASTERY_MASTER));
            caster.timeToRecovery = 0_ticks;
            caster.mana = 100;
            SpellBuff &buff = pParty->pPartyBuffs[key];
            buff = SpellBuff();
            const Time originalExpiry = pParty->GetPlayingTime() + (refuse ? Duration::fromDays(1) : Duration::fromMinutes(1));
            buff.Apply(originalExpiry, MASTERY_GRANDMASTER, 7, 0, 0);
            buff.isGM = true;
            castFromSpellbook(game, spell);
            EXPECT_TRUE(buff.isGM);
            if (refuse) {
                EXPECT_EQ(buff.expireTime, originalExpiry);
                EXPECT_EQ(buff.power, 7);
            } else {
                EXPECT_GT(buff.expireTime, originalExpiry);
                EXPECT_EQ(buff.power, spell == SPELL_AIR_FLY ? 1 : 0);
            }
        }
    }
}

GAME_TEST(MM8SharedSpells1, GrandmasterFlyNeedsManaForOrdinaryLiftInput) {
    createCaster(game);
    clearMonsters(game);
    pParty->pCharacters[0].setSkillValue(SKILL_AIR, CombinedSkillValue(4, MASTERY_GRANDMASTER));
    castFromSpellbook(game, SPELL_AIR_FLY);
    ASSERT_TRUE(pParty->FlyActive());
    EXPECT_EQ(pParty->pPartyBuffs[PARTY_BUFF_FLY].power, 0);
    EXPECT_FALSE(pParty->pPartyBuffs[PARTY_BUFF_FLY].isGM);
    pParty->pCharacters[0].mana = 0;
    game.pressKey(PlatformKey::KEY_PAGEUP);
    game.tick(5);
    game.releaseKey(PlatformKey::KEY_PAGEUP);
    game.tick();
    EXPECT_FALSE(pParty->bFlying);
    pParty->pCharacters[0].mana = 1;
    const float beforeLift = pParty->pos.z;
    game.pressKey(PlatformKey::KEY_PAGEUP);
    game.tick(10);
    game.releaseKey(PlatformKey::KEY_PAGEUP);
    game.tick();
    EXPECT_TRUE(pParty->bFlying);
    EXPECT_GT(pParty->pos.z, beforeLift);
}

static void nonAdjacentBuffParty() {
    const Character prototype = pParty->pCharacters[0];
    constexpr std::array<size_t, 5> members = {0, 49, 7, 12, 28};
    for (size_t roster : members)
        if (roster != 0)
            pParty->pCharacters.rosterAt(roster) = prototype; // Explicit fixture, not authored placement or a new recruit definition.
    pParty->pCharacters.setActiveRosterIds(members);
    pParty->setActiveCharacterIndex(0);
    GameUI_LoadPlayerPortraitsAndVoices();
}

GAME_TEST(MM8SharedSpells1, FifthCasterProducesRetainedPartyBuffSourcesThroughOrdinaryInput) {
    createCaster(game);
    clearMonsters(game);
    nonAdjacentBuffParty();
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_5);
    game.tick();
    ASSERT_EQ(pParty->activeCharacterIndex(), 4);
    struct Case { SpellId spell; Skill skill; PartyBuff key; };
    const std::array cases = {
        Case{SPELL_FIRE_IMMOLATION, SKILL_FIRE, PARTY_BUFF_IMMOLATION},
        Case{SPELL_AIR_FLY, SKILL_AIR, PARTY_BUFF_FLY},
        Case{SPELL_WATER_WATER_WALK, SKILL_WATER, PARTY_BUFF_WATER_WALK},
        Case{SPELL_DRAGON_FLIGHT, SKILL_DRAGON_ABILITY, PARTY_BUFF_FLY},
    };
    for (const Case &c : cases) {
        SCOPED_TRACE(std::to_underlying(c.spell));
        Character &caster = pParty->pCharacters[4];
        caster.classType = c.spell == SPELL_DRAGON_FLIGHT ? CLASS_MM8_DRAGON : CLASS_MM8_VAMPIRE;
        caster.setSkillValue(c.skill, CombinedSkillValue(4, MASTERY_MASTER));
        caster.setSpellKnown(c.spell, true);
        caster.mana = 100;
        caster.timeToRecovery = 0_ticks;
        pParty->pPartyBuffs[c.key].Reset();
        castFromSpellbook(game, c.spell, 4);
        ASSERT_TRUE(pParty->pPartyBuffs[c.key].Active());
        EXPECT_EQ(pParty->pPartyBuffs[c.key].caster, 28);
        EXPECT_EQ(mm8::resolvePartyBuffCaster(pParty->pCharacters, pParty->pPartyBuffs[c.key].caster), &pParty->pCharacters[4]);
    }
}

GAME_TEST(MM8SharedSpells1, InactiveRetainedCasterOwnsManaAndCanActAfterCompaction) {
    createCaster(game);
    clearMonsters(game);
    nonAdjacentBuffParty();
    constexpr std::array<size_t, 4> compacted = {0, 7, 12, 28};
    pParty->pCharacters.setActiveRosterIds(compacted); // Imported buff provenance may legitimately name inactive49.
    game.runGameRoutine([&] {
        Character &retained = pParty->pCharacters.rosterAt(49);
        const bool oldFix = engine->config->gameplay.FixWaterWalkManaDrain.value();
        engine->config->gameplay.FixWaterWalkManaDrain.setValue(false);
        for (PartyBuff key : {PARTY_BUFF_FLY, PARTY_BUFF_WATER_WALK}) {
            SCOPED_TRACE(std::to_underlying(key));
            pParty->pPartyBuffs[PARTY_BUFF_FLY].Reset();
            pParty->pPartyBuffs[PARTY_BUFF_WATER_WALK].Reset();
            pParty->last_regenerated = Time::fromHours(9);
            pParty->playing_time = pParty->last_regenerated + Duration::fromMinutes(10);
            SpellBuff &buff = pParty->pPartyBuffs[key];
            buff.Apply(pParty->GetPlayingTime() + Duration::fromDays(1), MASTERY_MASTER, 1, 0, 49);
            retained.mana = 17;
            pParty->pCharacters[1].mana = 91; // Roster7 now occupies the old caster's slot.
            pParty->bFlying = key == PARTY_BUFF_FLY;
            pParty->uFlags = key == PARTY_BUFF_WATER_WALK ? PARTY_FLAG_STANDING_ON_WATER : PartyFlags();
            RegeneratePartyHealthMana();
            EXPECT_EQ(retained.mana, 15);
            EXPECT_EQ(pParty->pCharacters[1].mana, 91);
            EXPECT_EQ(buff.caster, 49);
            EXPECT_TRUE(buff.Active());
            pParty->last_regenerated = pParty->GetPlayingTime();
            _494035_timed_effects__water_walking_damage__etc(0_ticks);
            EXPECT_TRUE(buff.Active());
            retained.conditions.set(CONDITION_UNCONSCIOUS, pParty->GetPlayingTime());
            _494035_timed_effects__water_walking_damage__etc(0_ticks);
            EXPECT_FALSE(buff.Active());
            if (key == PARTY_BUFF_FLY)
                EXPECT_FALSE(pParty->bFlying);
            retained.conditions.reset(CONDITION_UNCONSCIOUS);
        }
        engine->config->gameplay.FixWaterWalkManaDrain.setValue(oldFix);
        pParty->uFlags = {};
        pParty->bFlying = false;
    });
}

GAME_TEST(MM8SharedSpells1, ExternalMovementBuffsWithoutBypassResetWithoutIndexingAMember) {
    createCaster(game);
    clearMonsters(game);
    game.runGameRoutine([&] {
        const int mana = pParty->pCharacters[0].mana;
        for (bool bypass : {false, true}) {
            for (PartyBuff key : {PARTY_BUFF_FLY, PARTY_BUFF_WATER_WALK}) {
                SpellBuff &buff = pParty->pPartyBuffs[key];
                buff = SpellBuff();
                buff.Apply(pParty->GetPlayingTime() + Duration::fromDays(1), MASTERY_MASTER, 1, 0, -1);
                buff.isGM = bypass;
            }
            _494035_timed_effects__water_walking_damage__etc(0_ticks);
            EXPECT_EQ(pParty->FlyActive(), bypass);
            EXPECT_EQ(pParty->WaterWalkActive(), bypass);
            // Exercise the Outdoor path independently of the timed CanAct path.
            for (PartyBuff key : {PARTY_BUFF_FLY, PARTY_BUFF_WATER_WALK}) {
                SpellBuff &buff = pParty->pPartyBuffs[key];
                buff = SpellBuff();
                buff.Apply(pParty->GetPlayingTime() + Duration::fromDays(1), MASTERY_MASTER, 1, 0, -1);
                buff.isGM = bypass;
            }
            pPartyActionQueue->Add(PARTY_FlyUp);
            ODM_ProcessPartyActions();
            EXPECT_EQ(pParty->FlyActive(), bypass);
            EXPECT_EQ(pParty->WaterWalkActive(), bypass);
            EXPECT_EQ(pParty->pCharacters[0].mana, mana);
            EXPECT_EQ(pParty->pPartyBuffs[PARTY_BUFF_FLY].caster, -1);
        }
        pParty->pPartyBuffs[PARTY_BUFF_FLY].Reset();
        pParty->pPartyBuffs[PARTY_BUFF_WATER_WALK].Reset();
        pParty->bFlying = false;
    });
}

GAME_TEST(MM8SharedSpells1, ImmolationAttributesDamageToItsInactiveRetainedCaster) {
    createCaster(game);
    clearMonsters(game);
    nonAdjacentBuffParty();
    constexpr std::array<size_t, 4> compacted = {0, 7, 12, 28};
    pParty->pCharacters.setActiveRosterIds(compacted);
    const int target = game.spawnMonster(pParty->pos + Vec3f(100, 0, 0), MONSTER_LIZARDMAN_SOLDIER, SPAWN_DUMMY)->id;
    pActors[target].pos = pParty->pos + Vec3f(100, 0, 0);
    pActors[target].hp = 1000;
    game.runGameRoutine([&] {
        pParty->pPartyBuffs[PARTY_BUFF_IMMOLATION].Apply(pParty->GetPlayingTime() + Duration::fromDays(1), MASTERY_MASTER, 4, 0, 49);
        pParty->last_regenerated = Time::fromHours(9);
        pParty->playing_time = pParty->last_regenerated + Duration::fromMinutes(5);
        RegeneratePartyHealthMana();
        EXPECT_LT(pActors[target].hp, 1000);
        EXPECT_TRUE(std::ranges::any_of(pSpriteObjects, [](const SpriteObject &sprite) {
            return sprite.uSpellID == SPELL_FIRE_IMMOLATION && sprite.spell_caster_pid == Pid(OBJECT_Character, 49);
        }));
        EXPECT_EQ(pParty->pPartyBuffs[PARTY_BUFF_IMMOLATION].caster, 49);
    });
}

GAME_TEST(MM8SharedSpells1, InventoryTargetCancelUsesNativeExitAndReleasesTheQueuedSpell) {
    createCaster(game);
    if (current_screen_type == SCREEN_NPC_DIALOGUE) {
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
    }
    game.pressAndReleaseKey(PlatformKey::KEY_I);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_CHARACTERS);
    ASSERT_NE(pCharacterScreen_DetalizBtn, nullptr);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    pParty->pCharacters[0].setSkillValue(SKILL_WATER, CombinedSkillValue(1, MASTERY_EXPERT));
    castFromSpellbook(game, SPELL_WATER_RECHARGE_ITEM);
    ASSERT_NE(dynamic_cast<GUIWindow_Inventory_CastSpell *>(pGUIWindow_CastTargetedSpell.get()), nullptr);
    // Model address reuse: the closed record's stale pointer may now alias this live Cancel button.
    pCharacterScreen_DetalizBtn = pBtn_ExitCancel;
    game.tick();
    EXPECT_EQ(pBtn_ExitCancel->rect, Recti(371, 340, 75, 26));
    game.pressGuiButton("CastSpell_Cancel");
    game.tick(2);
    EXPECT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_FALSE(IsEnchantingInProgress);
}

GAME_TEST(MM8SharedSpells1, AcidBurstRealBookImpactUsesWaterResistanceOnlyWithGrayFaceFixEnabled) {
    EXPECT_EQ(pSpellStats->pInfos[SPELL_WATER_ACID_BURST].damageType,
        engine->config->gameplay.FixMM8AcidBurst.value() ? DAMAGE_WATER : DAMAGE_PHYSICAL); // Actual startup binding.
    const bool initial = engine->config->gameplay.FixMM8AcidBurst.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8AcidBurst.setValue(initial));
    ScopedRollback<SpellStats> restoreStats(pSpellStats, *pSpellStats);
    ScopedRollback<decltype(pSpellDatas)> restoreFlags(&pSpellDatas, pSpellDatas);
    const Blob raw = engine->resources()->eventsData("spells.txt");
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game, CLASS_MM8_NECROMANCER));
    engine->config->debug.AllMagic.setValue(false);
    engine->config->debug.NoDamage.setValue(true);
    engine->config->debug.NoActors.setValue(true);
    // Declared empty-plane placement and target-resistance fixtures isolate impact from first-map cannon projectiles.
    game.teleportTo(pMapTable->GetMapInfo("pbp.odm"), Vec3f(13858, -19595, 1), 90);
    engine->config->debug.NoActors.setValue(false);
    auto &hero = pParty->pCharacters[0];
    hero.setSkillValue(SKILL_WATER, CombinedSkillValue(4, MASTERY_EXPERT));
    hero.setSpellKnown(SPELL_WATER_ACID_BURST);
    ASSERT_TRUE(hero.knowsSpell(SPELL_WATER_ACID_BURST));

    for (bool fixed : {true, false}) {
        engine->config->gameplay.FixMM8AcidBurst.setValue(fixed);
        game.runGameRoutine([&] {
            SpellStats parsed;
            parsed.Initialize(raw, GameTitle::MM8, engine->config->gameplay.FixMM8AcidBurst.value());
            *pSpellStats = std::move(parsed); // Reapply the real raw table through startup's option, never forge damageType.
        });
        for (bool waterImmune : {true, false}) {
            SCOPED_TRACE(fixed);
            SCOPED_TRACE(waterImmune);
            for (Actor &actor : pActors)
                actor.aiState = Removed;
            for (int frame = 0; frame < 600 && hero.timeToRecovery > 0_ticks; ++frame)
                game.tick();
            ASSERT_EQ(hero.timeToRecovery, 0_ticks);
            hero.mana = 100; // Independent learned-cast funds fixture for each resistance control.
            const Vec3f forward(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
            Actor *target = game.spawnMonster(pParty->pos + forward * 300, MONSTER_LIZARDMAN_SOLDIER, SPAWN_DUMMY);
            ASSERT_NE(target, nullptr);
            const int actorId = target->id;
            target->hp = 1000;
            target->monsterInfo.resWater = waterImmune ? 200 : 0;
            target->monsterInfo.resPhysical = waterImmune ? 0 : 200;
            const Pid caster = mm8::worldCharacterSource(pParty->pCharacters, 0);
            auto flight = tapes.custom([actorId, caster] {
                return std::ranges::any_of(pSpriteObjects, [actorId, caster](const SpriteObject &sprite) {
                    return sprite.uObjectDescID != 0 && sprite.spriteId == SPRITE_SPELL_WATER_ACID_BURST &&
                        sprite.spell_caster_pid == caster && sprite.spell_target_pid == Pid::actor(actorId);
                });
            });
            auto impact = tapes.custom([actorId, caster] {
                return std::ranges::any_of(pSpriteObjects, [actorId, caster](const SpriteObject &sprite) {
                    return sprite.uObjectDescID != 0 && sprite.spriteId == SPRITE_SPELL_WATER_ACID_BURST_IMPACT &&
                        sprite.spell_caster_pid == caster && sprite.spell_target_pid == Pid::actor(actorId) &&
                        (sprite.vPosition - pActors[actorId].pos).length() < pActors[actorId].radius + 128;
                });
            });
            auto hp = actorTapes.hp(actorId);
            auto recovering = charTapes.isRecovering(0);
            test.startTaping();
            game.tick();
            game.castSpell(0, SPELL_WATER_ACID_BURST); // Ordinary spellbook selection and confirmation.
            game.tick();
            ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
            game.pointMouseAtActor(actorId);
            ASSERT_EQ(engine->PickMouseForTargeting().pid, Pid::actor(actorId));
            game.pressAndReleaseButton(BUTTON_LEFT);
            for (int frame = 0; frame < 120 && !impact.contains(true); ++frame)
                game.tick();
            EXPECT_CONTAINS(flight, true);
            ASSERT_TRUE(impact.contains(true)); // Even the zero-damage branch must reach the selected actor's impact.
            EXPECT_CONTAINS(recovering, true);
            EXPECT_EQ(hero.mana, 100 - pSpellDatas[SPELL_WATER_ACID_BURST].mana_per_skill[MASTERY_EXPERT]);
            const bool immune = fixed == waterImmune;
            if (immune)
                EXPECT_EQ(hp, tape(1000));
            else
                EXPECT_LT(hp.back(), 1000);
            EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
            test.stopTaping();
        }
    }
}


namespace fire_air_buff_test {
struct Row {
    SpellId spell;
    Skill skill;
    PartyBuff key;
    int minimum;
};
constexpr std::array rows = {
    Row{SPELL_FIRE_TORCH_LIGHT, SKILL_FIRE, PARTY_BUFF_TORCHLIGHT, 1},
    Row{SPELL_FIRE_HASTE, SKILL_FIRE, PARTY_BUFF_HASTE, 2},
    Row{SPELL_FIRE_IMMOLATION, SKILL_FIRE, PARTY_BUFF_IMMOLATION, 3},
    Row{SPELL_AIR_WIZARD_EYE, SKILL_AIR, PARTY_BUFF_WIZARD_EYE, 1},
    Row{SPELL_AIR_FEATHER_FALL, SKILL_AIR, PARTY_BUFF_FEATHER_FALL, 1},
    Row{SPELL_AIR_SHIELD, SKILL_AIR, PARTY_BUFF_SHIELD, 2},
    Row{SPELL_AIR_INVISIBILITY, SKILL_AIR, PARTY_BUFF_INVISIBILITY, 3},
    Row{SPELL_FIRE_PROTECTION_FROM_FIRE, SKILL_FIRE, PARTY_BUFF_RESIST_FIRE, 4},
    Row{SPELL_AIR_PROTECTION_FROM_AIR, SKILL_AIR, PARTY_BUFF_RESIST_AIR, 4},
    Row{SPELL_WATER_PROTECTION_FROM_WATER, SKILL_WATER, PARTY_BUFF_RESIST_WATER, 4},
    Row{SPELL_EARTH_PROTECTION_FROM_EARTH, SKILL_EARTH, PARTY_BUFF_RESIST_EARTH, 4},
    Row{SPELL_MIND_PROTECTION_FROM_MIND, SKILL_MIND, PARTY_BUFF_RESIST_MIND, 4}
};
using Fields = std::tuple<Time, int, Mastery, int, int, bool>;
Fields fields(PartyBuff key) {
    const auto &buff = pParty->pPartyBuffs[key];
    return {buff.expireTime, buff.power, buff.skillMastery, buff.overlayId, buff.caster, buff.isGM};
}
Duration duration(PartyBuff key, int rank, Mastery mastery) {
    // Independent original branch formulas are retained in the private native reference before this matrix.
    switch (key) {
    case PARTY_BUFF_HASTE:
        return Duration::fromMinutes(60 + rank * (mastery == MASTERY_EXPERT ? 1 : mastery == MASTERY_MASTER ? 3 : 4));
    case PARTY_BUFF_IMMOLATION:
        return Duration::fromMinutes(rank * (mastery == MASTERY_GRANDMASTER ? 10 : 1));
    case PARTY_BUFF_FEATHER_FALL:
        return mastery >= MASTERY_MASTER ? Duration::fromHours(rank) :
            Duration::fromMinutes(rank * (mastery == MASTERY_NOVICE ? 5 : 10));
    case PARTY_BUFF_SHIELD:
        return mastery == MASTERY_GRANDMASTER ? Duration::fromHours(rank + 1) :
            Duration::fromMinutes(60 + rank * (mastery == MASTERY_EXPERT ? 5 : 15));
    case PARTY_BUFF_INVISIBILITY:
        return mastery == MASTERY_GRANDMASTER ? Duration::fromHours(rank) : Duration::fromMinutes(10 * rank);
    default:
        return Duration::fromHours(rank);
    }
}
void ready(EngineController &game, const Row &row, int rank, Mastery mastery, bool clear = true) {
    game.goToGame();
    for (auto &actor : pActors)
        actor.aiState = Removed;
    for (auto &sprite : pSpriteObjects)
        sprite.uObjectDescID = 0;
    if (clear)
        pParty->pPartyBuffs.fill(SpellBuff{});
    auto &hero = pParty->pCharacters[0];
    hero.conditions.resetAll();
    hero.pCharacterBuffs.fill(SpellBuff{});
    hero.mm8CharacterBuffs.fill(SpellBuff{});
    for (int native = 0; native < mm8::kClassCount; ++native) {
        if (mm8::masteryTrainingRules().caps[native][*mm8::nativeSkill(row.skill)] >= std::to_underlying(mastery)) {
            hero.classType = *mm8::engineClass(native);
            hero.mm8ClassForm.reset();
            break;
        }
    }
    ASSERT_GE(hero.maxSkillMastery(row.skill), mastery);
    hero.setSkillValue(row.skill, CombinedSkillValue(rank, mastery));
    hero.setSpellKnown(row.spell); // Explicit legal learned source, the existing111 catalogue owns actual learning.
    hero.timeToRecovery = 0_ticks;
    hero.health = hero.GetMaxHealth();
    hero.mana = 10000; // Independent funded source, never a restoration or progression outcome.
    pParty->setActiveCharacterIndex(0);
    game.tick();
}
void cast(EngineController &game, SpellId spell) {
    const auto owned = ore_test::ownedItems(*pParty);
    const auto gold = pParty->GetGold();
    const auto skill = pParty->pCharacters[0].getSkillValue(skillForSpell(spell));
    const int mana = pParty->pCharacters[0].mana;
    const int fee = pSpellDatas[spell].mana_per_skill[skill.mastery()];
    game.castSpell(0, spell); // Real spellbook button, school, selection and confirmation.
    game.tick(2);
    EXPECT_EQ(pParty->pCharacters[0].mana, mana - fee);
    EXPECT_EQ(pParty->pCharacters[0].getSkillValue(skillForSpell(spell)), skill);
    EXPECT_TRUE(pParty->pCharacters[0].knowsSpell(spell));
    EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
    EXPECT_EQ(pParty->GetGold(), gold);
    ASSERT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
}
void wait(EngineController &game, Time deadline) {
    ASSERT_GT(pParty->pCharacters[0].health, 0);
    const bool noActors = engine->config->debug.NoActors.value();
    MM_AT_SCOPE_EXIT(engine->config->debug.NoActors.setValue(noActors));
    engine->config->debug.NoActors.setValue(true); // Declared encounter suppression during the ordinary wait.
    game.goToGame();
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_REST);
    for (int hour = 0; hour < 10 && pParty->GetPlayingTime() <= deadline; ++hour) {
        game.pressGuiButton("Rest_Wait1Hour");
        game.tick();
        for (int frame = 0; frame < 200 && remainingRestTime; ++frame)
            game.tick();
        ASSERT_EQ(remainingRestTime, 0_ticks) << "hp=" << pParty->pCharacters[0].health << " dt=" << gameTimer->dt().ticks()
            << " rest=" << std::to_underlying(currentRestType) << " screen=" << std::to_underlying(current_screen_type);
    }
    ASSERT_GT(pParty->GetPlayingTime(), deadline);
    game.goToGame();
    game.tick(2);
}
void landing(EngineController &game, bool protectedFall) {
    game.goToGame();
    auto &hero = pParty->pCharacters[0];
    hero.timeToRecovery = 0_ticks;
    hero.health = hero.GetMaxHealth();
    bool water = false;
    int face = -1;
    const float ground = ODM_GetFloorLevel(pParty->pos, &water, &face);
    ASSERT_FALSE(water);
    const int health = hero.health;
    const auto owned = ore_test::ownedItems(*pParty);
    // Only fall-start geometry is supplied. Runtime gravity, collision and damage publish the actual landing.
    pParty->pos.z = ground + 1800;
    pParty->uFallStartZ = ground + 1800;
    pParty->velocity = {0, 0, -600};
    pParty->bFlying = false;
    pParty->uFlags &= ~(PARTY_FLAG_LANDING | PARTY_FLAG_JUMPING);
    for (int frame = 0; frame < 400 && (frame < 3 || pParty->pos.z > ground + 1); ++frame)
        game.tick();
    ASSERT_LE(pParty->pos.z, ground + 1);
    if (protectedFall)
        EXPECT_EQ(hero.health, health);
    else
        EXPECT_LT(hero.health, health);
    const int landed = hero.health;
    game.tick(3);
    EXPECT_EQ(hero.health, landed);
    EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
}
} // namespace fire_air_buff_test

GAME_TEST(MM8FireAirBuffConsumers, LegalMasteryPayloadsAndPhysicalExpiryConsequencesShareOneInitializedGame) {
    // Legal masteries set the expected buff payloads, and expiry ends their effects on play.
    namespace fa = fire_air_buff_test;
    ASSERT_NO_FATAL_FAILURE(effect_test::create(game, true));
    game.teleportTo(pMapTable->GetMapInfo("out01.odm"), {13858, -19595, 1}, 0);
    engine->config->debug.NoActors.setValue(false);
    auto &hero = pParty->pCharacters[0];
    hero._stats.fill(100);
    hero._statBonuses.fill(0);
    hero.inventory.clear();
    int payloads = 0;
    int refused = 0;
    int replaced = 0;
    for (const auto &row : fa::rows) {
        for (int level = row.minimum; level <= 4; ++level) {
            const auto mastery = static_cast<Mastery>(level);
            SCOPED_TRACE(fmt::format("native spell{} mastery{}", std::to_underlying(row.spell), level));
            ASSERT_NO_FATAL_FAILURE(fa::ready(game, row, 7, mastery));
            const Time start = pParty->GetPlayingTime();
            ASSERT_NO_FATAL_FAILURE(fa::cast(game, row.spell));
            const auto &buff = pParty->pPartyBuffs[row.key];
            ASSERT_TRUE(buff.Active());
            int power = row.key == PARTY_BUFF_TORCHLIGHT ? std::min(level + 1, 4) :
                row.key == PARTY_BUFF_WIZARD_EYE || row.key == PARTY_BUFF_FEATHER_FALL ? 1 :
                row.key == PARTY_BUFF_IMMOLATION ? 7 : row.key == PARTY_BUFF_INVISIBILITY ? 7 * level :
                row.minimum == 4 ? 28 : 0;
            EXPECT_EQ(buff.power, power);
            EXPECT_EQ(buff.skillMastery, mastery);
            EXPECT_GE(buff.expireTime, start + fa::duration(row.key, 7, mastery));
            EXPECT_LE(buff.expireTime, pParty->GetPlayingTime() + fa::duration(row.key, 7, mastery));
            const bool powerMetadata = row.key == PARTY_BUFF_WIZARD_EYE || row.key == PARTY_BUFF_FEATHER_FALL;
            EXPECT_EQ(buff.overlayId, row.key == PARTY_BUFF_IMMOLATION || powerMetadata ? 0 : 1);
            EXPECT_EQ(buff.caster, row.key == PARTY_BUFF_IMMOLATION ? 0 : -1);
            EXPECT_FALSE(buff.isGM);
            if (row.key == PARTY_BUFF_WIZARD_EYE) {
                EXPECT_TRUE(pParty->wizardEyeActive());
                EXPECT_EQ(pParty->wizardEyeSkillLevel(), mastery);
            }
            if (row.minimum == 4) {
                const Attribute resistance = row.skill == SKILL_FIRE ? ATTRIBUTE_RESIST_FIRE : row.skill == SKILL_AIR ? ATTRIBUTE_RESIST_AIR :
                    row.skill == SKILL_WATER ? ATTRIBUTE_RESIST_WATER : row.skill == SKILL_EARTH ? ATTRIBUTE_RESIST_EARTH : ATTRIBUTE_RESIST_MIND;
                EXPECT_EQ(hero.GetActualResistance(resistance), hero.GetBaseResistance(resistance) + 28);
            }
            ++payloads;
        }
        if (row.minimum != 4) {
            const auto before = fa::fields(row.key);
            ASSERT_NO_FATAL_FAILURE(fa::ready(game, row, 1, static_cast<Mastery>(row.minimum), false));
            ASSERT_NO_FATAL_FAILURE(fa::cast(game, row.spell));
            if (row.key == PARTY_BUFF_INVISIBILITY) {
                // Ordinary casting first breaks Invisibility, so its own paid recast publishes a shorter new effect.
                EXPECT_NE(fa::fields(row.key), before);
                EXPECT_EQ(pParty->pPartyBuffs[row.key].power, 3);
                EXPECT_EQ(pParty->pPartyBuffs[row.key].skillMastery, MASTERY_MASTER);
                ++replaced;
            } else {
                EXPECT_EQ(fa::fields(row.key), before); // Original Apply preserves every field on a shorter expiry refusal.
                ++refused;
            }
        }
    }
    EXPECT_EQ(payloads, 27);
    EXPECT_EQ(refused, 6);
    EXPECT_EQ(replaced, 1);

    {
        SCOPED_TRACE("Haste actual attack and expiry");
        const auto &haste = fa::rows[1];
        ASSERT_NO_FATAL_FAILURE(fa::ready(game, haste, 1, MASTERY_EXPERT));
        const Duration ordinary = hero.GetAttackRecoveryTime(false);
        ASSERT_NO_FATAL_FAILURE(fa::cast(game, haste.spell));
        EXPECT_EQ(hero.GetAttackRecoveryTime(false), ordinary - 25_ticks);
        hero.timeToRecovery = 0_ticks; // Independent ready action after the paid cast, not a recovery progression claim.
        auto recovery = charTapes.custom(0, [](const Character &body) { return body.timeToRecovery; });
        test.startTaping();
        game.tick();
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick(2);
        test.stopTaping();
        const Duration charged = (ordinary - 25_ticks) * debug_combat_recovery_mul * flt_debugrecmod3;
        EXPECT_LE(recovery.max(), charged);
        EXPECT_GE(recovery.max(), charged - gameTimer->dt() * 4);
        ASSERT_NO_FATAL_FAILURE(fa::wait(game, pParty->pPartyBuffs[PARTY_BUFF_HASTE].expireTime));
        EXPECT_FALSE(pParty->pPartyBuffs[PARTY_BUFF_HASTE].Active());
        for (const auto &body : pParty->pCharacters)
            EXPECT_TRUE(body.conditions.has(CONDITION_WEAK));
    }

    {
        SCOPED_TRACE("Feather actual landings");
        const auto &feather = fa::rows[4];
        ASSERT_NO_FATAL_FAILURE(fa::ready(game, feather, 1, MASTERY_NOVICE));
        ASSERT_NO_FATAL_FAILURE(fa::cast(game, feather.spell));
        engine->config->debug.NoDamage.setValue(false);
        ASSERT_NO_FATAL_FAILURE(fa::landing(game, true));
        ASSERT_NO_FATAL_FAILURE(fa::wait(game, pParty->pPartyBuffs[PARTY_BUFF_FEATHER_FALL].expireTime));
        EXPECT_FALSE(pParty->FeatherFallActive());
        ASSERT_NO_FATAL_FAILURE(fa::landing(game, false));
        engine->config->debug.NoDamage.setValue(true);
    }

    {
        SCOPED_TRACE("Invisibility attack break and expiry");
        const auto &invisible = fa::rows[6];
        ASSERT_NO_FATAL_FAILURE(fa::ready(game, invisible, 1, MASTERY_MASTER));
        ASSERT_NO_FATAL_FAILURE(fa::cast(game, invisible.spell));
        ASSERT_TRUE(pParty->pPartyBuffs[PARTY_BUFF_INVISIBILITY].Active());
        hero.timeToRecovery = 0_ticks;
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick(2);
        EXPECT_FALSE(pParty->pPartyBuffs[PARTY_BUFF_INVISIBILITY].Active());
        ASSERT_NO_FATAL_FAILURE(fa::ready(game, invisible, 1, MASTERY_MASTER));
        ASSERT_NO_FATAL_FAILURE(fa::cast(game, invisible.spell));
        ASSERT_NO_FATAL_FAILURE(fa::wait(game, pParty->pPartyBuffs[PARTY_BUFF_INVISIBILITY].expireTime));
        EXPECT_FALSE(pParty->pPartyBuffs[PARTY_BUFF_INVISIBILITY].Active());
    }

    {
        SCOPED_TRACE("Shield halves arrows until expiry");
        const auto &shield = fa::rows[5];
        ASSERT_NO_FATAL_FAILURE(fa::ready(game, shield, 1, MASTERY_EXPERT));
        auto shieldActive = tapes.custom([] { return pParty->pPartyBuffs[PARTY_BUFF_SHIELD].Active(); });
        test.startTaping();
        game.tick();
        ASSERT_NO_FATAL_FAILURE(fa::cast(game, shield.spell));
        ASSERT_TRUE(pParty->pPartyBuffs[PARTY_BUFF_SHIELD].Active());
        hero.uLevel = 200; // Declared survival reserve for an actual255 arrow, no earned training credit.
        hero.health = hero.GetMaxHealth();
        ASSERT_GT(hero.health, 255);
        ASSERT_NO_FATAL_FAILURE(missile_data_test::arrow(game, 127));
        ASSERT_NO_FATAL_FAILURE(fa::wait(game, pParty->pPartyBuffs[PARTY_BUFF_SHIELD].expireTime));
        hero.health = hero.GetMaxHealth();
        ASSERT_NO_FATAL_FAILURE(missile_data_test::arrow(game, 255));
        test.stopTaping();
        EXPECT_EQ(shieldActive, tape(false, true, false));
    }

    {
        SCOPED_TRACE("Ordinary waited Immolation near and far");
        const auto &immolation = fa::rows[2];
        ASSERT_NO_FATAL_FAILURE(fa::ready(game, immolation, 10, MASTERY_MASTER));
        ASSERT_NO_FATAL_FAILURE(fa::cast(game, immolation.spell));
        std::array<int, 2> actors;
        for (int index = 0; index < 2; ++index) {
            const auto actor = game.spawnMonster(pParty->pos + Vec3f(index ? 500 : 100, 0, 0), MONSTER_LIZARDMAN_SOLDIER, SPAWN_DUMMY | SPAWN_FRIENDLY);
            actors[index] = actor->id;
            actor->hp = actor->monsterInfo.hp = 10000;
            actor->monsterInfo.resFire = 0;
        }
        // Friendly native placement admits an ordinary wait without inventing an encounter-free campaign outcome.
        game.tick();
        ASSERT_FALSE(pParty->GetRedOrYellowAlert());
        const auto owned = ore_test::ownedItems(*pParty);
        const auto gold = pParty->GetGold();
        const Time before = pParty->GetPlayingTime();
        game.pressAndReleaseKey(PlatformKey::KEY_R);
        game.tick(2);
        ASSERT_EQ(current_screen_type, SCREEN_REST);
        game.pressGuiButton("Rest_Wait5Minutes");
        game.tick();
        for (int frame = 0; frame < 200 && remainingRestTime; ++frame)
            game.tick();
        ASSERT_EQ(remainingRestTime, 0_ticks);
        game.goToGame();
        game.tick(2);
        EXPECT_GE(pParty->GetPlayingTime(), before + Duration::fromMinutes(5));
        EXPECT_LT(pActors[actors[0]].hp, 10000);
        EXPECT_EQ(pActors[actors[1]].hp, 10000);
        EXPECT_EQ(pParty->pPartyBuffs[PARTY_BUFF_IMMOLATION].caster, 0);
        EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
        EXPECT_EQ(pParty->GetGold(), gold);
        for (int id : actors)
            pActors[id].aiState = Removed;
        ASSERT_NO_FATAL_FAILURE(fa::wait(game, pParty->pPartyBuffs[PARTY_BUFF_IMMOLATION].expireTime));
        EXPECT_FALSE(pParty->ImmolationActive());
    }
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_legal_buff_payload_rows", payloads);
    testing::Test::RecordProperty("actual_shorter_paid_refusals", refused);
    testing::Test::RecordProperty("actual_invisibility_break_then_paid_recast", replaced);
    testing::Test::RecordProperty("actual_shared_grandmaster_resistance_endpoints", 5);
    testing::Test::RecordProperty("actual_party_shield_native_negative_arrows", 2);
    testing::Test::RecordProperty("actual_cast_feather_landings", 2);
    testing::Test::RecordProperty("ordinary_waited_immolation_near_far", 2);
}


namespace fire_air_offensive_test {
void point(EngineController &game, int actor) {
    try {
        game.pointMouseAtActor(actor);
        return;
    } catch (const Exception &) {
        // Reuse the accepted catalogue's physical-pixel search, never a supplied target PID or collision.
    }
    const auto viewport = std::ranges::find(pPrimaryWindow->vButtons, "Game_Viewport", &GUIButton::id);
    ASSERT_NE(viewport, pPrimaryWindow->vButtons.end());
    const Recti rect = (*viewport)->rect;
    for (int y = rect.y + rect.h - 3; y >= rect.y; y -= 4) {
        for (int x = rect.x + 2; x < rect.x + rect.w; x += 4) {
            if (engine->PickMouse(engine->config->gameplay.RangedAttackDepth.value(), x, y,
                &vis_anything_filter, &vis_face_filter).pid != Pid::actor(actor))
                continue;
            game.moveMouse({x, y});
            game.tick();
            if (engine->PickMouseForTargeting().pid == Pid::actor(actor))
                return;
        }
    }
    throw Exception("Native offensive fixture has no actual pickable pixel for actor {}", actor);
}
void prepare(EngineController &game, SpellId spell, Mastery mastery) {
    fire_air_buff_test::Row row{spell, skillForSpell(spell), PARTY_BUFF_TORCHLIGHT, 1};
    ASSERT_NO_FATAL_FAILURE(fire_air_buff_test::ready(game, row, 7, mastery));
    pSpriteObjects.clear(); // Independent scene reset only, after the preceding source/impact assertions.
    attackList.clear();
    engine->config->debug.NoDamage.setValue(true); // Outgoing source, collision and monster damage remain real.
    engine->config->debug.NoActors.setValue(false);
    game.tick(2);
}
int target(EngineController &game, Vec3f position, bool immune = false) {
    Actor *actor = game.spawnMonster(position, MONSTER_LIZARDMAN_SOLDIER, SPAWN_DUMMY);
    if (!actor)
        throw Exception("Missing native offensive spell geometry target");
    actor->hp = actor->monsterInfo.hp = 10000;
    actor->monsterInfo.resFire = immune ? 200 : 0;
    actor->monsterInfo.resAir = immune ? 200 : 0;
    actor->buffs[ACTOR_BUFF_PARALYZED].Apply(pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_MASTER, 1, 0, -1);
    const int id = actor->id;
    game.tick(2); // Settle the native floor and publish billboards before source-center or picking observations.
    return id;
}
std::vector<SpriteObject> sources(SpellId spell) {
    std::vector<SpriteObject> result;
    for (const auto &sprite : pSpriteObjects)
        if (sprite.uObjectDescID && sprite.uSpellID == spell && sprite.spell_caster_pid == Pid::character(0))
            result.push_back(sprite);
    return result;
}
void commit(EngineController &game, SpellId spell, int actor = -1, bool accepted = true) {
    auto &hero = pParty->pCharacters[0];
    hero.timeToRecovery = 0_ticks; // Explicit readiness, not a recovery progression outcome.
    const auto skill = hero.getSkillValue(skillForSpell(spell));
    const auto owned = ore_test::ownedItems(*pParty);
    const auto gold = pParty->GetGold();
    const int mana = hero.mana;
    game.goToGame();
    if (actor >= 0)
        game.tick(2); // Publish the supplied native actor before ordinary picking and closest-target admission.
    game.castSpell(0, spell); // Real book input, including the ordinary actor confirmation where required.
    game.tick();
    if (pGUIWindow_CastTargetedSpell) {
        ASSERT_GE(actor, 0);
        ASSERT_NO_FATAL_FAILURE(point(game, actor));
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick(2);
    }
    game.tick(2);
    ASSERT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
    EXPECT_EQ(hero.mana, mana - (accepted ? pSpellDatas[spell].mana_per_skill[skill.mastery()] : 0));
    EXPECT_EQ(hero.getSkillValue(skillForSpell(spell)), skill);
    EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
    EXPECT_EQ(pParty->GetGold(), gold);
}
void metadata(const SpriteObject &sprite, SpellId spell, Mastery mastery) {
    EXPECT_EQ(sprite.uSpellID, spell);
    EXPECT_EQ(sprite.spell_caster_pid, Pid::character(0));
    EXPECT_EQ(sprite.spell_level, 7);
    EXPECT_EQ(sprite.spell_skill, mastery);
    EXPECT_EQ(sprite.containing_item.itemId, ITEM_NULL);
}
std::array<int, 4> collateral(EngineController &game, float far = 3000) {
    const Vec3f center = pParty->pos + Vec3f(1200, 0, 0);
    return {target(game, center), target(game, center + Vec3f(0, 300, 0)),
        target(game, center + Vec3f(0, far, 0)), target(game, center + Vec3f(0, -300, 0), true)};
}
void damage(const std::array<int, 4> &actors) {
    EXPECT_LT(pActors[actors[0]].hp, 10000);
    EXPECT_LT(pActors[actors[1]].hp, 10000);
    EXPECT_EQ(pActors[actors[2]].hp, 10000);
    EXPECT_EQ(pActors[actors[3]].hp, 10000);
}
} // namespace fire_air_offensive_test

GAME_TEST(MM8FireAirOffensiveConsumers, NativeSpraysMinesAndVisibleAreaContactsShareOneInitializedGame) {
    namespace fo = fire_air_offensive_test;
    ASSERT_NO_FATAL_FAILURE(effect_test::create(game, true));
    game.teleportTo(pMapTable->GetMapInfo("out01.odm"), {13858, -19595, 1}, 0);
    auto &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    hero._stats.fill(100);
    hero._statBonuses.fill(0);
    const int originalRadius = engine->config->gameplay.AoeDamageDistance.value();
    const int originalDepth = engine->config->gameplay.MassSpellDepth.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.AoeDamageDistance.setValue(originalRadius));
    MM_AT_SCOPE_EXIT(engine->config->gameplay.MassSpellDepth.setValue(originalDepth));
    engine->config->gameplay.AoeDamageDistance.setValue(512); // Original native shared impact radius.
    engine->config->gameplay.MassSpellDepth.setValue(4096); // Original visible-area depth, no capacity policy change.
    int sprays = 0, mines = 0, contacts = 0, refusals = 0, areas = 0;
    for (int level = 1; level <= 4; ++level) {
        const auto mastery = static_cast<Mastery>(level);
        SCOPED_TRACE(fmt::format("Sparks native mastery{}", level));
        ASSERT_NO_FATAL_FAILURE(fo::prepare(game, SPELL_AIR_SPARKS, mastery));
        ASSERT_NO_FATAL_FAILURE(fo::commit(game, SPELL_AIR_SPARKS));
        const auto packets = fo::sources(SPELL_AIR_SPARKS);
        ASSERT_EQ(packets.size(), 1 + 2 * level);
        for (const auto &sprite : packets) {
            ASSERT_NO_FATAL_FAILURE(fo::metadata(sprite, SPELL_AIR_SPARKS, mastery));
            ASSERT_GT(sprite.vVelocity.xy().length(), 0);
            const Vec3f facing = Vec3f::fromPolar(1, sprite.uFacing, 0);
            const Vec2f direction = sprite.vVelocity.xy() / sprite.vVelocity.xy().length();
            // Native428BEB writes the same spread yaw into facing and the actual launch argument.
            EXPECT_GT(direction.x * facing.x + direction.y * facing.y, 0.9999f);
            const Vec2f displacement = (sprite.vPosition - sprite.initialPosition).xy();
            // Horizontal flight cancels in this normal projection, leaving the native24-unit per-ray muzzle offset.
            EXPECT_NEAR(direction.x * displacement.y - direction.y * displacement.x, 24.0f, 1.0f);
        }
        const Vec2f first = packets.front().vVelocity.xy() / packets.front().vVelocity.xy().length();
        const Vec2f last = packets.back().vVelocity.xy() / packets.back().vVelocity.xy().length();
        const float angle = std::acos(std::clamp(first.x * last.x + first.y * last.y, -1.0f, 1.0f));
        EXPECT_GT(angle, 0.9f);
        EXPECT_LT(angle, 1.1f); // Native sixty-degree fan with integer division at each mastery.
        ++sprays;
    }
    for (int level = 2; level <= 4; ++level) {
        const auto mastery = static_cast<Mastery>(level);
        SCOPED_TRACE(fmt::format("Fire Spike legal native capacity mastery{}", level));
        ASSERT_NO_FATAL_FAILURE(fo::prepare(game, SPELL_FIRE_FIRE_SPIKE, mastery));
        const int capacity = 2 * level + 2; // Original base5/7/9 refuses only when the old count is already greater.
        for (int source = 1; source <= capacity; ++source) {
            ASSERT_NO_FATAL_FAILURE(fo::commit(game, SPELL_FIRE_FIRE_SPIKE));
            const auto packets = fo::sources(SPELL_FIRE_FIRE_SPIKE);
            ASSERT_EQ(packets.size(), source);
            for (const auto &packet : packets)
                ASSERT_NO_FATAL_FAILURE(fo::metadata(packet, SPELL_FIRE_FIRE_SPIKE, mastery));
        }
        ASSERT_NO_FATAL_FAILURE(fo::commit(game, SPELL_FIRE_FIRE_SPIKE, -1, false));
        EXPECT_EQ(fo::sources(SPELL_FIRE_FIRE_SPIKE).size(), capacity);
        ++mines;
    }
    for (SpellId spell : {SPELL_AIR_SPARKS, SPELL_FIRE_FIRE_SPIKE}) {
        for (bool immune : {false, true}) {
            SCOPED_TRACE(fmt::format("Actual spray/mine spell{} immune{}", std::to_underlying(spell), immune));
            const auto mastery = spell == SPELL_AIR_SPARKS ? MASTERY_NOVICE : MASTERY_EXPERT;
            ASSERT_NO_FATAL_FAILURE(fo::prepare(game, spell, mastery));
            const int actor = fo::target(game, pParty->pos + Vec3f(spell == SPELL_AIR_SPARKS ? 600 : 250, 0, 0), immune);
            auto objects = tapes.sprites();
            test.startTaping();
            ASSERT_NO_FATAL_FAILURE(fo::commit(game, spell, actor));
            game.tick(250); // Ordinary flight, bounce/mine collision and receiving, never an injected impact.
            test.stopTaping();
            EXPECT_CONTAINS(objects.flatten(), spell == SPELL_AIR_SPARKS ? SPRITE_SPELL_AIR_SPARKS_POP : SPRITE_SPELL_FIRE_FIRE_SPIKE_IMPACT);
            if (immune)
                EXPECT_EQ(pActors[actor].hp, 10000);
            else
                EXPECT_LT(pActors[actor].hp, 10000);
            ++contacts;
        }
    }
    for (Mastery mastery : {MASTERY_EXPERT, MASTERY_MASTER, MASTERY_GRANDMASTER}) {
        SCOPED_TRACE(fmt::format("Fireball collateral mastery{}", std::to_underlying(mastery)));
        ASSERT_NO_FATAL_FAILURE(fo::prepare(game, SPELL_FIRE_FIREBALL, mastery));
        const auto actors = fo::collateral(game, 850);
        auto objects = tapes.sprites();
        test.startTaping();
        ASSERT_NO_FATAL_FAILURE(fo::commit(game, SPELL_FIRE_FIREBALL, actors[0]));
        game.tick(150);
        test.stopTaping();
        EXPECT_CONTAINS(objects.flatten(), SPRITE_SPELL_FIRE_FIREBALL);
        EXPECT_CONTAINS(objects.flatten(), SPRITE_SPELL_FIRE_FIREBALL_IMPACT);
        ASSERT_NO_FATAL_FAILURE(fo::damage(actors));
        ++areas;
    }
    for (Mastery mastery : {MASTERY_MASTER, MASTERY_GRANDMASTER}) {
        ASSERT_NO_FATAL_FAILURE(fo::prepare(game, SPELL_FIRE_INFERNO, mastery));
        ASSERT_NO_FATAL_FAILURE(fo::commit(game, SPELL_FIRE_INFERNO, -1, false));
        EXPECT_TRUE(fo::sources(SPELL_FIRE_INFERNO).empty());
        EXPECT_EQ(hero.timeToRecovery, 0_ticks);
        ++refusals;
    }
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 501, pMapTable->GetMapInfo("d05.blv")));
    ASSERT_EQ(uCurrentlyLoadedLevelType, LEVEL_INDOOR);
    for (const auto [spell, mastery] : {std::pair{SPELL_FIRE_METEOR_SHOWER, MASTERY_MASTER},
            std::pair{SPELL_FIRE_METEOR_SHOWER, MASTERY_GRANDMASTER}, std::pair{SPELL_AIR_STARBURST, MASTERY_GRANDMASTER}}) {
        ASSERT_NO_FATAL_FAILURE(fo::prepare(game, spell, mastery));
        ASSERT_NO_FATAL_FAILURE(fo::commit(game, spell, -1, false));
        EXPECT_TRUE(fo::sources(spell).empty());
        EXPECT_EQ(hero.timeToRecovery, 0_ticks);
        ++refusals;
    }
    for (Mastery mastery : {MASTERY_MASTER, MASTERY_GRANDMASTER}) {
        SCOPED_TRACE(fmt::format("Inferno actual indoor viewport mastery{}", std::to_underlying(mastery)));
        ASSERT_NO_FATAL_FAILURE(fo::prepare(game, SPELL_FIRE_INFERNO, mastery));
        const Vec3f forward(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
        const Vec3f side(-forward.y, forward.x, 0);
        const std::array actors = {fo::target(game, pParty->pos + forward * 150),
            fo::target(game, pParty->pos + forward * 200 + side * 100, true),
            fo::target(game, pParty->pos - forward * 300), fo::target(game, pParty->pos + forward * 4500)};
        game.tick(2);
        const auto visible = render->getActorsInViewport(4096);
        const auto selected = [&](int actor) { return std::ranges::any_of(visible, [actor](const Actor *entry) { return entry->id == actor; }); };
        ASSERT_TRUE(selected(actors[0]));
        ASSERT_TRUE(selected(actors[1]));
        ASSERT_FALSE(selected(actors[2]));
        ASSERT_FALSE(selected(actors[3]));
        ASSERT_NO_FATAL_FAILURE(fo::commit(game, SPELL_FIRE_INFERNO));
        EXPECT_EQ(10000 - pActors[actors[0]].hp, 26); // Independently verified native12+2rank7, now through a real area cast.
        EXPECT_EQ(pActors[actors[1]].hp, 10000);
        EXPECT_EQ(pActors[actors[2]].hp, 10000);
        EXPECT_EQ(pActors[actors[3]].hp, 10000);
        ++areas;
    }
    EXPECT_EQ(sprays, 4);
    EXPECT_EQ(mines, 3);
    EXPECT_EQ(contacts, 4);
    EXPECT_EQ(areas, 5);
    EXPECT_EQ(refusals, 5);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_Sparks_mastery_fans", sprays);
    testing::Test::RecordProperty("actual_legal_FireSpike_capacity_refusals", mines);
    testing::Test::RecordProperty("actual_Sparks_Spike_vulnerable_immune_contacts", contacts);
    testing::Test::RecordProperty("actual_Fireball_Inferno_area_groups", areas);
    testing::Test::RecordProperty("actual_indoor_outdoor_refusals", refusals);
    int auras = 0;
    for (const auto [mastery, enchantment] : {std::pair{MASTERY_NOVICE, ITEM_ENCHANTMENT_OF_FIRE},
            std::pair{MASTERY_EXPERT, ITEM_ENCHANTMENT_OF_FLAME}, std::pair{MASTERY_MASTER, ITEM_ENCHANTMENT_OF_INFERNOS},
            std::pair{MASTERY_GRANDMASTER, ITEM_ENCHANTMENT_OF_INFERNOS}}) {
        SCOPED_TRACE(fmt::format("Fire Aura native inventory producer mastery{}", std::to_underlying(mastery)));
        ASSERT_NO_FATAL_FAILURE(fo::prepare(game, SPELL_FIRE_FIRE_AURA, mastery));
        hero.inventory.clear();
        const auto weapon = hero.inventory.add({0, 0}, effect_test::nativeItem(static_cast<ItemId>(3)));
        ASSERT_TRUE(weapon); // Explicit common native weapon acquisition, never a natural loot claim.
        const auto before = ore_test::nativeItem(*weapon);
        auto expectedOwners = ore_test::ownedItems(*pParty);
        const auto skill = hero.getSkillValue(SKILL_FIRE);
        const int mana = hero.mana;
        const auto gold = pParty->GetGold();
        game.castSpell(0, SPELL_FIRE_FIRE_AURA);
        game.tick();
        ASSERT_NE(dynamic_cast<GUIWindow_Inventory_CastSpell *>(pGUIWindow_CastTargetedSpell.get()), nullptr);
        const Time start = pParty->GetPlayingTime();
        game.pressAndReleaseButton(BUTTON_LEFT, effect_test::point(weapon));
        game.tick(2);
        auto expected = before;
        expected.setRawDword(MM8ItemDword::SPECIAL_ENCHANTMENT, std::to_underlying(enchantment));
        expected.setRawDword(MM8ItemDword::FLAGS, expected.rawDword(MM8ItemDword::FLAGS) |
            std::to_underlying(ITEM_AURA_EFFECT_RED) | (mastery < MASTERY_GRANDMASTER ? std::to_underlying(ITEM_TEMP_BONUS) : 0));
        if (mastery < MASTERY_GRANDMASTER)
            expected.setExpirationBits(static_cast<uint64_t>((start + Duration::fromHours(7)).ticks()));
        int changed = 0;
        for (auto &owner : expectedOwners)
            for (auto &item : owner)
                if (item == before) {
                    item = expected;
                    ++changed;
                }
        ASSERT_EQ(changed, 1);
        EXPECT_EQ(ore_test::nativeItem(*weapon), expected); // Every untouched native field includes retained owner and padding.
        EXPECT_EQ(ore_test::ownedItems(*pParty), expectedOwners);
        EXPECT_EQ(hero.mana, mana - pSpellDatas[SPELL_FIRE_FIRE_AURA].mana_per_skill[mastery]);
        EXPECT_EQ(hero.getSkillValue(SKILL_FIRE), skill);
        EXPECT_EQ(pParty->GetGold(), gold);
        EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        EXPECT_GT(hero.timeToRecovery, 0_ticks);
        ASSERT_NO_FATAL_FAILURE(effect_test::settle(game)); // End the real visual owner before the next independent row.
        ++auras;
    }
    EXPECT_EQ(auras, 4);
    testing::Test::RecordProperty("actual_FireAura_native_inventory_producer_rows", auras);
    class FallingCreationObserver final : public RandomEngine {
     public:
        explicit FallingCreationObserver(SpellId spell) : _previous(grng), _spell(spell) { grng = this; }
        ~FallingCreationObserver() override { grng = _previous; }
        float randomFloat() override {
            const float value = _previous->randomFloat();
            observe();
            return value;
        }
        int random(int hi) override {
            const int value = _previous->random(hi);
            observe();
            return value;
        }
        int peek(int hi) const override { return _previous->peek(hi); }
        void seed(int value) override { _previous->seed(value); }
        std::vector<SpriteObject> packets;

     private:
        void observe() {
            // Native scatter draws follow actual Create. Preserve every draw and copy even a retired source before slot reuse.
            std::vector<SpriteObject> current;
            for (const auto &sprite : pSpriteObjects)
                if (sprite.uSpellID == _spell && sprite.spell_caster_pid == Pid::character(0))
                    current.push_back(sprite);
            if (current.size() > packets.size())
                packets = current;
        }
        RandomEngine *_previous;
        SpellId _spell;
    };
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 502, pMapTable->GetMapInfo("out01.odm")));
    game.teleportTo(pMapTable->GetMapInfo("out01.odm"), {13858, -19595, 1}, 0);
    int falling = 0;
    for (const auto [spell, mastery, count] : {std::tuple{SPELL_FIRE_METEOR_SHOWER, MASTERY_MASTER, 16},
            std::tuple{SPELL_FIRE_METEOR_SHOWER, MASTERY_GRANDMASTER, 20}, std::tuple{SPELL_AIR_STARBURST, MASTERY_GRANDMASTER, 20}}) {
        SCOPED_TRACE(fmt::format("Falling native spell{} mastery{}", std::to_underlying(spell), std::to_underlying(mastery)));
        ASSERT_NO_FATAL_FAILURE(fo::prepare(game, spell, mastery));
        const auto actors = fo::collateral(game);
        const Vec3f center = pActors[actors[0]].pos;
        const SpriteId base = spell == SPELL_FIRE_METEOR_SHOWER ? SPRITE_SPELL_FIRE_METEOR_SHOWER : SPRITE_SPELL_AIR_STARBURST;
        auto objects = tapes.sprites();
        test.startTaping();
        std::vector<SpriteObject> packets;
        {
            FallingCreationObserver observer(spell);
            ASSERT_NO_FATAL_FAILURE(fo::commit(game, spell, actors[0]));
            packets = observer.packets; // Actual producer snapshots before ordinary physics retires or reuses its slots.
        }
        ASSERT_EQ(packets.size(), count);
        for (const auto &sprite : packets) {
            ASSERT_NO_FATAL_FAILURE(fo::metadata(sprite, spell, mastery));
            EXPECT_EQ(sprite.spell_target_pid, Pid::actor(actors[0]));
            EXPECT_NEAR(sprite.initialPosition.x, center.x, 0.1f);
            EXPECT_NEAR(sprite.initialPosition.y, center.y, 0.1f);
            EXPECT_GE(sprite.initialPosition.z, center.z + 2500);
            EXPECT_LT(sprite.initialPosition.z, center.z + 3500);
            EXPECT_EQ(sprite.spriteId, base);
            EXPECT_LT(sprite.vVelocity.z, 0);
        }
        game.tick(500); // Ordinary falling movement and terrain impact, never an injected collision or attack.
        test.stopTaping();
        EXPECT_CONTAINS(objects.flatten(), static_cast<SpriteId>(std::to_underlying(base) + 1));
        EXPECT_LT(pActors[actors[0]].hp, 10000);
        EXPECT_EQ(pActors[actors[2]].hp, 10000);
        EXPECT_EQ(pActors[actors[3]].hp, 10000);
        // Native46C21D preserves actor contacts until ground impact. No sampled frame must land inside a narrow height band.
        // Native shared AoE also needs 3D range and line of sight from the actual impact, not just300 horizontal separation.
        testing::Test::RecordProperty(fmt::format("unqualified_side_receiver_hp_delta_{}_{}", std::to_underlying(spell),
            std::to_underlying(mastery)), 10000 - pActors[actors[1]].hp);
        ++falling;
    }
    EXPECT_EQ(falling, 3);
    testing::Test::RecordProperty("actual_falling_native_source_ground_impact_groups", falling);
    ASSERT_NO_FATAL_FAILURE(fo::prepare(game, SPELL_AIR_JUMP, MASTERY_EXPERT));
    bool jumpWater = false;
    int jumpFace = -1;
    const float jumpGround = ODM_GetFloorLevel(pParty->pos, &jumpWater, &jumpFace);
    ASSERT_FALSE(jumpWater);
    pParty->pos.z = jumpGround + 1; // Explicit grounded start, ordinary casting must produce the following airborne state.
    pParty->uFallStartZ = jumpGround + 1;
    pParty->velocity = {0, 0, 0};
    pParty->bFlying = false;
    pParty->uFlags &= ~(PARTY_FLAG_LANDING | PARTY_FLAG_JUMPING);
    game.tick(3);
    ASSERT_FALSE(pParty->isAirborne());
    const float beforeJump = pParty->pos.z;
    auto groundedRecovery = charTapes.custom(0, [](const Character &character) { return character.timeToRecovery; });
    test.startTaping();
    ASSERT_NO_FATAL_FAILURE(fo::commit(game, SPELL_AIR_JUMP));
    test.stopTaping();
    EXPECT_GT(pParty->pos.z, beforeJump + 1);
    ASSERT_TRUE(pParty->isAirborne());
    ASSERT_GT(pParty->velocity.z, 0);
    const float airborneVelocity = pParty->velocity.z;
    auto refusedRecovery = charTapes.custom(0, [](const Character &character) { return character.timeToRecovery; });
    test.startTaping();
    ASSERT_NO_FATAL_FAILURE(fo::commit(game, SPELL_AIR_JUMP, -1, false));
    test.stopTaping();
    EXPECT_LT(pParty->velocity.z, airborneVelocity); // Original airborne refusal supplies no new upward impulse or mana debit.
    EXPECT_EQ(refusedRecovery.max(), groundedRecovery.max()); // Both actual inputs publish native full recovery.
    EXPECT_GT(refusedRecovery.max(), 0_ticks);
    game.tick(250); // Ordinary gravity and landing before the next funded movement buff and wait.
    ASSERT_FALSE(pParty->isAirborne());
    testing::Test::RecordProperty("actual_Jump_grounded_then_airborne_refusal_inputs", 2);
    int flights = 0;
    for (Mastery mastery : {MASTERY_MASTER, MASTERY_GRANDMASTER}) {
        SCOPED_TRACE(fmt::format("Fly native payload and ordinary expiry mastery{}", std::to_underlying(mastery)));
        ASSERT_NO_FATAL_FAILURE(fo::prepare(game, SPELL_AIR_FLY, mastery));
        ASSERT_GT(hero.GetMaxMana(), 0); // Original Fly requires a body capable of holding spell points as well as funded mana.
        const Time start = pParty->GetPlayingTime();
        ASSERT_NO_FATAL_FAILURE(fo::commit(game, SPELL_AIR_FLY));
        const auto &buff = pParty->pPartyBuffs[PARTY_BUFF_FLY];
        ASSERT_TRUE(buff.Active());
        EXPECT_GE(buff.expireTime, start + Duration::fromHours(7));
        EXPECT_LE(buff.expireTime, pParty->GetPlayingTime() + Duration::fromHours(7));
        EXPECT_EQ(buff.skillMastery, mastery);
        EXPECT_EQ(buff.power, mastery == MASTERY_GRANDMASTER ? 0 : 1);
        EXPECT_EQ(buff.overlayId, 0);
        EXPECT_EQ(buff.caster, 0);
        EXPECT_FALSE(buff.isGM);
        ASSERT_NO_FATAL_FAILURE(fire_air_buff_test::wait(game, buff.expireTime));
        EXPECT_FALSE(buff.Active());
        EXPECT_FALSE(pParty->FlyActive());
        ++flights;
    }
    EXPECT_EQ(flights, 2);
    testing::Test::RecordProperty("actual_Fly_legal_payload_and_ordinary_expiry_rows", flights);
}
