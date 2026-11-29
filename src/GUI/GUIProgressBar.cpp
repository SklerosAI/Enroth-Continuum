#include "GUI/GUIProgressBar.h"

#include <algorithm>

#include "Engine/AssetsManager.h"
#include "Engine/Engine.h"
#include "Engine/Party.h"

#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Tables/IconFrameTable.h"
#include "Engine/Random/Random.h"

#include "GUI/GUIWindow.h"
#include "GUI/LoadingScreenResources.h"

#include "Utility/IndexedArray.h"

static constexpr IndexedArray<const char *, PartyAlignment_Good, PartyAlignment_Evil> ProgressBarResourceByAlignment = {
    {PartyAlignment_Good, "bardata-b"},
    {PartyAlignment_Neutral, "bardata"},
    {PartyAlignment_Evil, "bardata-c"}
};

GUIProgressBar *pGameLoadingUI_ProgressBar = new GUIProgressBar();

bool GUIProgressBar::Initialize(Type type) {
    if (loading_bg) {
        return false;
    }

    Release();

    if (type == TYPE_None)
        return true;
    assert(type == TYPE_Box || type == TYPE_Fullscreen);
    uType = type;

    turnHourIconId = engine->gameTitle() == GameTitle::MM6 ? -1 : pIconsFrameTable->animationId("turnhour");

    if (uType == TYPE_Fullscreen) {
        const int variation = engine->gameTitle() == GameTitle::MM6 ? 0 : vrng->random(5) + 1;
        const LoadingScreenResources resources = fullscreenLoadingResources(engine->gameTitle(), variation);
        loading_bg = assets->getIcon(resources.background);

        uProgressCurrent = 0;
        uX = 122;
        uY = 151;
        uWidth = 449;
        uHeight = 56;
        uProgressMax = 8;

        progressbar_loading = resources.progress.empty() ? nullptr : assets->getIcon(resources.progress);
        Draw();
        return true;
    } else {
        progressbar_dungeon = assets->getIcon(ProgressBarResourceByAlignment[pParty->alignment]);
    }

    uProgressCurrent = 0;
    uProgressMax = 8;
    Draw();
    return true;
}

void GUIProgressBar::Reset(int maxProgress) {
    uProgressCurrent = 0;
    uProgressMax = maxProgress;
}

void GUIProgressBar::Progress() {
    uProgressCurrent = std::min(uProgressCurrent + 1, uProgressMax);
    Draw();
}

void GUIProgressBar::Release() {
    if (loading_bg && uType == TYPE_Fullscreen && engine->gameTitle() == GameTitle::MM6 && uProgressCurrent < uProgressMax) {
        uProgressCurrent = uProgressMax;
        Draw(); // Native MM6 Release shows the final impact pose even when loading ends early.
    }
    if (loading_bg != nullptr) {
        assets->releaseImage(loading_bg);
        loading_bg = nullptr;
    }

    uType = TYPE_None;
}

void GUIProgressBar::Draw(bool present) {
    // render->BeginScene3D();
    render->BeginScene2D();

    if (uType != TYPE_Fullscreen) {
        engine->DrawGUI();
        GUI_UpdateWindows();
        pParty->updateCharactersAndHirelingsEmotions();

        render->DrawQuad2D(progressbar_dungeon, {80, 122});
        if (engine->gameTitle() != GameTitle::MM6)
            render->DrawQuad2D(pIconsFrameTable->animationFrame(turnHourIconId, 0_ticks), {100, 146});
        render->FillRect(Recti(174, 164, floorf((double)(113 * uProgressCurrent) / (double)uProgressMax + 0.5f), 16), colorTable.Red);
    } else {
        if (loading_bg) {
            render->DrawQuad2D(loading_bg, {0, 0});
        }
        if (engine->gameTitle() == GameTitle::MM6) {
            const int fireballWidth = assets->getIcon("fireball")->width();
            if (const auto frame = mm6LoadingOverlay(uProgressCurrent, uProgressMax, fireballWidth))
                render->DrawQuad2D(assets->getIcon(frame->texture), frame->position);
        } else {
            render->SetUIClipRect(Recti(172, 459, (double)(300 * uProgressCurrent) / (double)uProgressMax, 12));
            render->DrawQuad2D(progressbar_loading, {172, 459});
            render->ResetUIClipRect();
        }
    }

    if (present)
        render->Present();
}

bool GUIProgressBar::IsActive() {
    return uType != TYPE_None;
}
