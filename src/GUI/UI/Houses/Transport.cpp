#include "Transport.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <array>
#include <utility>
#include <vector>

#include "GUI/UI/UIStatusBar.h"
#include "GUI/GUIFont.h"
#include "GUI/GUIButton.h"
#include "GUI/GUIMessageQueue.h"

#include "Engine/Data/HouseEnumFunctions.h"
#include "Engine/AssetsManager.h"
#include "Engine/Localization.h"
#include "Engine/PartyPlacement.h"
#include "Engine/SaveLoad.h"
#include "Engine/PriceCalculator.h"
#include "Engine/Graphics/Camera.h"
#include "Engine/Objects/NPC.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Party.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Resources/LOD.h"
#include "Engine/MM8/MM8TravelRules.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Snapshots/MM8SessionBacking.h"

#include "Media/Audio/AudioPlayer.h"

#include "Utility/IndexedArray.h"

#include "Utility/AcceptanceRed.h"

struct TransportInfo {
    MapId uMapInfoID;
    std::array<unsigned char, 7> pSchedule;
    int uTravelTime; // In days.
    Vec3f arrivalPos;
    int arrival_view_yaw;
    QuestBit uQuestBit;  // quest bit required to set for this travel option to be enabled; otherwise 0
};

// 004F09B0
static constexpr std::array<TransportInfo, 35> transportSchedule = {{
//    location name        schedule            days  pos                     yaw   qbit
    { MAP_ERATHIA,         {1, 0, 1, 0, 1, 0, 0}, 2, {-18048,  4636,  833},  1536, QBIT_INVALID },  // for stable
    { MAP_TULAREAN_FOREST, {0, 1, 0, 1, 0, 1, 0}, 2, {-2527,  -6773,  1153}, 896,  QBIT_INVALID },
    { MAP_TATALIA,         {1, 0, 1, 0, 1, 0, 0}, 2, { 4730,  -10580, 320},  1024, QBIT_INVALID },
    { MAP_HARMONDALE,      {0, 1, 0, 1, 0, 1, 0}, 2, {-5692,   11137, 1},    1024, QBIT_INVALID },
    { MAP_DEYJA,           {1, 0, 0, 1, 0, 0, 0}, 3, { 7227,  -16007, 2625}, 640,  QBIT_INVALID },
    { MAP_BRACADA_DESERT,  {0, 0, 1, 0, 0, 1, 0}, 3, { 8923,   17191, 1},    512,  QBIT_INVALID },
    { MAP_AVLEE,           {1, 0, 1, 0, 1, 0, 0}, 3, { 17059,  12331, 512},  1152, QBIT_INVALID },
    { MAP_DEYJA,           {0, 1, 0, 0, 1, 0, 1}, 2, { 7227,  -16007, 2625}, 640,  QBIT_INVALID },
    { MAP_HARMONDALE,      {0, 1, 0, 1, 0, 1, 0}, 2, {-5692,   11137, 1},    1024, QBIT_INVALID },
    { MAP_ERATHIA,         {1, 0, 1, 0, 1, 0, 0}, 3, {-18048,  4636,  833},  1536, QBIT_INVALID },
    { MAP_TULAREAN_FOREST, {0, 1, 0, 1, 0, 1, 0}, 2, {-2527,  -6773,  1153}, 896,  QBIT_INVALID },
    { MAP_ERATHIA,         {1, 0, 1, 0, 1, 0, 1}, 3, {-18048,  4636,  833},  1536, QBIT_INVALID },
    { MAP_HARMONDALE,      {0, 1, 0, 0, 0, 1, 0}, 5, {-5692,   11137, 1},    1024, QBIT_INVALID },
    { MAP_ERATHIA,         {0, 1, 0, 1, 0, 1, 0}, 2, {-18048,  4636,  833},  1536, QBIT_INVALID },
    { MAP_TULAREAN_FOREST, {0, 1, 0, 1, 0, 1, 0}, 3, {-2527,  -6773,  1153}, 896,  QBIT_INVALID },
    { MAP_DEYJA,           {0, 0, 1, 0, 0, 0, 1}, 5, { 7227,  -16007, 2625}, 640,  QBIT_INVALID },
    { MAP_TATALIA,         {0, 1, 0, 1, 0, 1, 0}, 2, {-2183,  -6941,  97},   0,    QBIT_INVALID },
    { MAP_AVLEE,           {1, 0, 0, 0, 1, 0, 0}, 4, { 7913,   9476,  193},  0,    QBIT_INVALID },
    { MAP_EVENMORN_ISLAND, {0, 0, 0, 0, 0, 0, 1}, 7, { 15616,  6390,  193},  1536, QBIT_EVENMORN_MAP_GIVEN },
    { MAP_BRACADA_DESERT,  {0, 0, 1, 0, 0, 0, 0}, 6, { 19171, -19722, 193},  1024, QBIT_INVALID },
    { MAP_AVLEE,           {0, 1, 0, 1, 0, 1, 0}, 3, { 7913,   9476,  193},  0,    QBIT_INVALID },
    { MAP_BRACADA_DESERT,  {1, 0, 1, 0, 0, 0, 0}, 6, { 19171, -19722, 193},  1024, QBIT_INVALID },
    { MAP_TATALIA,         {1, 0, 1, 0, 1, 0, 0}, 4, {-2183,  -6941,  97},   0,    QBIT_INVALID },
    { MAP_TULAREAN_FOREST, {0, 0, 0, 0, 0, 1, 0}, 6, {-709,   -14087, 193},  1024, QBIT_INVALID },  // for boat
    { MAP_ERATHIA,         {0, 0, 0, 0, 0, 0, 1}, 6, {-10471,  13497, 193},  1536, QBIT_INVALID },
    { MAP_EVENMORN_ISLAND, {0, 1, 0, 1, 0, 0, 0}, 1, { 15616,  6390,  193},  1536, QBIT_EVENMORN_MAP_GIVEN },
    { MAP_BRACADA_DESERT,  {0, 1, 0, 1, 0, 0, 0}, 1, { 19171, -19722, 193},  1024, QBIT_INVALID },
    { MAP_ERATHIA,         {0, 1, 0, 1, 0, 1, 0}, 2, {-10471,  13497, 193},  1536, QBIT_INVALID },
    { MAP_BRACADA_DESERT,  {1, 0, 1, 0, 0, 0, 0}, 4, { 19171, -19722, 193},  1024, QBIT_INVALID },
    { MAP_EVENMORN_ISLAND, {0, 0, 0, 0, 0, 0, 1}, 5, { 15616,  6390,  193},  1536, QBIT_EVENMORN_MAP_GIVEN },
    { MAP_AVLEE,           {0, 0, 0, 0, 1, 0, 0}, 5, { 7913,   9476,  193},  0,    QBIT_INVALID },
    { MAP_ERATHIA,         {0, 1, 0, 0, 0, 1, 0}, 4, {-10471,  13497, 193},  1536, QBIT_INVALID },
    { MAP_TULAREAN_FOREST, {1, 0, 1, 0, 1, 0, 0}, 3, {-709,   -14087, 193},  1024, QBIT_INVALID },
    { MAP_TATALIA,         {0, 0, 0, 1, 0, 0, 0}, 5, {-2183,  -6941,  97},   0,    QBIT_INVALID },
    { MAP_ARENA,           {0, 0, 0, 0, 0, 0, 1}, 4, { 3844,   2906,  193},  512,  QBIT_INVALID }
}};

static constexpr IndexedArray<std::array<int, 4>, HOUSE_FIRST_TRANSPORT, HOUSE_LAST_TRANSPORT> transportRoutes = {
    {HOUSE_STABLE_HARMONDALE,       { 0, 1, 1, 34 }},
    {HOUSE_STABLE_ERATHIA,          { 2, 3, 4, 5 }},
    {HOUSE_STABLE_TULAREAN_FOREST,  { 6, 7, 8, 8 }},
    {HOUSE_STABLE_DEYJA,            { 9, 10, 10, 10 }},
    {HOUSE_STABLE_BRACADA_DESERT,   { 11, 11, 12, 12 }},
    {HOUSE_STABLE_TATALIA,          { 13, 13, 13, 13 }},
    {HOUSE_STABLE_AVLEE,            { 14, 14, 15, 15 }},
    {HOUSE_61,                      { 255, 255, 255, 255 }},
    {HOUSE_62,                      { 255, 255, 255, 255 }},
    {HOUSE_BOAT_EMERALD_ISLAND,     { 255, 255, 255, 255 }},
    {HOUSE_BOAT_ERATHIA,            { 16, 17, 18, 19 }},
    {HOUSE_BOAT_TULAREAN_FOREST,    { 18, 20, 21, 21 }},
    {HOUSE_BOAT_BRACADA_DESERT,     { 22, 23, 24, 25 }},
    {HOUSE_BOAT_EVENMORN_ISLAND,    { 22, 22, 23, 23 }},
    {HOUSE_68,                      { 255, 255, 255, 255 }},
    {HOUSE_BOAT_TATALIA,            { 27, 28, 29, 30 }},
    {HOUSE_BOAT_AVLEE,              { 31, 32, 33, 33 }},
    {HOUSE_71,                      { 24, 24, 24, 24 }},
    {HOUSE_72,                      { 255, 255, 255, 255 }},
    {HOUSE_73,                      { 255, 255, 255, 255 }}
};

static TransportInfo mm8Route(int routeId) {
    const mm8::TransportRoute &route = mm8::travelRules().routes.at(routeId);
    TransportInfo result;
    result.uMapInfoID = static_cast<MapId>(route.map);
    for (int day = 0; day < 7; day++)
        result.pSchedule[day] = route.days[day];
    result.uTravelTime = std::max(1, route.travelDays);
    result.arrivalPos = route.pos.toFloat();
    result.arrival_view_yaw = route.yaw;
    result.uQuestBit = static_cast<QuestBit>(route.questBit);
    return result;
}

static TransportInfo transportRoute(int routeId) {
    if (engine->gameTitle() == GameTitle::MM8)
        return mm8Route(routeId);
    return transportSchedule[routeId];
}

static const std::array<int, 4> &houseRoutes(HouseId houseId) {
    if (engine->gameTitle() == GameTitle::MM8)
        return mm8::travelRules().houseRoutes.at(std::to_underlying(houseId) - mm8::kFirstTransportHouse);
    return transportRoutes[houseId];
}

/**
 * @offset 0x4B761B
 */
static int mm8Fare(const Character *character, const HouseData &house) {
    const int fare = (house.uType == HOUSE_TYPE_STABLE ? mm8::travelRules().stableFare : mm8::travelRules().boatFare) * house.fPriceMultiplier;
    return std::max(PriceCalculator::applyMerchantDiscount(character, fare), fare / 3);
}

static int fare(const Character *character, const HouseData &house) {
    if (engine->gameTitle() == GameTitle::MM8)
        return mm8Fare(character, house);
    return PriceCalculator::transportCostForPlayer(character, house);
}

static bool isRouteOffered(const TransportInfo &route) {
    return route.pSchedule[pParty->uCurrentDayOfMonth % 7] && (route.uQuestBit == QBIT_INVALID || pParty->_questBits[route.uQuestBit]);
}

void GUIWindow_Transport::mainDialogue() {
    Recti travel_window = this->frameRect;
    travel_window.x = SIDE_TEXT_BOX_POS_X;
    travel_window.w = SIDE_TEXT_BOX_WIDTH;

    assert(pParty->hasActiveCharacter());

    if (!checkIfPlayerCanInteract()) {
        return;
    }

    std::vector<std::string> optionsText;
    int price = fare(&pParty->activeCharacter(), houseTable[houseId()]);
    std::string travelCost = localization->format(LSTR_TRAVEL_COST_D_GOLD, price);
    int startingOffset = assets->pFontArrus->CalcTextHeight(travelCost, travel_window.w, 0) + (assets->pFontArrus->GetHeight() - 3) + 146;
    int lastsched = 255;
    bool hasActiveRoute = false;

    for (int schedule_id : houseRoutes(houseId())) {
        bool routeActive = false;

        if (schedule_id != 255 && (lastsched != schedule_id)) {
            assert(schedule_id < transportSchedule.size());
            routeActive = isRouteOffered(transportRoute(schedule_id));
        }

        lastsched = schedule_id;

        if (routeActive) {
            int travel_time = getTravelTimeTransportDays(schedule_id);
            optionsText.push_back(localization->format(LSTR_D_DAYS_TO_S, travel_time, pMapTable->pInfos[transportRoute(schedule_id).uMapInfoID].name));
            hasActiveRoute = true;
        } else {
            optionsText.push_back("");
        }
    }

    if (hasActiveRoute) {
        DrawTitleText(assets->pFontArrus.get(), 0, 146, colorTable.White, travelCost, 3, travel_window);
        drawOptions(optionsText, colorTable.PaleCanary, startingOffset, true);
    } else {
        int textHeight = assets->pFontArrus->CalcTextHeight(localization->str(LSTR_SORRY_COME_BACK_ANOTHER_DAY), travel_window.w, 0);
        int vertMargin = (SIDE_TEXT_BOX_BODY_TEXT_HEIGHT - textHeight) / 2 + SIDE_TEXT_BOX_BODY_TEXT_OFFSET;
        DrawTitleText(assets->pFontArrus.get(), 0, vertMargin, colorTable.White, localization->str(LSTR_SORRY_COME_BACK_ANOTHER_DAY), 3, travel_window);
    }
}

void GUIWindow_Transport::transportDialogue() {
    if (_departureTime) {
        if (platform->tickCount() >= *_departureTime) {
            if (!depart())
                return;
            houseDialogueGoBackToTop();
            engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 0, 0);
        }
        return;
    }

    int pPrice = fare(&pParty->activeCharacter(), houseTable[houseId()]);

    if (pParty->GetGold() < pPrice) {
        engine->_statusBar->setEvent(LSTR_YOU_DONT_HAVE_ENOUGH_GOLD);
        playHouseSound(houseId(), HOUSE_SOUND_TRANSPORT_NOT_ENOUGH_GOLD);
        engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 1, 0);
        return;
    }

    int choice_id = std::to_underlying(_currentDialogue) - std::to_underlying(DIALOGUE_TRANSPORT_SCHEDULE_1);
    int routeId = houseRoutes(houseId())[choice_id];
    if (engine->gameTitle() == GameTitle::MM8 && routeId == mm8::kNoTransportRoute) {
        engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 0, 0);
        return;
    }
    const TransportInfo route = transportRoute(routeId);

    if (isRouteOffered(route)) {
        const bool crossMap = engine->_currentLoadedMapId != route.uMapInfoID;
        if (engine->gameTitle() != GameTitle::MM8 && crossMap)
            autoSave();

        if (engine->gameTitle() == GameTitle::MM8 && crossMap && engine->config->gameplay.FixTravelAutosave.value())
            _unpaidFare = pPrice;
        else
            pParty->TakeGold(pPrice);
        playHouseSound(houseId(), HOUSE_SOUND_TRANSPORT_TRAVEL);

        SpeechId pSpeech;
        if (isBoat(houseId())) {
            pSpeech = SPEECH_TRAVEL_BOAT;
        } else {
            pSpeech = SPEECH_TRAVEL_HORSE;
        }

        pParty->activeCharacter().playReaction(pSpeech);
        _routeId = routeId;
        if (engine->gameTitle() == GameTitle::MM8) {
            const int64_t originalDelay = isBoat(houseId()) ? 2500 : 1500;
            int64_t delay = originalDelay;
            if (engine->config->gameplay.FixTravelSpeechDelay.value() && !acceptanceRed("travel-delay")) {
                const int64_t farewell = houseSoundLengthMs(houseId(), HOUSE_SOUND_TRANSPORT_TRAVEL);
                if (farewell > 0)
                    delay = std::min(farewell, originalDelay + 500);
            }
            _departureTime = platform->tickCount() + delay;
        } else {
            _departureTime = platform->tickCount() + houseSoundLengthMs(houseId(), HOUSE_SOUND_TRANSPORT_TRAVEL);
        }
        return;
    }

    pAudioPlayer->playUISound(SOUND_error);
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 0, 0);
}

bool GUIWindow_Transport::depart() {
    const TransportInfo route = transportRoute(_routeId);
    _departureTime.reset();
    if (engine->gameTitle() == GameTitle::MM8 && engine->_currentLoadedMapId != route.uMapInfoID) {
        autoSave(); // MM8 saves the departure before advancing time or healing.
        if (_unpaidFare)
            pParty->TakeGold(*std::exchange(_unpaidFare, std::nullopt));
        if (engine->config->gameplay.FixMM8TransportLeaveEvent.value()) {
            const Party *sourceParty = pParty;
            const MapId sourceMap = engine->_currentLoadedMapId;
            const uint64_t sourceGeneration = mm8SessionBackingGeneration();
            const GameState sourceState = uGameState;
            const GUIWindow_House *sourceHouse = window_SpeakInHouse.get();
            const GUIWindow *sourceMenu = pGUIWindow_CurrentMenu.get();
            onMapLeave(); // GrayFace's cross-map hook runs after autosave, before destination publication and healing.
            if (pParty != sourceParty || engine->_currentLoadedMapId != sourceMap || mm8SessionBackingGeneration() != sourceGeneration ||
                uGameState != sourceState || engine->_pendingTransition || window_SpeakInHouse.get() != sourceHouse ||
                pGUIWindow_CurrentMenu.get() != sourceMenu)
                return false; // A nested source callback owns its transition/session/window; never publish the former route's tail.
            mm8::parkCurrentMapAfterTransportLeave(*sourceParty, sourceMap, sourceGeneration);
        }
    }
    restAndHeal(Duration::fromDays(getTravelTimeTransportDays(_routeId)));

    if (engine->_currentLoadedMapId != route.uMapInfoID) {
        engine->_pendingTransition = MapDestination(route.uMapInfoID, PartyPlacement(route.arrivalPos, route.arrival_view_yaw, 0, 0));
        engineFlags |= ENGINE_SKIP_NEXT_WORLD_UPDATE;
        uGameState = GAME_STATE_CHANGE_LOCATION;
    } else {
        pCamera3D->_viewYaw = 0;
        pParty->pos = route.arrivalPos;
        pParty->uFallStartZ = pParty->pos.z;
        pParty->_viewPitch = 0;
        pParty->_viewYaw = route.arrival_view_yaw;
    }
    return true;
}

void GUIWindow_Transport::houseSpecificDialogue() {
    assert(pParty->hasActiveCharacter());

    switch (_currentDialogue) {
      case DIALOGUE_MAIN:
        mainDialogue();
        break;
      case DIALOGUE_TRANSPORT_SCHEDULE_1:
      case DIALOGUE_TRANSPORT_SCHEDULE_2:
      case DIALOGUE_TRANSPORT_SCHEDULE_3:
      case DIALOGUE_TRANSPORT_SCHEDULE_4:
        transportDialogue();
        break;
      default:
        break;
    }
}

void GUIWindow_Transport::updateDialogueOnEscape() {
    if (_departureTime)
        return; // The party has paid and can't go back to the menu.
    GUIWindow_House::updateDialogueOnEscape();
}

void GUIWindow_Transport::houseDialogueOptionSelected(DialogueId option) {
    _currentDialogue = option;
}

std::vector<DialogueId> GUIWindow_Transport::listDialogueOptions() {
    switch (_currentDialogue) {
      case DIALOGUE_MAIN:
        return {DIALOGUE_TRANSPORT_SCHEDULE_1, DIALOGUE_TRANSPORT_SCHEDULE_2, DIALOGUE_TRANSPORT_SCHEDULE_3, DIALOGUE_TRANSPORT_SCHEDULE_4};
      default:
        return {};
    }
}

int GUIWindow_Transport::getTravelTimeTransportDays(int schedule_id) {
    if (engine->gameTitle() == GameTitle::MM8)
        return transportRoute(schedule_id).uTravelTime;
    int travel_time = transportSchedule[schedule_id].uTravelTime;
    if (isBoat(houseId())) {
        if (CheckHiredNPCSpeciality(NPC_PROFESSION_SAILOR))
            travel_time -= 2;
        if (CheckHiredNPCSpeciality(NPC_PROFESSION_NAVIGATOR))
            travel_time -= 3;
        if (CheckHiredNPCSpeciality(NPC_PROFESSION_PIRATE))
            travel_time -= 2;
    } else {
        if (CheckHiredNPCSpeciality(NPC_PROFESSION_HORSEMAN))
            travel_time -= 2;
    }
    if (CheckHiredNPCSpeciality(NPC_PROFESSION_EXPLORER))
        travel_time -= 1;
    if (travel_time < 1)
        travel_time = 1;
    return travel_time;
}

bool isTravelAvailable(HouseId houseId) {
    for (int schedule : houseRoutes(houseId)) {
        if (engine->gameTitle() == GameTitle::MM8 && schedule == mm8::kNoTransportRoute)
            continue;
        if (isRouteOffered(transportRoute(schedule)))
            return true;
    }
    return false;
}
