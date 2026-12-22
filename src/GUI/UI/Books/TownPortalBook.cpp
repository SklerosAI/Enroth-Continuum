#include "TownPortalBook.h"

#include <array>
#include <string_view>
#include <utility>

#include "Engine/AssetsManager.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Localization.h"
#include "Engine/MM6/MM6MapTransition.h"
#include "Engine/Party.h"
#include "Engine/PartyPlacement.h"
#include "Engine/Pid.h"
#include "Engine/SaveLoad.h"
#include "Engine/Objects/Actor.h"
#include "Engine/TurnEngine/TurnEngine.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Graphics/Viewport.h"
#include "Engine/Graphics/Image.h"
#include "Engine/MM8/MM8TravelRules.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/UI/UIStatusBar.h"
#include "GUI/UI/UIGame.h"

#include "Media/Audio/AudioPlayer.h"

#include "Io/Mouse.h"

#include "Library/Geometry/Rect.h"
#include "Utility/ScopedRollback.h"

struct TownPortalData {
    Vec3f pos;
    int viewYaw;
    int viewPitch;
    MapId mapInfoID;
    QuestBit qBit;
};

static const int TOWN_PORTAL_DESTINATION_COUNT = 6;
static const int TOWN_PORTAL_DESTINATION_COUNT_WITH_CHEATS = 6 + 14;

std::array<TownPortalData, TOWN_PORTAL_DESTINATION_COUNT_WITH_CHEATS> townPortalList = {{
    {Vec3f( -5121,   2107,    1), 1536, 0, MAP_CASTLE_HARMONDALE,    QBIT_TOWN_PORTAL_TO_HARMONDALE},
    {Vec3f(-15148, -10240, 1473),    0, 0, MAP_TULAREAN_FOREST,      QBIT_TOWN_PORTAL_TO_TULAREAN_FOREST},
    {Vec3f(-10519,   5375,  753),  512, 0, MAP_ERATHIA,              QBIT_TOWN_PORTAL_TO_ERATHIA},
    {Vec3f(  3114, -11055,  513),    0, 0, MAP_MOUNT_NIGHON,         QBIT_TOWN_PORTAL_TO_MOUNT_NIGHON},
    {Vec3f(  -158,   7624,    1),  512, 0, MAP_CELESTE,              QBIT_TOWN_PORTAL_TO_CELESTE},
    {Vec3f( -1837,  -4247,   65),   65, 0, MAP_PIT,                  QBIT_TOWN_PORTAL_TO_THE_PIT},
    // cheats
    {Vec3f( 14500,  20300,   450), 1800, 0, MAP_AVLEE,               QBIT_INVALID},
    {Vec3f( -2500,   3000,  2100), 1024, 0, MAP_BARROW_DOWNS,        QBIT_INVALID},
    {Vec3f( 10000,  18000,    50), 1024, 0, MAP_BRACADA_DESERT,      QBIT_INVALID},
    {Vec3f(-17000,  18000,    50),    0, 0, MAP_DEYJA,               QBIT_INVALID},
    {Vec3f( 12000, -10000,   400), 1024, 0, MAP_TATALIA,             QBIT_INVALID}, // near swamps
    //{Vec3f(16000, 15000,  3100),  300, 0, MAP_TATALIA,             QBIT_INVALID}, // alternative location - near mercenary guild
    {Vec3f( -5000,     25,   600),    0, 0, MAP_EVENMORN_ISLAND,     QBIT_INVALID}, // in a center of map :)
    //{Vec3f( -4868,   25,   100),    0, 0, MAP_EVENMORN_ISLAND,     QBIT_INVALID}, // alternative location - near ship
    {Vec3f( 10600,   9900,   100),    0, 0, MAP_EMERALD_ISLAND,      QBIT_INVALID},
    {Vec3f( 15000,   4500,  1000), 1400, 0, MAP_LAND_OF_THE_GIANTS,  QBIT_INVALID},
    {Vec3f(     0,  16000,  2500), 1000, 0, MAP_SHOALS,              QBIT_INVALID},
    {Vec3f( -2500,   3400,    50),    0, 0, MAP_CELESTE,             QBIT_INVALID},
    {Vec3f( -3642,  10830, -1550),    0, 0, MAP_CASTLE_NAVAN,        QBIT_INVALID},
    {Vec3f( -5640,   -253,   550),  600, 0, MAP_CASTLE_GRYPHONHEART, QBIT_INVALID},
    {Vec3f( -3492,  12500,  1121),  512, 0, MAP_CASTLE_LAMBENT,      QBIT_INVALID},
    {Vec3f( -9916, -18482, -2800), 1024, 0, MAP_CASTLE_GLOAMING,     QBIT_INVALID},
}};

static std::array<Recti, TOWN_PORTAL_DESTINATION_COUNT_WITH_CHEATS> townPortalButtonsPos = {{
    {260, 206, 80, 55}, // Harmondale
    {324,  84, 66, 56}, // Tularean forest
    {147, 182, 68, 65}, // Erathia
    {385, 239, 72, 67}, // Nighon
    {390,  17, 67, 67}, // Celeste
    { 19, 283, 74, 59}, // Pit

    {220,  17, 39, 36}, // Avlee, above Tularean forest
    {260, 283, 39, 36}, // Barrow downs, below Harmondale
    {147, 262, 39, 36}, // Bracada, below Erathia
    {224, 104, 39, 36}, // Dejya, to the left of Tularean forest
    { 67, 182, 39, 36}, // Tatalia, to the left of Erathia
    { 10, 182, 39, 36}, // Evenmourn island, to the left of Tatalia
    { 19, 123, 39, 36}, // Emerald island, above Pit
    {355, 159, 39, 36}, // Eofol above of Nighon
    {150,  17, 39, 36}, // Shoals, to the NW of Avlee
    {340,  17, 39, 36}, // Celeste training
    {284,  84, 39, 36}, // Navan throne room
    {147, 142, 39, 36}, // Gryphonheart throne room
    {400,  87, 39, 36}, // Lambent throne room
    { 19, 243, 39, 36}, // Gloaming throne room
}};

static std::array<GraphicsImage *, TOWN_PORTAL_DESTINATION_COUNT_WITH_CHEATS> ui_book_townportal_icons;

static constexpr std::array<std::string_view, TOWN_PORTAL_DESTINATION_COUNT> townPortalIconNames = {
    "tpharmndy", "tpelf", "tpwarlock", "tpisland", "tpheaven", "tphell"
};

static const Pointi MM8_TOWN_PORTAL_CLOSE_POSITION = {553, 448}; // MM8-Rel.exe 0x4D3FBC.

static TownPortalData townPortalDestination(int townId) {
    if (engine->gameTitle() != GameTitle::MM8)
        return townPortalList[townId];
    const mm8::TownPortalTown &town = mm8::travelRules().townPortal[townId];
    return {town.pos.toFloat(), town.yaw, town.pitch, static_cast<MapId>(town.map), static_cast<QuestBit>(town.questBit)};
}

static bool isTownUnlocked(int townId) {
    return engine->config->debug.TownPortal.value() || pParty->_questBits[townPortalDestination(townId).qBit];
}

GraphicsImage *ui_book_townportal_background = nullptr;
GraphicsImage *ui_townportal_cheat_destination_icon = nullptr;

GUIWindow_TownPortalBook::GUIWindow_TownPortalBook(Pid casterPid, SpellCastFlags castFlags)
        : _casterPid(casterPid), _castFlags(castFlags) {
    this->eWindowType = WINDOW_TOWN_PORTAL;

    ui_book_townportal_background = assets->getIcon("townport");

    for (int i = 0; i < TOWN_PORTAL_DESTINATION_COUNT; ++i)
        ui_book_townportal_icons[i] = assets->getIcon(townPortalIconNames[i]);

    if (engine->gameTitle() == GameTitle::MM8) {
        vButtons.front()->id = "TownPortalBook_Close";
        vButtons.front()->rect = Recti(MM8_TOWN_PORTAL_CLOSE_POSITION, assets->getLocalizedIcon("c_close_up")->size());
        for (int i = 0; i < mm8::kTownPortalTownCount; ++i)
            if (isTownUnlocked(i)) // MM8-Rel.exe 0x4D3DFB offers only the unlocked towns.
                CreateButton(fmt::format("TownPortalBook_Marker{}", i), mm8::travelRules().townPortal[i].iconPos, ui_book_townportal_icons[i]->size(),
                             BUTTON_TYPE_NORMAL, UIMSG_HintTownPortal, UIMSG_ClickTownInTP, i);
        return;
    }

    // cheat locations
    ui_townportal_cheat_destination_icon = assets->getIcon("tab-an-2a");
    for (int i = TOWN_PORTAL_DESTINATION_COUNT; i < TOWN_PORTAL_DESTINATION_COUNT_WITH_CHEATS; ++i) {
        ui_book_townportal_icons[i] = assets->getIcon("tab-an-2b");
    }

    int count = TOWN_PORTAL_DESTINATION_COUNT;
    if (engine->config->debug.TownPortal.value()) {
        count = TOWN_PORTAL_DESTINATION_COUNT_WITH_CHEATS;
    }
    for (int i = 0; i < count; ++i) {
        CreateButton(fmt::format("TownPortalBook_Marker{}", i), townPortalButtonsPos[i].topLeft(), townPortalButtonsPos[i].size(), BUTTON_TYPE_NORMAL, UIMSG_HintTownPortal, UIMSG_ClickTownInTP, i);
    }
}

void GUIWindow_TownPortalBook::Update() {
    Pointi cursorPos = mouse->position();
    if (engine->gameTitle() == GameTitle::MM8) {
        render->DrawQuad2D(ui_book_townportal_background, {0, 0});
        for (int i = 0; i < mm8::kTownPortalTownCount; ++i) {
            const Pointi iconPos = mm8::travelRules().townPortal[i].iconPos;
            if (isTownUnlocked(i) && Recti(iconPos, ui_book_townportal_icons[i]->size()).contains(cursorPos))
                render->DrawQuad2D(ui_book_townportal_icons[i], iconPos);
        }
        render->DrawQuad2D(assets->getLocalizedIcon("c_close_up"), MM8_TOWN_PORTAL_CLOSE_POSITION);
        return;
    }

    drawExitButton();

    bool townPortalCheats = engine->config->debug.TownPortal.value();
    int count = townPortalCheats ? TOWN_PORTAL_DESTINATION_COUNT_WITH_CHEATS : TOWN_PORTAL_DESTINATION_COUNT;

    render->DrawQuad2D(ui_book_townportal_background, {8, 8});
    drawExitButton();

    if (townPortalCheats) {
        // draw grey icons for cheat locations
        // ordinary locations are in the background image already
        for (int i = TOWN_PORTAL_DESTINATION_COUNT; i < TOWN_PORTAL_DESTINATION_COUNT_WITH_CHEATS; ++i) {
            render->DrawQuad2D(ui_townportal_cheat_destination_icon, townPortalButtonsPos[i].topLeft());
        }
    }

    // highlight the covered location
    for (int i = 0; i < count; ++i) {
        if (townPortalCheats || pParty->_questBits[townPortalList[i].qBit]) {
            if (townPortalButtonsPos[i].contains(cursorPos)) {
                render->DrawQuad2D(ui_book_townportal_icons[i], townPortalButtonsPos[i].topLeft());
            }
        }
    }

    DrawTitleText(assets->pFontBookTitle.get(), 0, 22, colorTable.White, localization->str(LSTR_TOWN_PORTAL), 3, pViewport);
}

void GUIWindow_TownPortalBook::clickTown(int townId) {
    // check if tp location is unlocked
    if (!isTownUnlocked(townId)) {
        return;
    }
    const TownPortalData destination = townPortalDestination(townId);

    // MM8-Rel.exe0x431C0E skips the departure save for an arrival on the current map.
    if (engine->gameTitle() != GameTitle::MM8 || engine->_currentLoadedMapId != destination.mapInfoID) {
        if (engine->gameTitle() == GameTitle::MM8 && engine->config->gameplay.FixMM8TownPortalAutosave.value() &&
            _casterPid.type() == OBJECT_Character && _casterPid.id() < pParty->pCharacters.size()) {
            // GrayFace's save-only view zeroes the character recovery word, not SP or the turn queue. Live timing is restored.
            ScopedRollback recovery(&pParty->pCharacters[_casterPid.id()].timeToRecovery, 0_ticks);
            autoSave();
        } else {
            autoSave();
        }
    }
    // if in current map
    // TODO(Nik-RE-dev): need separate function for teleportation to other maps
    if (engine->_currentLoadedMapId == destination.mapInfoID) {
        pParty->pos = destination.pos;
        pParty->uFallStartZ = pParty->pos.z;
        pParty->_viewYaw = destination.viewYaw;
        pParty->_viewPitch = destination.viewPitch;
    } else {  // if change map
        onMapLeave();
        if (engine->gameTitle() == GameTitle::MM6)
            mm6::leaveMap(destination.mapInfoID);
        engineFlags |= ENGINE_SKIP_NEXT_WORLD_UPDATE;
        uGameState = GAME_STATE_CHANGE_LOCATION;
        engine->_pendingTransition = MapDestination(destination.mapInfoID,
                                                    PartyPlacement(destination.pos, destination.viewYaw, destination.viewPitch, 0));
        Actor::InitializeActors();
    }

    assert(_casterPid.type() == OBJECT_Character);

    int casterId = _casterPid.id();
    if (casterId < pParty->pCharacters.size()) {
        // Town portal cast by character
        Mastery mastery;
        Character &character = pParty->pCharacters[casterId];
        if (engine->config->debug.AllMagic.value()) {
            mastery = MASTERY_GRANDMASTER;
        } else if (_castFlags & ON_CAST_CastViaScroll) {
            // Cast from scroll
            mastery = SCROLL_OR_NPC_SPELL_SKILL_VALUE.mastery();
            if (engine->gameTitle() == GameTitle::MM8) {
                // MM8-Rel.exe 0x431CE7 attempts 20 SP after committing the hop, including scrolls.
                // Native 0x42637D leaves insufficient SP unchanged; its false result does not cancel arrival.
                if (character.mana >= 20)
                    character.SpendMana(20);
                else
                    pAudioPlayer->playUISound(static_cast<SoundId>(142));
            }
        } else {
            mastery = character.getActualSkillValue(SKILL_WATER).mastery();
            character.SpendMana(pSpellDatas[SPELL_WATER_TOWN_PORTAL].mana_per_skill[mastery]);
        }

        // Native MM8 already charged opening recovery. Its destination click does not charge a second turn.
        if (engine->gameTitle() != GameTitle::MM8 || engine->config->gameplay.FixMM8TownPortalRecovery.value()) {
            Duration sRecoveryTime = pSpellDatas[SPELL_WATER_TOWN_PORTAL].recovery_per_skill[mastery];
            if (pParty->bTurnBasedModeOn) {
                pParty->pTurnBasedCharacterRecoveryTimes[casterId] = sRecoveryTime;
                character.SetRecoveryTime(sRecoveryTime);
                pTurnEngine->ApplyPlayerAction();
            } else {
                character.SetRecoveryTime(debug_non_combat_recovery_mul * flt_debugrecmod3 * sRecoveryTime);
            }
        }
    } else {
        // Town portal cast by hireling
        pParty->pHirelings[casterId - pParty->pCharacters.size()].hasUsedAbility = 1;
    }

    engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 1, 0);
}

void GUIWindow_TownPortalBook::hintTown(int townId) {
    if (!isTownUnlocked(townId)) {
        if (game_ui_statusbar)
            render->DrawQuad2D(game_ui_statusbar, {0, 352}); // TODO(captainurist): engine->_statusBar->smthSmth()???
        return;
    }

    engine->_statusBar->setPermanent(LSTR_TOWN_PORTAL_TO_S, pMapTable->pInfos[townPortalDestination(townId).mapInfoID].name);
}

std::pair<GraphicsImage *, Pointi> townPortalTownIcon(int townId) {
    assert(engine->gameTitle() != GameTitle::MM6 && townId >= 0 && townId < TOWN_PORTAL_DESTINATION_COUNT);
    GraphicsImage *icon = assets->getIcon(townPortalIconNames[townId]);
    if (engine->gameTitle() == GameTitle::MM8)
        return {icon, mm8::travelRules().townPortal[townId].iconPos};
    return {icon, townPortalButtonsPos[townId].topLeft()};
}
