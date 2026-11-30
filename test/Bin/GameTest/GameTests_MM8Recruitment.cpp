#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/EvtInterpreter.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/ItemEnumFunctions.h"
#include "Engine/Party.h"

static void createHero(EngineController &game) {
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
    game.tick(2);
}

static std::vector<int> equipped(const Character &character) {
    // Native item numbers in each equipment slot, 0 for an empty one.
    std::vector<int> result;
    for (ItemSlot slot : allItemSlots()) {
        InventoryConstEntry entry = character.inventory.entry(slot);
        result.push_back(entry ? std::to_underlying(entry->itemId) : 0);
    }
    return result;
}

static std::vector<int> backpack(const Character &character) {
    // Native item numbers in the backpack, in record order.
    std::vector<int> result;
    for (InventoryConstEntry entry : character.inventory.entries())
        if (entry.zone() == INVENTORY_ZONE_GRID)
            result.push_back(std::to_underlying(entry->itemId));
    return result;
}

GAME_TEST(MM8Recruitment, RecruitCarriesRosterRecord) {
    // A recruit joined as a blank character, because new game never read roster.txt.
    createHero(game);
    auto namesTape = charTapes.custom([](const Character &character) { return character.name; });
    auto classesTape = charTapes.custom([](const Character &character) { return character.classType; });
    auto levelsTape = charTapes.custom([](const Character &character) { return static_cast<int>(character.uLevel); });
    auto equippedTape = charTapes.custom(&equipped);
    auto backpackTape = charTapes.custom(&backpack);
    test.startTaping();

    EvtInterpreter interpreter;
    EvtInstruction recruit(EVENT_Add);
    recruit.data.variable_descr.type = VAR_MM8_Players;
    recruit.data.variable_descr.value = 2; // Fredrick Talimere.
    EXPECT_EQ(interpreter.executeInstruction(recruit).type, EVT_FLOW_NEXT);
    game.tick();

    EXPECT_EQ(namesTape.back(), std::vector<std::string>({"ari", "Fredrick Talimere"}));
    EXPECT_EQ(classesTape.back(), std::vector<Class>({CLASS_MM8_KNIGHT, CLASS_MM8_CLERIC}));
    EXPECT_EQ(levelsTape.back(), std::vector<int>({1, 5}));
    // Mace, shield, chain mail, cloak and boots go into their slots, the ring into the first ring slot.
    EXPECT_EQ(equippedTape.back()[1], std::vector<int>({99, 66, 0, 89, 0, 0, 123, 0, 132, 0, 139, 0, 0, 0, 0, 0}));
    EXPECT_EQ(backpackTape.back()[1], std::vector<int>({225, 226, 745, 618})); // Potions, a message scroll and a power stone.
}
