#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <numbers>
#include <string>
#include <string_view>
#include <span>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8OreTestHelpers.h"
#include "MM8ProfileTestHelpers.h"
#include "MM8SystemsActionLedger.h"
#include "OffscreenCaptureForTest.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"

#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/Engine.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/MM8/MM8WorldSource.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8Executable.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Monsters.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/Random/Random.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Snapshots/EntitySnapshots.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/ObjectTable.h"
#include "Engine/TurnEngine/TurnEngine.h"
#include "Engine/Spells/CastSpellInfo.h"
#include "Engine/Timer.h"
#include "GUI/GUIButton.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/UIStatusBar.h"
#include "Library/Platform/Application/PlatformApplication.h"
#include "Utility/Math/TrigLut.h"
#include "Utility/ScopeGuard.h"

namespace systems_combat {
struct WeaponCase {
    std::string_view name;
    int nativeItem;
    Skill skill;
    bool ranged;
};
constexpr std::array<WeaponCase, 10> weapons = {{
    {"sword", 1, SKILL_SWORD, false},
    {"greatsword", 6, SKILL_SWORD, false},
    {"dagger", 21, SKILL_DAGGER, false},
    {"axe", 31, SKILL_AXE, false},
    {"battleaxe", 36, SKILL_AXE, false},
    {"bare-spear", 41, SKILL_SPEAR, false},
    {"mace", 66, SKILL_MACE, false},
    {"club", 77, SKILL_CLUB, false},
    {"staff", 79, SKILL_STAFF, false},
    {"bow", 0, SKILL_BOW, true},
}};

void create(EngineController& game) {
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    engine->config->debug.NoActors.setValue(true);
    game.teleportTo(pMapTable->GetMapInfo("pbp.odm"), {13858, -19595, 1}, 90);
    engine->config->debug.NoActors.setValue(false);
    engine->config->debug.NoDamage.setValue(true);
    ASSERT_FALSE(engine->config->debug.AllMagic.value());
}

void resetScene(EngineController& game) {
    game.goToGame();
    if (pParty->bTurnBasedModeOn) {
        game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
        game.tick();
    }
    ASSERT_FALSE(pParty->bTurnBasedModeOn);
    for (Actor& actor : pActors) actor.aiState = Removed;
    for (SpriteObject& sprite : pSpriteObjects) sprite.uObjectDescID = 0;
    pParty->pPartyBuffs.fill(SpellBuff{});
    game.teleportTo(engine->_currentLoadedMapId, {13858, -19595, 1}, 90);
}

void body(Character& hero) {
    hero.classType = CLASS_MM8_CHAMPION;
    hero.mm8ClassForm.reset();
    hero.inventory.clear();
    hero.conditions.resetAll();
    hero.pCharacterBuffs.fill(SpellBuff{});
    hero.mm8CharacterBuffs.fill(SpellBuff{});
    for (Skill skill : allSkills()) hero.setSkillValue(skill, CombinedSkillValue::none());
    hero.setSkillValue(SKILL_CLUB, CombinedSkillValue::novice(1));  // Native hidden starting skill.
    for (Attribute attribute : allStatAttributes()) hero._stats[attribute] = 13;
    hero._stats[ATTRIBUTE_ACCURACY] = 2000;
    hero._statBonuses.fill(0);
    hero._melee_dmg_bonus = 0;
    hero._ranged_dmg_bonus = 0;
    hero._some_attack_bonus = 0;
    hero._ranged_atk_bonus = 0;
    hero.uBirthYear = 1160;
    hero.sAgeModifier = 0;
    hero.timeToRecovery = 0_ticks;
    hero.health = 10000;
    hero.mana = 17;
}

ItemId nativeType(ItemType type, Skill skill = SKILL_INVALID) {
    for (int id = 1; id <= 151; ++id) {
        Item item(static_cast<ItemId>(id));
        if (item.type() == type && (skill == SKILL_INVALID || item.skill() == skill)) return item.itemId;
    }
    throw Exception("No native combat equipment fixture for type {}", std::to_underlying(type));
}

void equip(Character& hero, ItemId id, ItemSlot slot, bool broken = false) {
    Item item;
    mm8::setItemIdIntoNull(&item, id, std::to_underlying(ITEM_IDENTIFIED));
    ASSERT_TRUE(hero.CanEquip_RaceAndAlignmentCheck(id));
    if (item.skill() != SKILL_CLUB) ASSERT_GE(hero.maxSkillMastery(item.skill()), MASTERY_NOVICE);
    hero.setSkillValue(item.skill(), CombinedSkillValue::novice(1));
    ASSERT_TRUE(hero.inventory.tryEquip(slot, item, {id, mm8::liveInventoryContext().definition(id).footprint}));
    if (broken) hero.inventory.entry(slot)->SetBroken();
}

Vec3f ahead(float distance) { return pParty->pos + Vec3f(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0) * distance; }

int target(EngineController& game, int distance) {
    Actor* actor = game.spawnMonster(ahead(distance), static_cast<MonsterId>(4), SPAWN_DUMMY);
    actor->hp = actor->monsterInfo.hp = 10000;
    actor->monsterInfo.ac = 0;
    ASSERT_TRUE(actor->buffs[ACTOR_BUFF_PARALYZED].Apply(pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_MASTER, 1, 0, -1));
    game.tick();
    return actor->id;
}

void select(EngineController& game, size_t roster) {
    const auto slot = pParty->pCharacters.activeIndexForRoster(roster);
    ASSERT_TRUE(slot);
    if (!pParty->hasActiveCharacter() || pParty->activeCharacterIndex() != *slot) {
        game.pressAndReleaseKey(static_cast<PlatformKey>(std::to_underlying(PlatformKey::KEY_DIGIT_1) + *slot));
        game.tick();
    }
    ASSERT_TRUE(pParty->hasActiveCharacter());
    ASSERT_EQ(pParty->pCharacters.rosterIdAt(pParty->activeCharacterIndex()), roster);
}

void enterPlayerTurn(EngineController& game) {
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    ASSERT_TRUE(pParty->bTurnBasedModeOn);
    for (int frame = 0;
         frame < 300 && !(pTurnEngine->turn_stage == TE_ATTACK && pParty->hasActiveCharacter() && pParty->activeCharacterIndex() == 0);
         ++frame)
        game.tick();
    ASSERT_EQ(pTurnEngine->turn_stage, TE_ATTACK);
    ASSERT_TRUE(pParty->hasActiveCharacter());
    ASSERT_EQ(pParty->activeCharacterIndex(), 0);
}

void waitReady(EngineController& game, size_t roster) {
    for (int frame = 0; frame < 1500 && pParty->pCharacters.rosterAt(roster).timeToRecovery > 0_ticks; ++frame) game.tick();
    ASSERT_EQ(pParty->pCharacters.rosterAt(roster).timeToRecovery, 0_ticks);
}

std::vector<uint64_t> experience() {
    std::vector<uint64_t> result;
    for (const Character& hero : pParty->pCharacters.roster()) result.push_back(hero.experience);
    return result;
}

struct Channel {
    DamageType damage;
    int16_t Character::* resistance;
};
constexpr std::array<Channel, 7> resisted = {{
    {DAMAGE_FIRE, &Character::sResFireBase},
    {DAMAGE_AIR, &Character::sResAirBase},
    {DAMAGE_WATER, &Character::sResWaterBase},
    {DAMAGE_EARTH, &Character::sResEarthBase},
    {DAMAGE_SPIRIT, &Character::sResSpiritBase},
    {DAMAGE_MIND, &Character::sResMindBase},
    {DAMAGE_BODY, &Character::sResBodyBase},
}};

void victim(Character& hero) {
    body(hero);
    hero.classType = CLASS_MM8_KNIGHT;
    hero._stats[ATTRIBUTE_LUCK] = 1;  // -6 cancels Knight's innate Spirit5 for the zero-resistance controls.
    hero._stats[ATTRIBUTE_ACCURACY] = 13;
    hero.sResFireBase = hero.sResFireBonus = 0;
    hero.sResAirBase = hero.sResAirBonus = 0;
    hero.sResWaterBase = hero.sResWaterBonus = 0;
    hero.sResEarthBase = hero.sResEarthBonus = 0;
    hero.sResSpiritBase = hero.sResSpiritBonus = 0;
    hero.sResMindBase = hero.sResMindBonus = 0;
    hero.sResBodyBase = hero.sResBodyBonus = 0;
    hero.sResLightBase = hero.sResLightBonus = 0;
    hero.sResDarkBase = hero.sResDarkBonus = 0;
}

int attacker(EngineController& game, DamageType channel) {
    Actor* actor = game.spawnMonster(ahead(200), static_cast<MonsterId>(4), SPAWN_STATIONARY);
    actor->monsterInfo.level = 100;
    actor->monsterInfo.aiType = MONSTER_AI_SUICIDE;
    actor->monsterInfo.specialAttackType = SPECIAL_ATTACK_NONE;
    actor->monsterInfo.attack1Type = channel;
    actor->monsterInfo.attack1DamageDiceRolls = 1;
    actor->monsterInfo.attack1DamageDiceSides = 1;
    actor->monsterInfo.attack1DamageBonus = 63; // Native minimum dice damage makes this fixed64 in both runtimes.
    actor->monsterInfo.attack1MissileType = MONSTER_PROJECTILE_NONE;
    actor->monsterInfo.attack2Chance = 0;
    actor->monsterInfo.spell1UseChance = actor->monsterInfo.spell2UseChance = 0;
    return actor->id;
}

enum class IncomingRolls { SEQUENTIAL, UPPER_INTEGER_BOUND };

class UpperIntegerRollsRandom final : public RandomEngine {
 public:
    float randomFloat() override { return 0.5f; }
    int random(int hi) override { return hi - 1; }
    int peek(int hi) const override { return hi - 1; }
    void seed(int) override {}
};

void nativeIncomingHit(EngineController &game, TestController &test, CommonTapeRecorder &tapes,
                       EngineRandomComponent *random, DamageType channel, int expected, uint32_t seed = 5000u,
                       IncomingRolls rolls = IncomingRolls::SEQUENTIAL) {
    const int actor = attacker(game, channel);
    auto hp = tapes.custom([] { return pParty->pCharacters[0].health; });
    auto mana = tapes.custom([] { return pParty->pCharacters[0].mana; });
    auto recovering = tapes.custom([] { return pParty->pCharacters[0].timeToRecovery > 0_ticks; });
    auto windup = tapes.custom([actor] { return pActors[actor].aiState; });
    auto inactive = tapes.custom([] {
        std::vector<int> result;
        for (size_t roster = 1; roster < 50; ++roster)
            result.push_back(pParty->pCharacters.rosterAt(roster).health);
        return result;
    });
    random->restoreGameplayState({RANDOM_ENGINE_SEQUENTIAL, {}, seed});
    UpperIntegerRollsRandom upper;
    RandomEngine *previous = grng;
    ScopeGuard restore([&] { grng = previous; });
    if (rolls == IncomingRolls::UPPER_INTEGER_BOUND)
        grng = &upper;
    test.startTaping();
    game.tick();
    for (int frame = 0; frame < 1500 && !recovering.back(); ++frame)
        game.tick();
    ASSERT_EQ(recovering, tape(false, true)); // Hit recovery proves contact even when native immunity negates damage.
    EXPECT_CONTAINS(windup, AttackingMelee);
    if (expected)
        EXPECT_EQ(hp, tape(10000, 10000 - expected));
    else
        EXPECT_EQ(hp, tape(10000));
    EXPECT_EQ(mana, tape(17));
    EXPECT_EQ(inactive, tape(inactive.front()));
    test.stopTaping();
    pActors[actor].aiState = Removed;
}

void incoming(EngineController& game, TestController& test, CommonTapeRecorder& tapes, EngineRandomComponent* random, DamageType channel,
              int expected, int id) {
    const int actor = attacker(game, channel);
    auto hp = tapes.custom([] { return pParty->pCharacters[0].health; });
    auto mana = tapes.custom([] { return pParty->pCharacters[0].mana; });
    auto inactive = tapes.custom([] { return pParty->pCharacters.rosterAt(7).health; });
    auto windup = tapes.custom([actor] { return pActors[actor].aiState; });
    random->restoreGameplayState({RANDOM_ENGINE_SEQUENTIAL, {}, 5000u});
    test.startTaping();
    game.tick();
    for (int frame = 0; frame < 1500 && hp.delta() == 0; ++frame) game.tick();
    ASSERT_LT(hp.delta(), 0);
    EXPECT_CONTAINS(windup, AttackingMelee);
    ASSERT_EQ(hp.front() - hp.back(), expected);
    ASSERT_EQ(mana, tape(17));
    ASSERT_EQ(inactive, tape(inactive.front()));
    test.stopTaping();
    systemsAction(id, "real native melee hit consumes the specified incoming damage channel and occupied victim policy");
    pActors[actor].aiState = Removed;
}
class NativeHitDrawsRandom final : public RandomEngine {
 public:
    virtual float randomFloat() override { return 0.5f; }
    virtual int random(int hi) override {
        if (hi == bound) {
            ++hitDraws;
            if (recordImpact) {
                for (const auto &sprite : pSpriteObjects)
                    if (sprite.uObjectDescID && sprite.uSpellID == SPELL_BOW_ARROW && sprite.spell_caster_pid == Pid::character(0))
                        impactDeltas.emplace_back(static_cast<int>(pParty->pos.x - sprite.vPosition.x),
                            static_cast<int>(pParty->pos.y - sprite.vPosition.y), static_cast<int>(pParty->pos.z - sprite.vPosition.z));
            }
            return value;
        }
        return hi - 1;
    }
    virtual int peek(int hi) const override { return hi == bound ? value : hi - 1; }
    virtual void seed(int) override {}
    int bound = 0;
    int value = 0;
    int hitDraws = 0;
    bool recordImpact = false;
    std::vector<Vec3i> impactDeltas;
};

class PercentileRollsRandom final : public RandomEngine {
 public:
    virtual float randomFloat() override { return 0.5f; }
    virtual int random(int hi) override { return hi == 100 ? percentile : hi - 1; }
    virtual int peek(int hi) const override { return hi == 100 ? percentile : hi - 1; }
    virtual void seed(int) override {}
    int percentile = 99;
};

class EvasionRollsRandom final : public RandomEngine {
 public:
    virtual float randomFloat() override { return 0.5f; }
    virtual int random(int hi) override {
        if (hi == 100) {
            ++percentileDraws;
            return percentile;
        }
        return hi - 1;
    }
    virtual int peek(int hi) const override { return hi == 100 ? percentile : hi - 1; }
    virtual void seed(int) override {}
    int percentile = 99;
    int percentileDraws = 0;
};

std::vector<std::vector<MM8ItemRecord>> physicalItems() {
    const auto context = mm8::liveInventoryContext();
    std::vector<std::vector<MM8ItemRecord>> result;
    for (size_t roster = 0; roster < 50; ++roster) {
        auto &items = result.emplace_back();
        for (auto entry : pParty->pCharacters.rosterAt(roster).inventory.entries())
            items.push_back(captureMM8WorldItem(*entry, context));
    }
    return result;
}

void aimAtNativeBody(EngineController &game, int actor) {
    // Native large-body centers can be transparent. Aim at a visible opaque region through the ordinary picker.
    const auto viewport = std::ranges::find(pPrimaryWindow->vButtons, "Game_Viewport", &GUIButton::id);
    ASSERT_NE(viewport, pPrimaryWindow->vButtons.end());
    const auto rect = (*viewport)->rect;
    const auto pick = [](Pointi point) {
        return engine->PickMouse(engine->config->gameplay.RangedAttackDepth.value(), point.x, point.y,
            &vis_anything_filter, &vis_face_filter).pid;
    };
    game.tick();
    for (int y = rect.y + 4; y < rect.y + rect.h - 4; y += 4) {
        for (int x = rect.x + 4; x < rect.x + rect.w - 4; x += 4) {
            const Pointi point{x, y};
            if (pick(point) != Pid::actor(actor) || pick(point + Pointi(4, 0)) != Pid::actor(actor) ||
                pick(point + Pointi(0, 4)) != Pid::actor(actor))
                continue;
            game.moveMouse(point);
            game.tick();
            if (pick(point) == Pid::actor(actor))
                return;
        }
    }
    FAIL() << "No stable visible native actor pixel for actual attack input";
}

void leaveTurns(EngineController &game) {
    for (int frame = 0; frame < 500 && pParty->bTurnBasedModeOn; ++frame) {
        if (pTurnEngine->turn_stage == TE_MOVEMENT ||
            (!pTurnEngine->pQueue.empty() && pTurnEngine->pQueue.front().uPackedID.type() == OBJECT_Character))
            game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
        game.tick();
    }
    ASSERT_FALSE(pParty->bTurnBasedModeOn);
    ASSERT_EQ(pTurnEngine->turn_stage, TE_NONE);
    ASSERT_TRUE(pTurnEngine->pQueue.empty());
}

void movementPhase(EngineController &game) {
    for (int frame = 0; frame < 500 && pTurnEngine->turn_stage != TE_MOVEMENT; ++frame) {
        if (pTurnEngine->turn_stage == TE_ATTACK && pParty->hasActiveCharacter() && !pParty->activeCharacter().timeToRecovery)
            game.pressAndReleaseKey(PlatformKey::KEY_B);
        game.tick();
    }
    ASSERT_EQ(pTurnEngine->turn_stage, TE_MOVEMENT);
}

constexpr std::array<size_t, 5> participationRoster = {0, 7, 11, 28, 49};

void participationScene(EngineController &game, int count, int ready, bool bow) {
    ASSERT_NO_FATAL_FAILURE(resetScene(game));
    pParty->days_played_without_rest = 0; // Each row isolates participation from accumulated dawn starvation.
    pParty->pCharacters.setActiveRosterIds(std::span<const size_t>(participationRoster).first(count));
    pParty->setActiveCharacterIndex(0);
    pParty->pTurnBasedCharacterRecoveryTimes.fill(0_ticks);
    for (int slot = 0; slot < count; ++slot) {
        auto &hero = pParty->pCharacters[slot];
        body(hero);
        for (Skill skill : {SKILL_DARK_ELF_ABILITY, SKILL_VAMPIRE_ABILITY, SKILL_DRAGON_ABILITY, SKILL_REGENERATION})
            hero.setSkillValue(skill, CombinedSkillValue::none());
        hero.uBirthYear = pParty->uCurrentYear - 25;
        hero.sAgeModifier = 0;
        if (hero.uCurrentFace == 24 || hero.uCurrentFace == 25)
            hero.uCurrentFace = 0; // Humanoid equipment is an explicit appearance/class fixture for this ownership matrix.
        GameUI_ReloadPlayerPortraits(slot, hero.uCurrentFace);
        const ItemId id = bow ? nativeType(ITEM_TYPE_BOW) : static_cast<ItemId>(1);
        const ItemSlot hand = bow ? ITEM_SLOT_BOW : ITEM_SLOT_MAIN_HAND;
        ASSERT_NO_FATAL_FAILURE(equip(hero, id, hand));
        ASSERT_TRUE(hero.inventory.entry(hand)->mm8RawRecord);
        hero.inventory.entry(hand)->mm8RawRecord->setRawByte(MM8ItemByte::PADDING, static_cast<uint8_t>(0x80 + slot));
        hero.timeToRecovery = slot == ready ? 0_ticks : 5000_ticks;
    }
}

void enterParticipantTurn(EngineController &game, int slot) {
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    for (int frame = 0; frame < 500 && !(pTurnEngine->turn_stage == TE_ATTACK && pParty->hasActiveCharacter() &&
         pParty->activeCharacterIndex() == slot); ++frame)
        game.tick();
    ASSERT_TRUE(pParty->bTurnBasedModeOn);
    ASSERT_EQ(pTurnEngine->turn_stage, TE_ATTACK);
    ASSERT_TRUE(pParty->hasActiveCharacter());
    ASSERT_EQ(pParty->activeCharacterIndex(), slot);
    ASSERT_FALSE(pTurnEngine->pQueue.empty());
    ASSERT_EQ(pTurnEngine->pQueue.front().uPackedID, Pid::character(slot));
}

std::vector<std::pair<int, int>> rosterVitals() {
    std::vector<std::pair<int, int>> result;
    for (const auto &hero : pParty->pCharacters.roster())
        result.emplace_back(hero.health, hero.mana);
    return result;
}

std::vector<std::string> retainedIdentities() {
    std::vector<std::string> result;
    for (const auto &binding : pParty->pCharacters.mm8Bindings())
        result.push_back(binding.instanceId);
    return result;
}

std::vector<int> occupiedQueueSlots() {
    std::vector<int> result;
    for (const auto &entry : pTurnEngine->pQueue)
        if (entry.uPackedID.type() == OBJECT_Character)
            result.push_back(entry.uPackedID.id());
    std::ranges::sort(result);
    return result;
}

int occupiedInitiative(int slot) {
    for (const auto &entry : pTurnEngine->pQueue)
        if (entry.uPackedID == Pid::character(slot))
            return entry.actor_initiative;
    return -1;
}

std::vector<std::pair<Pid, MM8ItemRecord>> arrowCopies() {
    std::vector<std::pair<Pid, MM8ItemRecord>> result;
    const auto context = mm8::liveInventoryContext();
    for (const auto &sprite : pSpriteObjects)
        if (sprite.uObjectDescID && sprite.uSpellID == SPELL_BOW_ARROW && sprite.spell_caster_pid.type() == OBJECT_Character)
            result.emplace_back(sprite.spell_caster_pid, captureMM8WorldItem(sprite.containing_item, context));
    return result;
}

}  // namespace systems_combat

GAME_TEST(MM8SystemsCombat, TenWeaponStylesCommitRealtimeBrokenAndTurnBasedInputsInOneGame) {
    namespace sc = systems_combat;
    ASSERT_NO_FATAL_FAILURE(sc::create(game));
    auto* random = application->component<EngineRandomComponent>();
    const auto oldRandom = random->captureGameplayState();
    const bool oldClub = engine->config->gameplay.TreatClubAsMace.value();
    MM_AT_SCOPE_EXIT(random->setType(oldRandom.type); random->restoreGameplayState(oldRandom);
                     engine->config->gameplay.TreatClubAsMace.setValue(oldClub));
    engine->config->gameplay.TreatClubAsMace.setValue(false);
    random->setType(RANDOM_ENGINE_SEQUENTIAL);
    const auto xp = sc::experience();
    for (size_t row = 0; row < sc::weapons.size(); ++row) {
        const auto weapon = sc::weapons[row];
        for (int mode = 0; mode < 3; ++mode) {
            SCOPED_TRACE(fmt::format("weapon={} mode={}", weapon.name, mode));
            ASSERT_NO_FATAL_FAILURE(sc::resetScene(game));
            Character& hero = pParty->pCharacters[0];
            sc::body(hero);
            const ItemId id = weapon.ranged ? sc::nativeType(ITEM_TYPE_BOW) : static_cast<ItemId>(weapon.nativeItem);
            const Item descriptor(id);
            ASSERT_EQ(descriptor.skill(), weapon.skill);
            ASSERT_NO_FATAL_FAILURE(sc::equip(hero, id, weapon.ranged ? ITEM_SLOT_BOW : ITEM_SLOT_MAIN_HAND, mode == 1));
            const int actor = sc::target(game, weapon.ranged ? 1200 : 300);
            if (mode == 2) ASSERT_NO_FATAL_FAILURE(sc::enterPlayerTurn(game));
            ASSERT_NO_FATAL_FAILURE(sc::select(game, 0));
            game.pointMouseAtActor(actor);
            auto hp = actorTapes.hp(actor);
            auto recovery = charTapes.isRecovering(0);
            auto mana = charTapes.mp(0);
            auto gold = tapes.goldWord();
            auto earned = tapes.custom(sc::experience);
            auto arrows = tapes.custom([] {
                return std::ranges::any_of(
                    pSpriteObjects, [](const SpriteObject& sprite) { return sprite.uObjectDescID && sprite.uSpellID == SPELL_BOW_ARROW; });
            });
            // The counter feeds ordinary dice and to-hit draws. AC0's close threshold is15 and far threshold30.
            random->restoreGameplayState({RANDOM_ENGINE_SEQUENTIAL, {}, 60u});
            test.startTaping();
            game.tick();
            game.pressAndReleaseKey(PlatformKey::KEY_A);
            game.tick();
            for (int frame = 0; frame < (weapon.ranged ? 160 : 2) && (weapon.ranged && mode == 1 ? false : hp.delta() == 0); ++frame)
                game.tick();
            const bool emptyRangedHand = weapon.ranged && mode == 1;
            if (emptyRangedHand) {
                game.tick(20);  // A broken bow cannot create a delayed arrow while the empty-hand swing recovers.
                ASSERT_EQ(hp, tape(10000));
                ASSERT_EQ(arrows, tape(false));
            } else {
                ASSERT_LT(hp.delta(), 0);
                int minimum = 1;
                int maximum = 3;
                if (mode != 1) {
                    const int dice = descriptor.GetDamageDice() + (weapon.skill == SKILL_SPEAR ? 1 : 0);
                    minimum = dice + descriptor.GetDamageMod();
                    maximum = dice * descriptor.GetDamageRoll() + descriptor.GetDamageMod();
                }
                ASSERT_GE(-hp.delta(), minimum);
                ASSERT_LE(-hp.delta(), maximum);
                if (weapon.ranged) EXPECT_CONTAINS(arrows, true);
            }
            if (mode != 2)
                EXPECT_CONTAINS(recovery, true);
            else
                ASSERT_TRUE(pParty->bTurnBasedModeOn);
            ASSERT_EQ(mana, tape(17));
            ASSERT_EQ(earned, tape(xp));
            ASSERT_EQ(gold, tape(gold.front()));
            ASSERT_EQ(hero.inventory.entry(weapon.ranged ? ITEM_SLOT_BOW : ITEM_SLOT_MAIN_HAND)->itemId, id);
            ASSERT_EQ(hero.inventory.entry(weapon.ranged ? ITEM_SLOT_BOW : ITEM_SLOT_MAIN_HAND)->IsBroken(), mode == 1);
            test.stopTaping();
            systemsAction(76 + static_cast<int>(row) * 3 + mode, weapon.name);
        }
    }
    systemsActionsComplete(
        {76, 77, 78, 79, 80, 81, 82, 83, 84, 85, 86, 87, 88, 89, 90, 91, 92, 93, 94, 95, 96, 97, 98, 99, 100, 101, 102, 103, 104, 105});
}

GAME_TEST(MM8SystemsCombat, NativeIncomingChannelsAndMasterPlateResolveRealMeleeInOneGame) {
    namespace sc = systems_combat;
    ASSERT_NO_FATAL_FAILURE(sc::create(game));
    engine->config->debug.NoDamage.setValue(false);
    auto* random = application->component<EngineRandomComponent>();
    const auto oldRandom = random->captureGameplayState();
    MM_AT_SCOPE_EXIT(random->setType(oldRandom.type); random->restoreGameplayState(oldRandom));
    random->setType(RANDOM_ENGINE_SEQUENTIAL);
    for (size_t channel = 0; channel < sc::resisted.size(); ++channel) {
        for (int high = 0; high < 2; ++high) {
            SCOPED_TRACE(fmt::format("channel={} high={}", channel, high));
            ASSERT_NO_FATAL_FAILURE(sc::resetScene(game));
            Character& hero = pParty->pCharacters[0];
            sc::victim(hero);
            hero.*sc::resisted[channel].resistance = high ? static_cast<int16_t>(65000) : 0;
            ASSERT_NO_FATAL_FAILURE(sc::incoming(game, test, tapes, random, sc::resisted[channel].damage, high ? 4 : 64,
                                                 106 + static_cast<int>(channel) * 2 + high));
        }
    }
    for (int channel = 0; channel < 2; ++channel) {
        ASSERT_NO_FATAL_FAILURE(sc::resetScene(game));
        sc::victim(pParty->pCharacters[0]);
        pParty->pCharacters[0].sResLightBase = pParty->pCharacters[0].sResDarkBase = static_cast<int16_t>(65000);
        // These native incoming channels do not consult the character's Light/Dark words.
        ASSERT_NO_FATAL_FAILURE(sc::incoming(game, test, tapes, random, channel ? DAMAGE_DARK : DAMAGE_LIGHT, 64, 120 + channel));
    }
    for (int plate = 0; plate < 2; ++plate) {
        ASSERT_NO_FATAL_FAILURE(sc::resetScene(game));
        Character& hero = pParty->pCharacters[0];
        sc::victim(hero);
        if (plate) {
            ASSERT_NO_FATAL_FAILURE(sc::equip(hero, sc::nativeType(ITEM_TYPE_ARMOUR, SKILL_PLATE), ITEM_SLOT_ARMOUR));
            hero.setSkillValue(SKILL_PLATE, CombinedSkillValue(7, MASTERY_MASTER));
            ASSERT_GT(hero.GetActualAC(), 0);
        }
        ASSERT_NO_FATAL_FAILURE(sc::incoming(game, test, tapes, random, DAMAGE_PHYSICAL, plate ? 32 : 64, 122 + plate));
    }
    systemsActionsComplete({106, 107, 108, 109, 110, 111, 112, 113, 114, 115, 116, 117, 118, 119, 120, 121, 122, 123});
}

GAME_TEST(MM8SystemsCombat, TwelveNativeEnemyVariantsSettleTheirOriginalExperienceOnceInOneGame) {
    namespace sc = systems_combat;
    ASSERT_NO_FATAL_FAILURE(sc::create(game));
    const std::array<size_t, 2> occupied = {0, 49};
    pParty->pCharacters.setActiveRosterIds(occupied);  // Declared second occupied native owner, not a recruitment claim.
    for (size_t slot = 0; slot < occupied.size(); ++slot) {
        sc::body(pParty->pCharacters[slot]);
        GameUI_ReloadPlayerPortraits(slot, pParty->pCharacters[slot].uCurrentFace);
    }
    Character& hero = pParty->pCharacters[0];
    hero.setSkillValue(SKILL_ARMSMASTER, CombinedSkillValue(63, MASTERY_GRANDMASTER));
    hero._stats[ATTRIBUTE_MIGHT] = 200;
    ASSERT_NO_FATAL_FAILURE(sc::equip(hero, static_cast<ItemId>(10), ITEM_SLOT_MAIN_HAND));
    constexpr std::array<int, 12> monsters = {4, 5, 6, 40, 41, 42, 85, 86, 87, 91, 92, 93};
    for (size_t row = 0; row < monsters.size(); ++row) {
        SCOPED_TRACE(monsters[row]);
        ASSERT_NO_FATAL_FAILURE(sc::resetScene(game));
        hero.timeToRecovery = 0_ticks;
        const auto native = static_cast<MonsterId>(monsters[row]);
        Actor* spawned = game.spawnMonster(sc::ahead(300), native, SPAWN_STATIONARY | SPAWN_NO_RESISTANCES);
        const int actor = spawned->id;
        const auto original = pMonsterStats->infos[native];
        ASSERT_EQ(spawned->hp, original.hp);
        ASSERT_EQ(spawned->monsterInfo.level, original.level);
        ASSERT_EQ(spawned->monsterInfo.exp, original.exp);
        ASSERT_TRUE(
            spawned->buffs[ACTOR_BUFF_PARALYZED].Apply(pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_MASTER, 1, 0, -1));
        const auto prior = sc::experience();
        auto expected = prior;
        for (size_t roster : occupied) expected[roster] += original.exp / 2;
        ASSERT_GT(original.exp / 2, 0);
        auto hp = actorTapes.hp(actor);
        auto state = actorTapes.aiState(actor);
        auto xp = tapes.custom(sc::experience);
        auto gold = tapes.goldWord();
        auto mana = charTapes.mps();
        test.startTaping();
        game.tick();
        for (int attack = 0; attack < 100 && !pActors[actor].IsNotAlive(); ++attack) {
            ASSERT_NO_FATAL_FAILURE(sc::waitReady(game, 0));
            ASSERT_NO_FATAL_FAILURE(sc::select(game, 0));
            game.teleportTo(engine->_currentLoadedMapId, pActors[actor].pos - Vec3f(300, 0, 0), 0);
            game.pointMouseAtActor(actor);
            game.pressAndReleaseKey(PlatformKey::KEY_A);
            game.tick();
        }
        for (int frame = 0; frame < 100 && pActors[actor].aiState == Dying; ++frame) game.tick();
        ASSERT_LT(hp.delta(), 0);
        ASSERT_EQ(pActors[actor].aiState, Dead);
        EXPECT_CONTAINS(state, Dying);
        ASSERT_EQ(xp, tape(prior, expected));
        game.tick(5);  // An already dead actor cannot settle another native XP award on subsequent world updates.
        ASSERT_EQ(xp, tape(prior, expected));
        ASSERT_EQ(gold, tape(gold.front()));
        ASSERT_EQ(mana, tape({17, 17}));
        ASSERT_EQ(pActors[actor].monsterInfo.level, original.level);
        ASSERT_EQ(pActors[actor].monsterInfo.hp, original.hp);
        test.stopTaping();
        systemsAction(124 + static_cast<int>(row),
                      "original native enemy variant dies through real input and settles exact occupied-only XP once");
    }
    systemsActionsComplete({124, 125, 126, 127, 128, 129, 130, 131, 132, 133, 134, 135});
}

GAME_TEST(MM8SystemsCombat, DISABLED_CaptureWeaponImpact) {
    const char *path = std::getenv("MM8_SYSTEMS_CAPTURE_PATH");
    ASSERT_NE(path, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(path));
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    ASSERT_FALSE(application->window()->isVisible());
    namespace sc = systems_combat;
    ASSERT_NO_FATAL_FAILURE(sc::create(game));
    ASSERT_NO_FATAL_FAILURE(sc::resetScene(game));
    auto &hero = pParty->pCharacters[0];
    sc::body(hero);
    if (const char *kind = std::getenv("MM8_SYSTEMS_CAPTURE_KIND"); kind && std::string_view(kind) == "participation") {
        sc::UpperIntegerRollsRandom upper;
        RandomEngine *previous = grng;
        ScopeGuard restore([&] { grng = previous; });
        grng = &upper;
        ASSERT_NO_FATAL_FAILURE(sc::participationScene(game, 5, 4, true));
        for (Character &member : pParty->pCharacters) {
            member.uLevel = 20;
            member.health = member.GetMaxHealth();
            member.mana = member.GetMaxMana();
        }
        auto &blocked = pParty->pCharacters[1];
        blocked.SetCondition(CONDITION_UNCONSCIOUS, 0);
        blocked.health = 0;
        blocked.timeToRecovery = 0_ticks;
        const int actor = sc::target(game, 1200);
        ASSERT_NO_FATAL_FAILURE(sc::enterParticipantTurn(game, 4));
        ASSERT_NO_FATAL_FAILURE(sc::aimAtNativeBody(game, actor));
        const auto &archer = pParty->pCharacters[4];
        const Item descriptor(archer.inventory.entry(ITEM_SLOT_BOW)->itemId);
        const auto copied = captureMM8WorldItem(*archer.inventory.entry(ITEM_SLOT_BOW), mm8::liveInventoryContext());
        auto arrows = tapes.custom(sc::arrowCopies);
        auto hp = actorTapes.hp(actor);
        test.startTaping();
        game.tick();
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
        for (int frame = 0; frame < 200 && hp.delta() == 0; ++frame)
            game.tick();
        EXPECT_EQ(hp, tape(10000, 10000 - descriptor.GetDamageDice() * descriptor.GetDamageRoll() - descriptor.GetDamageMod()));
        const std::vector<std::pair<Pid, MM8ItemRecord>> expected = {{Pid(OBJECT_Character, 49), copied}};
        EXPECT_CONTAINS(arrows, expected);
        EXPECT_TRUE(blocked.conditions.has(CONDITION_UNCONSCIOUS));
        EXPECT_EQ(sc::occupiedQueueSlots(), (std::vector<int>{0, 2, 3, 4}));
        test.stopTaping();
        writeOffscreenCapture(path, drawOffscreenGameFrame(game));
        return;
    }
    if (const char *kind = std::getenv("MM8_SYSTEMS_CAPTURE_KIND"); kind && std::string_view(kind) == "actions") {
        hero.uLevel = 20;
        hero.health = hero.GetMaxHealth();
        hero.mana = hero.GetMaxMana();
        ASSERT_NO_FATAL_FAILURE(sc::equip(hero, static_cast<ItemId>(1), ITEM_SLOT_MAIN_HAND));
        (void)sc::target(game, 1000);
        ASSERT_NO_FATAL_FAILURE(sc::enterPlayerTurn(game));
        ASSERT_NO_FATAL_FAILURE(sc::movementPhase(game));
        ASSERT_EQ(pTurnEngine->uActionPointsLeft, 130);
        const Vec3f before = pParty->pos;
        game.pressKey(PlatformKey::KEY_UP);
        game.tick();
        game.releaseKey(PlatformKey::KEY_UP);
        game.tick();
        ASSERT_EQ(pTurnEngine->turn_stage, TE_MOVEMENT);
        ASSERT_EQ(pTurnEngine->uActionPointsLeft, 104);
        EXPECT_GT(std::hypot(pParty->pos.x - before.x, pParty->pos.y - before.y), 0);
        writeOffscreenCapture(path, drawOffscreenGameFrame(game));
        EXPECT_EQ(pTurnEngine->turn_stage, TE_MOVEMENT);
        EXPECT_EQ(pTurnEngine->uActionPointsLeft, 104);
        return;
    }
    if (const char *kind = std::getenv("MM8_SYSTEMS_CAPTURE_KIND"); kind && std::string_view(kind) == "evasion") {
        hero.uLevel = 20;
        hero.health = hero.GetMaxHealth();
        hero.mana = hero.GetMaxMana();
        hero.setSkillValue(SKILL_UNARMED, CombinedSkillValue(10, MASTERY_GRANDMASTER)); // Historical grant only.
        ASSERT_NO_FATAL_FAILURE(sc::equip(hero, static_cast<ItemId>(1), ITEM_SLOT_MAIN_HAND));
        engine->config->debug.NoDamage.setValue(false);
        const int actor = game.spawnMonster(sc::ahead(1000), static_cast<MonsterId>(145), SPAWN_STATIONARY)->id;
        auto &enemy = pActors[actor];
        enemy.monsterInfo.level = 100;
        enemy.monsterInfo.specialAttackType = SPECIAL_ATTACK_NONE;
        enemy.monsterInfo.attack1MissileType = MONSTER_PROJECTILE_ARROW;
        enemy.monsterInfo.attack1Type = DAMAGE_PHYSICAL;
        enemy.monsterInfo.attack1DamageDiceRolls = enemy.monsterInfo.attack1DamageDiceSides = 1;
        enemy.monsterInfo.attack1DamageBonus = 63;
        enemy.monsterInfo.attack2Chance = 0;
        enemy.monsterInfo.spell1UseChance = enemy.monsterInfo.spell2UseChance = 0;
        sc::EvasionRollsRandom random;
        random.percentile = 9;
        RandomEngine *previous = grng;
        ScopeGuard restore([&] { grng = previous; });
        grng = &random;
        const int health = hero.health;
        for (int frame = 0; frame < 1500 && random.percentileDraws == 0; ++frame)
            game.tick();
        ASSERT_EQ(random.percentileDraws, 1);
        EXPECT_EQ(hero.health, health);
        EXPECT_EQ(engine->_statusBar->get(), localization->format(LSTR_S_EVADES_DAMAGE, hero.name));
        writeOffscreenCapture(path, drawOffscreenGameFrame(game));
        return;
    }
    if (const char *kind = std::getenv("MM8_SYSTEMS_CAPTURE_KIND"); kind && std::string_view(kind) == "armor") {
        bool eligible = false;
        for (int nativeClass = 0; nativeClass < 16; ++nativeClass) {
            hero.classType = *mm8::engineClass(nativeClass);
            if (hero.maxSkillMastery(SKILL_CHAIN) >= MASTERY_GRANDMASTER) {
                eligible = true;
                break;
            }
        }
        ASSERT_TRUE(eligible);
        hero.uLevel = 20;
        ASSERT_NO_FATAL_FAILURE(sc::equip(hero, sc::nativeType(ITEM_TYPE_ARMOUR, SKILL_CHAIN), ITEM_SLOT_ARMOUR));
        hero.setSkillValue(SKILL_CHAIN, CombinedSkillValue(10, MASTERY_GRANDMASTER));
        hero.health = hero.GetMaxHealth();
        const int maximum = hero.health;
        ASSERT_GT(maximum, 43);
        hero.mana = hero.GetMaxMana();
        engine->config->debug.NoDamage.setValue(false);
        const int actor = sc::attacker(game, DAMAGE_PHYSICAL);
        pActors[actor].monsterInfo.attack1DamageBonus = 64;
        sc::UpperIntegerRollsRandom upper;
        RandomEngine *previous = grng;
        ScopeGuard restore([&] { grng = previous; });
        grng = &upper;
        auto hp = charTapes.hp(0);
        test.startTaping();
        game.tick();
        for (int frame = 0; frame < 1500 && hp.delta() == 0; ++frame)
            game.tick();
        EXPECT_EQ(hp, tape(maximum, maximum - 43));
        test.stopTaping();
        pActors[actor].aiState = Removed;
        game.goToInventory(0);
        writeOffscreenCapture(path, drawOffscreenGameFrame(game, true));
        return;
    }
    if (const char *kind = std::getenv("MM8_SYSTEMS_CAPTURE_KIND"); kind && (std::string_view(kind) == "defense" || std::string_view(kind) == "range")) {
        const bool ranged = std::string_view(kind) == "range";
        hero._stats[ATTRIBUTE_ACCURACY] = 13;
        const ItemId id = ranged ? sc::nativeType(ITEM_TYPE_BOW) : static_cast<ItemId>(1);
        ASSERT_NO_FATAL_FAILURE(sc::equip(hero, id, ranged ? ITEM_SLOT_BOW : ITEM_SLOT_MAIN_HAND));
        if (ranged) {
            game.teleportTo(engine->_currentLoadedMapId, pParty->pos, 45);
            hero.setSkillValue(SKILL_BOW, CombinedSkillValue(30, MASTERY_NOVICE));
        }
        const int actor = sc::target(game, ranged ? 2660 : 300);
        pActors[actor].monsterInfo.ac = 40;
        const Item descriptor(id);
        sc::NativeHitDrawsRandom random;
        random.bound = 40 + 2 * (descriptor.GetDamageMod() + (ranged ? 30 : 1)) + 30;
        random.value = 55;
        random.recordImpact = ranged;
        RandomEngine *previous = grng;
        ScopeGuard restore([&] { grng = previous; });
        grng = &random;
        auto hp = actorTapes.hp(actor);
        test.startTaping();
        game.tick();
        game.pointMouseAtActor(actor);
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
        for (int frame = 0; frame < 300 && random.hitDraws == 0; ++frame)
            game.tick();
        EXPECT_EQ(hp, tape(10000, 10000 - descriptor.GetDamageDice() * descriptor.GetDamageRoll() - descriptor.GetDamageMod()));
        EXPECT_EQ(random.hitDraws, 1);
        if (ranged) {
            ASSERT_EQ(random.impactDeltas.size(), 1);
            EXPECT_LT(random.impactDeltas.front().octagonalLength(), 2560);
            EXPECT_GE(random.impactDeltas.front().length(), 2560);
        }
        writeOffscreenCapture(path, drawOffscreenGameFrame(game));
        return;
    }
    ASSERT_NO_FATAL_FAILURE(sc::equip(hero, static_cast<ItemId>(1), ITEM_SLOT_MAIN_HAND));
    hero.inventory.entry(ITEM_SLOT_MAIN_HAND)->specialEnchantment = ITEM_ENCHANTMENT_DRAGON_SLAYING;
    Actor *target = game.spawnMonster(sc::ahead(400), static_cast<MonsterId>(70), SPAWN_DUMMY);
    const int actor = target->id;
    target->hp = target->monsterInfo.hp = 10000;
    target->monsterInfo.ac = 0;
    ASSERT_TRUE(target->buffs[ACTOR_BUFF_PARALYZED].Apply(pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_MASTER, 1, 0, -1));
    const float vertical = target->pos.z + target->height / 2.0f - pParty->pos.z - pParty->eyeLevel;
    game.teleportTo(engine->_currentLoadedMapId, pParty->pos, 90,
        std::lround(std::atan2(vertical, 400.0f) * 180.0f / std::numbers::pi));
    ASSERT_NO_FATAL_FAILURE(sc::select(game, 0));
    sc::UpperIntegerRollsRandom upper;
    RandomEngine *previous = grng;
    ScopeGuard restore([&] { grng = previous; });
    grng = &upper;
    auto health = actorTapes.hp(actor);
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(sc::aimAtNativeBody(game, actor));
    game.pressAndReleaseKey(PlatformKey::KEY_A);
    game.tick();
    EXPECT_EQ(health, tape(10000, 9982));
    EXPECT_GT(hero.timeToRecovery, 0_ticks);
    writeOffscreenCapture(path, drawOffscreenGameFrame(game));
}

GAME_TEST(MM8SystemsCombat, LearningSplitsKillRewardsAcrossEveryPartySizeAndTerminalExclusion) {
    // Kill rewards split among eligible occupied owners before each learned Learning bonus, without crediting inactive owners.
    namespace sc = systems_combat;
    ASSERT_NO_FATAL_FAILURE(sc::create(game));
    ::testing::Test::RecordProperty("initialized_games", 1);
    constexpr std::array<size_t, 5> occupied = {0, 7, 49, 12, 28};
    constexpr std::array<int, 5> learning = {0, 14, 19, 24, 34};
    const std::array<std::array<int, 5>, 5> expected = {{{56, 0, 0, 0, 0}, {28, 31, 0, 0, 0},
        {18, 20, 21, 0, 0}, {14, 15, 16, 17, 0}, {11, 12, 13, 13, 14}}};
    constexpr std::array<Condition, 4> exclusions = {CONDITION_UNCONSCIOUS, CONDITION_DEAD, CONDITION_PETRIFIED, CONDITION_ERADICATED};
    constexpr std::array<int, 5> fourEligible = {14, 15, 16, 17, 18};
    for (size_t row = 0; row < 25; ++row) {
        const size_t count = row < 5 ? row + 1 : 5;
        const int excluded = row < 5 ? -1 : (row - 5) % 5;
        SCOPED_TRACE(fmt::format("party{} exclusion{} row{}", count, excluded, row));
        ASSERT_NO_FATAL_FAILURE(sc::resetScene(game));
        pParty->pCharacters.setActiveRosterIds(std::span(occupied).first(count));
        for (size_t slot = 0; slot < count; ++slot) {
            auto &body = pParty->pCharacters[slot];
            sc::body(body);
            GameUI_ReloadPlayerPortraits(slot, body.uCurrentFace);
            if (slot)
                body.setSkillValue(SKILL_LEARNING, CombinedSkillValue(5, static_cast<Mastery>(slot)));
            ASSERT_EQ(body.learningPercent(), learning[slot]);
        }
        if (excluded >= 0) {
            auto &body = pParty->pCharacters[excluded];
            const Condition condition = exclusions[(row - 5) / 5];
            body.conditions.set(condition, pParty->GetPlayingTime());
            if (condition != CONDITION_PETRIFIED)
                body.health = 0;
        }
        const size_t attacker = excluded == 0 ? 1 : 0;
        auto &hero = pParty->pCharacters[attacker];
        hero.setSkillValue(SKILL_ARMSMASTER, CombinedSkillValue(63, MASTERY_GRANDMASTER));
        hero._stats[ATTRIBUTE_MIGHT] = 200;
        ASSERT_NO_FATAL_FAILURE(sc::equip(hero, static_cast<ItemId>(10), ITEM_SLOT_MAIN_HAND));
        Actor *spawned = game.spawnMonster(sc::ahead(300), static_cast<MonsterId>(4), SPAWN_DUMMY);
        spawned->hp = spawned->monsterInfo.hp = 1;
        ASSERT_EQ(pMonsterStats->infos[static_cast<MonsterId>(4)].exp, 56);
        const int actor = spawned->id;
        const auto before = sc::experience();
        auto after = before;
        for (size_t slot = 0; slot < count; ++slot)
            if (static_cast<int>(slot) != excluded)
                after[occupied[slot]] += excluded >= 0 ? fourEligible[slot] : expected[count - 1][slot];
        auto xp = tapes.custom(sc::experience);
        auto gold = tapes.gold();
        auto state = actorTapes.aiState(actor);
        test.startTaping();
        game.tick();
        for (int attempt = 0; attempt < 12 && !pActors[actor].IsNotAlive(); ++attempt) {
            ASSERT_NO_FATAL_FAILURE(sc::waitReady(game, occupied[attacker]));
            ASSERT_NO_FATAL_FAILURE(sc::select(game, occupied[attacker]));
            game.pointMouseAtActor(actor);
            game.pressAndReleaseKey(PlatformKey::KEY_A);
            game.tick();
        }
        for (int frame = 0; frame < 100 && pActors[actor].aiState == Dying; ++frame)
            game.tick();
        ASSERT_EQ(pActors[actor].aiState, Dead);
        EXPECT_CONTAINS(state, Dying);
        EXPECT_EQ(xp, tape(before, after));
        EXPECT_EQ(gold, tape(gold.front()));
        game.tick(5);
        EXPECT_EQ(xp, tape(before, after));
        test.stopTaping();
    }
}

GAME_TEST(MM8SystemsCombat, NativeKillRewardsPreserveHighBitExperienceAndSaturateAtFourBillion) {
    // Kill XP was narrowed to signed32, erasing a valid high-bit balance instead of retaining the native four-billion cap.
    namespace sc = systems_combat;
    ASSERT_NO_FATAL_FAILURE(sc::create(game));
    ::testing::Test::RecordProperty("initialized_games", 1);
    struct Row { uint64_t before; uint64_t after; };
    constexpr std::array rows = {Row{2147483632, 2147483688}, Row{3999999944, 4000000000},
        Row{3999999990, 4000000000}, Row{4000000000, 4000000000}};
    auto &hero = pParty->pCharacters[0];
    for (const auto &row : rows) {
        SCOPED_TRACE(row.before);
        ASSERT_NO_FATAL_FAILURE(sc::resetScene(game));
        sc::body(hero);
        hero.experience = row.before;
        hero.setSkillValue(SKILL_ARMSMASTER, CombinedSkillValue(63, MASTERY_GRANDMASTER));
        hero._stats[ATTRIBUTE_MIGHT] = 200;
        ASSERT_NO_FATAL_FAILURE(sc::equip(hero, static_cast<ItemId>(10), ITEM_SLOT_MAIN_HAND));
        Actor *spawned = game.spawnMonster(sc::ahead(300), static_cast<MonsterId>(4), SPAWN_DUMMY);
        spawned->hp = spawned->monsterInfo.hp = 1;
        ASSERT_EQ(pMonsterStats->infos[static_cast<MonsterId>(4)].exp, 56);
        const int actor = spawned->id;
        const auto before = sc::experience();
        auto after = before;
        after[0] = row.after;
        const auto expected = row.before == row.after ? tape(before) : tape(before, after);
        auto xp = tapes.custom(sc::experience);
        auto gold = tapes.gold();
        test.startTaping();
        game.tick();
        for (int attempt = 0; attempt < 12 && !pActors[actor].IsNotAlive(); ++attempt) {
            ASSERT_NO_FATAL_FAILURE(sc::waitReady(game, 0));
            ASSERT_NO_FATAL_FAILURE(sc::select(game, 0));
            game.pointMouseAtActor(actor);
            game.pressAndReleaseKey(PlatformKey::KEY_A);
            game.tick();
        }
        for (int frame = 0; frame < 100 && pActors[actor].aiState == Dying; ++frame)
            game.tick();
        ASSERT_EQ(pActors[actor].aiState, Dead);
        EXPECT_EQ(xp, expected);
        EXPECT_EQ(gold, tape(gold.front()));
        game.tick(5);
        EXPECT_EQ(xp, expected);
        test.stopTaping();
    }
}

GAME_TEST(MM8SystemsCombat, NativeHighLuckDoesNotCreateResistanceForUnresistedActualHits) {
    // MM8 used to turn Luck alone into resistance against otherwise unresisted hits.
    namespace sc = systems_combat;
    ASSERT_NO_FATAL_FAILURE(sc::create(game));
    engine->config->debug.NoDamage.setValue(false);
    auto *random = application->component<EngineRandomComponent>();
    const auto oldRandom = random->captureGameplayState();
    ScopeGuard restore([&] { random->setType(oldRandom.type); random->restoreGameplayState(oldRandom); });
    random->setType(RANDOM_ENGINE_SEQUENTIAL);
    ::testing::Test::RecordProperty("initialized_games", 1);
    const std::array channels = {DAMAGE_FIRE, DAMAGE_AIR, DAMAGE_WATER, DAMAGE_EARTH, DAMAGE_SPIRIT,
        DAMAGE_MIND, DAMAGE_BODY, DAMAGE_LIGHT, DAMAGE_DARK, DAMAGE_PHYSICAL, DAMAGE_MAGIC};
    for (DamageType channel : channels) {
        SCOPED_TRACE(std::to_underlying(channel));
        ASSERT_NO_FATAL_FAILURE(sc::resetScene(game));
        auto &hero = pParty->pCharacters[0];
        sc::victim(hero);
        hero.classType = CLASS_MM8_DRAGON; // Native family without innate resistance additions or immunity sentinels.
        hero._stats[ATTRIBUTE_LUCK] = 2000;
        ASSERT_EQ(hero.GetParameterBonus(hero.GetActualLuck()), 30);
        ASSERT_NO_FATAL_FAILURE(sc::nativeIncomingHit(game, test, tapes, random, channel, 64, 5030u));
    }
}

GAME_TEST(MM8SystemsCombat, EveryNativeFormConsumesItsRacialResistanceAndImmunityOnActualHits) {
    const bool previous = engine->config->gameplay.FixMM8VampireMindImmunity.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8VampireMindImmunity.setValue(previous));
    engine->config->gameplay.FixMM8VampireMindImmunity.setValue(false); // Native-off comparator retains the Lich-only negation policy.
    // Racial resistances use ordinary saves, while only Lich negates damage at65000.
    namespace sc = systems_combat;
    ASSERT_NO_FATAL_FAILURE(sc::create(game));
    engine->config->debug.NoDamage.setValue(false);
    auto *random = application->component<EngineRandomComponent>();
    const auto oldRandom = random->captureGameplayState();
    ScopeGuard restore([&] { random->setType(oldRandom.type); random->restoreGameplayState(oldRandom); });
    random->setType(RANDOM_ENGINE_SEQUENTIAL);
    ::testing::Test::RecordProperty("initialized_games", 1);
    constexpr std::array<unsigned, 7> innate = {0x0C00, 0x0C00, 0x0C00, 0x0CC0, 0x033F, 0x0300, 0x03C0};
    int contacts = 0;
    for (int cls = 0; cls < 16; ++cls) {
        for (size_t channel = 0; channel < sc::resisted.size(); ++channel) {
            for (bool high : {false, true}) {
                SCOPED_TRACE(fmt::format("native={} channel={} high={}", cls, channel, high));
                ASSERT_NO_FATAL_FAILURE(sc::resetScene(game));
                auto &hero = pParty->pCharacters[0];
                sc::victim(hero);
                hero.classType = *mm8::engineClass(cls);
                hero._stats[ATTRIBUTE_LUCK] = 13;
                if (high)
                    hero.*sc::resisted[channel].resistance = static_cast<int16_t>(65000);
                const bool sentinel = (channel == 5 && (cls == 1 || cls == 12 || cls == 13)) || (channel == 6 && cls == 1);
                const bool innateResistance = innate[channel] & (1u << cls);
                const int expected = cls == 1 && (high || sentinel) ? 0 : high || sentinel || innateResistance ? 4 : 64;
                ASSERT_NO_FATAL_FAILURE(sc::nativeIncomingHit(game, test, tapes, random, sc::resisted[channel].damage, expected,
                    5000u, sc::IncomingRolls::UPPER_INTEGER_BOUND));
                ++contacts;
            }
        }
    }
    EXPECT_EQ(contacts, 224);
    ::testing::Test::RecordProperty("native_forms", 16);
    ::testing::Test::RecordProperty("actual_contacts", contacts);
}

GAME_TEST(MM8SystemsCombat, EveryNativeFormUsesBareHandsOrItsDragonBoltWithoutSpendingMana) {
    // Dragons use an unresistable primary bolt. Other native forms use weapons or bare hands.
    namespace sc = systems_combat;
    ASSERT_NO_FATAL_FAILURE(sc::create(game));
    auto *random = application->component<EngineRandomComponent>();
    const auto oldRandom = random->captureGameplayState();
    ScopeGuard restore([&] { random->setType(oldRandom.type); random->restoreGameplayState(oldRandom); });
    random->setType(RANDOM_ENGINE_SEQUENTIAL);
    ::testing::Test::RecordProperty("initialized_games", 1);
    for (int cls = 0; cls < 16; ++cls) {
        SCOPED_TRACE(cls);
        ASSERT_NO_FATAL_FAILURE(sc::resetScene(game));
        auto &hero = pParty->pCharacters[0];
        sc::body(hero);
        hero.classType = *mm8::engineClass(cls);
        if (cls >= 14)
            hero.setSkillValue(SKILL_DRAGON_ABILITY, CombinedSkillValue::novice(1));
        const int actor = sc::target(game, 200);
        auto target = actorTapes.hp(actor);
        auto mana = charTapes.mp(0);
        auto recovering = charTapes.isRecovering(0);
        auto xp = tapes.custom(sc::experience);
        random->restoreGameplayState({RANDOM_ENGINE_SEQUENTIAL, {}, 5000u});
        test.startTaping();
        game.tick();
        game.pointMouseAtActor(actor);
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
        for (int frame = 0; frame < 300 && target.back() == target.front(); ++frame)
            game.tick();
        EXPECT_EQ(target.size(), 2);
        EXPECT_LE(target.delta(), cls >= 14 ? -11 : -1);
        EXPECT_GE(target.delta(), cls >= 14 ? -20 : -3);
        EXPECT_EQ(mana, tape(17));
        EXPECT_EQ(recovering, tape(false, true));
        EXPECT_EQ(xp, tape(xp.front()));
        test.stopTaping();
    }
}

GAME_TEST(MM8SystemsCombat, DISABLED_CaptureNativeDragonPrimaryAttack) {
    const char *path = std::getenv("MM8_SYSTEMS_CAPTURE_PATH");
    ASSERT_NE(path, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(path));
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    ASSERT_FALSE(application->window()->isVisible());
    ASSERT_NO_FATAL_FAILURE(systems_combat::create(game));
    auto &hero = pParty->pCharacters[0];
    systems_combat::body(hero);
    hero.classType = CLASS_MM8_GREAT_WYRM;
    hero.setSkillValue(SKILL_DRAGON_ABILITY, CombinedSkillValue::novice(1));
    const int actor = systems_combat::target(game, 900);
    game.pointMouseAtActor(actor);
    game.pressAndReleaseKey(PlatformKey::KEY_A);
    game.tick(3); // The queued primary bolt launches and moves in front of the camera.
    ASSERT_TRUE(std::ranges::any_of(pSpriteObjects, [](const SpriteObject &sprite) {
        return sprite.uObjectDescID && sprite.uSpellID == SPELL_DRAGON_RANGED_ATTACK;
    }));
    ASSERT_EQ(hero.mana, 17);
    writeOffscreenCapture(path, drawOffscreenGameFrame(game, true));
}

GAME_TEST(MM8SystemsCombat, EveryNativeFormUsesOrdinarySpecialConditionSavesEvenAtTheImmunitySentinel) {
    // MM8 uses an ordinary save for racial condition protection, including65000.
    namespace sc = systems_combat;
    ASSERT_NO_FATAL_FAILURE(sc::create(game));
    engine->config->debug.NoDamage.setValue(false);
    auto *random = application->component<EngineRandomComponent>();
    const auto oldRandom = random->captureGameplayState();
    ScopeGuard restore([&] { random->setType(oldRandom.type); random->restoreGameplayState(oldRandom); });
    random->setType(RANDOM_ENGINE_SEQUENTIAL);
    ::testing::Test::RecordProperty("initialized_games", 1);
    struct Save {
        MonsterSpecialAttack attack;
        Condition condition;
    };
    const std::array saves = {Save{SPECIAL_ATTACK_FEAR, CONDITION_FEAR}, Save{SPECIAL_ATTACK_POISON_WEAK, CONDITION_POISON_WEAK}};
    auto delivered = tapes.specialAttacks();
    std::vector<MonsterSpecialAttack> expectedDeliveries;
    int contacts = 0;
    for (int cls = 0; cls < 16; ++cls) {
        for (const auto &save : saves) {
            for (uint32_t seed : {0u, 5000u}) {
                SCOPED_TRACE(fmt::format("native={} attack={} seed={}", cls, std::to_underlying(save.attack), seed));
                ASSERT_NO_FATAL_FAILURE(sc::resetScene(game));
                auto &hero = pParty->pCharacters[0];
                sc::victim(hero);
                hero.classType = *mm8::engineClass(cls);
                const int actor = sc::attacker(game, DAMAGE_PHYSICAL);
                pActors[actor].monsterInfo.attack1DamageBonus = 0;
                pActors[actor].monsterInfo.specialAttackType = save.attack;
                pActors[actor].monsterInfo.specialAttackLevel = 1;
                ASSERT_TRUE(pActors[actor].buffs[ACTOR_BUFF_BLESS].Apply(
                    pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_MASTER, 1000, 0, -1));
                auto affected = tapes.custom([condition = save.condition] { return pParty->pCharacters[0].conditions.has(condition); });
                auto recovery = charTapes.isRecovering(0);
                auto mana = charTapes.mp(0);
                auto inactive = tapes.custom([] {
                    std::vector<Time> result;
                    for (size_t roster = 1; roster < 50; ++roster)
                        for (Condition condition : {CONDITION_FEAR, CONDITION_POISON_WEAK})
                            result.push_back(pParty->pCharacters.rosterAt(roster).conditions.get(condition));
                    return result;
                });
                random->restoreGameplayState({RANDOM_ENGINE_SEQUENTIAL, {}, seed});
                test.startTaping();
                game.tick();
                for (int frame = 0; frame < 1500 && !recovery.back(); ++frame)
                    game.tick();
                test.stopTaping();
                expectedDeliveries.push_back(save.attack);
                EXPECT_EQ(recovery, tape(false, true));
                const bool sentinel = save.attack == SPECIAL_ATTACK_FEAR ? cls == 1 || cls == 12 || cls == 13 : cls == 1;
                if (sentinel && seed == 5000u)
                    EXPECT_EQ(affected, tape(false));
                else
                    EXPECT_EQ(affected, tape(false, true));
                EXPECT_EQ(mana, tape(17));
                EXPECT_EQ(inactive, tape(inactive.front()));
                pActors[actor].aiState = Removed;
                ++contacts;
            }
        }
    }
    const auto observedDeliveries = delivered.flatten();
    EXPECT_EQ(std::vector(observedDeliveries.begin(), observedDeliveries.end()), expectedDeliveries);
    EXPECT_EQ(contacts, 64);
    ::testing::Test::RecordProperty("native_forms", 16);
    ::testing::Test::RecordProperty("actual_condition_contacts", contacts);
}

GAME_TEST(MM8SystemsCombat, NativeSlayingEnchantmentsUseOriginalMonsterKindsOnActualHits) {
    // MM8 slaying weapons classified targets by MM7 creature numbers.
    namespace sc = systems_combat;
    ASSERT_NO_FATAL_FAILURE(sc::create(game));
    ::testing::Test::RecordProperty("initialized_games", 1);
    struct Row { int enchantment; int target; bool slays; };
    constexpr std::array rows = {Row{40, 70, true}, Row{40, 25, false}, Row{64, 49, true}, Row{64, 70, false},
        Row{39, 28, true}, Row{39, 22, false}, Row{63, 73, true}, Row{63, 49, false}};
    int contacts = 0;
    for (int role = 0; role < 3; ++role) {
        for (const auto &row : rows) {
            SCOPED_TRACE(fmt::format("role{} native_enchantment{} target{} slays{}", role, row.enchantment, row.target, row.slays));
            ASSERT_NO_FATAL_FAILURE(sc::resetScene(game));
            auto &hero = pParty->pCharacters[0];
            sc::body(hero);
            const ItemId weapon = role == 0 ? static_cast<ItemId>(1) : role == 1 ? static_cast<ItemId>(21) : sc::nativeType(ITEM_TYPE_BOW);
            const ItemSlot slot = role == 0 ? ITEM_SLOT_MAIN_HAND : role == 1 ? ITEM_SLOT_OFF_HAND : ITEM_SLOT_BOW;
            int otherHand = 0;
            if (role == 1) {
                ASSERT_NO_FATAL_FAILURE(sc::equip(hero, static_cast<ItemId>(1), ITEM_SLOT_MAIN_HAND));
                const auto main = hero.inventory.entry(ITEM_SLOT_MAIN_HAND);
                otherHand = main->GetDamageDice() * main->GetDamageRoll() + main->GetDamageMod();
            }
            ASSERT_NO_FATAL_FAILURE(sc::equip(hero, weapon, slot));
            if (role == 1) {
                ASSERT_GE(hero.maxSkillMastery(SKILL_DAGGER), MASTERY_EXPERT);
                hero.setSkillValue(SKILL_DAGGER, CombinedSkillValue(4, MASTERY_EXPERT));
            }
            hero.inventory.entry(slot)->specialEnchantment = static_cast<ItemEnchantment>(row.enchantment);
            const Item descriptor(weapon);
            const int base = descriptor.GetDamageDice() * descriptor.GetDamageRoll() + descriptor.GetDamageMod();
            const float distance = role == 2 ? 1200 : 400;
            Actor *target = game.spawnMonster(sc::ahead(distance), static_cast<MonsterId>(row.target), SPAWN_DUMMY);
            const int actor = target->id;
            const float vertical = target->pos.z + target->height / 2.0f - pParty->pos.z - pParty->eyeLevel;
            const int pitch = std::lround(std::atan2(vertical, distance) * 180.0f / std::numbers::pi);
            ASSERT_EQ(target->monsterInfo.id, static_cast<MonsterId>(row.target));
            ASSERT_EQ(target->monsterId, static_cast<MonsterId>(row.target));
            target->hp = target->monsterInfo.hp = 10000;
            target->monsterInfo.ac = 0;
            ASSERT_TRUE(target->buffs[ACTOR_BUFF_PARALYZED].Apply(pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_MASTER, 1, 0, -1));
            game.teleportTo(engine->_currentLoadedMapId, pParty->pos, 90, pitch);
            ASSERT_FALSE(pMonsterStats->infos[static_cast<MonsterId>(row.target)].internalName.empty());
            auto damage = actorTapes.hp(actor);
            auto mana = charTapes.mp(0);
            auto ownerHp = charTapes.hp(0);
            auto recovery = charTapes.isRecovering(0);
            auto xp = tapes.custom(sc::experience);
            auto owned = tapes.custom(sc::physicalItems);
            sc::UpperIntegerRollsRandom upper;
            RandomEngine *previous = grng;
            ScopeGuard restore([&] { grng = previous; });
            grng = &upper;
            test.startTaping();
            game.tick();
            ASSERT_NO_FATAL_FAILURE(sc::aimAtNativeBody(game, actor));
            game.pressAndReleaseKey(PlatformKey::KEY_A);
            game.tick();
            for (int frame = 0; frame < 160 && damage.back() == damage.front(); ++frame)
                game.tick();
            ASSERT_LT(damage.delta(), 0);
            EXPECT_EQ(damage, tape(10000, 10000 - base * (row.slays ? 2 : 1) - otherHand));
            EXPECT_CONTAINS(recovery, true);
            EXPECT_EQ(mana, tape(17));
            EXPECT_EQ(ownerHp, tape(10000));
            EXPECT_EQ(xp, tape(xp.front()));
            EXPECT_EQ(owned, tape(owned.front()));
            test.stopTaping();
            ++contacts;
        }
    }
    EXPECT_EQ(contacts, 24);
    ::testing::Test::RecordProperty("actual_native_slaying_contacts", contacts);
}

GAME_TEST(MM8SystemsCombat, NativeDaggerSpearAndHistoricalUnarmedConsumeActualUpperDamageEndpoints) {
    // Master daggers use the selected skill-percent correction in either hand, and native spear occupancy adds one die.
    namespace sc = systems_combat;
    ASSERT_NO_FATAL_FAILURE(sc::create(game));
    struct Row {
        int kind;
        int hands;
        int rank;
        Mastery mastery;
        int percentile;
    };
    std::vector<Row> rows;
    for (int hands : {1, 2})
        for (Mastery mastery : {MASTERY_NOVICE, MASTERY_EXPERT, MASTERY_MASTER, MASTERY_GRANDMASTER})
            for (int rank : {10, 30})
                for (int endpoint : {0, 1})
                    if (hands == 1 || mastery >= MASTERY_EXPERT)
                        rows.push_back({0, hands, rank, mastery, rank - 1 + endpoint});
    for (int offhand : {0, 1, 2})
        rows.push_back({1, offhand, 7, MASTERY_MASTER, 99});
    for (Mastery mastery : {MASTERY_NOVICE, MASTERY_EXPERT, MASTERY_MASTER, MASTERY_GRANDMASTER})
        for (int rank : {10, 30})
            rows.push_back({2, 0, rank, mastery, 99});
    int contacts = 0;
    for (const auto &row : rows) {
        SCOPED_TRACE(fmt::format("kind{} hands{} rank{} mastery{} percentile{}", row.kind, row.hands, row.rank,
            std::to_underlying(row.mastery), row.percentile));
        ASSERT_NO_FATAL_FAILURE(sc::resetScene(game));
        auto &hero = pParty->pCharacters[0];
        sc::body(hero);
        int expected = 0;
        if (row.kind == 0) {
            hero.classType = CLASS_MM8_NOSFERATU;
            const ItemId dagger = static_cast<ItemId>(21);
            ASSERT_GE(hero.maxSkillMastery(SKILL_DAGGER), row.mastery);
            ASSERT_NO_FATAL_FAILURE(sc::equip(hero, dagger, ITEM_SLOT_MAIN_HAND));
            if (row.hands == 2)
                ASSERT_NO_FATAL_FAILURE(sc::equip(hero, dagger, ITEM_SLOT_OFF_HAND));
            hero.setSkillValue(SKILL_DAGGER, CombinedSkillValue(row.rank, row.mastery));
            const Item descriptor(dagger);
            const int base = descriptor.GetDamageDice() * descriptor.GetDamageRoll() + descriptor.GetDamageMod();
            const bool triples = row.mastery >= MASTERY_MASTER && row.percentile < row.rank;
            expected = row.hands * base * (triples ? 3 : 1) + (row.mastery == MASTERY_GRANDMASTER ? row.rank : 0);
        } else if (row.kind == 1) {
            const ItemId spear = static_cast<ItemId>(41);
            ASSERT_NO_FATAL_FAILURE(sc::equip(hero, spear, ITEM_SLOT_MAIN_HAND));
            if (row.hands == 1) {
                ASSERT_NO_FATAL_FAILURE(sc::equip(hero, sc::nativeType(ITEM_TYPE_SHIELD), ITEM_SLOT_OFF_HAND));
            } else if (row.hands == 2) {
                ASSERT_NO_FATAL_FAILURE(sc::equip(hero, static_cast<ItemId>(21), ITEM_SLOT_OFF_HAND));
                hero.setSkillValue(SKILL_SPEAR, CombinedSkillValue(7, MASTERY_MASTER));
                hero.setSkillValue(SKILL_DAGGER, CombinedSkillValue(4, MASTERY_EXPERT));
                const Item dagger(static_cast<ItemId>(21));
                expected += dagger.GetDamageDice() * dagger.GetDamageRoll() + dagger.GetDamageMod();
            }
            const Item descriptor(spear);
            expected += (descriptor.GetDamageDice() + (row.hands == 0 ? 1 : 0)) * descriptor.GetDamageRoll() + descriptor.GetDamageMod();
        } else {
            ASSERT_EQ(hero.maxSkillMastery(SKILL_UNARMED), MASTERY_NONE);
            hero.setSkillValue(SKILL_UNARMED, CombinedSkillValue(row.rank, row.mastery)); // Declared historical learned state.
            expected = 3 + row.rank * (row.mastery == MASTERY_NOVICE ? 0 : row.mastery == MASTERY_EXPERT ? 1 : 2);
        }
        const int actor = sc::target(game, 300);
        ASSERT_NO_FATAL_FAILURE(sc::select(game, 0));
        auto hp = actorTapes.hp(actor);
        auto mana = charTapes.mp(0);
        auto ownerHp = charTapes.hp(0);
        auto recovery = charTapes.isRecovering(0);
        auto xp = tapes.custom(sc::experience);
        auto items = tapes.custom(sc::physicalItems);
        sc::PercentileRollsRandom random;
        random.percentile = row.percentile;
        RandomEngine *previous = grng;
        ScopeGuard restore([&] { grng = previous; });
        grng = &random;
        test.startTaping();
        game.tick();
        game.pointMouseAtActor(actor);
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
        EXPECT_EQ(hp, tape(10000, 10000 - expected));
        EXPECT_CONTAINS(recovery, true);
        EXPECT_EQ(mana, tape(17));
        EXPECT_EQ(ownerHp, tape(10000));
        EXPECT_EQ(xp, tape(xp.front()));
        EXPECT_EQ(items, tape(items.front()));
        test.stopTaping();
        ++contacts;
    }
    EXPECT_EQ(contacts, 39);
    ::testing::Test::RecordProperty("initialized_games", 1);
    ::testing::Test::RecordProperty("actual_physical_endpoint_contacts", contacts);
}

GAME_TEST(MM8SystemsCombat, EveryNativeWandUsesItsOriginalSpellChargeAndActualEffectInOneGame) {
    // Every native wand spends one charge for its own original spell, with no learned-school or mana prerequisite.
    namespace sc = systems_combat;
    ASSERT_NO_FATAL_FAILURE(sc::create(game));
    int contacts = 0;
    for (int nativeItem = 152; nativeItem <= 176; ++nativeItem) {
        SCOPED_TRACE(nativeItem);
        ASSERT_NO_FATAL_FAILURE(sc::resetScene(game));
        auto &hero = pParty->pCharacters[0];
        sc::body(hero);
        const ItemId id = static_cast<ItemId>(nativeItem);
        Item wand;
        mm8::setItemIdIntoNull(&wand, id, std::to_underlying(ITEM_IDENTIFIED));
        ASSERT_EQ(wand.type(), ITEM_TYPE_WAND);
        ASSERT_TRUE(hero.CanEquip_RaceAndAlignmentCheck(id));
        wand.numCharges = wand.maxCharges = 5;
        ASSERT_TRUE(hero.inventory.tryEquip(ITEM_SLOT_MAIN_HAND, wand, {id, mm8::liveInventoryContext().definition(id).footprint}));
        const int nativeSpell = mm8::executable().i32(0x4F72C4 + 4 * (nativeItem - 152));
        const auto expectedSpell = mm8::engineSpell(nativeSpell);
        ASSERT_TRUE(expectedSpell);
        ASSERT_EQ(mm8::spellForWand(id), *expectedSpell);
        ASSERT_FALSE(hero.knowsSpell(*expectedSpell));
        const int actor = sc::target(game, 200);
        pActors[actor].buffs[ACTOR_BUFF_PARALYZED].Reset();
        ASSERT_NO_FATAL_FAILURE(sc::select(game, 0));
        auto hp = actorTapes.hp(actor);
        auto effect = tapes.custom([actor, expectedSpell] {
            const auto &target = pActors[actor];
            switch (*expectedSpell) {
            case SPELL_EARTH_STUN: return target.aiState == InPain && target.velocity.length() > 20;
            case SPELL_MIND_BERSERK: return target.buffs[ACTOR_BUFF_BERSERK].Active();
            case SPELL_LIGHT_PARALYZE: return target.buffs[ACTOR_BUFF_PARALYZED].Active();
            case SPELL_DARK_SHRINKING_RAY: return target.buffs[ACTOR_BUFF_SHRINK].Active();
            default: return target.hp < 10000;
            }
        });
        auto mana = charTapes.mp(0);
        auto recovery = charTapes.isRecovering(0);
        auto charges = tapes.custom([] { return pParty->pCharacters[0].inventory.entry(ITEM_SLOT_MAIN_HAND)->numCharges; });
        auto known = tapes.custom([expectedSpell] { return pParty->pCharacters[0].knowsSpell(*expectedSpell); });
        const Pid caster = mm8::worldCharacterSource(pParty->pCharacters, 0);
        auto spells = tapes.custom([caster] {
            AccessibleVector<SpellId> result;
            for (const auto &sprite : pSpriteObjects)
                if (sprite.uObjectDescID && sprite.spriteId != SPRITE_NULL && sprite.uSpellID != SPELL_NONE && sprite.spell_caster_pid == caster)
                    result.push_back(sprite.uSpellID);
            return result;
        });
        sc::UpperIntegerRollsRandom upper;
        RandomEngine *previous = grng;
        ScopeGuard restore([&] { grng = previous; });
        grng = &upper;
        test.startTaping();
        game.tick();
        game.pointMouseAtActor(actor);
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
        for (int frame = 0; frame < 300 && !effect.back(); ++frame)
            game.tick();
        EXPECT_CONTAINS(effect, true);
        const bool control = *expectedSpell == SPELL_EARTH_STUN || *expectedSpell == SPELL_MIND_BERSERK ||
            *expectedSpell == SPELL_LIGHT_PARALYZE || *expectedSpell == SPELL_DARK_SHRINKING_RAY;
        if (control)
            EXPECT_EQ(hp, tape(10000));
        else
            EXPECT_LT(hp.delta(), 0);
        EXPECT_EQ(charges, tape(5, 4));
        EXPECT_EQ(mana, tape(17));
        EXPECT_EQ(known, tape(false));
        EXPECT_CONTAINS(recovery, true);
        const auto observed = spells.flatten();
        if (!control && *expectedSpell != SPELL_SPIRIT_SPIRIT_LASH)
            EXPECT_CONTAINS(observed, *expectedSpell);
        EXPECT_TRUE(std::ranges::all_of(observed, [expectedSpell](SpellId spell) { return spell == *expectedSpell; }));
        test.stopTaping();
        ++contacts;
    }
    EXPECT_EQ(contacts, 25);
    ::testing::Test::RecordProperty("initialized_games", 1);
    ::testing::Test::RecordProperty("actual_native_wand_contacts", contacts);
}

GAME_TEST(MM8SystemsCombat, NativeItemsHaveNoBlasterSkillAndMm7AncientNumbersStillShootNativeArrows) {
    // Native bow identities that share MM7's blaster numbers still occupy the bow slot and launch ordinary arrows.
    namespace sc = systems_combat;
    ASSERT_NO_FATAL_FAILURE(sc::create(game));
    for (ItemId id : pItemTable->items.indices())
        EXPECT_NE(pItemTable->items[id].skill, SKILL_BLASTER) << std::to_underlying(id);
    int contacts = 0;
    for (int nativeItem : {64, 65}) {
        SCOPED_TRACE(nativeItem);
        ASSERT_NO_FATAL_FAILURE(sc::resetScene(game));
        auto &hero = pParty->pCharacters[0];
        sc::body(hero);
        const ItemId id = static_cast<ItemId>(nativeItem);
        const Item descriptor(id);
        ASSERT_EQ(descriptor.type(), ITEM_TYPE_BOW);
        ASSERT_NO_FATAL_FAILURE(sc::equip(hero, id, ITEM_SLOT_BOW));
        ASSERT_FALSE(hero.inventory.entry(ITEM_SLOT_MAIN_HAND));
        const int actor = sc::target(game, 1200);
        ASSERT_NO_FATAL_FAILURE(sc::select(game, 0));
        auto hp = actorTapes.hp(actor);
        auto mana = charTapes.mp(0);
        auto items = tapes.custom(sc::physicalItems);
        auto arrows = tapes.custom([] {
            return std::ranges::any_of(pSpriteObjects, [](const auto &sprite) {
                return sprite.uObjectDescID && sprite.uSpellID == SPELL_BOW_ARROW;
            });
        });
        auto blasters = tapes.custom([] {
            return std::ranges::any_of(pSpriteObjects, [](const auto &sprite) {
                return sprite.uObjectDescID && sprite.uSpellID == SPELL_BLASTER_PROJECTILE;
            });
        });
        sc::UpperIntegerRollsRandom upper;
        RandomEngine *previous = grng;
        ScopeGuard restore([&] { grng = previous; });
        grng = &upper;
        test.startTaping();
        game.tick();
        game.pointMouseAtActor(actor);
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
        for (int frame = 0; frame < 160 && hp.delta() == 0; ++frame)
            game.tick();
        const int expected = descriptor.GetDamageDice() * descriptor.GetDamageRoll() + descriptor.GetDamageMod();
        EXPECT_EQ(hp, tape(10000, 10000 - expected));
        EXPECT_CONTAINS(arrows, true);
        EXPECT_EQ(blasters, tape(false));
        EXPECT_EQ(mana, tape(17));
        EXPECT_EQ(items, tape(items.front()));
        test.stopTaping();
        ++contacts;
    }
    ::testing::Test::RecordProperty("initialized_games", 1);
    ::testing::Test::RecordProperty("actual_nonblaster_arrow_contacts", contacts);
}

GAME_TEST(MM8SystemsCombat, NativeMaceSharingMm7BowNumberDoesNotChangeArrowArt) {
    // A native mace equipped alongside a bow made its arrows look like Ice Bolts.
    auto &fix = engine->config->gameplay.FixMM8BowProjectile;
    const bool initial = fix.value();
    ScopeGuard restoreFix([&] { fix.setValue(initial); });
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        fix.setValue(fixed);
        namespace sc = systems_combat;
        ASSERT_NO_FATAL_FAILURE(sc::create(game));
        ASSERT_NO_FATAL_FAILURE(sc::resetScene(game));
        Character &hero = pParty->pCharacters[0];
        sc::body(hero);
        const ItemId mace = static_cast<ItemId>(510);
        const ItemId bow = static_cast<ItemId>(64);
        ASSERT_EQ(Item(mace).skill(), SKILL_MACE);
        ASSERT_EQ(Item(bow).type(), ITEM_TYPE_BOW);
        ASSERT_NO_FATAL_FAILURE(sc::equip(hero, mace, ITEM_SLOT_MAIN_HAND));
        ASSERT_NO_FATAL_FAILURE(sc::equip(hero, bow, ITEM_SLOT_BOW));
        const int actor = sc::target(game, 1200);
        ASSERT_NO_FATAL_FAILURE(sc::select(game, 0));
        auto projectiles = tapes.custom([] {
            std::vector<SpriteId> result;
            for (const SpriteObject &sprite : pSpriteObjects)
                if (sprite.uObjectDescID && sprite.uSpellID == SPELL_BOW_ARROW)
                    result.push_back(pObjectTable->pObjects[sprite.uObjectDescID].uObjectID);
            return result;
        });
        auto hp = actorTapes.hp(actor);
        auto mana = charTapes.mp(0);
        auto items = tapes.custom(sc::physicalItems);
        sc::UpperIntegerRollsRandom rolls;
        RandomEngine *previous = grng;
        ScopeGuard restore([&] { grng = previous; });
        grng = &rolls;
        test.startTaping();
        game.tick();
        game.pointMouseAtActor(actor);
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
        for (int frame = 0; frame < 160 && hp.delta() == 0; ++frame)
            game.tick();
        EXPECT_EQ(projectiles, tape(std::vector<SpriteId>{}, std::vector{fixed ? SPRITE_PROJECTILE_ARROW : SPRITE_SPELL_WATER_ICE_BOLT}, std::vector<SpriteId>{}));
        EXPECT_LT(hp.delta(), 0);
        EXPECT_EQ(mana, tape(17));
        EXPECT_EQ(items, tape(items.front()));
        test.stopTaping();
    }
}

GAME_TEST(MM8SystemsCombat, NativeMeleeEqualityHitsAcrossNaturalHalvedAndBuffedArmorWithoutChangingOtherOwners) {
    // MM8 missed at equality even though the original hit predicate rejects only a roll below its threshold.
    namespace sc = systems_combat;
    ASSERT_NO_FATAL_FAILURE(sc::create(game));
    int trials = 0;
    for (bool halved : {false, true}) {
        for (int buffed = 0; buffed < 5; ++buffed) {
            for (bool equal : {false, true}) {
                SCOPED_TRACE(fmt::format("halved{} buffed{} equality{}", halved, buffed, equal));
                ASSERT_NO_FATAL_FAILURE(sc::resetScene(game));
                auto &hero = pParty->pCharacters[0];
                sc::body(hero);
                hero._stats[ATTRIBUTE_ACCURACY] = 13;
                ASSERT_NO_FATAL_FAILURE(sc::equip(hero, static_cast<ItemId>(1), ITEM_SLOT_MAIN_HAND));
                const Item descriptor(static_cast<ItemId>(1));
                const int nativeAttack = descriptor.GetDamageMod() + 1;
                ASSERT_EQ(hero.GetActualAttack(false), nativeAttack);
                const int actor = sc::target(game, 300);
                auto &target = pActors[actor];
                target.monsterInfo.ac = 40;
                if (halved)
                    ASSERT_TRUE(target.buffs[ACTOR_BUFF_HALVED_ARMOR].Apply(pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_MASTER, 1, 0, -1));
                if (buffed)
                    ASSERT_TRUE(target.buffs[ACTOR_BUFF_SHIELD].Apply(pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_MASTER, 7, 0, -1));
                if (buffed == 1 || buffed == 2)
                    ASSERT_TRUE(target.buffs[ACTOR_BUFF_HOUR_OF_POWER].Apply(pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_MASTER, 99, 0, -1));
                if (buffed == 2 || buffed == 3)
                    ASSERT_TRUE(target.buffs[ACTOR_BUFF_STONESKIN].Apply(pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_MASTER, 21, 0, -1));
                const int nativeArmor = (halved ? 20 : 40) + (buffed == 1 ? 7 : buffed == 2 || buffed == 3 ? 21 : 0);
                const int threshold = nativeArmor + 15;
                sc::NativeHitDrawsRandom random;
                random.bound = nativeArmor + 2 * nativeAttack + 30;
                random.value = threshold - (equal ? 0 : 1);
                RandomEngine *previous = grng;
                ScopeGuard restore([&] { grng = previous; });
                grng = &random;
                auto hp = actorTapes.hp(actor);
                auto mana = charTapes.mp(0);
                auto ownerHp = charTapes.hp(0);
                auto recovery = charTapes.isRecovering(0);
                auto xp = tapes.custom(sc::experience);
                auto items = tapes.custom(sc::physicalItems);
                auto draws = tapes.custom([&random] { return random.hitDraws; });
                test.startTaping();
                game.tick();
                game.pointMouseAtActor(actor);
                game.pressAndReleaseKey(PlatformKey::KEY_A);
                game.tick();
                EXPECT_EQ(draws, tape(0, 1));
                EXPECT_EQ(hp, equal ? tape(10000, 9991) : tape(10000));
                EXPECT_CONTAINS(recovery, true);
                EXPECT_EQ(mana, tape(17));
                EXPECT_EQ(ownerHp, tape(10000));
                EXPECT_EQ(xp, tape(xp.front()));
                EXPECT_EQ(items, tape(items.front()));
                test.stopTaping();
                ++trials;
            }
        }
    }
    EXPECT_EQ(trials, 20);
    ::testing::Test::RecordProperty("initialized_games", 1);
    ::testing::Test::RecordProperty("native_hit_boundary_trials", trials);
}

GAME_TEST(MM8SystemsCombat, NativeArmorMasteriesKeepOriginalReductionAndActualACAcrossWornBrokenAndBackpackOwners) {
    // Native Chain uses its stored floating multiplier, including the high-damage endpoints that differ from two thirds.
    namespace sc = systems_combat;
    ASSERT_NO_FATAL_FAILURE(sc::create(game));
    engine->config->debug.NoDamage.setValue(false);
    struct Row { Skill skill; Mastery mastery; int state; int damage; };
    std::vector<Row> rows;
    for (Skill skill : {SKILL_LEATHER, SKILL_CHAIN, SKILL_PLATE})
        for (Mastery mastery : {MASTERY_NOVICE, MASTERY_EXPERT, MASTERY_MASTER, MASTERY_GRANDMASTER})
            for (int state : {0, 1, 2})
                for (int damage : {64, 65, 30000})
                    rows.push_back({skill, mastery, state, damage});
    for (int damage : {64, 65, 30000})
        rows.push_back({SKILL_INVALID, MASTERY_NONE, -1, damage});
    const auto &exe = mm8::executable();
    const float plate = std::bit_cast<float>(exe.u32(exe.u32(0x48EA75)));
    const float chain = std::bit_cast<float>(exe.u32(exe.u32(0x48EA91)));
    ASSERT_GT(plate, 0.0f);
    ASSERT_GT(chain, plate);
    ASSERT_LT(chain, 1.0f);
    int contacts = 0;
    for (const auto &row : rows) {
        SCOPED_TRACE(fmt::format("skill{} mastery{} state{} damage{}", std::to_underlying(row.skill),
            std::to_underlying(row.mastery), row.state, row.damage));
        ASSERT_NO_FATAL_FAILURE(sc::resetScene(game));
        auto &hero = pParty->pCharacters[0];
        sc::victim(hero);
        hero.health = 200000;
        hero.sACModifier = 0;
        int expectedAC = 0;
        int expectedDamage = row.damage;
        if (row.skill != SKILL_INVALID) {
            bool eligible = false;
            for (int nativeClass = 0; nativeClass < 16; ++nativeClass) {
                hero.classType = *mm8::engineClass(nativeClass);
                if (hero.maxSkillMastery(row.skill) >= row.mastery) {
                    eligible = true;
                    break;
                }
            }
            ASSERT_TRUE(eligible);
            hero.setSkillValue(row.skill, CombinedSkillValue(10, row.mastery));
            const ItemId id = sc::nativeType(ITEM_TYPE_ARMOUR, row.skill);
            Item armor;
            mm8::setItemIdIntoNull(&armor, id, std::to_underlying(ITEM_IDENTIFIED));
            ASSERT_TRUE(hero.CanEquip_RaceAndAlignmentCheck(id));
            const auto geometry = InventoryItemGeometry{id, mm8::liveInventoryContext().definition(id).footprint};
            if (row.state == 1)
                armor.SetBroken();
            if (row.state == 2) {
                ASSERT_TRUE(hero.inventory.tryAdd(armor, geometry));
            } else {
                ASSERT_TRUE(hero.inventory.tryEquip(ITEM_SLOT_ARMOUR, armor, geometry));
            }
            if (row.state == 0) {
                expectedAC = armor.GetDamageDice() + armor.GetDamageMod() +
                    10 * (row.skill == SKILL_LEATHER && row.mastery >= MASTERY_MASTER ? 2 : 1);
                if (row.skill == SKILL_PLATE && row.mastery >= MASTERY_MASTER)
                    expectedDamage = static_cast<int>(static_cast<double>(row.damage) * plate);
                if (row.skill == SKILL_CHAIN && row.mastery == MASTERY_GRANDMASTER)
                    expectedDamage = static_cast<int>(static_cast<double>(row.damage) * chain);
            }
        }
        ASSERT_EQ(hero.GetActualAC(), expectedAC);
        const int actor = sc::attacker(game, DAMAGE_PHYSICAL);
        auto &enemy = pActors[actor];
        enemy.monsterInfo.attack1DamageDiceRolls = row.damage == 30000 ? 120 : 1;
        enemy.monsterInfo.attack1DamageDiceSides = row.damage == 30000 ? 250 : 1;
        enemy.monsterInfo.attack1DamageBonus = row.damage == 30000 ? 0 : row.damage - 1;
        auto hp = charTapes.hp(0);
        auto mana = charTapes.mp(0);
        auto ac = tapes.custom([] { return pParty->pCharacters[0].GetActualAC(); });
        auto xp = tapes.custom(sc::experience);
        auto items = tapes.custom(sc::physicalItems);
        auto windup = actorTapes.aiState(actor);
        auto inactive = tapes.custom([] {
            std::vector<std::pair<int, int>> result;
            for (size_t roster = 1; roster < 50; ++roster) {
                const auto &owner = pParty->pCharacters.rosterAt(roster);
                result.emplace_back(owner.health, owner.mana);
            }
            return result;
        });
        sc::UpperIntegerRollsRandom upper;
        RandomEngine *previous = grng;
        ScopeGuard restore([&] { grng = previous; });
        grng = &upper;
        test.startTaping();
        game.tick();
        for (int frame = 0; frame < 1500 && hp.delta() == 0; ++frame)
            game.tick();
        ASSERT_LT(hp.delta(), 0);
        EXPECT_EQ(hp, tape(200000, 200000 - expectedDamage));
        EXPECT_CONTAINS(windup, AttackingMelee);
        EXPECT_EQ(ac, tape(expectedAC));
        EXPECT_EQ(mana, tape(17));
        EXPECT_EQ(xp, tape(xp.front()));
        EXPECT_EQ(items, tape(items.front()));
        EXPECT_EQ(inactive, tape(inactive.front()));
        test.stopTaping();
        ++contacts;
    }
    EXPECT_EQ(contacts, 111);
    ::testing::Test::RecordProperty("initialized_games", 1);
    ::testing::Test::RecordProperty("native_armor_actual_contacts", contacts);
}

GAME_TEST(MM8SystemsCombat, NativeRangedHitThresholdsUseActualArrowDistanceAndIgnorePersonalFate) {
    namespace sc = systems_combat;
    ASSERT_NO_FATAL_FAILURE(sc::create(game));
    int trials = 0;
    for (int distance : {1000, 3200}) {
        for (bool fate : {false, true}) {
            for (bool equal : {false, true}) {
                SCOPED_TRACE(fmt::format("distance{} fate{} equality{}", distance, fate, equal));
                ASSERT_NO_FATAL_FAILURE(sc::resetScene(game));
                auto &hero = pParty->pCharacters[0];
                sc::body(hero);
                hero._stats[ATTRIBUTE_ACCURACY] = 13;
                const ItemId bow = sc::nativeType(ITEM_TYPE_BOW);
                ASSERT_NO_FATAL_FAILURE(sc::equip(hero, bow, ITEM_SLOT_BOW));
                hero.setSkillValue(SKILL_BOW, CombinedSkillValue(30, MASTERY_NOVICE));
                const Item descriptor(bow);
                const int nativeAttack = descriptor.GetDamageMod() + 30;
                ASSERT_EQ(hero.GetRangedAttack(), nativeAttack);
                if (fate)
                    ASSERT_TRUE(hero.pCharacterBuffs[CHARACTER_BUFF_FATE].Apply(pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_NOVICE, 1000, 0, 0));
                const int actor = sc::target(game, distance);
                pActors[actor].monsterInfo.ac = 40;
                sc::NativeHitDrawsRandom random;
                random.bound = 40 + 2 * nativeAttack + 30;
                const int threshold = distance < 2560 ? 55 : 82;
                random.value = threshold - (equal ? 0 : 1);
                ASSERT_LT(random.value, random.bound);
                RandomEngine *previous = grng;
                ScopeGuard restore([&] { grng = previous; });
                grng = &random;
                auto hp = actorTapes.hp(actor);
                auto mana = charTapes.mp(0);
                auto ownerHp = charTapes.hp(0);
                auto xp = tapes.custom(sc::experience);
                auto items = tapes.custom(sc::physicalItems);
                auto draws = tapes.custom([&random] { return random.hitDraws; });
                auto arrows = tapes.custom([] {
                    return std::ranges::any_of(pSpriteObjects, [](const auto &sprite) {
                        return sprite.uObjectDescID && sprite.uSpellID == SPELL_BOW_ARROW;
                    });
                });
                test.startTaping();
                game.tick();
                game.pointMouseAtActor(actor);
                game.pressAndReleaseKey(PlatformKey::KEY_A);
                game.tick();
                for (int frame = 0; frame < 300 && random.hitDraws == 0; ++frame)
                    game.tick();
                EXPECT_EQ(draws, tape(0, 1));
                const int damage = descriptor.GetDamageDice() * descriptor.GetDamageRoll() + descriptor.GetDamageMod();
                EXPECT_EQ(hp, equal ? tape(10000, 10000 - damage) : tape(10000));
                EXPECT_CONTAINS(arrows, true);
                EXPECT_EQ(hero.pCharacterBuffs[CHARACTER_BUFF_FATE].Active(), fate);
                EXPECT_EQ(mana, tape(17));
                EXPECT_EQ(ownerHp, tape(10000));
                EXPECT_EQ(xp, tape(xp.front()));
                EXPECT_EQ(items, tape(items.front()));
                test.stopTaping();
                ++trials;
            }
        }
    }
    EXPECT_EQ(trials, 8);
    ::testing::Test::RecordProperty("initialized_games", 1);
    ::testing::Test::RecordProperty("actual_native_ranged_boundaries", trials);
}

GAME_TEST(MM8SystemsCombat, NativeIncomingHitUsesStrictPlusOneBoundaryAndConsumesOnlyMonsterFate) {
    namespace sc = systems_combat;
    ASSERT_NO_FATAL_FAILURE(sc::create(game));
    engine->config->debug.NoDamage.setValue(false);
    int trials = 0;
    for (int buffs = 0; buffs < 5; ++buffs) {
        for (bool above : {false, true}) {
            SCOPED_TRACE(fmt::format("buffs{} above{}", buffs, above));
            ASSERT_NO_FATAL_FAILURE(sc::resetScene(game));
            auto &hero = pParty->pCharacters[0];
            sc::victim(hero);
            hero.sACModifier = 40;
            ASSERT_EQ(hero.GetActualAC(), 40);
            ASSERT_TRUE(hero.pCharacterBuffs[CHARACTER_BUFF_FATE].Apply(pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_NOVICE, 1000, 0, 0));
            const int actor = sc::attacker(game, DAMAGE_PHYSICAL);
            auto &enemy = pActors[actor];
            if (buffs == 1 || buffs == 2 || buffs == 4)
                ASSERT_TRUE(enemy.buffs[ACTOR_BUFF_HOUR_OF_POWER].Apply(pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_NOVICE, buffs == 4 ? 21 : 7, 0, 0));
            if (buffs >= 2)
                ASSERT_TRUE(enemy.buffs[ACTOR_BUFF_BLESS].Apply(pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_NOVICE, buffs == 4 ? 7 : 21, 0, 0));
            if (buffs >= 3)
                ASSERT_TRUE(enemy.buffs[ACTOR_BUFF_FATE].Apply(pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_NOVICE, 9, 0, 0));
            const int bonus = buffs == 0 ? 0 : buffs == 1 ? 7 : buffs == 2 ? 21 : 30;
            sc::NativeHitDrawsRandom random;
            random.bound = 250;
            random.value = 45 - bonus - 1 + (above ? 1 : 0);
            RandomEngine *previous = grng;
            ScopeGuard restore([&] { grng = previous; });
            grng = &random;
            auto hp = charTapes.hp(0);
            auto mana = charTapes.mp(0);
            auto xp = tapes.custom(sc::experience);
            auto items = tapes.custom(sc::physicalItems);
            auto draws = tapes.custom([&random] { return random.hitDraws; });
            auto windup = actorTapes.aiState(actor);
            test.startTaping();
            game.tick();
            for (int frame = 0; frame < 1500 && random.hitDraws == 0; ++frame)
                game.tick();
            EXPECT_EQ(draws, tape(0, 1));
            EXPECT_CONTAINS(windup, AttackingMelee);
            const int damage = 64 + (buffs == 4 ? 21 : buffs == 1 || buffs == 2 ? 7 : 0);
            EXPECT_EQ(hp, above ? tape(10000, 10000 - damage) : tape(10000));
            EXPECT_TRUE(enemy.buffs[ACTOR_BUFF_FATE].Inactive());
            EXPECT_TRUE(hero.pCharacterBuffs[CHARACTER_BUFF_FATE].Active());
            EXPECT_EQ(mana, tape(17));
            EXPECT_EQ(xp, tape(xp.front()));
            EXPECT_EQ(items, tape(items.front()));
            test.stopTaping();
            ++trials;
        }
    }
    EXPECT_EQ(trials, 10);
    ::testing::Test::RecordProperty("initialized_games", 1);
    ::testing::Test::RecordProperty("actual_native_incoming_boundaries", trials);
}

GAME_TEST(MM8SystemsCombat, HistoricalGrandmasterUnarmedEvadesArrowsAtRankBoundaryButNeverNativeMelee) {
    // Original MM8 checks retained Unarmed only for arrows. Its melee consumer has no evasion branch.
    namespace sc = systems_combat;
    ASSERT_NO_FATAL_FAILURE(sc::create(game));
    engine->config->debug.NoDamage.setValue(false);
    int trials = 0;
    for (bool arrow : {false, true}) {
        for (Mastery mastery : {MASTERY_MASTER, MASTERY_GRANDMASTER}) {
            for (int percentile : {9, 10}) {
                SCOPED_TRACE(fmt::format("arrow{} mastery{} percentile{}", arrow, std::to_underlying(mastery), percentile));
                ASSERT_NO_FATAL_FAILURE(sc::resetScene(game));
                auto &hero = pParty->pCharacters[0];
                sc::victim(hero);
                hero.sACModifier = 0;
                ASSERT_EQ(hero.maxSkillMastery(SKILL_UNARMED), MASTERY_NONE);
                hero.setSkillValue(SKILL_UNARMED, CombinedSkillValue(10, mastery));
                ASSERT_NO_FATAL_FAILURE(sc::equip(hero, static_cast<ItemId>(1), ITEM_SLOT_MAIN_HAND));
                ASSERT_EQ(hero.getActualSkillValue(SKILL_UNARMED), CombinedSkillValue(10, mastery));
                int actor;
                if (arrow) {
                    actor = game.spawnMonster(sc::ahead(1000), static_cast<MonsterId>(145), SPAWN_STATIONARY)->id;
                    auto &enemy = pActors[actor];
                    enemy.monsterInfo.level = 100;
                    enemy.monsterInfo.specialAttackType = SPECIAL_ATTACK_NONE;
                    enemy.monsterInfo.attack1MissileType = MONSTER_PROJECTILE_ARROW;
                    enemy.monsterInfo.attack1Type = DAMAGE_PHYSICAL;
                    enemy.monsterInfo.attack1DamageDiceRolls = enemy.monsterInfo.attack1DamageDiceSides = 1;
                    enemy.monsterInfo.attack1DamageBonus = 63;
                    enemy.monsterInfo.attack2Chance = 0;
                    enemy.monsterInfo.spell1UseChance = enemy.monsterInfo.spell2UseChance = 0;
                } else {
                    actor = sc::attacker(game, DAMAGE_PHYSICAL);
                }
                sc::EvasionRollsRandom random;
                random.percentile = percentile;
                RandomEngine *previous = grng;
                ScopeGuard restore([&] { grng = previous; });
                grng = &random;
                const bool evade = arrow && mastery == MASTERY_GRANDMASTER && percentile < 10;
                auto hp = charTapes.hp(0);
                auto mana = charTapes.mp(0);
                auto xp = tapes.custom(sc::experience);
                auto items = tapes.custom(sc::physicalItems);
                auto windup = actorTapes.aiState(actor);
                auto status = tapes.statusBar();
                auto arrows = tapes.custom([actor] {
                    return std::ranges::any_of(pSpriteObjects, [actor](const auto &sprite) {
                        return sprite.uObjectDescID && sprite.spriteId == SPRITE_PROJECTILE_ARROW && sprite.spell_caster_pid == Pid::actor(actor);
                    });
                });
                test.startTaping();
                game.tick();
                for (int frame = 0; frame < 1500 && hp.delta() == 0 && !(random.percentileDraws && mastery == MASTERY_GRANDMASTER); ++frame)
                    game.tick();
                EXPECT_CONTAINS(windup, arrow ? AttackingRanged1 : AttackingMelee);
                EXPECT_EQ(hp, evade ? tape(10000) : tape(10000, 9936));
                EXPECT_EQ(random.percentileDraws, arrow && mastery == MASTERY_GRANDMASTER ? 1 : 0);
                if (evade)
                    EXPECT_CONTAINS(status, localization->format(LSTR_S_EVADES_DAMAGE, hero.name));
                if (arrow)
                    EXPECT_CONTAINS(arrows, true);
                EXPECT_EQ(mana, tape(17));
                EXPECT_EQ(xp, tape(xp.front()));
                EXPECT_EQ(items, tape(items.front()));
                test.stopTaping();
                ++trials;
            }
        }
    }
    EXPECT_EQ(trials, 8);
    ::testing::Test::RecordProperty("initialized_games", 1);
    ::testing::Test::RecordProperty("actual_native_evasion_boundaries", trials);
}

GAME_TEST(MM8SystemsCombat, NativeDefensiveWeaponShieldAndHistoricalDodgeACPreserveOwnershipGates) {
    namespace sc = systems_combat;
    ASSERT_NO_FATAL_FAILURE(sc::create(game));
    struct Row { Skill skill; Mastery mastery; int state; };
    std::vector<Row> rows;
    for (Skill skill : {SKILL_STAFF, SKILL_SWORD, SKILL_SPEAR, SKILL_SHIELD})
        for (Mastery mastery : {MASTERY_NOVICE, MASTERY_EXPERT, MASTERY_MASTER, MASTERY_GRANDMASTER})
            for (int state : {0, 1, 2})
                rows.push_back({skill, mastery, state});
    int observations = 0;
    for (const auto &row : rows) {
        SCOPED_TRACE(fmt::format("skill{} mastery{} state{}", std::to_underlying(row.skill), std::to_underlying(row.mastery), row.state));
        ASSERT_NO_FATAL_FAILURE(sc::resetScene(game));
        auto &hero = pParty->pCharacters[0];
        sc::victim(hero);
        hero.sACModifier = 0;
        bool eligible = false;
        for (int nativeClass = 0; nativeClass < 16; ++nativeClass) {
            hero.classType = *mm8::engineClass(nativeClass);
            if (hero.maxSkillMastery(row.skill) >= row.mastery) {
                eligible = true;
                break;
            }
        }
        if (!eligible)
            hero.classType = CLASS_MM8_CHAMPION; // Unsupported mastery is an explicit historical stored-skill fixture.
        hero.setSkillValue(row.skill, CombinedSkillValue(10, row.mastery));
        const ItemId id = row.skill == SKILL_SHIELD ? sc::nativeType(ITEM_TYPE_SHIELD) :
            static_cast<ItemId>(row.skill == SKILL_STAFF ? 79 : row.skill == SKILL_SPEAR ? 41 : 1);
        Item item;
        mm8::setItemIdIntoNull(&item, id, std::to_underlying(ITEM_IDENTIFIED));
        ASSERT_TRUE(hero.CanEquip_RaceAndAlignmentCheck(id));
        if (row.state == 1)
            item.SetBroken();
        const auto geometry = InventoryItemGeometry{id, mm8::liveInventoryContext().definition(id).footprint};
        if (row.state == 2)
            ASSERT_TRUE(hero.inventory.tryAdd(item, geometry));
        else
            ASSERT_TRUE(hero.inventory.tryEquip(row.skill == SKILL_SHIELD ? ITEM_SLOT_OFF_HAND : ITEM_SLOT_MAIN_HAND, item, geometry));
        const int multiplier = row.skill == SKILL_SHIELD ? (row.mastery >= MASTERY_MASTER ? 2 : 1) :
            row.skill == SKILL_STAFF ? (row.mastery >= MASTERY_EXPERT ? 1 : 0) : (row.mastery == MASTERY_GRANDMASTER ? 1 : 0);
        const int expected = row.state == 0 ? 10 * multiplier + (row.skill == SKILL_SHIELD ? item.GetDamageDice() + item.GetDamageMod() : 0) : 0;
        auto ac = tapes.custom([] { return pParty->pCharacters[0].GetActualAC(); });
        auto items = tapes.custom(sc::physicalItems);
        auto xp = tapes.custom(sc::experience);
        test.startTaping();
        game.tick(2);
        EXPECT_EQ(ac, tape(expected));
        EXPECT_EQ(items, tape(items.front()));
        EXPECT_EQ(xp, tape(xp.front()));
        test.stopTaping();
        ++observations;
    }
    for (Mastery mastery : {MASTERY_NOVICE, MASTERY_EXPERT, MASTERY_MASTER, MASTERY_GRANDMASTER}) {
        for (int armor = 0; armor < 5; ++armor) {
            for (bool broken : {false, true}) {
                SCOPED_TRACE(fmt::format("dodge mastery{} armor{} broken{}", std::to_underlying(mastery), armor, broken));
                ASSERT_NO_FATAL_FAILURE(sc::resetScene(game));
                auto &hero = pParty->pCharacters[0];
                sc::victim(hero);
                hero.sACModifier = 0;
                hero.classType = CLASS_MM8_CHAMPION;
                ASSERT_EQ(hero.maxSkillMastery(SKILL_DODGE), MASTERY_NONE);
                hero.setSkillValue(SKILL_DODGE, CombinedSkillValue(10, mastery));
                int expected = 0;
                if (armor) {
                    const Skill skill = armor == 1 ? SKILL_LEATHER : armor == 2 ? SKILL_CHAIN : armor == 3 ? SKILL_PLATE : SKILL_SHIELD;
                    const ItemId id = sc::nativeType(armor == 4 ? ITEM_TYPE_SHIELD : ITEM_TYPE_ARMOUR, skill);
                    ASSERT_NO_FATAL_FAILURE(sc::equip(hero, id, armor == 4 ? ITEM_SLOT_OFF_HAND : ITEM_SLOT_ARMOUR, broken));
                    if (!broken) {
                        const Item item(id);
                        expected += item.GetDamageDice() + item.GetDamageMod() + 1;
                    }
                }
                const bool dodge = broken || armor == 0 || (armor == 1 && mastery == MASTERY_GRANDMASTER);
                if (dodge)
                    expected += 10 * (mastery == MASTERY_NOVICE ? 1 : mastery == MASTERY_EXPERT ? 2 : 3);
                auto ac = tapes.custom([] { return pParty->pCharacters[0].GetActualAC(); });
                auto items = tapes.custom(sc::physicalItems);
                test.startTaping();
                game.tick(2);
                EXPECT_EQ(ac, tape(expected));
                EXPECT_EQ(items, tape(items.front()));
                test.stopTaping();
                ++observations;
            }
        }
    }
    EXPECT_EQ(observations, 88);
    ::testing::Test::RecordProperty("initialized_games", 1);
    ::testing::Test::RecordProperty("native_defensive_ac_observations", observations);
}

GAME_TEST(MM8SystemsCombat, NativePlateAndChainNeverReduceNonphysicalContacts) {
    namespace sc = systems_combat;
    ASSERT_NO_FATAL_FAILURE(sc::create(game));
    engine->config->debug.NoDamage.setValue(false);
    int contacts = 0;
    for (Skill skill : {SKILL_CHAIN, SKILL_PLATE}) {
        for (DamageType channel : {DAMAGE_FIRE, DAMAGE_DARK}) {
            for (int damage : {65, 30000}) {
                SCOPED_TRACE(fmt::format("armor{} channel{} damage{}", std::to_underlying(skill), std::to_underlying(channel), damage));
                ASSERT_NO_FATAL_FAILURE(sc::resetScene(game));
                auto &hero = pParty->pCharacters[0];
                sc::victim(hero);
                hero.health = 200000;
                ASSERT_NO_FATAL_FAILURE(sc::equip(hero, sc::nativeType(ITEM_TYPE_ARMOUR, skill), ITEM_SLOT_ARMOUR));
                hero.setSkillValue(skill, CombinedSkillValue(10, MASTERY_GRANDMASTER));
                const int actor = sc::attacker(game, channel);
                auto &enemy = pActors[actor];
                enemy.monsterInfo.attack1DamageDiceRolls = damage == 30000 ? 120 : 1;
                enemy.monsterInfo.attack1DamageDiceSides = damage == 30000 ? 250 : 1;
                enemy.monsterInfo.attack1DamageBonus = damage == 30000 ? 0 : damage - 1;
                sc::UpperIntegerRollsRandom upper;
                RandomEngine *previous = grng;
                ScopeGuard restore([&] { grng = previous; });
                grng = &upper;
                auto hp = charTapes.hp(0);
                auto mana = charTapes.mp(0);
                auto items = tapes.custom(sc::physicalItems);
                auto windup = actorTapes.aiState(actor);
                test.startTaping();
                game.tick();
                for (int frame = 0; frame < 1500 && hp.delta() == 0; ++frame)
                    game.tick();
                EXPECT_EQ(hp, tape(200000, 200000 - damage));
                EXPECT_CONTAINS(windup, AttackingMelee);
                EXPECT_EQ(mana, tape(17));
                EXPECT_EQ(items, tape(items.front()));
                test.stopTaping();
                ++contacts;
            }
        }
    }
    EXPECT_EQ(contacts, 8);
    ::testing::Test::RecordProperty("initialized_games", 1);
    ::testing::Test::RecordProperty("actual_nonphysical_armor_contacts", contacts);
}

GAME_TEST(MM8SystemsCombat, NativeDiagonalArrowUsesOriginalOctagonalHitRange) {
    // Native projectile hit range uses its integer approximation. Straight-line distance crosses this threshold early.
    namespace sc = systems_combat;
    ASSERT_NO_FATAL_FAILURE(sc::create(game));
    int contacts = 0;
    for (bool equal : {false, true}) {
        SCOPED_TRACE(equal);
        ASSERT_NO_FATAL_FAILURE(sc::resetScene(game));
        game.teleportTo(engine->_currentLoadedMapId, {13858, -19595, 1}, 45);
        auto &hero = pParty->pCharacters[0];
        sc::body(hero);
        hero._stats[ATTRIBUTE_ACCURACY] = 13;
        const ItemId bow = sc::nativeType(ITEM_TYPE_BOW);
        ASSERT_NO_FATAL_FAILURE(sc::equip(hero, bow, ITEM_SLOT_BOW));
        hero.setSkillValue(SKILL_BOW, CombinedSkillValue(30, MASTERY_NOVICE));
        const Item descriptor(bow);
        const int nativeAttack = descriptor.GetDamageMod() + 30;
        ASSERT_EQ(hero.GetRangedAttack(), nativeAttack);
        const int actor = sc::target(game, 2660);
        pActors[actor].monsterInfo.ac = 40;
        sc::NativeHitDrawsRandom random;
        random.bound = 40 + 2 * nativeAttack + 30;
        random.value = equal ? 55 : 54;
        random.recordImpact = true;
        RandomEngine *previous = grng;
        ScopeGuard restore([&] { grng = previous; });
        grng = &random;
        auto hp = actorTapes.hp(actor);
        auto mana = charTapes.mp(0);
        auto items = tapes.custom(sc::physicalItems);
        auto xp = tapes.custom(sc::experience);
        test.startTaping();
        game.tick();
        game.pointMouseAtActor(actor);
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
        for (int frame = 0; frame < 300 && random.hitDraws == 0; ++frame)
            game.tick();
        ASSERT_EQ(random.hitDraws, 1);
        ASSERT_EQ(random.impactDeltas.size(), 1);
        const Vec3i delta = random.impactDeltas.front();
        std::array<int, 3> sides = {std::abs(delta.x), std::abs(delta.y), std::abs(delta.z)};
        std::ranges::sort(sides);
        const int nativeDistance = sides[2] + 11 * sides[1] / 32 + sides[0] / 4;
        ASSERT_LT(nativeDistance, 2560);
        ASSERT_GE(delta.length(), 2560);
        const int damage = descriptor.GetDamageDice() * descriptor.GetDamageRoll() + descriptor.GetDamageMod();
        EXPECT_EQ(hp, equal ? tape(10000, 10000 - damage) : tape(10000));
        EXPECT_EQ(mana, tape(17));
        EXPECT_EQ(items, tape(items.front()));
        EXPECT_EQ(xp, tape(xp.front()));
        test.stopTaping();
        ++contacts;
    }
    EXPECT_EQ(contacts, 2);
    ::testing::Test::RecordProperty("initialized_games", 1);
    ::testing::Test::RecordProperty("actual_native_diagonal_range_contacts", contacts);
}

GAME_TEST(MM8SystemsCombat, ProjectedNativeMonsterResistancesKeepAllDamageAndEffectSaveConsumersDistinct) {
    // Native65000 projects to the runtime200 sentinel. Unsupported native words remain a projection refusal.
    namespace sc = systems_combat;
    ASSERT_NO_FATAL_FAILURE(sc::create(game));
    struct Channel { DamageType damage; uint8_t MonsterInfo::* live; uint8_t MonsterInfo_MM7::* carrier; bool buffed; };
    const std::array<Channel, 10> channels = {{
        {DAMAGE_FIRE, &MonsterInfo::resFire, &MonsterInfo_MM7::resFire, true},
        {DAMAGE_AIR, &MonsterInfo::resAir, &MonsterInfo_MM7::resAir, true},
        {DAMAGE_WATER, &MonsterInfo::resWater, &MonsterInfo_MM7::resWater, true},
        {DAMAGE_EARTH, &MonsterInfo::resEarth, &MonsterInfo_MM7::resEarth, true},
        {DAMAGE_MIND, &MonsterInfo::resMind, &MonsterInfo_MM7::resMind, true},
        {DAMAGE_SPIRIT, &MonsterInfo::resSpirit, &MonsterInfo_MM7::resSpirit, false},
        {DAMAGE_BODY, &MonsterInfo::resBody, &MonsterInfo_MM7::resBody, true},
        {DAMAGE_LIGHT, &MonsterInfo::resLight, &MonsterInfo_MM7::resLight, false},
        {DAMAGE_DARK, &MonsterInfo::resDark, &MonsterInfo_MM7::resDark, false},
        {DAMAGE_PHYSICAL, &MonsterInfo::resPhysical, &MonsterInfo_MM7::resPhysical, false},
    }};
    class Rolls final : public RandomEngine {
     public:
        virtual float randomFloat() override { return 0.5f; }
        virtual int random(int hi) override { bounds.push_back(hi); return upper ? hi - 1 : 0; }
        virtual int peek(int hi) const override { return upper ? hi - 1 : 0; }
        virtual void seed(int) override {}
        bool upper = false;
        std::vector<int> bounds;
    } random;
    RandomEngine *previous = grng;
    ScopeGuard restore([&] { grng = previous; });
    grng = &random;
    const auto owned = sc::physicalItems();
    const auto xp = sc::experience();
    Actor supplied;
    supplied.monsterInfo.level = 100;
    int consumers = 0;
    for (const auto &channel : channels) {
        for (int resistance : {0, 1, 199, 65000}) {
            MonsterInfo_MM8 native{};
            native.id = 4;
            for (auto &word : native.resistances)
                word = resistance;
            MonsterInfo_MM7 carrier{};
            reconstruct(native, &carrier);
            const int projected = resistance == 65000 ? 200 : resistance;
            ASSERT_EQ(carrier.*channel.carrier, projected);
            supplied.monsterInfo.*channel.live = carrier.*channel.carrier;
            for (bool buff : {false, true}) {
                supplied.buffs.fill(SpellBuff{});
                if (buff)
                    ASSERT_TRUE(supplied.buffs[ACTOR_BUFF_HOUR_OF_POWER].Apply(pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_NOVICE, 31, 0, 0));
                for (bool upper : {false, true}) {
                    SCOPED_TRACE(fmt::format("channel{} native{} buff{} upper{}", std::to_underlying(channel.damage), resistance, buff, upper));
                    random.upper = upper;
                    random.bounds.clear();
                    const bool immune = resistance >= 65000;
                    const int effective = resistance + (buff && channel.buffed ? 31 : 0);
                    const bool halves = upper && effective > 0;
                    EXPECT_EQ(supplied.CalcMagicalDamageToActor(channel.damage, 65), immune ? 0 : halves ? 4 : 65);
                    EXPECT_EQ(random.bounds, std::vector<int>(immune ? 0 : halves ? 4 : 1, effective + 30));
                    random.bounds.clear();
                    EXPECT_EQ(supplied.DoesDmgTypeDoDamage(channel.damage), !immune && !upper);
                    EXPECT_EQ(random.bounds, std::vector<int>(immune ? 0 : 1, 25 + resistance + 30));
                    ++consumers;
                }
            }
        }
    }
    EXPECT_EQ(consumers, 160);
    EXPECT_EQ(sc::physicalItems(), owned);
    EXPECT_EQ(sc::experience(), xp);
    int contacts = 0;
    for (int resistance : {0, 199, 65000}) {
        SCOPED_TRACE(resistance);
        ASSERT_NO_FATAL_FAILURE(sc::resetScene(game));
        auto &hero = pParty->pCharacters[0];
        sc::body(hero);
        hero._melee_dmg_bonus = 64;
        ASSERT_NO_FATAL_FAILURE(sc::equip(hero, static_cast<ItemId>(1), ITEM_SLOT_MAIN_HAND));
        const int actor = sc::target(game, 300);
        MonsterInfo_MM8 native{};
        native.id = 4;
        native.resistances[0] = 7; // Separate the zero-damage extra Fire consumer's RNG bound from Physical.
        native.resistances[9] = resistance;
        MonsterInfo_MM7 carrier{};
        reconstruct(native, &carrier);
        pActors[actor].monsterInfo.resPhysical = carrier.resPhysical;
        pActors[actor].monsterInfo.resFire = carrier.resFire;
        const int hitBound = 2 * hero.GetActualAttack(false) + 30;
        const int resistanceBound = resistance + 30;
        ASSERT_NE(hitBound, resistanceBound);
        random.upper = true;
        random.bounds.clear();
        auto hp = actorTapes.hp(actor);
        auto mana = charTapes.mp(0);
        auto items = tapes.custom(sc::physicalItems);
        test.startTaping();
        game.tick();
        game.pointMouseAtActor(actor);
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
        ASSERT_EQ(std::ranges::count(random.bounds, hitBound), 1);
        const int damage = resistance == 65000 ? 0 : resistance == 199 ? 4 : 73;
        EXPECT_EQ(hp, damage ? tape(10000, 10000 - damage) : tape(10000));
        EXPECT_EQ(std::ranges::count(random.bounds, resistanceBound), resistance == 65000 ? 0 : resistance == 199 ? 4 : 1);
        EXPECT_EQ(mana, tape(17));
        EXPECT_EQ(items, tape(items.front()));
        test.stopTaping();
        ++contacts;
    }
    EXPECT_EQ(contacts, 3);
    ::testing::Test::RecordProperty("initialized_games", 1);
    ::testing::Test::RecordProperty("native_monster_damage_consumer_cases", consumers);
    ::testing::Test::RecordProperty("native_monster_effect_consumer_cases", consumers);
    ::testing::Test::RecordProperty("actual_projected_monster_resistance_contacts", contacts);
}

GAME_TEST(MM8SystemsCombat, RealtimeActionsRecoverOnceRejectRepeatedInputAndAllowMovement) {
    namespace sc = systems_combat;
    ASSERT_NO_FATAL_FAILURE(sc::create(game));
    sc::UpperIntegerRollsRandom upper;
    RandomEngine *previous = grng;
    ScopeGuard restore([&] { grng = previous; });
    grng = &upper;
    int actions = 0;
    for (int kind = 0; kind < 3; ++kind) {
        SCOPED_TRACE(kind);
        ASSERT_NO_FATAL_FAILURE(sc::resetScene(game));
        auto &hero = pParty->pCharacters[0];
        sc::body(hero);
        const bool bow = kind == 1;
        const ItemId id = bow ? sc::nativeType(ITEM_TYPE_BOW) : static_cast<ItemId>(1);
        ASSERT_NO_FATAL_FAILURE(sc::equip(hero, id, bow ? ITEM_SLOT_BOW : ITEM_SLOT_MAIN_HAND));
        const int actor = sc::target(game, bow ? 1200 : 300);
        ASSERT_NO_FATAL_FAILURE(sc::select(game, 0));
        const Item descriptor(id);
        const int damage = kind == 2 ? 0 : descriptor.GetDamageDice() * descriptor.GetDamageRoll() + descriptor.GetDamageMod();
        const PlatformKey action = kind == 2 ? PlatformKey::KEY_B : PlatformKey::KEY_A;
        auto hp = actorTapes.hp(actor);
        auto mana = charTapes.mp(0);
        auto health = charTapes.hp(0);
        auto recovery = charTapes.isRecovering(0);
        auto items = tapes.custom(sc::physicalItems);
        auto xp = tapes.custom(sc::experience);
        test.startTaping();
        game.tick();
        ASSERT_NO_FATAL_FAILURE(sc::aimAtNativeBody(game, actor));
        game.pressAndReleaseKey(action);
        game.tick();
        ASSERT_GT(hero.timeToRecovery, 0_ticks);
        const Duration initialRecovery = hero.timeToRecovery;
        for (PlatformKey key : {PlatformKey::KEY_A, PlatformKey::KEY_B}) {
            ASSERT_GT(hero.timeToRecovery, 0_ticks);
            game.pressAndReleaseKey(key);
            game.tick();
            EXPECT_LE(hero.timeToRecovery, initialRecovery);
        }
        const Vec3f before = pParty->pos;
        game.pressKey(PlatformKey::KEY_UP);
        game.tick(3);
        game.releaseKey(PlatformKey::KEY_UP);
        game.tick();
        EXPECT_GT(std::hypot(pParty->pos.x - before.x, pParty->pos.y - before.y), 0);
        EXPECT_LE(hero.timeToRecovery, initialRecovery);
        ASSERT_NO_FATAL_FAILURE(sc::waitReady(game, 0));
        for (int frame = 0; frame < 200 && kind != 2 && hp.delta() == 0; ++frame)
            game.tick();
        EXPECT_EQ(hp, damage ? tape(10000, 10000 - damage) : tape(10000));
        ASSERT_NO_FATAL_FAILURE(sc::select(game, 0));
        ASSERT_NO_FATAL_FAILURE(sc::aimAtNativeBody(game, actor));
        game.pressAndReleaseKey(action);
        game.tick();
        EXPECT_GT(hero.timeToRecovery, 0_ticks);
        for (int frame = 0; frame < 200 && kind != 2 && hp.back() == 10000 - damage; ++frame)
            game.tick();
        EXPECT_EQ(hp, damage ? tape(10000, 10000 - damage, 10000 - 2 * damage) : tape(10000));
        EXPECT_CONTAINS(recovery, true);
        EXPECT_CONTAINS(recovery, false);
        EXPECT_EQ(mana, tape(17));
        EXPECT_EQ(health, tape(10000));
        EXPECT_EQ(items, tape(items.front()));
        EXPECT_EQ(xp, tape(xp.front()));
        test.stopTaping();
        ++actions;
    }
    EXPECT_EQ(actions, 3);
    ::testing::Test::RecordProperty("initialized_games", 1);
    ::testing::Test::RecordProperty("realtime_action_recovery_rows", actions);
}

GAME_TEST(MM8SystemsCombat, TurnMovementBudgetAndFinishingInputsDoNotCommitAttackOrShoot) {
    namespace sc = systems_combat;
    ASSERT_NO_FATAL_FAILURE(sc::create(game));
    int scenarios = 0;
    for (int kind = 0; kind < 5; ++kind) {
        SCOPED_TRACE(kind);
        ASSERT_NO_FATAL_FAILURE(sc::resetScene(game));
        auto &hero = pParty->pCharacters[0];
        sc::body(hero);
        const bool bow = kind == 3;
        ASSERT_NO_FATAL_FAILURE(sc::equip(hero, bow ? sc::nativeType(ITEM_TYPE_BOW) : static_cast<ItemId>(1), bow ? ITEM_SLOT_BOW : ITEM_SLOT_MAIN_HAND));
        const int actor = sc::target(game, bow ? 1200 : 300);
        ASSERT_NO_FATAL_FAILURE(sc::enterPlayerTurn(game));
        const Vec3f attackPosition = pParty->pos;
        game.pressKey(PlatformKey::KEY_UP);
        game.tick();
        game.releaseKey(PlatformKey::KEY_UP);
        game.tick();
        EXPECT_EQ(pParty->pos.x, attackPosition.x);
        EXPECT_EQ(pParty->pos.y, attackPosition.y);
        ASSERT_NO_FATAL_FAILURE(sc::movementPhase(game));
        ASSERT_EQ(pTurnEngine->uActionPointsLeft, 130);
        auto hp = actorTapes.hp(actor);
        auto mana = charTapes.mp(0);
        auto items = tapes.custom(sc::physicalItems);
        auto xp = tapes.custom(sc::experience);
        auto arrows = tapes.custom([] {
            return std::ranges::any_of(pSpriteObjects, [](const auto &sprite) {
                return sprite.uObjectDescID && sprite.uSpellID == SPELL_BOW_ARROW;
            });
        });
        test.startTaping();
        game.tick();
        if (kind == 0) {
            const Vec3f before = pParty->pos;
            for (int step = 1; step <= 5; ++step) {
                game.pressKey(PlatformKey::KEY_UP);
                game.tick();
                game.releaseKey(PlatformKey::KEY_UP);
                game.tick();
                EXPECT_EQ(pTurnEngine->uActionPointsLeft, 130 - 26 * step);
                if (step < 5)
                    EXPECT_EQ(pTurnEngine->turn_stage, TE_MOVEMENT);
            }
            EXPECT_GT(std::hypot(pParty->pos.x - before.x, pParty->pos.y - before.y), 0);
        } else {
            game.pointMouseAtActor(actor);
            game.pressAndReleaseKey(kind == 1 ? PlatformKey::KEY_B : kind == 4 ? PlatformKey::KEY_RETURN : PlatformKey::KEY_A);
            game.tick(2);
        }
        EXPECT_NE(pTurnEngine->turn_stage, TE_MOVEMENT);
        if (kind == 4) {
            EXPECT_FALSE(pParty->bTurnBasedModeOn);
            EXPECT_EQ(pTurnEngine->turn_stage, TE_NONE);
            EXPECT_TRUE(pTurnEngine->pQueue.empty());
        }
        EXPECT_EQ(hp, tape(10000));
        EXPECT_EQ(arrows, tape(false));
        EXPECT_EQ(mana, tape(17));
        EXPECT_EQ(items, tape(items.front()));
        EXPECT_EQ(xp, tape(xp.front()));
        test.stopTaping();
        ASSERT_NO_FATAL_FAILURE(sc::leaveTurns(game));
        ++scenarios;
    }
    EXPECT_EQ(scenarios, 5);
    ::testing::Test::RecordProperty("initialized_games", 1);
    ::testing::Test::RecordProperty("turn_movement_scenarios", scenarios);
}

GAME_TEST(MM8SystemsCombat, AttackAndPassPreservePausedLearnedTargetingUntilEscapeInBothModes) {
    namespace sc = systems_combat;
    ASSERT_NO_FATAL_FAILURE(sc::create(game));
    int interruptions = 0;
    for (SpellId spell : {SPELL_MIND_BERSERK, SPELL_SPIRIT_BLESS}) {
        for (bool turns : {false, true}) {
            for (PlatformKey key : {PlatformKey::KEY_A, PlatformKey::KEY_B}) {
                SCOPED_TRACE(fmt::format("spell{} turns{} key{}", std::to_underlying(spell), turns, std::to_underlying(key)));
                ASSERT_NO_FATAL_FAILURE(sc::resetScene(game));
                auto &hero = pParty->pCharacters[0];
                sc::body(hero);
                const Skill school = spell == SPELL_MIND_BERSERK ? SKILL_MIND : SKILL_SPIRIT;
                const Mastery mastery = spell == SPELL_MIND_BERSERK ? MASTERY_MASTER : MASTERY_NOVICE;
                bool eligible = false;
                for (int nativeClass = 0; nativeClass < 16; ++nativeClass) {
                    hero.classType = *mm8::engineClass(nativeClass);
                    if (hero.maxSkillMastery(school) >= mastery) {
                        eligible = true;
                        break;
                    }
                }
                ASSERT_TRUE(eligible);
                hero.setSkillValue(school, CombinedSkillValue(10, mastery));
                hero.setSpellKnown(spell);
                hero.mana = 100;
                const int actor = sc::target(game, 1200);
                if (turns)
                    ASSERT_NO_FATAL_FAILURE(sc::enterPlayerTurn(game));
                game.castSpell(0, spell);
                game.tick();
                ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
                ASSERT_TRUE(gameTimer->isPaused());
                ASSERT_TRUE(CastSpellInfoHelpers::hasPendingSpellCastForSave());
                auto hp = actorTapes.hp(actor);
                auto mana = charTapes.mp(0);
                auto recovery = charTapes.isRecovering(0);
                auto items = tapes.custom(sc::physicalItems);
                auto xp = tapes.custom(sc::experience);
                test.startTaping();
                game.tick();
                game.pressAndReleaseKey(key);
                game.tick(2);
                EXPECT_NE(pGUIWindow_CastTargetedSpell, nullptr);
                EXPECT_TRUE(gameTimer->isPaused());
                EXPECT_TRUE(CastSpellInfoHelpers::hasPendingSpellCastForSave());
                EXPECT_EQ(pParty->bTurnBasedModeOn, turns);
                game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
                game.tick(2);
                EXPECT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
                EXPECT_FALSE(CastSpellInfoHelpers::hasPendingSpellCastForSave());
                EXPECT_FALSE(gameTimer->isPaused());
                EXPECT_EQ(pParty->bTurnBasedModeOn, turns);
                EXPECT_EQ(hp, tape(10000));
                EXPECT_EQ(mana, tape(100));
                EXPECT_EQ(recovery, tape(false));
                EXPECT_EQ(items, tape(items.front()));
                EXPECT_EQ(xp, tape(xp.front()));
                test.stopTaping();
                ASSERT_NO_FATAL_FAILURE(sc::leaveTurns(game));
                ++interruptions;
            }
        }
    }
    EXPECT_EQ(interruptions, 8);
    ::testing::Test::RecordProperty("initialized_games", 1);
    ::testing::Test::RecordProperty("paused_targeting_interruptions", interruptions);
}

GAME_TEST(MM8SystemsCombat, EveryOccupiedPositionOwnsMeleeBowAndPassAcrossAllPartySizesAndBothModes) {
    namespace sc = systems_combat;
    ASSERT_NO_FATAL_FAILURE(sc::create(game));
    sc::UpperIntegerRollsRandom upper;
    RandomEngine *previous = grng;
    ScopeGuard restore([&] { grng = previous; });
    grng = &upper;
    int rows = 0;
    for (int count = 1; count <= 5; ++count) {
        for (int acting = 0; acting < count; ++acting) {
            for (bool turns : {false, true}) {
                for (int action = 0; action < 3; ++action) {
                    SCOPED_TRACE(fmt::format("count{} acting{} turns{} action{}", count, acting, turns, action));
                    const bool bow = action == 1;
                    ASSERT_NO_FATAL_FAILURE(sc::participationScene(game, count, acting, bow));
                    const int actor = sc::target(game, bow ? 1200 : 300);
                    ASSERT_NO_FATAL_FAILURE(sc::select(game, sc::participationRoster[acting]));
                    if (turns)
                        ASSERT_NO_FATAL_FAILURE(sc::enterParticipantTurn(game, acting));
                    ASSERT_NO_FATAL_FAILURE(sc::aimAtNativeBody(game, actor));
                    auto &hero = pParty->pCharacters[acting];
                    ASSERT_EQ(hero.timeToRecovery, 0_ticks);
                    const ItemSlot hand = bow ? ITEM_SLOT_BOW : ITEM_SLOT_MAIN_HAND;
                    const Item descriptor(hero.inventory.entry(hand)->itemId);
                    const auto copied = captureMM8WorldItem(*hero.inventory.entry(hand), mm8::liveInventoryContext());
                    const int damage = action == 2 ? 0 : descriptor.GetDamageDice() * descriptor.GetDamageRoll() + descriptor.GetDamageMod();
                    const auto caches = pParty->pTurnBasedCharacterRecoveryTimes;
                    std::vector<int> scheduleBefore;
                    std::vector<Duration> recoveryBefore;
                    for (int slot = 0; slot < count; ++slot) {
                        scheduleBefore.push_back(sc::occupiedInitiative(slot));
                        recoveryBefore.push_back(pParty->pCharacters[slot].timeToRecovery);
                    }
                    const auto initiative = pTurnEngine->turn_initiative;
                    const auto round = pTurnEngine->turns_count;
                    const auto stage = pTurnEngine->turn_stage;
                    auto hp = actorTapes.hp(actor);
                    auto vitals = tapes.custom(sc::rosterVitals);
                    auto owned = tapes.custom(sc::physicalItems);
                    auto xp = tapes.custom(sc::experience);
                    auto identities = tapes.custom(sc::retainedIdentities);
                    auto arrows = tapes.custom(sc::arrowCopies);
                    test.startTaping();
                    game.tick();
                    game.pressAndReleaseKey(action == 2 ? PlatformKey::KEY_B : PlatformKey::KEY_A);
                    game.tick(2);
                    if (!turns) {
                        EXPECT_GT(hero.timeToRecovery, 0_ticks);
                    } else {
                        EXPECT_TRUE(pTurnEngine->turn_initiative != initiative || pTurnEngine->turns_count != round || pTurnEngine->turn_stage != stage);
                    }
                    for (int frame = 0; frame < 200 && damage && hp.delta() == 0; ++frame)
                        game.tick();
                    EXPECT_EQ(hp, damage ? tape(10000, 10000 - damage) : tape(10000));
                    if (bow) {
                        const std::vector<std::pair<Pid, MM8ItemRecord>> expected = {{Pid(OBJECT_Character, static_cast<int>(sc::participationRoster[acting])), copied}};
                        EXPECT_CONTAINS(arrows, expected);
                    } else {
                        EXPECT_EQ(arrows, tape(arrows.front()));
                    }
                    for (int slot = 0; slot < count; ++slot) {
                        if (slot != acting) {
                            if (turns) {
                                EXPECT_GT(scheduleBefore[slot], 100);
                                EXPECT_GE(sc::occupiedInitiative(slot), scheduleBefore[slot] - 100);
                                EXPECT_LE(sc::occupiedInitiative(slot), scheduleBefore[slot]);
                            } else {
                                EXPECT_GT(pParty->pCharacters[slot].timeToRecovery, recoveryBefore[slot] - 1000_ticks);
                                EXPECT_LE(pParty->pCharacters[slot].timeToRecovery, recoveryBefore[slot]);
                            }
                        }
                    }
                    if (turns) {
                        for (int slot = 0; slot < 5; ++slot)
                            if (slot != acting)
                                EXPECT_EQ(pParty->pTurnBasedCharacterRecoveryTimes[slot], caches[slot]);
                    }
                    EXPECT_EQ(vitals, tape(vitals.front()));
                    EXPECT_EQ(owned, tape(owned.front()));
                    EXPECT_EQ(xp, tape(xp.front()));
                    EXPECT_EQ(identities, tape(identities.front()));
                    EXPECT_EQ(pParty->pCharacters.size(), count);
                    for (int slot = 0; slot < count; ++slot)
                        EXPECT_EQ(pParty->pCharacters.rosterIdAt(slot), sc::participationRoster[slot]);
                    test.stopTaping();
                    ASSERT_NO_FATAL_FAILURE(sc::leaveTurns(game));
                    ++rows;
                }
            }
        }
    }
    EXPECT_EQ(rows, 90);
    ::testing::Test::RecordProperty("initialized_games", 1);
    ::testing::Test::RecordProperty("all_position_action_rows", rows);
}

GAME_TEST(MM8SystemsCombat, RecoveringInspectionAndUnconsciousPortraitRefusalKeepTheOnlyReadyRetainedActionOwner) {
    namespace sc = systems_combat;
    ASSERT_NO_FATAL_FAILURE(sc::create(game));
    const bool previousFix = engine->config->gameplay.FixMM8InactivePlayersActing.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8InactivePlayersActing.setValue(previousFix));
    engine->config->gameplay.FixMM8InactivePlayersActing.setValue(true);
    sc::UpperIntegerRollsRandom upper;
    RandomEngine *previous = grng;
    ScopeGuard restore([&] { grng = previous; });
    grng = &upper;
    int rows = 0;
    for (int count = 2; count <= 5; ++count) {
        for (int inspected = 0; inspected < count; ++inspected) {
            for (bool unconscious : {false, true}) {
                for (bool turns : {false, true}) {
                    const int ready = (inspected + 1) % count;
                    SCOPED_TRACE(fmt::format("count{} inspected{} ready{} unconscious{} turns{}", count, inspected, ready, unconscious, turns));
                    ASSERT_NO_FATAL_FAILURE(sc::participationScene(game, count, ready, false));
                    auto &blocked = pParty->pCharacters[inspected];
                    if (unconscious) {
                        blocked.SetCondition(CONDITION_UNCONSCIOUS, 0);
                        blocked.timeToRecovery = 0_ticks;
                        ASSERT_FALSE(blocked.CanAct());
                    }
                    const int actor = sc::target(game, 300);
                    ASSERT_NO_FATAL_FAILURE(sc::select(game, sc::participationRoster[ready]));
                    if (turns)
                        ASSERT_NO_FATAL_FAILURE(sc::enterParticipantTurn(game, ready));
                    game.pressGuiButton(fmt::format("Game_Character{}", inspected + 1));
                    game.tick();
                    if (!turns) {
                        ASSERT_TRUE(pParty->hasActiveCharacter());
                        EXPECT_EQ(pParty->activeCharacterIndex(), unconscious ? ready : inspected);
                    }
                    if (turns) {
                        std::vector<int> expected;
                        for (int slot = 0; slot < count; ++slot)
                            if (!unconscious || slot != inspected)
                                expected.push_back(slot);
                        EXPECT_EQ(sc::occupiedQueueSlots(), expected);
                    }
                    ASSERT_NO_FATAL_FAILURE(sc::aimAtNativeBody(game, actor));
                    const auto caches = pParty->pTurnBasedCharacterRecoveryTimes;
                    std::vector<int> scheduleBefore;
                    std::vector<Duration> recoveryBefore;
                    for (int slot = 0; slot < count; ++slot) {
                        scheduleBefore.push_back(sc::occupiedInitiative(slot));
                        recoveryBefore.push_back(pParty->pCharacters[slot].timeToRecovery);
                    }
                    auto hp = actorTapes.hp(actor);
                    auto vitals = tapes.custom(sc::rosterVitals);
                    auto owned = tapes.custom(sc::physicalItems);
                    auto xp = tapes.custom(sc::experience);
                    auto identities = tapes.custom(sc::retainedIdentities);
                    test.startTaping();
                    game.tick();
                    game.pressAndReleaseKey(PlatformKey::KEY_A);
                    game.tick(2);
                    EXPECT_EQ(hp, tape(10000, 9991));
                    if (!turns)
                        EXPECT_GT(pParty->pCharacters[ready].timeToRecovery, 0_ticks);
                    if (unconscious) {
                        EXPECT_TRUE(blocked.conditions.has(CONDITION_UNCONSCIOUS));
                        EXPECT_EQ(blocked.timeToRecovery, 0_ticks);
                    }
                    for (int slot = 0; slot < count; ++slot) {
                        if (slot == ready || (unconscious && slot == inspected))
                            continue;
                        if (turns) {
                            EXPECT_GT(scheduleBefore[slot], 100);
                            EXPECT_GE(sc::occupiedInitiative(slot), scheduleBefore[slot] - 100);
                            EXPECT_LE(sc::occupiedInitiative(slot), scheduleBefore[slot]);
                        } else {
                            EXPECT_GT(pParty->pCharacters[slot].timeToRecovery, recoveryBefore[slot] - 1000_ticks);
                            EXPECT_LE(pParty->pCharacters[slot].timeToRecovery, recoveryBefore[slot]);
                        }
                    }
                    if (turns) {
                        for (int slot = 0; slot < 5; ++slot)
                            if (slot != ready)
                                EXPECT_EQ(pParty->pTurnBasedCharacterRecoveryTimes[slot], caches[slot]);
                    }
                    EXPECT_EQ(vitals, tape(vitals.front()));
                    EXPECT_EQ(owned, tape(owned.front()));
                    EXPECT_EQ(xp, tape(xp.front()));
                    EXPECT_EQ(identities, tape(identities.front()));
                    test.stopTaping();
                    ASSERT_NO_FATAL_FAILURE(sc::leaveTurns(game));
                    ++rows;
                }
            }
        }
    }
    EXPECT_EQ(rows, 56);
    ::testing::Test::RecordProperty("initialized_games", 1);
    ::testing::Test::RecordProperty("blocked_position_action_rows", rows);
}

GAME_TEST(MM8SystemsCombat, LongRecoveryQueuesRetainOnlyCapableMembersAcrossEveryIncapacitatedPosition) {
    namespace sc = systems_combat;
    ASSERT_NO_FATAL_FAILURE(sc::create(game));
    int rows = 0;
    for (int count : {3, 5}) {
        for (int blockedSlot = 0; blockedSlot < count; ++blockedSlot) {
            for (Condition condition : {CONDITION_SLEEP, CONDITION_PARALYZED, CONDITION_UNCONSCIOUS,
                 CONDITION_DEAD, CONDITION_PETRIFIED, CONDITION_ERADICATED}) {
                SCOPED_TRACE(fmt::format("count{} blocked{} condition{}", count, blockedSlot, std::to_underlying(condition)));
                const int ready = (blockedSlot + 1) % count;
                ASSERT_NO_FATAL_FAILURE(sc::participationScene(game, count, ready, false));
                auto &blocked = pParty->pCharacters[blockedSlot];
                blocked.SetCondition(condition, 0);
                ASSERT_FALSE(blocked.CanAct());
                for (int slot = 0; slot < count; ++slot)
                    ASSERT_EQ(pParty->pCharacters[slot].CanAct(), slot != blockedSlot);
                const auto vitals = sc::rosterVitals();
                const auto identities = sc::retainedIdentities();
                pParty->setActiveCharacterIndex(ready);
                ASSERT_NO_FATAL_FAILURE(sc::enterParticipantTurn(game, ready));
                game.runGameRoutine([] { pTurnEngine->StartTurn(); }); // Explicit production round-refresh boundary.
                std::vector<int> expected;
                for (int slot = 0; slot < count; ++slot)
                    if (slot != blockedSlot)
                        expected.push_back(slot);
                EXPECT_EQ(sc::occupiedQueueSlots(), expected);
                EXPECT_FALSE(blocked.CanAct());
                EXPECT_EQ(sc::rosterVitals(), vitals);
                EXPECT_EQ(sc::retainedIdentities(), identities);
                ASSERT_NO_FATAL_FAILURE(sc::leaveTurns(game));
                ++rows;
            }
        }
    }
    EXPECT_EQ(rows, 48);
    ::testing::Test::RecordProperty("initialized_games", 1);
    ::testing::Test::RecordProperty("long_recovery_incapacitated_queue_rows", rows);
}

GAME_TEST(MM8SystemsCombat, ActualContactsChooseUnconsciousOrDeadAtEnduranceEndpointsAndPreservationInBothModes) {
    namespace sc = systems_combat;
    ASSERT_NO_FATAL_FAILURE(sc::create(game));
    engine->config->debug.NoDamage.setValue(false);
    sc::UpperIntegerRollsRandom upper;
    RandomEngine *previous = grng;
    ScopeGuard restore([&] { grng = previous; });
    grng = &upper;
    int rows = 0;
    for (bool turns : {false, true}) {
        for (bool preservation : {false, true}) {
            for (int expectedHealth : {1, 0, -12, -13, -14}) {
                SCOPED_TRACE(fmt::format("turns{} preservation{} finalHP{}", turns, preservation, expectedHealth));
                ASSERT_NO_FATAL_FAILURE(sc::participationScene(game, 2, 0, false));
                auto &victim = pParty->pCharacters[1];
                sc::victim(victim);
                victim.uBirthYear = pParty->uCurrentYear - 25;
                victim.health = 64 + expectedHealth;
                ASSERT_EQ(victim.GetBaseEndurance(), 13);
                if (preservation)
                    ASSERT_TRUE(victim.pCharacterBuffs[CHARACTER_BUFF_PRESERVATION].Apply(
                        pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_MASTER, 1, 0, -1));
                const int actor = sc::attacker(game, DAMAGE_PHYSICAL);
                if (turns)
                    ASSERT_NO_FATAL_FAILURE(sc::enterParticipantTurn(game, 0));
                const auto beforeVitals = sc::rosterVitals();
                auto expectedVitals = beforeVitals;
                const bool dead = !preservation && expectedHealth <= -13;
                expectedVitals[7] = {expectedHealth, dead ? 0 : 17};
                auto hp = charTapes.hp(1);
                auto vitals = tapes.custom(sc::rosterVitals);
                auto owned = tapes.custom(sc::physicalItems);
                auto xp = tapes.custom(sc::experience);
                auto windup = actorTapes.aiState(actor);
                test.startTaping();
                game.tick();
                for (int frame = 0; frame < 1500 && hp.back() == hp.front(); ++frame) {
                    if (turns && (pTurnEngine->turn_stage == TE_MOVEMENT ||
                        (pTurnEngine->turn_stage == TE_ATTACK && pParty->hasActiveCharacter() &&
                         !pParty->activeCharacter().timeToRecovery)))
                        game.pressAndReleaseKey(PlatformKey::KEY_B);
                    game.tick();
                }
                EXPECT_EQ(hp, tape(64 + expectedHealth, expectedHealth));
                EXPECT_CONTAINS(windup, AttackingMelee);
                EXPECT_EQ(vitals.back(), expectedVitals);
                EXPECT_EQ(victim.conditions.has(CONDITION_UNCONSCIOUS), expectedHealth <= 0 && !dead);
                EXPECT_EQ(victim.conditions.has(CONDITION_DEAD), dead);
                EXPECT_FALSE(victim.conditions.has(CONDITION_ERADICATED));
                EXPECT_EQ(victim.CanAct(), expectedHealth > 0);
                EXPECT_TRUE(pParty->pCharacters[0].CanAct());
                EXPECT_EQ(uGameState, GAME_STATE_PLAYING);
                EXPECT_EQ(owned, tape(owned.front()));
                EXPECT_EQ(xp, tape(xp.front()));
                test.stopTaping();
                pActors[actor].aiState = Removed;
                ASSERT_NO_FATAL_FAILURE(sc::leaveTurns(game));
                ++rows;
            }
        }
    }
    EXPECT_EQ(rows, 20);
    ::testing::Test::RecordProperty("initialized_games", 1);
    ::testing::Test::RecordProperty("actual_lifecycle_contacts", rows);
}

GAME_TEST(MM8SystemsCombat, WakeDefeatAndFocusDecisionsCoverEveryOccupiedSizeAndRestBoundaryWithoutRunningRespawn) {
    namespace sc = systems_combat;
    ASSERT_NO_FATAL_FAILURE(sc::create(game));
    int rows = 0;
    const auto probe = [&](int count, Condition blocked, int healthy, bool resting, bool sleepOverlay, int wake) {
        SCOPED_TRACE(fmt::format("count{} blocked{} healthy{} rest{} overlay{} wake{}", count,
            std::to_underlying(blocked), healthy, resting, sleepOverlay, wake));
        ASSERT_NO_FATAL_FAILURE(sc::participationScene(game, count, 0, false));
        game.runGameRoutine([&] {
            // Exercise only the real production decision boundary. No world frame runs under a synthetic screen or death state.
            const auto screen = current_screen_type;
            const auto state = uGameState;
            ScopeGuard restore([&] {
                current_screen_type = screen;
                uGameState = state;
                for (auto &member : pParty->pCharacters) {
                    member.conditions.resetAll();
                    member.health = 10000;
                    member.mana = 17;
                }
                pParty->setActiveCharacterIndex(0);
            });
            current_screen_type = resting ? SCREEN_REST : SCREEN_GAME;
            uGameState = GAME_STATE_PLAYING;
            for (int slot = 0; slot < count; ++slot) {
                auto &member = pParty->pCharacters[slot];
                member.timeToRecovery = 0_ticks;
                if (slot != healthy)
                    member.SetCondition(blocked, 0);
                if (sleepOverlay)
                    member.SetCondition(CONDITION_SLEEP, 0);
                if (slot == wake) {
                    member.conditions.resetAll();
                    member.SetCondition(CONDITION_SLEEP, 0);
                }
            }
            EXPECT_EQ(pParty->canActCount(), healthy >= 0 ? 1 : 0);
            pParty->setActiveCharacterIndex(0);
            std::vector<std::vector<Time>> expected;
            for (const auto &member : pParty->pCharacters) {
                auto &bank = expected.emplace_back();
                for (Condition condition : allConditions())
                    bank.push_back(member.conditions.get(condition));
            }
            const auto vitals = sc::rosterVitals();
            const auto items = sc::physicalItems();
            const auto xp = sc::experience();
            const auto identities = sc::retainedIdentities();
            const Time time = pParty->GetPlayingTime();
            const int awakened = !resting && healthy < 0 && (wake >= 0 || blocked == CONDITION_SLEEP) ? std::max(0, wake) : -1;
            if (awakened >= 0)
                expected[awakened][std::to_underlying(CONDITION_SLEEP)] = Time();
            maybeWakeSoloSurvivor();
            updatePartyDeathState();
            dropFocusFromIncapacitatedCharacter();
            const bool canAct = healthy >= 0 || awakened >= 0;
            EXPECT_EQ(pParty->canActCount(), canAct ? 1 : 0);
            EXPECT_EQ(uGameState, resting || canAct ? GAME_STATE_PLAYING : GAME_STATE_PARTY_DIED);
            if (resting) {
                EXPECT_EQ(pParty->activeCharacterIndex(), 0);
            } else if (canAct) {
                ASSERT_TRUE(pParty->hasActiveCharacter());
                EXPECT_EQ(pParty->activeCharacterIndex(), healthy >= 0 ? healthy : awakened);
            } else {
                EXPECT_FALSE(pParty->hasActiveCharacter());
            }
            for (int slot = 0; slot < count; ++slot)
                for (Condition condition : allConditions())
                    EXPECT_EQ(pParty->pCharacters[slot].conditions.get(condition), expected[slot][std::to_underlying(condition)]);
            EXPECT_EQ(sc::rosterVitals(), vitals);
            EXPECT_EQ(sc::physicalItems(), items);
            EXPECT_EQ(sc::experience(), xp);
            EXPECT_EQ(sc::retainedIdentities(), identities);
            EXPECT_EQ(pParty->GetPlayingTime(), time);
        });
        ++rows;
    };
    constexpr std::array blockers = {CONDITION_SLEEP, CONDITION_PARALYZED, CONDITION_UNCONSCIOUS,
        CONDITION_DEAD, CONDITION_PETRIFIED, CONDITION_ERADICATED};
    for (int count = 1; count <= 5; ++count)
        for (Condition blocked : blockers)
            for (int healthy = -1; healthy < count; ++healthy)
                for (bool resting : {false, true})
                    ASSERT_NO_FATAL_FAILURE(probe(count, blocked, healthy, resting, false, -1));
    for (Condition blocked : blockers)
        if (blocked != CONDITION_SLEEP)
            ASSERT_NO_FATAL_FAILURE(probe(5, blocked, -1, false, true, -1));
    for (int count = 1; count <= 5; ++count)
        for (int wake = 0; wake < count; ++wake)
            for (bool resting : {false, true})
                ASSERT_NO_FATAL_FAILURE(probe(count, CONDITION_PARALYZED, -1, resting, true, wake));
    EXPECT_EQ(rows, 275);
    ::testing::Test::RecordProperty("initialized_games", 1);
    ::testing::Test::RecordProperty("direct_wake_defeat_focus_rows", rows);
}


namespace live_kill_xp_test {
void pointAtBody(EngineController &game, int actor) {
    try {
        game.pointMouseAtActor(actor);
        return;
    } catch (const Exception &) {
        // Corpse art can be below the center probe, so retain the existing real viewport ray fallback.
    }
    const auto button = std::ranges::find(pPrimaryWindow->vButtons, "Game_Viewport", &GUIButton::id);
    ASSERT_NE(button, pPrimaryWindow->vButtons.end());
    const Recti rect = (*button)->rect;
    for (int y = rect.y + rect.h - 3; y >= rect.y; y -= 4)
        for (int x = rect.x + 2; x < rect.x + rect.w; x += 4) {
            const auto hit = engine->PickMouse(engine->config->gameplay.RangedAttackDepth.value(), x, y, &vis_anything_filter, &vis_face_filter);
            if (hit.pid != Pid::actor(actor))
                continue;
            game.moveMouse({x, y});
            game.tick();
            if (engine->PickMouseForTargeting().pid == Pid::actor(actor))
                return;
        }
    FAIL() << "No original viewport ray reaches XP cohort actor " << actor;
}
void earnDeath(EngineController &game, int actor, int share) {
    namespace sc = systems_combat;
    auto expected = sc::experience();
    expected[0] += share;
    expected[49] += share;
    const auto items = ore_test::ownedItems(*pParty);
    const auto gold = pParty->GetGold();
    std::vector<decltype(pParty->pCharacters[0]._achievedAwardsBits)> awards;
    for (const auto &body : pParty->pCharacters.roster())
        awards.push_back(body._achievedAwardsBits);
    for (int attempt = 0; attempt < 12 && !pActors[actor].IsNotAlive(); ++attempt) {
        ASSERT_NO_FATAL_FAILURE(sc::waitReady(game, 0));
        ASSERT_NO_FATAL_FAILURE(sc::select(game, 0));
        game.goToGame();
        game.teleportTo(engine->_currentLoadedMapId, pActors[actor].pos - Vec3f(300, 0, 0), 0);
        ASSERT_NO_FATAL_FAILURE(pointAtBody(game, actor));
        ASSERT_EQ(engine->PickMouseForTargeting().pid, Pid::actor(actor));
        ASSERT_LT((pActors[actor].pos - pParty->pos).length() - pActors[actor].radius, 407.2f);
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
    }
    for (int frame = 0; frame < 100 && pActors[actor].aiState == Dying; ++frame)
        game.tick();
    ASSERT_EQ(pActors[actor].aiState, Dead);
    EXPECT_EQ(pActors[actor].hp, 0);
    EXPECT_EQ(sc::experience(), expected);
    EXPECT_EQ(ore_test::ownedItems(*pParty), items);
    EXPECT_EQ(pParty->GetGold(), gold);
    for (size_t id = 0; id < awards.size(); ++id)
        EXPECT_EQ(pParty->pCharacters.rosterAt(id)._achievedAwardsBits, awards[id]);
    const auto settled = sc::experience();
    game.tick(5);
    EXPECT_EQ(sc::experience(), settled); // Stable Dead updates are not another earned death.
}
} // namespace live_kill_xp_test

GAME_TEST(MM8SystemsCombat, LiveActorExperienceAndReanimatedSecondDeathKeepNativeAmountsAndZeroProducerGateFromOneGame) {
    namespace sc = systems_combat;
    namespace xp = live_kill_xp_test;
    ASSERT_NO_FATAL_FAILURE(sc::create(game));
    const std::array<size_t, 2> occupied = {0, 49};
    pParty->pCharacters.setActiveRosterIds(occupied); // Explicit retained combat owners, no natural recruitment claim.
    for (size_t slot = 0; slot < occupied.size(); ++slot) {
        sc::body(pParty->pCharacters[slot]);
        GameUI_ReloadPlayerPortraits(slot, pParty->pCharacters[slot].uCurrentFace);
    }
    auto &hero = pParty->pCharacters[0];
    hero.classType = CLASS_MM8_LICH;
    hero.setSkillValue(SKILL_DARK, CombinedSkillValue(10, MASTERY_EXPERT));
    hero.setSpellKnown(SPELL_DARK_REANIMATE);
    ASSERT_GE(hero.maxSkillMastery(SKILL_DARK), MASTERY_EXPERT);
    ASSERT_NO_FATAL_FAILURE(sc::equip(hero, static_cast<ItemId>(79), ITEM_SLOT_MAIN_HAND));
    hero.setSkillValue(SKILL_STAFF, CombinedSkillValue(10, MASTERY_NOVICE));
    hero._stats[ATTRIBUTE_MIGHT] = 200;
    hero.mana = 1000;
    ASSERT_EQ(pMonsterStats->infos[static_cast<MonsterId>(4)].exp, 56u);
    int deaths = 0;
    for (bool zero : {false, true}) {
        SCOPED_TRACE(fmt::format("live actor XP zero{}", zero));
        ASSERT_NO_FATAL_FAILURE(sc::resetScene(game));
        Actor *target = game.spawnMonster(sc::ahead(300), static_cast<MonsterId>(4), SPAWN_DUMMY | SPAWN_NO_RESISTANCES);
        const int actor = target->id;
        target->hp = target->monsterInfo.hp = 1; // Declared encounter prerequisite, HP still reaches death only through real attack input.
        target->monsterInfo.ac = 0;
        target->monsterInfo.exp = zero ? 0 : 113; // Native live record amount, deliberately distinguishable from the original table56.
        ASSERT_TRUE(target->buffs[ACTOR_BUFF_PARALYZED].Apply(pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_MASTER, 0, 0, -1));
        ASSERT_NO_FATAL_FAILURE(xp::earnDeath(game, actor, zero ? 0 : 56)); // Original438106/4388FC/438D82 pass live EXP, then425632 integer-splits113/2.
        ++deaths;
        if (zero)
            continue;
        ASSERT_NO_FATAL_FAILURE(sc::waitReady(game, 0));
        ASSERT_NO_FATAL_FAILURE(sc::select(game, 0));
        const auto before = sc::experience();
        const auto items = ore_test::ownedItems(*pParty);
        const int mana = hero.mana;
        game.castSpell(0, SPELL_DARK_REANIMATE);
        game.tick();
        ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
        ASSERT_NO_FATAL_FAILURE(xp::pointAtBody(game, actor));
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick(3);
        ASSERT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
        ASSERT_GT(pActors[actor].hp, 0);
        EXPECT_EQ(hero.mana, mana - 10); // Native89 Expert fee from original4F6860, independent literal.
        EXPECT_GT(hero.timeToRecovery, 0_ticks);
        EXPECT_EQ(sc::experience(), before);
        EXPECT_EQ(ore_test::ownedItems(*pParty), items);
        EXPECT_EQ(pActors[actor].monsterInfo.exp, 113u); // Original42CA98 clears treasure fields but retains live EXP124.
        EXPECT_EQ(pActors[actor].monsterInfo.treasureDropChance, 0);
        EXPECT_EQ(pActors[actor].monsterInfo.goldDiceRolls, 0);
        for (int frame = 0; frame < 100 && pActors[actor].aiState == Resurrected; ++frame)
            game.tick();
        ASSERT_FALSE(pActors[actor].IsNotAlive());
        testing::Test::RecordProperty("reanimated_target_distance_before_second_death", (pActors[actor].pos - pParty->pos).length());
        ASSERT_NO_FATAL_FAILURE(xp::earnDeath(game, actor, 56)); // This second earned death is a new native settlement, not a stale Dead repeat.
        ++deaths;
    }
    static_assert(offsetof(Actor_MM8, monsterInfo) + offsetof(MonsterInfo_MM8, exp) == 124);
    int reflectionContacts = 0;
    for (bool projectile : {false, true}) {
        SCOPED_TRACE(fmt::format("PainReflection incoming projectile{}", projectile));
        ASSERT_NO_FATAL_FAILURE(sc::resetScene(game));
        for (auto &body : pParty->pCharacters) {
            body.conditions.resetAll();
            body.health = 10000;
        }
        ASSERT_NO_FATAL_FAILURE(sc::waitReady(game, 0));
        hero.mana = 1000;
        hero.setSkillValue(SKILL_DARK, CombinedSkillValue(10, MASTERY_MASTER));
        hero.setSpellKnown(SPELL_DARK_PAIN_REFLECTION);
        game.castSpell(0, SPELL_DARK_PAIN_REFLECTION); // Actual Master party producer, either incoming recipient owns the acquired effect.
        game.tick(2);
        ASSERT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
        EXPECT_EQ(hero.mana, 1000 - mm8::executable().i16(0x4F6860 + 20 * 95 + 4)); // Independent original95Master fee.
        EXPECT_GT(hero.timeToRecovery, 0_ticks);
        for (const auto &body : pParty->pCharacters)
            ASSERT_TRUE(body.pCharacterBuffs[CHARACTER_BUFF_PAIN_REFLECTION].Active());
        ASSERT_NO_FATAL_FAILURE(sc::waitReady(game, 0));
        engine->config->debug.NoDamage.setValue(false);
        Actor *source = game.spawnMonster(sc::ahead(projectile ? 800 : 200), static_cast<MonsterId>(4), SPAWN_STATIONARY | SPAWN_NO_RESISTANCES);
        const int actor = source->id;
        source->hp = source->monsterInfo.hp = 1;
        source->monsterInfo.exp = 113;
        source->monsterInfo.level = 100;
        source->monsterInfo.aiType = MONSTER_AI_SUICIDE;
        source->monsterInfo.specialAttackType = SPECIAL_ATTACK_NONE;
        source->monsterInfo.attack1Type = DAMAGE_PHYSICAL;
        source->monsterInfo.attack1DamageDiceRolls = source->monsterInfo.attack1DamageDiceSides = 0;
        source->monsterInfo.attack1DamageBonus = 64;
        source->monsterInfo.attack1MissileType = projectile ? MONSTER_PROJECTILE_ARROW : MONSTER_PROJECTILE_NONE;
        source->monsterInfo.attack2Chance = 0;
        source->monsterInfo.spell1UseChance = source->monsterInfo.spell2UseChance = 0;
        auto expected = sc::experience();
        expected[0] += 56;
        expected[49] += 56;
        const auto items = ore_test::ownedItems(*pParty);
        const auto gold = pParty->GetGold();
        auto windup = actorTapes.aiState(actor);
        auto hp = charTapes.hps();
        auto flights = tapes.custom([actor] {
            return std::ranges::any_of(pSpriteObjects, [actor](const SpriteObject &sprite) {
                return sprite.uObjectDescID && sprite.spell_caster_pid == Pid::actor(actor);
            });
        });
        sc::UpperIntegerRollsRandom upper;
        RandomEngine *old = grng;
        MM_AT_SCOPE_EXIT(grng = old);
        grng = &upper;
        test.startTaping();
        game.tick();
        for (int frame = 0; frame < 1500 && pActors[actor].aiState != Dead; ++frame)
            game.tick();
        ASSERT_EQ(pActors[actor].aiState, Dead);
        EXPECT_CONTAINS(windup, projectile ? AttackingRanged1 : AttackingMelee);
        ASSERT_EQ(hp.front().size(), 2u);
        EXPECT_LT(hp.back()[0] + hp.back()[1], hp.front()[0] + hp.front()[1]);
        if (projectile)
            EXPECT_CONTAINS(flights, true);
        else
            EXPECT_EQ(flights, tape(false));
        EXPECT_EQ(sc::experience(), expected);
        EXPECT_EQ(ore_test::ownedItems(*pParty), items);
        EXPECT_EQ(pParty->GetGold(), gold);
        const auto settled = sc::experience();
        game.tick(5);
        EXPECT_EQ(sc::experience(), settled);
        test.stopTaping();
        ++reflectionContacts;
        ++deaths;
    }
    ASSERT_NO_FATAL_FAILURE(sc::resetScene(game));
    engine->config->debug.NoDamage.setValue(false);
    for (auto &body : pParty->pCharacters) {
        body.conditions.resetAll();
        body.health = 10000;
    }
    ASSERT_NO_FATAL_FAILURE(sc::waitReady(game, 0));
    hero.mana = 1000;
    hero.setSkillValue(SKILL_DARK, CombinedSkillValue(10, MASTERY_MASTER));
    hero.setSpellKnown(SPELL_DARK_ARMAGEDDON);
    hero.uNumArmageddonCasts = 0;
    ASSERT_EQ(pParty->armageddon_timer, 0_ticks);
    Actor *victim = game.spawnMonster(sc::ahead(600), static_cast<MonsterId>(4), SPAWN_DUMMY | SPAWN_NO_RESISTANCES);
    const int actor = victim->id;
    victim->hp = victim->monsterInfo.hp = 1;
    victim->monsterInfo.exp = 113;
    auto expected = sc::experience();
    // Original401BE5 uses live EXP only as a gate, then401BEB..401BF5 reloads static table EXP56.
    expected[0] += 28;
    expected[49] += 28;
    const auto items = ore_test::ownedItems(*pParty);
    game.castSpell(0, SPELL_DARK_ARMAGEDDON); // Real source establishes its original countdown and damage owner.
    game.tick();
    ASSERT_GT(pParty->armageddon_timer, 0_ticks);
    for (int frame = 0; frame < 400 && pParty->armageddon_timer > 0_ticks; ++frame)
        game.tick();
    ASSERT_EQ(pParty->armageddon_timer, 0_ticks);
    for (int frame = 0; frame < 100 && pActors[actor].aiState == Dying; ++frame)
        game.tick();
    ASSERT_EQ(pActors[actor].aiState, Dead);
    EXPECT_EQ(sc::experience(), expected);
    EXPECT_EQ(ore_test::ownedItems(*pParty), items);
    EXPECT_EQ(hero.uNumArmageddonCasts, 1);
    EXPECT_EQ(hero.mana, 945); // Original98 Master fee55.
    const auto settled = sc::experience();
    game.tick(5);
    EXPECT_EQ(sc::experience(), settled);
    ++deaths;
    EXPECT_EQ(deaths, 6);
    EXPECT_EQ(reflectionContacts, 2);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_earned_deaths", deaths);
    testing::Test::RecordProperty("actual_Reanimate_between_deaths", 1);
    testing::Test::RecordProperty("different_live_EXP_amount_kills", 5);
    testing::Test::RecordProperty("actual_reflected_melee_and_projectile_deaths", reflectionContacts);
    testing::Test::RecordProperty("actual_Armageddon_countdown_deaths", 1);
    testing::Test::RecordProperty("zero_live_EXP_kills", 1);
}
