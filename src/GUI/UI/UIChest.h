#pragma once

#include <string_view>
#include <vector>

#include "Engine/MM6/MM6ChestGridWire.h"

#include "GUI/GUIWindow.h"

class GUIWindow_Chest : public GUIWindow {
 public:
    explicit GUIWindow_Chest(int chestId);
    virtual ~GUIWindow_Chest() {}

    virtual void Update() override;

    int chestId() const {
        return _chestId;
    }

    /**
     * @return                          Shown page of an MM6 or MM8 chest, 0 for the first.
     */
    int page() const {
        return _page;
    }

    /**
     * Shows the next page of an MM6 or MM8 chest, or the first after the last.
     */
    void showNextPage();

 private:
    /**
     * Draws the exit button over the chest or the inventory. MM6 draws the 3D view's side borders under it.
     */
    void drawExitButton();

    /**
     * @return                          Items on the chest's pages after the first.
     */
    std::vector<mm6::ChestPageItem> laterPageItems() const;

    /**
     * @return                          Pages of the MM6 or MM8 chest.
     */
    int pageCount() const;

    /**
     * Shows the page button of an MM6 or MM8 chest on the chest screen while the chest has more than one page, and
     * keeps the shown page among the chest's pages.
     */
    void updatePageButton();

    /**
     * Draws a chest screen button as a brass frame around dark wood, with its label in the middle.
     *
     * @param rect                      Button rectangle.
     * @param text                      Label.
     */
    void drawPanelButton(const Recti &rect, std::string_view text);

    /**
     * Shows the MM6/MM8 Reroll button while the title's chest reroll mod can reroll the chest.
     */
    void updateRerollButton();

    int _chestId = 0;
    int _page = 0;
    GUIButton *_pageButton = nullptr;
    GUIButton *_rerollButton = nullptr;
};
