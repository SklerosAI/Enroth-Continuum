#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/Evt/EvtInterpreter.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/MM6/MM6ChestTitleState.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIWindow.h"

#include "Utility/Memory/Blob.h"

#include "MM6CampaignChain.h"

static void startNewGameThroughInput(EngineController &game) {
    // Each character takes its first three optional skills and up to three points in every attribute, then the party
    // enters the first map.
    constexpr PlatformKey characterKeys[] = {PlatformKey::KEY_DIGIT_1, PlatformKey::KEY_DIGIT_2, PlatformKey::KEY_DIGIT_3,
                                             PlatformKey::KEY_DIGIT_4};
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (PlatformKey key : characterKeys) {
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

static constexpr ItemId kExcalibur = static_cast<ItemId>(403);
static constexpr ItemId kPoppysnaps = static_cast<ItemId>(160); // An herb that takes one backpack cell.
static constexpr int kStoneEvent = 226; // The sword in the stone on oute1.
static constexpr int kStoneDecoration = 99;

static void standAtStone(EngineController &game) {
    // South of the stone, looking down at it.
    const MapId oute1 = pMapTable->GetMapInfo("oute1.odm");
    if (engine->_currentLoadedMapId != oute1)
        game.teleportTo(oute1, Vec3f(0, 0, 0), 0);
    game.teleportTo(oute1, pLevelDecorations[kStoneDecoration].vPosition - Vec3f(0, 200, 0), 90, -20);
    game.tick(); // The party lands, and the stone gets drawn.
}

static void pullAtStone(EngineController &game) {
    game.pointMouseAtDecoration(kStoneDecoration);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
}

static void fillBackpacks() {
    // Fixture, every backpack is full of herbs.
    Item herb;
    herb.itemId = kPoppysnaps;
    for (Character &character : pParty->pCharacters) {
        character.inventory.clear();
        while (character.inventory.tryAdd(herb)) {}
    }
}

static void holdHerbWithFullBackpacks(EngineController &game) {
    // The first character takes an herb out of a full backpack. The fixture then plugs the cell it left, so the herb in
    // hand has nowhere to go.
    fillBackpacks();
    game.goToInventory(0);
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(14, 17) + Pointi(16, 16)); // The first backpack cell.
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    Item herb;
    herb.itemId = kPoppysnaps;
    pParty->pCharacters[0].inventory.tryAdd(herb);
}

static std::string moveToMap(std::string_view mapName, Vec3i position) {
    // An MM6 event 1 with one MoveToMap record.
    std::string payload(26, '\0');
    const int coordinates[] = {position.x, position.y, position.z};
    for (int axis = 0; axis < 3; axis++)
        for (int byte = 0; byte < 4; byte++)
            payload[axis * 4 + byte] = static_cast<char>(static_cast<unsigned>(coordinates[axis]) >> (8 * byte));
    payload += mapName;
    payload += '\0';
    return std::string(1, static_cast<char>(4 + payload.size())) + std::string("\x01\x00\x00\x06", 4) + payload;
}

static std::string chestContents(int chestId) {
    // Every item of the chest with its grid cell.
    std::string result;
    for (InventoryEntry entry : vChests[chestId].inventory.entries())
        result += fmt::format(" {}@{},{}", std::to_underlying(entry->itemId), entry.geometry().x, entry.geometry().y);
    return result;
}

static int carried(ItemId itemId) {
    int count = 0;
    for (const Character &character : pParty->pCharacters)
        for (InventoryConstEntry entry : character.inventory.entries())
            count += entry->itemId == itemId;
    return count;
}

static int onTheGround(ItemId itemId) {
    return std::ranges::count_if(pSpriteObjects, [itemId](const SpriteObject &sprite) { return sprite.uObjectDescID && sprite.containing_item.itemId == itemId; });
}

GAME_TEST(MM6EventRewards, ExcaliburComesOutOfTheStone) {
    // Pulling Excalibur from the stone ended the game.
    startNewGameThroughInput(game);
    standAtStone(game);
    auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto identifiedTape = tapes.custom([] { return pParty->pPickedItem.IsIdentified(); });
    auto generatedTape = tapes.custom([] { return mm6::chestTitleState().generatedArtifactFlags[3]; }); // Excalibur's flag.
    auto pulledTape = tapes.questBit(static_cast<QuestBit>(313));
    auto stoneTape = tapes.custom([] { return pLevelDecorations[kStoneDecoration].uDecorationDescID; });
    auto carriedTape = tapes.custom([] { return carried(kExcalibur); });
    test.startTaping();

    pullAtStone(game); // The first character, who is the active one, isn't strong enough.
    pParty->pCharacters[0]._stats[ATTRIBUTE_MIGHT] = 200; // Fixture, the stone lets go of the sword for 200 Might.
    pullAtStone(game);
    game.pressGuiButton("Game_Character1"); // The sword goes into the first character's backpack.
    game.tick();

    EXPECT_EQ(heldTape, tape(ITEM_NULL, kExcalibur, ITEM_NULL));
    EXPECT_EQ(identifiedTape, tape(false, true, false));
    EXPECT_EQ(generatedTape, tape(0, 1));
    EXPECT_EQ(pulledTape, tape(false, true));
    EXPECT_EQ(stoneTape.size(), 2); // The stone with the sword becomes the stone without it.
    EXPECT_EQ(carriedTape, tape(0, 1));
}

GAME_TEST(MM6EventRewards, HeldItemDropsWhenTheStoneGivesExcalibur) {
    // An event that gave an item while the party held one, with no room in any backpack, ended the game. The held item
    // drops to the ground and the new one comes in hand.
    startNewGameThroughInput(game);
    standAtStone(game);
    pParty->pCharacters[0]._stats[ATTRIBUTE_MIGHT] = 200; // Fixture, the stone lets go of the sword for 200 Might.
    holdHerbWithFullBackpacks(game);
    auto heldTape = tapes.custom([] { return pParty->pPickedItem.itemId; });
    auto carriedTape = tapes.custom([] { return carried(kPoppysnaps); });
    auto groundTape = tapes.custom([] { return onTheGround(kPoppysnaps); });
    test.startTaping();

    pullAtStone(game);

    EXPECT_EQ(heldTape, tape(kPoppysnaps, kExcalibur));
    EXPECT_EQ(carriedTape, tape(carriedTape.front()));
    EXPECT_EQ(groundTape.delta(), +1);
}

GAME_TEST(MM6EventRewards, HeldItemDropsWhenBonesGiveAWeapon) {
    // A pile of bones in the Abandoned Temple that gave a weapon while the party held an item, with no room in any
    // backpack, ended the game. The held item drops to the floor and the weapon comes in hand.
    startNewGameThroughInput(game);
    engine->config->debug.NoActors.setValue(true); // The temple's monsters would come for the party.
    game.teleportTo(pMapTable->GetMapInfo("d02.blv"), Vec3f(-24320, -7830, -2201), 90);
    holdHerbWithFullBackpacks(game);
    auto heldHerbTape = tapes.custom([] { return pParty->pPickedItem.itemId == kPoppysnaps; });
    auto heldWeaponTape = tapes.custom([] { return pParty->pPickedItem.itemId != ITEM_NULL && pParty->pPickedItem.isWeapon(); });
    auto carriedTape = tapes.custom([] { return carried(kPoppysnaps); });
    auto groundTape = tapes.custom([] { return onTheGround(kPoppysnaps); });
    test.startTaping();

    useMM6CampaignChainDecoration(game, 107); // Event 18, a level 1 weapon.

    EXPECT_EQ(heldHerbTape, tape(true, false));
    EXPECT_EQ(heldWeaponTape, tape(false, true));
    EXPECT_EQ(carriedTape, tape(carriedTape.front()));
    EXPECT_EQ(groundTape.delta(), +1);
}

GAME_TEST(MM6MapReload, MoveToMapOntoTheSameMapKeepsItAsItWas) {
    // A MoveToMap that named the map the party stood on ended the game, the reload had no chests to work with. The
    // map comes back as the party left it. No shipped MM6 script does this.
    startNewGameThroughInput(game);
    game.teleportTo(engine->_currentLoadedMapId, Vec3f(-9728, -11319, 160), 0);
    const Actor *monster = game.spawnMonster(pParty->pos + Vec3f(200, 0, 0), static_cast<MonsterId>(121), SPAWN_DUMMY);
    game.pointMouseAtActor(monster->id);
    for (int attack = 0; attack < 1000 && monster->aiState != Dead; attack++) {
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
    }
    ASSERT_EQ(monster->aiState, Dead);
    auto mapTape = tapes.map();
    auto positionTape = tapes.custom([] { return pParty->pos.toInt(); });
    auto chestTape = tapes.custom([] { return chestContents(2); });
    auto deadTape = tapes.custom([] { return std::ranges::count(pActors, Dead, &Actor::aiState); });
    test.startTaping();

    EvtProgram program = EvtProgram::load(Blob::fromString(moveToMap("oute3.odm", Vec3i(-12000, -6000, 400))), GameTitle::MM6);
    game.tick();
    game.runGameRoutine([&] { (void) EvtInterpreter().executeInstruction(program.instruction(1, 0)); });
    game.tick();
    game.skipLoadingScreen();
    game.tick();

    EXPECT_EQ(mapTape, tape(pMapTable->GetMapInfo("oute3.odm")));
    EXPECT_EQ(positionTape.front().xy(), Vec2i(-9728, -11319));
    EXPECT_EQ(positionTape.back().xy(), Vec2i(-12000, -6000));
    EXPECT_NE(chestTape.front(), std::string());
    EXPECT_EQ(chestTape, tape(chestTape.front()));
    EXPECT_EQ(deadTape, tape(1));
}
