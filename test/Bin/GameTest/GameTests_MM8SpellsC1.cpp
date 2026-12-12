#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "MM8FortuneTestHelpers.h"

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
    EXPECT_EQ(recoveryTape.max(), 527_ticks); // Fly's whole Master recovery.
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
