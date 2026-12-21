#include <algorithm>
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8SystemsEquipmentHelpers.h"

#include "Application/GameConfig.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8MasteryTraining.h"
#include "Engine/MM8/MM8Portraits.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Random/Random.h"
#include "Engine/Timer.h"
#include "GUI/UI/UIRest.h"
#include "GUI/UI/UIStatusBar.h"
#include "Utility/Math/TrigLut.h"
#include "Utility/ScopeGuard.h"

namespace gm_axe_input_test {
namespace se = mm8_systems_equipment;
constexpr ItemId axe = static_cast<ItemId>(31);
constexpr ItemId sword = static_cast<ItemId>(1);
constexpr ItemId battleaxe = static_cast<ItemId>(36);
constexpr Vec3f site = {13858, -19595, 1};
using Fields = std::tuple<int64_t, int, Mastery, int, int, bool>;
using Inventory = std::map<int, std::tuple<int, int, int, int, int, int, MM8ItemRecord>>;

Fields fields(const SpellBuff &buff) {
    return {buff.expireTime.ticks(), buff.power, buff.skillMastery, buff.overlayId, buff.caster, buff.isGM};
}
std::vector<Fields> bank(const Actor &actor) {
    std::vector<Fields> result;
    for (const auto &buff : actor.buffs)
        result.push_back(fields(buff));
    for (const auto &buff : actor.mm8Buffs)
        result.push_back(fields(buff));
    return result;
}
Inventory inventory(const Character &body) {
    Inventory result;
    for (auto entry : body.inventory.entries()) {
        const auto rect = entry.geometry();
        result.emplace(entry.index(), std::tuple(std::to_underlying(entry.zone()), rect.x, rect.y, rect.w, rect.h,
            std::to_underlying(entry.slot()), captureMM8WorldItem(*entry, mm8::liveInventoryContext())));
    }
    return result;
}
// Every integer request is retained. The selected target uses level4/Physical1: incoming Physical damage draws31,
// while the independent physical effect save draws32. Neither can be mistaken for the default GM-Axe chance60.
class Draws final : public RandomEngine {
 public:
    float randomFloat() override { return 0.5f; }
    int random(int hi) override {
        const int value = peek(hi);
        calls.emplace_back(hi, value);
        return value;
    }
    int peek(int hi) const override {
        if (hi == hitBound) return hitValue;
        if (hi == 60) return axeValue;
        if (hi == 32) return effectValue;
        if (hi == 31) return 0;
        return hi - 1;
    }
    void seed(int) override {}
    int count(int bound) const {
        return std::ranges::count_if(calls, [bound](const auto &call) { return call.first == bound; });
    }
    int hitBound = 0;
    int hitValue = 0;
    int axeValue = 0;
    int effectValue = 29;
    std::vector<std::pair<int, int>> calls;
};

struct Row {
    int rank;
    Mastery mastery;
    int percentile;
    int effect;
    bool nonAxe = false;
    bool broken = false;
    bool twoHand = false;
    bool miss = false;
};

void readyBody(EngineController &game, const Row &row) {
    game.goToGame();
    for (Actor &actor : pActors)
        actor.aiState = Removed;
    pParty->pPartyBuffs.fill(SpellBuff{});
    game.teleportTo(engine->_currentLoadedMapId, site, 90);
    Character &body = pParty->pCharacters[se::targetSlot];
    body.inventory.clear();
    body.conditions.resetAll();
    body.pCharacterBuffs.fill(SpellBuff{});
    body.mm8CharacterBuffs.fill(SpellBuff{});
    body.mm8ClassForm.reset();
    body.mm8Appearance.reset();
    bool legal = false;
    int nativeClass = -1;
    for (int native = 0; native < mm8::kClassCount && !legal; ++native) {
        const auto &caps = mm8::masteryTrainingRules().caps[native];
        if (caps[*mm8::nativeSkill(SKILL_AXE)] < std::to_underlying(MASTERY_GRANDMASTER) ||
            caps[*mm8::nativeSkill(SKILL_SWORD)] < std::to_underlying(MASTERY_NOVICE))
            continue;
        body.classType = *mm8::engineClass(native);
        for (int face = 0; face < mm8::kClassFaceCount; ++face) {
            const int family = mm8::portraitRules().nativeClasses[face];
            if (family == native || family == (native & ~1)) {
                body.uCurrentFace = face;
                nativeClass = native;
                legal = true;
                break;
            }
        }
    }
    ASSERT_TRUE(legal) << "Declared native class/body must admit GM Axe and ordinary Sword";
    ASSERT_GE(nativeClass, 0);
    GameUI_ReloadPlayerPortraits(se::targetSlot, body.uCurrentFace);
    ASSERT_EQ(body.maxSkillMastery(SKILL_AXE), MASTERY_GRANDMASTER);
    for (int native = 0; native < mm8::kSkillCount; ++native)
        body.setSkillValue(*mm8::engineSkill(native), CombinedSkillValue::none());
    body.setSkillValue(SKILL_AXE, CombinedSkillValue(row.rank, row.mastery));
    body.setSkillValue(SKILL_SWORD, CombinedSkillValue::novice());
    for (Attribute stat : allStatAttributes())
        body._stats[stat] = 13;
    body._statBonuses.fill(0);
    body._some_attack_bonus = body._melee_dmg_bonus = body._ranged_atk_bonus = body._ranged_dmg_bonus = 0;
    body.uBirthYear = pParty->uCurrentYear - 25;
    body.sAgeModifier = body.sLevelModifier = 0;
    body.health = body.GetMaxHealth();
    body.mana = 17;
    body.timeToRecovery = 0_ticks;
    ASSERT_EQ(body.getActualSkillValue(SKILL_AXE).level(), std::min(row.rank, 60));
    ASSERT_TRUE(body.inventory.tryAdd(effect_test::nativeItem(axe)));
    ASSERT_EQ(Item(axe).skill(), SKILL_AXE);
    ASSERT_EQ(Item(axe).type(), ITEM_TYPE_SINGLE_HANDED);
    if (row.nonAxe) {
        ASSERT_TRUE(body.inventory.tryAdd(effect_test::nativeItem(sword)));
        ASSERT_NO_FATAL_FAILURE(se::equip(game, sword));
        ASSERT_EQ(body.inventory.find(axe).zone(), INVENTORY_ZONE_GRID);
    } else {
        const ItemId id = row.twoHand ? battleaxe : axe;
        if (row.twoHand) {
            ASSERT_TRUE(body.inventory.tryAdd(effect_test::nativeItem(id)));
            ASSERT_EQ(Item(id).skill(), SKILL_AXE);
            ASSERT_EQ(Item(id).type(), ITEM_TYPE_TWO_HANDED);
        }
        ASSERT_NO_FATAL_FAILURE(se::equip(game, id));
        ASSERT_EQ(body.inventory.find(id).slot(), ITEM_SLOT_MAIN_HAND);
        if (row.broken)
            body.inventory.find(id)->SetBroken(); // Declared broken source fixture, not an actual break acquisition.
    }
    // The only native GM-Axe class has no Shield skill. Compare its legal one-/two-handed axes without
    // manufacturing an illegal shield or offhand Axe; both must leave the native offhand empty.
    ASSERT_FALSE(body.inventory.entry(ITEM_SLOT_OFF_HAND));
    game.goToGame();
    for (int slot = 0; slot < std::ssize(pParty->pCharacters); ++slot)
        pParty->pCharacters[slot].timeToRecovery = slot == se::targetSlot ? 0_ticks : 100000_ticks;
    pParty->setActiveCharacterIndex(se::targetSlot); // Ready owner fixture; the attack itself is the actual A key.
}

void spawn(EngineController &game, int side, int *result) {
    const Vec3f position = site + Vec3f(side, 300, 0);
    Actor *created = game.spawnMonster(position, static_cast<MonsterId>(4), SPAWN_DUMMY);
    ASSERT_NE(created, nullptr);
    const int id = created->id;
    Actor &actor = pActors[id];
    actor.hp = actor.monsterInfo.hp = 10000;
    actor.monsterInfo.ac = 40;
    actor.monsterInfo.level = 4;
    actor.monsterInfo.resPhysical = 1;
    actor.monsterInfo.resEarth = 200; // A wrong Earth effect gate cannot silently stand in for the Physical hook.
    actor.monsterInfo.exp = 0;
    actor.buffs.fill(SpellBuff{});
    actor.mm8Buffs.fill(SpellBuff{});
    actor.moveSpeed = 0;
    actor.aiState = Standing;
    actor.currentActionTime = 0_ticks;
    actor.currentActionLength = Duration::fromHours(2);
    actor.monsterInfo.recoveryTime = Duration::fromHours(2); // Declared stationary/cooldown scene, not paralysis.
    ASSERT_TRUE(actor.CanAct()); // The original GF effect-hook entry retains this predicate.
    ASSERT_TRUE(actor.CanBeDamaged());
    ASSERT_FALSE(actor.buffs[ACTOR_BUFF_HALVED_ARMOR].Active());
    *result = id;
}

void waitUntilExpired(EngineController &game, Time end) {
    // Move away on the same loaded map so hostile proximity doesn't replace the expiry test with rest refusal.
    Vec3f away = site + Vec3f(0, 12000, 0);
    bool water = false;
    int floorFace = -1;
    away.z = ODM_GetFloorLevel(away, &water, &floorFace) + 1;
    ASSERT_FALSE(water) << "Declared same-map waiting site must be ordinary dry ground";
    game.teleportTo(engine->_currentLoadedMapId, away, 90);
    game.goToGame();
    game.tick(2);
    game.pressAndReleaseKey(PlatformKey::KEY_R);
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_REST);
    for (int step = 0; step < 16 && pParty->GetPlayingTime() <= end; ++step) {
        game.pressGuiButton("Rest_Wait5Minutes");
        game.tick();
        for (int frame = 0; frame < 200 && remainingRestTime; ++frame)
            game.tick();
        ASSERT_EQ(remainingRestTime, 0_ticks);
    }
    ASSERT_GT(pParty->GetPlayingTime(), end);
    game.goToGame();
    game.teleportTo(engine->_currentLoadedMapId, site, 90);
    game.tick(2);
}
} // namespace gm_axe_input_test

// Current shared core intentionally permits paralyzed damageable targets as well (preserved upstream76006020),
// while the original GF hook's caller retained CanAct. This matrix keeps all positive targets able to act and
// isolates the common GM-Axe contract; it does not claim full original/GF AI-state or hidden-INI emulation.
GAME_TEST(MM8GMAxeInput, ActualNativeAxeChancePhysicalSavePayloadNextHitAndExpiryShareOneInitializedGame) {
    namespace a = gm_axe_input_test;
    namespace se = mm8_systems_equipment;
    const bool oldNoDamage = engine->config->debug.NoDamage.value();
    const bool oldNoActors = engine->config->debug.NoActors.value();
    const bool oldShowHits = engine->config->settings.ShowHits.value();
    MM_AT_SCOPE_EXIT(engine->config->debug.NoDamage.setValue(oldNoDamage);
        engine->config->debug.NoActors.setValue(oldNoActors); engine->config->settings.ShowHits.setValue(oldShowHits));
    ASSERT_NO_FATAL_FAILURE(se::initialize(game));
    engine->config->debug.NoActors.setValue(false);
    engine->config->settings.ShowHits.setValue(true);
    const std::array rows = {
        a::Row{10, MASTERY_GRANDMASTER, 9, 29}, a::Row{10, MASTERY_GRANDMASTER, 10, 29},
        a::Row{60, MASTERY_GRANDMASTER, 59, 29}, a::Row{63, MASTERY_GRANDMASTER, 59, 29},
        a::Row{10, MASTERY_MASTER, 9, 29}, a::Row{10, MASTERY_GRANDMASTER, 9, 29, true},
        a::Row{10, MASTERY_GRANDMASTER, 9, 30}, a::Row{10, MASTERY_GRANDMASTER, 9, 29, false, false, true},
        a::Row{10, MASTERY_GRANDMASTER, 9, 29, false, true},
        a::Row{10, MASTERY_GRANDMASTER, 9, 29, false, false, false, true}
    };
    int target = -1;
    auto hp = tapes.custom([&] { return pActors[target].hp; });
    auto half = tapes.custom([&] { return pActors[target].buffs[ACTOR_BUFF_HALVED_ARMOR].Active(); });
    auto recovery = charTapes.isRecovering(se::targetSlot);
    auto status = tapes.statusBar();
    AccessibleVector<int> actionHp;
    AccessibleVector<bool> actionHalf;
    AccessibleVector<bool> actionRecovery;
    AccessibleVector<std::string> actionStatus;
    int contacts = 0;
    int consumers = 0;
    for (size_t index = 0; index < rows.size(); ++index) {
        const auto &row = rows[index];
        SCOPED_TRACE(index);
        ASSERT_NO_FATAL_FAILURE(a::readyBody(game, row));
        ASSERT_NO_FATAL_FAILURE(a::spawn(game, 0, &target));
        int other = -1;
        ASSERT_NO_FATAL_FAILURE(a::spawn(game, 900, &other));
        const auto otherBuffs = a::bank(pActors[other]);
        const auto owners = se::bodies();
        Character &hero = pParty->pCharacters[se::targetSlot];
        const auto owned = a::inventory(hero);
        const auto experience = hero.experience;
        const int mana = hero.mana;
        const int health = hero.health;
        const int gold = pParty->GetGold();
        const int food = pParty->GetFood();
        const int rank = std::min(row.rank, 60);
        const ItemId weapon = row.nonAxe ? a::sword : row.twoHand ? a::battleaxe : a::axe;
        const int attack = row.broken ? 0 : row.nonAxe ? 1 + Item(weapon).GetDamageMod() : rank + Item(weapon).GetDamageMod();
        ASSERT_EQ(hero.GetActualAttack(false), attack); // Independent declared accuracy13/weapon/rank prerequisites.
        a::Draws random;
        random.axeValue = row.percentile;
        random.effectValue = row.effect;
        RandomEngine *previous = grng;
        ScopeGuard restore([&] { grng = previous; });
        grng = &random;
        auto attackInput = [&](int naturalArmor, int roll) {
            game.goToGame();
            hero.timeToRecovery = 0_ticks; // Declared independent ready action, never a recovery-progression claim.
            pParty->setActiveCharacterIndex(se::targetSlot);
            game.pointMouseAtActor(target);
            random.hitBound = naturalArmor + 2 * attack + 30;
            random.hitValue = roll < 0 ? random.hitBound - 1 : roll;
            ASSERT_GE(random.hitValue, 0);
            ASSERT_LT(random.hitValue, random.hitBound);
            random.calls.clear();
            engine->_statusBar->clearEvent(); // UI observer baseline; no prior row's effect text can satisfy this row.
            test.startTaping();
            game.tick(); // Seed a current baseline, including when it equals the previous action's last value.
            ASSERT_GT(hp.size(), 0u);
            ASSERT_GT(half.size(), 0u);
            ASSERT_GT(recovery.size(), 0u);
            ASSERT_GT(status.size(), 0u);
            const size_t hpStart = hp.size() - 1;
            const size_t halfStart = half.size() - 1;
            const size_t recoveryStart = recovery.size() - 1;
            const size_t statusStart = status.size() - 1;
            random.calls.clear(); // Only this actual A dispatch may satisfy its RNG witnesses.
            game.pressAndReleaseKey(PlatformKey::KEY_A);
            game.tick(2);
            test.stopTaping();
            actionHp.assign(hp.begin() + hpStart, hp.end());
            actionHalf.assign(half.begin() + halfStart, half.end());
            actionRecovery.assign(recovery.begin() + recoveryStart, recovery.end());
            actionStatus.assign(status.begin() + statusStart, status.end());
            EXPECT_EQ(random.count(random.hitBound), 1);
            EXPECT_CONTAINS(actionRecovery, true);
            std::string draws;
            for (const auto &[bound, value] : random.calls)
                draws += fmt::format("{}{}:{}", draws.empty() ? "" : ",", bound, value);
            testing::Test::RecordProperty(fmt::format("row{}_draws{}", index, contacts), draws);
            ++contacts;
        };
        const Time earliest = pParty->GetPlayingTime();
        ASSERT_NO_FATAL_FAILURE(attackInput(40, row.miss ? 54 : -1)); // Close native threshold55;54 is a genuine miss.
        const Time latest = pParty->GetPlayingTime();
        const bool candidate = !row.nonAxe && !row.broken && row.mastery == MASTERY_GRANDMASTER;
        const bool chance = candidate && row.percentile < rank;
        const bool acquired = chance && !row.miss && row.effect < 30;
        EXPECT_EQ(random.count(60), candidate ? 1 : 0);
        EXPECT_EQ(random.count(32), chance && !row.miss ? 1 : 0);
        EXPECT_EQ(actionHalf, acquired ? tape(false, true) : tape(false));
        const std::string effectMessage = localization->format(LSTR_S_HALVES_ARMOR_OF_S, hero.name, pActors[target].GetDisplayName());
        if (acquired)
            EXPECT_CONTAINS(actionStatus, effectMessage);
        else
            EXPECT_MISSES(actionStatus, effectMessage);
        EXPECT_EQ(pActors[target].monsterInfo.ac, 40); // Debuff changes the consumer, never stored natural AC.
        if (row.miss)
            EXPECT_EQ(actionHp, tape(10000));
        else
            EXPECT_LT(actionHp.delta(), 0);
        if (acquired) {
            const auto &buff = pActors[target].buffs[ACTOR_BUFF_HALVED_ARMOR];
            EXPECT_EQ(buff.skillMastery, MASTERY_GRANDMASTER);
            EXPECT_EQ(buff.power, 0);
            EXPECT_EQ(buff.overlayId, 0);
            EXPECT_EQ(buff.caster, -1);
            EXPECT_FALSE(buff.isGM);
            EXPECT_GE(buff.expireTime, earliest + Duration::fromMinutes(rank));
            EXPECT_LE(buff.expireTime, latest + Duration::fromMinutes(rank));
        }
        if (index == 0) {
            const Time expiry = pActors[target].buffs[ACTOR_BUFF_HALVED_ARMOR].expireTime;
            hero.setSkillValue(SKILL_AXE, CombinedSkillValue(10, MASTERY_MASTER)); // Prevent a second GM write/refresh.
            ASSERT_NO_FATAL_FAILURE(attackInput(20, 40)); // Independent halvedAC20 threshold35:40 must hit.
            EXPECT_EQ(random.count(60), 0);
            EXPECT_LT(actionHp.delta(), 0);
            EXPECT_EQ(pActors[target].buffs[ACTOR_BUFF_HALVED_ARMOR].expireTime, expiry);
            ++consumers;
            ASSERT_NO_FATAL_FAILURE(a::waitUntilExpired(game, expiry));
            EXPECT_FALSE(pActors[target].buffs[ACTOR_BUFF_HALVED_ARMOR].Active());
            ASSERT_NO_FATAL_FAILURE(attackInput(40, 40)); // NaturalAC40 threshold55: identical40 must now miss.
            EXPECT_EQ(random.count(60), 0);
            EXPECT_EQ(actionHp, tape(actionHp.front()));
            ++consumers;
        }
        EXPECT_EQ(a::inventory(hero), owned);
        EXPECT_EQ(hero.experience, experience);
        EXPECT_EQ(hero.mana, mana);
        EXPECT_EQ(hero.health, health);
        EXPECT_EQ(pParty->GetGold(), gold);
        EXPECT_EQ(pParty->GetFood(), food);
        EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        EXPECT_EQ(pActors[other].hp, 10000);
        EXPECT_EQ(a::bank(pActors[other]), otherBuffs);
        ASSERT_NO_FATAL_FAILURE(se::otherOwners(owners));
    }
    EXPECT_EQ(contacts, 12);
    EXPECT_EQ(consumers, 2);
    testing::Test::RecordProperty("new_game_initializations", 1);
    testing::Test::RecordProperty("actual_GM_Axe_matrix_rows", static_cast<int>(rows.size()));
    testing::Test::RecordProperty("actual_A_key_contacts", contacts);
    testing::Test::RecordProperty("actual_next_hit_and_expiry_controls", consumers);
    testing::Test::RecordProperty("policy", "shared_GF_default60_replacement_no_hidden_probability_off_emulation");
}
