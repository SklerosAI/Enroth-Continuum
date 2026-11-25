#include <cstdint>
#include <string>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/Evt/EvtInterpreter.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Evt/MM6ItemEventWrite.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/MM6/MM6ChestTitleState.h"
#include "Engine/Party.h"

#include "Io/Mouse.h"

#include "Utility/Memory/Blob.h"

#include "MM6CampaignChain.h"

namespace {

struct ScopedPartyAndTitleState {
    Party party = *pParty;
    mm6::ChestTitleState titleState = mm6::chestTitleState();

    ~ScopedPartyAndTitleState() {
        *pParty = party;
        mm6::chestTitleState() = titleState;
        mouse->SetCursorImage("MICON1");
    }
};

std::string giveItem(char step, char treasureLevel, char kind, char itemId) {
    return std::string("\x0a\x01\x00", 3) + step + '\x29' + treasureLevel + kind + itemId + std::string(3, '\0');
}

int inventoryCount(int characterIndex, ItemId itemId) {
    int count = 0;
    for (InventoryConstEntry entry : pParty->pCharacters[characterIndex].inventory.entries())
        count += entry->itemId == itemId;
    return count;
}

} // namespace

static void startNewGameThroughInput(EngineController &game) {
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (PlatformKey key : {PlatformKey::KEY_DIGIT_1, PlatformKey::KEY_DIGIT_2, PlatformKey::KEY_DIGIT_3, PlatformKey::KEY_DIGIT_4}) {
        game.pressAndReleaseKey(key);
        game.tick();
        for (int skill = 0; skill < 3; skill++) {
            game.pressGuiButton(fmt::format("PartyCreation_Skill{}", skill));
            game.tick();
        }
        for (int attribute = 0; attribute < 7; attribute++) {
            for (int point = 0; point < 3; point++) {
                game.pressAndReleaseKey(PlatformKey::KEY_ADD);
                game.tick();
            }
            game.pressAndReleaseKey(PlatformKey::KEY_DOWN);
            game.tick();
        }
    }
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.tick();
}

GAME_TEST(MM6GiveItemEvent, RollsOnMM6GeneratorAndMovesHeldItemToActiveCharacter) {
    // MM6 GiveItem rolled its item with MM7 rules on the shared engine random instead of the MM6 generator.
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);
    ScopedPartyAndTitleState restore;
    auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto heldSpecialTape = tapes.custom([] { return pParty->pPickedItem.specialEnchantment; });
    auto heldIdentifiedTape = tapes.custom([] { return pParty->pPickedItem.IsIdentified(); });
    auto lcgTape = tapes.custom([] { return mm6::chestTitleState().lcgState; });
    auto artifactCountTape = tapes.custom([] {
        int count = 0;
        for (std::uint8_t flag : mm6::chestTitleState().generatedArtifactFlags)
            count += flag;
        return count;
    });
    auto firstCharacterTape = tapes.custom([] { return inventoryCount(0, static_cast<ItemId>(8)); });
    auto activeCharacterTape = tapes.custom([] { return inventoryCount(2, static_cast<ItemId>(8)); });

    for (Character &character : pParty->pCharacters)
        character.inventory.clear();
    pParty->pPickedItem.Reset();
    pParty->setActiveCharacterIndex(2);
    ASSERT_TRUE(mm6::restoreChestTitleState(GameTitle::MM6, &mm6::chestTitleState(), 2, {}));

    // A level 6 sword with a fixed item, then a level 4 armor piece. Shipped MM6 scripts use both operands.
    EvtProgram program = EvtProgram::load(Blob::fromString(giveItem(0, 6, 23, 8) + giveItem(1, 4, 21, 0)), GameTitle::MM6);
    EvtInterpreter interpreter;
    test.startTaping();
    game.tick();
    EXPECT_EQ(interpreter.executeInstruction(program.instruction(1, 0)).type, EVT_FLOW_NEXT);
    game.tick();
    EXPECT_EQ(interpreter.executeInstruction(program.instruction(1, 1)).type, EVT_FLOW_NEXT);
    game.tick();
    test.stopTaping();

    // The sword roll is another sword with a special bonus, and the fixed item keeps that bonus. The armor roll has no
    // bonus, and the held sword goes to the active character, not the first one.
    EXPECT_EQ(heldTape, tape(ITEM_NULL, static_cast<ItemId>(8), static_cast<ItemId>(76)));
    EXPECT_EQ(heldSpecialTape, tape(ITEM_ENCHANTMENT_NULL, static_cast<ItemEnchantment>(9), ITEM_ENCHANTMENT_NULL));
    EXPECT_EQ(heldIdentifiedTape, tape(false));
    EXPECT_EQ(lcgTape, tape(2u, 1585885983u, 4079776401u));
    EXPECT_EQ(artifactCountTape, tape(0));
    EXPECT_EQ(firstCharacterTape, tape(0));
    EXPECT_EQ(activeCharacterTape, tape(0, 1));
    InventoryEntry stored = pParty->pCharacters[2].inventory.find(static_cast<ItemId>(8));
    ASSERT_TRUE(stored);
    EXPECT_EQ(stored->specialEnchantment, static_cast<ItemEnchantment>(9));
}

GAME_TEST(MM6GiveItemEvent, HeldItemGoesToTheMemberAnEventRunsFor) {
    // With nobody active, a bones reward sent a held item to the first character instead of the event's stand-in.
    constexpr ItemId herb = static_cast<ItemId>(160);
    for (bool fixed : {false, true}) {
        engine->config->debug.NoActors.setValue(false);
        game.goToMainMenu();
        startNewGameThroughInput(game);
        engine->config->gameplay.FixInactivePartyEvents.setValue(fixed);
        engine->config->debug.NoActors.setValue(true);
        game.teleportTo(pMapTable->GetMapInfo("d02.blv"), Vec3f(-24320, -7830, -2201), 90);
        for (Character &character : pParty->pCharacters)
            character.inventory.clear();
        for (int index : {0, 1, 3})
            pParty->pCharacters[index].conditions.set(CONDITION_SLEEP, pParty->GetPlayingTime());
        game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_3);
        game.tick();
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
        ASSERT_FALSE(pParty->hasActiveCharacter());
        pParty->setHoldingItem(mm6::makeEventItem(17, std::to_underlying(herb)));
        auto firstCharacterTape = tapes.custom([=] { return inventoryCount(0, herb); });
        auto standInTape = tapes.custom([=] { return inventoryCount(2, herb); });
        auto heldHerbTape = tapes.custom([=] { return pParty->pPickedItem.itemId == herb; });
        auto heldWeaponTape = tapes.custom([] { return pParty->pPickedItem.itemId != ITEM_NULL && pParty->pPickedItem.isWeapon(); });
        auto activeTape = tapes.activeCharacterIndex();
        test.startTaping();

        useMM6CampaignChainDecoration(game, 107);

        test.stopTaping();
        EXPECT_EQ(firstCharacterTape, fixed ? tape(0) : tape(0, 1));
        EXPECT_EQ(standInTape, fixed ? tape(0, 1) : tape(0));
        EXPECT_EQ(heldHerbTape, tape(true, false));
        EXPECT_EQ(heldWeaponTape, tape(false, true));
        EXPECT_EQ(activeTape, tape(-1));
    }
}

GAME_TEST(MM6GiveItemEvent, HeldItemGoesToTheMemberWhoPullsExcalibur) {
    // The strength check used the stand-in, but Excalibur sent a held item to the first character.
    constexpr ItemId herb = static_cast<ItemId>(160);
    constexpr ItemId excalibur = static_cast<ItemId>(403);
    for (bool fixed : {false, true}) {
        engine->config->debug.NoActors.setValue(false);
        game.goToMainMenu();
        startNewGameThroughInput(game);
        engine->config->gameplay.FixInactivePartyEvents.setValue(fixed);
        engine->config->debug.NoActors.setValue(true);
        const MapId map = pMapTable->GetMapInfo("oute1.odm");
        game.teleportTo(map, Vec3f(0, 0, 0), 0);
        game.teleportTo(map, pLevelDecorations[99].vPosition - Vec3f(0, 200, 0), 90, -20);
        game.tick();
        for (Character &character : pParty->pCharacters) {
            character.inventory.clear();
            character._stats[ATTRIBUTE_MIGHT] = 200;
        }
        for (int index : {0, 1, 3})
            pParty->pCharacters[index].conditions.set(CONDITION_SLEEP, pParty->GetPlayingTime());
        game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_3);
        game.tick();
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
        ASSERT_FALSE(pParty->hasActiveCharacter());
        pParty->setHoldingItem(mm6::makeEventItem(17, std::to_underlying(herb)));
        game.pointMouseAtDecoration(99);
        auto firstCharacterTape = tapes.custom([=] { return inventoryCount(0, herb); });
        auto standInTape = tapes.custom([=] { return inventoryCount(2, herb); });
        auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
        auto pulledTape = tapes.questBit(static_cast<QuestBit>(313));
        auto generatedTape = tapes.custom([] { return mm6::chestTitleState().generatedArtifactFlags[3]; });
        auto activeTape = tapes.activeCharacterIndex();
        test.startTaping();
        game.tick();

        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick();

        test.stopTaping();
        EXPECT_EQ(firstCharacterTape, fixed ? tape(0) : tape(0, 1));
        EXPECT_EQ(standInTape, fixed ? tape(0, 1) : tape(0));
        EXPECT_EQ(heldTape, tape(herb, excalibur));
        EXPECT_EQ(pulledTape, tape(false, true));
        EXPECT_EQ(generatedTape, tape(0, 1));
        EXPECT_EQ(activeTape, tape(-1));
    }
}
