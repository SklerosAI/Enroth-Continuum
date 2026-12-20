#include <algorithm>
#include <array>
#include <functional>
#include <type_traits>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ChestBulkTestHelpers.h"

#include "Engine/Tables/ItemTable.h"
#include "Engine/Random/Random.h"
#include "Utility/ScopedRollback.h"
#include "Utility/ScopeGuard.h"
#include "Engine/mm7_data.h"

GAME_TEST(MM8ChestBulk, TakeAllMovesNativeRecordsAndGoldExactlyOnce) {
    createClassProfileHero(game);
    // Explicit capacity fixture: retire starting equipment before this transaction; retain all actual chest loot.
    pParty->pCharacters[0].inventory.clear();
    chest_bulk::openIsland(game);
    Item gold;
    mm8::setItemIdIntoNull(&gold, static_cast<ItemId>(188)); // Declared native medium-gold witness, not rolled loot.
    gold.goldAmount = 137;
    const auto position = vChests[0].inventory.findSpace(gold);
    ASSERT_TRUE(position);
    vChests[0].inventory.add(*position, gold);
    // Unknown native metadata is a retention witness, not a new gameplay flag.
    bool tagged = false;
    for (auto entry : vChests[0].inventory.entries()) {
        if (!entry->isGold()) {
            ASSERT_TRUE(entry->mm8RawRecord);
            entry->mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 0xB7);
            entry->mm8RawRecord->setRawByte(MM8ItemByte::OWNER, 13);
            tagged = true;
            break;
        }
    }
    ASSERT_TRUE(tagged);
    const auto beforeGold = pParty->GetGold();
    chest_bulk::takeAllIntoPack(game, 0);
    EXPECT_GE(pParty->GetGold(), beforeGold + 137);
    chest_bulk::close(game);
    chest_bulk::openIsland(game);
    const auto before = chest_bulk::bytes(chest_bulk::wire(0));
    const auto owned = chest_bulk::pack(*pParty);
    const auto goldAfter = pParty->GetGold();
    chest_bulk::takeAll(game);
    EXPECT_EQ(chest_bulk::bytes(chest_bulk::wire(0)), before);
    EXPECT_EQ(chest_bulk::pack(*pParty), owned);
    EXPECT_EQ(pParty->GetGold(), goldAfter);
}

GAME_TEST(MM8ChestBulk, FullPackStopsAtOneCursorOwnerAndHeldCursorRefusesReplay) {
    createClassProfileHero(game);
    // Native-backed amber fills every remaining backpack cell; the shipped chest is left intact.
    while (mm8::addItemById(&pParty->pCharacters[0].inventory, static_cast<ItemId>(180))) {}
    chest_bulk::openIsland(game);
    const auto pack = chest_bulk::pack(*pParty);
    auto expectedChest = chest_bulk::wire(0);
    uint32_t gold = static_cast<uint32_t>(pParty->GetGold());
    std::optional<MM8ItemRecord> expectedCursor;
    for (auto entry : vChests[0].inventory.entries()) {
        chest_bulk::erase(&expectedChest, entry.index());
        if (entry->isGold()) {
            gold += static_cast<uint32_t>(entry->goldAmount);
        } else {
            expectedCursor = chest_bulk::raw(*entry);
            break; // Native bulk stops immediately, including any gold/items still later in physical-record order.
        }
    }
    ASSERT_TRUE(expectedCursor);
    chest_bulk::takeAll(game);
    EXPECT_EQ(chest_bulk::raw(pParty->pPickedItem), *expectedCursor);
    EXPECT_EQ(chest_bulk::pack(*pParty), pack);
    EXPECT_EQ(static_cast<uint32_t>(pParty->GetGold()), gold);
    EXPECT_EQ(chest_bulk::bytes(chest_bulk::wire(0)), chest_bulk::bytes(expectedChest));
    chest_bulk::takeAll(game); // Occupied cursor refuses, rather than withdrawing a second source record.
    EXPECT_EQ(chest_bulk::raw(pParty->pPickedItem), *expectedCursor);
    EXPECT_EQ(chest_bulk::pack(*pParty), pack);
    EXPECT_EQ(static_cast<uint32_t>(pParty->GetGold()), gold);
    EXPECT_EQ(chest_bulk::bytes(chest_bulk::wire(0)), chest_bulk::bytes(expectedChest));
}

GAME_TEST(MM8ChestBulk, TargetedTelekinesisSpringsNativeTrapThenOpensWithoutTakingLoot) {
    chest_bulk::createCaster(game);
    chest_bulk::prepareTelekinesis();
    chest_bulk::travel(game, "d05.blv");
    ASSERT_TRUE(vChests[kTempleChest].Trapped());
    const auto owned = chest_bulk::pack(*pParty);
    const auto gold = pParty->GetGold();
    const int mana = pParty->pCharacters[0].mana;
    auto trapTape = tapes.custom([] { return trapSprites(); });
    auto hp = charTapes.hp(0);
    auto speech = tapes.speeches();
    test.startTaping();
    game.tick();
    chest_bulk::castAtTempleChest(game);
    ASSERT_EQ(current_screen_type, SCREEN_GAME); // Failing native disarm springs the trap; it does not open the UI.
    ASSERT_FALSE(vChests[kTempleChest].Trapped());
    EXPECT_EQ(pParty->pCharacters[0].mana, mana - 20); // Owned executable spell42 table, all four masteries.
    EXPECT_GT(pParty->pCharacters[0].timeToRecovery, 0_ticks);
    EXPECT_EQ(trapTape.max(), 1);
    EXPECT_LT(hp.min(), hp.front()); // This close target is within the native trap radius; no remote immunity claim.
    ASSERT_GT(pParty->pCharacters[0].health, 0);
    const auto sprung = chest_bulk::bytes(chest_bulk::wire(kTempleChest));
    waitForTrapEffect(game);
    chest_bulk::castAtTempleChest(game);
    ASSERT_EQ(chestWindow(), kTempleChest);
    EXPECT_EQ(pParty->pCharacters[0].mana, mana - 40);
    EXPECT_EQ(chest_bulk::bytes(chest_bulk::wire(kTempleChest)), sprung);
    EXPECT_EQ(chest_bulk::pack(*pParty), owned);
    EXPECT_EQ(pParty->GetGold(), gold);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_MISSES(speech.flatten(), SPEECH_TRAP_DISARMED);
    chest_bulk::close(game);
}

GAME_TEST(MM8ChestBulk, TargetedTelekinesisUsesSelectedDisarmAndClearsItsSpeechFlag) {
    chest_bulk::createCaster(game);
    chest_bulk::prepareTelekinesis();
    // Native success threshold for original d05 lock1; the spell's rank is not a replacement disarm score.
    pParty->pCharacters.rosterAt(7).setSkillValue(SKILL_TRAP_DISARM, CombinedSkillValue(2, MASTERY_NOVICE));
    chest_bulk::travel(game, "d05.blv");
    auto traps = tapes.custom([] { return trapSprites(); });
    auto hp = charTapes.hp(0);
    auto speech = tapes.speeches();
    const auto owned = chest_bulk::pack(*pParty);
    const auto gold = pParty->GetGold();
    const int mana = pParty->pCharacters[0].mana;
    test.startTaping();
    game.tick();
    chest_bulk::castAtTempleChest(game);
    ASSERT_EQ(chestWindow(), kTempleChest);
    EXPECT_FALSE(vChests[kTempleChest].Trapped());
    EXPECT_EQ(traps, tape(0));
    EXPECT_EQ(hp.size(), 1);
    EXPECT_EQ(pParty->pCharacters[0].mana, mana - 20);
    EXPECT_EQ(chest_bulk::pack(*pParty), owned);
    EXPECT_EQ(pParty->GetGold(), gold);
    EXPECT_MISSES(speech.flatten(), SPEECH_TRAP_DISARMED);
    EXPECT_FALSE(OpenedTelekinesis); // Native transient flag ends at this event, never a persistent disarm modifier.
}


namespace trap_consumer_test {
class ZeroRandom : public RandomEngine {
 public:
    float randomFloat() override { bounds.push_back(-1); return 0; }
    int random(int hi) override {
        if (hi <= 0)
            throw Exception("Invalid native trap RNG bound {}", hi);
        bounds.push_back(hi);
        return 0;
    }
    int peek(int) const override { return 0; }
    void seed(int) override { bounds.push_back(-2); }
    std::vector<int> bounds;
};
class ScriptRandom : public RandomEngine {
 public:
    explicit ScriptRandom(std::vector<std::pair<int, int>> values) : script(std::move(values)) {}
    float randomFloat() override { throw Exception("Unexpected floating trap RNG draw"); }
    int random(int hi) override {
        bounds.push_back(hi);
        if (index >= script.size() || script[index].first != hi)
            throw Exception("Unexpected trap RNG bound {} at{}", hi, index);
        return script[index++].second;
    }
    int peek(int) const override { return 0; }
    void seed(int) override { throw Exception("Unexpected trap RNG seed"); }
    bool consumed() const { return index == script.size(); }
    std::vector<int> bounds;
 private:
    std::vector<std::pair<int, int>> script;
    size_t index = 0;
};
} // namespace trap_consumer_test

GAME_TEST(MM8TrapConsumerProbe, AllFourNativeTrapSpritesUseOriginalIntegerRangeAtAxisAndDiagonalBoundaries) {
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    engine->config->debug.NoDamage.setValue(false);
    auto &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    hero.conditions.resetAll();
    hero.uLevel = 30; // Declared survivability fixture, not earned progression.
    hero.setSkillValue(SKILL_PERCEPTION, CombinedSkillValue());
    hero.pCharacterBuffs.fill(SpellBuff{});
    hero.mm8CharacterBuffs.fill(SpellBuff{});
    pParty->pPartyBuffs.fill(SpellBuff{});
    hero.sResFireBase = hero.sResAirBase = hero.sResWaterBase = hero.sResBodyBase = 0;
    hero.sResFireBonus = hero.sResAirBonus = hero.sResWaterBonus = hero.sResBodyBonus = 0;
    for (Attribute resistance : {ATTRIBUTE_RESIST_FIRE, ATTRIBUTE_RESIST_AIR, ATTRIBUTE_RESIST_WATER, ATTRIBUTE_RESIST_BODY})
        ASSERT_EQ(hero.GetActualResistance(resistance), 0);
    ASSERT_EQ(hero.GetPerception(), 0);
    ASSERT_GT(hero.GetMaxHealth(), 100);
    const auto owned = chest_bulk::inventory(*pParty);
    const int mana = hero.mana;
    const int food = pParty->GetFood();
    const int gold = pParty->GetGold();
    const auto clock = pParty->GetPlayingTime();
    int rows = 0;
    game.runGameRoutine([&] {
        auto &dice = pMapTable->pInfos[engine->_currentLoadedMapId].trapDamageD20DiceCount;
        ScopedRollback restoreDice(&dice, std::remove_reference_t<decltype(dice)>(0)); // Zero native dice selects the independently traced base5.
        for (SpriteId sprite : {SPRITE_TRAP_FIRE, SPRITE_TRAP_LIGHTNING, SPRITE_TRAP_COLD, SPRITE_TRAP_BODY}) {
            for (Vec3i delta : {Vec3i(768, 0, 0), Vec3i(769, 0, 0), Vec3i(570, 570, 0), Vec3i(573, 573, 0)}) {
                SCOPED_TRACE(fmt::format("sprite{} delta{},{},{}", std::to_underlying(sprite), delta.x, delta.y, delta.z));
                // Original4372D0..43730A orders magnitudes, then max+(11*middle>>5)+(min>>2).
                std::array<int, 3> components = {std::abs(delta.x), std::abs(delta.y), std::abs(delta.z)};
                std::ranges::sort(components, std::greater<>());
                const int originalRange = components[0] + ((11 * components[1]) >> 5) + (components[2] >> 2);
                const bool reached = originalRange <= 768;
                hero.health = hero.GetMaxHealth();
                // Each rearmed row explicitly starts with the same readied recipient after the prior hit recovery.
                pParty->switchToNextActiveCharacter();
                ASSERT_TRUE(hero.CanAct());
                ASSERT_TRUE(pParty->hasActiveCharacter());
                ASSERT_EQ(pParty->activeCharacterIndex(), 0);
                ASSERT_EQ(current_screen_type, SCREEN_GAME);
                const int before = hero.health;
                SpriteObject source;
                source.spriteId = sprite;
                source.vPosition = pParty->pos + Vec3f(-delta.x, -delta.y, pParty->eyeLevel - delta.z);
                trap_consumer_test::ZeroRandom random;
                {
                    ScopedRollback<RandomEngine *> restore(&grng, &random);
                    source.explosionTraps(); // Actual public production boundary, source/position fixture, not a UI claim.
                }
                EXPECT_EQ(hero.health, before - (reached ? 5 : 0));
                EXPECT_EQ(random.bounds, reached ? std::vector<int>{20} : std::vector<int>{});
                EXPECT_EQ(chest_bulk::inventory(*pParty), owned);
                EXPECT_EQ(hero.mana, mana);
                EXPECT_EQ(pParty->GetFood(), food);
                EXPECT_EQ(pParty->GetGold(), gold);
                EXPECT_EQ(pParty->GetPlayingTime(), clock);
                ++rows;
            }
        }
    });
    EXPECT_EQ(rows, 16);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("native_trap_source_range_rows", rows);
}


GAME_TEST(MM8TrapConsumers, ActualNativeChestInputsCoverEveryElementDiceEndpointPerceptionBoundaryAndResistanceProtection) {
    ASSERT_NO_FATAL_FAILURE(enterAbandonedTemple(game));
    engine->config->debug.NoDamage.setValue(false);
    const bool noActors = engine->config->debug.NoActors.value();
    ScopeGuard restoreActors([&] { engine->config->debug.NoActors.setValue(noActors); });
    engine->config->debug.NoActors.setValue(true); // Declared isolated chest scene, not a cleared natural encounter.
    auto &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    hero.conditions.resetAll();
    hero.uLevel = 30;
    hero._stats[ATTRIBUTE_LUCK] = 13;
    hero.pCharacterBuffs.fill(SpellBuff{});
    hero.mm8CharacterBuffs.fill(SpellBuff{});
    pParty->pPartyBuffs.fill(SpellBuff{});
    ASSERT_GE(hero.maxSkillMastery(SKILL_PERCEPTION), MASTERY_NOVICE);
    ASSERT_EQ(hero.GetParameterBonus(hero.GetActualLuck()), 0);
    hero.setSkillValue(SKILL_TRAP_DISARM, CombinedSkillValue::novice(2));
    hero.health = hero.GetMaxHealth();
    ASSERT_TRUE(vChests[kTempleChest].Trapped());
    ASSERT_EQ(pMapTable->pInfos[engine->_currentLoadedMapId].disarmDifficulty, 1);
    ASSERT_NO_FATAL_FAILURE(standAtEventFace(game, 85));
    ASSERT_NO_FATAL_FAILURE(pressSpace(game));
    ASSERT_EQ(chestWindow(), kTempleChest); // Exact native threshold, actual disarm and ordinary UI opening.
    ASSERT_FALSE(vChests[kTempleChest].Trapped());
    ASSERT_NO_FATAL_FAILURE(chest_bulk::close(game));
    const auto expectedChest = chest_bulk::bytes(chest_bulk::wire(kTempleChest));
    hero.setSkillValue(SKILL_TRAP_DISARM, CombinedSkillValue());
    ASSERT_NO_FATAL_FAILURE(standAtEventFace(game, 85));
    ASSERT_NO_FATAL_FAILURE(pressSpace(game));
    ASSERT_EQ(chestWindow(), kTempleChest); // No separate persistent lock when the native trap bit is clear.
    ASSERT_NO_FATAL_FAILURE(chest_bulk::close(game));
    EXPECT_EQ(chest_bulk::bytes(chest_bulk::wire(kTempleChest)), expectedChest);
    const auto owned = chest_bulk::inventory(*pParty);
    const int food = pParty->GetFood();
    const int gold = pParty->GetGold();
    const int diceCount = pMapTable->pInfos[engine->_currentLoadedMapId].trapDamageD20DiceCount;
    ASSERT_GE(diceCount, 0);
    ASSERT_GT(hero.GetMaxHealth(), 5 + 20 * diceCount);
    auto variants = tapes.custom([] {
        std::vector<SpriteId> result;
        for (const auto &sprite : pSpriteObjects)
            if (sprite.uObjectDescID && sprite.spriteId >= SPRITE_TRAP_FIRE && sprite.spriteId <= SPRITE_TRAP_BODY)
                result.push_back(sprite.spriteId);
        return result;
    });
    test.startTaping();
    int rows = 0;
    for (int element = 0; element < 4; ++element) {
        for (int mode = 0; mode < 4; ++mode) { // No Perception, strict20 hit, strict21 avoid, protected resistance.
            for (bool maximum : {false, true}) {
                SCOPED_TRACE(fmt::format("element{} mode{} maximum{}", element, mode, maximum));
                ASSERT_NO_FATAL_FAILURE(standAtEventFace(game, 85));
                hero.conditions.resetAll();
                hero.timeToRecovery = 0_ticks;
                hero.health = hero.GetMaxHealth();
                // Each rearmed row explicitly starts with the same readied recipient after the prior hit recovery.
                pParty->switchToNextActiveCharacter();
                ASSERT_TRUE(hero.CanAct());
                ASSERT_TRUE(pParty->hasActiveCharacter());
                ASSERT_EQ(pParty->activeCharacterIndex(), 0);
                ASSERT_EQ(current_screen_type, SCREEN_GAME);
                const int before = hero.health;
                const int mana = hero.mana;
                hero.sResFireBase = hero.sResAirBase = hero.sResWaterBase = hero.sResBodyBase = 0;
                hero.sResFireBonus = hero.sResAirBonus = hero.sResWaterBonus = hero.sResBodyBonus = 0;
                hero.setSkillValue(SKILL_PERCEPTION, mode == 1 || mode == 2 ? CombinedSkillValue::novice(10) : CombinedSkillValue());
                if (mode == 3) {
                    // Declared effective protection source. Learned resistance-spell acquisition has its separate111-spell witness.
                    if (element == 0)
                        hero.sResFireBase = 20;
                    if (element == 1)
                        hero.sResAirBase = 20;
                    if (element == 2)
                        hero.sResWaterBase = 20;
                    if (element == 3)
                        hero.sResBodyBase = 20;
                }
                const std::array<Attribute, 4> resistance = {ATTRIBUTE_RESIST_FIRE, ATTRIBUTE_RESIST_AIR,
                    ATTRIBUTE_RESIST_WATER, ATTRIBUTE_RESIST_BODY};
                EXPECT_EQ(hero.GetActualResistance(resistance[element]), mode == 3 ? 20 : 0);
                vChests[kTempleChest].flags |= CHEST_TRAPPED; // Explicit rearmed-source fixture, original chest/event input below.
                std::vector<std::pair<int, int>> script = {{4, element}};
                for (int die = 0; die < diceCount; ++die)
                    script.emplace_back(20, maximum ? 19 : 0);
                script.emplace_back(mode == 1 || mode == 2 ? 30 : 20, mode == 1 ? 20 : mode == 2 ? 21 : 0);
                if (mode == 3) {
                    for (int attempt = 0; attempt < 4; ++attempt)
                        script.emplace_back(50, 49);
                }
                trap_consumer_test::ScriptRandom random(script);
                const bool paused = gameTimer->isPaused();
                gameTimer->setPaused(true);
                {
                    ScopedRollback<RandomEngine *> restore(&grng, &random);
                    ASSERT_NO_FATAL_FAILURE(pressSpace(game)); // Original face event, native failed disarm and explosion consumer.
                }
                gameTimer->setPaused(paused);
                EXPECT_TRUE(random.consumed());
                std::vector<int> expectedBounds;
                for (const auto &[bound, value] : script)
                    expectedBounds.push_back(bound);
                EXPECT_EQ(random.bounds, expectedBounds);
                int damage = mode == 2 ? 0 : 5 + diceCount * (maximum ? 20 : 1);
                if (mode == 3) {
                    for (int half = 0; half < 4; ++half)
                        damage /= 2;
                }
                EXPECT_EQ(hero.health, before - damage);
                EXPECT_EQ(hero.mana, mana);
                EXPECT_EQ(chestWindow(), -1);
                EXPECT_FALSE(vChests[kTempleChest].Trapped());
                EXPECT_FALSE(OpenedTelekinesis);
                EXPECT_EQ(chest_bulk::bytes(chest_bulk::wire(kTempleChest)), expectedChest);
                EXPECT_EQ(chest_bulk::inventory(*pParty), owned);
                EXPECT_EQ(pParty->GetFood(), food);
                EXPECT_EQ(pParty->GetGold(), gold);
                gameTimer->setPaused(false);
                ASSERT_NO_FATAL_FAILURE(waitForTrapEffect(game));
                ++rows;
            }
        }
    }
    test.stopTaping();
    for (SpriteId sprite : {SPRITE_TRAP_FIRE, SPRITE_TRAP_LIGHTNING, SPRITE_TRAP_COLD, SPRITE_TRAP_BODY})
        EXPECT_CONTAINS(variants.flatten(), sprite);
    EXPECT_EQ(rows, 32);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_native_trap_element_dice_protection_rows", rows);
}
