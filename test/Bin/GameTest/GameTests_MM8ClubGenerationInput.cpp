#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ClassPackTestHelpers.h"
#include "MM8FortuneArtifactTestHelpers.h"
#include "MM8GrayFaceOwnerTestHelpers.h"

#include "Engine/MM8/MM8ItemRecord.h"
#include "Engine/Objects/ItemEnumFunctions.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Timer.h"

#include "Library/Config/AnyConfigEntry.h"
#include "Utility/Sha256.h"

namespace club_generation_input {
class Option {
 public:
    Option() : _entry(engine->config->gameplay.entry("fix_mm8_clubs_generation")), _old(_entry ? _entry->string() : "") {}
    ~Option() {
        if (_entry)
            _entry->setString(_old);
    }
    void set(bool enabled) {
        if (_entry)
            _entry->setString(enabled ? "true" : "false");
    }
    void enable() {
        set(true);
    }

 private:
    AnyConfigEntry *_entry;
    std::string _old;
};

enum class Draws {
    CORPSE,
    GENERATOR,
};

class Rolls : public RandomEngine {
 public:
    Rolls(Draws draws, int goldSides, int total, int raw)
        : goldRemaining(draws == Draws::CORPSE ? 10 : 0), _draws(draws), _goldSides(goldSides), _total(total), _raw(raw) {}
    float randomFloat() override { throw Exception("Unexpected Club generation float draw"); }
    int random(int bound) override {
        if (goldRemaining) {
            if (bound != _goldSides)
                throw Exception("Original Ogre gold bound changed from {} to {}", _goldSides, bound);
            --goldRemaining;
            return 0; // Every gold die rolls one.
        }
        if (bound == 100) {
            ++_hundreds;
            return _draws == Draws::CORPSE && _hundreds == 1 ? 0 : 99; // The first roll drops the treasure. Later rolls skip enchantment and keep the corpse.
        }
        if (bound == _total && _total > 0) {
            choice = true;
            return _raw;
        }
        throw Exception("Unexpected Club generation bound {}", bound);
    }
    int peek(int bound) const override { return goldRemaining ? 0 : bound == _total ? _raw : 99; }
    void seed(int) override { throw Exception("Unexpected Club generation reseed"); }

    bool choice = false;
    int goldRemaining;

 private:
    Draws _draws;
    int _goldSides;
    int _total;
    int _raw;
    int _hundreds = 0;
};

int expectedId(bool clubs, bool fixedWeights, int tier, int raw) {
    if (!clubs)
        return 1; // Vanilla finds no candidate for a Club request and falls back to the first item.
    const int selectedWeight = raw + (fixedWeights ? 1 : 0);
    if (tier == 1)
        return selectedWeight <= 10 ? 76 : 77;
    if (tier == 2)
        return 76;
    return selectedWeight <= 2 ? 76 : 77;
}

MM8ItemRecord expectedPhysicalItem(int id) {
    MM8ItemRecord result; // MM8 zeroes the whole generated record before filling it in.
    result.setRawDword(MM8ItemDword::NUMBER, id);
    if (id == 76)
        result.setRawDword(MM8ItemDword::FLAGS, std::to_underlying(ITEM_IDENTIFIED)); // The plain Club needs no identification.
    return result;
}
} // namespace club_generation_input

GAME_TEST(MM8ClubGenerationInput, OriginalOgreDeathsPublishClubPoolsThroughActualCorpseClicksWithIndependentNativeAndWeightControls) {
    // Ogres that should drop clubs dropped a Longsword, because MM8 never generated Club treasure.
    namespace c = club_generation_input;
    c::Option clubs;
    const bool oldWeight = engine->config->gameplay.FixItemGeneration.value();
    const bool oldAlias = engine->config->gameplay.TreatClubAsMace.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixItemGeneration.setValue(oldWeight);
        engine->config->gameplay.TreatClubAsMace.setValue(oldAlias));
    ASSERT_NO_FATAL_FAILURE(mm8_owner_test::create(game));
    engine->config->debug.NoDamage.setValue(true);
    engine->config->gameplay.MM8MonsterLootRerollInGame.setValue(false);
    // The expected pools below hold only for the original item, treasure and monster tables.
    ASSERT_EQ(sha256(engine->resources()->eventsData("items.txt").str()), "4b97b46a515f115e9e869c7e6f7558f23c47db52ef4fa01e43f91c03a97a90b0");
    ASSERT_EQ(sha256(engine->resources()->eventsData("rnditems.txt").str()), "41b24ae5395036aa04336e4480c9f970a2b66943f175d0d4076825aa79fad14e");
    ASSERT_EQ(sha256(engine->resources()->eventsData("monsters.txt").str()), "2ad16c79c21670cc9b2f9eb4fd07b01991374a6fc5ab24d832de27bd89a58f43");
    ASSERT_NO_FATAL_FAILURE(mm8_owner_test::quiesceOriginalActors(game));
    game.teleportTo(pMapTable->GetMapInfo("pbp.odm"), {13858, -19595, 1}, 90);
    constexpr std::array<size_t, 5> retained = {0, 7, 12, 28, 49};
    pack_test::setOrder(retained, 0);
    for (Character &body : pParty->pCharacters) {
        body.conditions.resetAll();
        body.timeToRecovery = 0_ticks;
        body.health = body.GetMaxHealth();
        body._stats[ATTRIBUTE_MIGHT] = 255;
        body._stats[ATTRIBUTE_ACCURACY] = 255;
    }
    struct Producer { int monster, tier, goldSides, dropChance, total, firstWeight; };
    constexpr std::array producers = {Producer{31, 1, 5, 20, 15, 10}, Producer{32, 2, 7, 25, 5, 5}, Producer{33, 3, 9, 35, 4, 2}};
    int rows = 0;
    for (bool fixedClubs : {false, true}) {
        clubs.set(fixedClubs);
        for (bool fixedWeights : {false, true}) {
            engine->config->gameplay.FixItemGeneration.setValue(fixedWeights);
            for (const auto producer : producers) {
                std::vector<int> rawChoices = {0, std::min(producer.firstWeight, producer.total - 1), producer.total - 1};
                std::ranges::sort(rawChoices);
                rawChoices.erase(std::unique(rawChoices.begin(), rawChoices.end()), rawChoices.end());
                for (int raw : rawChoices) {
                    SCOPED_TRACE(fmt::format("E1 {} S17 {} monster {} tier {} raw {}", fixedClubs, fixedWeights, producer.monster, producer.tier, raw));
                    gameTimer->setPaused(false);
                    for (Actor &actor : pActors)
                        actor.aiState = Removed;
                    for (Character &member : pParty->pCharacters) {
                        member.inventory.clear();
                        member.conditions.resetAll();
                        member.timeToRecovery = 0_ticks;
                    }
                    const Vec3f forward(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
                    Actor *target = game.spawnMonster(pParty->pos + forward * 300, static_cast<MonsterId>(producer.monster), SPAWN_DUMMY);
                    ASSERT_NE(target, nullptr);
                    const int actor = target->id;
                    ASSERT_EQ(target->monsterInfo.treasureType, RANDOM_ITEM_CLUB);
                    ASSERT_EQ(target->monsterInfo.treasureLevel, static_cast<ItemTreasureLevel>(producer.tier));
                    ASSERT_EQ(target->monsterInfo.goldDiceRolls, 10);
                    ASSERT_EQ(target->monsterInfo.goldDiceSides, producer.goldSides);
                    ASSERT_EQ(target->monsterInfo.treasureDropChance, producer.dropChance);
                    target->hp = target->monsterInfo.hp = 1; // One hit kills, and no blow misses.
                    target->monsterInfo.ac = 0;
                    target->attributes &= ~ACTOR_HAS_ITEM;
                    target->carriedItemId = ITEM_NULL;
                    for (Item &item : target->items)
                        item.Reset();
                    game.pointMouseAtActor(actor);
                    for (int frame = 0; frame < 600 && pActors[actor].aiState != Dead; ++frame) {
                        game.pressAndReleaseKey(PlatformKey::KEY_A);
                        game.tick();
                    }
                    ASSERT_EQ(pActors[actor].aiState, Dead);
                    for (int frame = 0; frame < 1000 && std::ranges::any_of(pParty->pCharacters,
                        [](const Character &member) { return member.timeToRecovery != 0_ticks; }); ++frame)
                        game.tick();
                    ASSERT_TRUE(std::ranges::all_of(pParty->pCharacters, [](const Character &member) { return member.timeToRecovery == 0_ticks; }));
                    const int recipient = raw == 0 ? 0 : 4;
                    if (!pParty->hasActiveCharacter() || pParty->activeCharacterIndex() != recipient) {
                        game.pressAndReleaseKey(recipient == 0 ? PlatformKey::KEY_DIGIT_1 : PlatformKey::KEY_DIGIT_5);
                        game.tick(); // The digit of the member who is already active would open the character screen.
                    }
                    ASSERT_EQ(pParty->activeCharacterIndex(), recipient);
                    ASSERT_NO_FATAL_FAILURE(artifact_test::pointAtCorpse(game, actor));
                    ASSERT_EQ(pParty->activeCharacterIndex(), recipient);
                    auto owners = tapes.custom([] { return ore_test::ownedItems(*pParty); });
                    auto gold = tapes.gold();
                    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
                    auto artifacts = tapes.custom([] { return pParty->mm8GeneratedArtifacts; });
                    auto corpse = actorTapes.aiState(actor);
                    c::Rolls rolls(c::Draws::CORPSE, producer.goldSides, producer.total, raw);
                    {
                        gameTimer->setPaused(true); // Keeps world updates from drawing the scripted rolls.
                        ScopedRollback<RandomEngine *> random(&grng, &rolls);
                        test.startTaping();
                        game.tick();
                        game.pressAndReleaseButton(BUTTON_LEFT);
                        game.tick(2);
                        test.stopTaping();
                    }
                    auto expectedOwners = owners.front();
                    expectedOwners[retained[recipient]].push_back(c::expectedPhysicalItem(c::expectedId(fixedClubs, fixedWeights, producer.tier, raw)));
                    EXPECT_EQ(rolls.goldRemaining, 0);
                    EXPECT_EQ(rolls.choice, fixedClubs);
                    EXPECT_EQ(owners.back(), expectedOwners);
                    EXPECT_EQ(gold.delta(), 10);
                    EXPECT_EQ(held, tape(ITEM_NULL));
                    EXPECT_EQ(corpse, tape(Dead));
                    EXPECT_EQ(artifacts.size(), 1u);
                    ++rows;
                }
            }
        }
    }
    EXPECT_EQ(rows, 32);
    gameTimer->setPaused(false);

    // No Ogre drops Club treasure of level four to six, so those levels are generated directly.
    int tailRows = 0;
    game.runGameRoutine([&] {
        clubs.enable();
        for (bool fixedWeights : {false, true}) {
            engine->config->gameplay.FixItemGeneration.setValue(fixedWeights);
            for (int tier : {4, 5, 6}) {
                const int total = tier == 4 ? 2 : 0;
                const std::vector<int> choices = total ? std::vector<int>{0, total - 1} : std::vector<int>{0};
                for (int raw : choices) {
                    SCOPED_TRACE(fmt::format("S17 {} tier {} raw {}", fixedWeights, tier, raw));
                    c::Rolls rolls(c::Draws::GENERATOR, 0, total, raw);
                    ScopedRollback<RandomEngine *> random(&grng, &rolls);
                    Item item;
                    pItemTable->generateItem(static_cast<ItemTreasureLevel>(tier), RANDOM_ITEM_CLUB, &item);
                    const int id = tier == 4 && (raw > 0 || fixedWeights) ? 77 : 76;
                    EXPECT_EQ(item.itemId, static_cast<ItemId>(id));
                    EXPECT_EQ(rolls.choice, total != 0);
                    ++tailRows;
                }
            }
        }
    });
    EXPECT_EQ(tailRows, 8);

    // The loaded skill tag decides what counts as a club, and the loaded weights decide the draw.
    game.runGameRoutine([&] {
        auto &items = pItemTable->items;
        ScopedRollback restore76(&items[static_cast<ItemId>(76)], items[static_cast<ItemId>(76)]);
        ScopedRollback restore77(&items[static_cast<ItemId>(77)], items[static_cast<ItemId>(77)]);
        ScopedRollback restore300(&items[static_cast<ItemId>(300)], items[static_cast<ItemId>(300)]);
        items[static_cast<ItemId>(76)].skill = SKILL_MACE;
        items[static_cast<ItemId>(77)].skill = SKILL_MISC;
        auto &custom = items[static_cast<ItemId>(300)];
        custom.type = ITEM_TYPE_SINGLE_HANDED;
        custom.skill = SKILL_CLUB;
        custom.rarity = RARITY_COMMON;
        clubs.enable();
        for (int weight : {7, 0}) {
            custom.uChanceByTreasureLvl[ITEM_TREASURE_LEVEL_1] = weight;
            for (bool alias : {false, true}) {
                SCOPED_TRACE(fmt::format("weight {} alias {}", weight, alias));
                engine->config->gameplay.TreatClubAsMace.setValue(alias);
                c::Rolls rolls(c::Draws::GENERATOR, 0, weight, weight ? weight - 1 : 0);
                ScopedRollback<RandomEngine *> random(&grng, &rolls);
                Item generated;
                pItemTable->generateItem(ITEM_TREASURE_LEVEL_1, RANDOM_ITEM_CLUB, &generated);
                EXPECT_EQ(generated.itemId, static_cast<ItemId>(300));
                EXPECT_EQ(rolls.choice, weight != 0);
                EXPECT_EQ(items[static_cast<ItemId>(76)].skill, SKILL_MACE);
                EXPECT_EQ(items[static_cast<ItemId>(77)].skill, SKILL_MISC);
            }
        }
    });
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_original_Ogre_deaths_and_corpse_clicks", rows);
    testing::Test::RecordProperty("retained_loot_recipients", 2);
    testing::Test::RecordProperty("explicit_custom_tag_weight_method_controls", 4);
    testing::Test::RecordProperty("non_Ogre_tier4_to6_method_controls", tailRows);
}
