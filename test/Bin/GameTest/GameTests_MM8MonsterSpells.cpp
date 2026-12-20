#include <algorithm>
#include <array>
#include <tuple>
#include <vector>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "MM8FirstMapGreetingTestHelpers.h"

#include "Application/GameConfig.h"

#include "Engine/Engine.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/SpriteEnums.h"
#include "Engine/Party.h"
#include "Engine/Random/Random.h"
#include "Engine/Graphics/Overlays.h"
#include "Engine/Snapshots/MM8CharacterBuffs.h"
#include "Library/Random/RandomEngine.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/UIGame.h"

#include "Utility/Math/TrigLut.h"
#include "Utility/ScopeGuard.h"
#include "Utility/ScopedRollback.h"
#include "Utility/String/Format.h"

static constexpr MonsterId MM8_MONSTER_PLANE_GUARDIAN = static_cast<MonsterId>(145);

static void createProtagonist(EngineController &game) {
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_PARTY_CREATION);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_A, PlatformKey::KEY_T, PlatformKey::KEY_L, PlatformKey::KEY_A, PlatformKey::KEY_S}) {
        game.pressAndReleaseKey(key);
        game.tick();
    }
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick(2);
    game.pressGuiButton("PartyCreation_Skill0");
    game.tick();
    game.pressGuiButton("PartyCreation_Skill1");
    game.tick();
    for (int attempt = 0; attempt < 30 && CharacterCreation_GetUnspentAttributePointCount() > 0; ++attempt) {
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
    game.tick();
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
}

static void dismissIntroductoryConversation(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
}

static bool castEnded(const TestTape<AIState> &stateTape) {
    // A monster spell takes effect when the cast animation ends.
    return stateTape.contains(AttackingRanged3) && stateTape.back() != AttackingRanged3;
}

GAME_TEST(MM8MonsterSpells, PlaneGuardianParalyze) {
    // A Plane Guardian's only spell is Paralyze, which MM8 has no monster version of. With
    // fix_unimplemented_monster_spells the guardian never picks it and strikes the party instead. Without the fix it
    // sometimes casts and loses its turn, as in MM8: nobody is paralyzed, and unlike a monster's Paralyze in MM7 no
    // Dispel Magic strips the party's spells.
    for (bool fix : {true, false}) {
        SCOPED_TRACE(fix);
        test.prepareForNextTest();
        engine->config->gameplay.FixUnimplementedMonsterSpells.setValue(fix);
        createProtagonist(game);
        dismissIntroductoryConversation(game);
        engine->config->debug.NoActors.setValue(true); // The Plane Between Planes' own monsters stay out of the fight.
        game.teleportTo(pMapTable->GetMapInfo("pbp.odm"), Vec3f(13858, -19595, 1), 90); // Where leaving the Prison of the Lord of Earth puts the party.
        engine->config->debug.NoActors.setValue(false);
        engine->config->debug.NoDamage.setValue(true); // A new hero doesn't outlive the guardian's blows.
        const Time tomorrow = pParty->GetPlayingTime() + Duration::fromDays(1);
        pParty->pPartyBuffs[PARTY_BUFF_WIZARD_EYE].Apply(tomorrow, MASTERY_EXPERT, 5, 0, 0); // Spells a Dispel Magic would strip.
        pParty->pCharacters[0].pCharacterBuffs[CHARACTER_BUFF_BLESS].Apply(tomorrow, MASTERY_EXPERT, 5, 0, 0);
        const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
        const int guardian = game.spawnMonster(pParty->pos + ahead * 300, MM8_MONSTER_PLANE_GUARDIAN, SPAWN_STATIONARY)->id;
        auto stateTape = actorTapes.aiState(guardian);
        auto wizardEyeTape = tapes.custom([] { return pParty->pPartyBuffs[PARTY_BUFF_WIZARD_EYE].Active(); });
        auto blessTape = charTapes.hasBuff(0, CHARACTER_BUFF_BLESS);
        auto conditionTape = charTapes.condition(0);
        auto spritesTape = tapes.sprites();
        test.startTaping();

        game.tick();
        for (int frame = 0; frame < 500 && !castEnded(stateTape); frame++)
            game.tick(); // The guardian strikes the party, and casts whenever it picks its spell.

        if (!fix)
            ASSERT_TRUE(castEnded(stateTape)); // Observe the effect boundary, not merely the start of a late cast.
        EXPECT_EQ(stateTape.contains(AttackingRanged3), !fix);
        if (fix)
            EXPECT_CONTAINS(stateTape, AttackingMelee);
        EXPECT_EQ(wizardEyeTape, tape(true));
        EXPECT_EQ(blessTape, tape(true));
        EXPECT_EQ(conditionTape, tape(CONDITION_GOOD));
        EXPECT_MISSES(spritesTape.flatten(), SPRITE_SPELL_LIGHT_PARALYZE);
    }
}


GAME_TEST(MM8MonsterSpells, OriginalImplosionAndMassDistortionRowsFallBackOrLoseTheirNativeTurn) {
    const bool oldFix = engine->config->gameplay.FixUnimplementedMonsterSpells.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixUnimplementedMonsterSpells.setValue(oldFix));
    for (SpellId spell : {SPELL_AIR_IMPLOSION, SPELL_EARTH_MASS_DISTORTION}) {
        for (bool fixed : {false, true}) {
            SCOPED_TRACE(fmt::format("spell{} fixed{}", std::to_underlying(spell), fixed));
            game.goToMainMenu();
            test.prepareForNextTest();
            createProtagonist(game);
            dismissIntroductoryConversation(game);
            engine->config->gameplay.FixUnimplementedMonsterSpells.setValue(fixed);
            MonsterId native = MONSTER_INVALID;
            int matches = 0;
            for (MonsterId id : pMonsterStats->infos.indices())
                if (pMonsterStats->infos[id].spell1Id == spell) {
                    native = id;
                    ++matches;
                }
            ASSERT_EQ(matches, 1); // Actual original MM8 rows, not substituted spell IDs or forged projectile outputs.
            engine->config->debug.NoActors.setValue(true);
            game.teleportTo(pMapTable->GetMapInfo("pbp.odm"), Vec3f(13858, -19595, 1), 90);
            engine->config->debug.NoActors.setValue(false);
            engine->config->debug.NoDamage.setValue(true);
            const Vec3f facing(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
            Actor *caster = game.spawnMonster(pParty->pos + facing * 150, native, SPAWN_STATIONARY);
            const int id = caster->id;
            ASSERT_EQ(caster->monsterInfo.spell1Id, spell);
            // Declared selection fixture only: the original row supplies spell, skill, native attacks and animation.
            caster->monsterInfo.spell1UseChance = 100;
            caster->monsterInfo.spell2UseChance = 0;
            const int health = pParty->pCharacters[0].health;
            const int mana = pParty->pCharacters[0].mana;
            auto states = actorTapes.aiState(id);
            auto effects = tapes.custom([id, spell] {
                return std::ranges::count_if(pSpriteObjects, [id, spell](const SpriteObject &object) {
                    return object.uObjectDescID && object.spell_caster_pid == Pid::actor(id) && object.uSpellID == spell;
                });
            });
            test.startTaping();
            for (int frame = 0; frame < 1000; ++frame) {
                game.tick();
                if (!fixed && castEnded(states))
                    break;
                if (fixed && (states.contains(AttackingMelee) || states.contains(AttackingRanged1) || states.contains(AttackingRanged2)))
                    break;
            }
            if (fixed) {
                EXPECT_FALSE(states.contains(AttackingRanged3));
                EXPECT_TRUE(states.contains(AttackingMelee) || states.contains(AttackingRanged1) || states.contains(AttackingRanged2));
            } else {
                ASSERT_TRUE(castEnded(states));
                EXPECT_FALSE(states.contains(AttackingMelee));
                EXPECT_FALSE(states.contains(AttackingRanged1));
                EXPECT_FALSE(states.contains(AttackingRanged2));
            }
            EXPECT_EQ(pParty->pCharacters[0].health, health); // Survival fixture, not an asserted damage implementation.
            EXPECT_EQ(pParty->pCharacters[0].mana, mana);
            EXPECT_EQ(effects.max(), 0);
            test.stopTaping();
        }
    }
}

namespace dispel_lifecycle_test {
constexpr std::array<size_t, 5> order = {0, 49, 7, 12, 28};
using Buff = std::tuple<int64_t, int, int, int, int, bool>;
Buff state(const SpellBuff &buff) {
    return {buff.expireTime.ticks(), buff.power, std::to_underlying(buff.skillMastery), buff.overlayId, buff.caster, buff.isGM};
}
std::vector<Buff> personal(const Character &body) {
    std::vector<Buff> result;
    for (const auto &buff : body.pCharacterBuffs)
        result.push_back(state(buff));
    for (const auto &buff : body.mm8CharacterBuffs)
        result.push_back(state(buff));
    return result;
}
void clearActive() {
    for (auto &buff : pParty->pPartyBuffs)
        buff.Reset();
    for (auto &body : pParty->pCharacters) {
        for (auto &buff : body.pCharacterBuffs)
            buff.Reset();
        for (auto &buff : body.mm8CharacterBuffs)
            buff.Reset();
    }
}
void seedPersonal(Character &body, Time expiry) {
    MM8CharacterBuffs fields;
    for (size_t i = 0; i < fields.buffs.size(); ++i)
        fields.buffs[i] = {(expiry + Duration::fromTicks(i)).ticks(), 1, 1, 0, 0, 0};
    applyMM8CharacterBuffs(fields, &body);
}
int findStat(Character &body, Attribute attribute, int bonus) {
    for (int value = 1; value <= 500; ++value) {
        body._stats[attribute] = value;
        const int actual = attribute == ATTRIBUTE_PERSONALITY ? body.GetActualPersonality() :
            attribute == ATTRIBUTE_INTELLIGENCE ? body.GetActualIntelligence() : body.GetActualLuck();
        if (body.GetParameterBonus(actual) == bonus)
            return actual;
    }
    ADD_FAILURE() << "No declared stat fixture for bonus " << bonus;
    return 0;
}
class SaveRandom final : public RandomEngine {
 public:
    explicit SaveRandom(RandomEngine *delegate, std::array<int, 5> rolls = {0, 29, 30, 31, 0}) : delegate(delegate), rolls(rolls) {}
    float randomFloat() override { return delegate->randomFloat(); }
    int random(int hi) override {
        if (hi >= 30 && hi < 90) {
            bounds.push_back(hi);
            if (bounds.size() > rolls.size()) {
                ADD_FAILURE() << "Unexpected extra saving draw " << hi;
                return 0;
            }
            return rolls[bounds.size() - 1];
        }
        return delegate->random(hi);
    }
    int peek(int hi) const override { return delegate->peek(hi); }
    void seed(int value) override { delegate->seed(value); }
    RandomEngine *delegate;
    std::array<int, 5> rolls;
    std::vector<int> bounds;
};
} // namespace dispel_lifecycle_test

GAME_TEST(MM8MonsterSpells, DeclaredDispelProgramCompletesNativePersonalSlotsWithOriginalSaveBoundsAndExtensionOnlyAdmission) {
    namespace d = dispel_lifecycle_test;
    createProtagonist(game);
    dismissIntroductoryConversation(game);
    for (auto &actor : pActors)
        actor.aiState = Removed;
    engine->config->debug.NoDamage.setValue(true);
    const Character prototype = pParty->pCharacters[0];
    for (size_t roster : d::order)
        pParty->pCharacters.rosterAt(roster) = prototype;
    pParty->pCharacters.rosterAt(13) = prototype;
    pParty->pCharacters.setActiveRosterIds(d::order);
    GameUI_LoadPlayerPortraitsAndVoices();
    d::seedPersonal(pParty->pCharacters.rosterAt(13), pParty->GetPlayingTime() + Duration::fromDays(30));
    const auto inactive = d::personal(pParty->pCharacters.rosterAt(13));
    int authoredDispelSources = 0;
    for (const auto &info : pMonsterStats->infos)
        authoredDispelSources += info.spell1Id == SPELL_LIGHT_DISPEL_MAGIC || info.spell2Id == SPELL_LIGHT_DISPEL_MAGIC;
    ASSERT_EQ(authoredDispelSources, 0); // Native MM8 has the functional branch but no authored monster Dispel source.
    constexpr MonsterId native = MM8_MONSTER_PLANE_GUARDIAN;
    const Vec3f facing(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    int previousSource = -1;
    int completed = 0;
    for (int row = 0; row < 4; ++row) {
        SCOPED_TRACE(row);
        d::clearActive();
        if (previousSource >= 0)
            pActors[previousSource].aiState = Removed;
        // Each context starts a fresh native body, isolating admission from a prior attack/recovery choice.
        Actor *source = game.spawnMonster(pParty->pos + facing * 300, native, SPAWN_STATIONARY);
        const int id = source->id;
        ASSERT_EQ(source->monsterInfo.spell1Id, SPELL_LIGHT_PARALYZE);
        source->monsterInfo.spell1Id = SPELL_LIGHT_DISPEL_MAGIC; // Declared supported program on a native body, not a natural encounter.
        source->monsterInfo.spell1UseChance = 100;
        source->monsterInfo.spell2UseChance = 0; // Retain the original skill, attacks and cast animation.
        constexpr AIState casting = AttackingRanged3;
        previousSource = id;
        const Time expiry = pParty->GetPlayingTime() + Duration::fromDays(20);
        if (row == 0) {
            // A visible party buff invites the actual native caster before the complete metadata fixture is armed.
            pParty->pPartyBuffs[PARTY_BUFF_WIZARD_EYE].Apply(expiry, MASTERY_EXPERT, 0, 0, -1);
        } else {
            auto &buff = pParty->pCharacters[4].mm8CharacterBuffs[static_cast<CharacterBuff>(23 + row)];
            buff.expireTime = expiry;
            buff.power = 1;
            buff.skillMastery = MASTERY_NOVICE;
            buff.caster = 0; // Each native-only personal buff independently admits a real hostile Dispel attempt.
        }
        EXPECT_TRUE(pActors[id]._427102_IsOkToCastSpell(SPELL_LIGHT_DISPEL_MAGIC, 300));
        for (int frame = 0; frame < 1200 && pActors[id].aiState != casting; ++frame)
            game.tick();
        if (pActors[id].aiState != casting) {
            ADD_FAILURE() << "Native Dispel did not enter casting with lifecycle fixture " << row;
            continue;
        }
        if (row != 0) {
            const auto before = d::personal(pParty->pCharacters[4]);
            d::SaveRandom random(grng);
            {
                ScopedRollback<RandomEngine *> restore(&grng, &random);
                for (int frame = 0; frame < 500 && pActors[id].aiState == casting; ++frame)
                    game.tick();
            }
            EXPECT_NE(pActors[id].aiState, casting);
            EXPECT_EQ(random.bounds.size(), 5);
            EXPECT_NE(d::personal(pParty->pCharacters[4]), before);
            EXPECT_EQ(d::personal(pParty->pCharacters.rosterAt(13)), inactive);
            ++completed;
            continue;
        }
        // Seed complete native metadata only after the real windup starts, so Invisibility cannot suppress selection.
        for (auto &buff : pParty->pPartyBuffs) {
            buff.Apply(expiry, MASTERY_MASTER, 0, 0, 49);
            buff.isGM = true;
        }
        pParty->pPartyBuffs[PARTY_BUFF_WIZARD_EYE].overlayId = 1;
        std::array<std::vector<d::Buff>, 5> before;
        std::vector<int> expectedBounds;
        for (size_t slot = 0; slot < d::order.size(); ++slot) {
            auto &body = pParty->pCharacters[slot];
            d::seedPersonal(body, expiry);
            constexpr std::array personalityBonuses = {1, -1, 1, -1, 2};
            constexpr std::array intelligenceBonuses = {1, -2, 0, 0, 1};
            d::findStat(body, ATTRIBUTE_PERSONALITY, personalityBonuses[slot]);
            d::findStat(body, ATTRIBUTE_INTELLIGENCE, intelligenceBonuses[slot]);
            d::findStat(body, ATTRIBUTE_LUCK, 2 + 2 * slot);
            const int personality = body.GetParameterBonus(body.GetActualPersonality());
            const int intelligence = body.GetParameterBonus(body.GetActualIntelligence());
            const int luck = body.GetParameterBonus(body.GetActualLuck());
            ASSERT_EQ(personality, personalityBonuses[slot]);
            ASSERT_EQ(intelligence, intelligenceBonuses[slot]);
            const int sum = personality + intelligence;
            expectedBounds.push_back((sum >= 0 ? sum / 2 : (sum - 1) / 2) + luck + 30);
            if (slot == 0)
                body.pCharacterBuffs[CHARACTER_BUFF_HAMMERHANDS].overlayId = 50;
            if (slot == 4)
                body.pCharacterBuffs[CHARACTER_BUFF_HAMMERHANDS].overlayId = 60;
            before[slot] = d::personal(body);
        }
        for (size_t slot = 0; slot < pActiveOverlayList->pOverlays.size(); ++slot) {
            auto &overlay = pActiveOverlayList->pOverlays[slot];
            overlay.mm8OpaqueWord = 0xBEEF;
            overlay.animLength = 123;
            overlay.projSize = 7;
        }
        pActiveOverlayList->mm8OpaqueTail = 0x87654321;
        d::SaveRandom random(grng, {0, 29, 30, expectedBounds[3] - 1, 0});
        {
            ScopedRollback<RandomEngine *> restore(&grng, &random);
            for (int frame = 0; frame < 500 && pActors[id].aiState == casting; ++frame)
                game.tick();
        }
        EXPECT_NE(pActors[id].aiState, casting);
        EXPECT_EQ(random.bounds, expectedBounds);
        for (const auto &buff : pParty->pPartyBuffs)
            EXPECT_EQ(d::state(buff), d::state(SpellBuff()));
        for (size_t slot = 0; slot < d::order.size(); ++slot) {
            const auto after = d::personal(pParty->pCharacters[slot]);
            if (slot == 2 || slot == 3) {
                EXPECT_EQ(after, before[slot]);
            } else {
                EXPECT_EQ(after, std::vector<d::Buff>(27, d::state(SpellBuff())));
            }
        }
        for (size_t slot = 0; slot < pActiveOverlayList->pOverlays.size(); ++slot) {
            const auto &overlay = pActiveOverlayList->pOverlays[slot];
            EXPECT_EQ(overlay.mm8OpaqueWord, 0xBEEF);
            EXPECT_EQ(overlay.projSize, slot == 0 || slot == 49 ? 0 : 7);
        }
        EXPECT_EQ(pActiveOverlayList->mm8OpaqueTail, 0x87654321u);
        EXPECT_EQ(d::personal(pParty->pCharacters.rosterAt(13)), inactive);
        ++completed;
    }
    EXPECT_EQ(completed, 4);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("declared_dispel_program_native_body", std::to_underlying(native));
    testing::Test::RecordProperty("authored_monster_dispel_sources", authoredDispelSources);
    testing::Test::RecordProperty("native_dispel_completed_lifecycle_rows", completed);
}
