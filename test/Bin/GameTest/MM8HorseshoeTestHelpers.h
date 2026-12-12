#pragma once

#include <cstdlib>
#include <optional>
#include <string>
#include <utility>

#include "Engine/Components/Control/EngineController.h"
#include "Engine/Party.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/ItemGrid.h"
#include "GUI/UI/UIMonsterLoot.h"
#include "Io/KeyboardActionMapping.h"
#include "Testing/Extensions/ThrowingAssertions.h"

namespace horseshoe_test {

inline constexpr ItemId item = static_cast<ItemId>(656);
inline constexpr const char *flagName = "ENROTH_MM8_HORSESHOE_SKILL_POINT_CHOICE";

class Setting {
 public:
    explicit Setting(const char *value) {
        if (const char *old = std::getenv(flagName))
            _old = old;
        if (value)
            setenv(flagName, value, 1);
        else
            unsetenv(flagName);
    }
    ~Setting() {
        if (_old)
            setenv(flagName, _old->c_str(), 1);
        else
            unsetenv(flagName);
    }

 private:
    std::optional<std::string> _old;
};

inline void grant(Party *party) {
    // Declared item fixture, not a claim of natural horseshoe acquisition.
    Item shoe;
    mm8::setItemIdIntoNull(&shoe, item, std::to_underlying(ITEM_IDENTIFIED));
    ASSERT_TRUE(party->activeCharacter().inventory.tryAdd(shoe));
}

inline void pick(EngineController &game) {
    game.pressAndReleaseKey(keyboardActionMapping->keyFor(INPUT_ACTION_OPEN_INVENTORY));
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_CHARACTERS);
    const InventoryEntry entry = pParty->activeCharacter().inventory.find(item);
    ASSERT_TRUE(entry);
    const Pointi point = characterInventoryGridOrigin(GameTitle::MM8) + entry.geometry().topLeft() * 32 + Pointi(16, 16);
    game.pressAndReleaseButton(BUTTON_LEFT, point);
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, item);
}

inline void onPortrait(EngineController &game, int slot) {
    game.pressAndReleaseButton(BUTTON_RIGHT, mm8HudPortraitPosition(slot) + Pointi(31, 40));
    game.tick();
}

inline void onBody(EngineController &game) {
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(550, 200));
    game.tick();
}

inline void closeInventory(EngineController &game) {
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

inline int count(const Party &party) {
    int result = party.pPickedItem.itemId == item;
    for (const Character &character : party.pCharacters)
        for (auto entry : character.inventory.entries())
            result += entry->itemId == item;
    return result;
}

} // namespace horseshoe_test
