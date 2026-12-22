#include <algorithm>
#include <array>
#include <functional>
#include <memory>
#include <string>
#include <typeinfo>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "MM8GFPresentationTestHelpers.h"
#include "Engine/Evt/Processor.h"
#include "Engine/EngineCallObserver.h"
#include "Engine/MM8/MM8TravelRules.h"
#include "Engine/PriceCalculator.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/SaveLoad.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/MM8MapDecode.h"
#include "Engine/Snapshots/MM8SessionHeader.h"
#include "GUI/UI/Houses/Transport.h"
#include "Utility/ScopeGuard.h"

namespace {
constexpr int counterIndex = 74;
struct Route {
    std::string source;
    HouseId house;
    int choice;
    mm8::TransportRoute native;
};
Route findRoute(bool boat) {
    const auto &rules = mm8::travelRules();
    for (MapId map : pMapTable->pInfos.indices()) {
        const auto &file = pMapTable->pInfos[map].fileName;
        if (!file.ends_with(".odm")) continue;
        auto events = EvtProgram::load(engine->resources()->eventsData(file.substr(0, file.size() - 4) + ".evt"), GameTitle::MM8);
        for (const auto trigger : events.enumerateTriggers(EVENT_SpeakInHouse)) {
            const HouseId house = events.instruction(trigger.eventId, trigger.eventStep).data.house_id;
            const int index = std::to_underlying(house) - mm8::kFirstTransportHouse;
            if (index < 0 || index >= mm8::kTransportHouseCount || (houseTable[house].uType == HOUSE_TYPE_BOAT) != boat)
                continue;
            for (int choice = 0; choice < 4; ++choice) {
                const int id = rules.houseRoutes[index][choice];
                if (id == mm8::kNoTransportRoute) continue;
                const auto &route = rules.routes[id];
                const bool available = std::ranges::any_of(route.days, [](bool day) { return day; });
                if (static_cast<MapId>(route.map) != map && available)
                    return {file, house, choice, route};
            }
        }
    }
    throw Exception("No authored MM8 cross-map {} route for transport leave input", boat ? "boat" : "stable");
}
void enter(EngineController &game, const Route &route) {
    for (const auto &native : mm8::travelRules().routes)
        if (native.questBit) pParty->_questBits.set(static_cast<QuestBit>(native.questBit)); // Explicit availability fixture.
    if (route.source == "out02.odm") pParty->_questBits.reset(static_cast<QuestBit>(57));
    game.goToGame();
    game.teleportTo(pMapTable->GetMapInfo(route.source), Vec3f(0, 0, 1000), 0);
    const int day = std::ranges::find(route.native.days, true) - route.native.days.begin();
    pParty->playing_time += Duration::fromDays((day - pParty->uCurrentDayOfMonth % 7 + 7) % 7);
    restAndHeal(0_ticks); // Refresh the explicit calendar prerequisite without moving it backwards.
    pack_test::enterOutdoorHouse(game, route.source, route.house);
    if (currentHouseNpc == -1) {
        const auto host = std::ranges::find(houseNpcs, HOUSE_PROPRIETOR, &HouseNpcDesc::type);
        ASSERT_NE(host, houseNpcs.end());
        game.pressGuiButton(fmt::format("House_Npc{}", host - houseNpcs.begin()));
        game.tick();
    }
    ASSERT_EQ(window_SpeakInHouse->houseId(), route.house);
    pParty->pCharacters[0].health = 1;
    pParty->pCharacters[0].mana = 0;
    pParty->pCharacters[0].setSkillValue(SKILL_MERCHANT, CombinedSkillValue());
}
int fare(const Route &route) {
    const auto &rules = mm8::travelRules();
    const auto &house = houseTable[route.house];
    const int base = (house.uType == HOUSE_TYPE_STABLE ? rules.stableFare : rules.boatFare) * house.fPriceMultiplier;
    return std::max(PriceCalculator::applyMerchantDiscount(&pParty->activeCharacter(), base), base / 3);
}
void settle(EngineController &game, MapId map, Time time) {
    for (int frame = 0; frame < 400; ++frame) {
        if (current_screen_type == SCREEN_GAME && engine->_currentLoadedMapId == map && pParty->GetPlayingTime() >= time) return;
        game.tick();
        if (pGameLoadingUI_ProgressBar->IsActive()) game.skipLoadingScreen();
    }
    throw Exception("Transport lifecycle did not reach its settled destination");
}
class LeaveConsumer : public EngineCallObserver {
 public:
    explicit LeaveConsumer(EngineController &controller) : game(controller), source(engine->_currentLoadedMapId),
        original(engine->_localEventMap), previous(engine->callObserver) {
        // Explicit synthetic consumer: original transport scenes do not provide this observable counting/timing contract.
        // The native authored door/route/payment remain unchanged; only the source map's callback program is supplied.
        game.runGameRoutine([&] {
            EvtProgram program;
            EvtInstruction header(EVENT_OnMapLeave);
            program.add(60000, header);
            EvtInstruction add(EVENT_Add);
            add.step = 1;
            add.data.variable_descr = {VAR_MapPersistentVariable_74, 1};
            program.add(60000, add);
            EvtInstruction sound(EVENT_PlaySound);
            sound.step = 2;
            sound.data.sound_descr = {SOUND_error, 0, 0};
            program.add(60000, sound);
            EvtInstruction end(EVENT_Exit);
            end.step = 3;
            program.add(60000, end);
            engine->_localEventMap = std::move(program);
            onMapLoad();
            engine->_persistentVariables.mapVars[counterIndex] = 0;
        });
        decodeMM8OutdoorBase(engine->_mm8SessionResources->view().originalGames.read(pMapTable->pInfos[source].fileName), base.get());
        engine->callObserver = this;
    }
    ~LeaveConsumer() override {
        engine->callObserver = previous;
        if (engine->_currentLoadedMapId == source) {
            game.runGameRoutine([&] {
                engine->_localEventMap = original;
                onMapLoad();
            });
        }
    }
    int calls = 0;
    std::function<void()> callback;
    int parkedCounter() const {
        auto key = pMapTable->pInfos[source].fileName;
        key[key.find_last_of('.') + 1] = 'd';
        const auto found = pMapDeltas.find(key);
        if (found == pMapDeltas.end()) throw Exception("Native paid transport did not park its source map");
        const auto delta = std::make_unique<OutdoorDelta_MM8>();
        decodeMM8OutdoorDelta(found->second, *base, delta.get());
        return delta->eventVariables.mapVars[counterIndex];
    }

 private:
    void notify(EngineCall call, const std::type_info &type, const void *data) override {
        if (call == CALL_PLAY_SOUND && type == typeid(SoundId) && *static_cast<const SoundId *>(data) == SOUND_error &&
            engine->_currentLoadedMapId == source && engine->_persistentVariables.mapVars[counterIndex] == calls + 1) {
            ++calls;
            if (callback) callback();
        }
        if (previous) previous->dispatch(call, type, data);
    }
    EngineController &game;
    MapId source;
    EvtProgram original;
    EngineCallObserver *previous;
    // The native terrain arrays exceed 300KiB before vector metadata. Keep the complete decoded owner off
    // the control-thread stack, including in callers that instantiate this observer before their first statement.
    std::unique_ptr<OutdoorLocation_MM8> base = std::make_unique<OutdoorLocation_MM8>();
};
void paidBoat(EngineController &game, bool durable) {
    ASSERT_NO_FATAL_FAILURE(gf_mm8_test::create(game));
    const Route route = findRoute(true);
    ASSERT_NO_FATAL_FAILURE(enter(game, route));
    LeaveConsumer leave(game);
    const auto departure = pParty->GetPlayingTime();
    const int price = fare(route);
    pParty->SetGold(500); // Declared funds and wounds isolate callback ordering, not acquisition.
    leave.callback = [&] {
        EXPECT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo(route.source));
        EXPECT_EQ(engine->_persistentVariables.mapVars[counterIndex], 1);
        EXPECT_EQ(leave.parkedCounter(), 0); // Native paid autosave/RAM park precedes the fixed leave callback.
        EXPECT_EQ(pParty->GetPlayingTime(), departure);
        EXPECT_EQ(pParty->GetGold(), 500 - price);
        EXPECT_EQ(pParty->pCharacters[0].health, 1);
        if (durable) {
            const auto saved = fortune_test::saved("autosave.mm8");
            ASSERT_NE(saved->outdoorDelta(), nullptr);
            EXPECT_EQ(saved->outdoorDelta()->eventVariables.mapVars[counterIndex], 0);
            EXPECT_EQ(saved->header().mapName(), route.source);
            EXPECT_EQ(saved->party().GetGold(), 500); // The fare leaves after the departure autosave.
            EXPECT_EQ(saved->party().pCharacters[0].health, 1);
        }
    };
    game.pressGuiButton(fmt::format("HouseDialogue_Option{}", route.choice));
    game.tick();
    EXPECT_EQ(pParty->GetGold(), 500);
    ASSERT_NO_FATAL_FAILURE(settle(game, static_cast<MapId>(route.native.map), departure + Duration::fromDays(std::max(1, route.native.travelDays))));
    EXPECT_EQ(leave.calls, 1);
    EXPECT_EQ(leave.parkedCounter(), 1); // Post-callback RAM refresh preserves the source delta without rewriting autosave.
    EXPECT_EQ(pParty->pCharacters[0].health, pParty->pCharacters[0].GetMaxHealth());
    if (durable) {
        ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true));
    } else {
        game.teleportTo(pMapTable->GetMapInfo(route.source), Vec3f(0, 0, 1000), 0); // Explicit return placement, ordinary map ownership.
        EXPECT_EQ(engine->_persistentVariables.mapVars[counterIndex], 1);
        EXPECT_EQ(leave.calls, 1);
    }
}
} // namespace

GAME_TEST(MM8TransportLifecycle, PaidBoatAndStableLeaveOnceAfterParkingBeforeHealingAndNativeOffOrRefusalDoNotLeave) {
    const bool old = engine->config->gameplay.FixMM8TransportLeaveEvent.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8TransportLeaveEvent.setValue(old));
    engine->config->gameplay.FixMM8TransportLeaveEvent.setValue(true);
    ASSERT_NO_FATAL_FAILURE(paidBoat(game, false));
    // The owned authored-route census has no active same-map boat. That source branch has no invented player witness here.
    struct Case { bool boat; bool fixed; bool poor; };
    for (const auto &sample : std::array{Case{false, true, false}, Case{true, false, false}, Case{true, true, true}}) {
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(gf_mm8_test::create(game));
        engine->config->gameplay.FixMM8TransportLeaveEvent.setValue(sample.fixed);
        const Route route = findRoute(sample.boat);
        ASSERT_NO_FATAL_FAILURE(enter(game, route));
        LeaveConsumer leave(game);
        const int price = fare(route), funds = sample.poor ? price - 1 : price;
        pParty->SetGold(funds);
        const auto departure = pParty->GetPlayingTime();
        game.pressGuiButton(fmt::format("HouseDialogue_Option{}", route.choice));
        game.tick(2);
        if (sample.poor) {
            EXPECT_EQ(pParty->GetGold(), funds);
            EXPECT_EQ(pParty->GetPlayingTime(), departure);
            EXPECT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo(route.source));
        } else {
            ASSERT_NO_FATAL_FAILURE(settle(game, static_cast<MapId>(route.native.map),
                departure + Duration::fromDays(std::max(1, route.native.travelDays))));
            EXPECT_EQ(pParty->GetGold(), 0);
        }
        EXPECT_EQ(leave.calls, sample.fixed && !sample.poor ? 1 : 0);
    }
}

GAME_TEST(MM8TransportLifecycle, CallbackTransitionOwnsItsDestinationWithoutOldRouteTimeOrHealing) {
    ASSERT_NO_FATAL_FAILURE(gf_mm8_test::create(game));
    const bool old = engine->config->gameplay.FixMM8TransportLeaveEvent.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8TransportLeaveEvent.setValue(old));
    engine->config->gameplay.FixMM8TransportLeaveEvent.setValue(true);
    const Route route = findRoute(true);
    ASSERT_NO_FATAL_FAILURE(enter(game, route));
    LeaveConsumer leave(game);
    const MapId destination = pMapTable->GetMapInfo("out04.odm");
    ASSERT_NE(destination, static_cast<MapId>(route.native.map));
    ASSERT_NE(destination, pMapTable->GetMapInfo(route.source));
    const int price = fare(route);
    pParty->SetGold(price);
    const auto departure = pParty->GetPlayingTime();
    leave.callback = [&] { // Explicit synchronous callback transition fixture, not a new native story route.
        engine->_pendingTransition = MapDestination(destination, PartyPlacement(Vec3f(0, 0, 1000), 0, 0, 0));
        uGameState = GAME_STATE_CHANGE_LOCATION;
    };
    game.pressGuiButton(fmt::format("HouseDialogue_Option{}", route.choice));
    game.tick();
    ASSERT_NO_FATAL_FAILURE(settle(game, destination, departure));
    EXPECT_EQ(leave.calls, 1);
    EXPECT_EQ(pParty->GetGold(), 0);
    EXPECT_EQ(pParty->pCharacters[0].health, 1);
    EXPECT_LT(pParty->GetPlayingTime() - departure, Duration::fromMinutes(1));
}

GAME_TEST(MM8TransportLeaveProfile, DISABLED_WriteProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    engine->config->gameplay.FixMM8TransportLeaveEvent.setValue(true);
    ASSERT_NO_FATAL_FAILURE(paidBoat(game, true));
}

GAME_TEST(MM8TransportLeaveProfile, DISABLED_VerifyProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    engine->config->debug.NoDamage.setValue(true); // Explicit placement/transaction protection, not encounter acceptance.
    const Route route = findRoute(true);
    const auto arrived = fortune_test::saved("save000.mm8");
    const auto paid = fortune_test::saved("autosave.mm8");
    const auto bytes = Blob::copy(ufs->read("saves/autosave.mm8"));
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "save000.mm8", *arrived));
    game.teleportTo(pMapTable->GetMapInfo(route.source), Vec3f(0, 0, 1000), 0);
    EXPECT_EQ(engine->_persistentVariables.mapVars[counterIndex], 1); // Fresh arrival file retained the post-leave parked source.
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "autosave.mm8", *paid));
    EXPECT_EQ(engine->_persistentVariables.mapVars[counterIndex], 0); // Paid autosave predates callbacks and does not replay the ride.
    EXPECT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo(route.source));
    EXPECT_EQ(pParty->pCharacters[0].health, 1);
    game.tick(30);
    EXPECT_EQ(engine->_persistentVariables.mapVars[counterIndex], 0);
    EXPECT_EQ(ufs->read("saves/autosave.mm8").str(), bytes.str());
}
