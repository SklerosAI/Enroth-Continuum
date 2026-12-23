#include "MM8SessionRestore.h"

#include <memory>
#include <string>
#include <utility>
#include <unordered_map>
#include <vector>

#include "Engine/Engine.h"
#include "Engine/MM8/MM8RosterAdmission.h"
#include "Engine/MM8/MM8RosterRules.h"
#include "Engine/MM8/MM8SpecialJump.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Tables/ObjectTable.h"
#include "Engine/EngineGlobals.h"
#include "Engine/MapEnumFunctions.h"
#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Overlays.h"
#include "Engine/Graphics/MM8AppearanceGraphics.h"
#include "Engine/Graphics/MM8OutdoorTiles.h"
#include "Engine/Graphics/MM8OutdoorGeometry.h"
#include "Engine/MM8/MM8WorldSource.h"
#include "Engine/Party.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/SaveLoad.h"
#include "Engine/Spells/CastSpellInfo.h"
#include "Engine/TurnEngine/TurnEngine.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Engine/Snapshots/MM8SessionHeader.h"
#include "Engine/Snapshots/TableSerialization.h"
#include "Engine/Snapshots/MM8StagedSession.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/TileTable.h"
#include "Engine/Timer.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/UIGame.h"
#include "GUI/GUIProgressBar.h"

#include "Library/Platform/Application/PlatformApplication.h"
#include "Library/Snapshots/SnapshotSerialization.h"

#include "Utility/Exception.h"

static std::function<void()> restorePreEventCheckpoint;
static std::function<void()> restoreCompletionCheckpoint;

void mm8::testing::setRestorePreEventCheckpoint(std::function<void()> callback) {
    restorePreEventCheckpoint = std::move(callback);
}

void mm8::testing::setRestoreCompletionCheckpoint(std::function<void()> callback) {
    restoreCompletionCheckpoint = std::move(callback);
}

static void moveTrollPlateToBackpacks(Party &party, const MM8InventoryContext &context) {
    for (Character &character : party.pCharacters.roster()) {
        CharacterInventory &inventory = character.inventory;
        const auto equipped = inventory.entry(ITEM_SLOT_ARMOUR);
        if (!equipped)
            continue;
        const auto &definition = context.definition(equipped->itemId);
        if (!mm8::isPlateArmorOnTrollBody(character.uCurrentFace, definition.fields.type, equipped->skill()))
            continue;
        const int index = equipped.index();
        Item plate = inventory.take(equipped);
        plate.mm8RawRecord->setRawByte(MM8ItemByte::BODY_SLOT, 0);
        const InventoryItemGeometry geometry{plate.itemId, definition.footprint};
        for (int x = 0; x <= inventory.gridSize().w - geometry.size.w; ++x) {
            for (int y = 0; y <= inventory.gridSize().h - geometry.size.h; ++y)
                if (inventory.tryRestoreAt(index, Pointi(x, y), plate, geometry))
                    break;
            if (inventory.entry(index))
                break;
        }
        if (!inventory.entry(index))
            throw Exception("Make room in {}'s backpack before enabling the MM8 Troll plate armor fix.", character.name);
    }
}

struct mm8::SessionRestore::State {
    MM8StagedSession session;
    std::unique_ptr<Party> party;
    MM8InventoryContext inventory;
    std::vector<Sizei> chestSizes;
    TileTable tiles;
    MapId map;
    std::string slotName;
    bool partyPublished = false;
    bool worldBuilt = false;

    State(const Blob &bytes, const MM8SessionResources &resources, std::string_view selectedSlot) :
        session(bytes, resources), party(std::make_unique<Party>(session.party())), inventory(resources.inventory), chestSizes(resources.chestSizes),
        map(pMapTable->GetMapInfo(session.header().mapName())), slotName(selectedSlot) {}
};

mm8::SessionRestore::SessionRestore(const Blob &bytes, const MM8SessionResources &resources, std::string_view slotName) {
    if (!engine || engine->gameTitle() != GameTitle::MM8 || !pMapTable || !pNPCStats || !gameTimer ||
        engine->config->debug.NoActors.value() || engine->config->debug.NoDecorations.value())
        throw Exception("MM8 restore requires matching live resources without destructive debug filters");
    auto staged = std::make_unique<State>(bytes, resources, slotName);
    if (engine->config->gameplay.FixMM8TrollPlateArmor.value())
        moveTrollPlateToBackpacks(*staged->party, staged->inventory);
    validateMM8AppearanceParty(*staged->party, resources);
    if (application->component<EngineRandomComponent>()->type() != staged->session.rng().type)
        throw Exception("MM8 restored gameplay RNG differs from the selected engine");
    if (staged->map == MAP_INVALID || isMapIndoor(GameTitle::MM8, staged->map) != staged->session.indoors())
        throw Exception("MM8 restore map metadata does not match its staged geometry");
    const std::string name(staged->session.header().mapName());
    EvtProgram events = EvtProgram::load(engine->resources()->eventsData(name.substr(0, name.size() - 4) + ".evt"), GameTitle::MM8);
    const size_t chestCount = staged->session.indoors() ? staged->session.indoorDelta()->chests.size() : staged->session.outdoorDelta()->chests.size();
    for (const auto trigger : events.enumerateTriggers(EVENT_OpenChest)) {
        const int id = events.instruction(trigger.eventId, trigger.eventStep).data.chest_id;
        if (id < 0 || static_cast<size_t>(id) >= chestCount)
            throw Exception("MM8 restored map EVT refers to an absent chest");
    }
    if (!staged->session.indoors()) {
        const auto selector = static_cast<unsigned char>(staged->session.outdoorBase()->description.back());
        deserialize(engine->resources()->eventsData(mm8::outdoorTileTable(selector)), &staged->tiles, GameTitle::MM8);
        validateMM8OutdoorGeometry(*staged->session.outdoorBase(), *staged->session.outdoorDelta(), staged->tiles);
    }
    _state = std::move(staged);
}

mm8::SessionRestore::~SessionRestore() = default;

void mm8::SessionRestore::publishParty() {
    if (_state->partyPublished)
        throw Exception("MM8 restore party was already published");
    // Allocate every copy before the first live owner changes.
    auto npcs = _state->session.npcs().records;
    std::unordered_map<std::string, Blob> maps;
    for (const auto &[name, bytes] : _state->session.mapDeltas())
        maps.emplace(name, Blob::share(bytes));
    CastSpellInfoHelpers::cancelSpellCastInProgress();
    if (pParty->bTurnBasedModeOn)
        pTurnEngine->End(false);
    windowManager.DeleteAllVisibleWindows(); // Retire old character/NPC views before replacing their owners.
    pPartyActionQueue->uNumActions = 0;
    clearMM8SessionBacking();
    *pParty = std::move(*_state->party);
    _state->party.reset();
    *gameTimer = _state->session.clock();
    *pActiveOverlayList = _state->session.overlays();
    pNPCStats->pNPCData = std::move(npcs);
    pNPCStats->pGroups = _state->session.npcs().groups;
    pNPCStats->uNewlNPCBufPos = 0;
    pMapDeltas = std::move(maps);
    pParty->bTurnBasedModeOn = false;
    pParty->floor_face_id = -1;
    pParty->setActiveCharacterIndex(-1);
    if (pParty->canActCount())
        pParty->setActiveToFirstCanAct();
    gameTimer->setPaused(true);
    gameTimer->setTurnBased(false);
    current_character_screen_window = WINDOW_CHARACTER_STATS;
    SetUserInterface(pParty->alignment);
    bFlashQuestBook = false;
    bFlashAutonotesBook = false;
    bFlashHistoryBook = false;
    engine->_pendingTransition = MapDestination(_state->map, MAP_START_POINT_PARTY);
    engineFlags |= ENGINE_LOADING_SAVEGAME | ENGINE_SKIP_NEXT_WORLD_UPDATE;
    _state->partyPublished = true;
}

void mm8::SessionRestore::buildWorld() {
    if (!_state->partyPublished || _state->worldBuilt || engine->_currentLoadedMapId != _state->map || !gameTimer->isPaused())
        throw Exception("MM8 restored world was requested outside its paused publication boundary");
    if (_state->session.indoors())
        loadAndPrepareRestoredMM8BLV(*_state->session.indoorBase(), *_state->session.indoorDelta(), _state->inventory, _state->chestSizes);
    else
        loadAndPrepareRestoredMM8ODM(_state->map, *_state->session.outdoorBase(), *_state->session.outdoorDelta(), _state->tiles,
                                    _state->inventory, _state->chestSizes);
    validateSpriteCarrier(*pParty, pSpriteObjects, *pObjectTable);
    // The restored outdoor builder bypasses the legacy loader that normally clears this one-map flag.
    // World preparation is complete; on-load callbacks and later live travel must not inherit save-load policy.
    engineFlags &= ~ENGINE_LOADING_SAVEGAME;
    _state->worldBuilt = true;
}

void mm8::SessionRestore::restoreBeforeEvents() {
    if (!_state->worldBuilt || !gameTimer->isPaused())
        throw Exception("MM8 restore cannot run callbacks before its paused world is complete");
    restoreMM8DateSchedule(_state->session.dates());
    application->component<EngineRandomComponent>()->restoreGameplayState(_state->session.rng());
    if (restorePreEventCheckpoint)
        restorePreEventCheckpoint();
}

void mm8::SessionRestore::complete() {
    if (!_state->worldBuilt || !gameTimer->isPaused())
        throw Exception("MM8 restore completion requires a paused complete world");
    if (restoreCompletionCheckpoint)
        restoreCompletionCheckpoint();
    beginMM8ImportedSessionBacking(*pParty, _state->session);
    if (!_state->slotName.empty()) {
        engine->_mm8SaveMenuSelections = {};
        engine->_lastLoadedSaveFileName.swap(_state->slotName);
    }
}

void mm8::SessionRestore::setAbandonRollback(std::function<void()> rollback) {
    _abandonRollback = std::move(rollback);
}

void mm8::beginSessionRestore(const Blob &bytes, const MM8SessionResources &resources, std::string_view slotName) {
    if (engine->_mm8SessionRestore)
        throw Exception("An MM8 restore is already pending");
    const auto admitted = admitMM8BuiltinRecruits(bytes, resources);
    auto staged = std::make_unique<SessionRestore>(admitted ? *admitted : bytes, resources, slotName);
    engine->_mm8SessionRestore = std::move(staged);
    engine->_mm8SessionRestore->publishParty();
}

void mm8::completeSessionRestore() {
    if (engine->_mm8SessionRestore) {
        engine->_mm8SessionRestore->complete();
        engine->_mm8SessionRestore.reset();
    }
}

bool mm8::abandonSessionRestore(bool allowUnpublished) {
    if (!engine || engine->gameTitle() != GameTitle::MM8 || (!allowUnpublished && !engine->_mm8SessionRestore))
        return false;
    std::function<void()> rollback;
    if (engine->_mm8SessionRestore) {
        rollback = std::move(engine->_mm8SessionRestore->_abandonRollback);
        engine->_mm8SessionRestore.reset();
        clearMM8SessionBacking();
    }
    if (rollback)
        rollback();
    engine->_pendingTransition.reset();
    windowManager.DeleteAllVisibleWindows(); // Also clears both UI message queues and restores the primary window.
    gameTimer->setPaused(true);
    animTimer->setPaused(true);
    pPartyActionQueue->uNumActions = 0;
    engineFlags &= ~(ENGINE_LOADING_SAVEGAME | ENGINE_SKIP_NEXT_WORLD_UPDATE | ENGINE_SKIP_NEXT_USER_INPUT);
    uGameState = GAME_STATE_GAME_QUITTING_TO_MAIN_MENU;
    pGameLoadingUI_ProgressBar->Release();
    return true;
}
