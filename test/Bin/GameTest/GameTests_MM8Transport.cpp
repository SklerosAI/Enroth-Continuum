#include <algorithm>
#include <cstdlib>
#include <functional>
#include <map>
#include <string>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "MM8ArrivalTestHelpers.h"
#include "MM8BountyTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Application/GameConfig.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/MM8/MM8Executable.h"
#include "Engine/MM8/MM8PersonalBuffs.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8TravelRules.h"
#include "Engine/PriceCalculator.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Snapshots/MM8SessionHeader.h"
#include "GUI/UI/Houses/Transport.h"
#include "Utility/ScopeGuard.h"

struct RouteOwner {
    HouseId house;
    std::string map;
    int choice;
};

static std::map<int, RouteOwner> authoredRoutes() {
    std::map<int, RouteOwner> result;
    const auto &rules = mm8::travelRules();
    for (MapId map : pMapTable->pInfos.indices()) {
        const auto &file = pMapTable->pInfos[map].fileName;
        if (!file.ends_with(".odm"))
            continue;
        auto events = EvtProgram::load(engine->resources()->eventsData(file.substr(0, file.size() - 4) + ".evt"), GameTitle::MM8);
        for (auto trigger : events.enumerateTriggers(EVENT_SpeakInHouse)) {
            const auto house = events.instruction(trigger.eventId, trigger.eventStep).data.house_id;
            const int index = std::to_underlying(house) - mm8::kFirstTransportHouse;
            if (index < 0 || index >= mm8::kTransportHouseCount)
                continue;
            for (int choice = 0; choice < 4; ++choice) {
                const int route = rules.houseRoutes[index][choice];
                if (route != mm8::kNoTransportRoute)
                    result.try_emplace(route, RouteOwner{house, file, choice});
            }
        }
    }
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

static void enterRoute(EngineController &game, const RouteOwner &owner, const mm8::TransportRoute &route) {
    game.goToGame();
    if (owner.map == "out02.odm")
        pParty->_questBits.reset(static_cast<QuestBit>(57)); // The native mainland ship door refuses entry while this flag is set.
    game.teleportTo(pMapTable->GetMapInfo(owner.map), Vec3f(0, 0, 1000), 0);
    const int day = std::ranges::find(route.days, true) - route.days.begin();
    ASSERT_LT(day, 7);
    // Explicit calendar and route-permission fixtures. Never move the world calendar backwards between trips.
    pParty->playing_time += Duration::fromDays((day - pParty->uCurrentDayOfMonth % 7 + 7) % 7);
    restAndHeal(0_ticks);
    pack_test::enterOutdoorHouse(game, owner.map, owner.house);
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    if (currentHouseNpc == -1) {
        const auto proprietor = std::ranges::find(houseNpcs, HOUSE_PROPRIETOR, &HouseNpcDesc::type);
        ASSERT_NE(proprietor, houseNpcs.end());
        game.pressGuiButton(fmt::format("House_Npc{}", proprietor - houseNpcs.begin()));
        game.tick();
    }
    ASSERT_EQ(window_SpeakInHouse->houseId(), owner.house);
}

static int routeFare(const RouteOwner &owner) {
    const auto &house = houseTable[owner.house];
    const auto &rules = mm8::travelRules();
    const int base = (house.uType == HOUSE_TYPE_STABLE ? rules.stableFare : rules.boatFare) * house.fPriceMultiplier;
    return std::max(PriceCalculator::applyMerchantDiscount(&pParty->activeCharacter(), base), base / 3);
}

static void finishTravel(EngineController &game, MapId destination, Time planned) {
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
    const int fare = routeFare(owner);
    const auto departure = pParty->GetPlayingTime();
    const int food = pParty->GetFood();
    const auto origin = engine->_currentLoadedMapId;
    if (capture)
        capture("offer");
    game.pressGuiButton(fmt::format("HouseDialogue_Option{}", owner.choice));
    game.tick();
    EXPECT_EQ(pParty->GetGold(), 200);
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
        const int fare = routeFare(owner);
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
    AnyConfigEntry *option = engine->config->gameplay.entry("fix_travel_autosave");
    ASSERT_NE(option, nullptr);
    const std::string initial = option->string();
    MM_AT_SCOPE_EXIT(option->setString(initial));
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        option->setString(fixed ? "true" : "false");
        createTravelParty(game);
        const auto owners = authoredRoutes();
        const auto found = std::ranges::find_if(owners, [](const auto &entry) { return entry.second.map == "out01.odm"; });
        ASSERT_NE(found, owners.end());
        const auto &route = mm8::travelRules().routes[found->first];
        enterRoute(game, found->second, route);
        pParty->SetGold(200);
        const int fare = routeFare(found->second);
        const Time arrival = pParty->GetPlayingTime() + Duration::fromDays(std::max(1, route.travelDays));
        auto purse = tapes.custom([arrival] { return std::pair<int, bool>(pParty->GetGold(), pParty->GetPlayingTime() >= arrival); });
        test.startTaping();
        game.tick(); // Record the initial state.
        game.pressGuiButton(fmt::format("HouseDialogue_Option{}", found->second.choice));
        finishTravel(game, static_cast<MapId>(route.map), arrival);
        test.stopTaping();
        if (fixed)
            EXPECT_EQ(purse, tape(std::pair(200, false), std::pair(200 - fare, true))); // Paid in the departure frame, with the days of travel.
        else
            EXPECT_EQ(purse, tape(std::pair(200, false), std::pair(200 - fare, false), std::pair(200 - fare, true)));
    }
}

GAME_TEST(MM8Transport, DISABLED_WritePaidDepartureProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    firstBoat(game);
    const auto &resources = engine->_mm8SessionResources->view();
    const auto saved = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), "autosave.mm8", resources);
    ASSERT_TRUE(saved);
    EXPECT_FALSE(saved->fromBackup);
    EXPECT_EQ(saved->session->header().mapName(), "out01.odm");
    EXPECT_EQ(saved->session->party().GetGold(), 200);
    EXPECT_EQ(saved->session->party().pCharacters.size(), 2);
    EXPECT_EQ(saved->session->party().pCharacters[0].health, 1);
    EXPECT_TRUE(saved->session->party().pCharacters[0].mm8CharacterBuffs[CHARACTER_BUFF_MM8_MISTFORM].Active());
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
