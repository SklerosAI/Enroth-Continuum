#include <algorithm>
#include <array>
#include <cstdlib>
#include <optional>
#include <string>
#include <tuple>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "MM8FortuneArtifactTestHelpers.h"
#include "Application/GameConfig.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/Objects/Character.h"
#include "Engine/Party.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Timer.h"
#include "Engine/MM8/MM8ArtifactCollection.h"
#include "Engine/Mods/PrivateMods.h"
#include "Engine/Objects/ItemEnumFunctions.h"
#include "Engine/Tables/ItemTable.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/ItemGrid.h"
#include "Media/Audio/SoundList.h"
#include "Utility/ScopedRollback.h"
#include "Utility/ScopeGuard.h"

namespace {
class Flag {
 public:
    explicit Flag(const char *name) : _name(name) {
        if (const char *value = std::getenv(name)) _previous = value;
        ::setenv(name, "1", 1);
    }
    ~Flag() {
        if (_previous) ::setenv(_name, _previous->c_str(), 1);
        else ::unsetenv(_name);
    }
 private:
    const char *_name;
    std::optional<std::string> _previous;
};

class MinimumRandom final : public RandomEngine {
 public:
    float randomFloat() override { return 0; }
    int random(int) override { return 0; }
    int peek(int) const override { return 0; }
    void seed(int) override {}
};

void safeSite(EngineController &game) {
    engine->config->debug.NoActors.setValue(true);
    game.teleportTo(pMapTable->GetMapInfo("pbp.odm"), Vec3f(13858, -19595, 1), 90); // Declared native-map placement.
    engine->config->debug.NoActors.setValue(false);
    ASSERT_TRUE(pActors.empty());
}

void settle(EngineController &game) {
    game.goToGame();
    for (int frame = 0; frame < 600 && pParty->pCharacters[0].timeToRecovery > 0_ticks; ++frame)
        game.tick();
    ASSERT_EQ(pParty->pCharacters[0].timeToRecovery, 0_ticks);
}

Item physical(ItemId id, int padding) {
    Item item;
    mm8::setItemIdIntoNull(&item, id, std::to_underlying(ITEM_IDENTIFIED));
    item.mm8RawRecord->setRawByte(MM8ItemByte::PADDING, padding);
    return item;
}

void prepareInspector(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game, CLASS_MM8_CLERIC));
    ASSERT_NO_FATAL_FAILURE(safeSite(game));
    engine->config->debug.AllMagic.setValue(false);
    auto &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    hero.setSkillValue(SKILL_MIND, CombinedSkillValue(1, MASTERY_NOVICE));
    hero.setSpellKnown(SPELL_MIND_TELEPATHY);
    hero._stats[ATTRIBUTE_MIGHT] = 200;
    hero._stats[ATTRIBUTE_ACCURACY] = 200;
    ASSERT_EQ(hero.getActualSkillValue(SKILL_MIND), CombinedSkillValue(1, MASTERY_NOVICE));
}

int target(EngineController &game, bool carried, bool artifact = false) {
    for (Actor &actor : pActors) actor.aiState = Removed;
    pParty->pCharacters[0].inventory.clear();
    const Vec3f forward(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    Actor *actor = game.spawnMonster(pParty->pos + forward * 300, static_cast<MonsterId>(4), SPAWN_DUMMY);
    ASSERT_NE(actor, nullptr);
    actor->hp = actor->monsterInfo.hp = 1; // Declared combat/drop eligibility, not a natural encounter acquisition.
    actor->monsterInfo.ac = 0;
    actor->attributes &= ~ACTOR_HAS_ITEM;
    actor->carriedItemId = carried ? static_cast<ItemId>(1) : ITEM_NULL;
    for (Item &item : actor->items) item.Reset();
    if (!artifact) {
        actor->items[0] = physical(static_cast<ItemId>(2), 139); // Separate stolen physical owners, never random outputs.
        actor->items[1] = physical(static_cast<ItemId>(3), 217);
    }
    actor->monsterInfo.goldDiceRolls = 1;
    actor->monsterInfo.goldDiceSides = 6;
    actor->monsterInfo.treasureDropChance = 100;
    actor->monsterInfo.treasureLevel = artifact ? ITEM_TREASURE_LEVEL_6 : ITEM_TREASURE_LEVEL_1;
    actor->monsterInfo.treasureType = artifact ? RANDOM_ITEM_ANY : RANDOM_ITEM_SWORD;
    return actor->id;
}

void inspect(EngineController &game, int id) {
    ASSERT_NO_FATAL_FAILURE(settle(game));
    auto &hero = pParty->pCharacters[0];
    hero.mana = 30; // Exact independent cast-funds fixture.
    game.castSpell(0, SPELL_MIND_TELEPATHY);
    game.tick();
    ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
    game.pointMouseAtActor(id);
    ASSERT_EQ(engine->PickMouseForTargeting().pid, Pid::actor(id));
    MinimumRandom minimum;
    ScopedRollback<RandomEngine *> rng(&grng, &minimum);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick(2);
    ASSERT_TRUE(pActors[id].ActorHasItem());
    EXPECT_EQ(pActors[id].items[3].goldAmount, 1); // Independent one-die/minimum-face fixture.
    EXPECT_EQ(hero.mana, 29);
}

void kill(EngineController &game, int id) {
    ASSERT_NO_FATAL_FAILURE(settle(game));
    game.pointMouseAtActor(id);
    for (int frame = 0; frame < 300 && !pActors[id].IsNotAlive(); ++frame) {
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
    }
    for (int frame = 0; frame < 100 && pActors[id].aiState != Dead; ++frame) game.tick();
    ASSERT_EQ(pActors[id].aiState, Dead); // No direct Die, HP rewrite or forged corpse reward.
}

void loot(EngineController &game, int id) {
    ASSERT_NO_FATAL_FAILURE(artifact_test::pointAtCorpse(game, id));
    gameTimer->setPaused(true); // Isolate this ordinary click from unrelated world RNG, as the existing corpse controls do.
    MM_AT_SCOPE_EXIT(gameTimer->setPaused(false));
    MinimumRandom minimum;
    ScopedRollback<RandomEngine *> rng(&grng, &minimum);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick(2);
    ASSERT_FALSE(monsterLootPopupOpen()); // Inspected corpses retain their native path even with Fortune enabled.
    ASSERT_EQ(pActors[id].aiState, Removed);
}
} // namespace

GAME_TEST(MM8GrayFaceItemActions, ClubSwingRequestsMaceSoundOnlyWithFixAndKeepsOtherWeaponAndBrokenHandRequests) {
    const bool initial = engine->config->gameplay.FixMM8ClubSound.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8ClubSound.setValue(initial));
    const bool remap = engine->config->gameplay.TreatClubAsMace.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.TreatClubAsMace.setValue(remap));
    engine->config->gameplay.TreatClubAsMace.setValue(false); // Exercise the real Club branch rather than the optional skill remap.
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    ASSERT_NO_FATAL_FAILURE(safeSite(game));
    auto &hero = pParty->pCharacters[0];
    auto sounds = tapes.sounds(); // One CALL_PLAY_SOUND observer per test, retained across recording scopes.
    const auto soundsAfter = [&](size_t first) {
        auto values = sounds.flatten();
        values.erase(values.begin(), values.begin() + first);
        return values;
    };
    ItemId club = ITEM_NULL;
    for (Skill skill : {SKILL_CLUB, SKILL_MACE, SKILL_STAFF}) {
        ItemId id = ITEM_NULL;
        for (int native = 1; native <= 151; ++native) {
            const auto candidate = static_cast<ItemId>(native);
            if (pItemTable->items[candidate].skill == skill && isWeapon(pItemTable->items[candidate].type)) {
                id = candidate;
                break;
            }
        }
        ASSERT_NE(id, ITEM_NULL); // Native definition/physical equipment setup; no synthetic skill assignment to a weapon.
        if (skill == SKILL_CLUB) club = id;
        if (mm8::nativeSkill(skill)) hero.setSkillValue(skill, CombinedSkillValue(10, MASTERY_MASTER));
        for (bool fixed : {true, false}) {
            for (bool broken : {false, true}) {
                SCOPED_TRACE(fmt::format("skill={} fixed={} broken={}", std::to_underlying(skill), fixed, broken));
                engine->config->gameplay.FixMM8ClubSound.setValue(fixed);
                ASSERT_NO_FATAL_FAILURE(settle(game));
                hero.inventory.clear();
                Item item = physical(id, 173);
                if (broken) item.SetBroken();
                ASSERT_TRUE(hero.inventory.tryEquip(ITEM_SLOT_MAIN_HAND, item, {id, pItemTable->itemSizes[id]}));
                test.startTaping();
                game.tick(); // Empty recorded frame separates identical requests from the previous action.
                const size_t soundStart = sounds.flatten().size();
                game.pressAndReleaseKey(PlatformKey::KEY_A); // Actual weapon action; these isolated swings have no target.
                game.tick();
                const SoundId expected = broken || skill == SKILL_STAFF ? SOUND_swing_with_blunt_weapon01 : SOUND_swing_with_blunt_weapon03;
                if (!broken && skill == SKILL_CLUB && !fixed)
                    EXPECT_FALSE(soundsAfter(soundStart).contains(expected));
                else
                    EXPECT_CONTAINS(soundsAfter(soundStart), expected);
                EXPECT_GT(hero.timeToRecovery, 0_ticks); // Off silences only the request, not the action.
                test.stopTaping();
            }
        }
    }
    for (bool fixed : {true, false}) {
        engine->config->gameplay.FixMM8ClubSound.setValue(fixed);
        ASSERT_NO_FATAL_FAILURE(settle(game));
        hero.inventory.clear();
        const Item item = physical(club, 173);
        ASSERT_TRUE(hero.inventory.tryEquip(ITEM_SLOT_MAIN_HAND, item, {club, pItemTable->itemSizes[club]}));
        hero._stats[ATTRIBUTE_MIGHT] = 200;
        hero._stats[ATTRIBUTE_ACCURACY] = 200;
        const Vec3f forward(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
        Actor *victim = game.spawnMonster(pParty->pos + forward * 200, static_cast<MonsterId>(4), SPAWN_DUMMY);
        ASSERT_NE(victim, nullptr);
        const int id = victim->id;
        victim->hp = 1000;
        victim->monsterInfo.ac = 0;
        game.pointMouseAtActor(id);
        auto hp = actorTapes.hp(id);
        test.startTaping();
        game.tick();
        const size_t soundStart = sounds.flatten().size();
        for (int frame = 0; frame < 300 && pActors[id].hp == 1000; ++frame) {
            game.pressAndReleaseKey(PlatformKey::KEY_A);
            game.tick();
        }
        EXPECT_LT(hp.back(), 1000); // The same sound policy reaches a real contact hit, not only an air swing.
        if (fixed) EXPECT_CONTAINS(soundsAfter(soundStart), SOUND_swing_with_blunt_weapon03);
        else EXPECT_FALSE(soundsAfter(soundStart).contains(SOUND_swing_with_blunt_weapon03));
        test.stopTaping();
        pActors[id].aiState = Removed;
    }
    hero.inventory.clear();
    ASSERT_NO_FATAL_FAILURE(settle(game));
    test.startTaping();
    game.tick();
    const size_t soundStart = sounds.flatten().size();
    game.pressAndReleaseKey(PlatformKey::KEY_A);
    game.tick();
    EXPECT_CONTAINS(soundsAfter(soundStart), SOUND_swing_with_blunt_weapon01); // Empty-hand fallback stays independent of the club option.
    test.stopTaping();
}

GAME_TEST(MM8GrayFaceItemActions, ActualTelepathyThenCombatDeathRetainsGoldAndPhysicalOwnersWhileFixDefersRandomTreasure) {
    const bool initial = engine->config->gameplay.FixMM8TelepathyLoot.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8TelepathyLoot.setValue(initial));
    ASSERT_NO_FATAL_FAILURE(prepareInspector(game));
    for (bool fixed : {true, false}) {
        for (bool carried : {false, true}) {
            SCOPED_TRACE(fixed);
            SCOPED_TRACE(carried);
            engine->config->gameplay.FixMM8TelepathyLoot.setValue(fixed);
            const int id = target(game, carried);
            pParty->SetGold(1000);
            const std::array stolen = {ore_test::nativeItem(pActors[id].items[0]), ore_test::nativeItem(pActors[id].items[1])};
            ASSERT_NO_FATAL_FAILURE(inspect(game, id));
            EXPECT_EQ(pActors[id].items[2].itemId == ITEM_NULL, fixed);
            const auto earlyTreasure = ore_test::nativeItem(pActors[id].items[2]);
            ASSERT_NO_FATAL_FAILURE(inspect(game, id)); // Reinspection cannot generate another cached item or gold owner.
            EXPECT_EQ(ore_test::nativeItem(pActors[id].items[2]), earlyTreasure);
            EXPECT_EQ(pParty->GetGold(), 1000);
            ASSERT_NO_FATAL_FAILURE(kill(game, id));
            ASSERT_NO_FATAL_FAILURE(loot(game, id));
            EXPECT_EQ(pParty->GetGold(), 1001);
            const auto &bag = pParty->pCharacters[0].inventory;
            EXPECT_EQ(std::ranges::distance(bag.entries()), carried || fixed ? 3 : 2);
            for (const auto &raw : stolen)
                EXPECT_TRUE(std::ranges::any_of(bag.entries(), [&](const auto entry) { return ore_test::nativeItem(*entry) == raw; }));
            if (carried) EXPECT_EQ(ore_test::countItem(*pParty, static_cast<ItemId>(1)), 1);
            const auto owned = ore_test::ownedItems(*pParty);
            game.pressAndReleaseButton(BUTTON_LEFT);
            game.tick(2); // Repeated ordinary corpse input cannot pay gold or transfer any physical record twice.
            EXPECT_EQ(pParty->GetGold(), 1001);
            EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
        }
    }
}

GAME_TEST(MM8GrayFaceItemActions, InspectedCorpseLateArtifactUsesRealGeneratorAndCollectionAcquisitionWithFortuneEnabled) {
    Flag artifacts("ENROTH_MM8_ALL_ARTIFACTS");
    Flag fortune("ENROTH_MM8_MONSTER_LOOT_REROLL");
    const bool initial = engine->config->gameplay.FixMM8TelepathyLoot.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8TelepathyLoot.setValue(initial));
    engine->config->gameplay.FixMM8TelepathyLoot.setValue(true);
    ASSERT_NO_FATAL_FAILURE(prepareInspector(game));
    ASSERT_TRUE(mm8::mods::allArtifactsEnabled(GameTitle::MM8));
    ASSERT_TRUE(mm8::mods::monsterLootRerollEnabled(GameTitle::MM8));
    mm8::initializeArtifactCollection(pParty);
    const auto before = pParty->mm8ArtifactCollection;
    const auto available = std::ranges::find(before.collected, false);
    ASSERT_NE(available, before.collected.end());
    const int expected = 500 + (available - before.collected.begin()); // Minimum native available-artifact index, not a forged output.
    const int id = target(game, false, true);
    const auto offers = pParty->mm8Fortune.offers;
    pParty->SetGold(1000);
    ASSERT_NO_FATAL_FAILURE(inspect(game, id));
    EXPECT_EQ(pActors[id].items[2].itemId, ITEM_NULL);
    EXPECT_EQ(pParty->mm8ArtifactCollection, before);
    ASSERT_NO_FATAL_FAILURE(kill(game, id));
    ASSERT_NO_FATAL_FAILURE(loot(game, id));
    EXPECT_EQ(ore_test::countItem(*pParty, static_cast<ItemId>(expected)), 1);
    EXPECT_EQ(pParty->GetGold(), 1001);
    auto collected = before;
    collected.collected[expected - 500] = true;
    EXPECT_EQ(pParty->mm8ArtifactCollection, collected);
    EXPECT_TRUE(pParty->mm8GeneratedArtifacts[expected - 500]);
    EXPECT_EQ(pParty->mm8Fortune.offers, offers); // This ordinary native path never fabricates a Fortune receipt.
    const auto owned = ore_test::ownedItems(*pParty);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick(2);
    EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
    EXPECT_EQ(pParty->mm8ArtifactCollection, collected);
    EXPECT_EQ(pParty->GetGold(), 1001);
}

GAME_TEST(MM8GrayFaceItemActions, RecoveringMemberCantReadScroll) {
    // A member who was still recovering from an attack could read a spell scroll.
    constexpr ItemId featherFall = static_cast<ItemId>(312);
    for (const auto &[fixed, recovering] : {std::pair{true, true}, std::pair{false, true}, std::pair{true, false}}) {
        SCOPED_TRACE(fixed);
        SCOPED_TRACE(recovering);
        test.prepareForNextTest();
        engine->config->gameplay.FixMM8InactiveScrollReaders.setValue(fixed);
        auto status = tapes.statusBar();
        auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
        auto feather = tapes.custom([] { return pParty->FeatherFallActive(); });
        auto mana = charTapes.mp(0);
        ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
        ASSERT_NO_FATAL_FAILURE(safeSite(game));
        ASSERT_NO_FATAL_FAILURE(settle(game));
        ASSERT_EQ(mm8::spellForScroll(featherFall), SPELL_AIR_FEATHER_FALL);
        auto &hero = pParty->pCharacters[0];
        hero.inventory.clear();
        Item scroll;
        mm8::setItemIdIntoNull(&scroll, featherFall, std::to_underlying(ITEM_IDENTIFIED));
        ASSERT_TRUE(hero.inventory.add(Pointi(0, 0), scroll));
        test.startTaping();
        game.tick();
        if (recovering) {
            game.pressAndReleaseKey(PlatformKey::KEY_A); // The hero swings at the air.
            game.tick();
        }
        game.goToInventory(0);
        game.pressAndReleaseButton(BUTTON_LEFT, characterInventoryGridOrigin(GameTitle::MM8) + Pointi(16, 16));
        game.tick();
        ASSERT_EQ(pParty->pPickedItem.itemId, featherFall);
        ASSERT_EQ(hero.timeToRecovery > 0_ticks, recovering);
        game.pressAndReleaseButton(BUTTON_RIGHT, mm8HudPortraitPosition(0) + Pointi(31, 40));
        game.tick();
        if (!fixed || !recovering)
            game.tick(); // A scroll that was read casts on the next frame.
        test.stopTaping();
        if (fixed && recovering) {
            EXPECT_EQ(held, tape(ITEM_NULL, featherFall));
            EXPECT_EQ(feather, tape(false));
            EXPECT_CONTAINS(status, localization->str(LSTR_PLAYER_IS_NOT_ACTIVE));
        } else {
            EXPECT_EQ(held, tape(ITEM_NULL, featherFall, ITEM_NULL));
            EXPECT_EQ(feather, tape(false, true));
            EXPECT_MISSES(status, localization->str(LSTR_PLAYER_IS_NOT_ACTIVE));
        }
        EXPECT_EQ(mana, tape(mana.front()));
    }
}

GAME_TEST(MM8GrayFaceItemActions, CorpseLootSkipsTheZeroWeightLongsword) {
    // Tier-four corpse loot could give the party a Longsword with no chance to spawn.
    constexpr ItemId longsword = static_cast<ItemId>(1);
    constexpr ItemId saber = static_cast<ItemId>(2);
    const bool initial = engine->config->gameplay.FixItemGeneration.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixItemGeneration.setValue(initial));
    const bool rerolls = engine->config->gameplay.MM8MonsterLootRerollInGame.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.MM8MonsterLootRerollInGame.setValue(rerolls));
    engine->config->gameplay.MM8MonsterLootRerollInGame.setValue(false);
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game));
    ASSERT_NO_FATAL_FAILURE(safeSite(game));
    for (bool fixed : {false, true}) {
        SCOPED_TRACE(fixed);
        engine->config->gameplay.FixItemGeneration.setValue(fixed);
        pParty->pCharacters[0].inventory.clear();
        const Vec3f forward(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
        Actor *corpse = game.spawnMonster(pParty->pos + forward * 180, static_cast<MonsterId>(4), SPAWN_DUMMY);
        corpse->aiState = Dead;
        corpse->UpdateAnimation();
        corpse->monsterInfo.goldDiceRolls = 0;
        corpse->monsterInfo.treasureDropChance = 100;
        corpse->monsterInfo.treasureLevel = ITEM_TREASURE_LEVEL_4;
        corpse->monsterInfo.treasureType = RANDOM_ITEM_ANY;
        const int id = corpse->id;
        ASSERT_NO_FATAL_FAILURE(artifact_test::pointAtCorpse(game, id));

        auto lootItems = tapes.custom([=] {
            return std::array{ore_test::countItem(*pParty, longsword), ore_test::countItem(*pParty, saber)};
        });
        auto corpseState = actorTapes.aiState(id);
        test.startTaping();
        game.tick();
        gameTimer->setPaused(true);
        {
            MinimumRandom minimum;
            ScopedRollback<RandomEngine *> rng(&grng, &minimum);
            game.pressAndReleaseButton(BUTTON_LEFT);
            game.tick();
            if (corpseState.back() == Dead)
                game.tick();
        }
        gameTimer->setPaused(false);
        test.stopTaping();
        EXPECT_EQ(corpseState, tape(Dead, Removed));
        EXPECT_EQ(lootItems, tape(std::array{0, 0}, std::array{fixed ? 0 : 1, fixed ? 1 : 0}));
    }
}
