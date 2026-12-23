#include <algorithm>
#include <cctype>
#include <sstream>
#include <string>
#include <tuple>

#include "Testing/Game/GameTest.h"
#include "MM8ItemContinuationTestHelpers.h"
#include "MM8PassiveEffectsTestHelpers.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8Portraits.h"
#include "Engine/Spells/MM8RacialSpells.h"
#include "Engine/PriceCalculator.h"
#include "Engine/Resources/ResourceManager.h"
#include "GUI/UI/Houses/Shops.h"

namespace it = item_continuation_test;

GAME_TEST(MM8ItemContinuation, HardeningInputSurvivesTheRealBreakAllConsumerWithNativeRefusalComparison) {
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(it::create(game));
        ASSERT_NO_FATAL_FAILURE(it::harden(game));
        ASSERT_NO_FATAL_FAILURE(it::hardeningRefusal(game, fixed));
        ASSERT_NO_FATAL_FAILURE(it::hardenArtifact(game, true));
        ASSERT_NO_FATAL_FAILURE(it::hardenArtifact(game, false));
    }
}

GAME_TEST(MM8ItemContinuation, PotionAndBookRechargeLowerFullWandsConserveRefusalsAndFeedActualWandInput) {
    ASSERT_NO_FATAL_FAILURE(it::create(game));
    ASSERT_NO_FATAL_FAILURE(it::recharge(game));
    EXPECT_EQ(it::tagged(0, it::potionWandTag)->numCharges, 6);
    EXPECT_EQ(it::tagged(0, it::potionWandTag)->maxCharges, 7);
    EXPECT_EQ(it::tagged(0, it::spellWandTag)->numCharges, 8);
    EXPECT_EQ(it::tagged(0, it::spellWandTag)->maxCharges, 9);
}

GAME_TEST(MM8ItemContinuation, SevenPermanentPotionsUseIndependentRetainedReceiptsAndNativeRepeatComparison) {
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(it::create(game));
        ASSERT_NO_FATAL_FAILURE(it::permanent(game, fixed));
    }
}

namespace water_item_test {
Vec3f openWater() {
    // Reuse the accepted original-terrain deep-water fixture, not a supplied plane or manually set drowning flag.
    for (int y = 1; y < 127; ++y) {
        for (int x = 1; x < 127; ++x) {
            bool open = true;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx)
                    open = open && pOutdoor->pTerrain.isWaterByGrid(Pointi(x + dx, y + dy));
            if (open) {
                const Vec2i corner = gridToWorld(Pointi(x, y));
                const Vec3f pos(corner.x + 256, corner.y - 256, 0);
                return Vec3f(pos.x, pos.y, pOutdoor->pTerrain.heightByPos(pos));
            }
        }
    }
    return Vec3f();
}

void legalBody(EngineController &game, ItemId id, Vec3f land) {
    game.goToGame();
    pParty->pos = land;
    pParty->uFallStartZ = land.z;
    pParty->velocity = Vec3f();
    pParty->bFlying = false;
    pParty->uFlags &= ~(PARTY_FLAG_WATER_DAMAGE | PARTY_FLAG_BURNING | PARTY_FLAG_STANDING_ON_WATER |
        PARTY_FLAG_LANDING | PARTY_FLAG_JUMPING);
    game.tick(2);
    game.goToInventory(0);
    pParty->takeHoldingItem();
    auto &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    hero.mm8ClassForm.reset();
    hero.mm8Appearance.reset();
    const auto &definition = pItemTable->items[id];
    const bool needsSkill = isWeapon(definition.type) || definition.type == ITEM_TYPE_ARMOUR || definition.type == ITEM_TYPE_SHIELD;
    bool legal = false;
    for (int cls = 0; cls < 16 && !legal; ++cls) {
        hero.classType = *mm8::engineClass(cls);
        for (int face = 0; face < mm8::kClassFaceCount; ++face) {
            const int body = mm8::portraitRules().nativeClasses[face];
            if (body != cls && body != (cls & ~1))
                continue;
            hero.uCurrentFace = face;
            if (hero.CanEquip_RaceAndAlignmentCheck(id) && (!needsSkill || hero.maxSkillMastery(definition.skill) != MASTERY_NONE)) {
                legal = true;
                break;
            }
        }
    }
    ASSERT_TRUE(legal); // Declared legal native class/body prerequisites, not natural acquisition or promotion.
    for (int native = 0; native < 39; ++native)
        hero.setSkillValue(*mm8::engineSkill(native), CombinedSkillValue::none());
    hero.setSkillValue(SKILL_MISC, CombinedSkillValue::novice());
    hero.setSkillValue(SKILL_CLUB, CombinedSkillValue::novice());
    if (needsSkill)
        hero.setSkillValue(definition.skill, CombinedSkillValue::novice());
    hero.conditions.resetAll();
    hero.pCharacterBuffs.fill(SpellBuff{});
    hero.mm8CharacterBuffs.fill(SpellBuff{});
    pParty->pPartyBuffs.fill(SpellBuff{});
    hero._stats.fill(13);
    hero._statBonuses.fill(0);
    hero.uLevel = 10; // Resource and resistance fixture, not earned progression.
    hero.uBirthYear = pParty->uCurrentYear - 20;
    hero.sAgeModifier = 0;
    hero.sResFireBase = hero.sResFireBonus = 0;
    hero.sResWaterBase = hero.sResWaterBonus = 0;
    hero.health = hero.GetMaxHealth();
    hero.mana = hero.GetMaxMana();
    GameUI_ReloadPlayerPortraits(0, hero.uCurrentFace);
    game.goToGame();
}
} // namespace water_item_test

GAME_TEST(MM8WaterEquipmentProbe, Native528AndWaterWalkingProtectRealHazardsWhileForeign516CannotBorrowImmunity) {
    const bool oldDamage = engine->config->debug.NoDamage.value();
    const bool oldActors = engine->config->debug.NoActors.value();
    const bool oldWater = engine->config->gameplay.FixMM8WaterDamage.value();
    auto *random = application->component<EngineRandomComponent>();
    const auto oldRandom = random->captureGameplayState();
    MM_AT_SCOPE_EXIT(engine->config->debug.NoDamage.setValue(oldDamage); engine->config->debug.NoActors.setValue(oldActors);
        engine->config->gameplay.FixMM8WaterDamage.setValue(oldWater); random->setType(oldRandom.type); random->restoreGameplayState(oldRandom));
    engine->config->debug.NoActors.setValue(false);
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game, CLASS_MM8_KNIGHT));
    // The shared creation helper enables protection for its own scenarios. This real hazard must receive damage.
    engine->config->debug.NoDamage.setValue(false);
    for (Actor &actor : pActors)
        actor.aiState = Removed;
    const Vec3f land = pParty->pos;
    Vec3f water = water_item_test::openWater();
    ASSERT_NE(water, Vec3f());
    if (engine->config->gameplay.FixMM8OutdoorLiquidFloor.value())
        water.z -= 60; // This fixture starts standing in the water rather than falling to its native floor.
    ItemId ordinary = ITEM_NULL;
    for (ItemId id : pItemTable->items.indices()) {
        const auto &definition = pItemTable->items[id];
        if (std::to_underlying(id) <= 151 && definition.rarity == RARITY_COMMON &&
            definition.type >= ITEM_TYPE_ARMOUR && definition.type <= ITEM_TYPE_AMULET &&
            pItemTable->specialEnchantments[ITEM_ENCHANTMENT_OF_WATER_WALKING].chanceByItemType[definition.type] > 0) {
            ordinary = id;
            break;
        }
    }
    ASSERT_NE(ordinary, ITEM_NULL);
    int rows = 0;
    for (bool fixed : {false, true}) {
        engine->config->gameplay.FixMM8WaterDamage.setValue(fixed);
        for (int source : {528, 516, std::to_underlying(ordinary)}) {
            for (int state : {0, 1, 2}) { // Functional worn, broken worn, backpack.
                SCOPED_TRACE(fmt::format("fixed{} source{} state{}", fixed, source, state));
                const auto id = static_cast<ItemId>(source);
                ASSERT_NO_FATAL_FAILURE(water_item_test::legalBody(game, id, land));
                auto &hero = pParty->pCharacters[0];
                Item item = effect_test::nativeItem(id); // Synthetic native source acquisition with real equip below.
                if (id == ordinary)
                    item.specialEnchantment = ITEM_ENCHANTMENT_OF_WATER_WALKING;
                if (state == 2) {
                    ASSERT_TRUE(hero.inventory.tryAdd(item));
                } else {
                    ASSERT_NO_FATAL_FAILURE(passive_test::equip(game, item));
                    if (state == 1)
                        hero.inventory.find(id)->SetBroken(); // Declared inactive source state.
                }
                ASSERT_FALSE(mm8::partyLevitates());
                EXPECT_EQ(hero.GetActualLuck(), 13);
                hero.health = hero.GetMaxHealth();
                hero.mana = hero.GetMaxMana();
                const int health = hero.health;
                const int mana = hero.mana;
                const int nominal = hero.GetMaxHealth() / 10;
                ASSERT_GT(nominal, 0);
                ASSERT_LT(nominal, 16);
                const bool protectedSource = state == 0 && (source == 528 || id == ordinary);
                const auto owned = ore_test::ownedItems(*pParty);
                const auto skill = hero.getSkillValue(pItemTable->items[id].skill);
                const Time before = pParty->GetPlayingTime();
                random->setType(RANDOM_ENGINE_SEQUENTIAL);
                random->restoreGameplayState({RANDOM_ENGINE_SEQUENTIAL, {}, 29});
                auto hp = charTapes.hp(0);
                test.startTaping();
                pParty->pos = water; // Native terrain/collision publishes WATER_DAMAGE on actual world ticks.
                pParty->uFallStartZ = water.z;
                pParty->velocity = Vec3f();
                pParty->_6FC_water_lava_timer = before - 1_ticks; // Explicit due-deadline boundary, not direct timed-effect dispatch.
                ASSERT_FALSE(engine->config->debug.NoDamage.value());
                game.tick(2);
                test.stopTaping();
                EXPECT_TRUE(pParty->uFlags & PARTY_FLAG_WATER_DAMAGE);
                EXPECT_GT(pParty->_6FC_water_lava_timer, before);
                EXPECT_EQ(hero.health, health - (protectedSource ? 0 : nominal));
                EXPECT_EQ(hp.delta(), protectedSource ? 0 : -nominal);
                EXPECT_EQ(hero.mana, mana);
                EXPECT_EQ(hero.getSkillValue(pItemTable->items[id].skill), skill);
                EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
                ++rows;
            }
        }
    }
    EXPECT_EQ(rows, 18);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_water_equipment_source_state_policy_rows", rows);
}

namespace antique_consumer_test {
int rawNativeValue() {
    std::istringstream rows(std::string(engine->resources()->eventsData("spcitems.txt").str()));
    std::string line;
    for (int index = 0; index <= 3 + 58; ++index)
        if (!std::getline(rows, line))
            throw Exception("Native Antique source row is missing");
    std::istringstream fields(line);
    std::string value;
    for (int index = 0; index <= 14; ++index)
        if (!std::getline(fields, value, '\t'))
            throw Exception("Native Antique value field is missing");
    std::erase(value, '"');
    if (!value.empty() && (value.front() == 'x' || value.front() == 'X'))
        value.erase(value.begin());
    return std::stoi(value);
}

void sellScreen(EngineController &game) {
    constexpr auto house = static_cast<HouseId>(1);
    pack_test::enterOutdoorHouse(game, "out01.odm", house); // Original door input with declared placement.
    if (currentHouseNpc == -1) {
        const auto owner = std::ranges::find(houseNpcs, HOUSE_PROPRIETOR, &HouseNpcDesc::type);
        ASSERT_NE(owner, houseNpcs.end());
        game.pressGuiButton(fmt::format("House_Npc{}", owner - houseNpcs.begin()));
        game.tick();
    }
    ASSERT_EQ(houseNpcs[currentHouseNpc].type, HOUSE_PROPRIETOR);
    game.pressGuiButton("HouseDialogue_Option2");
    game.tick();
    game.pressGuiButton("HouseDialogue_Option0");
    game.tick();
}
} // namespace antique_consumer_test

GAME_TEST(MM8AntiqueConsumer, NativeValueOnlyPremiumReachesRealRenderedOffersAndExactlyOneSaleFromOneGame) {
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game, CLASS_MM8_KNIGHT));
    auto &hero = pParty->pCharacters[0];
    const auto id = static_cast<ItemId>(1);
    const auto witness = static_cast<ItemId>(2);
    ASSERT_EQ(pItemTable->items[id].rarity, RARITY_COMMON);
    ASSERT_EQ(pItemTable->items[id].type, ITEM_TYPE_SINGLE_HANDED);
    ASSERT_GT(pItemTable->specialEnchantments[ITEM_ENCHANTMENT_ANTIQUE].chanceByItemType[pItemTable->items[id].type], 0);
    const int rawValue = antique_consumer_test::rawNativeValue();
    ASSERT_GT(rawValue, 1);
    const int base = pItemTable->items[id].baseValue;
    // Native 0x4550E5..0x45513B uses the raw value as a multiplier through10 and as an addition above10.
    const int antiqueValue = rawValue <= 10 ? base * rawValue : base + rawValue;
    ASSERT_GT(antiqueValue, base);
    hero.setSkillValue(SKILL_MERCHANT, CombinedSkillValue::none());
    hero.setSkillValue(SKILL_ITEM_ID, CombinedSkillValue::none());
    hero.pCharacterBuffs.fill(SpellBuff{});
    hero.mm8CharacterBuffs.fill(SpellBuff{});
    int rows = 0;
    auto offers = tapes.allGUIWindowsText(); // DrawTitleText publishes here, independently of plain DrawText calls.
    for (const auto [antique, identified, broken] : std::array{std::tuple{false, true, false},
        std::tuple{true, true, false}, std::tuple{true, false, false}, std::tuple{true, true, true}}) {
        SCOPED_TRACE(fmt::format("antique{} identified{} broken{}", antique, identified, broken));
        game.goToGame();
        pParty->takeHoldingItem();
        hero.inventory.clear(); // Declared source acquisition and break/identification states.
        ASSERT_TRUE(hero.inventory.tryAdd(effect_test::nativeItem(witness)));
        const auto retained = ore_test::ownedItems(*pParty);
        Item item = effect_test::nativeItem(id);
        item.specialEnchantment = antique ? ITEM_ENCHANTMENT_ANTIQUE : ITEM_ENCHANTMENT_NULL;
        item.flags = ItemFlags((identified ? 1 : 0) | (broken ? 2 : 0));
        ASSERT_TRUE(hero.inventory.tryAdd(item));
        const int value = antique ? antiqueValue : base;
        EXPECT_EQ(hero.inventory.find(id)->GetValue(), value);
        ASSERT_NO_FATAL_FAILURE(antique_consumer_test::sellScreen(game));
        currentLocationInfo().reputation = 0;
        pParty->SetGold(100000); // Explicit sale ledger reserve, not earned currency.
        ASSERT_EQ(PriceCalculator::playerMerchant(&hero), 0);
        auto entry = hero.inventory.find(id);
        ASSERT_TRUE(entry);
        ASSERT_EQ(houseTable[static_cast<HouseId>(1)].fPriceMultiplier, 1.5f);
        const int sale = broken ? 1 : std::max(1, static_cast<int>(value / 3.5));
        EXPECT_EQ(hero.SelectPhrasesTransaction(entry.get(), HOUSE_TYPE_WEAPON_SHOP, static_cast<HouseId>(1), SHOP_SCREEN_SELL),
            MERCHANT_PHRASE_PRICE);
        const auto owned = ore_test::ownedItems(*pParty);
        const auto cursor = ore_test::nativeItem(pParty->pPickedItem);
        const Time time = pParty->GetPlayingTime();
        const int hp = hero.health;
        const int sp = hero.mana;
        const auto merchant = hero.getSkillValue(SKILL_MERCHANT);
        const Pointi point = effect_test::point(entry);
        test.startTaping();
        game.moveMouse(point);
        game.tick(); // Actual shop hover publishes the offer through the quote consumer.
        EXPECT_TRUE(std::ranges::any_of(offers.back(), [sale](const std::string &line) {
            const std::string token = std::to_string(sale);
            for (size_t at = line.find(token); at != std::string::npos; at = line.find(token, at + 1)) {
                const size_t end = at + token.size();
                const bool embeddedLeft = at && std::isdigit(static_cast<unsigned char>(line[at - 1]));
                const bool embeddedRight = end < line.size() && std::isdigit(static_cast<unsigned char>(line[end]));
                if (!embeddedLeft && !embeddedRight)
                    return true;
            }
            return false;
        }));
        EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
        EXPECT_EQ(pParty->GetGold(), 100000);
        game.pressAndReleaseButton(BUTTON_LEFT, point);
        game.tick();
        EXPECT_FALSE(hero.inventory.find(id));
        EXPECT_EQ(ore_test::ownedItems(*pParty), retained);
        EXPECT_EQ(pParty->GetGold(), 100000 + sale);
        EXPECT_EQ(ore_test::nativeItem(pParty->pPickedItem), cursor);
        game.pressAndReleaseButton(BUTTON_LEFT, point);
        game.tick(); // The consumed owner cannot sell twice.
        test.stopTaping();
        EXPECT_EQ(pParty->GetGold(), 100000 + sale);
        EXPECT_EQ(ore_test::ownedItems(*pParty), retained);
        EXPECT_EQ(pParty->GetPlayingTime(), time);
        EXPECT_EQ(hero.health, hp);
        EXPECT_EQ(hero.mana, sp);
        EXPECT_EQ(hero.getSkillValue(SKILL_MERCHANT), merchant);
        ++rows;
    }
    EXPECT_EQ(rows, 4);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_Antique_value_offer_sale_source_states", rows);
}
