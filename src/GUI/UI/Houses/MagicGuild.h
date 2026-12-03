#pragma once

#include <array>
#include <vector>

#include "Engine/Objects/Item.h"

#include "GUI/UI/UIHouses.h"
#include "VendorRefreshMod.h"

class GUIWindow_MagicGuild : public GUIWindow_House {
 public:
    explicit GUIWindow_MagicGuild(HouseId houseId) : GUIWindow_House(houseId) {}
    virtual ~GUIWindow_MagicGuild() {}

    virtual void houseDialogueOptionSelected(DialogueId option) override;
    virtual void onHouseEntered() override;
    virtual void houseSpecificDialogue() override;
    virtual std::vector<DialogueId> listDialogueOptions() override;
    virtual void updateDialogueOnEscape() override;
    virtual void houseScreenClick() override;

    /** Show the held-right-button description for a book on the current MM8 school shelf. */
    void showMM8SpellbookInfo(Pointi mousePos);

 protected:
    VendorRefreshVisit _vendorRefreshVisit;
    /**
     * @offset 0x4BC8D5
     */
    void generateSpellBooksForGuild();

    void mainDialogue();
    void buyBooksDialogue();

    /**
     * @offset 0x4BCEA6
     */
    void generateMM8SpellBooks();
    std::array<Item, 12> &mm8Shelf();
    void mm8MainDialogue();
    void mm8BuyBooksDialogue();
    void mm8BuyBook();
};
