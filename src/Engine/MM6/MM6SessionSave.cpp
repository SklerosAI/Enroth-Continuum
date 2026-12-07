#include "MM6SessionSave.h"

#include <algorithm>
#include <deque>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/Graphics/Overlays.h"
#include "Engine/MapEnumFunctions.h"
#include "Engine/PartyPlacement.h"
#include "Engine/Party.h"
#include "Engine/Resources/LOD.h"
#include "Engine/SaveLoad.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"
#include "Engine/Tables/OverlayTable.h"
#include "Engine/Tables/TileTable.h"
#include "Engine/Timer.h"

#include "Utility/String/Ascii.h"

#include "Library/Platform/Application/PlatformApplication.h"

#include "MM6Archive.h"
#include "MM6CustomItemIds.h"
#include "MM6ArtifactCollection.h"
#include "MM6BuffSaveFields.h"
#include "MM6BeaconRuntime.h"
#include "MM6ChestMapLoadRoute.h"
#include "MM6ChestReroll.h"
#include "MM6ChestSaveFields.h"
#include "MM6ChestTitleState.h"
#include "MM6CoreSaveRuntime.h"
#include "MM6DurableSaveFields.h"
#include "MM6HirelingSaveRuntime.h"
#include "MM6LoadedMapSource.h"
#include "MM6MapTimerSection.h"
#include "MM6MapTransition.h"
#include "MM6NpcSaveFields.h"
#include "MM6NpcStaticBaseline.h"
#include "MM6PersistentEventPublication.h"
#include "MM6PreEventGeneratedNpcReplay.h"
#include "MM6RawCursorImagePlan.h"
#include "MM6RawCursorShopProcessOwner.h"
#include "MM6RawPartyInventoryStage.h"
#include "MM6RawV2Admission.h"
#include "MM6RecoverySaveRuntime.h"
#include "MM6ResistanceSaveFields.h"
#include "MM6SaveMetadata.h"
#include "MM6SaveThumbnailSection.h"
#include "MM6ShopTitleState.h"
#include "MM6TravelSpells.h"

namespace mm6 {

static constexpr std::array<char, 4> GNPC = {'G', 'N', 'P', 'C'};
static constexpr std::array<char, 4> RNGS = {'R', 'N', 'G', 'S'};
static constexpr std::size_t RAW_SECTIONS = 19;
static std::unique_ptr<StagedSessionResume> pendingResume;

static std::optional<SessionResumeFields> decodeResumeFields(const SaveContainer &container) {
    int generated = -1;
    int random = -1;
    for (int index = 0; index < container.sections.size(); ++index) {
        const auto tag = container.sections[index].tag;
        if (tag == GNPC) {
            if (generated != -1)
                throw std::runtime_error("duplicate MM6 v7 GNPC owner");
            generated = index;
        } else if (tag == RNGS) {
            if (random != -1)
                throw std::runtime_error("duplicate MM6 v7 RNGS owner");
            random = index;
        }
    }
    if (generated == -1 && random == -1)
        return std::nullopt;
    if (generated != RAW_SECTIONS + 1 || random != generated + 1)
        throw std::runtime_error("MM6 v7 requires paired GNPC and RNGS after PRKM");
    return SessionResumeFields{decodeGeneratedNpcSection(container, GameTitle::MM6), decodeGameplayRngSection(container, GameTitle::MM6)};
}

static void requireMM6(GameTitle title) {
    if (title != GameTitle::MM6)
        throw std::runtime_error("MM6 session save requires the MM6 title");
}

static bool isMM6ItemTemplate(std::int32_t id) {
    return isNativeOrCustomItemId(id) && !pItemTable->items[static_cast<ItemId>(id)].iconName.empty();
}

static std::string deltaNameOf(std::string_view mapName) {
    return std::string(mapName.substr(0, mapName.size() - 3)) + (mapName.ends_with(".blv") ? "dlv" : "ddm");
}

static void requireKnownItem(const Item &item) {
    if (item.itemId != ITEM_NULL && !isMM6ItemTemplate(std::to_underlying(item.itemId)))
        throw std::runtime_error("MM6 session save holds an item outside the title table");
}

std::vector<std::uint8_t> encodeSessionSave(const SessionSaveFields &fields, GameTitle title) {
    requireMM6(title);
    SaveContainer container = decodeSaveContainer(encodeRawSave(fields.raw, title));
    container.version = SESSION_SAVE_VERSION;
    container.sections.push_back(encodeParkedMapSection(fields.maps, title));
    if (fields.resume) {
        if (fields.resume->generatedNpcs.mapName != fields.raw.metadata.header.mapFileName)
            throw std::runtime_error("MM6 v7 generated NPC map differs from HEAD");
        container.sections.push_back(encodeGeneratedNpcSection(fields.resume->generatedNpcs, title));
        container.sections.push_back(encodeGameplayRngSection(fields.resume->gameplayRng, title));
    }
    container.sections.push_back(encodeMapTimerSection(fields.timers, title));
    if (auto artifacts = encodeArtifactCollectionSection(fields.artifacts, title))
        container.sections.push_back(std::move(*artifacts));
    if (auto rerolls = encodeChestRerollSection(fields.rerolls, title))
        container.sections.push_back(std::move(*rerolls));
    if (auto town = encodeLastTownSection(fields.lastTown, title))
        container.sections.push_back(std::move(*town));
    if (auto beacons = encodeBeaconSection(fields.beacons, title))
        container.sections.push_back(std::move(*beacons));
    if (auto arcomage = encodeArcomageSection(fields.arcomage, title))
        container.sections.push_back(std::move(*arcomage));
    if (auto arena = encodeArenaSection(fields.arenaWins, title))
        container.sections.push_back(std::move(*arena));
    if (auto thumbnail = encodeSaveThumbnailSection(fields.thumbnailRgba, title))
        container.sections.push_back(std::move(*thumbnail));
    return encodeSaveContainer(container);
}

SessionSaveFields decodeSessionSave(std::span<const std::uint8_t> bytes, GameTitle title) {
    requireMM6(title);
    SaveContainer container = decodeSaveContainer(bytes);
    if (container.version != SESSION_SAVE_VERSION)
        throw std::runtime_error("MM6 session save has another EC6 version");
    SessionSaveFields result;
    result.thumbnailRgba = decodeSaveThumbnailSection(container, title);
    removeSaveThumbnailSection(&container, title);
    result.resume = decodeResumeFields(container);
    std::erase_if(container.sections, [](const SaveSection &section) { return section.tag == GNPC || section.tag == RNGS; });
    result.timers = decodeMapTimerSection(container, title);
    result.artifacts = decodeArtifactCollectionSection(container, title);
    result.rerolls = decodeChestRerollSection(container, title);
    result.lastTown = decodeLastTownSection(container, title);
    result.beacons = decodeBeaconSection(container, title);
    result.arcomage = decodeArcomageSection(container, title);
    result.arenaWins = decodeArenaSection(container, title);
    constexpr std::array<std::array<char, 4>, 7> optionalTags = {{
        {'T', 'I', 'M', 'R'}, {'A', 'R', 'T', 'C'}, {'C', 'H', 'R', 'L'}, {'L', 'T', 'W', 'N'},
        {'B', 'E', 'A', 'C'}, {'A', 'R', 'C', 'O'}, {'A', 'R', 'N', 'A'}
    }};
    std::erase_if(container.sections, [&](const SaveSection &section) { return std::ranges::contains(optionalTags, section.tag); });
    if (container.sections.size() != RAW_SECTIONS + 1)
        throw std::runtime_error("MM6 session save has a missing or extra section");
    result.maps = decodeParkedMapSection(container, title);
    std::erase_if(container.sections, [](const SaveSection &section) { return section.tag == std::array{'P', 'R', 'K', 'M'}; });
    container.version = 2;
    result.raw = decodeRawSave(encodeSaveContainer(container), title);
    if (result.resume && result.resume->generatedNpcs.mapName != result.raw.metadata.header.mapFileName)
        throw std::runtime_error("MM6 v7 generated NPC map differs from HEAD");
    return result;
}

std::unique_ptr<StagedSessionSave> stageSessionSave(std::span<const std::uint8_t> bytes, GameTitle title) {
    requireMM6(title);
    if (!engine || engine->gameTitle() != title || !pGames_LOD || !pMapTable || !pItemTable || !pOverlayTable ||
        !pTileTable || !engine->resources())
        throw std::runtime_error("MM6 session save needs a loaded MM6 runtime");
    SessionSaveFields fields = decodeSessionSave(bytes, title);

    const std::string &activeMap = fields.raw.metadata.header.mapFileName;
    if (!std::ranges::contains(fields.maps, activeMap, &ParkedMapRuntime::mapName))
        throw std::runtime_error("MM6 session save lacks the lists of its active map");
    for (const ParkedMapRuntime &map : fields.maps) {
        const MapId id = pMapTable->GetMapInfo(map.mapName);
        if (id == MAP_INVALID || isMapIndoor(title, id) != map.mapName.ends_with(".blv"))
            throw std::runtime_error("MM6 session save holds a map outside the title table");
        for (const Actor &actor : map.actors)
            std::ranges::for_each(actor.items, requireKnownItem);
        for (const SpriteObject &sprite : map.sprites)
            requireKnownItem(sprite.containing_item);
    }
    if (!fields.lastTown.empty() && !isTownPortalTown(pMapTable->GetMapInfo(fields.lastTown)))
        throw std::runtime_error("MM6 session save's last town is no Town Portal town");

    const LoadedMapSource maps(*pGames_LOD, *pMapTable, title);
    const NpcStaticBaseline freshNpcs = loadNpcStaticBaseline(*engine->resources(), title);
    std::unique_ptr<StagedSessionResume> resume;
    if (fields.resume) {
        const auto active = std::ranges::find(fields.maps, activeMap, &ParkedMapRuntime::mapName);
        const std::deque<Actor> actors(active->actors.begin(), active->actors.end());
        const auto replay = stagePreEventGeneratedNpcReplay(fields.resume->generatedNpcs, fields.resume->gameplayRng,
            actors, freshNpcs.stats(), activeMap, application->component<EngineRandomComponent>()->type(), title);
        requireGeneratedNpcActorAgreement(replay.generated, actors, activeMap, title);
        resume = std::make_unique<StagedSessionResume>();
        resume->owners = std::move(*fields.resume);
        resume->generatedRows = freshNpcs.stats().pAdditionalNPC;
        for (std::size_t row = 0; row < replay.generatedCount; ++row)
            resume->generatedRows[row] = replay.generated.rows[row].npc;
    }
    auto result = std::make_unique<StagedSessionSave>(StagedSessionSave{
        stageRawSessionFields(encodeRawSave(fields.raw, title), freshNpcs, maps.expectedNames(),
                              [&maps](std::string_view name) { return maps.readBase(name); }, isMM6ItemTemplate,
                              *pItemTable, pOverlayTable->overlays.size(), pTileTable->tileCount(), title),
        std::move(fields.maps), std::move(fields.timers), fields.artifacts, std::move(fields.rerolls), std::move(fields.lastTown)});
    stageBeacons(fields.beacons, &result->represented.party.party, *pMapTable, title);
    result->resume = std::move(resume);
    result->arcomage = fields.arcomage;
    result->arenaWins = fields.arenaWins;
    for (ArenaLevel level : result->represented.party.party.uNumArenaWins.indices())
        result->represented.party.party.uNumArenaWins[level] = fields.arenaWins[std::to_underlying(level) - 1];
    result->represented.party.party.mm6ArcomageWins = fields.arcomage.wins;
    result->represented.party.party.magisterRingClaimed = fields.arcomage.ringClaimed;
    if (result->represented.needsRecovery)
        throw std::runtime_error("MM6 session save needs recovery");
    return result;
}

std::vector<std::uint8_t> captureSessionSave(const RawSaveFields &sessionTemplate, std::string_view displayName,
                                             GameTitle title) {
    requireMM6(title);
    if (!engine || engine->gameTitle() != title || !pGames_LOD || !pMapTable || !pItemTable || !pParty || !pNPCStats ||
        engine->_currentLoadedMapId == MAP_INVALID || engine->_pendingTransition)
        throw std::runtime_error("MM6 session save needs a settled MM6 map");
    Party rawParty = *pParty;
    for (Character &character : rawParty.pCharacters)
        character.vBeacons.fill(std::nullopt);
    requireRawV2RepresentableState(rawParty, {}, title);
    (void) stageRawCursorImagePlan(*pParty, rawHeldCursorState(title), *pItemTable, title);
    const LoadedMapSource maps(*pGames_LOD, *pMapTable, title);
    if (pMapDeltas.size() != maps.expectedNames().size())
        throw std::runtime_error("MM6 session save map cache shape changed");

    std::vector<SessionMap> session = captureSessionMaps();
    SessionSaveFields fields;
    fields.raw = sessionTemplate;
    fields.raw.core = captureCoreFields(*pParty, title);
    const DurableSaveFields durable = captureDurableFields(*pParty, title);
    fields.raw.bits = durable.bits;
    fields.raw.effects = durable.effects;
    fields.raw.inventory = captureRawPartyInventories({*pParty, fields.raw.inventory}, *pItemTable, title);
    fields.raw.metadata = captureMetadata(std::string(displayName), title);
    fields.raw.metadata.overlays = captureSessionVisualFields(*gameTimer, ActiveOverlayList(), pOverlayTable->overlays.size(), title).overlays; // Hit flashes over actors, a load starts without them.
    fields.raw.npcs = captureNpcFields(*pNPCStats, title);
    fields.raw.resistances = captureResistanceFields(*pParty, title);
    fields.raw.buffs = captureBuffFields(*pParty, title);
    fields.raw.hirelings = captureHirelingFields(*pParty, title);
    fields.raw.recovery = captureRecoveryFields(*pParty, title);
    const auto held = captureRawHeldCursor(rawHeldCursorState(title), title);
    if (!held)
        throw std::runtime_error("MM6 session save cursor owner is not representable");
    fields.raw.heldItem = *held;
    fields.raw.shops = shopTitleState();

    const std::string activeDelta = deltaNameOf(fields.raw.metadata.header.mapFileName);
    for (SavedMapDelta &entry : fields.raw.maps.deltas) {
        const auto map = std::ranges::find(session, entry.name, &SessionMap::deltaName);
        if (map != session.end()) {
            const auto *begin = static_cast<const std::uint8_t *>(map->delta.data());
            entry.bytes.assign(begin, begin + map->delta.size());
        } else {
            const auto cached = pMapDeltas.find(entry.name);
            if (cached == pMapDeltas.end())
                throw std::runtime_error("MM6 session save map cache lacks a delta");
            const auto *begin = static_cast<const std::uint8_t *>(cached->second.data());
            entry.bytes.assign(begin, begin + cached->second.size());
        }
        if (entry.name == activeDelta)
            fields.raw.chest = captureChestSaveFields(chestTitleState(), activeDelta, entry.bytes, title);
    }
    if (fields.raw.chest.activeDeltaName != activeDelta)
        throw std::runtime_error("MM6 session save has no delta for its active map");
    for (SessionMap &map : session)
        fields.maps.push_back(std::move(map.runtime));
    fields.timers = mapTimerFirings();
    fields.artifacts = artifactCollection();
    fields.rerolls = chestRerollLayouts();
    if (pParty->mm6LastTown != MAP_INVALID)
        fields.lastTown = ascii::toLower(pMapTable->pInfos[pParty->mm6LastTown].fileName);
    fields.beacons = captureBeacons(*pParty, *pMapTable, title);
    fields.arcomage = {pParty->mm6ArcomageWins, pParty->magisterRingClaimed};
    for (ArenaLevel level : pParty->uNumArenaWins.indices())
        fields.arenaWins[std::to_underlying(level) - 1] = pParty->uNumArenaWins[level];
    fields.resume = SessionResumeFields{
        captureGeneratedNpcFields(pActors, *pNPCStats, fields.raw.metadata.header.mapFileName, title),
        captureGameplayRngFields(*application->component<EngineRandomComponent>(), title)};
    return encodeSessionSave(fields, title);
}

void publishSessionSave(StagedSessionSave *staged, GameTitle title) {
    requireMM6(title);
    if (!engine || engine->gameTitle() != title || !pMapTable || !pParty || !pNPCStats)
        throw std::runtime_error("MM6 session load needs a fresh MM6 session");
    StagedRawSessionFields &represented = staged->represented;
    const MapId activeMap = pMapTable->GetMapInfo(represented.raw.saved.metadata.header.mapFileName);
    pendingResume = std::move(staged->resume);
    *pParty = represented.party.party;
    pParty->mm6LastTown = staged->lastTown.empty() ? MAP_INVALID : pMapTable->GetMapInfo(staged->lastTown);
    *pNPCStats = represented.world.world.npcs;
    *gameTimer = represented.world.visuals.timer;
    *pActiveOverlayList = represented.world.visuals.overlays;
    pMapDeltas = std::move(represented.world.world.mapDeltas);
    chestTitleState() = represented.world.chestTitle;
    publishFreshChildPersistentEventZeros(&engine->_persistentVariables, represented.persistentEvents, title);
    publishRawCursorShopOwners(&rawHeldCursorState(title), &shopTitleState(), represented.raw.saved,
                               {std::move(represented.raw.cursor), std::move(represented.raw.shops)}, title);

    std::vector<SessionMap> maps;
    for (ParkedMapRuntime &runtime : staged->maps) {
        SessionMap map;
        map.deltaName = deltaNameOf(runtime.mapName);
        map.delta = decodeMM6ArchiveEntry(pMapDeltas.at(map.deltaName));
        map.runtime = std::move(runtime);
        maps.push_back(std::move(map));
    }
    restoreSessionMaps(std::move(maps));
    mapTimerFirings() = std::move(staged->timers);
    artifactCollection() = staged->artifacts;
    chestRerollLayouts() = std::move(staged->rerolls);
    admitChestMapLoad(activeMap);
    engine->_pendingTransition = MapDestination(activeMap, MAP_START_POINT_PARTY);
    engineFlags |= ENGINE_LOADING_SAVEGAME | ENGINE_SKIP_NEXT_WORLD_UPDATE;
}

bool restoreSessionGeneratedNpcsAtNativeMap() {
    if (!pendingResume)
        return false;
    if (!engine || engine->gameTitle() != GameTitle::MM6 || !pNPCStats || pendingResume->rowsPublished)
        throw std::runtime_error("MM6 v7 generated NPC replay is out of phase");
    requireGeneratedNpcActorAgreement(pendingResume->owners.generatedNpcs, pActors,
        pMapTable->pInfos[engine->_currentLoadedMapId].fileName, GameTitle::MM6);
    pNPCStats->pAdditionalNPC.swap(pendingResume->generatedRows);
    pNPCStats->uNewlNPCBufPos = static_cast<int>(pendingResume->owners.generatedNpcs.rows.size());
    pendingResume->rowsPublished = true;
    return true;
}

void restoreSessionRngBeforeEvents() {
    if (!pendingResume)
        return;
    if (!pendingResume->rowsPublished)
        throw std::runtime_error("MM6 v7 RNG replay precedes generated NPC publication");
    application->component<EngineRandomComponent>()->restoreGameplayState(pendingResume->owners.gameplayRng);
    pendingResume.reset();
}

void clearSessionReplay() {
    pendingResume.reset();
}

} // namespace mm6
