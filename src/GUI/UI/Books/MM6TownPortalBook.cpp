#include "MM6TownPortalBook.h"

#include <string>

#include "Application/GameConfig.h"

#include "Engine/AssetsManager.h"
#include "Engine/Engine.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Localization.h"
#include "Engine/MM6/MM6TravelSpells.h"
#include "Engine/Party.h"
#include "Engine/SaveLoad.h"
#include "Engine/TurnEngine/TurnEngine.h"
#include "Engine/Timer.h"
#include "Engine/mm7_data.h"

#include "GUI/GUIFont.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/UI/Books/MM6BookLayout.h"
#include "GUI/UI/UIStatusBar.h"

#include "Media/Audio/AudioPlayer.h"

static constexpr LstrId LSTR_MM6_TOWN_PORTAL = static_cast<LstrId>(10);
static constexpr LstrId LSTR_MM6_TOWN_PORTAL_TO_S = static_cast<LstrId>(35);

GUIWindow_MM6TownPortalBook::GUIWindow_MM6TownPortalBook(Pid casterPid) : _casterPid(casterPid) {
    eWindowType = WINDOW_TOWN_PORTAL;
    if (!engine->config->gameplay.FixTravelSpells.value())
        gameTimer->setPaused(false);
    _background = assets->getIcon("townport");
    for (int i = 0; i < mm6::TOWN_PORTAL_TOWN_COUNT; i++) {
        const Recti button = mm6::townPortalMenuButton(i);
        CreateButton(fmt::format("TownPortalBook_Marker{}", i), button.topLeft(), Sizei(button.w - 1, button.h - 1), BUTTON_TYPE_NORMAL,
                     UIMSG_HintTownPortal, UIMSG_ClickTownInTP, i); // CreateButton makes the box one pixel larger.
    }
}

void GUIWindow_MM6TownPortalBook::Update() {
    drawExitButton();
    render->DrawQuad2D(_background, {8, 8});
    render->DrawQuad2D(assets->getIcon("tabexit"), {360, 332}); // MM6.exe draws the exit tab again over the map.
    DrawTitleText(assets->pFontBookTitle.get(), 0, 22, colorTable.White, localization->str(LSTR_MM6_TOWN_PORTAL), 3, mm6::books::kTitleFrame);
}

void GUIWindow_MM6TownPortalBook::clickTown(int button) {
    const mm6::TownPortalDestination &town = mm6::townPortalMenuDestination(button);
    const bool fix = engine->config->gameplay.FixTravelSpells.value();
    if (!fix && engine->_currentLoadedMapId == town.map)
        autoSave();
    mm6::travelTo(town.map, town.position, town.yaw, town.pitch);

    const int casterIndex = _casterPid.id();
    if (casterIndex >= pParty->pCharacters.size()) {
        pParty->pHirelings[casterIndex - pParty->pCharacters.size()].hasUsedAbility = 1;
    } else {
        Character &caster = pParty->pCharacters[casterIndex];
        if (caster.mana < 20) { // MM6.exe takes 20 spell points here, whatever the cast cost.
            pAudioPlayer->playUISound(SOUND_spellfail0201);
        } else {
            caster.mana -= 20;
        }
        if (fix) {
            const Duration recovery = mm6::pendingTownPortalRecovery();
            if (pParty->bTurnBasedModeOn) {
                pParty->pTurnBasedCharacterRecoveryTimes[casterIndex] = recovery;
                caster.SetRecoveryTime(recovery);
                pTurnEngine->ApplyPlayerAction();
            } else {
                caster.SetRecoveryTime(debug_combat_recovery_mul * flt_debugrecmod3 * recovery);
            }
        }
    }
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 1, 0);
}

void GUIWindow_MM6TownPortalBook::hintTown(int button) {
    engine->_statusBar->setPermanent(LSTR_MM6_TOWN_PORTAL_TO_S, localization->str(mm6::townPortalMenuName(button)));
}
