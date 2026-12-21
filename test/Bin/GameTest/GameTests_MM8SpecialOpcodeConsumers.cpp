#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <map>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ChestTestHelpers.h"
#include "MM8EventSkillDoorTestHelpers.h"
#include "MM8GrayFaceOwnerTestHelpers.h"
#include "MM8OreTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Engine/AssetsManager.h"
#include "Engine/Evt/EvtInstruction.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/MM8/MM8Currency.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Tables/DecorationTable.h"
#include "Engine/Timer.h"

#include "Utility/ScopeGuard.h"

// Declared original-dialect sources run through genuine native face input in one initialized game.
// Geometry, cogs, lights, doors and definitions are selected from the original loaded temple. Inventory,
// bounty totals and source programmes are explicit prerequisites, never native quest/acquisition credit.
// Native handlers and existing complete rule units own the expectations. No renderer or heard-media claim.
namespace special_opcode_test {

using Door = std::tuple<uint32_t, uint32_t, DoorState, Duration>;
using Face = std::tuple<int, GraphicsImage *, int, bool>;
using Decoration = std::tuple<uint16_t, DecorationId, uint16_t>;
struct World {
    std::vector<int16_t> lights;
    std::vector<Door> doors;
    std::vector<Face> faces;
    std::vector<Decoration> decorations;
    bool operator==(const World &) const = default;
};

World world() {
    World result;
    for (const auto &light : pIndoor->lights)
        result.lights.push_back(light.uAtributes);
    for (const auto &door : pIndoor->doors)
        result.doors.emplace_back(door.doorId, std::to_underlying(door.attributes), door.state, door.timeSinceTriggered);
    for (const auto &face : pIndoor->faces)
        result.faces.emplace_back(face.cogNumber, face.texture, face.animationId, face.IsAnimated());
    for (const auto &decoration : pLevelDecorations)
        result.decorations.emplace_back(decoration.uCog, decoration.uDecorationDescID, std::to_underlying(decoration.uFlags));
    return result;
}

void append32(std::string *bytes, uint32_t value) {
    for (int shift : {0, 8, 16, 24})
        bytes->push_back(static_cast<char>(value >> shift));
}

std::string dword(uint32_t value) {
    std::string result;
    append32(&result, value);
    return result;
}

std::string one(event_fix_test::Host host, EvtOpcode opcode, std::string payload) {
    return event_fix_test::record(host.event, 0, opcode, std::move(payload)) + event_fix_test::record(host.event, 1, EVENT_Exit);
}

void click(EngineController &game, event_fix_test::Host host, uint64_t *revisionBeforeDispatch = nullptr) {
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_TRUE(pParty->hasActiveCharacter());
    ASSERT_TRUE(pParty->activeCharacter().CanAct());
    game.pointMouseAtFace(host.face);
    ASSERT_EQ(engine->PickMouseForTargeting().pid, Pid::face(host.face));
    if (revisionBeforeDispatch)
        *revisionBeforeDispatch = mm8EventExecutionRevision(); // Mouse placement advances two ordinary frames.
    // Queued face dispatch precedes this guard. It suppresses only later same-frame AI/physics.
    engineFlags |= ENGINE_SKIP_NEXT_WORLD_UPDATE;
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

struct TextureSource {
    int cog;
    std::string first;
    std::string second;
};

TextureSource originalTexturePair() {
    std::map<int, std::vector<std::string>> names;
    for (const auto &trigger : engine->_localEventMap.enumerateTriggers(EVENT_SetTexture)) {
        const auto &ir = engine->_localEventMap.instruction(trigger.eventId, trigger.eventStep);
        auto &bank = names[ir.data.sprite_texture_descr.cog];
        if (!ir.str.empty() && !std::ranges::contains(bank, ir.str))
            bank.push_back(ir.str);
    }
    for (const auto &[cog, bank] : names) {
        if (cog <= 0 || bank.size() < 2)
            continue;
        const bool populated = std::ranges::any_of(pIndoor->faces, [cog](const BLVFace &face) { return face.cogNumber == cog; });
        const bool animated = std::ranges::any_of(pIndoor->faces, [cog](const BLVFace &face) {
            return face.cogNumber == cog && face.IsAnimated();
        });
        if (populated && !animated)
            return {cog, bank[0], bank[1]};
    }
    throw Exception("Original temple has no positive cog with two authored texture alternatives");
}

std::string texturePayload(int cog, const std::string &name) {
    return dword(cog) + name + '\0';
}

std::string spritePayload(int cog, bool show, const std::string &name) {
    return dword(cog) + static_cast<char>(show) + name + '\0';
}

std::string rangePayload(int minimum, int maximum, int count) {
    return std::string{static_cast<char>(minimum), static_cast<char>(minimum >> 8),
        static_cast<char>(maximum), static_cast<char>(maximum >> 8), static_cast<char>(count), static_cast<char>(count >> 8)};
}

std::string bountyProgram(event_fix_test::Host host, uint32_t minimum, uint32_t maximum) {
    // The original global578 source uses inclusive unsigned ranges. Map byte74 is only a declared branch witness.
    return event_fix_test::record(host.event, 0, EVENT_IsTotalBountyHuntingAwardInRange, dword(minimum) + dword(maximum) + char(3)) +
        mm8_owner_test::variable(host.event, 1, EVENT_Set, 0xC7, 1) + event_fix_test::record(host.event, 2, EVENT_Exit) +
        mm8_owner_test::variable(host.event, 3, EVENT_Set, 0xC7, 2) + event_fix_test::record(host.event, 4, EVENT_Exit);
}

} // namespace special_opcode_test

GAME_TEST(MM8SpecialOpcodeConsumers, DeclaredNativeProgramsReachDistinctWorldItemAndBranchConsumersThroughActualFaceInputFromOneGame) {
    namespace s = special_opcode_test;
    const bool oldActors = engine->config->debug.NoActors.value();
    const bool oldDamage = engine->config->debug.NoDamage.value();
    const bool oldPaused = gameTimer->isPaused();
    MM_AT_SCOPE_EXIT(engine->config->debug.NoActors.setValue(oldActors);
        engine->config->debug.NoDamage.setValue(oldDamage); gameTimer->setPaused(oldPaused);
        engineFlags &= ~ENGINE_SKIP_NEXT_WORLD_UPDATE);
    ASSERT_NO_FATAL_FAILURE(mm8_owner_test::create(game));
    engine->config->debug.NoDamage.setValue(true);
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 501, pMapTable->GetMapInfo("d05.blv")));
    ASSERT_NO_FATAL_FAILURE(mm8_owner_test::quiesceOriginalActors(game));
    engine->config->debug.NoActors.setValue(true);
    const auto host = event_fix_test::findHost(game);
    const auto textures = s::originalTexturePair();
    const int movingDoor = event_fix_test::doorIndex(host.face);
    const int stopId = pIndoor->doors[movingDoor].doorId;
    const auto firstDoor = std::ranges::find(pIndoor->doors, stopId, &BLVDoor::doorId);
    ASSERT_NE(firstDoor, pIndoor->doors.end());
    const size_t firstDoorIndex = firstDoor - pIndoor->doors.begin();
    ASSERT_EQ(firstDoorIndex, movingDoor); // Duplicate-ID first-match boundaries are already covered by the native rule unit.
    ASSERT_FALSE(pIndoor->lights.empty());
    const int group = pIndoor->lights.front().group;
    ASSERT_GE(group, 0);
    ASSERT_FALSE(pLevelDecorations.empty());
    // Cog zero is a legitimate native decoration cog too. The native sprite handler has no texture-style zero guard.
    const int decorationCog = pLevelDecorations.front().uCog;
    // The original "on" token has no matching decoration definition. Native lookup returns zero on a miss,
    // and SetSprite stores that zero rather than preserving the old descriptor. Also exercise a real replacement.
    const DecorationId nativeOn = pDecorationTable->decorationId("on");
    ASSERT_EQ(nativeOn, DECORATION_NULL);
    const auto namedDecoration = std::ranges::find_if(pLevelDecorations, [](const LevelDecoration &decoration) {
        return decoration.uDecorationDescID != DECORATION_NULL;
    });
    ASSERT_NE(namedDecoration, pLevelDecorations.end());
    const DecorationId restoredDescriptor = namedDecoration->uDecorationDescID;
    const std::string restoredName = pDecorationTable->decorations[std::to_underlying(restoredDescriptor)].internalName;
    ASSERT_FALSE(restoredName.empty());
    ASSERT_EQ(pDecorationTable->decorationId(restoredName), restoredDescriptor);
    gameTimer->setPaused(true);

    auto worlds = tapes.custom(s::world);
    auto items = tapes.custom([] { return ore_test::ownedItems(*pParty); });
    auto held = tapes.custom([] { return ore_test::nativeItem(pParty->pPickedItem); });
    auto purse = tapes.goldWord();
    auto account = tapes.bankGoldWord();
    auto quests = tapes.custom([] { return pParty->_questBits; });
    auto sounds = tapes.sounds();
    auto speeches = tapes.speeches(); // One observer of each function for this entire initialized matrix.
    int inputs = 0;
    uint64_t preparationExecutions = 0;

    auto worldInput = [&](const std::string &source, const s::World &expected) {
        SCOPED_TRACE(fmt::format("declared face input {}", inputs));
        mm8_owner_test::LocalProgram program(game, source);
        const auto oldItems = ore_test::ownedItems(*pParty);
        const auto oldHeld = ore_test::nativeItem(pParty->pPickedItem);
        const auto oldGold = pParty->GetGold();
        const auto oldBank = pParty->GetBankGold();
        const auto oldQuests = pParty->_questBits;
        const auto beforePreparation = mm8EventExecutionRevision();
        uint64_t revision = 0;
        test.startTaping();
        game.tick();
        ASSERT_NO_FATAL_FAILURE(s::click(game, host, &revision));
        test.stopTaping();
        ASSERT_GE(revision, beforePreparation);
        preparationExecutions += revision - beforePreparation;
        ASSERT_GT(worlds.size(), 0u);
        EXPECT_EQ(worlds.back(), expected);
        EXPECT_EQ(items.back(), oldItems);
        EXPECT_EQ(held.back(), oldHeld);
        EXPECT_EQ(purse.back(), oldGold);
        EXPECT_EQ(account.back(), oldBank);
        EXPECT_EQ(quests.back(), oldQuests);
        EXPECT_EQ(mm8EventExecutionRevision(), revision + 1) << "input " << inputs;
        ++inputs;
    };

    // Native446CDF visits every matching light, changes only bit8, and rejects negative groups.
    for (bool enable : {false, true}) {
        s::World expected = s::world();
        for (size_t i = 0; i < expected.lights.size(); ++i)
            if (pIndoor->lights[i].group == group)
                expected.lights[i] = enable ? expected.lights[i] & ~8 : expected.lights[i] | 8;
        ASSERT_NO_FATAL_FAILURE(worldInput(s::one(host, EVENT_ToggleIndoorLight, s::dword(group) + char(enable)), expected));
    }
    ASSERT_NO_FATAL_FAILURE(worldInput(s::one(host, EVENT_ToggleIndoorLight, s::dword(UINT32_MAX) + char(0)), s::world()));

    // Native4469B1 applies one authored texture to every face of its cog. Other physical faces remain unchanged.
    for (const auto &name : {textures.first, textures.second}) {
        s::World expected = s::world();
        GraphicsImage *replacement = assets->getBitmap(name);
        ASSERT_NE(replacement, nullptr);
        int matches = 0;
        for (size_t i = 0; i < pIndoor->faces.size(); ++i) {
            if (pIndoor->faces[i].cogNumber != textures.cog)
                continue;
            ASSERT_FALSE(pIndoor->faces[i].IsAnimated()); // These selected authored alternatives use the static native branch.
            std::get<1>(expected.faces[i]) = replacement;
            ++matches;
        }
        ASSERT_GT(matches, 0);
        ASSERT_NO_FATAL_FAILURE(worldInput(s::one(host, EVENT_SetTexture, s::texturePayload(textures.cog, name)), expected));
    }

    // Start a native door through input, then let one ordinary physics frame demonstrate actual movement.
    const DoorState initial = pIndoor->doors[movingDoor].state;
    ASSERT_TRUE(initial == DOOR_OPEN || initial == DOOR_CLOSED);
    {
        mm8_owner_test::LocalProgram program(game, event_fix_test::doorScript(host, stopId,
            initial == DOOR_CLOSED ? DOOR_ACTION_OPEN : DOOR_ACTION_CLOSE));
        ASSERT_NO_FATAL_FAILURE(s::click(game, host));
        ++inputs;
    }
    ASSERT_TRUE(pIndoor->doors[movingDoor].state == DOOR_OPENING || pIndoor->doors[movingDoor].state == DOOR_CLOSING);
    auto doorTimes = tapes.custom([movingDoor] { return pIndoor->doors[movingDoor].timeSinceTriggered; });
    gameTimer->setPaused(false);
    test.startTaping();
    game.tick(2);
    test.stopTaping();
    gameTimer->setPaused(true);
    ASSERT_GE(doorTimes.size(), 2);
    EXPECT_GT(doorTimes.back(), doorTimes.front());
    s::World stopped = s::world();
    std::get<1>(stopped.doors[firstDoorIndex]) |= std::to_underlying(DOOR_PAUSED);
    ASSERT_NO_FATAL_FAILURE(worldInput(s::one(host, EVENT_StopAnimation, s::dword(stopId + 256)), stopped));
    gameTimer->setPaused(false);
    test.startTaping();
    game.tick(3);
    test.stopTaping();
    gameTimer->setPaused(true);
    EXPECT_EQ(worlds.back(), stopped); // Paused native motion holds its real intermediate position/time.

    // Original RemoveItems ranges are reagents/potions. No equipment path is needed for the selected corpus.
    auto &hero = pParty->pCharacters[0];
    hero.inventory.clear(); // Declared acquisition fixture, outside measured source execution.
    for (int native : {201, 202, 203}) {
        Item item;
        mm8::setItemIdIntoNull(&item, static_cast<ItemId>(native));
        ASSERT_TRUE(hero.inventory.tryAdd(item));
    }
    const auto firstBag = *hero.inventory.entries().begin();
    ASSERT_EQ(firstBag->itemId, static_cast<ItemId>(201));
    Item cursor;
    mm8::setItemIdIntoNull(&cursor, static_cast<ItemId>(200));
    pParty->setHoldingItem(cursor);
    auto expectedItems = ore_test::ownedItems(*pParty);
    ASSERT_EQ(expectedItems[0].size(), 3);
    expectedItems[0].erase(expectedItems[0].begin()); // Native count2 consumes the cursor first, then first backpack owner.
    {
        mm8_owner_test::LocalProgram program(game, s::one(host, EVENT_RemoveItems, s::rangePayload(200, 204, 2)));
        const auto revision = mm8EventExecutionRevision();
        test.startTaping();
        game.tick();
        ASSERT_NO_FATAL_FAILURE(s::click(game, host));
        test.stopTaping();
        EXPECT_EQ(items.back(), expectedItems);
        EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        EXPECT_EQ(mm8EventExecutionRevision(), revision + 1);
        ++inputs;
    }

    // The only authored bounty opcode has inclusive unsigned bounds. Observe both endpoints and adjacent refusals.
    auto markers = tapes.custom([] { return engine->_persistentVariables.mapVars[74]; });
    const uint8_t oldMarker = engine->_persistentVariables.mapVars[74];
    const int oldBounties = pParty->uNumBountiesCollected;
    MM_AT_SCOPE_EXIT(engine->_persistentVariables.mapVars[74] = oldMarker; pParty->uNumBountiesCollected = oldBounties);
    for (const auto [total, marker] : std::array<std::pair<uint32_t, uint8_t>, 5>{{
            {9999, 1}, {10000, 2}, {29999, 2}, {30000, 1}, {UINT32_MAX, 1}}}) {
        SCOPED_TRACE(total);
        pParty->uNumBountiesCollected = mm8::currencyStorage(total); // Declared retained counter prerequisite.
        engine->_persistentVariables.mapVars[74] = 0;
        mm8_owner_test::LocalProgram program(game, s::bountyProgram(host, 10000, 29999));
        test.startTaping();
        game.tick();
        ASSERT_EQ(markers.back(), 0);
        ASSERT_NO_FATAL_FAILURE(s::click(game, host));
        test.stopTaping();
        EXPECT_EQ(markers.back(), marker);
        EXPECT_EQ(mm8::currencyBits(pParty->uNumBountiesCollected), total);
        EXPECT_EQ(items.back(), expectedItems);
        ++inputs;
    }

    // Functional source requests are observable in headless mode. Audio output and rendered reactions stay unclaimed.
    {
        const auto soundCount = sounds.flatten().size();
        const auto speechCount = speeches.flatten().size();
        std::string payload = s::dword(475) + s::dword(-14194) + s::dword(-3197); // Original d10 source fields.
        const auto source = event_fix_test::record(host.event, 0, EVENT_PlaySound, payload) +
            event_fix_test::record(host.event, 1, EVENT_CharacterAnimation, std::string{char(7), char(18)}) +
            event_fix_test::record(host.event, 2, EVENT_Exit);
        ASSERT_NO_FATAL_FAILURE(worldInput(source, s::world()));
        EXPECT_EQ(sounds.flatten().size(), soundCount + 1);
        EXPECT_EQ(sounds.flatten().back(), static_cast<SoundId>(475));
        EXPECT_EQ(speeches.flatten().size(), speechCount + 1);
        EXPECT_EQ(speeches.flatten().back(), static_cast<SpeechId>(18));
    }

    // Native446C17 visits every matching decoration cog, including zero. "0" preserves its descriptor.
    // Apply the missing authored token and then a canonical descriptor after all movement checks.
    for (const auto &[show, name] : std::array<std::pair<bool, std::string>, 3>{{{false, "0"}, {true, "on"}, {true, restoredName}}}) {
        s::World expected = s::world();
        int matches = 0;
        for (size_t i = 0; i < pLevelDecorations.size(); ++i) {
            if (pLevelDecorations[i].uCog != decorationCog)
                continue;
            auto &entry = expected.decorations[i];
            std::get<2>(entry) = show ? std::get<2>(entry) & ~0x20 : std::get<2>(entry) | 0x20;
            if (name != "0")
                std::get<1>(entry) = name == "on" ? nativeOn : restoredDescriptor;
            ++matches;
        }
        ASSERT_GT(matches, 0);
        ASSERT_NO_FATAL_FAILURE(worldInput(s::one(host, EVENT_SetSprite, s::spritePayload(decorationCog, show, name)), expected));
    }
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_declared_face_inputs", inputs);
    testing::Test::RecordProperty("preparation_event_executions", preparationExecutions);
    testing::Test::RecordProperty("distinct_special_opcode_handlers", 8);
    testing::Test::RecordProperty("new_file_phases", 0);
}

GAME_TEST(MM8SpecialOpcodeConsumers, DISABLED_CaptureTempleEventHost) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *path = std::getenv("MM8_SYSTEMS_CAPTURE_PATH");
    ASSERT_TRUE(isOffscreenCapturePath(path));
    const bool damage = engine->config->debug.NoDamage.value();
    MM_AT_SCOPE_EXIT(engine->config->debug.NoDamage.setValue(damage));
    ASSERT_NO_FATAL_FAILURE(mm8_owner_test::create(game));
    engine->config->debug.NoDamage.setValue(true);
    ASSERT_NO_FATAL_FAILURE(travelToNativeMap(game, 501, pMapTable->GetMapInfo("d05.blv")));
    ASSERT_NO_FATAL_FAILURE(mm8_owner_test::quiesceOriginalActors(game));
    const Vec3f arrival = pParty->pos;
    const int arrivalYaw = pParty->_viewYaw;
    const auto host = event_fix_test::findHost(game);
    ASSERT_FALSE(pIndoor->lights.empty());
    const int group = pIndoor->lights.front().group;
    mm8_owner_test::LocalProgram program(game, special_opcode_test::one(host, EVENT_ToggleIndoorLight,
        special_opcode_test::dword(group) + char(1)));
    ASSERT_NO_FATAL_FAILURE(special_opcode_test::click(game, host));
    for (const auto &light : pIndoor->lights)
        if (light.group == group)
            ASSERT_EQ(light.uAtributes & 8, 0);
    game.teleportTo(engine->_currentLoadedMapId, arrival, arrivalYaw * 360.0f / 2048);
    // Presentation-only fixture for the representative capture, not spell-acquisition credit.
    pParty->pPartyBuffs[PARTY_BUFF_TORCHLIGHT].Apply(pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_EXPERT, 3, 0, -1);
    game.tick(2);
    ASSERT_EQ(pMovie_Track, nullptr);
    const RgbaImage frame = drawOffscreenGameFrame(game, true);
    int visibleWorldPixels = 0;
    for (int y = 40; y < 340; ++y)
        for (int x = 20; x < 450; ++x) {
            const Color pixel = frame[y][x];
            visibleWorldPixels += pixel.r > 16 || pixel.g > 16 || pixel.b > 16;
        }
    ASSERT_GT(visibleWorldPixels, 1000); // A black world viewport is not a useful progress capture.
    writeOffscreenCapture(path, frame);
    testing::Test::RecordProperty("initialized_games", 1);
}
