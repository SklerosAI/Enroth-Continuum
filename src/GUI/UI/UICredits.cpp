#include "UICredits.h"

#include <algorithm>
#include <string>
#include <utility>

#include "Application/GameConfig.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Graphics/Image.h"
#include "Engine/AssetsManager.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Resources/ResourceManager.h"

#include "GUI/GUIFont.h"
#include "GUI/GUIMessageQueue.h"

#include "Library/Platform/Interface/Platform.h"

#include "Utility/AcceptanceRed.h"

constexpr Recti creditsRect(389, 19, 250, 440);

GUICredits::GUICredits() : GUIWindow(WINDOW_CREDITS, {0, 0}, render->GetRenderDimensions()) {
    _fontQuick = GUIFont::LoadFont("quick.fnt");
    _fontCChar = GUIFont::LoadFont("cchar.fnt");

    _mm6TitleTexture = engine->gameTitle() == GameTitle::MM8 ? assets->getLocalizedIcon("mm6title.pcx")
                                                             : assets->getIcon("mm6title.pcx"); // MM8 ships this art only in EnglishD.lod.

    if (engine->gameTitle() == GameTitle::MM6)
        return;

    std::string text{ engine->resources()->eventsData("credits.txt").str() };

    int height = _fontQuick->GetStringHeightWithSecondFont(_fontCChar.get(), text, creditsRect.w, 0) + 2 * creditsRect.h;

    RgbaImage credits = RgbaImage::solid(Color(), creditsRect.w, height);
    _fontQuick->DrawCreditsEntry(_fontCChar.get(), 0, creditsRect.h, creditsRect.w, height, colorTable.CornFlowerBlue, colorTable.Primrose, colorTable.Black, text, &credits);
    _creditsTexture = GraphicsImage::Create(std::move(credits));
    _scrollStartedAt = platform->tickCount();
}

GUICredits::~GUICredits() {
    assets->releaseImage(_mm6TitleTexture);
}

void GUICredits::Update() {
    render->DrawQuad2D(_mm6TitleTexture, {0, 0});
    if (engine->gameTitle() == GameTitle::MM6) {
        DrawText(_fontQuick.get(), {402, 48}, colorTable.Primrose,
                 "Enroth Continuum\n\nBuilt on OpenEnroth\n\nEngine by the OpenEnroth\nteam and contributors.\n\n"
                 "Fork changes by SklerosAI.\n\nLGPL-3.0-or-later\n\nOriginal game credits\nappear in the movie.", frameRect);
        return;
    }
    const bool fixedRate = engine->config->gameplay.FixCreditsScrollRate.value() && !acceptanceRed("credits", true);
    if (fixedRate)
        _moveY = std::min<int64_t>((platform->tickCount() - _scrollStartedAt) * 15 / 1000, _creditsTexture->height());

    render->SetUIClipRect(creditsRect);
    render->DrawQuad2D(_creditsTexture.get(), {creditsRect.x, static_cast<int>(creditsRect.y - _moveY)});
    render->ResetUIClipRect();

    if (!fixedRate)
        _moveY += 0.25f;

    if (_moveY >= _creditsTexture->height()) {
        engine->_messageQueue->addMessageCurrentFrame(UIMSG_CreditsFinished);
    }
}
