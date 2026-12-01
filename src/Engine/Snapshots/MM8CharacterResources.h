#pragma once

#include "Engine/Snapshots/MM8CharacterBeacons.h"
#include "Engine/Snapshots/MM8CharacterPresentation.h"

class LodReader;
struct MapTable;
struct PortraitFrameTable;

/** Binds native beacon map indexes using the original archive directory order and copied MM8 MapStats names. */
MM8BeaconContext makeMM8BeaconContext(GameTitle title, const LodReader &originalGames, const MapTable &maps);

/** Binds expressions and the four native talk heads to a checked, already decoded MM8 portrait frame table. */
MM8CharacterPresentationContext makeMM8CharacterPresentationContext(GameTitle title, const PortraitFrameTable &frames);
