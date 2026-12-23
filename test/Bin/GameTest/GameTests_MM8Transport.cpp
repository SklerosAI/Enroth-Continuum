#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ArrivalTestHelpers.h"
#include "MM8BountyTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Application/GameConfig.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8Executable.h"
#include "Engine/MM8/MM8PersonalBuffs.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8TravelRules.h"
#include "Engine/Party.h"
#include "Engine/PriceCalculator.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Snapshots/MM8SessionHeader.h"
#include "Engine/Tables/HouseTable.h"
#include "Engine/Tables/MapTable.h"
#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/Houses/Transport.h"
#include "GUI/UI/UIHouses.h"
#include "Utility/ScopeGuard.h"

struct RouteOwner {
    HouseId house;
    std::string map;
    int choice;
};

using RouteChoice = std::pair<int, RouteOwner>;
using ShownSchedule = std::tuple<int, int, std::array<std::string, mm8::kTransportChoiceCount>>;

static constexpr HouseId ravenshoreStable = static_cast<HouseId>(54);
static constexpr HouseId alvarStable = static_cast<HouseId>(55);
static constexpr HouseId daggerWoundShip = static_cast<HouseId>(63); // The Windling.
static constexpr HouseId ravenshoreShip = static_cast<HouseId>(64); // The Dauntless.
static constexpr HouseId shadowspireSmugglers = static_cast<HouseId>(65); // Smoke.

static std::vector<RouteChoice> authoredChoices() {
    // Every route of every stable and ship with an authored door. A choice repeating the one above it isn't listed.
    std::vector<RouteChoice> result;
    const auto &rules = mm8::travelRules();
    for (MapId map : pMapTable->pInfos.indices()) {
        const auto &file = pMapTable->pInfos[map].fileName;
        if (!file.ends_with(".odm"))
            continue;
        auto events = EvtProgram::load(engine->resources()->eventsData(file.substr(0, file.size() - 4) + ".evt"), GameTitle::MM8);
        for (auto trigger : events.enumerateTriggers(EVENT_SpeakInHouse)) {
            const auto house = events.instruction(trigger.eventId, trigger.eventStep).data.house_id;
            const int index = std::to_underlying(house) - mm8::kFirstTransportHouse;
            const auto listed = std::ranges::find(result, house, [](const RouteChoice &entry) { return entry.second.house; });
            if (index < 0 || index >= mm8::kTransportHouseCount || listed != result.end())
                continue;
            const auto &routes = rules.houseRoutes[index];
            for (int choice = 0; choice < mm8::kTransportChoiceCount; ++choice)
                if (routes[choice] != mm8::kNoTransportRoute && (choice == 0 || routes[choice] != routes[choice - 1]))
                    result.emplace_back(routes[choice], RouteOwner{house, file, choice});
        }
    }
    return result;
}

static std::map<int, RouteOwner> authoredRoutes() {
    std::map<int, RouteOwner> result;
    for (const auto &[route, owner] : authoredChoices())
        result.try_emplace(route, owner);
    return result;
}

static void createTravelParty(EngineController &game) {
    createClassProfileHero(game);
    bounty_test::recruitDeliveryCleric(game);
    engine->config->debug.NoDamage.setValue(true); // Explicit protection for door/arrival placement, not combat acceptance.
    // Grant route permissions before any destination is loaded, so its native reload script reveals gated ships.
    for (const auto &route : mm8::travelRules().routes)
        if (route.questBit)
            pParty->_questBits.set(static_cast<QuestBit>(route.questBit));
}

static void enterTransportHouse(EngineController &game, std::string_view map, HouseId house) {
    game.goToGame();
    if (map == "out02.odm")
        pParty->_questBits.reset(static_cast<QuestBit>(57)); // The native mainland ship door refuses entry while this flag is set.
    pack_test::enterOutdoorHouse(game, map, house);
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    if (currentHouseNpc == -1) {
        const auto proprietor = std::ranges::find(houseNpcs, HOUSE_PROPRIETOR, &HouseNpcDesc::type);
        ASSERT_NE(proprietor, houseNpcs.end());
        game.pressGuiButton(fmt::format("House_Npc{}", proprietor - houseNpcs.begin()));
        game.tick();
    }
    ASSERT_EQ(window_SpeakInHouse->houseId(), house);
}

static void enterRoute(EngineController &game, const RouteOwner &owner, const mm8::TransportRoute &route) {
    game.goToGame();
    game.teleportTo(pMapTable->GetMapInfo(owner.map), Vec3f(0, 0, 1000), 0);
    const int day = std::ranges::find(route.days, true) - route.days.begin();
    ASSERT_LT(day, 7);
    // Explicit calendar and route-permission fixtures. Never move the world calendar backwards between trips.
    pParty->playing_time += Duration::fromDays((day - pParty->uCurrentDayOfMonth % 7 + 7) % 7);
    restAndHeal(0_ticks);
    enterTransportHouse(game, owner.map, owner.house);
}

static void waitUntilOpen(EngineController &game, HouseId house, int weekday) {
    // Waits on the rest screen where the party stands. Schedules count weekdays as the day of the month modulo 7.
    game.goToGame();
    const int open = houseTable[house].uOpenTime;
    const int close = houseTable[house].uCloseTime;
    for (int wait = 0; pParty->uCurrentDayOfMonth % 7 != weekday || pParty->uCurrentHour < open || pParty->uCurrentHour >= close; ++wait) {
        if (wait == 16)
            throw Exception("Waiting didn't reach weekday {}", weekday);
        const bool today = pParty->uCurrentDayOfMonth % 7 == weekday && pParty->uCurrentHour < open;
        game.pressAndReleaseKey(PlatformKey::KEY_R);
        game.tick();
        if (current_screen_type != SCREEN_REST)
            throw Exception("The party can't rest on {}", pMapTable->pInfos[engine->_currentLoadedMapId].fileName);
        game.pressGuiButton(today ? "Rest_Wait1Hour" : "Rest_WaitTillDawn");
        game.tick();
        game.goToGame(); // Leaving the rest screen finishes the wait at once.
    }
}

static void waitInRavenshore(EngineController &game, int weekday) {
    if (pParty->uCurrentDayOfMonth % 7 == weekday)
        return;
    enterTransportHouse(game, "out02.odm", ravenshoreStable);
    waitUntilOpen(game, ravenshoreStable, weekday);
}

static int nextRunningDay(const mm8::TransportRoute &route) {
    for (int ahead = 0; ahead < 7; ++ahead)
        if (route.days[(pParty->uCurrentDayOfMonth + ahead) % 7])
            return (pParty->uCurrentDayOfMonth + ahead) % 7;
    throw Exception("The route never runs");
}

static RouteChoice choiceTo(const std::vector<RouteChoice> &choices, HouseId house, std::string_view map) {
    for (const auto &choice : choices)
        if (choice.second.house == house && static_cast<MapId>(mm8::travelRules().routes[choice.first].map) == pMapTable->GetMapInfo(map))
            return choice;
    throw Exception("House {} has no route to {}", std::to_underlying(house), map);
}

static std::string routeLine(const mm8::TransportRoute &route) {
    return localization->format(LSTR_D_DAYS_TO_S, std::max(1, route.travelDays), pMapTable->pInfos[static_cast<MapId>(route.map)].name);
}

static std::string optionLabel(int choice) {
    if (current_screen_type != SCREEN_HOUSE || !pDialogueWindow)
        return {};
    const auto button = std::ranges::find(pDialogueWindow->vButtons, fmt::format("HouseDialogue_Option{}", choice), &GUIButton::id);
    return button == pDialogueWindow->vButtons.end() ? std::string() : (*button)->label;
}

static ShownSchedule shownSchedule() {
    ShownSchedule result(-1, -1, {});
    if (current_screen_type != SCREEN_HOUSE || !window_SpeakInHouse)
        return result;
    std::get<0>(result) = pParty->uCurrentDayOfMonth % 7;
    std::get<1>(result) = std::to_underlying(window_SpeakInHouse->houseId());
    for (int choice = 0; choice < mm8::kTransportChoiceCount; ++choice)
        std::get<2>(result)[choice] = optionLabel(choice);
    return result;
}

static ShownSchedule expectedSchedule(const std::vector<RouteChoice> &choices, HouseId house, int weekday) {
    ShownSchedule result(weekday, std::to_underlying(house), {});
    for (const auto &[id, owner] : choices) {
        const auto &route = mm8::travelRules().routes[id];
        if (owner.house == house && route.days[weekday] && (!route.questBit || pParty->_questBits[static_cast<QuestBit>(route.questBit)]))
            std::get<2>(result)[owner.choice] = routeLine(route);
    }
    return result;
}

static int routeFare(HouseId houseId) {
    const auto &house = houseTable[houseId];
    const auto &rules = mm8::travelRules();
    const int base = (house.uType == HOUSE_TYPE_STABLE ? rules.stableFare : rules.boatFare) * house.fPriceMultiplier;
    return std::max(PriceCalculator::applyMerchantDiscount(&pParty->activeCharacter(), base), base / 3);
}

static void finishTravel(EngineController &game, MapId destination, Time planned = Time()) {
    for (int frame = 0; frame < 400; ++frame) {
        if (current_screen_type == SCREEN_GAME && engine->_currentLoadedMapId == destination && pParty->GetPlayingTime() >= planned)
            return;
        game.tick();
        if (pGameLoadingUI_ProgressBar->IsActive())
            game.skipLoadingScreen();
    }
    throw Exception("Native transport did not reach settled destination input");
}

static void firstBoat(EngineController &game, const std::function<void(const char *)> &capture = {}) {
    createTravelParty(game);
    const auto owners = authoredRoutes();
    const auto found = std::ranges::find_if(owners, [](const auto &entry) { return entry.second.map == "out01.odm"; });
    ASSERT_NE(found, owners.end());
    const auto &owner = found->second;
    const auto &route = mm8::travelRules().routes[found->first];
    enterRoute(game, owner, route);
    pParty->SetGold(200); // Funds and wounds isolate the paid departure and its autosave boundary.
    for (auto &member : pParty->pCharacters) {
        member.setSkillValue(SKILL_MERCHANT, CombinedSkillValue());
        member.health = 1;
        member.mana = 0;
        ASSERT_TRUE(mm8::applyPersonalBuff(&member.mm8CharacterBuffs[CHARACTER_BUFF_MM8_MISTFORM],
            pParty->GetPlayingTime() + Duration::fromDays(20), MASTERY_MASTER, 7));
    }
    const int fare = routeFare(owner.house);
    const auto departure = pParty->GetPlayingTime();
    const int food = pParty->GetFood();
    const auto origin = engine->_currentLoadedMapId;
    if (capture)
        capture("offer");
    game.pressGuiButton(fmt::format("HouseDialogue_Option{}", owner.choice));
    game.tick();
    EXPECT_EQ(pParty->GetGold(), engine->config->gameplay.FixTravelAutosave.value() ? 200 : 200 - fare);
    EXPECT_EQ(engine->_currentLoadedMapId, origin);
    EXPECT_EQ(pParty->GetPlayingTime(), departure);
    if (capture)
        capture("paid");
    finishTravel(game, static_cast<MapId>(route.map), departure + Duration::fromDays(std::max(1, route.travelDays)));
    EXPECT_EQ(pParty->GetGold(), 200 - fare);
    EXPECT_EQ(pParty->GetFood(), food);
    EXPECT_EQ(pParty->pCharacters.size(), 2);
    for (const auto &member : pParty->pCharacters) {
        EXPECT_EQ(member.health, member.GetMaxHealth());
        EXPECT_EQ(member.mana, member.GetMaxMana());
        EXPECT_FALSE(member.mm8CharacterBuffs[CHARACTER_BUFF_MM8_MISTFORM].Active());
    }
    if (capture)
        capture("arrived");
}

GAME_TEST(MM8Transport, NativePaymentPrecedesAutosaveAndTravelHealing) {
    const auto &exe = mm8::executable();
    ASSERT_EQ(exe.u8(0x4B766D), 0xE8);
    EXPECT_EQ(0x4B766D + 5 + exe.i32(0x4B766E), 0x4BE3E6);
    ASSERT_EQ(exe.u8(0x4BE3EE), 0xE8);
    EXPECT_EQ(0x4BE3EE + 5 + exe.i32(0x4BE3EF), 0x4931E5); // Pay before the departure delay.
    ASSERT_EQ(exe.u8(0x4B77DF), 0xE8);
    EXPECT_EQ(0x4B77DF + 5 + exe.i32(0x4B77E0), 0x45E3D2); // Native autosave on the cross-map branch.
    ASSERT_EQ(exe.u8(0x4B7850), 0xE8);
    EXPECT_EQ(0x4B7850 + 5 + exe.i32(0x4B7851), 0x4B2758);
    ASSERT_EQ(exe.u8(0x4B285B), 0xE8);
    EXPECT_EQ(0x4B285B + 5 + exe.i32(0x4B285C), 0x491B34); // Rest/heal follows save publication.
}

GAME_TEST(MM8Transport, EveryScheduledAuthoredRouteChargesOnceRefusesInsufficientGoldAndUsesNativeArrival) {
    createTravelParty(game);
    const auto owners = authoredRoutes();
    ASSERT_EQ(owners.size(), 24u); // One of the original twenty-five route records is not offered by an authored house.
    int dormant = 0;
    int completed = 0;
    for (const auto &[id, owner] : owners) {
        SCOPED_TRACE(id);
        const auto &route = mm8::travelRules().routes[id];
        if (std::ranges::none_of(route.days, [](bool active) {
                return active;
            })) {
            const auto peer = std::ranges::find_if(owners, [&](const auto &entry) {
                return entry.second.house == owner.house && std::ranges::any_of(mm8::travelRules().routes[entry.first].days,
                    [](bool active) { return active; });
            });
            ASSERT_NE(peer, owners.end());
            enterRoute(game, owner, mm8::travelRules().routes[peer->first]);
            const auto hidden = std::ranges::find(pDialogueWindow->vButtons, fmt::format("HouseDialogue_Option{}", owner.choice), &GUIButton::id);
            EXPECT_TRUE(hidden == pDialogueWindow->vButtons.end() || (*hidden)->label.empty());
            ++dormant;
            continue;
        }
        enterRoute(game, owner, route);
        const int fare = routeFare(owner.house);
        const auto before = pParty->GetPlayingTime();
        const auto origin = engine->_currentLoadedMapId;
        const int food = pParty->GetFood();
        const auto button = fmt::format("HouseDialogue_Option{}", owner.choice);
        pParty->SetGold(fare - 1);
        game.pressGuiButton(button);
        game.tick(2);
        EXPECT_EQ(pParty->GetGold(), fare - 1);
        EXPECT_EQ(pParty->GetPlayingTime(), before);
        EXPECT_EQ(engine->_currentLoadedMapId, origin);
        pParty->SetGold(fare);
        game.pressGuiButton(button);
        game.tick();
        EXPECT_EQ(pParty->GetGold(), static_cast<MapId>(route.map) == origin ? 0 : fare); // A cross-map fare waits for the departure autosave.
        const auto planned = before + Duration::fromDays(std::max(1, route.travelDays));
        finishTravel(game, static_cast<MapId>(route.map), planned);
        EXPECT_EQ(pParty->GetGold(), 0);
        EXPECT_EQ(pParty->GetFood(), food);
        EXPECT_LT(pParty->GetPlayingTime() - planned, Duration::fromMinutes(1));
        EXPECT_EQ(pParty->pos, route.pos.toFloat());
        EXPECT_EQ(pParty->_viewYaw, route.yaw);
        EXPECT_EQ(pParty->_viewPitch, 0);
        EXPECT_EQ(pParty->uFallStartZ, route.pos.z);
        settleOnArrivalFloor(game);
        expectStandingOnFloor();
        ++completed;
    }
    EXPECT_EQ(dormant, 2);
    EXPECT_EQ(completed, 22);
}

GAME_TEST(MM8Transport, FareLeavesWithTheDepartureAfterItsAutosave) {
    // The departure autosave was written after the fare was paid, so loading it lost the fare without the trip.
    auto &option = engine->config->gameplay.FixTravelAutosave;
    const bool initial = option.value();
    MM_AT_SCOPE_EXIT(option.setValue(initial));
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        option.setValue(fixed);
        createTravelParty(game);
        const auto owners = authoredRoutes();
        const auto found = std::ranges::find_if(owners, [](const auto &entry) { return entry.second.map == "out01.odm"; });
        ASSERT_NE(found, owners.end());
        const auto &route = mm8::travelRules().routes[found->first];
        enterRoute(game, found->second, route);
        pParty->SetGold(200);
        const int fare = routeFare(found->second.house);
        const Time arrival = pParty->GetPlayingTime() + Duration::fromDays(std::max(1, route.travelDays));
        auto purse = tapes.custom([arrival] { return std::pair<int, bool>(pParty->GetGold(), pParty->GetPlayingTime() >= arrival); });
        test.startTaping();
        game.tick();
        game.pressGuiButton(fmt::format("HouseDialogue_Option{}", found->second.choice));
        finishTravel(game, static_cast<MapId>(route.map), arrival);
        test.stopTaping();
        if (fixed)
            EXPECT_EQ(purse, tape(std::pair(200, false), std::pair(200 - fare, true))); // Paid in the departure frame, with the days of travel.
        else
            EXPECT_EQ(purse, tape(std::pair(200, false), std::pair(200 - fare, false), std::pair(200 - fare, true)));
    }
}

GAME_TEST(MM8Transport, StableAndBoatLeaveWhenTheFarewellEnds) {
    // The stable and the boat used fixed waits even when the proprietor had finished speaking.
    test.prepareForNextTest(16, RANDOM_ENGINE_MERSENNE_TWISTER);
    ASSERT_NO_FATAL_FAILURE(createTravelParty(game));
    const auto choices = authoredChoices();
    auto &option = engine->config->gameplay.FixTravelSpeechDelay;
    const bool previous = option.value();
    MM_AT_SCOPE_EXIT(option.setValue(previous));

    struct Sample {
        int64_t tick;
        ScreenType screen;
        DialogueId dialogue;
        Time time;
        bool operator==(const Sample &) const = default;
    };
    auto timeline = tapes.custom([] {
        return Sample{platform->tickCount(), current_screen_type,
            window_SpeakInHouse ? window_SpeakInHouse->currentDialogue() : DIALOGUE_NULL, pParty->GetPlayingTime()};
    });
    auto maps = tapes.custom([] { return engine->_currentLoadedMapId; });
    auto gold = tapes.gold();
    const auto journeys = std::array{std::tuple{ravenshoreStable, 1392, 1500}, std::tuple{daggerWoundShip, 994, 2500}};
    for (const auto &[house, farewell, original] : journeys) {
        const auto choice = std::ranges::find(choices, house, [](const RouteChoice &entry) { return entry.second.house; });
        ASSERT_NE(choice, choices.end());
        const auto &[routeId, owner] = *choice;
        const auto &route = mm8::travelRules().routes[routeId];
        const auto dest = static_cast<MapId>(route.map);
        const auto topic = static_cast<DialogueId>(std::to_underlying(DIALOGUE_TRANSPORT_SCHEDULE_1) + owner.choice);
        for (bool fixed : {true, false}) {
            SCOPED_TRACE(fmt::format("house {}, fixed {}", std::to_underlying(house), fixed));
            option.setValue(fixed);
            ASSERT_NO_FATAL_FAILURE(enterRoute(game, owner, route));
            constexpr int startingGold = 1000;
            pParty->SetGold(startingGold);
            const int fare = routeFare(house);
            ASSERT_FALSE(optionLabel(owner.choice).empty());

            const size_t firstSample = timeline.size();
            test.startTaping();
            game.tick();
            const Sample baseline = timeline.back();
            EXPECT_EQ(baseline.dialogue, DIALOGUE_MAIN);
            const Time arrival = baseline.time + Duration::fromDays(route.travelDays);
            game.pressGuiButton(fmt::format("HouseDialogue_Option{}", owner.choice));
            finishTravel(game, dest, arrival);
            test.stopTaping();

            const auto first = timeline.begin() + firstSample;
            const auto departure = std::ranges::find_if(first, timeline.end(), [arrival](const Sample &sample) { return sample.time >= arrival; });
            const auto booked = std::ranges::find(first, departure, topic, &Sample::dialogue);
            ASSERT_NE(departure, timeline.end());
            ASSERT_NE(booked, departure);
            EXPECT_EQ(booked->screen, SCREEN_HOUSE);
            const int expected = fixed ? farewell : original;
            EXPECT_GE(departure->tick - booked->tick, expected - 32);
            EXPECT_LE(departure->tick - booked->tick, expected + 48);
            EXPECT_EQ(maps.back(), dest);
            EXPECT_EQ(gold.back(), startingGold - fare);
        }
    }
}

GAME_TEST(MM8Transport, EveryHouseOffersEachOfItsRoutesOnlyOnTheWeekdaysItRuns) {
    // Every stable and ship shows the routes that run that day and nothing else, through a week of visits.
    createTravelParty(game);
    const auto choices = authoredChoices();
    std::map<std::string, std::vector<HouseId>> houses;
    for (const auto &[route, owner] : choices)
        if (!std::ranges::contains(houses[owner.map], owner.house))
            houses[owner.map].push_back(owner.house);
    std::vector<std::string> maps;
    for (const auto &[map, _] : houses)
        if (map != "out02.odm")
            maps.push_back(map);
    ASSERT_TRUE(houses.contains("out02.odm"));
    maps.push_back("out02.odm"); // The party waits out each night in Ravenshore.
    size_t houseCount = 0;
    for (const auto &[map, list] : houses)
        houseCount += list.size();
    EXPECT_EQ(houseCount, 11u);
    pParty->SetGold(1000); // More than any fare, so only the schedule can turn a click away.
    const int firstDay = pParty->uCurrentDayOfMonth % 7;
    auto gold = tapes.gold();
    auto shown = tapes.custom(shownSchedule);
    test.startTaping();
    for (int day = 0; day < 7; ++day) {
        waitUntilOpen(game, ravenshoreStable, (firstDay + day) % 7);
        for (const auto &map : maps) {
            for (HouseId house : houses[map]) {
                enterTransportHouse(game, map, house);
                if (std::get<2>(expectedSchedule(choices, house, (firstDay + day) % 7)) == std::array<std::string, mm8::kTransportChoiceCount>()) {
                    game.pressGuiButton("HouseDialogue_Option0"); // An empty schedule keeps the button where its first line would be.
                    game.tick(2); // The schedule opens, then turns the party away.
                }
            }
        }
    }
    test.stopTaping();
    EXPECT_EQ(gold, tape(1000));
    int offered = 0;
    int closed = 0;
    for (int weekday = 0; weekday < 7; ++weekday) {
        for (const auto &[map, list] : houses) {
            for (HouseId house : list) {
                SCOPED_TRACE(fmt::format("weekday {}, house {}", weekday, std::to_underlying(house)));
                const auto expected = expectedSchedule(choices, house, weekday);
                const auto lines = std::ranges::count_if(std::get<2>(expected), [](const std::string &line) { return !line.empty(); });
                const auto visits = shown.filter([&](const ShownSchedule &row) {
                    return std::get<0>(row) == weekday && std::get<1>(row) == std::to_underlying(house);
                });
                EXPECT_FALSE(visits.empty());
                const auto drawn = visits.filter([](const ShownSchedule &row) {
                    return std::ranges::any_of(std::get<2>(row), [](const std::string &line) { return !line.empty(); });
                });
                if (lines == 0) {
                    EXPECT_TRUE(drawn.empty());
                } else {
                    EXPECT_EQ(drawn, tape(expected));
                }
                offered += lines;
                closed += lines == 0;
            }
        }
    }
    EXPECT_EQ(offered, 56);
    EXPECT_EQ(closed, 24);
}

GAME_TEST(MM8Transport, GatedRouteCantBeBoughtFromAnEmptySchedule) {
    // A smuggler ship that sailed alone that day could be boarded without its quest bit by clicking the empty schedule.
    const auto &rules = mm8::travelRules();
    const auto &routes = rules.houseRoutes[std::to_underlying(shadowspireSmugglers) - mm8::kFirstTransportHouse];
    const auto &route = rules.routes[routes[0]];
    ASSERT_NE(route.questBit, 0);
    const auto sailsAlone = [&](int day) {
        return route.days[day] && std::ranges::none_of(routes, [&](int id) {
            return id != routes[0] && id != mm8::kNoTransportRoute && rules.routes[id].days[day];
        });
    };
    int day = 0;
    while (day < 7 && !sailsAlone(day))
        ++day;
    ASSERT_LT(day, 7);
    for (bool permitted : {false, true}) {
        SCOPED_TRACE(permitted);
        test.prepareForNextTest();
        createTravelParty(game);
        const MapId shadowspire = pMapTable->GetMapInfo("out06.odm");
        if (!permitted)
            pParty->_questBits.reset(static_cast<QuestBit>(route.questBit));
        waitUntilOpen(game, shadowspireSmugglers, day);
        enterTransportHouse(game, "out06.odm", shadowspireSmugglers);
        const int fare = routeFare(shadowspireSmugglers);
        pParty->SetGold(fare);
        auto gold = tapes.gold();
        auto map = tapes.map();
        auto line = tapes.custom([] { return optionLabel(0); });
        auto dialogue = tapes.custom([] { return window_SpeakInHouse ? window_SpeakInHouse->currentDialogue() : DIALOGUE_NULL; });
        test.startTaping();
        game.tick(); // Record the initial state.
        game.pressGuiButton("HouseDialogue_Option0");
        if (permitted) {
            finishTravel(game, static_cast<MapId>(route.map));
        } else {
            game.tick(2); // The schedule opens, then turns the party away.
        }
        test.stopTaping();
        if (permitted) {
            EXPECT_EQ(line.front(), routeLine(route));
            EXPECT_EQ(map, tape(shadowspire, static_cast<MapId>(route.map)));
            EXPECT_EQ(gold.frontBack(), tape(fare, 0));
        } else {
            EXPECT_EQ(line, tape(std::string()));
            EXPECT_EQ(dialogue, tape(DIALOGUE_MAIN, DIALOGUE_TRANSPORT_SCHEDULE_1, DIALOGUE_MAIN));
            EXPECT_EQ(map, tape(shadowspire));
            EXPECT_EQ(gold, tape(fare));
        }
    }
}

GAME_TEST(MM8Transport, EveryHouseSharingARouteSendsThePartyToItsArrivalForItsOwnFare) {
    // A route offered by two houses takes the party to the same arrival from either, for each house's own fare.
    createTravelParty(game);
    const auto owners = authoredRoutes();
    int checked = 0;
    for (const auto &[id, owner] : authoredChoices()) {
        const auto &route = mm8::travelRules().routes[id];
        if (owners.at(id).house == owner.house || std::ranges::none_of(route.days, std::identity()))
            continue; // The test that takes every scheduled route travels from the first house of each.
        SCOPED_TRACE(fmt::format("house {}, route {}", std::to_underlying(owner.house), id));
        waitInRavenshore(game, nextRunningDay(route));
        enterTransportHouse(game, owner.map, owner.house);
        const int fare = routeFare(owner.house);
        const auto button = fmt::format("HouseDialogue_Option{}", owner.choice);
        const MapId origin = pMapTable->GetMapInfo(owner.map);
        const MapId destination = static_cast<MapId>(route.map);

        pParty->SetGold(fare - 1);
        auto refusedGold = tapes.gold();
        auto refusedMap = tapes.map();
        auto refusedTime = tapes.time();
        auto status = tapes.statusBar();
        test.startTaping();
        game.pressGuiButton(button);
        game.tick(2); // The schedule opens, then turns the party away.
        test.stopTaping();
        EXPECT_EQ(refusedGold, tape(fare - 1));
        EXPECT_EQ(refusedMap, tape(origin));
        EXPECT_EQ(refusedTime.size(), 1u);
        EXPECT_CONTAINS(status, localization->str(LSTR_YOU_DONT_HAVE_ENOUGH_GOLD));

        pParty->SetGold(fare);
        auto gold = tapes.gold();
        auto map = tapes.map();
        auto time = tapes.time();
        test.startTaping();
        game.pressGuiButton(button);
        finishTravel(game, destination);
        test.stopTaping();
        EXPECT_EQ(gold.frontBack(), tape(fare, 0));
        EXPECT_EQ(map, tape(origin, destination));
        EXPECT_EQ((time.back() - time.front()).days(), std::max(1, route.travelDays));
        EXPECT_EQ(pParty->pos, route.pos.toFloat());
        EXPECT_EQ(pParty->_viewYaw, route.yaw);
        settleOnArrivalFloor(game);
        expectStandingOnFloor();
        ++checked;
    }
    EXPECT_EQ(checked, 6);
}

GAME_TEST(MM8Transport, WayBackBringsThePartyToWhereItLeft) {
    // A stable trip and a ship trip out of Ravenshore each come back on the destination's own route home.
    createTravelParty(game);
    const auto choices = authoredChoices();
    const auto &rules = mm8::travelRules();
    const MapId ravenshore = pMapTable->GetMapInfo("out02.odm");
    for (const auto &[home, away, awayHouse] : {std::tuple(ravenshoreStable, "out03.odm", alvarStable), std::tuple(ravenshoreShip, "out01.odm", daggerWoundShip)}) {
        SCOPED_TRACE(away);
        const auto out = choiceTo(choices, home, away);
        const auto back = choiceTo(choices, awayHouse, "out02.odm");
        const auto &outRoute = rules.routes[out.first];
        const auto &backRoute = rules.routes[back.first];
        const int outDays = std::max(1, outRoute.travelDays);
        const int backDays = std::max(1, backRoute.travelDays);
        int ahead = 0;
        while (ahead < 7 && (!outRoute.days[(pParty->uCurrentDayOfMonth + ahead) % 7] || !backRoute.days[(pParty->uCurrentDayOfMonth + ahead + outDays) % 7]))
            ++ahead;
        ASSERT_LT(ahead, 7); // Leave on a day that has the way back running on arrival.
        waitInRavenshore(game, (pParty->uCurrentDayOfMonth + ahead) % 7);
        enterTransportHouse(game, "out02.odm", home);
        const int outFare = routeFare(home);
        const int backFare = routeFare(awayHouse);
        pParty->SetGold(outFare + backFare);
        auto gold = tapes.gold();
        auto map = tapes.map();
        auto time = tapes.time();
        test.startTaping();
        game.pressGuiButton(fmt::format("HouseDialogue_Option{}", out.second.choice));
        finishTravel(game, pMapTable->GetMapInfo(away));
        enterTransportHouse(game, away, awayHouse);
        game.pressGuiButton(fmt::format("HouseDialogue_Option{}", back.second.choice));
        finishTravel(game, ravenshore);
        test.stopTaping();
        EXPECT_EQ(map, tape(ravenshore, pMapTable->GetMapInfo(away), ravenshore));
        EXPECT_EQ(gold, tape(outFare + backFare, backFare, 0));
        EXPECT_EQ((time.back() - time.front()).days(), outDays + backDays);
        EXPECT_EQ(pParty->pos, backRoute.pos.toFloat());
        EXPECT_EQ(pParty->_viewYaw, backRoute.yaw);
        settleOnArrivalFloor(game);
        expectStandingOnFloor();
    }
}

GAME_TEST(MM8Transport, DISABLED_WritePaidDepartureProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    auto &option = engine->config->gameplay.FixTravelAutosave;
    const bool initial = option.value();
    MM_AT_SCOPE_EXIT(option.setValue(initial));
    const auto &resources = engine->_mm8SessionResources->view();
    for (bool fixed : {false, true}) {
        SCOPED_TRACE(fixed);
        game.goToMainMenu();
        option.setValue(fixed);
        firstBoat(game);
        const auto saved = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), "autosave.mm8", resources);
        ASSERT_TRUE(saved);
        EXPECT_FALSE(saved->fromBackup);
        EXPECT_EQ(saved->session->header().mapName(), "out01.odm");
        EXPECT_EQ(saved->session->party().GetGold(), fixed ? 200 : pParty->GetGold());
        EXPECT_EQ(saved->session->party().pCharacters.size(), 2);
        EXPECT_EQ(saved->session->party().pCharacters[0].health, 1);
        EXPECT_TRUE(saved->session->party().pCharacters[0].mm8CharacterBuffs[CHARACTER_BUFF_MM8_MISTFORM].Active());
    }
    saveClassProfile(game, true); // Ordinary arrival checkpoint also satisfies the existing exact-profile reader guard.
}

GAME_TEST(MM8Transport, DISABLED_ReadPaidDepartureProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    engine->config->debug.NoDamage.setValue(true);
    loadClassProfile(game, "autosave.mm8");
    EXPECT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
    EXPECT_EQ(pParty->GetGold(), 200);
    EXPECT_EQ(pParty->pCharacters.size(), 2);
    EXPECT_EQ(pParty->pCharacters[0].health, 1);
    EXPECT_TRUE(pParty->pCharacters[0].mm8CharacterBuffs[CHARACTER_BUFF_MM8_MISTFORM].Active());
    game.tick(30); // Reload is settled departure input, without a pending paid ride or automatic refund.
    EXPECT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
    EXPECT_EQ(pParty->GetGold(), 200);
}

GAME_TEST(MM8Transport, DISABLED_PaidDepartureCapture) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *stem = std::getenv("MM8_TRANSPORT_CAPTURE_STEM");
    ASSERT_NE(stem, nullptr);
    firstBoat(game, [&](const char *name) {
        const auto path = fmt::format("{}-{}.png", stem, name);
        ASSERT_TRUE(isOffscreenCapturePath(path.c_str()));
        writeOffscreenCapture(path.c_str(), drawOffscreenGameFrame(game, true));
    });
}
