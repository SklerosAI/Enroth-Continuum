#include <algorithm>
#include <array>
#include <cstdlib>
#include <string>

#include "Testing/Game/GameTest.h"

#include "Engine/AssetsManager.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/EvtInterpreter.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Tables/ItemTable.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/MM8Paperdoll.h"
#include "GUI/UI/UICharacter.h"

#include "Io/KeyboardActionMapping.h"

#include "Utility/Exception.h"

#include "OffscreenCaptureForTest.h"

static void createPaperdollHero(EngineController &game) {
    // Creates the MM8 hero with the default class and enters the first map.
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_A, PlatformKey::KEY_R, PlatformKey::KEY_I}) {
        game.pressAndReleaseKey(key);
        game.tick();
    }
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    game.pressGuiButton("PartyCreation_Skill0");
    game.tick();
    game.pressGuiButton("PartyCreation_Skill1");
    game.tick();
    while (CharacterCreation_GetUnspentAttributePointCount() > 0) {
        const int before = CharacterCreation_GetUnspentAttributePointCount();
        for (Attribute stat : allStatAttributes()) {
            game.pressGuiButton(fmt::format("PartyCreation_Plus{}", std::to_underlying(stat)));
            game.tick();
            if (CharacterCreation_GetUnspentAttributePointCount() < before)
                break;
        }
        ASSERT_LT(CharacterCreation_GetUnspentAttributePointCount(), before);
    }
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    for (int i = 0; i < 30 && current_screen_type != SCREEN_NPC_DIALOGUE; ++i)
        game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_NPC_DIALOGUE);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}


static void fillPaperdollParty() {
    // Input-created protagonist plus four nonadjacent native roster owners, including the final retained slot.
    for (int roster : {2, 20, 24, 49}) {
        EvtInstruction add(EVENT_Add);
        add.data.variable_descr.type = VAR_MM8_Players;
        add.data.variable_descr.value = roster;
        ASSERT_EQ(EvtInterpreter().executeInstruction(add).type, EVT_FLOW_NEXT);
    }
    ASSERT_EQ(pParty->pCharacters.size(), 5);
}

static ItemId paperdollItem(std::string_view picture) {
    for (ItemId id : pItemTable->items.indices())
        if (pItemTable->items[id].iconName == picture)
            return id;
    throw Exception("Missing native paperdoll test definition '{}'", picture);
}

static ItemId paperdollItemType(ItemType type) {
    for (ItemId id : pItemTable->items.indices())
        if (pItemTable->items[id].type == type)
            return id;
    throw Exception("Missing native paperdoll test item type");
}

static InventoryEntry equipPaperdollItem(Character *character, ItemSlot slot, ItemId id) {
    Item item;
    mm8::setItemIdIntoNull(&item, id, std::to_underlying(ITEM_IDENTIFIED));
    character->setSkillValue(item.skill(), CombinedSkillValue(10, MASTERY_GRANDMASTER));
    const auto context = mm8::liveInventoryContext();
    return character->inventory.tryEquip(slot, item, {id, context.definition(id).footprint});
}

static Pointi paperdollHit(int index) {
    for (int y = 24; y < 345; ++y)
        for (int x = 476; x < 640; ++x)
            if (equipmentHitMap.query({x, y}, -1) == index)
                return {x, y};
    throw Exception("Equipped physical owner {} has no paperdoll hit pixels", index);
}

static void openPaperdollInventory(EngineController &game) {
    game.pressAndReleaseKey(keyboardActionMapping->keyFor(INPUT_ACTION_OPEN_INVENTORY));
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_CHARACTERS);
    ASSERT_NE(dynamic_cast<GUIWindow_CharacterRecord *>(pGUIWindow_CurrentMenu.get()), nullptr);
    ASSERT_EQ(current_character_screen_window, WINDOW_CHARACTER_INVENTORY);
}

GAME_TEST(MM8Paperdoll, FifthCharacterAndAllThirtyFacesUseOrdinaryInventoryInput) {
    createPaperdollHero(game);
    fillPaperdollParty();
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_5);
    game.tick();
    ASSERT_EQ(pParty->activeCharacterIndex(), 4);
    openPaperdollInventory(game);
    EXPECT_EQ(pCharacterScreen_InventoryBtn->rect.topLeft(), Pointi(191, 340));
    EXPECT_EQ(pCharacterScreen_InventoryBtn->rect.size(), Sizei(75, 26));
    for (int slot = 0; slot < 5; ++slot) {
        game.pressGuiButton(fmt::format("Game_Character{}", slot + 1));
        game.tick();
        ASSERT_EQ(pParty->activeCharacterIndex(), slot);
    }
    Character &fifth = pParty->pCharacters[4];
    for (int face = 0; face < 30; ++face) {
        SCOPED_TRACE(face);
        fifth.uCurrentFace = face;
        game.tick();
        EXPECT_EQ(fifth.uCurrentFace, face);
        const auto layers = makeMM8PaperdollLayers(fifth, false);
        ASSERT_FALSE(layers.empty());
        EXPECT_EQ(layers.front().image, mm8PaperdollFaces()[face].background);
        EXPECT_EQ(mm8PaperdollFaces()[face].suppliedBody, face < 28);
        for (const auto &layer : layers) {
            auto *image = assets->getMM8PaperdollIcon(layer.image, layer.rotateOffhand,
                face >= 28 && layer.inventoryIndex >= 0);
            ASSERT_GT(image->width(), 0) << layer.image;
            ASSERT_GT(image->height(), 0) << layer.image;
            EXPECT_TRUE(static_cast<bool>(image->rgba())) << layer.image;
        }
    }
    fifth.uCurrentFace = 30;
    EXPECT_THROW(makeMM8PaperdollLayers(fifth, false), Exception); // No silent alias of an unregistered appearance.
    fifth.uCurrentFace = 0;
    game.pressGuiButton("CharacterWindow_Stats");
    game.tick();
    EXPECT_EQ(current_character_screen_window, WINDOW_CHARACTER_STATS);
    game.pressGuiButton("CharacterWindow_Skills");
    game.tick();
    EXPECT_EQ(current_character_screen_window, WINDOW_CHARACTER_SKILLS);
    game.pressGuiButton("CharacterWindow_Awards");
    game.tick();
    EXPECT_EQ(current_character_screen_window, WINDOW_CHARACTER_AWARDS);
    game.pressGuiButton("CharacterWindow_Inventory");
    game.tick();
    EXPECT_EQ(current_character_screen_window, WINDOW_CHARACTER_INVENTORY);
    game.pressGuiButton("CharacterWindow_Exit");
    game.tick();
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
}

GAME_TEST(MM8Paperdoll, NativeFittedArmorAndRotatedOffhandRemainClickableOnTheFifthMember) {
    createPaperdollHero(game);
    fillPaperdollParty();
    Character &fifth = pParty->pCharacters[4];
    fifth.inventory.clear();
    fifth.uCurrentFace = 20;
    const auto armor = equipPaperdollItem(&fifth, ITEM_SLOT_ARMOUR, paperdollItem("item084"));
    const auto main = equipPaperdollItem(&fifth, ITEM_SLOT_MAIN_HAND, paperdollItemType(ITEM_TYPE_SINGLE_HANDED));
    const auto off = equipPaperdollItem(&fifth, ITEM_SLOT_OFF_HAND, paperdollItemType(ITEM_TYPE_SINGLE_HANDED));
    ASSERT_TRUE(armor);
    ASSERT_TRUE(main);
    ASSERT_TRUE(off);
    const int armorIndex = armor.index();
    const int offIndex = off.index();
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_5);
    game.tick();
    openPaperdollInventory(game);
    const auto layers = makeMM8PaperdollLayers(fifth, false);
    const auto fitted = std::ranges::find(layers, "item084v3", &MM8PaperdollLayer::image);
    ASSERT_NE(fitted, layers.end());
    EXPECT_EQ(fitted->position, Pointi(511, 131)); // Native Minotaur fit(44,108), origin(467,23).
    EXPECT_EQ(fitted->inventoryIndex, armorIndex);
    const auto rotated = std::ranges::find(layers, true, &MM8PaperdollLayer::rotateOffhand);
    ASSERT_NE(rotated, layers.end());
    EXPECT_EQ(rotated->inventoryIndex, offIndex);
    const auto source = assets->getIcon(rotated->image)->rgba().size();
    auto *image = assets->getMM8PaperdollIcon(rotated->image, true);
    EXPECT_EQ(image->size(), Sizei(source.h, source.w));
    game.pressAndReleaseButton(BUTTON_LEFT, paperdollHit(offIndex));
    game.tick();
    EXPECT_FALSE(fifth.inventory.entry(ITEM_SLOT_OFF_HAND));
    EXPECT_EQ(pParty->pPickedItem.itemId, main->itemId);
    pParty->takeHoldingItem();
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, paperdollHit(armorIndex));
    game.tick();
    EXPECT_FALSE(fifth.inventory.entry(ITEM_SLOT_ARMOUR));
    ASSERT_NE(pParty->pPickedItem.itemId, ITEM_NULL);
    // Ordinary body click equips the held armor again, retaining the physical native item owner.
    const ItemId id = pParty->pPickedItem.itemId;
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(540, 180));
    game.tick();
    ASSERT_TRUE(fifth.inventory.entry(ITEM_SLOT_ARMOUR));
    EXPECT_EQ(fifth.inventory.entry(ITEM_SLOT_ARMOUR)->itemId, id);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
}

GAME_TEST(MM8Paperdoll, UnavailableBodyArtPreservesFaceAndExposesEveryEquippedOwner) {
    createPaperdollHero(game);
    Character &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    const auto armor = equipPaperdollItem(&hero, ITEM_SLOT_ARMOUR, paperdollItem("item084"));
    const auto ring = equipPaperdollItem(&hero, ITEM_SLOT_RING1, paperdollItemType(ITEM_TYPE_RING));
    ASSERT_TRUE(armor);
    ASSERT_TRUE(ring);
    const int ringIndex = ring.index();
    const ItemId ringId = ring->itemId;
    hero.uCurrentFace = 28;
    auto text = tapes.drawnTexts();
    openPaperdollInventory(game);
    for (int face : {28, 29}) {
        hero.uCurrentFace = face;
        game.tick();
        const auto layers = makeMM8PaperdollLayers(hero, false);
        EXPECT_EQ(layers.size(), 3); // Background and exactly the two current owners; no missing body lookup.
        EXPECT_EQ(hero.uCurrentFace, face);
        EXPECT_EQ(equipmentHitMap.query(paperdollHit(armor.index()), -1), armor.index());
        EXPECT_EQ(equipmentHitMap.query(paperdollHit(ringIndex), -1), ringIndex);
    }
    EXPECT_TRUE(std::ranges::any_of(text.flatten(), [](const DrawnText &line) {
        return line.text == "Paperdoll unavailable";
    }));
    game.pressAndReleaseButton(BUTTON_LEFT, paperdollHit(ringIndex));
    game.tick();
    EXPECT_FALSE(hero.inventory.entry(ITEM_SLOT_RING1));
    EXPECT_EQ(pParty->pPickedItem.itemId, ringId);
    EXPECT_EQ(hero.uCurrentFace, 29);
}

GAME_TEST(MM8Paperdoll, DragonJewelryUsesNativeCenteredArtAndRectangleHits) {
    createPaperdollHero(game);
    Character &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    hero.uCurrentFace = 24;
    const auto ring = equipPaperdollItem(&hero, ITEM_SLOT_RING1, paperdollItemType(ITEM_TYPE_RING));
    const auto amulet = equipPaperdollItem(&hero, ITEM_SLOT_AMULET, paperdollItemType(ITEM_TYPE_AMULET));
    ASSERT_TRUE(ring);
    ASSERT_TRUE(amulet);
    const ItemId amuletId = amulet->itemId;
    const int amuletIndex = amulet.index();
    openPaperdollInventory(game);
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(615, 315));
    game.tick();
    ASSERT_TRUE(ringscreenactive());
    EXPECT_EQ(pCharacterScreen_DetalizBtn->rect.topLeft(), Pointi(600, 300));
    EXPECT_EQ(equipmentHitMap.query({509, 131}, -1), amuletIndex);
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(509, 131));
    game.tick();
    EXPECT_FALSE(hero.inventory.entry(ITEM_SLOT_AMULET));
    EXPECT_EQ(pParty->pPickedItem.itemId, amuletId);
    EXPECT_EQ(hero.uCurrentFace, 24);
}

GAME_TEST(MM8Paperdoll, RectangularJewelryAndTransparentLayersKeepTopmostClickOwnership) {
    auto image = GraphicsImage::Create(RgbaImage::solid(colorTable.White, 3, 3));
    image->rgba()[1][1] = Color();
    HitMap<int> hits;
    hits.addRect({10, 10, 3, 3}, 7);
    hits.add({10, 10}, image.get(), 9);
    EXPECT_EQ(hits.query({10, 10}, -1), 9);
    EXPECT_EQ(hits.query({11, 11}, -1), 7); // Transparent upper clothing does not steal the jewelry rectangle.
    hits.addRect({11, 11, 1, 1}, 12);
    EXPECT_EQ(hits.query({11, 11}, -1), 12);
    hits.addRect({11, 11, 0, 1}, 13);
    hits.addRect({11, 11, 1, -1}, 14);
    EXPECT_EQ(hits.query({11, 11}, -1), 12);
    EXPECT_EQ(hits.query({13, 12}, -1), -1);
    hits.clear();
    EXPECT_EQ(hits.query({11, 11}, -1), -1);
}

GAME_TEST(MM8Paperdoll, DISABLED_OffscreenCapture) {
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM8);
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *stem = std::getenv("MM8_PAPERDOLL_CAPTURE_STEM");
    ASSERT_NE(stem, nullptr);
    const std::string native = std::string(stem) + "-native.png";
    const std::string unavailable = std::string(stem) + "-unavailable.png";
    ASSERT_TRUE(isOffscreenCapturePath(native.c_str()));
    ASSERT_TRUE(isOffscreenCapturePath(unavailable.c_str()));
    createPaperdollHero(game);
    fillPaperdollParty();
    Character &fifth = pParty->pCharacters[4];
    fifth.inventory.clear();
    fifth.uCurrentFace = 20;
    ASSERT_TRUE(equipPaperdollItem(&fifth, ITEM_SLOT_ARMOUR, paperdollItem("item084")));
    ASSERT_TRUE(equipPaperdollItem(&fifth, ITEM_SLOT_MAIN_HAND, paperdollItemType(ITEM_TYPE_SINGLE_HANDED)));
    ASSERT_TRUE(equipPaperdollItem(&fifth, ITEM_SLOT_OFF_HAND, paperdollItemType(ITEM_TYPE_SHIELD)));
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_5);
    game.tick();
    openPaperdollInventory(game);
    writeOffscreenCapture(native.c_str(), drawOffscreenGameFrame(game, true));
    fifth.uCurrentFace = 29;
    game.tick();
    writeOffscreenCapture(unavailable.c_str(), drawOffscreenGameFrame(game, true));
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
}
