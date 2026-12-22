#pragma once

#include <memory>

#include "Engine/MM8/MM8MapFixes.h"

#include "Library/Lod/LodReader.h"

class FileSystem;

bool Initialize_GamesLOD_NewLOD();

/** The MM8 map fixes the gameplay config selects. The Arena's torches also need `torch01` in the decoration table. */
mm8::MapFixes configuredMM8MapFixes();

/** LOD reader for data/games.lod. */
extern std::unique_ptr<LodReader> pGames_LOD;
