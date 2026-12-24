#pragma once

#include <array>
#include <optional>
#include <vector>

#include "Engine/Objects/Item.h"

#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UIHouseEnums.h"
#include "VendorRefreshMod.h"

class GUIWindow_Shop : public GUIWindow_House {
 public:
    explicit GUIWindow_Shop(HouseId houseId) : GUIWindow_House(houseId) {}
    virtual ~GUIWindow_Shop() {}

    virtual void houseDialogueOptionSelected(DialogueId option) override;
    virtual void onHouseEntered() override;
    virtual void houseSpecificDialogue() override;
    virtual std::vector<DialogueId> listDialogueOptions() override;
    virtual void updateDialogueOnEscape() override;
    virtual void houseScreenClick() override;
    virtual void playHouseGoodbyeSpeech() override;

    /**
     * @offset 0x4B1447
     */
    void processStealingResult(int stealingResult, int fineToAdd);

 protected:
    /**
     * Draws an MM8 armor, magic or alchemy shelf and the merchant's line for the ware under the mouse.
     *
     * @param isSpecial                 Whether the special wares are shown.
     */
    void mm8ShelfWaresDialogue(bool isSpecial);

 private:
    VendorRefreshVisit _vendorRefreshVisit;
    void mainDialogue();
    void displayEquipmentDialogue();
    void sellDialogue();
    void identifyDialogue();
    void repairDialogue();

    virtual void shopWaresDialogue(bool isSpecial) = 0;
    virtual void generateShopItems(bool isSpecial) = 0;
    virtual std::vector<DialogueId> listShopLearnableSkills() = 0;
};

class GUIWindow_WeaponShop : public GUIWindow_Shop {
 public:
    explicit GUIWindow_WeaponShop(HouseId houseId) : GUIWindow_Shop(houseId) {}
    virtual ~GUIWindow_WeaponShop() {}

 private:
    virtual void shopWaresDialogue(bool isSpecial) override;
    virtual void generateShopItems(bool isSpecial) override;
    virtual std::vector<DialogueId> listShopLearnableSkills() override;
};

class GUIWindow_ArmorShop : public GUIWindow_Shop {
 public:
    explicit GUIWindow_ArmorShop(HouseId houseId) : GUIWindow_Shop(houseId) {}
    virtual ~GUIWindow_ArmorShop() {}

 private:
    virtual void shopWaresDialogue(bool isSpecial) override;
    virtual void generateShopItems(bool isSpecial) override;
    virtual std::vector<DialogueId> listShopLearnableSkills() override;
};

class GUIWindow_MagicAlchemyShop : public GUIWindow_Shop {
 public:
    explicit GUIWindow_MagicAlchemyShop(HouseId houseId) : GUIWindow_Shop(houseId) {}
    virtual ~GUIWindow_MagicAlchemyShop() {}

 private:
    virtual void shopWaresDialogue(bool isSpecial) override;
};

class GUIWindow_MagicShop : public GUIWindow_MagicAlchemyShop {
 public:
    explicit GUIWindow_MagicShop(HouseId houseId) : GUIWindow_MagicAlchemyShop(houseId) {}
    virtual ~GUIWindow_MagicShop() {}

 private:
    virtual void generateShopItems(bool isSpecial) override;
    virtual std::vector<DialogueId> listShopLearnableSkills() override;
};

class GUIWindow_AlchemyShop : public GUIWindow_MagicAlchemyShop {
 public:
    explicit GUIWindow_AlchemyShop(HouseId houseId) : GUIWindow_MagicAlchemyShop(houseId) {}
    virtual ~GUIWindow_AlchemyShop() {}

    virtual std::vector<DialogueId> listDialogueOptions() override;
    virtual void playHouseGoodbyeSpeech() override;

 private:
    virtual void generateShopItems(bool isSpecial) override;
    virtual std::vector<DialogueId> listShopLearnableSkills() override;
};

extern std::array<GraphicsImage *, 12> shop_ui_items_in_store;
extern std::array<int, 6> weaponYPos;

/**
 * @return                              Top left corner of a shop or guild shelf background.
 */
Pointi shopBackgroundPosition();

/**
 * @param type                          Armor, magic or alchemy shop.
 * @param slot                          Ware slot.
 * @param icon                          The slot's item icon.
 * @return                              Where MM8-Rel.exe draws the ware, standing on its shelf.
 */
Recti mm8ShopWareRect(HouseType type, int slot, GraphicsImage *icon);

/**
 * @param type                          Armor, magic or alchemy shop.
 * @param wares                         The shelf being shown.
 * @param point                         Screen point.
 * @return                              Slot of the MM8 ware drawn at `point`, if any.
 */
std::optional<int> mm8ShopWareAt(HouseType type, const std::array<Item, 12> &wares, Pointi point);
