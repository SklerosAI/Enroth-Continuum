#pragma once

#include <vector>
#include <cstdint>

#include "Engine/Data/DecorationEnums.h"

#include "Library/Geometry/Vec.h"

#include "Utility/Flags.h"

enum class LevelDecorationFlag : uint16_t {
    LEVEL_DECORATION_TRIGGERED_BY_TOUCH = 0x01,
    LEVEL_DECORATION_TRIGGERED_BY_MONSTER = 0x02,
    LEVEL_DECORATION_TRIGGERED_BY_OBJECT = 0x04,
    LEVEL_DECORATION_VISIBLE_ON_MAP = 0x08,
    LEVEL_DECORATION_CHEST = 0x10,
    LEVEL_DECORATION_INVISIBLE = 0x20,
    LEVEL_DECORATION_OBELISK_CHEST = 0x40,
};
using enum LevelDecorationFlag;
MM_DECLARE_FLAGS(LevelDecorationFlags, LevelDecorationFlag)
MM_DECLARE_OPERATORS_FOR_FLAGS(LevelDecorationFlags)

struct LevelDecoration {
    LevelDecoration();
    int GetGlobalEvent();
    bool IsInteractive();
    bool IsObeliskChestActive();

    DecorationId uDecorationDescID = DECORATION_NULL;
    LevelDecorationFlags uFlags;
    Vec3f vPosition;
    int32_t _yawAngle = 0; // Only used for party spawn points, see `MapStartPoint`.
    uint16_t uCog = 0;
    uint16_t uEventID = 0;
    uint16_t uTriggerRange = 0;
    int16_t eventVarId = 0;
};

extern std::vector<LevelDecoration> pLevelDecorations;
extern std::vector<int> decorationsWithSound;

/**
 * @param state                         An interactive decoration's `decorVars` byte.
 * @return                              Global event that the decoration runs and names on hover.
 */
int decorationGlobalEvent(int state);

/**
 * @param eventId                       Global event an interactive decoration is to run, not zero.
 * @return                              The `decorVars` byte that makes it run that event.
 */
int decorationEventState(int eventId);

void RespawnGlobalDecorations();
