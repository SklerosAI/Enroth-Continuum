#pragma once

#include <cassert>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "Engine/MapEnums.h"
#include "Engine/SaveLoad.h"
#include "Engine/Graphics/Image.h"

#include "GUI/GUIWindow.h"

struct SavegameSlot {
    std::string fileName;
    SaveGameHeader header;
    std::unique_ptr<GraphicsImage> thumbnail;
    std::string refusal; // Why the save can't be loaded, empty when it can. Only MM8 lists such saves.
};

class GUIWindow_SaveLoad : public GUIWindow {
 public:
    GUIWindow_SaveLoad(WindowType type, Pointi position, Sizei dimensions);
    virtual ~GUIWindow_SaveLoad();

    /**
     * @return                      Slots shown in this menu, in display order.
     */
    [[nodiscard]] const std::vector<SavegameSlot> &slots() const {
        return _slots;
    }

    /**
     * @return                      Whether a slot is selected. False only for a load menu with no saves to show.
     */
    [[nodiscard]] bool hasSelectedSlot() const {
        return _selectedSlot < std::ssize(_slots);
    }

    /**
     * @return                          Whether a slot is selected and its save can be loaded.
     */
    [[nodiscard]] bool hasLoadableSelectedSlot() const {
        return hasSelectedSlot() && _slots[_selectedSlot].refusal.empty();
    }

    [[nodiscard]] const SavegameSlot &selectedSlot() const {
        assert(hasSelectedSlot());
        return _slots[_selectedSlot];
    }

    void setSelectedSlotName(std::string_view name) {
        assert(hasSelectedSlot());
        _slots[_selectedSlot].header.name = name;
    }

    /**
     * Handles a click on one of the visible slot rows. A single click selects the slot, and a double click on
     * the selected slot acts on it - loading it in the load menu, renaming it in the save menu.
     *
     * @param slotIndex             Index of the clicked row in the visible part of the list, in [0, 7).
     * @param isDoubleClick         Whether this click is the second click of a double click.
     */
    virtual void slotClicked(int slotIndex, bool isDoubleClick) = 0;

    void scrollUp();
    void scrollDown();
    void scrollWithMouse(Pointi mousePos);

 protected:
    bool preselectSlot(std::string_view fileName);
    void preselectMM8Slot(const std::optional<std::string> &remembered);
    void drawSaveLoad();

    /**
     * Creates MM6's slot rows, action and cancel buttons and scroll arrows. MM6 has no scroll bar.
     *
     * @param idPrefix                      `SaveMenu` or `LoadMenu`, the slots are named `<prefix>_Slot<n>`.
     * @param actionId                      Id of the Save or Load button.
     */
    void createMM6Buttons(std::string_view idPrefix, std::string_view actionId);
    void createMM8Buttons(std::string_view idPrefix, std::string_view actionId, bool saving);

 protected:
    std::vector<SavegameSlot> _slots;
    int _selectedSlot = 0;
    int _scrollPosition = 0;
};

class GUIWindow_Save : public GUIWindow_SaveLoad {
 public:
    GUIWindow_Save();

    virtual void Update() override;

    virtual void slotClicked(int slotIndex, bool isDoubleClick) override;

 protected:
    GraphicsImage *saveload_ui_save_up = nullptr;
    GraphicsImage *saveload_ui_loadsave = nullptr;
    GraphicsImage *saveload_ui_saveu = nullptr;
    GraphicsImage *saveload_ui_x_u = nullptr;
};

class GUIWindow_Load : public GUIWindow_SaveLoad {
 public:
    explicit GUIWindow_Load(bool ingame);

    virtual void Update() override;

    virtual void slotClicked(int slotIndex, bool isDoubleClick) override;
    void loadButtonPressed();
    void downArrowPressed();
    void upArrowPressed();
    void cancelButtonPressed();
    void quickLoad();

 protected:
    GraphicsImage *main_menu_background = nullptr;

    GraphicsImage *saveload_ui_load_up = nullptr;
    GraphicsImage *saveload_ui_loadsave = nullptr;
    GraphicsImage *saveload_ui_loadu = nullptr;
    GraphicsImage *saveload_ui_x_u = nullptr;
};

/**
 * @return                      Currently open save/load menu. Should only be called when one is open.
 */
GUIWindow_SaveLoad *saveLoadMenu();

/**
 * @param button                        A save or load window button that was just pressed.
 * @param mm7Position                   Where MM7 draws the pressed image.
 * @return                              Where to draw the pressed image. MM6 draws it at the button's top left.
 */
Pointi saveLoadPressedPosition(const GUIButton *button, Pointi mm7Position);

/**
 * @param fileName                      Map file name stored in a save header.
 * @return                              The map of the current map table with that file name, `MAP_INVALID` when it has
 *                                      none. A save can name a map from another build or mod.
 */
MapId saveSlotMapId(std::string_view fileName);
