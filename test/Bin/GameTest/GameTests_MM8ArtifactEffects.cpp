#include <algorithm>
#include <array>
#include <cstdint>
#include <cmath>
#include <numbers>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ItemEffectTestHelpers.h"
#include "MM8PassiveEffectsTestHelpers.h"
#include "MM8MissileDataTestHelpers.h"
#include "MM8ChestTestHelpers.h"
#include "Engine/AttackList.h"
#include "Engine/Localization.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/MM8/MM8ArtifactEffects.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8Executable.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/MM8/MM8Portraits.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Random/Random.h"
#include "Engine/Timer.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "Library/Platform/Application/PlatformApplication.h"

namespace {
void create(EngineController &game, Class clazz = CLASS_MM8_KNIGHT) {
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game, clazz));
    engine->config->debug.NoActors.setValue(true);
    // Existing passing MM8ActorAI neutral ground fixture, not a synthetic floor or changed collision map.
    game.teleportTo(pMapTable->GetMapInfo("pbp.odm"), {13858, -19595, 1}, 90);
    for (Actor &actor : pActors)
        actor.aiState = Removed;
    engine->config->debug.NoActors.setValue(false);
    auto &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    hero._stats[ATTRIBUTE_MIGHT] = 13;
    hero._stats[ATTRIBUTE_ACCURACY] = 200;
    hero._stats[ATTRIBUTE_SPEED] = 13;
    hero._stats[ATTRIBUTE_ENDURANCE] = 13;
    hero._stats[ATTRIBUTE_LUCK] = 13;
    hero.uLevel = 40; // Declared survivable combat fixture, not earned progression.
    hero.health = hero.GetMaxHealth();
    hero.setSkillValue(SKILL_ARMSMASTER, CombinedSkillValue::none());
}

void equip(EngineController &game, Item item) {
    auto &hero = pParty->pCharacters[0];
    ASSERT_TRUE(hero.CanEquip_RaceAndAlignmentCheck(item.itemId));
    if (isWeapon(item.type())) {
        ASSERT_GE(hero.maxSkillMastery(item.skill()), MASTERY_NOVICE);
        hero.setSkillValue(item.skill(), CombinedSkillValue(1, MASTERY_NOVICE));
    }
    const auto entry = hero.inventory.tryAdd(item);
    ASSERT_TRUE(entry);
    game.goToInventory(0);
    game.pressAndReleaseButton(BUTTON_LEFT, effect_test::point(entry));
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, item.itemId);
    game.pressAndReleaseButton(BUTTON_LEFT, {540, 180});
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    ASSERT_EQ(hero.inventory.find(item.itemId).zone(), INVENTORY_ZONE_EQUIPMENT);
    game.goToGame();
}

int target(EngineController &game, bool physicalImmune = true) {
    const Vec3f forward(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    Actor *actor = game.spawnMonster(pParty->pos + forward * 250, static_cast<MonsterId>(4), SPAWN_DUMMY | SPAWN_NO_RESISTANCES);
    ASSERT_NE(actor, nullptr);
    actor->hp = 10000;
    actor->monsterInfo.ac = 0;
    actor->monsterInfo.resPhysical = physicalImmune ? 200 : 0;
    return actor->id;
}

void attack(EngineController &game, int id) {
    ASSERT_NO_FATAL_FAILURE(effect_test::settle(game));
    // Selecting an already-active portrait opens its character record and hides the world billboards.
    if (!pParty->hasActiveCharacter() || pParty->activeCharacterIndex() != 0) {
        game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
        game.tick();
    }
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_TRUE(pParty->hasActiveCharacter());
    ASSERT_EQ(pParty->activeCharacterIndex(), 0);
    game.pointMouseAtActor(id);
    ASSERT_EQ(engine->PickMouseForTargeting().pid, Pid::actor(id));
    game.pressAndReleaseKey(PlatformKey::KEY_A);
    game.tick();
    ASSERT_GT(pParty->pCharacters[0].timeToRecovery, 0_ticks);
}

void impact(EngineController &game, ItemId weapon, bool fixed, bool fireImmune, int minimum, int maximum) {
    auto &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    ASSERT_NO_FATAL_FAILURE(equip(game, effect_test::nativeItem(weapon))); // Acquisition fixture, legal normal paperdoll input.
    engine->config->gameplay.FixMM8ElderaxeDamage.setValue(fixed);
    engine->config->gameplay.FixMM8ArtifactDamageRanges.setValue(fixed);
    const auto raw = ore_test::nativeItem(*hero.inventory.find(weapon));
    EXPECT_EQ(hero.GetAttackRecoveryTime(false), 80_ticks); // Elderaxe has native Swift in both modes.
    const int id = target(game);
    pActors[id].monsterInfo.resFire = fireImmune ? 200 : 0;
    pActors[id].monsterInfo.resWater = fireImmune ? 0 : 200;
    int damagingHits = 0;
    for (int attempt = 0; attempt < 12; ++attempt) {
        const int before = pActors[id].hp;
        ASSERT_NO_FATAL_FAILURE(attack(game, id));
        const int damage = before - pActors[id].hp;
        if (maximum == 0) {
            EXPECT_EQ(damage, 0); // Opposite-school immunity control, with real recovery on every attempt.
        } else if (damage) {
            ++damagingHits;
            EXPECT_GE(damage, minimum);
            EXPECT_LE(damage, maximum);
        }
    }
    if (maximum)
        EXPECT_GT(damagingHits, 0);
    EXPECT_EQ(ore_test::nativeItem(*hero.inventory.find(weapon)), raw);
    pActors[id].aiState = Removed;
    ASSERT_NO_FATAL_FAILURE(effect_test::settle(game));
}

void recoveryAttack(EngineController &game, Duration expected) {
    auto &hero = pParty->pCharacters[0];
    EXPECT_EQ(hero.GetAttackRecoveryTime(false), expected);
    const int id = target(game, false);
    const int health = pActors[id].hp;
    ASSERT_NO_FATAL_FAILURE(attack(game, id));
    const Duration charged = expected * debug_non_combat_recovery_mul * flt_debugrecmod3;
    // The real frame can reduce the newly published recovery once. No forced zero-recovery or direct attack call.
    EXPECT_LE(hero.timeToRecovery, charged);
    EXPECT_GE(hero.timeToRecovery, charged - gameTimer->dt() * 2);
    for (int attempt = 0; attempt < 12 && pActors[id].hp == health; ++attempt)
        ASSERT_NO_FATAL_FAILURE(attack(game, id));
    EXPECT_LT(pActors[id].hp, health);
    pActors[id].aiState = Removed;
    ASSERT_NO_FATAL_FAILURE(effect_test::settle(game));
}

float ground() {
    bool water = false;
    int face = -1;
    const float z = ODM_GetFloorLevel(pParty->pos, &water, &face);
    EXPECT_FALSE(water);
    return z;
}

void fall(EngineController &game, bool initialLanding, bool protectedLanding) {
    auto &hero = pParty->pCharacters[0];
    game.goToGame();
    const float floor = ground();
    hero.health = hero.GetMaxHealth();
    ASSERT_NO_FATAL_FAILURE(effect_test::settle(game));
    const int before = hero.health;
    const auto items = ore_test::ownedItems(*pParty);
    // Explicit fall-start geometry at a real native floor. Gravity, collision, speech and HP publication are runtime-owned.
    // Initial context starts exactly at the floor with a retained drop height, as after a frame-boundary landing.
    pParty->pos.z = initialLanding ? floor + 1 : floor + 1800;
    pParty->uFallStartZ = floor + 1800;
    pParty->velocity = {0, 0, initialLanding ? 0.0f : -600.0f};
    pParty->bFlying = false;
    pParty->uFlags &= ~(PARTY_FLAG_LANDING | PARTY_FLAG_JUMPING);
    int hpChanges = 0;
    int last = before;
    for (int frame = 0; frame < 400; ++frame) {
        game.tick();
        if (hero.health != last) {
            ++hpChanges;
            last = hero.health;
        }
        if (pParty->pos.z <= floor + 1 && frame > 2)
            break;
    }
    ASSERT_LE(pParty->pos.z, floor + 1);
    if (protectedLanding) {
        EXPECT_EQ(hero.health, before);
        EXPECT_EQ(hpChanges, 0);
    } else {
        EXPECT_LT(hero.health, before);
        EXPECT_EQ(hpChanges, 1); // Initial and post-collision branches cannot charge the same landing twice.
    }
    const int landed = hero.health;
    game.tick(3);
    EXPECT_EQ(hero.health, landed);
    EXPECT_EQ(ore_test::ownedItems(*pParty), items);
}
} // namespace

GAME_TEST(MM8ArtifactEffects, NativeArtifactConsumersUseTypedRangesAndDoNotBorrowMm7Identities) {
    ASSERT_NO_FATAL_FAILURE(create(game));
    auto *random = application->component<EngineRandomComponent>();
    const auto previous = random->captureGameplayState();
    MM_AT_SCOPE_EXIT(random->setType(previous.type); random->restoreGameplayState(previous));
    random->setType(RANDOM_ENGINE_SEQUENTIAL);
    struct Row { int id; DamageType type; int minimum; int bound; bool drain; };
    const std::array<Row, 10> rows = {{{500, DAMAGE_LIGHT, 10, 10, false}, {501, DAMAGE_DARK, 10, 10, false},
        {504, DAMAGE_FIRE, 6, 6, false}, {505, DAMAGE_FIRE, 10, 10, false}, {507, DAMAGE_BODY, 10, 10, false},
        {508, DAMAGE_BODY, 10, 0, true}, {510, DAMAGE_BODY, 10, 10, false}, {525, DAMAGE_FIRE, 10, 10, false},
        {527, DAMAGE_FIRE, 0, 0, true}, {529, DAMAGE_AIR, 4, 6, false}}};
    for (const auto [fixed, elderaxe] : std::array{std::pair{false, false}, std::pair{false, true},
            std::pair{true, false}, std::pair{true, true}}) {
        engine->config->gameplay.FixMM8ArtifactDamageRanges.setValue(fixed);
        engine->config->gameplay.FixMM8ElderaxeDamage.setValue(elderaxe);
        for (const auto &row : rows) {
            SCOPED_TRACE(row.id);
            Item item = effect_test::nativeItem(static_cast<ItemId>(row.id));
            const auto raw = ore_test::nativeItem(item);
            const int bound = row.bound ? row.bound + static_cast<int>(fixed) : 0;
            for (bool upper : {false, true}) {
                const uint32_t seed = bound ? bound - (upper ? 2 : 1) : 31;
                random->restoreGameplayState({RANDOM_ENGINE_SEQUENTIAL, {}, seed});
                DamageType type = DAMAGE_PHYSICAL;
                bool drain = false;
                EXPECT_EQ(item._439DF3_get_additional_damage(&type, &drain), row.minimum + (upper && bound ? bound - 1 : 0));
                EXPECT_EQ(type, row.id == 504 && elderaxe ? DAMAGE_WATER : row.type);
                EXPECT_EQ(drain, row.drain);
                EXPECT_EQ(random->captureGameplayState().sequentialState, seed + (bound ? 1 : 0));
                EXPECT_EQ(ore_test::nativeItem(item), raw);
            }
        }
        Item gauntlets = effect_test::nativeItem(static_cast<ItemId>(517)); // MM7 OldNick would incorrectly add Body8.
        DamageType type = DAMAGE_PHYSICAL;
        bool drain = true;
        EXPECT_EQ(gauntlets._439DF3_get_additional_damage(&type, &drain), 0);
        EXPECT_FALSE(drain);
        Item enchanted = effect_test::nativeItem(static_cast<ItemId>(1));
        enchanted.specialEnchantment = ITEM_ENCHANTMENT_OF_POISON;
        EXPECT_EQ(enchanted._439DF3_get_additional_damage(&type, &drain), 5); // Unmatched lookup retains generic enchantments.
        EXPECT_EQ(type, DAMAGE_BODY);
    }
}

GAME_TEST(MM8ArtifactEffects, LegalElderaxeHitsUseWaterByDefaultAndOriginalFireWhenDisabled) {
    ASSERT_NO_FATAL_FAILURE(create(game, CLASS_MM8_MINOTAUR)); // Native Minotaur family owns Elderaxe's artifact permission.
    for (bool fixed : {true, false})
        for (bool fireImmune : {true, false}) {
            SCOPED_TRACE(fixed);
            SCOPED_TRACE(fireImmune);
            const bool damage = fixed == fireImmune;
            ASSERT_NO_FATAL_FAILURE(impact(game, static_cast<ItemId>(504), fixed, fireImmune, 6, damage ? (fixed ? 12 : 11) : 0));
        }
}

GAME_TEST(MM8ArtifactEffects, HeraldBootsOrdinaryEquipAndActualAttacksShareOneSwiftReduction) {
    ASSERT_NO_FATAL_FAILURE(create(game));
    auto &hero = pParty->pCharacters[0];
    // Original native axe34, Novice1, Speed13: base100, no skill/Armsmaster/armor/haste reduction.
    ASSERT_EQ(pItemTable->items[static_cast<ItemId>(34)].skill, SKILL_AXE);
    ASSERT_NO_FATAL_FAILURE(equip(game, effect_test::nativeItem(static_cast<ItemId>(34))));
    EXPECT_EQ(hero.GetAttackRecoveryTime(false), 100_ticks);
    ASSERT_NO_FATAL_FAILURE(recoveryAttack(game, 100_ticks));
    ASSERT_TRUE(hero.inventory.tryAdd(effect_test::nativeItem(static_cast<ItemId>(518))));
    EXPECT_EQ(hero.GetAttackRecoveryTime(false), 100_ticks); // Backpack does not grant Swift.
    hero.inventory.take(hero.inventory.find(static_cast<ItemId>(518)));
    ASSERT_NO_FATAL_FAILURE(equip(game, effect_test::nativeItem(static_cast<ItemId>(518))));
    EXPECT_EQ(hero.GetActualSpeed(), 43); // Native518 adds30 to the unbuffed13 independently of its Swift correction.
    for (bool fixed : {true, false}) {
        engine->config->gameplay.FixMM8HeraldBoots.setValue(fixed);
        ASSERT_NO_FATAL_FAILURE(recoveryAttack(game, fixed ? 72_ticks : 92_ticks));
        hero.inventory.find(static_cast<ItemId>(518))->SetBroken();
        ASSERT_NO_FATAL_FAILURE(recoveryAttack(game, 100_ticks));
        hero.inventory.find(static_cast<ItemId>(518))->flags &= ~ITEM_BROKEN;
        // Declared genuine Swift-enchantment fixture on an ordinary weapon. It is not a new artifact-stat rule.
        hero.inventory.find(static_cast<ItemId>(34))->specialEnchantment = ITEM_ENCHANTMENT_SWIFT;
        ASSERT_NO_FATAL_FAILURE(recoveryAttack(game, 72_ticks)); // Native Speed43 subtracts8 in addition to the one Swift20 bucket.
        hero.inventory.find(static_cast<ItemId>(34))->specialEnchantment = ITEM_ENCHANTMENT_NULL;
    }
    hero.inventory.clear();
    ASSERT_NO_FATAL_FAILURE(equip(game, effect_test::nativeItem(static_cast<ItemId>(500))));
    ASSERT_NO_FATAL_FAILURE(recoveryAttack(game, 90_ticks)); // Native sword90. MM7's Puck alias must not subtract20.
}

GAME_TEST(MM8ArtifactEffects, ArchangelAndFeatherEnchantProtectNativeSpeechAndInitialLandingButGateOutdoorCollision) {
    ASSERT_NO_FATAL_FAILURE(create(game));
    engine->config->debug.NoDamage.setValue(false);
    auto &hero = pParty->pCharacters[0];
    auto speeches = tapes.speeches();
    test.startTaping();
    game.tick();
    for (bool fixed : {true, false}) {
        engine->config->gameplay.FixMM8FeatherFall.setValue(fixed);
        for (int equipment : {0, 522, 122, -522, -122, 536}) {
            SCOPED_TRACE(fixed);
            SCOPED_TRACE(equipment);
            hero.inventory.clear();
            const bool protectedItem = equipment == 522 || equipment == 122;
            if (equipment) {
                Item item = effect_test::nativeItem(static_cast<ItemId>(equipment < 0 ? -equipment : equipment));
                if (equipment == 122 || equipment == -122)
                    item.specialEnchantment = ITEM_ENCHANTMENT_OF_FEATHER_FALLING;
                ASSERT_NO_FATAL_FAILURE(equip(game, item));
                if (equipment < 0)
                    hero.inventory.find(item.itemId)->SetBroken(); // Declared condition fixture after legal ordinary equip.
            }
            EXPECT_EQ(hero.hasPersonalFeatherFall(), protectedItem);
            for (bool initial : {true, false}) {
                const size_t begin = speeches.size();
                ASSERT_NO_FATAL_FAILURE(fall(game, initial, protectedItem && (initial || fixed)));
                bool screamed = false;
                for (size_t i = begin; i < speeches.size(); ++i)
                    screamed |= std::ranges::find(speeches[i], SPEECH_FALLING) != speeches[i].end();
                EXPECT_EQ(screamed, !initial && !protectedItem);
            }
        }
    }

    // Actual Feather Fall scroll input proves that the personal collision option does not bypass party protection.
    hero.inventory.clear();
    ASSERT_NO_FATAL_FAILURE(effect_test::settle(game));
    const ItemId scroll = static_cast<ItemId>(312); // Native spell13 = Feather Fall, item spell number +299.
    ASSERT_EQ(mm8::spellForScroll(scroll), SPELL_AIR_FEATHER_FALL);
    const auto source = hero.inventory.tryAdd(effect_test::nativeItem(scroll));
    ASSERT_TRUE(source);
    const int mana = hero.mana;
    game.goToInventory(0);
    game.pressAndReleaseButton(BUTTON_LEFT, effect_test::point(source));
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, scroll);
    game.pressAndReleaseButton(BUTTON_RIGHT, mm8HudPortraitPosition(0) + Pointi(31, 40));
    game.tick(2); // Ordinary deferred scroll-use and spell queue, never a direct Apply or cast-message fixture.
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    ASSERT_FALSE(hero.inventory.find(scroll));
    ASSERT_TRUE(pParty->FeatherFallActive());
    EXPECT_EQ(hero.mana, mana);
    for (bool fixed : {true, false}) {
        engine->config->gameplay.FixMM8FeatherFall.setValue(fixed);
        const size_t begin = speeches.size();
        ASSERT_NO_FATAL_FAILURE(fall(game, false, true));
        ASSERT_NO_FATAL_FAILURE(fall(game, true, true));
        for (size_t i = begin; i < speeches.size(); ++i)
            EXPECT_TRUE(std::ranges::find(speeches[i], SPEECH_FALLING) == speeches[i].end());
    }
}


GAME_TEST(MM8NativeRecoveryProbe, Native533DoesNotBorrowMm7RecoveryWhileSyntheticSpecial17KeepsItsOwnConsumer) {
    ASSERT_NO_FATAL_FAILURE(create(game));
    auto &hero = pParty->pCharacters[0];
    hero.conditions.resetAll();
    hero.pCharacterBuffs.fill(SpellBuff{});
    hero.mm8CharacterBuffs.fill(SpellBuff{});
    pParty->pPartyBuffs.fill(SpellBuff{});
    ASSERT_GE(hero.maxSkillMastery(SKILL_LEATHER), MASTERY_NOVICE);
    hero.setSkillValue(SKILL_LEATHER, CombinedSkillValue::novice(10));
    const auto relic = static_cast<ItemId>(533);
    ASSERT_EQ(pItemTable->items[relic].type, ITEM_TYPE_ARMOUR);
    ASSERT_EQ(pItemTable->items[relic].skill, SKILL_LEATHER);
    ASSERT_EQ(pItemTable->items[relic].rarity, RARITY_RELIC);
    ItemId ordinary = ITEM_NULL;
    for (ItemId id : pItemTable->items.indices())
        if (pItemTable->items[id].type == ITEM_TYPE_ARMOUR && pItemTable->items[id].skill == SKILL_LEATHER &&
            pItemTable->items[id].rarity == RARITY_COMMON) {
            ordinary = id;
            break;
        }
    ASSERT_NE(ordinary, ITEM_NULL);
    int rows = 0;
    for (int source : {0, 1, 2}) {
        for (int state : {0, 1, 2}) { // Worn intact, worn broken, backpack.
            if (!source && state)
                continue;
            SCOPED_TRACE(fmt::format("source{} state{}", source, state));
            game.goToInventory(0);
            pParty->takeHoldingItem();
            hero.inventory.clear();
            if (source) {
                Item item = effect_test::nativeItem(source == 1 ? relic : ordinary);
                if (source == 2)
                    item.specialEnchantment = ITEM_ENCHANTMENT_OF_RECOVERY; // Explicit zero-generation-weight consumer fixture.
                if (state == 2) {
                    ASSERT_TRUE(hero.inventory.tryAdd(item));
                } else {
                    ASSERT_NO_FATAL_FAILURE(equip(game, item)); // Actual legal native armor input.
                    if (state == 1)
                        hero.inventory.entry(ITEM_SLOT_ARMOUR)->SetBroken(); // Declared negative state, not break acquisition.
                }
            }
            game.goToInventory(0); // Pause ordinary frame recovery around the exact consumer probe.
            const auto owned = ore_test::ownedItems(*pParty);
            const auto skill = hero.getSkillValue(SKILL_LEATHER);
            const int bonus = source == 2 && state == 0 ? 50 : 0;
            // Complete GOG48FDDD..48FE4A checks only Special17, not NUMBER533. Recover48FB86 calls it.
            EXPECT_EQ(hero.GetSpecialItemBonus(ITEM_ENCHANTMENT_OF_RECOVERY), bonus);
            bool first = false;
            bool second = false;
            bool clamped = true;
            game.runGameRoutine([&] {
                hero.timeToRecovery = 100_ticks; // Declared native recovery state, not an earned attack duration.
                first = hero.Recover(20_ticks);
                EXPECT_EQ(hero.timeToRecovery, bonus ? 70_ticks : 80_ticks);
                second = hero.Recover(20_ticks);
                EXPECT_EQ(hero.timeToRecovery, bonus ? 40_ticks : 60_ticks);
                clamped = hero.Recover(160_ticks);
                EXPECT_EQ(hero.timeToRecovery, 0_ticks);
            });
            EXPECT_TRUE(first);
            EXPECT_TRUE(second);
            EXPECT_FALSE(clamped);
            EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
            EXPECT_EQ(hero.getSkillValue(SKILL_LEATHER), skill);
            ++rows;
        }
    }
    EXPECT_EQ(rows, 7);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("native_recovery_source_state_rows", rows);
}

GAME_TEST(MM8CarnageConsumers, OrdinaryAndFixed542ArrowsReachNativeFireBurstsWithCollateralAndSourceStateControls) {
    ASSERT_NO_FATAL_FAILURE(create(game));
    const int oldRadius = engine->config->gameplay.AoeDamageDistance.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.AoeDamageDistance.setValue(oldRadius));
    engine->config->gameplay.AoeDamageDistance.setValue(512); // Original46C058 radius, not a widened collision fixture.
    auto &hero = pParty->pCharacters[0];
    ASSERT_GE(hero.maxSkillMastery(SKILL_BOW), MASTERY_NOVICE);
    hero.setSkillValue(SKILL_BOW, CombinedSkillValue::novice()); // One arrow, no Grandmaster damage increment.
    hero.pCharacterBuffs.fill(SpellBuff{});
    hero.mm8CharacterBuffs.fill(SpellBuff{});
    pParty->pPartyBuffs.fill(SpellBuff{});
    ItemId ordinary = ITEM_NULL;
    for (ItemId id : pItemTable->items.indices())
        if (pItemTable->items[id].type == ITEM_TYPE_BOW && pItemTable->items[id].rarity == RARITY_COMMON) {
            ordinary = id;
            break;
        }
    ASSERT_NE(ordinary, ITEM_NULL);
    const auto fixed = static_cast<ItemId>(542);
    ASSERT_EQ(pItemTable->items[fixed].type, ITEM_TYPE_BOW);
    ASSERT_EQ(pItemTable->items[fixed].rarity, RARITY_SPECIAL);
    int rows = 0;
    int collateralContacts = 0;
    for (ItemId source : {ordinary, fixed}) {
        // Functional versus physical immunity, functional versus Fire immunity, backpack and broken equipment.
        for (int mode : {0, 1, 2, 3}) {
            SCOPED_TRACE(fmt::format("source{} mode{}", std::to_underlying(source), mode));
            ASSERT_NO_FATAL_FAILURE(effect_test::settle(game));
            for (Actor &actor : pActors)
                actor.aiState = Removed;
            pSpriteObjects.clear(); // Explicit independent scene reset after the previous bounded witness.
            attackList.clear();
            game.goToInventory(0);
            pParty->takeHoldingItem();
            hero.inventory.clear();
            Item enchanted = effect_test::nativeItem(source); // Acquisition fixture, not a drop or reward claim.
            if (source == fixed)
                mm8::initializeSpecialItem(&enchanted);
            else
                enchanted.specialEnchantment = ITEM_ENCHANTMENT_OF_CARNAGE;
            ASSERT_EQ(enchanted.specialEnchantment, ITEM_ENCHANTMENT_OF_CARNAGE);
            if (mode == 2) {
                ASSERT_NO_FATAL_FAILURE(equip(game, effect_test::nativeItem(ordinary)));
                ASSERT_TRUE(hero.inventory.tryAdd(enchanted));
            } else {
                ASSERT_NO_FATAL_FAILURE(equip(game, enchanted));
                if (mode == 3)
                    hero.inventory.entry(ITEM_SLOT_BOW)->SetBroken(); // Declared failure state, not break acquisition.
            }
            const auto owned = ore_test::ownedItems(*pParty);
            const auto storedBow = hero.getSkillValue(SKILL_BOW);
            const int mana = hero.mana;
            const int health = hero.health;
            const auto &definition = pItemTable->items[source];
            const int minimum = definition.damageDice + definition.damageMod;
            const int maximum = definition.damageDice * definition.damageRoll + definition.damageMod;
            ASSERT_GT(minimum, 0);
            ASSERT_GE(maximum, minimum);
            ASSERT_EQ(hero.GetSkillBonus(ATTRIBUTE_RANGED_DMG_BONUS), 0);
            const Vec3f forward(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
            const Vec3f side(-forward.y, forward.x, 0);
            std::array<int, 3> targets;
            for (int index = 0; index < 3; ++index) {
                const float offset = index == 0 ? 0 : index == 1 ? 300 : 850;
                Actor *actor = game.spawnMonster(pParty->pos + forward * 1200 + side * offset,
                    static_cast<MonsterId>(4), SPAWN_DUMMY | SPAWN_NO_RESISTANCES);
                ASSERT_NE(actor, nullptr);
                targets[index] = actor->id;
                actor->hp = actor->monsterInfo.hp = 10000;
                actor->monsterInfo.ac = 0;
                actor->monsterInfo.resPhysical = mode == 0 || mode == 2 ? 200 : 0;
                actor->monsterInfo.resFire = mode == 1 ? 200 : 0;
                ASSERT_TRUE(actor->buffs[ACTOR_BUFF_PARALYZED].Apply(
                    pParty->playing_time + Duration::fromHours(1), MASTERY_MASTER, 1, 0, -1));
            }
            ASSERT_GT((pActors[targets[0]].pos - pParty->pos).length() - pActors[targets[0]].radius, 407.2f);
            std::vector<MM8ItemRecord> expectedCopies;
            if (const auto bow = hero.inventory.functionalEntry(ITEM_SLOT_BOW))
                expectedCopies.push_back(ore_test::nativeItem(*bow));
            auto arrows = tapes.custom([] {
                std::vector<MM8ItemRecord> records;
                for (const auto &sprite : pSpriteObjects)
                    if (sprite.uObjectDescID && sprite.uSpellID == SPELL_BOW_ARROW && sprite.spell_caster_pid == Pid::character(0))
                        records.push_back(ore_test::nativeItem(sprite.containing_item));
                return records;
            });
            auto sprites = tapes.sprites();
            auto direct = actorTapes.hp(targets[0]);
            auto nearby = actorTapes.hp(targets[1]);
            auto distant = actorTapes.hp(targets[2]);
            test.startTaping();
            game.goToGame();
            game.pointMouseAtActor(targets[0]);
            ASSERT_EQ(engine->PickMouseForTargeting().pid, Pid::actor(targets[0]));
            game.pressAndReleaseKey(PlatformKey::KEY_A);
            game.tick(150); // Bounded actual projectile flight, impact and native queued AoE, not direct damage dispatch.
            test.stopTaping();
            if (mode == 0 || mode == 1) {
                EXPECT_CONTAINS(arrows, expectedCopies);
                EXPECT_CONTAINS(sprites.flatten(), SPRITE_OBJECT_EXPLODE);
                EXPECT_CONTAINS(sprites.flatten(), SPRITE_OBJECT_EXPLODE_IMPACT);
            } else {
                EXPECT_FALSE(sprites.flatten().contains(SPRITE_OBJECT_EXPLODE));
                EXPECT_FALSE(sprites.flatten().contains(SPRITE_OBJECT_EXPLODE_IMPACT));
                if (mode == 2)
                    EXPECT_CONTAINS(arrows, expectedCopies); // Actual plain shot cannot borrow the backpack Carnage source.
                else
                    EXPECT_EQ(arrows.flatten().size(), 0); // Broken bow never publishes a missile.
            }
            if (mode == 0) {
                EXPECT_GE(-direct.delta(), minimum);
                EXPECT_LE(-direct.delta(), maximum);
                EXPECT_GE(-nearby.delta(), minimum);
                EXPECT_LE(-nearby.delta(), maximum);
                ++collateralContacts;
            } else {
                EXPECT_EQ(direct.delta(), 0);
                EXPECT_EQ(nearby.delta(), 0);
            }
            EXPECT_EQ(distant.delta(), 0); // Beyond the original radius even after accounting for actor size.
            EXPECT_EQ(hero.health, health);
            EXPECT_EQ(hero.mana, mana);
            EXPECT_EQ(hero.getSkillValue(SKILL_BOW), storedBow);
            EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
            ++rows;
        }
    }
    EXPECT_EQ(rows, 8);
    EXPECT_EQ(collateralContacts, 2);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("native_carnage_source_state_rows", rows);
    testing::Test::RecordProperty("actual_collateral_positive_contacts", collateralContacts);
}

GAME_TEST(MM8AcidConsumerProbe, NativeAcidUsesWaterAtActualHitsWhileVenomRetainsBodyAndInactiveSourcesRefuse) {
    const bool previous = engine->config->gameplay.FixMM8AcidEnchantment.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8AcidEnchantment.setValue(previous));
    engine->config->gameplay.FixMM8AcidEnchantment.setValue(false); // Native-off comparator keeps the original Water oracle.
    ASSERT_NO_FATAL_FAILURE(create(game));
    auto &hero = pParty->pCharacters[0];
    hero.pCharacterBuffs.fill(SpellBuff{});
    hero.mm8CharacterBuffs.fill(SpellBuff{});
    pParty->pPartyBuffs.fill(SpellBuff{});
    struct Row {
        int enchantment;
        int state;
        bool waterImmune;
        bool bodyImmune;
        int damage;
    };
    // Owned original43859B sets kind2/Water and12 for15. Poison13 and Venom14 use kind8/Body.
    constexpr std::array rows = {
        Row{15, 0, false, false, 12}, Row{15, 0, true, false, 0}, Row{15, 0, false, true, 12},
        Row{15, 1, false, false, 0}, Row{15, 2, false, false, 0},
        Row{14, 0, true, false, 8}, Row{14, 0, false, true, 0}
    };
    int observed = 0;
    for (const auto &row : rows) {
        SCOPED_TRACE(fmt::format("special{} state{} water{} body{}", row.enchantment, row.state, row.waterImmune, row.bodyImmune));
        ASSERT_NO_FATAL_FAILURE(effect_test::settle(game));
        game.goToInventory(0);
        pParty->takeHoldingItem();
        hero.inventory.clear();
        const auto sword = static_cast<ItemId>(1);
        ASSERT_EQ(pItemTable->items[sword].type, ITEM_TYPE_SINGLE_HANDED);
        ASSERT_EQ(pItemTable->items[sword].skill, SKILL_SWORD);
        Item source = effect_test::nativeItem(sword); // Explicit legal source and placement fixtures, not natural acquisition.
        source.specialEnchantment = static_cast<ItemEnchantment>(row.enchantment);
        if (row.state == 2) {
            ASSERT_NO_FATAL_FAILURE(equip(game, effect_test::nativeItem(sword)));
            ASSERT_TRUE(hero.inventory.tryAdd(source));
        } else {
            ASSERT_NO_FATAL_FAILURE(equip(game, source));
            if (row.state == 1)
                hero.inventory.entry(ITEM_SLOT_MAIN_HAND)->SetBroken(); // Declared consumer refusal state.
        }
        const auto owned = ore_test::ownedItems(*pParty);
        const auto skill = hero.getSkillValue(SKILL_SWORD);
        const int health = hero.health;
        const int mana = hero.mana;
        const int id = target(game); // Physical immunity leaves only the tested native enchantment element.
        pActors[id].monsterInfo.resWater = row.waterImmune ? 200 : 0;
        pActors[id].monsterInfo.resBody = row.bodyImmune ? 200 : 0;
        int hits = 0;
        int maximum = 0;
        auto hp = actorTapes.hp(id);
        test.startTaping();
        for (int attempt = 0; attempt < 12; ++attempt) {
            const int before = pActors[id].hp;
            ASSERT_NO_FATAL_FAILURE(attack(game, id)); // Ordinary A input and actual recovery, no hit or damage bypass.
            const int damage = before - pActors[id].hp;
            maximum = std::max(maximum, damage);
            if (damage) {
                ++hits;
                EXPECT_EQ(damage, row.damage);
            }
        }
        test.stopTaping();
        if (row.damage) {
            EXPECT_GT(hits, 0); // Positive element and Venom control rows must reach real target HP.
            EXPECT_LT(hp.delta(), 0);
        } else {
            EXPECT_EQ(maximum, 0);
            EXPECT_EQ(hp.delta(), 0);
        }
        EXPECT_EQ(hero.health, health);
        EXPECT_EQ(hero.mana, mana);
        EXPECT_EQ(hero.getSkillValue(SKILL_SWORD), skill);
        EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
        pActors[id].aiState = Removed;
        ++observed;
    }
    EXPECT_EQ(observed, 7);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("native_acid_venom_actual_source_state_rows", observed);
}

GAME_TEST(MM8GenericWeaponConsumers, AllThirteenNativeElementDefinitionsReachActualHitsAndInactiveSourceControlsFromOneGame) {
    const bool nativeAcidFix = engine->config->gameplay.FixMM8AcidEnchantment.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8AcidEnchantment.setValue(nativeAcidFix));
    engine->config->gameplay.FixMM8AcidEnchantment.setValue(false); // This complete native numeric matrix is the off-mode oracle.
    ASSERT_NO_FATAL_FAILURE(create(game));
    auto &hero = pParty->pCharacters[0];
    auto *random = application->component<EngineRandomComponent>();
    const auto previous = random->captureGameplayState();
    MM_AT_SCOPE_EXIT(random->setType(previous.type); random->restoreGameplayState(previous));
    struct Row { int enchantment; DamageType type; int minimum; int maximum; };
    // Complete original43849C..4385E0 numeric branches, independently traced before authoring the matrix.
    constexpr std::array rows = {
        Row{4, DAMAGE_WATER, 3, 4}, Row{5, DAMAGE_WATER, 6, 8}, Row{6, DAMAGE_WATER, 9, 12},
        Row{7, DAMAGE_AIR, 2, 5}, Row{8, DAMAGE_AIR, 4, 10}, Row{9, DAMAGE_AIR, 6, 15},
        Row{10, DAMAGE_FIRE, 1, 6}, Row{11, DAMAGE_FIRE, 2, 12}, Row{12, DAMAGE_FIRE, 3, 18},
        Row{13, DAMAGE_BODY, 5, 5}, Row{14, DAMAGE_BODY, 8, 8}, Row{15, DAMAGE_WATER, 12, 12},
        Row{46, DAMAGE_FIRE, 10, 20}
    };
    hero.pCharacterBuffs.fill(SpellBuff{});
    hero.mm8CharacterBuffs.fill(SpellBuff{});
    pParty->pPartyBuffs.fill(SpellBuff{});
    int samples = 0;
    int states = 0;
    int positiveSources = 0;
    for (const auto &row : rows) {
        SCOPED_TRACE(row.enchantment);
        Item source = effect_test::nativeItem(static_cast<ItemId>(1)); // Legal synthetic Sword acquisition fixture.
        source.specialEnchantment = static_cast<ItemEnchantment>(row.enchantment);
        const auto raw = ore_test::nativeItem(source);
        int minimum = 10000;
        int maximum = 0;
        random->setType(RANDOM_ENGINE_MERSENNE_TWISTER);
        // Fixed engine seeds sample both endpoints of the original literal ranges, including multi-die Fire.
        // This is the direct additional-damage consumer, not a claim that every sample is an actual combat hit.
        for (int seed = 0; seed < 4096; ++seed) {
            grng->seed(seed);
            DamageType type = DAMAGE_PHYSICAL;
            bool drains = true;
            const int damage = source._439DF3_get_additional_damage(&type, &drains);
            EXPECT_EQ(type, row.type);
            EXPECT_FALSE(drains);
            EXPECT_GE(damage, row.minimum);
            EXPECT_LE(damage, row.maximum);
            minimum = std::min(minimum, damage);
            maximum = std::max(maximum, damage);
            ++samples;
        }
        EXPECT_EQ(minimum, row.minimum);
        EXPECT_EQ(maximum, row.maximum);
        EXPECT_EQ(ore_test::nativeItem(source), raw);
        random->setType(previous.type);
        random->restoreGameplayState(previous);
        for (int state : {0, 1, 2, 3}) { // Worn, matching immunity, broken, backpack with a real plain weapon.
            SCOPED_TRACE(state);
            ASSERT_NO_FATAL_FAILURE(effect_test::settle(game));
            game.goToInventory(0);
            pParty->takeHoldingItem();
            hero.inventory.clear();
            if (state == 3) {
                ASSERT_NO_FATAL_FAILURE(equip(game, effect_test::nativeItem(static_cast<ItemId>(1))));
                ASSERT_TRUE(hero.inventory.tryAdd(source));
            } else {
                ASSERT_NO_FATAL_FAILURE(equip(game, source));
                if (state == 2)
                    hero.inventory.entry(ITEM_SLOT_MAIN_HAND)->SetBroken(); // Declared consumer state, not break acquisition.
            }
            const auto owned = ore_test::ownedItems(*pParty);
            const auto skill = hero.getSkillValue(SKILL_SWORD);
            const int health = hero.health;
            const int mana = hero.mana;
            const int id = target(game); // Real native actor, physical immunity isolates the extra element.
            if (state == 1) {
                switch (row.type) {
                case DAMAGE_FIRE: pActors[id].monsterInfo.resFire = 200; break;
                case DAMAGE_AIR: pActors[id].monsterInfo.resAir = 200; break;
                case DAMAGE_WATER: pActors[id].monsterInfo.resWater = 200; break;
                case DAMAGE_BODY: pActors[id].monsterInfo.resBody = 200; break;
                default: FAIL() << "unmapped independent native element";
                }
            }
            int hits = 0;
            int largest = 0;
            auto hp = actorTapes.hp(id);
            test.startTaping();
            for (int attempt = 0; attempt < 12; ++attempt) {
                const int before = pActors[id].hp;
                ASSERT_NO_FATAL_FAILURE(attack(game, id));
                const int damage = before - pActors[id].hp;
                largest = std::max(largest, damage);
                if (damage) {
                    ++hits;
                    EXPECT_EQ(state, 0);
                    EXPECT_GE(damage, row.minimum);
                    EXPECT_LE(damage, row.maximum);
                }
            }
            test.stopTaping();
            if (!state) {
                EXPECT_GT(hits, 0);
                EXPECT_LT(hp.delta(), 0);
                ++positiveSources;
            } else {
                EXPECT_EQ(largest, 0);
                EXPECT_EQ(hp.delta(), 0);
            }
            EXPECT_EQ(hero.health, health);
            EXPECT_EQ(hero.mana, mana);
            EXPECT_EQ(hero.getSkillValue(SKILL_SWORD), skill);
            EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
            pActors[id].aiState = Removed;
            ++states;
        }
    }
    EXPECT_EQ(samples, 53248);
    EXPECT_EQ(states, 52);
    EXPECT_EQ(positiveSources, 13);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("native_element_definition_rows", rows.size());
    testing::Test::RecordProperty("direct_consumer_seed_samples", samples);
    testing::Test::RecordProperty("actual_source_state_rows", states);
    testing::Test::RecordProperty("ordinary_attack_actions", states * 12);
}

GAME_TEST(MM8GenericWeaponConsumers, VampiricDarknessAndSwiftHaveSeparateActualMeleeAndArrowConsumersFromOneGame) {
    ASSERT_NO_FATAL_FAILURE(create(game));
    auto &hero = pParty->pCharacters[0];
    hero.pCharacterBuffs.fill(SpellBuff{});
    hero.mm8CharacterBuffs.fill(SpellBuff{});
    pParty->pPartyBuffs.fill(SpellBuff{});
    hero.setSkillValue(SKILL_BOW, CombinedSkillValue::novice());
    ASSERT_GE(hero.maxSkillMastery(SKILL_BOW), MASTERY_NOVICE);
    ItemId bow = ITEM_NULL;
    for (ItemId id : pItemTable->items.indices())
        if (pItemTable->items[id].type == ITEM_TYPE_BOW && pItemTable->items[id].rarity == RARITY_COMMON) {
            bow = id;
            break;
        }
    ASSERT_NE(bow, ITEM_NULL);
    int rows = 0;
    int leechContacts = 0;
    for (bool ranged : {false, true}) {
        for (int enchantment : {0, 16, 41, 59}) {
            for (int state : {0, 1, 2}) { // Functional, broken, backpack with a plain selected weapon.
                if (!enchantment && state)
                    continue;
                SCOPED_TRACE(fmt::format("ranged{} special{} state{}", ranged, enchantment, state));
                ASSERT_NO_FATAL_FAILURE(effect_test::settle(game));
                for (Actor &actor : pActors)
                    actor.aiState = Removed;
                pSpriteObjects.clear();
                attackList.clear();
                game.goToInventory(0);
                pParty->takeHoldingItem();
                hero.inventory.clear();
                const ItemId weapon = ranged ? bow : static_cast<ItemId>(1);
                Item source = effect_test::nativeItem(weapon); // Synthetic source and placement, not natural acquisition.
                source.specialEnchantment = static_cast<ItemEnchantment>(enchantment);
                const ItemSlot slot = ranged ? ITEM_SLOT_BOW : ITEM_SLOT_MAIN_HAND;
                if (state == 2) {
                    ASSERT_NO_FATAL_FAILURE(equip(game, effect_test::nativeItem(weapon)));
                    ASSERT_TRUE(hero.inventory.tryAdd(source));
                } else {
                    ASSERT_NO_FATAL_FAILURE(equip(game, source));
                    if (state == 1)
                        hero.inventory.entry(slot)->SetBroken();
                }
                const bool functional = state == 0;
                const bool leech = functional && (enchantment == 16 || enchantment == 41);
                const bool swift = functional && (enchantment == 41 || enchantment == 59);
                const bool usesBow = ranged && state != 1;
                // Original0x4FFF94 table has Sword90, Bow100 and the broken/unarmed Staff100 fallback.
                const Duration baseRecovery = ranged || state == 1 ? 100_ticks : 90_ticks;
                const Duration expectedRecovery = baseRecovery - (swift ? 20_ticks : 0_ticks);
                EXPECT_EQ(hero.GetAttackRecoveryTime(usesBow), expectedRecovery);
                const Duration charged = expectedRecovery * flt_debugrecmod3 *
                    (usesBow ? debug_combat_recovery_mul : debug_non_combat_recovery_mul);
                ASSERT_GT(hero.GetMaxHealth(), 100);
                hero.health = hero.GetMaxHealth() - 50; // Declared healing reserve, not potion or rest acquisition.
                const int health = hero.health;
                const int mana = hero.mana;
                const auto owned = ore_test::ownedItems(*pParty);
                const auto swordSkill = hero.getSkillValue(SKILL_SWORD);
                const auto bowSkill = hero.getSkillValue(SKILL_BOW);
                const Vec3f forward(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
                Actor *actor = game.spawnMonster(pParty->pos + forward * (ranged ? 1200 : 250),
                    static_cast<MonsterId>(4), SPAWN_DUMMY | SPAWN_NO_RESISTANCES);
                ASSERT_NE(actor, nullptr);
                const int id = actor->id;
                actor->hp = actor->monsterInfo.hp = 10000;
                actor->monsterInfo.ac = 0;
                ASSERT_TRUE(actor->buffs[ACTOR_BUFF_PARALYZED].Apply(
                    pParty->playing_time + Duration::fromHours(1), MASTERY_MASTER, 1, 0, -1));
                std::vector<MM8ItemRecord> expectedCopies;
                if (usesBow)
                    expectedCopies.push_back(ore_test::nativeItem(*hero.inventory.functionalEntry(ITEM_SLOT_BOW)));
                auto copies = tapes.custom([] {
                    std::vector<MM8ItemRecord> result;
                    for (const auto &sprite : pSpriteObjects)
                        if (sprite.uObjectDescID && sprite.uSpellID == SPELL_BOW_ARROW && sprite.spell_caster_pid == Pid::character(0))
                            result.push_back(ore_test::nativeItem(sprite.containing_item));
                    return result;
                });
                auto timer = charTapes.custom(0, [](const Character &character) { return character.timeToRecovery; });
                auto hp = actorTapes.hp(id);
                test.startTaping();
                for (int attempt = 0; attempt < 12 && pActors[id].hp == 10000; ++attempt) {
                    ASSERT_NO_FATAL_FAILURE(effect_test::settle(game));
                    game.pointMouseAtActor(id);
                    ASSERT_EQ(engine->PickMouseForTargeting().pid, Pid::actor(id));
                    game.pressAndReleaseKey(PlatformKey::KEY_A);
                    game.tick(2);
                    for (int frame = 0; frame < 150 && pActors[id].hp == 10000; ++frame)
                        game.tick(); // Actual arrow flight or declared broken-bow air attack, no direct dispatch.
                    if (ranged && state == 1)
                        break;
                }
                test.stopTaping();
                EXPECT_LE(timer.max(), charged);
                EXPECT_GE(timer.max(), charged - gameTimer->dt() * 2);
                const int damage = 10000 - pActors[id].hp;
                if (ranged && state == 1) {
                    EXPECT_EQ(damage, 0);
                    EXPECT_EQ(copies.flatten().size(), 0);
                } else {
                    EXPECT_GT(damage, 0);
                    EXPECT_LT(hp.delta(), 0);
                    if (usesBow)
                        EXPECT_CONTAINS(copies, expectedCopies);
                }
                // Original437E21/437F3F caps the fifth against remaining target HP, then grants at least1 on a hit.
                // The durable target stays alive, so this cohort does not claim overkill or maximum-health clipping.
                EXPECT_EQ(hero.health - health, leech ? std::max(1, damage / 5) : 0);
                if (leech)
                    ++leechContacts;
                EXPECT_EQ(hero.mana, mana);
                EXPECT_EQ(hero.getSkillValue(SKILL_SWORD), swordSkill);
                EXPECT_EQ(hero.getSkillValue(SKILL_BOW), bowSkill);
                EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
                pActors[id].aiState = Removed;
                ++rows;
            }
        }
    }
    EXPECT_EQ(rows, 20);
    EXPECT_EQ(leechContacts, 4);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("source_role_state_rows", rows);
    testing::Test::RecordProperty("actual_vampiric_darkness_leech_contacts", leechContacts);
}

GAME_TEST(MM8PeriodicEquipmentConsumers, AllEightOrdinarySourcesReachRealWaitTicksWithStateCapsAndStackingControlsFromOneGame) {
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game, CLASS_MM8_DARK_ELF));
    ASSERT_NO_FATAL_FAILURE(passive_test::emptySite(game)); // Original map records load before explicit AI quiescence.
    const bool oldStacking = engine->config->gameplay.RegenStacking.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.RegenStacking.setValue(oldStacking));
    engine->config->gameplay.RegenStacking.setValue(false); // Original source booleans, not summed copies.
    auto &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    hero.uLevel = 40; // Declared resource capacity, not earned training or progression.
    hero.setSkillValue(SKILL_REGENERATION, CombinedSkillValue::none());
    hero.pCharacterBuffs.fill(SpellBuff{});
    hero.mm8CharacterBuffs.fill(SpellBuff{});
    pParty->pPartyBuffs.fill(SpellBuff{});
    ASSERT_GT(hero.GetMaxHealth(), 30);
    ASSERT_GT(hero.GetMaxMana(), 3);
    struct Row { int enchantment; int hp; int sp; };
    // Original493CFC..493D61 separates these eight numeric sources and both resource selectors.
    constexpr std::array rows = {
        Row{37, 1, 0}, Row{38, 0, 1}, Row{44, 1, 0}, Row{47, 0, 1},
        Row{50, 1, 0}, Row{54, 1, 0}, Row{55, 0, 1}, Row{66, 1, 1}
    };
    int waits = 0;
    for (const auto &row : rows) {
        const auto enchantment = static_cast<ItemEnchantment>(row.enchantment);
        ItemId carrier = ITEM_NULL;
        for (ItemId id : pItemTable->items.indices()) {
            const auto &definition = pItemTable->items[id];
            const bool legalCarrier = row.enchantment == 47 ? definition.type == ITEM_TYPE_BELT :
                definition.type == ITEM_TYPE_ARMOUR && definition.skill == SKILL_LEATHER;
            if (std::to_underlying(id) <= 151 && definition.rarity == RARITY_COMMON && legalCarrier &&
                pItemTable->specialEnchantments[enchantment].chanceByItemType[definition.type] > 0) {
                carrier = id;
                break;
            }
        }
        ASSERT_NE(carrier, ITEM_NULL); // Eligible native carrier, although this test supplies its acquisition.
        for (int state : {0, 1, 2, 3}) { // Worn, broken, backpack, worn at both resource caps.
            SCOPED_TRACE(fmt::format("special{} state{}", row.enchantment, state));
            game.goToInventory(0);
            pParty->takeHoldingItem();
            hero.inventory.clear();
            hero.conditions.resetAll();
            Item source = effect_test::nativeItem(carrier);
            source.specialEnchantment = enchantment;
            if (state == 2) {
                ASSERT_TRUE(hero.inventory.tryAdd(source));
            } else {
                ASSERT_NO_FATAL_FAILURE(passive_test::equip(game, source)); // Ordinary bag and paperdoll input.
                if (state == 1)
                    hero.inventory.find(carrier)->SetBroken(); // Declared inactive source state.
            }
            hero.health = state == 3 ? hero.GetMaxHealth() : 20;
            hero.mana = state == 3 ? hero.GetMaxMana() : 0;
            const std::array initial = {hero.health, hero.mana};
            const bool adds = state == 0;
            const std::array expected = {initial[0] + (adds ? row.hp : 0), initial[1] + (adds ? row.sp : 0)};
            const auto owned = ore_test::ownedItems(*pParty);
            const auto leather = hero.getSkillValue(SKILL_LEATHER);
            const Time scheduled = pParty->last_regenerated;
            auto resources = tapes.custom([] {
                const auto &body = pParty->pCharacters[0];
                return std::array{body.health, body.mana};
            });
            test.startTaping();
            ASSERT_NO_FATAL_FAILURE(passive_test::waitFiveMinutes(game)); // Native rest-menu wait and timed-effect scheduler.
            test.stopTaping();
            EXPECT_EQ(resources.front(), initial);
            EXPECT_EQ(resources.back(), expected);
            EXPECT_EQ(hero.health, expected[0]);
            EXPECT_EQ(hero.mana, expected[1]);
            EXPECT_GT(pParty->last_regenerated, scheduled);
            EXPECT_FALSE(hero.getSkillValue(SKILL_REGENERATION));
            EXPECT_FALSE(hero.pCharacterBuffs[CHARACTER_BUFF_REGENERATION].Active());
            EXPECT_EQ(hero.getSkillValue(SKILL_LEATHER), leather);
            EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
            ++waits;
        }
    }
    std::vector<ItemId> rings;
    for (ItemId id : pItemTable->items.indices())
        if (std::to_underlying(id) <= 151 && pItemTable->items[id].type == ITEM_TYPE_RING &&
            pItemTable->items[id].rarity == RARITY_COMMON)
            rings.push_back(id);
    ASSERT_GE(rings.size(), 2u);
    ASSERT_GT(pItemTable->specialEnchantments[ITEM_ENCHANTMENT_OF_PLENTY].chanceByItemType[ITEM_TYPE_RING], 0);
    for (bool stacking : {false, true}) {
        SCOPED_TRACE(stacking);
        game.goToInventory(0);
        pParty->takeHoldingItem();
        hero.inventory.clear();
        for (int index : {0, 1}) {
            Item ring = effect_test::nativeItem(rings[index]);
            ring.specialEnchantment = ITEM_ENCHANTMENT_OF_PLENTY;
            ASSERT_NO_FATAL_FAILURE(passive_test::equip(game, ring));
        }
        engine->config->gameplay.RegenStacking.setValue(stacking);
        hero.health = 20;
        hero.mana = 0;
        const auto owned = ore_test::ownedItems(*pParty);
        ASSERT_NO_FATAL_FAILURE(passive_test::waitFiveMinutes(game));
        EXPECT_EQ(hero.health, stacking ? 22 : 21);
        EXPECT_EQ(hero.mana, stacking ? 2 : 1);
        EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
        EXPECT_FALSE(hero.getSkillValue(SKILL_REGENERATION));
        ++waits;
    }
    EXPECT_EQ(waits, 34);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("ordinary_periodic_enchantment_definitions", rows.size());
    testing::Test::RecordProperty("actual_five_minute_waits", waits);
}

namespace {
void legalArtifactCombatFixture(EngineController &game, ItemId id, int might = 13, bool bothStyles = false) {
    ASSERT_NO_FATAL_FAILURE(effect_test::settle(game));
    game.goToInventory(0);
    pParty->takeHoldingItem();
    auto &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    hero.mm8ClassForm.reset();
    hero.mm8Appearance.reset();
    const auto &definition = pItemTable->items[id];
    ASSERT_TRUE(isWeapon(definition.type) || (bothStyles && definition.type == ITEM_TYPE_ARMOUR));
    bool legal = false;
    // Checked native class/body prerequisites, not earned class changes, promotions or artifact acquisition.
    for (int cls = 0; cls < 16 && !legal; ++cls) {
        hero.classType = *mm8::engineClass(cls);
        for (int face = 0; face < mm8::kClassFaceCount; ++face) {
            const int body = mm8::portraitRules().nativeClasses[face];
            if (body != cls && body != (cls & ~1))
                continue;
            hero.uCurrentFace = face;
            if (hero.maxSkillMastery(definition.skill) != MASTERY_NONE && hero.CanEquip_RaceAndAlignmentCheck(id) &&
                (!bothStyles || hero.maxSkillMastery(SKILL_BOW) >= MASTERY_NOVICE)) {
                legal = true;
                break;
            }
        }
    }
    ASSERT_TRUE(legal) << std::to_underlying(id);
    for (int native = 0; native < 39; ++native)
        hero.setSkillValue(*mm8::engineSkill(native), CombinedSkillValue::none());
    hero.setSkillValue(SKILL_MISC, CombinedSkillValue::novice());
    hero.setSkillValue(SKILL_CLUB, CombinedSkillValue::novice());
    hero.setSkillValue(definition.skill, CombinedSkillValue::novice());
    hero.conditions.resetAll();
    hero.pCharacterBuffs.fill(SpellBuff{});
    hero.mm8CharacterBuffs.fill(SpellBuff{});
    pParty->pPartyBuffs.fill(SpellBuff{});
    hero._stats.fill(13);
    hero._statBonuses.fill(0);
    hero._stats[ATTRIBUTE_MIGHT] = might;
    hero._stats[ATTRIBUTE_ACCURACY] = 200;
    hero.uLevel = 40; // Declared survivable resource reserve.
    hero.uBirthYear = pParty->uCurrentYear - 20;
    hero.sAgeModifier = 0;
    hero.health = hero.GetMaxHealth();
    hero.mana = hero.GetMaxMana();
    GameUI_ReloadPlayerPortraits(0, hero.uCurrentFace);
    game.goToGame();
    for (Actor &actor : pActors)
        actor.aiState = Removed;
    pSpriteObjects.clear();
    attackList.clear();
}

int artifactContactTarget(EngineController &game, bool ranged, int health, bool physicalImmune) {
    const Vec3f forward(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    Actor *actor = game.spawnMonster(pParty->pos + forward * (ranged ? 1200 : 250),
        static_cast<MonsterId>(4), SPAWN_DUMMY | SPAWN_NO_RESISTANCES);
    ASSERT_NE(actor, nullptr);
    actor->hp = actor->monsterInfo.hp = health;
    actor->monsterInfo.ac = 0;
    actor->monsterInfo.resPhysical = physicalImmune ? 200 : 0;
    ASSERT_TRUE(actor->buffs[ACTOR_BUFF_PARALYZED].Apply(
        pParty->playing_time + Duration::fromHours(1), MASTERY_MASTER, 1, 0, -1));
    return actor->id;
}
} // namespace

GAME_TEST(MM8NativeArtifactContacts, EveryNativeDamageIdentityUsesActualLegalContactsAndPreHitLeechCapsFromOneGame) {
    ASSERT_NO_FATAL_FAILURE(create(game));
    const bool oldRanges = engine->config->gameplay.FixMM8ArtifactDamageRanges.value();
    const bool oldElderaxe = engine->config->gameplay.FixMM8ElderaxeDamage.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8ArtifactDamageRanges.setValue(oldRanges);
        engine->config->gameplay.FixMM8ElderaxeDamage.setValue(oldElderaxe));
    auto &hero = pParty->pCharacters[0];
    struct Row { int item; DamageType type; int minimum; int bound; };
    // Native500-based dispatch438403..43849B, separately decoded before this actual contact cohort.
    constexpr std::array rows = {
        Row{500, DAMAGE_LIGHT, 10, 10}, Row{501, DAMAGE_DARK, 10, 10}, Row{504, DAMAGE_FIRE, 6, 6},
        Row{505, DAMAGE_FIRE, 10, 10}, Row{507, DAMAGE_BODY, 10, 10}, Row{508, DAMAGE_BODY, 10, 0},
        Row{510, DAMAGE_BODY, 10, 10}, Row{525, DAMAGE_FIRE, 10, 10}, Row{527, DAMAGE_FIRE, 0, 0},
        Row{529, DAMAGE_AIR, 4, 6}
    };
    int states = 0;
    int missileRows = 0;
    for (const auto &row : rows) {
        const auto id = static_cast<ItemId>(row.item);
        ASSERT_NO_FATAL_FAILURE(legalArtifactCombatFixture(game, id));
        const auto &definition = pItemTable->items[id];
        ASSERT_TRUE(definition.rarity == RARITY_ARTIFACT || definition.rarity == RARITY_RELIC);
        const bool ranged = definition.type == ITEM_TYPE_BOW;
        ItemId plain = ITEM_NULL;
        for (ItemId candidate : pItemTable->items.indices()) {
            const auto &carrier = pItemTable->items[candidate];
            if (carrier.rarity == RARITY_COMMON && carrier.type == definition.type && carrier.skill == definition.skill &&
                hero.CanEquip_RaceAndAlignmentCheck(candidate)) {
                plain = candidate;
                break;
            }
        }
        ASSERT_NE(plain, ITEM_NULL);
        for (bool fixed : {false, true}) {
            engine->config->gameplay.FixMM8ArtifactDamageRanges.setValue(fixed);
            engine->config->gameplay.FixMM8ElderaxeDamage.setValue(fixed);
            const DamageType element = row.item == 504 && fixed ? DAMAGE_WATER : row.type;
            const int maximum = row.minimum + (row.bound ? row.bound - 1 + static_cast<int>(fixed) : 0);
            for (int state : {0, 1, 2, 3}) { // Functional, matching elemental immunity, broken, backpack with plain weapon.
                SCOPED_TRACE(fmt::format("native{} fixed{} state{}", row.item, fixed, state));
                ASSERT_NO_FATAL_FAILURE(effect_test::settle(game));
                game.goToInventory(0);
                pParty->takeHoldingItem();
                hero.inventory.clear();
                if (state == 3) {
                    ASSERT_NO_FATAL_FAILURE(equip(game, effect_test::nativeItem(plain)));
                    ASSERT_TRUE(hero.inventory.tryAdd(effect_test::nativeItem(id)));
                } else {
                    ASSERT_NO_FATAL_FAILURE(equip(game, effect_test::nativeItem(id)));
                    if (state == 2)
                        hero.inventory.find(id)->SetBroken();
                }
                const auto owned = ore_test::ownedItems(*pParty);
                const auto skill = hero.getSkillValue(definition.skill);
                hero.health = hero.GetMaxHealth() - 20; // Observe that zero physical damage cannot fund leech.
                const int health = hero.health;
                const int mana = hero.mana;
                const int targetId = artifactContactTarget(game, ranged, 10000, true);
                if (state == 1) {
                    switch (element) {
                    case DAMAGE_FIRE: pActors[targetId].monsterInfo.resFire = 200; break;
                    case DAMAGE_AIR: pActors[targetId].monsterInfo.resAir = 200; break;
                    case DAMAGE_WATER: pActors[targetId].monsterInfo.resWater = 200; break;
                    case DAMAGE_BODY: pActors[targetId].monsterInfo.resBody = 200; break;
                    case DAMAGE_LIGHT: pActors[targetId].monsterInfo.resLight = 200; break;
                    case DAMAGE_DARK: pActors[targetId].monsterInfo.resDark = 200; break;
                    default: FAIL() << "unmapped independent native artifact element";
                    }
                }
                std::vector<MM8ItemRecord> expectedCopies;
                if (ranged && state != 2)
                    expectedCopies.push_back(ore_test::nativeItem(*hero.inventory.functionalEntry(ITEM_SLOT_BOW)));
                auto copies = tapes.custom([] {
                    std::vector<MM8ItemRecord> result;
                    for (const auto &sprite : pSpriteObjects)
                        if (sprite.uObjectDescID && sprite.uSpellID == SPELL_BOW_ARROW && sprite.spell_caster_pid == Pid::character(0))
                            result.push_back(ore_test::nativeItem(sprite.containing_item));
                    return result;
                });
                auto hp = actorTapes.hp(targetId);
                int hits = 0;
                int largest = 0;
                test.startTaping();
                for (int attempt = 0; attempt < 12; ++attempt) {
                    const int before = pActors[targetId].hp;
                    ASSERT_NO_FATAL_FAILURE(attack(game, targetId));
                    if (ranged)
                        game.tick(150); // Complete the actual projectile, including immunity and miss rows.
                    const int damage = before - pActors[targetId].hp;
                    largest = std::max(largest, damage);
                    if (damage) {
                        ++hits;
                        EXPECT_EQ(state, 0);
                        EXPECT_GE(damage, row.minimum);
                        EXPECT_LE(damage, maximum);
                    }
                }
                test.stopTaping();
                if (state == 0 && maximum) {
                    EXPECT_GT(hits, 0);
                    EXPECT_LT(hp.delta(), 0);
                } else {
                    EXPECT_EQ(largest, 0);
                    EXPECT_EQ(hp.delta(), 0);
                }
                if (ranged) {
                    if (state == 2)
                        EXPECT_EQ(copies.flatten().size(), 0);
                    else
                        EXPECT_CONTAINS(copies, expectedCopies);
                    ++missileRows;
                }
                EXPECT_EQ(hero.health, health);
                EXPECT_EQ(hero.mana, mana);
                EXPECT_EQ(hero.getSkillValue(definition.skill), skill);
                EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
                pActors[targetId].aiState = Removed;
                ++states;
            }
        }
    }
    ItemId strongBow = ITEM_NULL;
    int bowMinimum = 0;
    for (ItemId id : pItemTable->items.indices()) {
        const auto &definition = pItemTable->items[id];
        const int minimum = definition.damageDice + definition.damageMod;
        if (definition.type == ITEM_TYPE_BOW && definition.rarity == RARITY_COMMON && minimum > bowMinimum) {
            strongBow = id;
            bowMinimum = minimum;
        }
    }
    ASSERT_NE(strongBow, ITEM_NULL);
    ASSERT_GT(bowMinimum, 10); // A legal novice arrow overkills pre-hit HP10 without a synthetic damage bonus.
    struct Source { ItemId item; int enchantment; };
    const std::array sources = {
        Source{static_cast<ItemId>(1), 16}, Source{static_cast<ItemId>(1), 41},
        Source{strongBow, 16}, Source{strongBow, 41},
        Source{static_cast<ItemId>(508), 0}, Source{static_cast<ItemId>(527), 0}
    };
    int boundaries = 0;
    for (const auto &source : sources) {
        for (int mode : {0, 1, 2, 3}) { // Durable, pre-hit4, pre-hit14/melee or10/bow, owner missing one HP.
            SCOPED_TRACE(fmt::format("leech native{} special{} mode{}", std::to_underlying(source.item), source.enchantment, mode));
            ASSERT_NO_FATAL_FAILURE(legalArtifactCombatFixture(game, source.item, 200));
            Item item = effect_test::nativeItem(source.item);
            item.specialEnchantment = static_cast<ItemEnchantment>(source.enchantment);
            ASSERT_NO_FATAL_FAILURE(equip(game, item));
            const bool ranged = pItemTable->items[source.item].type == ITEM_TYPE_BOW;
            const int minimum = ranged ? hero.GetRangedDamageMin() : hero.GetMeleeDamageMinimal();
            ASSERT_GE(minimum, ranged ? 11 : 15);
            ASSERT_GT(hero.GetMaxHealth(), 60);
            hero.health = hero.GetMaxHealth() - (mode == 3 ? 1 : 50);
            const int health = hero.health;
            const int mana = hero.mana;
            const auto owned = ore_test::ownedItems(*pParty);
            const auto skill = hero.getSkillValue(item.skill());
            const int lowHp = ranged ? 10 : 14;
            const int preHitHp = mode == 1 ? 4 : mode == 2 ? lowHp : 10000;
            const int targetId = artifactContactTarget(game, ranged, preHitHp, false);
            // Isolate physical leech funding. Native508's Body10 is separately witnessed above, not counted twice here.
            auto &monster = pActors[targetId].monsterInfo;
            monster.resFire = monster.resAir = monster.resWater = monster.resEarth = 200;
            monster.resMind = monster.resSpirit = monster.resBody = monster.resLight = monster.resDark = 200;
            auto ownerHp = charTapes.custom(0, [](const Character &character) { return character.health; });
            auto targetHp = actorTapes.hp(targetId);
            test.startTaping();
            for (int attempt = 0; attempt < 12 && pActors[targetId].hp == preHitHp; ++attempt) {
                ASSERT_NO_FATAL_FAILURE(attack(game, targetId));
                if (ranged) {
                    for (int frame = 0; frame < 150 && pActors[targetId].hp == preHitHp; ++frame)
                        game.tick();
                }
            }
            test.stopTaping();
            ASSERT_LT(pActors[targetId].hp, preHitHp);
            int expected = 0;
            if (mode == 0) {
                ASSERT_GT(pActors[targetId].hp, 0); // Durable control, so the observed HP delta is physical hit damage.
                expected = (preHitHp - pActors[targetId].hp) / 5;
                EXPECT_GE(expected, ranged ? 2 : 3);
            } else if (mode == 1) {
                expected = 1; // Original min1 after floor(pre-hit4/5), not inferred from post-kill HP0.
            } else if (mode == 2) {
                expected = 2; // Original floor(pre-hit14 or10/5), before target HP publication.
            } else {
                expected = 1; // Unclipped physical fifth is at least2, so this observes owner maximum-HP clipping.
                ASSERT_GT(pActors[targetId].hp, 0);
            }
            if (mode == 1 || mode == 2)
                EXPECT_LE(pActors[targetId].hp, 0);
            EXPECT_EQ(hero.health, health + expected);
            EXPECT_EQ(ownerHp.delta(), expected);
            EXPECT_LT(targetHp.delta(), 0);
            EXPECT_EQ(hero.mana, mana);
            EXPECT_EQ(hero.getSkillValue(item.skill()), skill);
            EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
            pActors[targetId].aiState = Removed;
            ++boundaries;
        }
    }
    EXPECT_EQ(states, 80);
    EXPECT_EQ(boundaries, 24);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("native_damage_definition_rows", rows.size());
    testing::Test::RecordProperty("actual_artifact_source_state_policy_rows", states);
    testing::Test::RecordProperty("artifact_missile_source_state_policy_rows", missileRows);
    testing::Test::RecordProperty("actual_pre_hit_leech_boundary_rows", boundaries);
}

namespace {
class ExpiryUpperIntegerRolls final : public RandomEngine {
 public:
    float randomFloat() override { return 0.5f; }
    int random(int hi) override { return hi - 1; }
    int peek(int hi) const override { return hi - 1; }
    void seed(int) override {}
};

void aimAtExpiryTarget(EngineController &game, int actor) {
    // Reuse the accepted native large-body opaque-pixel input control, not a direct hit or selected-PID injection.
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
    FAIL() << "No stable visible native actor pixel for actual post-expiry attack";
}
} // namespace

GAME_TEST(MM8TemporaryWeaponOrdering, FirstAndSecondExpiredSlayingAndSwiftActionsPreserveNativeOwnerVersusProjectileTimingFromOneGame) {
    ASSERT_NO_FATAL_FAILURE(create(game));
    auto &hero = pParty->pCharacters[0];
    hero.pCharacterBuffs.fill(SpellBuff{});
    hero.mm8CharacterBuffs.fill(SpellBuff{});
    pParty->pPartyBuffs.fill(SpellBuff{});
    hero.uBirthYear = pParty->uCurrentYear - 20;
    hero.sAgeModifier = 0;
    hero.setSkillValue(SKILL_ARMSMASTER, CombinedSkillValue::none());
    ItemId bow = ITEM_NULL;
    for (ItemId id : pItemTable->items.indices())
        if (pItemTable->items[id].type == ITEM_TYPE_BOW && pItemTable->items[id].rarity == RARITY_COMMON) {
            bow = id;
            break;
        }
    ASSERT_NE(bow, ITEM_NULL);
    int applications = 0;
    int contacts = 0;
    for (bool ranged : {false, true}) {
        for (bool slaying : {false, true}) {
            SCOPED_TRACE(fmt::format("ranged{} slaying{}", ranged, slaying));
            ASSERT_NO_FATAL_FAILURE(effect_test::settle(game));
            for (Actor &actor : pActors)
                actor.aiState = Removed;
            pSpriteObjects.clear();
            attackList.clear();
            game.goToInventory(0);
            pParty->takeHoldingItem();
            hero.inventory.clear();
            const ItemId weapon = ranged ? bow : static_cast<ItemId>(1);
            const ItemId potion = slaying ? ITEM_POTION_SLAYING : ITEM_POTION_SWIFT;
            const ItemEnchantment enchantment = slaying ? ITEM_ENCHANTMENT_DRAGON_SLAYING : ITEM_ENCHANTMENT_SWIFT;
            const ItemSlot slot = ranged ? ITEM_SLOT_BOW : ITEM_SLOT_MAIN_HAND;
            const auto entry = hero.inventory.add(effect_test::nativeItem(weapon)); // Declared legal acquisition fixture.
            ASSERT_TRUE(entry);
            hero.setSkillValue(entry->skill(), CombinedSkillValue::novice());
            ASSERT_GE(hero.maxSkillMastery(entry->skill()), MASTERY_NOVICE);
            const Time applied = pParty->GetPlayingTime();
            effect_test::holdPotion(potion);
            ASSERT_NO_FATAL_FAILURE(effect_test::rightClick(game, effect_test::point(entry))); // Actual item-target potion input.
            ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
            ASSERT_EQ(entry->specialEnchantment, enchantment);
            ASSERT_TRUE(entry->flags & ITEM_TEMP_BONUS);
            ASSERT_EQ(entry->enchantmentExpirationTime, applied + Duration::fromHours(1));
            ++applications;
            ASSERT_NO_FATAL_FAILURE(effect_test::settle(game));
            game.goToInventory(0);
            const auto inBag = hero.inventory.find(weapon);
            ASSERT_TRUE(inBag);
            game.pressAndReleaseButton(BUTTON_LEFT, effect_test::point(inBag));
            game.tick();
            ASSERT_EQ(pParty->pPickedItem.itemId, weapon);
            game.pressAndReleaseButton(BUTTON_LEFT, {540, 180});
            game.tick();
            ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
            ASSERT_TRUE(hero.inventory.functionalEntry(slot));
            const Time expiry = hero.inventory.entry(slot)->enchantmentExpirationTime;
            ASSERT_NO_FATAL_FAILURE(effect_test::waitPast(game, expiry)); // Ordinary wait-menu time, no expiry-field or clock injection.
            ASSERT_GT(pParty->GetPlayingTime(), expiry);
            ASSERT_TRUE(hero.inventory.entry(slot)->flags & ITEM_TEMP_BONUS); // No tooltip or forced cleanup before contact.
            ASSERT_EQ(hero.inventory.entry(slot)->specialEnchantment, enchantment);
            const auto expiredOwner = ore_test::nativeItem(*hero.inventory.entry(slot));
            auto cleared = expiredOwner;
            cleared.setRawDword(MM8ItemDword::ENCHANTMENT, 0);
            cleared.setRawDword(MM8ItemDword::SPECIAL_ENCHANTMENT, 0);
            cleared.setRawDword(MM8ItemDword::FLAGS, cleared.rawDword(MM8ItemDword::FLAGS) & ~std::to_underlying(ITEM_TEMP_BONUS));
            auto expectedOwners = ore_test::ownedItems(*pParty);
            const int health = hero.health;
            const int mana = hero.mana;
            const auto skill = hero.getSkillValue(pItemTable->items[weapon].skill);
            const auto &definition = pItemTable->items[weapon];
            const int baseDamage = definition.damageDice * definition.damageRoll + definition.damageMod;
            EXPECT_EQ(ranged ? hero.GetRangedDamageMax() : hero.GetMeleeDamageMaximal(), baseDamage);
            const Vec3f forward(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
            const int distance = ranged ? 1200 : 400;
            Actor *actor = game.spawnMonster(pParty->pos + forward * distance, static_cast<MonsterId>(70),
                SPAWN_DUMMY | SPAWN_NO_RESISTANCES); // Accepted native Dragon-slaying positive kind, not a substituted classifier.
            ASSERT_NE(actor, nullptr);
            const int targetId = actor->id;
            actor->hp = actor->monsterInfo.hp = 10000;
            actor->monsterInfo.ac = 0;
            ASSERT_TRUE(actor->buffs[ACTOR_BUFF_PARALYZED].Apply(
                pParty->playing_time + Duration::fromHours(1), MASTERY_MASTER, 1, 0, -1));
            const float vertical = actor->pos.z + actor->height / 2.0f - pParty->pos.z - pParty->eyeLevel;
            const int pitch = std::lround(std::atan2(vertical, distance) * 180.0f / std::numbers::pi);
            game.teleportTo(engine->_currentLoadedMapId, pParty->pos, 90, pitch);
            for (int action : {0, 1}) {
                SCOPED_TRACE(action);
                ASSERT_NO_FATAL_FAILURE(effect_test::settle(game));
                pSpriteObjects.clear(); // Only completed prior missiles are discarded after their observations.
                const Duration baseRecovery = ranged ? 100_ticks : 90_ticks;
                const Duration beforeQuery = !slaying && (ranged || action == 0) ? baseRecovery - 20_ticks : baseRecovery;
                EXPECT_EQ(hero.GetAttackRecoveryTime(ranged), beforeQuery); // Pure original getter does not clear expiry.
                const bool doubles = slaying && (ranged || action == 0);
                const Duration committed = ranged && !slaying ? baseRecovery - 20_ticks : baseRecovery;
                const Duration charged = committed * flt_debugrecmod3 *
                    (ranged ? debug_combat_recovery_mul : debug_non_combat_recovery_mul);
                const int before = pActors[targetId].hp;
                auto damage = actorTapes.hp(targetId);
                auto recovery = charTapes.custom(0, [](const Character &character) { return character.timeToRecovery; });
                auto copies = tapes.custom([weapon] {
                    std::vector<MM8ItemRecord> result;
                    for (const auto &sprite : pSpriteObjects)
                        if (sprite.uSpellID == SPELL_BOW_ARROW && sprite.spell_caster_pid == Pid::character(0) &&
                            sprite.containing_item.itemId == weapon)
                            result.push_back(ore_test::nativeItem(sprite.containing_item));
                    return result;
                });
                ExpiryUpperIntegerRolls upper; // Accepted upper-integer control retains native rolls, hit tests and dispatch.
                RandomEngine *previous = grng;
                MM_AT_SCOPE_EXIT(grng = previous);
                grng = &upper;
                test.startTaping();
                ASSERT_NO_FATAL_FAILURE(aimAtExpiryTarget(game, targetId));
                game.pressAndReleaseKey(PlatformKey::KEY_A);
                game.tick(2);
                for (int frame = 0; frame < 160 && pActors[targetId].hp == before; ++frame)
                    game.tick();
                test.stopTaping();
                EXPECT_EQ(before - pActors[targetId].hp, baseDamage * (doubles ? 2 : 1));
                EXPECT_EQ(-damage.delta(), baseDamage * (doubles ? 2 : 1));
                EXPECT_LE(recovery.max(), charged);
                EXPECT_GE(recovery.max(), charged - gameTimer->dt() * 2);
                const auto afterOwner = ore_test::nativeItem(*hero.inventory.entry(slot));
                if (ranged) {
                    EXPECT_EQ(afterOwner, expiredOwner); // Original source remains expired-but-published across both shots.
                    EXPECT_CONTAINS(copies, std::vector{expiredOwner});
                    EXPECT_CONTAINS(copies, std::vector{cleared}); // Additional damage cleans only the native copied owner.
                } else {
                    EXPECT_EQ(afterOwner, cleared);
                    for (auto &record : expectedOwners[0])
                        if (record.rawDword(MM8ItemDword::NUMBER) == static_cast<uint32_t>(weapon))
                            record = cleared;
                }
                EXPECT_EQ(ore_test::ownedItems(*pParty), expectedOwners);
                EXPECT_EQ(hero.health, health);
                EXPECT_EQ(hero.mana, mana);
                EXPECT_EQ(hero.getSkillValue(definition.skill), skill);
                ++contacts;
            }
            pActors[targetId].aiState = Removed;
        }
    }
    EXPECT_EQ(applications, 4);
    EXPECT_EQ(contacts, 8);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_weapon_potion_applications", applications);
    testing::Test::RecordProperty("first_second_post_expiry_contacts", contacts);
}

namespace compound_consumer_test {
using Vector = std::array<int, 16>;
struct Row {
    int special;
    Vector vector;
    Skill first = SKILL_INVALID;
    Skill second = SKILL_INVALID;
    int rankBonus = 0;
};
// Independent native 0x490739..0x490867 constants, with upstream learned-skill gates.
constexpr std::array rows = {
    Row{46, {25}}, Row{47, {0, 0, 0, 0, 0, 0, 0, 0, 10}},
    Row{48, {0, 0, 0, 15, 0, 0, 0, 0, 0, 5}}, Row{50, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 30}},
    Row{54, {0, 0, 0, 15}}, Row{55, {0, 0, 0, 0, 0, 0, 15}}, Row{56, {5, 0, 0, 5}}, Row{57, {0, 5, 5}},
    Row{62, {}, SKILL_ITEM_ID, SKILL_MONSTER_ID, 3}, Row{69, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 20}},
    Row{70, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 10}, SKILL_ALCHEMY, SKILL_INVALID, 2}
};

Vector bonuses(const Character &hero) {
    Vector result;
    for (int index = 0; index < 16; ++index)
        result[index] = hero.GetItemsBonus(static_cast<Attribute>(index));
    return result;
}

ItemId carrier(const Character &hero, ItemEnchantment special) {
    constexpr std::array types = {ITEM_TYPE_RING, ITEM_TYPE_AMULET, ITEM_TYPE_CLOAK, ITEM_TYPE_BELT,
        ITEM_TYPE_HELMET, ITEM_TYPE_BOOTS, ITEM_TYPE_ARMOUR, ITEM_TYPE_SHIELD, ITEM_TYPE_SINGLE_HANDED,
        ITEM_TYPE_TWO_HANDED, ITEM_TYPE_BOW, ITEM_TYPE_GAUNTLETS};
    for (ItemType type : types) {
        if (!pItemTable->specialEnchantments[special].chanceByItemType[type])
            continue;
        for (int number = 1; number <= 151; ++number) {
            const auto id = static_cast<ItemId>(number);
            const auto &definition = pItemTable->items[id];
            const bool needsSkill = isWeapon(type) || type == ITEM_TYPE_ARMOUR || type == ITEM_TYPE_SHIELD;
            if (definition.type == type && definition.rarity == RARITY_COMMON && hero.CanEquip_RaceAndAlignmentCheck(id) &&
                (!needsSkill || hero.maxSkillMastery(definition.skill) >= MASTERY_NOVICE))
                return id;
        }
    }
    return ITEM_NULL;
}

void reset(EngineController &game, const Row &row, int rank) {
    game.goToGame();
    pParty->takeHoldingItem();
    auto &hero = pParty->pCharacters[0];
    hero.inventory.clear(); // Declared source prerequisite, not item acquisition.
    hero.mm8ClassForm.reset();
    hero.mm8Appearance.reset();
    bool legal = false;
    for (int offset = 0; offset < 16 && !legal; ++offset) {
        const int cls = (offset + *mm8::nativeClass(CLASS_MM8_DARK_ELF)) % 16;
        hero.classType = *mm8::engineClass(cls);
        if ((row.first != SKILL_INVALID && hero.maxSkillMastery(row.first) == MASTERY_NONE) ||
            (row.second != SKILL_INVALID && hero.maxSkillMastery(row.second) == MASTERY_NONE))
            continue;
        for (int face = 0; face < mm8::kClassFaceCount; ++face) {
            const int body = mm8::portraitRules().nativeClasses[face];
            if (body != cls && body != (cls & ~1))
                continue;
            hero.uCurrentFace = face;
            if (carrier(hero, static_cast<ItemEnchantment>(row.special)) != ITEM_NULL) {
                legal = true;
                break;
            }
        }
    }
    ASSERT_TRUE(legal); // Native class/body and learned skills are prerequisites, never promotion credit.
    GameUI_ReloadPlayerPortraits(0, hero.uCurrentFace);
    hero.conditions.resetAll();
    hero.pCharacterBuffs.fill(SpellBuff{});
    hero.mm8CharacterBuffs.fill(SpellBuff{});
    pParty->pPartyBuffs.fill(SpellBuff{});
    hero._stats.fill(13);
    hero._statBonuses.fill(0);
    hero.sACModifier = 20; // Keep the actual AC zero clamp outside the native vector comparison.
    hero.uBirthYear = pParty->uCurrentYear - 20;
    hero.sAgeModifier = 0;
    for (int native = 0; native < 39; ++native)
        hero.setSkillValue(*mm8::engineSkill(native), CombinedSkillValue::none());
    hero.setSkillValue(SKILL_MISC, CombinedSkillValue::novice());
    hero.setSkillValue(SKILL_CLUB, CombinedSkillValue::novice());
    for (Skill skill : {row.first, row.second}) {
        if (skill == SKILL_INVALID)
            continue;
        ASSERT_GE(hero.maxSkillMastery(skill), MASTERY_NOVICE);
        hero.setSkillValue(skill, rank ? CombinedSkillValue::novice(rank) : CombinedSkillValue::none());
    }
    hero.health = hero.mana = 1; // Explicit depletion checks that a capacity bonus never grants free resources.
}
} // namespace compound_consumer_test

GAME_TEST(MM8CompoundConsumers, RemainingElevenNativeVectorsReachStatsCapsAndLearnedSkillsWithFunctionalOwnersFromOneGame) {
    namespace cc = compound_consumer_test;
    ASSERT_NO_FATAL_FAILURE(create(game, CLASS_MM8_DARK_ELF));
    int groups = 0;
    int states = 0;
    for (const auto &row : cc::rows) {
        for (int rank : {0, 1, 5}) {
            if (row.first == SKILL_INVALID && rank)
                continue;
            SCOPED_TRACE(fmt::format("special{} stored{}", row.special, rank));
            ASSERT_NO_FATAL_FAILURE(cc::reset(game, row, rank));
            auto &hero = pParty->pCharacters[0];
            const auto special = static_cast<ItemEnchantment>(row.special);
            const ItemId id = cc::carrier(hero, special);
            ASSERT_NE(id, ITEM_NULL);
            const int emptyAC = hero.GetActualAC();
            const int emptyHP = hero.GetMaxHealth();
            const int emptySP = hero.GetMaxMana();
            std::array<int, 6> emptyResist;
            for (int index = 0; index < 6; ++index)
                emptyResist[index] = hero.GetActualResistance(static_cast<Attribute>(10 + index));
            ASSERT_NO_FATAL_FAILURE(passive_test::equip(game, effect_test::nativeItem(id)));
            const auto plain = cc::bonuses(hero);
            const int plainAC = hero.GetActualAC();
            ASSERT_EQ(hero.GetMaxHealth(), emptyHP);
            ASSERT_EQ(hero.GetMaxMana(), emptySP);
            ++states;
            for (int state : {0, 1, 2}) { // Functional worn, broken worn and backpack source states.
                SCOPED_TRACE(state);
                ASSERT_NO_FATAL_FAILURE(cc::reset(game, row, rank));
                Item item = effect_test::nativeItem(id);
                item.specialEnchantment = special; // Native weighted carrier, synthetic acquisition and enchantment assignment.
                if (state == 1)
                    item.SetBroken();
                if (state == 2) {
                    ASSERT_TRUE(hero.inventory.tryAdd(item));
                } else {
                    ASSERT_NO_FATAL_FAILURE(passive_test::equip(game, item));
                }
                const bool functional = state == 0;
                cc::Vector expected{};
                if (functional) {
                    for (int index = 0; index < 16; ++index)
                        expected[index] = plain[index] + row.vector[index];
                }
                const auto owned = ore_test::ownedItems(*pParty);
                std::array<CombinedSkillValue, 39> skills;
                for (int native = 0; native < 39; ++native)
                    skills[native] = hero.getSkillValue(*mm8::engineSkill(native));
                game.goToInventory(0);
                game.pressGuiButton("CharacterWindow_Stats");
                game.tick(); // Actual character-record publication consumes the equipped bonuses.
                EXPECT_EQ(cc::bonuses(hero), expected);
                for (int index = 0; index < 7; ++index)
                    EXPECT_EQ(hero.GetActualStat(static_cast<Attribute>(index)), 13 + (functional ? row.vector[index] : 0));
                EXPECT_EQ(hero.GetActualAC(), functional ? plainAC + row.vector[9] : emptyAC);
                for (int index = 0; index < 6; ++index)
                    EXPECT_EQ(hero.GetActualResistance(static_cast<Attribute>(10 + index)),
                        emptyResist[index] + (functional ? row.vector[10 + index] : 0));
                if (functional && row.vector[3])
                    EXPECT_GT(hero.GetMaxHealth(), emptyHP);
                else
                    EXPECT_EQ(hero.GetMaxHealth(), emptyHP);
                if (functional && row.vector[1])
                    EXPECT_GT(hero.GetMaxMana(), emptySP);
                else
                    EXPECT_EQ(hero.GetMaxMana(), emptySP + (functional ? row.vector[8] : 0));
                for (Skill skill : {row.first, row.second}) {
                    if (skill == SKILL_INVALID)
                        continue;
                    EXPECT_EQ(hero.getActualSkillValue(skill), rank ? CombinedSkillValue::novice(rank + (functional ? row.rankBonus : 0)) :
                        CombinedSkillValue::none());
                }
                EXPECT_EQ(hero.health, 1);
                EXPECT_EQ(hero.mana, 1);
                EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
                for (int native = 0; native < 39; ++native)
                    EXPECT_EQ(hero.getSkillValue(*mm8::engineSkill(native)), skills[native]);
                ++states;
            }
            ++groups;
        }
    }
    EXPECT_EQ(groups, 15);
    EXPECT_EQ(states, 60);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("native_compound_definitions", cc::rows.size());
    testing::Test::RecordProperty("actual_stat_publication_source_states", states);
}

namespace compound_consumer_test {
void source(EngineController &game, const Row &row, int rank, int state) {
    ASSERT_NO_FATAL_FAILURE(reset(game, row, rank));
    auto &hero = pParty->pCharacters[0];
    const auto special = static_cast<ItemEnchantment>(row.special);
    const ItemId id = carrier(hero, special);
    ASSERT_NE(id, ITEM_NULL);
    Item item = effect_test::nativeItem(id);
    item.specialEnchantment = special; // Declared source acquisition on a legal native chance-positive carrier.
    if (state == 1)
        item.SetBroken();
    if (state == 2)
        ASSERT_TRUE(hero.inventory.tryAdd(item));
    else
        ASSERT_NO_FATAL_FAILURE(passive_test::equip(game, item));
}

ItemId identifyingTarget(ItemId gear) {
    for (int native = 1; native <= 151; ++native) {
        const auto id = static_cast<ItemId>(native);
        if (id != gear && pItemTable->items[id].identifyAndRepairDifficulty == 4)
            return id;
    }
    return ITEM_NULL;
}

MonsterId identifyingMonster() {
    for (MonsterId id : pMonsterStats->infos.indices())
        if (std::to_underlying(id) <= 219 && pMonsterStats->infos[id].level > 11 && pMonsterStats->infos[id].level <= 14)
            return id;
    return MONSTER_INVALID;
}
} // namespace compound_consumer_test

GAME_TEST(MM8CompoundActions, OceanBrewingIdentifyingPopupsAndIsolatedStormArrowsUseTheirPhysicalSourcesFromOneGame) {
    namespace cc = compound_consumer_test;
    const bool oldDamage = engine->config->debug.NoDamage.value();
    const bool oldFullId = engine->config->debug.FullMonsterID.value();
    const bool oldExtended = engine->config->settings.ExtendedMonsterInfo.value();
    MM_AT_SCOPE_EXIT(engine->config->debug.NoDamage.setValue(oldDamage); engine->config->debug.FullMonsterID.setValue(oldFullId);
        engine->config->settings.ExtendedMonsterInfo.setValue(oldExtended));
    ASSERT_NO_FATAL_FAILURE(create(game, CLASS_MM8_DARK_ELF));
    const auto ocean = std::ranges::find(cc::rows, 70, &cc::Row::special);
    const auto identifying = std::ranges::find(cc::rows, 62, &cc::Row::special);
    const auto storm = std::ranges::find(cc::rows, 69, &cc::Row::special);
    ASSERT_NE(ocean, cc::rows.end());
    ASSERT_NE(identifying, cc::rows.end());
    ASSERT_NE(storm, cc::rows.end());
    int brews = 0;
    for (int rank : {0, 1, 5}) {
        for (int state : {0, 1, 2}) {
            SCOPED_TRACE(fmt::format("Ocean brew stored{} state{}", rank, state));
            ASSERT_NO_FATAL_FAILURE(cc::source(game, *ocean, rank, state));
            auto &hero = pParty->pCharacters[0];
            const auto bottle = hero.inventory.tryAdd(effect_test::nativeItem(ITEM_POTION_BOTTLE));
            ASSERT_TRUE(bottle);
            const auto before = ore_test::nativeItem(*bottle);
            Item reagent = effect_test::nativeItem(ITEM_REAGENT_WIDOWSWEEP_BERRIES);
            const int power = reagent.GetReagentPower() + rank + (rank && state == 0 ? 2 : 0);
            pParty->setHoldingItem(reagent);
            auto expected = before;
            expected.setRawDword(MM8ItemDword::NUMBER, std::to_underlying(ITEM_POTION_CURE_WOUNDS));
            expected.setRawDword(MM8ItemDword::ENCHANTMENT, power);
            auto owners = ore_test::ownedItems(*pParty);
            ASSERT_EQ(owners[0].back(), before);
            owners[0].back() = expected;
            const auto skill = hero.getSkillValue(SKILL_ALCHEMY);
            const int gold = pParty->GetGold();
            game.goToInventory(0);
            ASSERT_NO_FATAL_FAILURE(effect_test::rightClick(game, effect_test::point(bottle)));
            EXPECT_EQ(ore_test::nativeItem(*bottle), expected);
            EXPECT_EQ(ore_test::ownedItems(*pParty), owners);
            EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
            EXPECT_EQ(hero.getSkillValue(SKILL_ALCHEMY), skill);
            EXPECT_EQ(hero.health, 1);
            EXPECT_EQ(hero.mana, 1);
            EXPECT_EQ(pParty->GetGold(), gold);
            ++brews;
        }
    }
    int itemPopups = 0;
    for (int rank : {0, 1}) {
        for (int state : {0, 1, 2}) {
            SCOPED_TRACE(fmt::format("Identifying item stored{} state{}", rank, state));
            ASSERT_NO_FATAL_FAILURE(cc::source(game, *identifying, rank, state));
            auto &hero = pParty->pCharacters[0];
            const ItemId gear = cc::carrier(hero, ITEM_ENCHANTMENT_OF_IDENTIFYING);
            const ItemId id = cc::identifyingTarget(gear);
            ASSERT_NE(id, ITEM_NULL);
            Item item = effect_test::nativeItem(id);
            item.flags &= ~ITEM_IDENTIFIED;
            const auto target = hero.inventory.tryAdd(item);
            ASSERT_TRUE(target);
            auto expected = ore_test::nativeItem(*target);
            const bool revealed = rank && state == 0;
            if (revealed)
                expected.setRawDword(MM8ItemDword::FLAGS, expected.rawDword(MM8ItemDword::FLAGS) | std::to_underlying(ITEM_IDENTIFIED));
            auto owners = ore_test::ownedItems(*pParty);
            ASSERT_EQ(owners[0].back(), ore_test::nativeItem(*target));
            owners[0].back() = expected;
            const auto skill = hero.getSkillValue(SKILL_ITEM_ID);
            game.goToInventory(0);
            ASSERT_NO_FATAL_FAILURE(effect_test::rightClick(game, effect_test::point(target)));
            EXPECT_EQ(target->IsIdentified(), revealed);
            EXPECT_EQ(ore_test::nativeItem(*target), expected);
            EXPECT_EQ(ore_test::ownedItems(*pParty), owners);
            EXPECT_EQ(hero.getSkillValue(SKILL_ITEM_ID), skill);
            EXPECT_EQ(hero.health, 1);
            EXPECT_EQ(hero.mana, 1);
            ++itemPopups;
        }
    }
    engine->config->debug.FullMonsterID.setValue(false);
    engine->config->settings.ExtendedMonsterInfo.setValue(false);
    const MonsterId monster = cc::identifyingMonster();
    ASSERT_NE(monster, MONSTER_INVALID);
    const int level = pMonsterStats->infos[monster].level;
    ASSERT_GT(level, 1 + 10);
    ASSERT_LE(level, 1 + 3 + 10);
    auto text = tapes.drawnTexts();
    int monsterPopups = 0;
    test.startTaping();
    for (int rank : {0, 1}) {
        for (int state : {0, 1, 2}) {
            SCOPED_TRACE(fmt::format("Identifying monster stored{} state{} native{}", rank, state, std::to_underlying(monster)));
            ASSERT_NO_FATAL_FAILURE(cc::source(game, *identifying, rank, state));
            auto &hero = pParty->pCharacters[0];
            game.goToGame();
            for (Actor &actor : pActors)
                actor.aiState = Removed;
            const Vec3f forward(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
            const int id = game.spawnMonster(pParty->pos + forward * 300, monster, SPAWN_STATIONARY)->id;
            ASSERT_EQ(pActors[id].monsterInfo.level, level); // SPAWN_DUMMY would overwrite the original threshold level.
            ASSERT_TRUE(pActors[id].buffs[ACTOR_BUFF_PARALYZED].Apply(
                pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_MASTER, 1, 0, -1)); // Declared popup scene quiescence.
            const int nativeHp = pActors[id].monsterInfo.hp;
            const auto owners = ore_test::ownedItems(*pParty);
            const auto skill = hero.getSkillValue(SKILL_MONSTER_ID);
            ASSERT_NO_FATAL_FAILURE(aimAtExpiryTarget(game, id)); // Reuse accepted real opaque actor pixels for held popup input.
            game.pressButton(BUTTON_RIGHT);
            game.tick(2);
            const auto label = std::ranges::find(text.back(), localization->str(LSTR_HIT_POINTS), &DrawnText::text);
            ASSERT_NE(label, text.back().end());
            const auto data = std::ranges::find(text.back(), label->position + Pointi(91, 0), &DrawnText::position);
            ASSERT_NE(data, text.back().end());
            EXPECT_EQ(data->text, rank && state == 0 ? std::to_string(nativeHp) : localization->str(LSTR_UNKNOWN_VALUE));
            game.releaseButton(BUTTON_RIGHT);
            game.tick();
            EXPECT_EQ(ore_test::ownedItems(*pParty), owners);
            EXPECT_EQ(hero.getSkillValue(SKILL_MONSTER_ID), skill);
            EXPECT_EQ(hero.health, 1);
            EXPECT_EQ(hero.mana, 1);
            pActors[id].aiState = Removed;
            ++monsterPopups;
        }
    }
    test.stopTaping();
    int arrows = 0;
    for (int state : {0, 1, 2, 3}) { // Ordinary baseline, functional Storm, broken Storm and backpack Storm.
        SCOPED_TRACE(fmt::format("Isolated Storm arrow state{}", state));
        ASSERT_NO_FATAL_FAILURE(cc::source(game, *storm, 0, state ? state - 1 : 0));
        auto &hero = pParty->pCharacters[0];
        const ItemId gear = cc::carrier(hero, ITEM_ENCHANTMENT_OF_STORM);
        if (!state)
            hero.inventory.find(gear)->specialEnchantment = ITEM_ENCHANTMENT_NULL;
        ASSERT_GT(pItemTable->specialEnchantments[ITEM_ENCHANTMENT_OF_STORM].chanceByItemType[pItemTable->items[gear].type], 0);
        hero.uLevel = 100; // Explicit survival reserve for the accepted255-point actual arrow fixture.
        hero.health = hero.GetMaxHealth();
        ASSERT_GT(hero.health, 255);
        ASSERT_NO_FATAL_FAILURE(missile_data_test::arrow(game, state == 1 ? 127 : 255));
        ++arrows;
    }
    EXPECT_EQ(brews, 9);
    EXPECT_EQ(itemPopups, 6);
    EXPECT_EQ(monsterPopups, 6);
    EXPECT_EQ(arrows, 4);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_Ocean_brews", brews);
    testing::Test::RecordProperty("actual_Identifying_item_popups", itemPopups);
    testing::Test::RecordProperty("actual_Identifying_monster_popups", monsterPopups);
    testing::Test::RecordProperty("actual_isolated_Storm_arrow_contacts", arrows);
}

namespace {
ItemId swiftOrdinaryWeapon(const Character &hero, bool bow, Skill sameSkill = SKILL_INVALID) {
    for (int number = 1; number <= 151; ++number) {
        const auto id = static_cast<ItemId>(number);
        const auto &definition = pItemTable->items[id];
        if (!isWeapon(definition.type) || (definition.type == ITEM_TYPE_BOW) != bow || definition.rarity != RARITY_COMMON)
            continue;
        if (sameSkill != SKILL_INVALID && definition.skill != sameSkill)
            continue;
        if (hero.CanEquip_RaceAndAlignmentCheck(id) && hero.maxSkillMastery(definition.skill) >= MASTERY_NOVICE)
            return id;
    }
    return ITEM_NULL;
}
} // namespace

GAME_TEST(MM8NativeSwiftConsumers, FourSelectedWeaponsAndOriginalPlateKeepActualRecoveryAndUnselectedRoleBoundaries) {
    ASSERT_NO_FATAL_FAILURE(create(game));
    // Independent original unsigned-word table0x4FFF94, native weapon/armor skill0 through11.
    constexpr std::array bases = {100, 90, 60, 100, 80, 100, 80, 30, 10, 10, 20, 30};
    int rows = 0;
    int arrows = 0;
    for (int number : {504, 506, 512, 515, 532}) {
        const auto id = static_cast<ItemId>(number);
        const auto &definition = pItemTable->items[id];
        const bool nativeBow = definition.type == ITEM_TYPE_BOW;
        const bool selectedEligible = isWeapon(definition.type);
        ASSERT_EQ(nativeBow, number == 512 || number == 532);
        ASSERT_EQ(selectedEligible, number != 515); // Original515 is Plate,518 is Boots. Neither can enter the native selected pointer.
        if (!selectedEligible) {
            ASSERT_EQ(definition.type, ITEM_TYPE_ARMOUR);
            ASSERT_EQ(definition.skill, SKILL_PLATE);
        }
        for (int state : {0, 1, 2, 3}) { // Functional selected, broken, backpack and functional unselected other attack role.
            SCOPED_TRACE(fmt::format("nativeSwift{} state{}", number, state));
            ASSERT_NO_FATAL_FAILURE(legalArtifactCombatFixture(game, id, 13, true));
            auto &hero = pParty->pCharacters[0];
            Item source = effect_test::nativeItem(id); // Synthetic legal artifact acquisition, not a generation claim.
            if (state == 1)
                source.SetBroken();
            if (state == 2) {
                ASSERT_TRUE(hero.inventory.tryAdd(source));
            } else {
                ASSERT_NO_FATAL_FAILURE(passive_test::equip(game, source));
            }
            bool usesBow = nativeBow;
            if (state == 1 && nativeBow)
                usesBow = false; // A broken bow supplies no shot, so the actual comparison uses legal ordinary melee.
            if (state == 3)
                usesBow = !nativeBow;
            if (!selectedEligible || state == 2 || state == 3 || (state == 1 && nativeBow)) {
                const ItemId ordinary = swiftOrdinaryWeapon(hero, usesBow, selectedEligible && state == 2 ? definition.skill : SKILL_INVALID);
                ASSERT_NE(ordinary, ITEM_NULL);
                ASSERT_NO_FATAL_FAILURE(passive_test::equip(game, effect_test::nativeItem(ordinary)));
            }
            const auto selected = hero.inventory.functionalEntry(usesBow ? ITEM_SLOT_BOW : ITEM_SLOT_MAIN_HAND);
            const Skill skill = selected ? selected->skill() : SKILL_STAFF;
            const auto nativeSkill = mm8::nativeSkill(skill);
            ASSERT_TRUE(nativeSkill);
            ASSERT_LT(*nativeSkill, bases.size());
            if (selected)
                ASSERT_EQ(hero.getActualSkillValue(skill).mastery(), MASTERY_NOVICE);
            const auto armor = hero.inventory.functionalEntry(ITEM_SLOT_ARMOUR);
            int armorPenalty = 0;
            if (armor) {
                ASSERT_EQ(armor->skill(), SKILL_PLATE);
                ASSERT_EQ(hero.getSkillValue(SKILL_PLATE), CombinedSkillValue::novice());
                armorPenalty = bases[*mm8::nativeSkill(SKILL_PLATE)];
            }
            ASSERT_FALSE(hero.inventory.functionalEntry(ITEM_SLOT_OFF_HAND));
            const auto armsmaster = hero.getActualSkillValue(SKILL_ARMSMASTER);
            const int armsReduction = usesBow ? 0 : armsmaster.level() * (armsmaster.mastery() == MASTERY_GRANDMASTER ? 2 : 1);
            // Generic Speed and Armsmaster already have independent native attribute witnesses. Only the selected20 bucket is new.
            const int expectedTicks = bases[*nativeSkill] + armorPenalty - hero.GetParameterBonus(hero.GetActualSpeed()) - armsReduction -
                (selectedEligible && state == 0 ? 20 : 0);
            const int floor = usesBow ? engine->config->gameplay.MinRecoveryRanged.value() : engine->config->gameplay.MinRecoveryMelee.value();
            ASSERT_GT(expectedTicks, floor);
            const Duration expectedRecovery = Duration::fromTicks(expectedTicks);
            EXPECT_EQ(hero.GetAttackRecoveryTime(usesBow), expectedRecovery);
            const Duration charged = expectedRecovery * flt_debugrecmod3 *
                (usesBow ? debug_combat_recovery_mul : debug_non_combat_recovery_mul);
            const auto owned = ore_test::ownedItems(*pParty);
            const auto sourceRecord = ore_test::nativeItem(*hero.inventory.find(id));
            std::array<CombinedSkillValue, 39> skills;
            for (int index = 0; index < 39; ++index)
                skills[index] = hero.getSkillValue(*mm8::engineSkill(index));
            const int health = hero.health;
            const int mana = hero.mana;
            const int targetId = artifactContactTarget(game, usesBow, 10000, false);
            std::vector<MM8ItemRecord> expectedCopies;
            if (usesBow)
                expectedCopies.push_back(ore_test::nativeItem(*hero.inventory.functionalEntry(ITEM_SLOT_BOW)));
            auto copies = tapes.custom([] {
                std::vector<MM8ItemRecord> result;
                for (const auto &sprite : pSpriteObjects)
                    if (sprite.uObjectDescID && sprite.uSpellID == SPELL_BOW_ARROW && sprite.spell_caster_pid == Pid::character(0))
                        result.push_back(ore_test::nativeItem(sprite.containing_item));
                return result;
            });
            auto timer = charTapes.custom(0, [](const Character &body) { return body.timeToRecovery; });
            ExpiryUpperIntegerRolls upper; // Accepted integer-endpoint control retains native hit, dice and attack dispatch.
            RandomEngine *previous = grng;
            MM_AT_SCOPE_EXIT(grng = previous);
            grng = &upper;
            test.startTaping();
            ASSERT_NO_FATAL_FAILURE(aimAtExpiryTarget(game, targetId));
            game.pressAndReleaseKey(PlatformKey::KEY_A);
            game.tick(2);
            for (int frame = 0; frame < 160 && pActors[targetId].hp == 10000; ++frame)
                game.tick();
            test.stopTaping();
            EXPECT_LT(pActors[targetId].hp, 10000);
            EXPECT_LE(timer.max(), charged);
            EXPECT_GE(timer.max(), charged - gameTimer->dt() * 2);
            if (usesBow) {
                EXPECT_CONTAINS(copies, expectedCopies);
                ++arrows;
            } else {
                EXPECT_EQ(copies, tape(std::vector<MM8ItemRecord>{}));
            }
            EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
            EXPECT_EQ(ore_test::nativeItem(*hero.inventory.find(id)), sourceRecord);
            EXPECT_EQ(hero.health, health);
            EXPECT_EQ(hero.mana, mana);
            for (int index = 0; index < 39; ++index)
                EXPECT_EQ(hero.getSkillValue(*mm8::engineSkill(index)), skills[index]);
            pActors[targetId].aiState = Removed;
            ASSERT_NO_FATAL_FAILURE(effect_test::settle(game));
            ++rows;
        }
    }
    EXPECT_EQ(rows, 20);
    testing::Test::RecordProperty("initialized_games", 1);
    EXPECT_EQ(arrows, 7);
    testing::Test::RecordProperty("actual_nativeSwift_domain_source_state_role_contacts", rows);
    testing::Test::RecordProperty("actual_nativeSwift_arrow_contacts", arrows);
    testing::Test::RecordProperty("native_selected_weapon_definitions", 4);
    testing::Test::RecordProperty("native_plate_unselected_role_controls", 4);
}

namespace {
void zeroWeightWeapon(EngineController &game, int special, int state) {
    const auto id = static_cast<ItemId>(1);
    ASSERT_NO_FATAL_FAILURE(legalArtifactCombatFixture(game, id));
    Item item = effect_test::nativeItem(id);
    item.specialEnchantment = static_cast<ItemEnchantment>(special); // Explicit retained-record consumer, zero native generation weight.
    if (state == 1)
        item.SetBroken();
    if (state == 2) {
        ASSERT_TRUE(pParty->pCharacters[0].inventory.tryAdd(item));
        ASSERT_NO_FATAL_FAILURE(passive_test::equip(game, effect_test::nativeItem(static_cast<ItemId>(2))));
    } else {
        ASSERT_NO_FATAL_FAILURE(passive_test::equip(game, item));
    }
}

void zeroWeightContact(EngineController &game, int actor) {
    ASSERT_NO_FATAL_FAILURE(effect_test::settle(game));
    ExpiryUpperIntegerRolls upper;
    RandomEngine *previous = grng;
    MM_AT_SCOPE_EXIT(grng = previous);
    grng = &upper; // Accepted endpoint control, actual native rolls and dispatch remain active.
    ASSERT_NO_FATAL_FAILURE(aimAtExpiryTarget(game, actor));
    game.pressAndReleaseKey(PlatformKey::KEY_A);
    game.tick(2);
}
} // namespace

GAME_TEST(MM8ZeroWeightConsumers, RetainedForcePowerAndUnusedMonkTitanSourcesHaveExplicitFunctionalAndRefusalConsumersFromOneGame) {
    ASSERT_NO_FATAL_FAILURE(create(game));
    const auto &original = mm8::executable();
    for (int cls = 0; cls < 16; ++cls)
        for (int skill : {32, 33, 36})
            ASSERT_EQ(original.u8(0x4FFD24 + cls * 39 + skill), 0); // Original Dodge/Unarmed/Stealing cannot be legally learned.
    int forceRows = 0;
    float forceSpeed = 0;
    float forceDistance = 0;
    float inactiveDistance = 0;
    for (const auto [state, immune] : std::array{std::pair{0, false}, std::pair{0, true}, std::pair{1, false}, std::pair{2, false}}) {
        SCOPED_TRACE(fmt::format("Synthetic Force24 state{} EarthImmune{}", state, immune));
        ASSERT_NO_FATAL_FAILURE(zeroWeightWeapon(game, 24, state));
        auto &hero = pParty->pCharacters[0];
        const int id = artifactContactTarget(game, false, 10000, false);
        pActors[id].monsterInfo.resEarth = immune ? 200 : 0; // Accepted native65000 immunity sentinel versus a declared susceptible target.
        const auto recovery = pActors[id].monsterInfo.recoveryTime;
        const auto owned = ore_test::ownedItems(*pParty);
        const auto skill = hero.getSkillValue(SKILL_SWORD);
        EXPECT_EQ(hero.GetSpecialItemBonus(ITEM_ENCHANTMENT_OF_FORCE), state == 0 ? 5 : 0);
        ASSERT_GT(pActors[id].moveSpeed, 0); // Paralysis freezes AI decisions, not the real outdoor velocity/collision path.
        ASSERT_FALSE(pOutdoor->pTerrain.isSlopeTooHighByPos(pActors[id].pos));
        const Vec3f start = pActors[id].pos;
        const Vec2f forward = (start - pParty->pos).xy() / (start - pParty->pos).xy().length();
        auto speed = tapes.custom([id] { return pActors[id].velocity.xy().length(); });
        auto distance = tapes.custom([id, start] { return (pActors[id].pos - start).xy().length(); });
        auto away = tapes.custom([id, start, forward] {
            return (pActors[id].pos.x - start.x) * forward.x + (pActors[id].pos.y - start.y) * forward.y;
        });
        test.startTaping();
        ASSERT_NO_FATAL_FAILURE(zeroWeightContact(game, id));
        game.tick(8); // Actual physics publishes the resulting velocity decay and displacement, never an injected push.
        test.stopTaping();
        EXPECT_LT(pActors[id].hp, 10000);
        EXPECT_EQ(20 * (10000 - pActors[id].hp) / pActors[id].monsterInfo.hp, 0); // Generic damage-scaled push is independently zero.
        if (state == 0 && !immune) {
            EXPECT_GT(speed.max(), 100.0f);
            EXPECT_GT(away.max(), 1.0f);
            EXPECT_GT(distance.max(), 1.0f);
            forceSpeed = speed.max();
            forceDistance = distance.max();
        } else {
            EXPECT_LE(speed.max(), 0.1f);
            EXPECT_LE(distance.max(), 0.1f);
            inactiveDistance = std::max(inactiveDistance, distance.max());
        }
        const Duration extra = state == 0 && !immune ? 20_ticks * debug_combat_recovery_mul * flt_debugrecmod3 : 0_ticks;
        EXPECT_EQ(pActors[id].monsterInfo.recoveryTime, recovery + extra); // Actual native Earth-gated stun adds20, not a helper-only bonus.
        EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
        EXPECT_EQ(hero.getSkillValue(SKILL_SWORD), skill);
        pActors[id].aiState = Removed;
        ++forceRows;
    }
    int powerRows = 0;
    const auto casterBody = std::ranges::find(compound_consumer_test::rows, 69, &compound_consumer_test::Row::special);
    ASSERT_NE(casterBody, compound_consumer_test::rows.end());
    for (int state : {0, 1, 2}) {
        SCOPED_TRACE(fmt::format("Synthetic Power25 state{}", state));
        ASSERT_NO_FATAL_FAILURE(effect_test::settle(game));
        ASSERT_NO_FATAL_FAILURE(compound_consumer_test::reset(game, *casterBody, 0)); // Reuse a legal original caster/body fixture.
        auto &hero = pParty->pCharacters[0];
        hero.uLevel = 40; // Explicit resource-cap reserve, not earned training.
        const int cls = *mm8::nativeClass(hero.classType);
        const int level = hero.uLevel;
        const int hp = hero.GetMaxHealth();
        const int sp = hero.GetMaxMana();
        ASSERT_GT(sp, 0); // Power25 must reach a positive native SP capacity, not only a noncaster zero branch.
        const auto xp = hero.experience;
        const int points = hero.uSkillPoints;
        ASSERT_EQ(hero.sLevelModifier, 0);
        Item item = effect_test::nativeItem(static_cast<ItemId>(137));
        item.specialEnchantment = ITEM_ENCHANTMENT_OF_POWER;
        if (state == 1)
            item.SetBroken();
        if (state == 2)
            ASSERT_TRUE(hero.inventory.tryAdd(item));
        else
            ASSERT_NO_FATAL_FAILURE(passive_test::equip(game, item));
        hero.health = 1;
        hero.mana = std::min(1, sp); // Declared depletion, capacity publication cannot grant free resources.
        const auto owned = ore_test::ownedItems(*pParty);
        game.goToInventory(0);
        game.pressGuiButton("CharacterWindow_Stats");
        game.tick();
        const int delta = state == 0 ? 5 : 0; // Original4900E3..4900F7 Special25 level branch.
        EXPECT_EQ(hero.GetItemsBonus(ATTRIBUTE_LEVEL), delta);
        EXPECT_EQ(hero.GetActualLevel(), level + delta);
        EXPECT_EQ(hero.GetMaxHealth(), hp + delta * original.u8(0x4FFA0C + cls));
        EXPECT_EQ(hero.GetMaxMana(), sp + delta * original.u8(0x4FFA1C + cls));
        EXPECT_EQ(hero.uLevel, level);
        EXPECT_EQ(hero.experience, xp);
        EXPECT_EQ(hero.uSkillPoints, points);
        EXPECT_EQ(hero.health, 1);
        EXPECT_EQ(hero.mana, std::min(1, sp));
        EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
        ++powerRows;
    }
    int monkRows = 0;
    for (int state : {0, 1, 2}) {
        SCOPED_TRACE(fmt::format("Synthetic Monks60 legal unlearned refusal state{}", state));
        ASSERT_NO_FATAL_FAILURE(zeroWeightWeapon(game, 60, state));
        auto &hero = pParty->pCharacters[0];
        const auto owned = ore_test::ownedItems(*pParty);
        ASSERT_EQ(hero.maxSkillMastery(SKILL_DODGE), MASTERY_NONE);
        ASSERT_EQ(hero.maxSkillMastery(SKILL_UNARMED), MASTERY_NONE);
        EXPECT_EQ(hero.GetItemsBonus(ATTRIBUTE_SKILL_DODGE), 0);
        EXPECT_EQ(hero.GetItemsBonus(ATTRIBUTE_SKILL_UNARMED), 0);
        EXPECT_EQ(hero.getActualSkillValue(SKILL_DODGE), CombinedSkillValue::none());
        EXPECT_EQ(hero.getActualSkillValue(SKILL_UNARMED), CombinedSkillValue::none());
        EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
        ++monkRows;
    }
    int titanRows = 0;
    for (int state : {0, 1, 2}) {
        SCOPED_TRACE(fmt::format("Synthetic unused Titan65 state{}", state));
        ASSERT_NO_FATAL_FAILURE(zeroWeightWeapon(game, 65, state));
        auto &hero = pParty->pCharacters[0];
        const auto selected = hero.inventory.functionalEntry(ITEM_SLOT_MAIN_HAND);
        const auto &definition = pItemTable->items[selected ? selected->itemId : static_cast<ItemId>(1)];
        const int damage = selected ? definition.damageDice * definition.damageRoll + definition.damageMod : 3;
        const int id = artifactContactTarget(game, false, 10000, false);
        const auto owned = ore_test::ownedItems(*pParty);
        ASSERT_NO_FATAL_FAILURE(zeroWeightContact(game, id));
        EXPECT_EQ(10000 - pActors[id].hp, damage); // Native has four Slaying branches and no positive Titan65 route to fabricate.
        EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
        pActors[id].aiState = Removed;
        ++titanRows;
    }
    EXPECT_EQ(forceRows, 4);
    EXPECT_EQ(powerRows, 3);
    EXPECT_EQ(monkRows, 3);
    EXPECT_EQ(titanRows, 3);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_synthetic_Force_stun_recovery_contacts", forceRows);
    testing::Test::RecordProperty("actual_Force_positive_planar_speed", std::to_string(forceSpeed));
    testing::Test::RecordProperty("actual_Force_positive_displacement", std::to_string(forceDistance));
    testing::Test::RecordProperty("actual_Force_inactive_max_displacement", std::to_string(inactiveDistance));
    testing::Test::RecordProperty("actual_synthetic_Power_level_capacity_states", powerRows);
    testing::Test::RecordProperty("legal_unlearned_Monks_refusal_states", monkRows);
    testing::Test::RecordProperty("actual_unused_Titan_source_contacts", titanRows);
}

GAME_TEST(MM8ZeroWeightConsumers, RetainedThieveryAndThievesSourcesReachRealNativeTrapsWhileStealingRemainsUnlearnedFromOneGame) {
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game, CLASS_MM8_DARK_ELF));
    auto &hero = pParty->pCharacters[0];
    ASSERT_GE(hero.maxSkillMastery(SKILL_TRAP_DISARM), MASTERY_NOVICE);
    ASSERT_EQ(hero.maxSkillMastery(SKILL_STEALING), MASTERY_NONE);
    hero.inventory.clear();
    travelToNativeMap(game, 501, pMapTable->GetMapInfo("d05.blv"));
    ASSERT_EQ(pMapTable->pInfos[engine->_currentLoadedMapId].disarmDifficulty, 1);
    for (Actor &actor : pActors)
        actor.aiState = Removed; // Declared isolated native chest fixture, not natural enemy traversal.
    int rows = 0;
    for (int special : {35, 61}) {
        for (int rank : {0, 1}) {
            for (int state : {0, 1, 2}) {
                SCOPED_TRACE(fmt::format("Synthetic Disarm source{} stored{} state{}", special, rank, state));
                game.goToGame();
                ASSERT_NO_FATAL_FAILURE(waitForTrapEffect(game));
                pParty->takeHoldingItem();
                hero.inventory.clear();
                hero.conditions.resetAll();
                for (int native = 0; native < 39; ++native)
                    hero.setSkillValue(*mm8::engineSkill(native), CombinedSkillValue::none());
                hero.setSkillValue(SKILL_MISC, CombinedSkillValue::novice());
                hero.setSkillValue(SKILL_CLUB, CombinedSkillValue::novice());
                hero.setSkillValue(SKILL_TRAP_DISARM, rank ? CombinedSkillValue::novice() : CombinedSkillValue::none());
                hero.health = 1000; // Explicit trap survival reserve, not healing or training credit.
                Item item = effect_test::nativeItem(static_cast<ItemId>(137));
                ASSERT_EQ(item.type(), ITEM_TYPE_RING);
                item.specialEnchantment = static_cast<ItemEnchantment>(special); // Valid retained-record consumer, no native generation claim.
                if (state == 1)
                    item.SetBroken();
                if (state == 2)
                    ASSERT_TRUE(hero.inventory.tryAdd(item));
                else
                    ASSERT_NO_FATAL_FAILURE(passive_test::equip(game, item));
                standAtEventFace(game, 85);
                vChests[kTempleChest].flags |= CHEST_TRAPPED; // Restore only the original trap prerequisite for each source comparison.
                ASSERT_TRUE(vChests[kTempleChest].Trapped());
                ASSERT_EQ(trapSprites(), 0);
                const bool disarms = rank && state == 0;
                EXPECT_EQ(hero.GetDisarmTrap(), rank ? state == 0 ? special == 35 ? 2 : 4 : 1 : 0);
                EXPECT_EQ(hero.getActualSkillValue(SKILL_STEALING), CombinedSkillValue::none());
                const auto owned = ore_test::ownedItems(*pParty);
                const int gold = pParty->GetGold();
                const auto skill = hero.getSkillValue(SKILL_TRAP_DISARM);
                pressSpace(game); // Actual original chest-face input, never direct Chest::open or trap dispatch.
                game.tick(2);
                EXPECT_FALSE(vChests[kTempleChest].Trapped());
                EXPECT_EQ(chestWindow(), disarms ? kTempleChest : -1);
                if (disarms)
                    EXPECT_EQ(trapSprites(), 0);
                else
                    EXPECT_GT(trapSprites(), 0);
                EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
                EXPECT_EQ(pParty->GetGold(), gold);
                EXPECT_EQ(hero.getSkillValue(SKILL_TRAP_DISARM), skill);
                EXPECT_EQ(hero.getSkillValue(SKILL_STEALING), CombinedSkillValue::none());
                EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
                ++rows;
            }
        }
    }
    EXPECT_EQ(rows, 12);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_synthetic_Thievery_Thieves_trap_source_states", rows);
}

GAME_TEST(MM8NativeSlowRecoveryProbe, Selected525AddsNativeTwentyTicksWhileBrokenBackpackAndOtherAttackRolesCannotBorrowPenalty) {
    ASSERT_NO_FATAL_FAILURE(create(game));
    constexpr auto id = static_cast<ItemId>(525);
    ASSERT_EQ(pItemTable->items[id].type, ITEM_TYPE_TWO_HANDED);
    ASSERT_EQ(pItemTable->items[id].skill, SKILL_SWORD);
    int rows = 0;
    for (int state : {0, 1, 2, 3}) {
        SCOPED_TRACE(fmt::format("Native selected525 recovery state{}", state));
        ASSERT_NO_FATAL_FAILURE(legalArtifactCombatFixture(game, id, 13, true));
        auto &hero = pParty->pCharacters[0];
        Item source = effect_test::nativeItem(id); // Synthetic legal source acquisition, no native generation claim.
        if (state == 1)
            source.SetBroken();
        if (state == 2) {
            ASSERT_TRUE(hero.inventory.tryAdd(source));
            ASSERT_NO_FATAL_FAILURE(passive_test::equip(game, effect_test::nativeItem(static_cast<ItemId>(1))));
        } else {
            ASSERT_NO_FATAL_FAILURE(passive_test::equip(game, source));
        }
        const bool usesBow = state == 3;
        if (usesBow) {
            const auto bow = swiftOrdinaryWeapon(hero, true);
            ASSERT_NE(bow, ITEM_NULL);
            ASSERT_NO_FATAL_FAILURE(passive_test::equip(game, effect_test::nativeItem(bow)));
        }
        const auto selected = hero.inventory.functionalEntry(usesBow ? ITEM_SLOT_BOW : ITEM_SLOT_MAIN_HAND);
        const int base = usesBow || !selected ? 100 : 90; // Independent original Staff100, Sword90 and Bow100.
        ASSERT_FALSE(hero.inventory.functionalEntry(ITEM_SLOT_ARMOUR));
        ASSERT_FALSE(hero.inventory.functionalEntry(ITEM_SLOT_OFF_HAND));
        ASSERT_FALSE(hero.getActualSkillValue(SKILL_ARMSMASTER));
        if (selected)
            ASSERT_EQ(hero.getActualSkillValue(selected->skill()).mastery(), MASTERY_NOVICE);
        const int expectedTicks = base - hero.GetParameterBonus(hero.GetActualSpeed()) + (state == 0 ? 20 : 0);
        const Duration expected = Duration::fromTicks(expectedTicks);
        EXPECT_EQ(hero.GetAttackRecoveryTime(usesBow), expected); // Native48F58C..48F596 adds20 only for the selected525 pointer.
        const Duration charged = expected * flt_debugrecmod3 *
            (usesBow ? debug_combat_recovery_mul : debug_non_combat_recovery_mul);
        const auto owned = ore_test::ownedItems(*pParty);
        const auto sourceRecord = ore_test::nativeItem(*hero.inventory.find(id));
        const auto skill = hero.getSkillValue(SKILL_SWORD);
        const int health = hero.health;
        const int mana = hero.mana;
        const int targetId = artifactContactTarget(game, usesBow, 10000, false);
        auto timer = charTapes.custom(0, [](const Character &body) { return body.timeToRecovery; });
        ExpiryUpperIntegerRolls upper; // Accepted endpoint control, actual hit/dice and attack dispatch remain active.
        RandomEngine *previous = grng;
        MM_AT_SCOPE_EXIT(grng = previous);
        grng = &upper;
        test.startTaping();
        ASSERT_NO_FATAL_FAILURE(aimAtExpiryTarget(game, targetId));
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick(2);
        for (int frame = 0; frame < 160 && pActors[targetId].hp == 10000; ++frame)
            game.tick();
        test.stopTaping();
        EXPECT_LT(pActors[targetId].hp, 10000);
        EXPECT_LE(timer.max(), charged);
        EXPECT_GE(timer.max(), charged - gameTimer->dt() * 2);
        EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
        EXPECT_EQ(ore_test::nativeItem(*hero.inventory.find(id)), sourceRecord);
        EXPECT_EQ(hero.getSkillValue(SKILL_SWORD), skill);
        EXPECT_EQ(hero.health, health);
        EXPECT_EQ(hero.mana, mana);
        pActors[targetId].aiState = Removed;
        ASSERT_NO_FATAL_FAILURE(effect_test::settle(game));
        ++rows;
    }
    EXPECT_EQ(rows, 4);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_native525_selected_inactive_otherrole_recovery_contacts", rows);
}
