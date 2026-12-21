#include <algorithm>
#include <array>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8FortuneTestHelpers.h"

#include "Engine/Graphics/Vis.h"
#include "Engine/MM8/MM8Executable.h"
#include "Engine/MM8/MM8SpellRules.h"
#include "Engine/MM8/MM8WorldSource.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/Random/Random.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Spells/MM8SpellData.h"
#include "Engine/Tables/MapTable.h"
#include "GUI/GUIWindow.h"
#include "GUI/MM8HudLayout.h"
#include "Library/Config/AnyConfigEntry.h"
#include "Utility/Math/TrigLut.h"
#include "Utility/ScopedRollback.h"

namespace {
constexpr MonsterId psychicTargetSpecies = static_cast<MonsterId>(4); // Native MM8 Lizardman Soldier.

class PsychicDiceEndpoint : public RandomEngine {
 public:
    bool upper = false;
    std::vector<int> diceBounds;
    float randomFloat() override { return 0.5f; }
    int random(int bound) override {
        if (bound == 1 || bound == 5 || bound == 12) {
            diceBounds.push_back(bound);
            return upper ? bound - 1 : 0;
        }
        return bound - 1; // Zero resistance's bound30 yields29 and stops its halving loop independently of the dice endpoint.
    }
    int peek(int bound) const override {
        return bound == 1 || bound == 5 || bound == 12 ? upper ? bound - 1 : 0 : bound - 1;
    }
    void seed(int) override {}
};

std::string psychicTextWithFireType(std::string original) {
    // Selected text owns damage type, flags and wording, independently of the executable's damage dice bank.
    const std::string row = "\r\n65\t";
    const size_t start = original.find(row);
    if (start == std::string::npos)
        throw Exception("Original Psychic Shock text row65 is missing");
    size_t field = start + 2;
    for (int column = 0; column < 3; ++column) {
        field = original.find('\t', field);
        if (field == std::string::npos)
            throw Exception("Original Psychic Shock text row has no school column");
        ++field;
    }
    const size_t end = original.find('\t', field);
    if (end == std::string::npos)
        throw Exception("Original Psychic Shock text school has no end");
    original.replace(field, end - field, "fire");
    return original;
}
} // namespace

GAME_TEST(MM8PsychicShockCorrection, OneLearnedBookChecksStartupNativeAndLaterNumericProvidersAtActualMindAndFireImpacts) {
    // API-free test proposal: it compiles against the original runtime. Source0f73309f7 is expected to fail the
    // startup upper endpoints numerically. No new correction helper is called to cast, hit or calculate expected damage.
    ScopedRollback<decltype(pSpellDatas)> restoreRules(&pSpellDatas, pSpellDatas);
    ScopedRollback<SpellStats> restoreText(pSpellStats, *pSpellStats);
    const auto startupRules = pSpellDatas;
    const Blob originalText = engine->resources()->eventsData("spells.txt");
    const std::string customText = psychicTextWithFireType(std::string(originalText.str()));
    const auto nativeRules = mm8::decodeSpellRules(mm8::executable()); // Pure default/native decode is the original-off control.
    auto laterOverride = nativeRules;
    laterOverride[65].damageDiceSides = 5; // Declared later numeric provider. Its five-sided override must retain precedence.
    AnyConfigEntry *option = engine->config->gameplay.entry("fix_mm8_psychic_shock");
    const std::string initialOption = option ? option->string() : "";
    MM_AT_SCOPE_EXIT(if (option) option->setString(initialOption));
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game, CLASS_MM8_CLERIC));
    engine->config->debug.AllMagic.setValue(false);
    engine->config->debug.NoDamage.setValue(true);
    engine->config->debug.NoActors.setValue(true);
    game.teleportTo(pMapTable->GetMapInfo("pbp.odm"), {13858, -19595, 1}, 90);
    engine->config->debug.NoActors.setValue(false);
    auto &hero = pParty->pCharacters[0];
    hero.classType = CLASS_MM8_PRIEST_OF_LIGHT; // Declared promotion/skill prerequisite, no quest/training claim.
    hero.mm8ClassForm.reset();
    hero.inventory.clear();
    hero.conditions.resetAll();
    hero.pCharacterBuffs.fill(SpellBuff{});
    hero.mm8CharacterBuffs.fill(SpellBuff{});
    pParty->pPartyBuffs.fill(SpellBuff{});
    ASSERT_EQ(hero.maxSkillMastery(SKILL_MIND), MASTERY_GRANDMASTER);
    hero.setSkillValue(SKILL_MIND, CombinedSkillValue(10, MASTERY_GRANDMASTER));
    ASSERT_FALSE(hero.knowsSpell(SPELL_MIND_PSYCHIC_SHOCK));
    Item book;
    mm8::setItemIdIntoNull(&book, static_cast<ItemId>(464), std::to_underlying(ITEM_IDENTIFIED)); // Native65 +399.
    pParty->setHoldingItem(book); // Declared physical acquisition; ordinary portrait input must consume and learn it.
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto learned = tapes.custom([] { return pParty->pCharacters[0].knowsSpell(SPELL_MIND_PSYCHIC_SHOCK); });
    test.startTaping();
    game.tick();
    game.pressAndReleaseButton(BUTTON_RIGHT, mm8HudPortraitPosition(0) + Pointi(31, 40));
    game.tick();
    EXPECT_EQ(held, tape(static_cast<ItemId>(464), ITEM_NULL));
    EXPECT_EQ(learned, tape(false, true));
    test.stopTaping();
    ASSERT_TRUE(hero.knowsSpell(SPELL_MIND_PSYCHIC_SHOCK));
    int casts = 0;
    for (int provider = 0; provider < 3; ++provider) {
        if (option)
            option->setString(provider == 1 ? "false" : "true"); // Setting is load-time; the following provider load is explicit fixture setup.
        game.runGameRoutine([&] {
            if (provider == 0)
                pSpellDatas = startupRules; // Actual startup projection, never a fabricated corrected row.
            else
                mm8::loadSpellRules(provider == 1 ? nativeRules : laterOverride);
        });
        const int sides = provider == 0 ? 12 : provider == 1 ? 1 : 5;
        EXPECT_EQ(pSpellDatas[SPELL_MIND_PSYCHIC_SHOCK].baseDamage, 12);
        EXPECT_EQ(pSpellDatas[SPELL_MIND_PSYCHIC_SHOCK].bonusSkillDamage, sides);
        for (bool custom : {false, true}) {
            game.runGameRoutine([&] {
                SpellStats selected;
                selected.Initialize(custom ? Blob::fromString(customText) : Blob::share(originalText), GameTitle::MM8);
                *pSpellStats = std::move(selected); // Real existing text parser; no damage-type field is forged.
            });
            EXPECT_EQ(pSpellStats->pInfos[SPELL_MIND_PSYCHIC_SHOCK].damageType, custom ? DAMAGE_FIRE : DAMAGE_MIND);
            for (int rank : {7, 13}) {
                hero.setSkillValue(SKILL_MIND, CombinedSkillValue(rank, MASTERY_MASTER));
                ASSERT_EQ(hero.getActualSkillValue(SKILL_MIND).level(), rank);
                for (bool upper : {false, true}) {
                    for (bool mindImmune : {false, true}) {
                        SCOPED_TRACE(fmt::format("provider{} customText{} rank{} upper{} mindImmune{}", provider, custom, rank, upper, mindImmune));
                        for (Actor &actor : pActors)
                            actor.aiState = Removed;
                        for (SpriteObject &sprite : pSpriteObjects)
                            sprite.uObjectDescID = 0; // Declared isolated projectile field; no earlier impact may satisfy this cast.
                        game.goToGame();
                        for (int frame = 0; frame < 600 && hero.timeToRecovery > 0_ticks; ++frame)
                            game.tick();
                        ASSERT_EQ(hero.timeToRecovery, 0_ticks);
                        hero.mana = 1000; // Declared funded-source fixture for every actual learned cast.
                        const Vec3f forward(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
                        Actor *target = game.spawnMonster(pParty->pos + forward * 400, psychicTargetSpecies, SPAWN_DUMMY);
                        ASSERT_NE(target, nullptr);
                        const int id = target->id;
                        target->hp = target->monsterInfo.hp = 1000;
                        target->monsterInfo.resMind = mindImmune ? 200 : 0;
                        target->monsterInfo.resFire = mindImmune ? 0 : 200;
                        target->monsterInfo.resAir = target->monsterInfo.resWater = target->monsterInfo.resEarth = 200;
                        target->monsterInfo.resSpirit = target->monsterInfo.resBody = target->monsterInfo.resLight = target->monsterInfo.resDark = 200;
                        target->monsterInfo.resPhysical = 200;
                        const Pid caster = mm8::worldCharacterSource(pParty->pCharacters, 0);
                        auto flight = tapes.custom([id, caster] {
                            return std::ranges::any_of(pSpriteObjects, [id, caster](const SpriteObject &s) {
                                return s.uObjectDescID && s.spriteId == SPRITE_SPELL_MIND_PSYCHIC_SHOCK &&
                                    s.uSpellID == SPELL_MIND_PSYCHIC_SHOCK && s.spell_caster_pid == caster && s.spell_target_pid == Pid::actor(id);
                            });
                        });
                        auto impact = tapes.custom([id, caster] {
                            return std::ranges::any_of(pSpriteObjects, [id, caster](const SpriteObject &s) {
                                return s.spriteId == static_cast<SpriteId>(6091) && s.uSpellID == SPELL_MIND_PSYCHIC_SHOCK &&
                                    s.spell_caster_pid == caster && s.spell_target_pid == Pid::actor(id) &&
                                    (s.vPosition - pActors[id].pos).length() < pActors[id].radius + 128;
                            });
                        });
                        auto hp = actorTapes.hp(id);
                        auto recovering = charTapes.isRecovering(0);
                        PsychicDiceEndpoint rolls;
                        rolls.upper = upper;
                        ScopedRollback<RandomEngine *> rng(&grng, &rolls);
                        test.startTaping();
                        game.tick();
                        game.castSpell(0, SPELL_MIND_PSYCHIC_SHOCK); // Ordinary learned spellbook selection, then the actual actor picker.
                        game.tick();
                        ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
                        game.pointMouseAtActor(id);
                        ASSERT_EQ(engine->PickMouseForTargeting().pid, Pid::actor(id));
                        game.pressAndReleaseButton(BUTTON_LEFT);
                        for (int frame = 0; frame < 150 && !impact.contains(true); ++frame)
                            game.tick();
                        EXPECT_CONTAINS(flight, true);
                        ASSERT_TRUE(impact.contains(true)); // Immunity must still contact this source-owned actor.
                        const bool immune = custom ? !mindImmune : mindImmune;
                        const int expectedDamage = immune ? 0 : 12 + rank * (upper ? sides : 1);
                        EXPECT_EQ(hp.back(), 1000 - expectedDamage); // Independent literal arithmetic, never CalcSpellDamage.
                        EXPECT_CONTAINS(recovering, true);
                        EXPECT_EQ(hero.mana, 975); // Original native65 all four SP words are25.
                        EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
                        test.stopTaping();
                        ++casts;
                    }
                }
            }
        }
    }
    EXPECT_EQ(casts, 48);
    ::testing::Test::RecordProperty("initialized_games", 1);
    ::testing::Test::RecordProperty("books_learned_through_input", 1);
    ::testing::Test::RecordProperty("actual_learned_book_impacts", casts);
}
