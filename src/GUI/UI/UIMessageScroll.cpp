#include "UIMessageScroll.h"

#include <memory>
#include <string>

#include "Engine/AssetsManager.h"
#include "Engine/Tables/MessageScrollTable.h"
#include "Engine/Tables/ItemTable.h"

#include "Engine/Graphics/Renderer/Renderer.h"

#include "GUI/GUIFont.h"

static bool isReadableMessageScroll(ItemId id) {
    return pMessageScrolls.indices().contains(id) && pItemTable->items[id].type == ITEM_TYPE_MESSAGE_SCROLL;
}

GUIWindow_MessageScroll::GUIWindow_MessageScroll(Pointi position, Sizei dimensions, ItemId scrollType, std::string_view hint)
    : GUIWindow(WINDOW_SCROLL, position, dimensions, hint), scroll_type(scrollType) {
    assert(isReadableMessageScroll(scroll_type));
    CreateCharacterButtons();
}

void CreateMsgScrollWindow(ItemId mscroll_id) {
    if (!pGUIWindow_ScrollWindow && isReadableMessageScroll(mscroll_id)) {
        pGUIWindow_ScrollWindow = std::make_unique<GUIWindow_MessageScroll>(Pointi(0, 0), render->GetRenderDimensions(), mscroll_id, "");
    }
}

void GUIWindow_MessageScroll::Update() {
    GUIWindow_MessageScroll &a1 = *pGUIWindow_ScrollWindow;
    a1.sHint.clear();
    a1.frameRect.x = 1;
    a1.frameRect.y = 1;
    a1.frameRect.w = 468;
    const std::string &text = pMessageScrolls[scroll_type];
    int textHeight = assets->pFontSmallnum->CalcTextHeight(text, a1.frameRect.w - 28, 0);
    unsigned int v0 = textHeight + 2 * (unsigned char)assets->pFontCreate->GetHeight() + 24;
    a1.frameRect.h = v0;
    if ((v0 + a1.frameRect.y) > 479) {
        v0 = 479 - a1.frameRect.y;
        a1.frameRect.h = 479 - a1.frameRect.y;
    }
    render->EndTextNew();
    GUIWindow::DrawMessageBox(a1.frameRect, a1.sHint);
    a1.frameRect.x += 12;
    a1.frameRect.w -= 28;
    a1.frameRect.y += 12;
    a1.frameRect.h -= 12;

    const std::string &name = pItemTable->items[pGUIWindow_ScrollWindow->scroll_type].name;

    DrawTitleText(assets->pFontCreate.get(), 0, 0, colorTable.White, fmt::format("{::}{}\f00000\n", colorTable.PaleCanary.tag(), name), 3, a1.frameRect);
    DrawText(assets->pFontSmallnum.get(), {1, assets->pFontCreate->GetHeight() - 3}, colorTable.White, text, a1.frameRect);
}
