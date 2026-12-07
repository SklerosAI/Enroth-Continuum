#pragma once

#include <cstdint>
#include <array>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Engine/GameTitle.h"

#include "MM6ArcomageSection.h"
#include "MM6Arena.h"
#include "MM6ArtifactCollectionSection.h"
#include "MM6ChestRerollSection.h"
#include "MM6LastTownSection.h"
#include "MM6BeaconSection.h"
#include "MM6MapVisit.h"
#include "MM6ParkedMapSection.h"
#include "MM6RawSaveFields.h"
#include "MM6RawSessionStage.h"
#include "MM6GeneratedNpcSaveFields.h"
#include "MM6GameplayRngSaveFields.h"

namespace mm6 {

inline constexpr std::uint16_t SESSION_SAVE_VERSION = 7;

struct SessionResumeFields {
    GeneratedNpcSaveFields generatedNpcs;
    GameplayRandomState gameplayRng;
};

/**
 * EC6 v7, a save on any map. The nineteen v2 raw owners hold the party, and `MAPS` the native delta of every map with
 * the visited maps as the party left them. `PRKM` holds the actors, ground items and event variables of the active map
 * and of every visited map. Paired `GNPC` and `RNGS` after `PRKM` preserve the active map's generated NPCs and gameplay
 * random state. Older saves omit both. The optional `TIMR` holds when each map's periodic timers last went off, a save
 * written before it existed has none. The optional `ARTC` after it holds the All Artifacts mod's ledger, only once the mod
 * started it. The optional `CHRL` after it holds the chests the chest reroll mod can still reroll, only when there are
 * any. The optional `LTWN` holds the town Town Portal goes to, once the party walked into a house in a town.
 * The optional `BEAC` holds every character's beacons and their previews. The final optional `THMB` holds the
 * save-list preview.
 */
struct SessionSaveFields {
    RawSaveFields raw;
    std::vector<ParkedMapRuntime> maps;
    MapTimerFirings timers;
    ArtifactCollection artifacts;
    ChestRerollLayouts rerolls;
    std::string lastTown; // Map file name, empty for none.
    SavedBeacons beacons;
    std::vector<std::uint8_t> thumbnailRgba;
    std::optional<SessionResumeFields> resume;
    ArcomageProgress arcomage;
    ArenaWins arenaWins{};
};

std::vector<std::uint8_t> encodeSessionSave(const SessionSaveFields &fields, GameTitle title);

/**
 * @param bytes                         Encoded save.
 * @param title                         Game title, only MM6 is accepted.
 * @return                              Decoded fields. Throws for another container version, a missing or extra
 *                                      section, or a malformed owner.
 */
SessionSaveFields decodeSessionSave(std::span<const std::uint8_t> bytes, GameTitle title);

struct StagedSessionResume {
    SessionResumeFields owners;
    std::array<NPCData, 100> generatedRows;
    bool rowsPublished = false;
};

struct StagedSessionSave {
    StagedRawSessionFields represented;
    std::vector<ParkedMapRuntime> maps;
    MapTimerFirings timers;
    ArtifactCollection artifacts;
    ChestRerollLayouts rerolls;
    std::string lastTown;
    std::unique_ptr<StagedSessionResume> resume;
    ArcomageProgress arcomage;
    ArenaWins arenaWins{};
};

/**
 * Stages a v7 save against the loaded MM6 archive and tables, the way its load would publish it. Read-only.
 *
 * @param bytes                         Encoded save.
 * @param title                         Game title, only MM6 is accepted.
 * @return                              Staged owners. Throws when the save can't be loaded as it is.
 */
std::unique_ptr<StagedSessionSave> stageSessionSave(std::span<const std::uint8_t> bytes, GameTitle title);

/**
 * Captures the running MM6 session on whatever map the party is on. Read-only.
 *
 * @param sessionTemplate               Raw owners the session was loaded or created with. The inventory capture keeps
 *                                      their item records where the items didn't change.
 * @param displayName                   Title shown in the save list.
 * @param title                         Game title, only MM6 is accepted.
 * @return                              Encoded v7 save, including an item on the cursor. Throws for an inconsistent
 *                                      session or a map change in flight.
 */
std::vector<std::uint8_t> captureSessionSave(const RawSaveFields &sessionTemplate, std::string_view displayName,
                                             GameTitle title);

/**
 * Publishes a staged v7 save to a fresh MM6 session: the party and world owners, and every map of the save as a parked
 * map. Then requests the active map with a savegame load, which restores it like a return. Owners published before a
 * throw stay partial.
 *
 * @param staged                        Staged save, its owners are moved out.
 * @param title                         Game title, only MM6 is accepted.
 */
void publishSessionSave(StagedSessionSave *staged, GameTitle title);

/** Restores a staged v7 NPC pool at the native generation boundary. False retains legacy map generation. */
bool restoreSessionGeneratedNpcsAtNativeMap();

/** Restores a staged v7 gameplay endpoint after native setup, before map-load events, and consumes the replay. */
void restoreSessionRngBeforeEvents();

/** Discards a pending v7 replay when a session ends or another load replaces it. */
void clearSessionReplay();

} // namespace mm6
