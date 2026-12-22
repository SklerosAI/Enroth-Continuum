#include <algorithm>
#include <array>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8BankTempleTestHelpers.h"
#include "MM8ClassPackTestHelpers.h"

#include "Engine/Graphics/LocationFunctions.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Localization.h"
#include "Engine/Objects/Character.h"
#include "Engine/Party.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Tables/HouseTable.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UIStatusBar.h"

static constexpr std::array incapacitatingConditions = {CONDITION_SLEEP, CONDITION_PARALYZED, CONDITION_UNCONSCIOUS,
                                                        CONDITION_DEAD, CONDITION_PETRIFIED, CONDITION_ERADICATED};

static std::string cannotActLine(const Character &character) {
    return localization->format(LSTR_S_IS_IN_NO_CONDITION_TO_S, character.name, localization->str(LSTR_DO_ANYTHING));
}

static void selectAfflictedMember(EngineController &game, Condition condition) {
    // Picks the hero, gives the second member the condition while the house pauses the world, then picks that member.
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
    game.tick();
    Character &member = pParty->pCharacters[1];
    member.conditions.resetAll();
    member.conditions.set(condition, pParty->GetPlayingTime());
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_2);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    ASSERT_EQ(pParty->activeCharacterIndex(), 1);
}

static Pointi itemPixel(InventoryEntry entry) {
    const auto cell = entry.geometry().topLeft();
    return {6 + cell.x * 32 + 16, 32 + cell.y * 32 + 16};
}

static void clickItem(EngineController &game, Pointi point) {
    game.moveMouse(point);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, point);
    game.tick();
}

static void openWeaponShopInventoryService(EngineController &game, int option, int reputation) {
    // Enters the Dagger Wound weapon shop, opens Display Inventory and then Sell, Identify or Repair.
    enterVenue(game, "out01.odm", static_cast<HouseId>(1));
    game.pressGuiButton("HouseDialogue_Option2");
    game.tick();
    game.pressGuiButton(fmt::format("HouseDialogue_Option{}", option));
    game.tick();
    currentLocationInfo().reputation = reputation; // Reputation fixture of the current map.
}

GAME_TEST(MM8ServicePolicy, ClosedDoorsNameOpeningHoursAndMidnightAsTwelve) {
    // A temple or all-night tavern knocked on after midnight said it was open until 0am.
    createClassProfileHero(game);
    engine->config->debug.NoDamage.setValue(true);
    engine->config->debug.NoActors.setValue(true);
    pParty->_questBits.reset(static_cast<QuestBit>(57)); // Fifteen out02 doors refuse entry while this is set.
    pParty->_questBits.reset(static_cast<QuestBit>(22)); // So do six out05 doors.
    const std::map<std::pair<int, int>, std::string> closedLines = {
        {{6, 18}, localization->format(LSTR_THIS_PLACE_IS_OPEN_FROM_DS_TO_DS, 6, localization->amPm(false), 6, localization->amPm(true))},
        {{1, 24}, localization->format(LSTR_THIS_PLACE_IS_OPEN_FROM_DS_TO_DS, 1, localization->amPm(false), 12, localization->amPm(false))},
        {{5, 2}, localization->format(LSTR_THIS_PLACE_IS_OPEN_FROM_DS_TO_DS, 5, localization->amPm(false), 2, localization->amPm(false))},
    };
    std::map<HouseId, std::string> venues; // The lowest numbered outdoor door of each service and opening hours.
    std::set<std::tuple<HouseType, int, int>> kinds;
    for (HouseType type : {HOUSE_TYPE_WEAPON_SHOP, HOUSE_TYPE_ARMOR_SHOP, HOUSE_TYPE_MAGIC_SHOP, HOUSE_TYPE_ALCHEMY_SHOP,
                           HOUSE_TYPE_ELEMENTAL_GUILD, HOUSE_TYPE_SELF_GUILD, HOUSE_TYPE_LIGHT_GUILD, HOUSE_TYPE_DARK_GUILD,
                           HOUSE_TYPE_TAVERN, HOUSE_TYPE_BANK, HOUSE_TYPE_TEMPLE, HOUSE_TYPE_STABLE, HOUSE_TYPE_BOAT,
                           HOUSE_TYPE_TRAINING_GROUND}) // No face or decoration carries the town hall events of out03 and out04.
        for (const auto &[house, map] : authoredVenues(type))
            if (kinds.emplace(type, houseTable[house].uOpenTime, houseTable[house].uCloseTime).second)
                venues.emplace(house, map);
    std::vector<int> houses;
    std::set<std::pair<int, int>> hours;
    for (const auto &[house, map] : venues) {
        houses.push_back(std::to_underlying(house));
        hours.emplace(houseTable[house].uOpenTime, houseTable[house].uCloseTime);
    }
    EXPECT_EQ(houses, (std::vector<int>{1, 15, 29, 42, 54, 63, 74, 89, 107, 111, 128, 139, 141, 142, 143}));
    EXPECT_EQ(hours, (std::set<std::pair<int, int>>{{1, 24}, {5, 2}, {6, 18}}));
    auto speeches = tapes.speeches();
    int knocks = 0;
    for (const auto &[house, map] : venues) {
        SCOPED_TRACE(std::to_underlying(house));
        const int open = houseTable[house].uOpenTime;
        const int close = houseTable[house].uCloseTime;
        const auto line = closedLines.find({open, close});
        ASSERT_NE(line, closedLines.end());
        // Calendar fixtures: nine in the morning, then half an hour after closing.
        const Time day = Time::fromDays(pParty->GetPlayingTime().toDays() + 1);
        pParty->GetPlayingTime() = day + Duration::fromHours(9);
        ASSERT_NO_FATAL_FAILURE(pack_test::enterOutdoorHouse(game, map, house));
        const Vec3f door = pParty->pos;
        const int yaw = pParty->_viewYaw;
        const int pitch = pParty->_viewPitch;
        game.goToGame();
        int doorFace = -1;
        for (size_t face = 0; face < pOutdoor->faces.size() && doorFace < 0; ++face) {
            const auto &surface = pOutdoor->faces[face];
            if (!surface.Clickable() || !engine->_localEventMap.isInteractive(surface.eventId) ||
                !std::ranges::any_of(engine->_localEventMap.function(surface.eventId), [house](const EvtInstruction &instruction) {
                    return instruction.opcode == EVENT_SpeakInHouse && instruction.data.house_id == house;
                }))
                continue;
            try {
                game.pointMouseAtFace(face);
                doorFace = face;
            } catch (const Exception &) {
            }
        }
        ASSERT_GE(doorFace, 0);
        pParty->GetPlayingTime() = day + Duration::fromHours(close < 9 ? close + 24 : close) + Duration::fromMinutes(30);
        engine->_statusBar->clearAll();
        auto screen = tapes.custom([] { return current_screen_type; });
        auto status = tapes.statusBar();
        test.startTaping();
        game.teleportTo(engine->_currentLoadedMapId, door, yaw * 360 / 2048, pitch * 360 / 2048);
        game.pointMouseAtFace(doorFace);
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick();
        test.stopTaping();
        EXPECT_EQ(screen, tape(SCREEN_GAME));
        EXPECT_EQ(window_SpeakInHouse, nullptr);
        EXPECT_CONTAINS(status, line->second);
        EXPECT_EQ(speeches.flatten().count(SPEECH_STORE_CLOSED), ++knocks);
    }
}

GAME_TEST(MM8ServicePolicy, TrainingHallTrainsOnlyMembersWhoCanAct) {
    // A training hall trains a weak member but not one who is asleep, paralyzed, unconscious, dead, stoned or eradicated.
    createClassProfileHero(game);
    pack_test::setOrder(std::array<size_t, 2>{0, 1}, 0);
    enterVenue(game, "out01.odm", static_cast<HouseId>(89));
    Character &member = pParty->pCharacters[1];
    member.uLevel = 1; // Progression and purse fixtures.
    member.experience = 1000;
    pParty->SetGold(1000);
    auto gold = tapes.gold();
    auto level = charTapes.level(1);
    auto time = tapes.custom([] { return pParty->GetPlayingTime(); });
    auto text = tapes.allGUIWindowsText();
    test.startTaping();
    for (Condition condition : incapacitatingConditions) {
        SCOPED_TRACE(std::to_underlying(condition));
        ASSERT_NO_FATAL_FAILURE(selectAfflictedMember(game, condition));
        EXPECT_TRUE(text.back().contains(cannotActLine(member)));
        game.pressGuiButton("HouseDialogue_Option0"); // Where the hero's training offer was.
        game.tick();
    }
    ASSERT_NO_FATAL_FAILURE(selectAfflictedMember(game, CONDITION_WEAK));
    EXPECT_FALSE(text.back().contains(cannotActLine(member)));
    game.pressGuiButton("HouseDialogue_Option0");
    game.tick(2); // The second frame draws the training dialogue, which takes the fee.
    ASSERT_EQ(gold.size(), 2);
    EXPECT_EQ(level, tape(1, 2));
    EXPECT_EQ(time.size(), 2);
    EXPECT_CONTAINS(text.flatten(), localization->format(LSTR_TRAIN_TO_LEVEL_D_FOR_D_GOLD, 2, gold.front() - gold.back()));
}

GAME_TEST(MM8ServicePolicy, ShopsGuildsTavernsAndBoatsServeOnlyMembersWhoCanAct) {
    // A house shows "is in no condition to do anything" for a member who cannot act and ignores a click on its options.
    struct Venue {
        int house;
        bool firstOptionEndsVisit; // Renting a room or sailing leaves the house.
    };
    createClassProfileHero(game);
    pack_test::setOrder(std::array<size_t, 2>{0, 1}, 0);
    const Character &member = pParty->pCharacters[1];
    auto text = tapes.allGUIWindowsText();
    for (Venue venue : {Venue{1, false}, Venue{15, false}, Venue{29, false}, Venue{42, false}, Venue{139, false},
                        Venue{63, true}, Venue{107, true}}) {
        SCOPED_TRACE(venue.house);
        enterVenue(game, "out01.odm", static_cast<HouseId>(venue.house));
        auto gold = tapes.gold();
        auto dialogue = tapes.custom([] { return window_SpeakInHouse ? window_SpeakInHouse->currentDialogue() : DIALOGUE_NULL; });
        test.startTaping();
        for (Condition condition : incapacitatingConditions) {
            SCOPED_TRACE(std::to_underlying(condition));
            ASSERT_NO_FATAL_FAILURE(selectAfflictedMember(game, condition));
            EXPECT_TRUE(text.back().contains(cannotActLine(member)));
            game.pressGuiButton("HouseDialogue_Option0"); // Where the hero's first option was.
            game.tick();
        }
        ASSERT_NO_FATAL_FAILURE(selectAfflictedMember(game, CONDITION_WEAK));
        EXPECT_FALSE(text.back().contains(cannotActLine(member)));
        if (!venue.firstOptionEndsVisit) {
            game.pressGuiButton("HouseDialogue_Option0");
            game.tick();
        }
        test.stopTaping();
        EXPECT_EQ(gold, tape(gold.front()));
        EXPECT_EQ(dialogue.front(), DIALOGUE_MAIN);
        EXPECT_EQ(dialogue.size(), venue.firstOptionEndsVisit ? 1 : 2);
        game.goToGame();
    }
}

GAME_TEST(MM8ServicePolicy, ShopServicePricesFollowReputationWithoutMerchant) {
    // Without Merchant, identify and repair fees rise and sale prices fall as the party's reputation worsens.
    createClassProfileHero(game);
    Character &hero = pParty->pCharacters[0];
    hero.setSkillValue(SKILL_MERCHANT, CombinedSkillValue());
    pParty->SetGold(1000);
    auto gold = tapes.gold();
    test.startTaping();
    for (int reputation : {-20, 0, 20}) {
        SCOPED_TRACE(reputation);
        auto unidentified = mm8::addItemById(&hero.inventory, static_cast<ItemId>(7));
        ASSERT_TRUE(unidentified);
        unidentified->flags &= ~ITEM_IDENTIFIED;
        auto broken = mm8::addItemById(&hero.inventory, static_cast<ItemId>(7), std::to_underlying(ITEM_IDENTIFIED));
        ASSERT_TRUE(broken);
        broken->SetBroken();
        auto sold = mm8::addItemById(&hero.inventory, static_cast<ItemId>(1), std::to_underlying(ITEM_IDENTIFIED));
        ASSERT_TRUE(sold);
        ASSERT_EQ(broken->GetValue(), 500);
        ASSERT_EQ(sold->GetValue(), 50);
        const Pointi soldPixel = itemPixel(sold);
        openWeaponShopInventoryService(game, 1, reputation);
        clickItem(game, itemPixel(unidentified));
        EXPECT_TRUE(unidentified->IsIdentified());
        openWeaponShopInventoryService(game, 2, reputation);
        clickItem(game, itemPixel(broken));
        EXPECT_FALSE(broken->IsBroken());
        openWeaponShopInventoryService(game, 0, reputation);
        clickItem(game, soldPixel);
        game.goToGame();
    }
    // At a reputation of 0 identify costs 75, repair 111 and the sale brings 14. A reputation of 20 either way moves
    // the fees by a fifth and the sale by a fifth of the item's value.
    EXPECT_EQ(gold, tape(1000, 940, 852, 876, 801, 690, 704, 614, 481, 485));
}
