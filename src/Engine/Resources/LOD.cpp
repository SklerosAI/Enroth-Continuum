#include "LOD.h"

#include <memory>

#include "Application/GameConfig.h"

#include "Engine/Engine.h"
#include "Engine/MM6/MM6GameArchives.h"
#include "Engine/MM8/MM8ArenaTorch.h"
#include "Engine/Tables/DecorationTable.h"

#include "EngineFileSystem.h"

std::unique_ptr<LodReader> pGames_LOD;

bool Initialize_GamesLOD_NewLOD() {
    pGames_LOD = std::make_unique<LodReader>(dfs->read("data/games.lod"));
    if (engine->gameTitle() == GameTitle::MM6)
        mm6::applyGameArchives(pGames_LOD.get(), *dfs, GameTitle::MM6, engine->config->gameplay.FixDataFiles.value());
    mm8::applyMapFixes(pGames_LOD.get(), engine->gameTitle(), configuredMM8MapFixes());
    return true;
}

mm8::MapFixes configuredMM8MapFixes() {
    if (engine->gameTitle() != GameTitle::MM8)
        return {};
    const auto &gameplay = engine->config->gameplay;
    const bool torches = pDecorationTable && pDecorationTable->decorationId(mm8::arenaTorchName) != DECORATION_NULL;
    return {gameplay.FixMM8LostChestArtifact.value(), gameplay.FixMM8DuplicateChests.value(), gameplay.FixMM8ChestFrontClick.value(),
            gameplay.FixMM8ArenaTorches.value() && torches};
}
