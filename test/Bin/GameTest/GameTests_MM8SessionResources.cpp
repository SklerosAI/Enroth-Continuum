#include "Testing/Game/GameTest.h"

#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/MM8/MM8Portraits.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Objects/Monsters.h"
#include "Engine/Random/Random.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Snapshots/MM8MapEntityReferences.h"
#include "Engine/Tables/HostilityTable.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/ObjectTable.h"
#include "Engine/Tables/OverlayTable.h"
#include "Engine/Tables/PortraitFrameTable.h"
#include "Engine/Spells/Spells.h"

#include "Library/FileSystem/Interface/FileSystem.h"
#include "Library/Lod/LodReader.h"
#include "Library/Platform/Application/PlatformApplication.h"

GAME_TEST(MM8SessionResources, SelectedOwnedTablesFreezeWithoutSimulationOrRandomDraws) {
    bool checked = false;
    game.runGameRoutine([&] {
        const auto gameplay = application->component<EngineRandomComponent>()->captureGameplayState();
        const int visual = vrng->peek(1000000);
        const Blob archive = dfs->read("data/games.lod");
        const MM8SessionResourceInputs input{archive, mm8::portraitRules(), *pItemTable, *pMapTable, *pPortraitFrameTable,
            *pNPCStats, *pOverlayTable, *pMonsterStats, *pMonsterList, *pObjectTable, *pSpriteFrameTable, *pSpellStats, *pHostilityTable};
        const MM8SessionResourceBundle bundle(GameTitle::MM8, input);
        const auto &view = bundle.view();
        EXPECT_TRUE(view.originalGames.exists("out01.odm"));
        EXPECT_EQ(view.inventory.definition(static_cast<ItemId>(802)).footprint, pItemTable->itemSizes[static_cast<ItemId>(802)]);
        ASSERT_NE(view.entities, nullptr);
        EXPECT_FALSE(view.entities->bindings().monsters.empty());
        EXPECT_EQ(view.overlays.definitions(), pOverlayTable->overlays.size());
        // Main Menu has not initialized live NPC names. Frozen NPC capture has separate post-initialization controls.
        EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), gameplay);
        EXPECT_EQ(vrng->peek(1000000), visual);
        checked = true;
    });
    game.tick();
    ASSERT_TRUE(checked);
}
