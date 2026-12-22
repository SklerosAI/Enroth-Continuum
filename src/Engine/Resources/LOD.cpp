#include "LOD.h"

#include <memory>

#include "Application/GameConfig.h"

#include "Engine/Engine.h"
#include "Engine/MM6/MM6GameArchives.h"

#include "EngineFileSystem.h"

std::unique_ptr<LodReader> pGames_LOD;

bool Initialize_GamesLOD_NewLOD() {
    pGames_LOD = std::make_unique<LodReader>(dfs->read("data/games.lod"));
    mm6::applyGameArchives(pGames_LOD.get(), *dfs, engine->gameTitle(), engine->config->gameplay.FixDataFiles.value());
    mm8::applyMapFixes(pGames_LOD.get(), engine->gameTitle(), configuredMM8MapFixes());
    return true;
}

mm8::MapFixes configuredMM8MapFixes() {
    const auto &gameplay = engine->config->gameplay;
    return {gameplay.FixMM8LostChestArtifact.value(), gameplay.FixMM8DuplicateChests.value(), gameplay.FixMM8ChestFrontClick.value()};
}
