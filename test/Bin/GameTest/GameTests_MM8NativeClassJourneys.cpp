#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <string>
#include <tuple>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8BankTempleTestHelpers.h"
#include "MM8PartyDeathTestHelpers.h"
#include "MM8ItemEffectTestHelpers.h"
#include "MM8SystemsEquipmentHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8PersonalBuffs.h"
#include "Engine/MM8/MM8Resistance.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/MM8/MM8TravelRules.h"
#include "Engine/Snapshots/MM8StagedSession.h"
#include "GUI/UI/UICharacter.h"
#include "Library/Platform/Application/PlatformApplication.h"

namespace native_journey {

constexpr std::array<int, 16> chargedHp = {60, 80, 70, 90, 135, 195, 145, 205, 110, 150, 85, 105, 90, 110, 250, 250};
constexpr std::array<int, 16> frightenedSp = {67, 95, 57, 85, 0, 0, 0, 0, 19, 33, 38, 66, 38, 66, 120, 190};
constexpr std::array<int, 16> chargedSp = {76, 110, 66, 100, 0, 0, 0, 0, 22, 39, 44, 78, 44, 78, 135, 220};
constexpr std::array<int, 16> restedHp = {50, 65, 60, 75, 110, 155, 120, 165, 90, 120, 70, 85, 75, 90, 200, 200};
constexpr std::array<int, 16> restedSp = {64, 90, 54, 80, 0, 0, 0, 0, 18, 31, 36, 62, 36, 62, 115, 180};
constexpr std::array<int, 16> revivedHp = {56, 74, 66, 84, 125, 179, 135, 189, 102, 138, 79, 97, 84, 102, 230, 230};
constexpr std::array<int, 16> bareHp = {54, 71, 64, 81, 120, 171, 130, 181, 98, 132, 76, 93, 81, 98, 220, 220};

ItemId ring() {
    for (int id = 1; id <= 151; ++id)
        if (pItemTable->items[static_cast<ItemId>(id)].type == ITEM_TYPE_RING)
            return static_cast<ItemId>(id);
    throw Exception("Native vital journey needs an ordinary ring");
}

void select(EngineController &game, const std::vector<size_t> &ids) {
    game.goToGame();
    pParty->pCharacters.setActiveRosterIds(ids);
    pParty->setActiveCharacterIndex(0);
    for (size_t slot = 0; slot < ids.size(); ++slot)
        GameUI_ReloadPlayerPortraits(slot, pParty->pCharacters[slot].uCurrentFace);
}

void group(EngineController &game, int first) {
    ASSERT_NO_FATAL_FAILURE(select(game, {0, size_t(first + 1), size_t(first + 2), size_t(first + 3), size_t(first + 4)}));
}

void charge(Character &hero) {
    hero.sLevelModifier = 2;
    hero.sACModifier = 11;
    for (Attribute stat : {ATTRIBUTE_ENDURANCE, ATTRIBUTE_INTELLIGENCE, ATTRIBUTE_PERSONALITY})
        hero._statBonuses[stat] = 7;
    hero.conditions.resetAll();
    hero.conditions.set(CONDITION_FEAR, pParty->GetPlayingTime());
    hero.pCharacterBuffs.fill(SpellBuff{});
    hero.mm8CharacterBuffs.fill(SpellBuff{});
    const auto expiry = pParty->GetPlayingTime() + Duration::fromDays(365);
    ASSERT_TRUE(mm8::applyPersonalBuff(&hero.pCharacterBuffs[CHARACTER_BUFF_ENDURANCE], expiry, MASTERY_MASTER, 7));
    ASSERT_TRUE(mm8::applyPersonalBuff(&hero.pCharacterBuffs[CHARACTER_BUFF_STONESKIN], expiry, MASTERY_MASTER, 4));
    ASSERT_TRUE(mm8::applyPersonalBuff(&hero.mm8CharacterBuffs[CHARACTER_BUFF_MM8_GLAMOUR], expiry, MASTERY_MASTER, 7));
    hero.health = 17;
    hero.mana = 0;
    hero.timeToRecovery = 0_ticks;
}

std::string bodyState(const Party &party, size_t roster, bool withVitals) {
    // Vitals are the resources, conditions, buffs and temporary bonuses that a dawn resets.
    const auto &hero = party.pCharacters.rosterAt(roster);
    std::string value = fmt::format("{}:{}:{}:{}:{}:{}:{}:", party.pCharacters.mm8BindingForRoster(roster).instanceId,
        std::to_underlying(hero.classType), hero.uCurrentFace, hero.uVoiceID, hero.uLevel, hero.experience, hero.uSkillPoints);
    for (Attribute stat : allStatAttributes())
        value += fmt::format("{}:", hero._stats[stat]);
    for (int skill = 0; skill < mm8::kSkillCount; ++skill)
        value += fmt::format("{}:", hero.getSkillValue(*mm8::engineSkill(skill)).joined());
    for (auto entry : hero.inventory.entries()) {
        const auto record = captureMM8WorldItem(*entry, mm8::liveInventoryContext());
        value.append(reinterpret_cast<const char *>(record.bytes().data()), record.bytes().size());
    }
    if (!withVitals)
        return value;
    value += fmt::format("{}:{}:{}:{}:{}:{}:{}:", hero.sLevelModifier, hero.sACModifier, hero.health, hero.mana,
        hero.GetMaxHealth(), hero.GetMaxMana(), hero.GetActualAC());
    for (Attribute stat : allStatAttributes())
        value += fmt::format("{}:{}:", hero._statBonuses[stat], hero.GetActualStat(stat));
    for (int condition = 0; condition < 18; ++condition)
        value += fmt::format("{}:", hero.conditions.get(static_cast<Condition>(condition)).ticks());
    for (const auto &buff : hero.pCharacterBuffs)
        value += fmt::format("{}:{}:{}:{}:{}:{}:", buff.expireTime.ticks(), buff.power,
                std::to_underlying(buff.skillMastery), buff.overlayId, buff.caster, buff.isGM);
    for (const auto &buff : hero.mm8CharacterBuffs)
        value += fmt::format("{}:{}:{}:{}:{}:{}:", buff.expireTime.ticks(), buff.power,
            std::to_underlying(buff.skillMastery), buff.overlayId, buff.caster, buff.isGM);
    return value;
}

std::vector<std::string> states(const Party &party, bool inactiveOnly = false, bool withVitals = true) {
    std::vector<std::string> result;
    for (size_t roster = 0; roster < 50; ++roster) {
        bool active = false;
        for (size_t slot = 0; slot < party.pCharacters.size(); ++slot)
            active |= party.pCharacters.rosterIdAt(slot) == roster;
        if (!inactiveOnly || !active)
            result.push_back(bodyState(party, roster, withVitals));
    }
    return result;
}

void prepare(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ::testing::Test::RecordProperty("initialized_games", 1);
    engine->config->debug.NoDamage.setValue(true);
    ASSERT_FALSE(engine->config->debug.NoActors.value());
    for (size_t roster = 0; roster <= 16; ++roster) {
        auto &hero = pParty->pCharacters.rosterAt(roster);
        hero.classType = *mm8::engineClass(roster ? roster - 1 : 4);
        hero.mm8ClassForm.reset();
        hero.mm8Appearance.reset();
        hero.inventory.clear();
        hero._stats.fill(13);
        hero._statBonuses.fill(0);
        for (Attribute stat : {ATTRIBUTE_ENDURANCE, ATTRIBUTE_INTELLIGENCE, ATTRIBUTE_PERSONALITY})
            hero._stats[stat] = 20;
        hero.uLevel = 10;
        hero.sAgeModifier = 0;
        hero.uBirthYear = pParty->uCurrentYear - 20;
        hero.experience = 45000;
        hero.uSkillPoints = 23;
        for (int skill = 0; skill < mm8::kSkillCount; ++skill)
            hero.setSkillValue(*mm8::engineSkill(skill), CombinedSkillValue::none());
        hero.setSkillValue(SKILL_MISC, CombinedSkillValue::novice(1));
        hero.conditions.resetAll();
        hero.pCharacterBuffs.fill(SpellBuff{});
        hero.mm8CharacterBuffs.fill(SpellBuff{});
        hero.health = 17;
        hero.mana = 0;
        hero.timeToRecovery = 0_ticks;
        ASSERT_NO_FATAL_FAILURE(select(game, {roster}));
        Item item = effect_test::nativeItem(ring());
        item.standardEnchantment = ATTRIBUTE_ENDURANCE;
        item.standardEnchantmentStrength = 7;
        ASSERT_TRUE(hero.inventory.tryAdd(item));
        game.goToInventory(0);
        game.pressAndReleaseButton(BUTTON_LEFT, effect_test::point(hero.inventory.find(ring())));
        game.tick();
        ASSERT_EQ(pParty->pPickedItem.itemId, ring());
        game.pressAndReleaseButton(BUTTON_LEFT, {540, 180});
        game.tick();
        ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        ASSERT_EQ(hero.inventory.find(ring()).zone(), INVENTORY_ZONE_EQUIPMENT);
        ASSERT_NO_FATAL_FAILURE(charge(hero));
    }
    pParty->pPartyBuffs.fill(SpellBuff{});
    ASSERT_NO_FATAL_FAILURE(group(game, 0));
}

void verifyForms(int phase) {
    for (int cls = 0; cls < 16; ++cls) {
        SCOPED_TRACE(fmt::format("phase{} native{}", phase, cls));
        const auto &hero = pParty->pCharacters.rosterAt(cls + 1);
        EXPECT_EQ(mm8::nativeClass(hero.classType), cls);
        EXPECT_EQ(hero.uLevel, 10);
        EXPECT_EQ(hero.experience, 45000);
        EXPECT_EQ(hero.uSkillPoints, 23);
        EXPECT_EQ(hero.GetMaxHealth(), phase == 0 ? chargedHp[cls] : phase == 1 ? restedHp[cls] : revivedHp[cls]);
        EXPECT_EQ(hero.GetMaxMana(), phase == 0 ? frightenedSp[cls] : phase == 1 ? restedSp[cls] : chargedSp[cls]);
        EXPECT_EQ(hero.health, phase == 0 ? 17 : phase == 1 ? restedHp[cls] : revivedHp[cls]);
        EXPECT_EQ(hero.mana, phase == 0 ? 0 : phase == 1 ? restedSp[cls] : chargedSp[cls]);
        EXPECT_EQ(hero.sLevelModifier, phase == 1 ? 0 : 2);
        EXPECT_EQ(hero.sACModifier, phase == 1 ? 0 : 11);
        EXPECT_EQ(hero.GetActualAC(), phase == 0 ? 16 : phase == 1 ? 0 : 11);
        EXPECT_EQ(hero.conditions.has(CONDITION_FEAR), phase == 0);
        for (Attribute stat : {ATTRIBUTE_ENDURANCE, ATTRIBUTE_INTELLIGENCE, ATTRIBUTE_PERSONALITY}) {
            EXPECT_EQ(hero._stats[stat], 20);
            EXPECT_EQ(hero._statBonuses[stat], phase == 1 ? 0 : 7);
        }
        EXPECT_EQ(hero.pCharacterBuffs[CHARACTER_BUFF_ENDURANCE].Active(), phase == 0);
        EXPECT_EQ(hero.mm8CharacterBuffs[CHARACTER_BUFF_MM8_GLAMOUR].Active(), phase != 2); // Glamour outlasts a rest.
        const auto item = hero.inventory.find(ring());
        ASSERT_TRUE(item);
        EXPECT_EQ(item.zone(), INVENTORY_ZONE_EQUIPMENT);
        EXPECT_EQ(item->standardEnchantment, ATTRIBUTE_ENDURANCE);
        EXPECT_EQ(item->standardEnchantmentStrength, 7);
        EXPECT_EQ(item->mm8RawRecord->rawByte(MM8ItemByte::OWNER), 173);
        EXPECT_EQ(item->mm8RawRecord->rawByte(MM8ItemByte::PADDING), 219);
        EXPECT_EQ(hero.uFullHealthBonus, 0);
        EXPECT_EQ(hero._health_related, 0);
        EXPECT_EQ(hero.uFullManaBonus, 0);
        EXPECT_EQ(hero._mana_related, 0);
    }
}

void openBorder(EngineController &game) {
    game.goToGame();
    const auto map = pMapTable->GetMapInfo("out02.odm");
    if (engine->_currentLoadedMapId != map)
        autoSave();
    game.teleportTo(map, {0, 0, 1000}, 0);
    for (int tangent = -22016; tangent <= 22016; tangent += 512) {
        bool water = false;
        int face = -1;
        Vec3f point(22450, tangent, 0);
        point.z = ODM_GetFloorLevel(point, &water, &face);
        if (water || face != -1)
            continue;
        const float beyond = ODM_GetFloorLevel({22560, float(tangent), 0}, &water, &face);
        if (water || face != -1 || std::abs(beyond - point.z) > 32)
            continue;
        game.teleportTo(map, point, 0);
        game.tick(2);
        game.pressKey(PlatformKey::KEY_UP);
        for (int frame = 0; frame < 16 && current_screen_type == SCREEN_GAME; ++frame)
            game.tick();
        game.releaseKey(PlatformKey::KEY_UP);
        game.tick();
        if (current_screen_type == SCREEN_CHANGE_LOCATION)
            return;
    }
    throw Exception("Native vital journey found no dry Ravenshore east border");
}

using Vitals = std::vector<std::array<int, 8>>;

Vitals activeVitals() {
    Vitals result;
    for (const Character &hero : pParty->pCharacters)
        result.push_back({hero.health, hero.mana, hero.GetMaxHealth(), hero.GetMaxMana(), hero.sLevelModifier,
            hero.sACModifier, hero.GetActualAC(), int(std::to_underlying(hero.GetMajorConditionIdx()))});
    return result;
}

Vitals expectedVitals(int first, int phase) {
    Vitals result;
    for (int cls : {4, first, first + 1, first + 2, first + 3}) {
        const int hp = phase == 0 ? chargedHp[cls] : phase == 1 ? restedHp[cls] : revivedHp[cls];
        const int sp = phase == 0 ? frightenedSp[cls] : phase == 1 ? restedSp[cls] : chargedSp[cls];
        result.push_back({phase == 0 ? 17 : hp, phase == 0 ? 0 : sp, hp, sp, phase == 1 ? 0 : 2,
            phase == 1 ? 0 : 11, phase == 0 ? 16 : phase == 1 ? 0 : 11, phase == 0 ? 3 : 18});
    }
    return result;
}

void travelAndRest(EngineController &game, TestController &test, CommonTapeRecorder &tapes) {
    engine->config->debug.NoDamage.setValue(true);
    for (int first = 0; first < 16; first += 4) {
        ASSERT_NO_FATAL_FAILURE(group(game, first));
        for (Character &hero : pParty->pCharacters)
            ASSERT_NO_FATAL_FAILURE(charge(hero));
        ASSERT_NO_FATAL_FAILURE(openBorder(game));
        auto inactive = tapes.custom([] { return states(*pParty, true, false); }); // Every dawn rests the roster outside the party.
        auto vitals = tapes.custom(activeVitals);
        const auto untouched = states(*pParty, true, false);
        pParty->SetFood(5);
        pParty->SetGold(1000);
        test.startTaping();
        game.tick();
        game.pressGuiButton("Transition_Yes");
        const auto &route = mm8::travelRules().borders[1][2];
        const auto destination = pMapTable->GetMapInfo(fmt::format("out{:02}.odm", route.map));
        for (int frame = 0; frame < 100; ++frame) {
            if (current_screen_type == SCREEN_GAME && engine->_currentLoadedMapId == destination && !pParty->isAirborne())
                break;
            game.tick();
            if (pGameLoadingUI_ProgressBar->IsActive())
                game.skipLoadingScreen();
        }
        ASSERT_EQ(engine->_currentLoadedMapId, destination);
        ASSERT_EQ(current_screen_type, SCREEN_GAME);
        EXPECT_EQ(vitals, tape(expectedVitals(first, 0), expectedVitals(first, 1)));
        for (Character &hero : pParty->pCharacters) {
            EXPECT_EQ(hero.sLevelModifier, 0);
            EXPECT_EQ(hero.sACModifier, 0);
            EXPECT_EQ(hero.health, hero.GetMaxHealth());
            EXPECT_EQ(hero.mana, hero.GetMaxMana());
            EXPECT_FALSE(hero.conditions.has(CONDITION_FEAR));
            ASSERT_NO_FATAL_FAILURE(charge(hero));
        }
        pParty->SetGold(1000);
        autoSave();
        ASSERT_NO_FATAL_FAILURE(restAtDaggerWoundTavern(game));
        for (int cls = first; cls < first + 4; ++cls) {
            const auto &hero = pParty->pCharacters.rosterAt(cls + 1);
            EXPECT_EQ(hero.health, restedHp[cls]);
            EXPECT_EQ(hero.mana, restedSp[cls]);
            EXPECT_EQ(hero.GetMaxHealth(), restedHp[cls]);
            EXPECT_EQ(hero.GetMaxMana(), restedSp[cls]);
            EXPECT_TRUE(hero.mm8CharacterBuffs[CHARACTER_BUFF_MM8_GLAMOUR].Active());
        }
        EXPECT_EQ(vitals, tape(expectedVitals(first, 0), expectedVitals(first, 1), expectedVitals(first, 0), expectedVitals(first, 1)));
        EXPECT_EQ(inactive, tape(untouched));
        test.stopTaping();
    }
    ASSERT_NO_FATAL_FAILURE(verifyForms(1));
}

void defeat(EngineController &game, TestController &test, CommonTapeRecorder &tapes) {
    engine->config->debug.NoDamage.setValue(false);
    pParty->_questBits.reset(static_cast<QuestBit>(93));
    for (int first = 0; first < 16; first += 4) {
        ASSERT_NO_FATAL_FAILURE(group(game, first));
        for (Character &hero : pParty->pCharacters)
            ASSERT_NO_FATAL_FAILURE(charge(hero));
        auto inactive = tapes.custom([] { return states(*pParty, true); });
        auto vitals = tapes.custom(activeVitals);
        const auto untouched = states(*pParty, true);
        auto deaths = tapes.deaths();
        test.startTaping();
        game.tick();
        ASSERT_NO_FATAL_FAILURE(combatDefeat(game));
        EXPECT_EQ(inactive, tape(untouched));
        EXPECT_EQ(deaths.frontBack(), tape(first / 4, first / 4 + 1));
        EXPECT_EQ(vitals.frontBack(), tape(expectedVitals(first, 0), expectedVitals(first, 2)));
        for (int cls = first; cls < first + 4; ++cls) {
            const auto &hero = pParty->pCharacters.rosterAt(cls + 1);
            EXPECT_EQ(hero.health, revivedHp[cls]);
            EXPECT_EQ(hero.mana, chargedSp[cls]);
            EXPECT_EQ(hero.GetMaxHealth(), revivedHp[cls]);
            EXPECT_EQ(hero.GetMaxMana(), chargedSp[cls]);
            EXPECT_EQ(hero.sLevelModifier, 2);
            EXPECT_EQ(hero.sACModifier, 11);
            EXPECT_FALSE(hero.mm8CharacterBuffs[CHARACTER_BUFF_MM8_GLAMOUR].Active());
        }
        test.stopTaping();
    }
    ASSERT_NO_FATAL_FAILURE(verifyForms(2));
}

void load(EngineController &game, int phase) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(engine->config->debug.NoActors.value());
    const MM8StagedSession saved(ufs->read("saves/save000.mm8"), engine->_mm8SessionResources->view());
    const auto expected = states(saved.party());
    ASSERT_NO_FATAL_FAILURE(loadClassProfile(game, "save000.mm8"));
    EXPECT_EQ(states(*pParty), expected);
    ASSERT_NO_FATAL_FAILURE(verifyForms(phase));
}

} // namespace native_journey

GAME_TEST(MM8NativeClassJourneys, OneInitializedNativeRosterKeepsVitalsAndOwnersAcrossTravelRestAndActualDefeat) {
    // Native rest clears temporary bonuses, but actual defeat preserves them while clearing conditions and buffs.
    ASSERT_NO_FATAL_FAILURE(native_journey::prepare(game));
    ASSERT_NO_FATAL_FAILURE(native_journey::verifyForms(0));
    ASSERT_NO_FATAL_FAILURE(native_journey::travelAndRest(game, test, tapes));
    ASSERT_NO_FATAL_FAILURE(native_journey::defeat(game, test, tapes));
    ::testing::Test::RecordProperty("native_forms", 16);
    ::testing::Test::RecordProperty("actual_border_trips", 4);
    ::testing::Test::RecordProperty("actual_rest_transactions", 4);
    ::testing::Test::RecordProperty("actual_combat_defeats", 4);
}

GAME_TEST(MM8NativeClassJourneyProfile, DISABLED_WriteProfile) {
    // Current resources and derived item/stat/buff consumers survive an ordinary save without being refilled.
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(ufs->exists("saves/save000.mm8"));
    ASSERT_NO_FATAL_FAILURE(native_journey::prepare(game));
    ASSERT_NO_FATAL_FAILURE(native_journey::verifyForms(0));
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true));
}

GAME_TEST(MM8NativeClassJourneyProfile, DISABLED_TravelAndRestProfile) {
    // Loaded native forms must clear temporary growth and refill from permanent and equipped-item terms.
    ASSERT_NO_FATAL_FAILURE(native_journey::load(game, 0));
    const std::string prior(ufs->read("saves/save000.mm8").str());
    ASSERT_NO_FATAL_FAILURE(native_journey::travelAndRest(game, test, tapes));
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, false));
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), prior);
}

GAME_TEST(MM8NativeClassJourneyProfile, DISABLED_DefeatProfile) {
    // Loaded native forms must retain temporary growth through actual defeat while losing conditions and buffs.
    ASSERT_NO_FATAL_FAILURE(native_journey::load(game, 1));
    const std::string prior(ufs->read("saves/save000.mm8").str());
    ASSERT_NO_FATAL_FAILURE(native_journey::defeat(game, test, tapes));
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, false));
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), prior);
}

GAME_TEST(MM8NativeClassJourneyProfile, DISABLED_VerifyRetainedProfile) {
    // Freshly loaded equipment changes derived maxima without refilling or clamping current resources.
    ASSERT_NO_FATAL_FAILURE(native_journey::load(game, 2));
    const std::string primary(ufs->read("saves/save000.mm8").str());
    const std::string backup(ufs->read("saves/save000.mm8.bak").str());
    engine->config->debug.NoDamage.setValue(true);
    for (size_t roster = 1; roster <= 16; ++roster) {
        ASSERT_NO_FATAL_FAILURE(native_journey::select(game, {roster}));
        auto &hero = pParty->pCharacters[0];
        auto vitals = tapes.custom([&] { return std::tuple(hero.health, hero.mana, hero.GetMaxHealth(), hero.GetMaxMana()); });
        game.goToInventory(0);
        bool openedDetails = false;
        auto point = mm8_systems_equipment::equipmentPixel(hero.inventory.find(native_journey::ring()).index());
        if (!point && pCharacterScreen_DetalizBtn && pCharacterScreen_DetalizBtn->rect.w > 0) {
            openedDetails = true;
            game.pressAndReleaseButton(BUTTON_LEFT, pCharacterScreen_DetalizBtn->rect.center());
            game.tick();
            point = mm8_systems_equipment::equipmentPixel(hero.inventory.find(native_journey::ring()).index());
        }
        ASSERT_TRUE(point);
        test.startTaping();
        game.tick();
        game.pressAndReleaseButton(BUTTON_LEFT, *point);
        game.tick();
        const int cls = roster - 1;
        EXPECT_EQ(vitals, tape(std::tuple{native_journey::revivedHp[cls], native_journey::chargedSp[cls],
            native_journey::revivedHp[cls], native_journey::chargedSp[cls]},
            std::tuple{native_journey::revivedHp[cls], native_journey::chargedSp[cls], native_journey::bareHp[cls], native_journey::chargedSp[cls]}));
        ASSERT_EQ(pParty->pPickedItem.itemId, native_journey::ring());
        if (openedDetails) {
            game.pressAndReleaseButton(BUTTON_LEFT, pCharacterScreen_DetalizBtn->rect.center());
            game.tick();
        }
        game.pressAndReleaseButton(BUTTON_LEFT, {540, 180});
        game.tick();
        ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        EXPECT_EQ(vitals.back(), vitals.front());
        test.stopTaping();
    }
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary);
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), backup);
}

GAME_TEST(MM8NativeClassJourneys, DISABLED_CaptureNativeVitalsAfterDefeat) {
    // The hidden character sheet shows the native class and revived vitals after actual combat.
    const char *path = std::getenv("MM8_SYSTEMS_CAPTURE_PATH");
    ASSERT_NE(path, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(path));
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    ASSERT_FALSE(application->window()->isVisible());
    ASSERT_NO_FATAL_FAILURE(native_journey::prepare(game));
    ASSERT_NO_FATAL_FAILURE(native_journey::defeat(game, test, tapes));
    ASSERT_NO_FATAL_FAILURE(native_journey::select(game, {0, 16}));
    game.goToInventory(1);
    game.pressGuiButton("CharacterWindow_Stats");
    game.tick();
    writeOffscreenCapture(path, drawOffscreenGameFrame(game, true));
}
