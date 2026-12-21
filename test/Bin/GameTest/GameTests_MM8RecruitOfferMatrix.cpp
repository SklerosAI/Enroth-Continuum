#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <numbers>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ClassPackTestHelpers.h"
#include "MM8FinalQuestTestHelpers.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Objects/NPC.h"
#include "Engine/Party.h"
#include "Engine/Snapshots/MM8CharacterBeacons.h"
#include "Engine/Snapshots/MM8CharacterBuffs.h"
#include "Engine/Snapshots/MM8CharacterResistances.h"
#include "Engine/Snapshots/MM8CharacterSnapshot.h"
#include "Engine/Snapshots/MM8CharacterUsage.h"
#include "Engine/Snapshots/MM8InventorySnapshot.h"
#include "Engine/Snapshots/MM8ItemSnapshot.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIDialogue.h"
#include "GUI/UI/UIHouses.h"

#include "Utility/Exception.h"
#include "Utility/ScopeGuard.h"

struct NativeOfferSource {
    int roster;
    int npc;
    std::string_view map;
    int house;
    int gate;
    int quest;
};

// Original NPC/EVT/door joins, not unused table clones with an unplaced600..649 topic.
static constexpr std::array<NativeOfferSource, 21> sources = {{
    {5, 454, "out02.odm", 257, 0, 0}, {6, 455, "out03.odm", 309, 0, 0},
    {15, 464, "out06.odm", 364, 0, 0}, {16, 465, "d48.blv", 483, 0, 0},
    {33, 482, "out06.odm", 367, 0, 0},
    {17, 466, "out06.odm", 383, 688, 19}, {18, 467, "out07.odm", 482, 689, 20},
    {19, 468, "out05.odm", 480, 690, 21}, {20, 469, "out04.odm", 479, 691, 34},
    {21, 470, "d24.blv", 408, 692, 34}, {22, 471, "out03.odm", 312, 693, 34},
    {23, 472, "out06.odm", 368, 694, 34}, {24, 473, "d49.blv", 484, 695, 34},
    {27, 476, "out05.odm", 481, 696, 38}, {28, 477, "out02.odm", 478, 697, 38},
    {29, 478, "d24.blv", 412, 698, 38}, {31, 480, "out06.odm", 376, 699, 38},
    {32, 481, "d47.blv", 485, 700, 38},
    {9, 458, "out02.odm", 279, 706, 59}, {10, 459, "out02.odm", 261, 707, 59},
    {14, 463, "out03.odm", 310, 708, 59},
}};

static std::array<int, 6> topics(const NPCData &npc) {
    return {static_cast<int>(npc.dialogue_1_evt_id), static_cast<int>(npc.dialogue_2_evt_id), static_cast<int>(npc.dialogue_3_evt_id),
        static_cast<int>(npc.dialogue_4_evt_id), static_cast<int>(npc.dialogue_5_evt_id), static_cast<int>(npc.dialogue_6_evt_id)};
}

static std::vector<std::array<int, 9>> npcOwners() {
    std::vector<std::array<int, 9>> result;
    for (int id = 1; id <= 550; ++id) {
        const auto &npc = pNPCStats->pNPCData[id];
        const auto events = topics(npc);
        result.push_back({std::to_underlying(npc.house), static_cast<bool>(npc.flags & NPC_HIRED), npc.greetingIndex,
            events[0], events[1], events[2], events[3], events[4], events[5]});
    }
    return result;
}

static std::vector<int> quests() {
    std::vector<int> result;
    for (int id = 1; id <= 512; ++id)
        result.push_back(pParty->_questBits[static_cast<QuestBit>(id)]);
    return result;
}

static std::vector<size_t> occupied() {
    std::vector<size_t> result;
    for (size_t slot = 0; slot < pParty->pCharacters.size(); ++slot)
        result.push_back(pParty->pCharacters.rosterIdAt(slot));
    return result;
}

static std::string itemBytes(const Item &item) {
    const auto raw = captureMM8WorldItem(item, engine->_mm8SessionResources->view().inventory);
    return std::string(reinterpret_cast<const char *>(raw.bytes().data()), raw.bytes().size());
}

static std::vector<std::string> retainedOwners(const MM8PartyRecord &backing, const Character *expectedHero = nullptr) {
    const auto &resources = engine->_mm8SessionResources->view();
    std::vector<std::string> result;
    for (size_t roster = 0; roster < 50; ++roster) {
        const auto &body = roster == 0 && expectedHero ? *expectedHero : pParty->pCharacters.rosterAt(roster);
        const auto &binding = pParty->pCharacters.mm8BindingForRoster(roster);
        auto record = backing.character(roster);
        captureMM8CharacterProgression(body, record, &record);
        captureMM8CharacterFlags(body, record, &record);
        captureMM8CharacterAttributes(body, record, &record);
        captureMM8CharacterConditions(body, record, &record);
        captureMM8CharacterAppearance(body, record, resources.portraits, &record);
        captureMM8CharacterRecovery(body, record, &record);
        captureMM8CharacterResistances(body, record, &record);
        replaceMM8CharacterBuffs(captureMM8CharacterBuffs(body), &record);
        replaceMM8CharacterUsage(captureMM8CharacterUsage(body), &record);
        MM8BeaconPreviews previews;
        previews.policy = MM8BeaconPreviewPolicy::REQUIRE_LIVE;
        previews.characterIdentity = binding.instanceId;
        for (int slot = 0; slot < 5; ++slot)
            if (body.vBeacons[slot])
                previews.images[slot] = body.vBeacons[slot]->image;
        captureMM8CharacterBeacons(body, record, resources.beacons, previews, &record);
        captureMM8Inventory(body.inventory, record, resources.inventory, &record);
        // Presentation animation has its own dialogue witness and is not a retained-body owner.
        std::string value = fmt::format("{}:{}:{}:{}:{}:", binding.instanceId, binding.definitionId,
            binding.definitionVersion, binding.rosterIndex, pParty->pCharacters.mm8FirstHirePaid(roster));
        value.append(reinterpret_cast<const char *>(record.bytes().data()), record.bytes().size());
        result.push_back(std::move(value));
    }
    return result;
}

struct OfferTapes {
    TestTape<std::vector<std::string>> bodies;
    TestTape<std::vector<size_t>> order;
    TestTape<std::vector<int>> quest;
    TestTape<std::vector<std::array<int, 9>>> npc;
    TestTape<uint32_t> gold;
    TestTape<std::string> held;

    OfferTapes(CommonTapeRecorder &tapes, const MM8PartyRecord &backing)
        : bodies(tapes.custom([backing] { return retainedOwners(backing); })), order(tapes.custom(occupied)),
          quest(tapes.custom(quests)), npc(tapes.custom(npcOwners)), gold(tapes.goldWord()),
          held(tapes.custom([] { return itemBytes(pParty->pPickedItem); })) {}

    std::array<size_t, 6> mark() const {
        return {bodies.size() - 1, order.size() - 1, quest.size() - 1, npc.size() - 1, gold.size() - 1, held.size() - 1};
    }
};

template<class T>
static void expectConstant(const TestTape<T> &observed, size_t first) {
    for (size_t i = first; i < observed.size(); ++i)
        EXPECT_EQ(observed[i], observed[first]) << "observed transition " << i - first;
}

template<class T>
static void expectChange(const TestTape<T> &observed, size_t first, const T &expected) {
    const std::vector<T> actual(observed.begin() + first, observed.end());
    const std::vector<T> wanted = observed[first] == expected ? std::vector<T>{expected} : std::vector<T>{observed[first], expected};
    EXPECT_EQ(actual, wanted);
}

static void expectConserved(const OfferTapes &observed, const std::array<size_t, 6> &first) {
    expectConstant(observed.bodies, first[0]);
    expectConstant(observed.order, first[1]);
    expectConstant(observed.quest, first[2]);
    expectConstant(observed.npc, first[3]);
    expectConstant(observed.gold, first[4]);
    expectConstant(observed.held, first[5]);
}

static void ready(EngineController &game) {
    game.goToGame();
    for (int frame = 0; frame < 1000 && pParty->pCharacters[0].timeToRecovery > 0_ticks; ++frame)
        game.tick();
    ASSERT_EQ(pParty->pCharacters[0].timeToRecovery, 0_ticks);
    if (!pParty->hasActiveCharacter() || pParty->activeCharacterIndex() != 0) {
        game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
        game.tick();
    }
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_EQ(pParty->activeCharacterIndex(), 0);
}

static void activateOriginalFace(EngineController &game, const std::function<bool(const EvtInstruction &)> &matches,
                                 const std::function<bool()> &reached, std::string_view source, int requiredEvent = 0) {
    const bool indoor = uCurrentlyLoadedLevelType == LEVEL_INDOOR;
    const auto &faces = indoor ? pIndoor->faces : pOutdoor->faces;
    int candidates = 0;
    int outside = 0;
    int lastFace = -1;
    float lastFloor = 0;
    for (size_t id = 0; id < faces.size(); ++id) {
        const BLVFace face = faces[id];
        if (requiredEvent && face.eventId != requiredEvent)
            continue;
        if (!face.Clickable() || (face.attributes & FACE_EVENT_IS_HINT) || face.facePlane.normal.xy().length() < 0.5f ||
            !engine->_localEventMap.isInteractive(face.eventId) ||
            !std::ranges::any_of(engine->_localEventMap.function(face.eventId), matches))
            continue;
        ++candidates;
        lastFace = id;
        const auto center = face.boundingBox.center();
        float floor = face.boundingBox.z1;
        if (indoor) {
            floor = center.z;
            for (int vertex : face.vertexIds)
                floor = std::min(floor, pIndoor->vertices[vertex].z); // Bounds include a below-floor margin.
        }
        lastFloor = floor;
        const auto normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
        for (int side : {1, -1}) {
            Vec3f stand(center.x + side * normal.x * 180, center.y + side * normal.y * 180, floor + 1);
            if (indoor) {
                int sector = 0;
                int floorFace = -1;
                const float supportedFloor = GetIndoorFloorZ(stand + Vec3f(0, 0, pParty->radius), &sector, &floorFace);
                if (!sector || floorFace < 0 || supportedFloor <= -29000) {
                    ++outside;
                    continue;
                }
                stand.z = supportedFloor + 1; // A native wall bottom can be above its actual standing floor.
            }
            const Vec2f delta = center.xy() - stand.xy();
            const int yaw = std::lround(std::atan2(delta.y, delta.x) * 180 / std::numbers::pi);
            const int aim = std::clamp<int>(std::lround(std::atan2(center.z - stand.z - pParty->eyeLevel, delta.length()) *
                180 / std::numbers::pi), -40, 40);
            for (int pitch : {aim, 0, -20, 20}) {
                if (indoor)
                    pParty->velocity = Vec3f();
                game.teleportTo(engine->_currentLoadedMapId, stand, yaw, pitch);
                if (indoor)
                    pParty->velocity = Vec3f();
                game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
                game.tick();
                if (reached())
                    return;
                game.goToGame();
                try {
                    game.pointMouseAtFace(id);
                    game.pressAndReleaseButton(BUTTON_LEFT);
                    game.tick();
                } catch (const Exception &) {
                    // Bounded alternative side/pitch, preserving the original face and event.
                }
                if (reached())
                    return;
                game.goToGame();
            }
        }
    }
    throw Exception("Original recruit source {} has no reachable face on map{}: candidates{} outside{} lastFace{} floor{}",
        source, std::to_underlying(engine->_currentLoadedMapId), candidates, outside, lastFace, lastFloor);
}

static Vec3f initialPosition(std::string_view map) {
    // Original MoveToMap arrivals, independently checked against the selected sector/floor geometry.
    if (map == "d24.blv") return {1, -100, -85};
    if (map == "d20.blv") return {-900, -127, 1};
    if (map == "d19.blv") return {0, 64, 1};
    if (map == "d47.blv") return {1328, -1576, 4};
    if (map == "d48.blv") return {2116, 9631, 1};
    if (map == "d49.blv") return {9690, 1334, 1176};
    return {0, 0, 1000};
}

static void enterHouse(EngineController &game, std::string_view map, int houseId, int npcId, bool absent = false) {
    ready(game);
    const auto mapId = pMapTable->GetMapInfo(map);
    game.teleportTo(mapId, initialPosition(map), 0);
    game.goToGame();
    const auto house = static_cast<HouseId>(houseId);
    ASSERT_EQ(pNPCStats->pNPCData[npcId].house, house);
    const int sourceEvent = map == "d19.blv" ? (npcId == 11 ? 203 : npcId == 9 ? 201 : 0) : 0;
    if (sourceEvent == 203)
        engine->_persistentVariables.mapVars[29] = 0; // Declared canary for native variable154, map-bank base125.
    activateOriginalFace(game, [house](const EvtInstruction &instruction) {
        return instruction.opcode == EVENT_SpeakInHouse && instruction.data.house_id == house;
    }, [house] {
        return current_screen_type == SCREEN_HOUSE && window_SpeakInHouse && window_SpeakInHouse->houseId() == house;
    }, fmt::format("{} house{} NPC{}", map, houseId, npcId), sourceEvent);
    if (sourceEvent == 203 && !pParty->_questBits[static_cast<QuestBit>(26)])
        ASSERT_EQ(engine->_persistentVariables.mapVars[29], 5); // Require the original door prelude before offer assertions.
    const auto resident = std::ranges::find(houseNpcs, &pNPCStats->pNPCData[npcId], &HouseNpcDesc::npc);
    if (absent) {
        ASSERT_EQ(resident, houseNpcs.end());
        return;
    }
    ASSERT_NE(resident, houseNpcs.end());
    if (currentHouseNpc == -1) {
        game.pressGuiButton(fmt::format("House_Npc{}", resident - houseNpcs.begin()));
        game.tick();
    }
    ASSERT_EQ(houseNpcs[currentHouseNpc].npc, &pNPCStats->pNPCData[npcId]);
}

static void enterPrisoner(EngineController &game) {
    ready(game);
    game.teleportTo(pMapTable->GetMapInfo("d20.blv"), initialPosition("d20.blv"), 0);
    game.goToGame();
    activateOriginalFace(game, [](const EvtInstruction &instruction) {
        return instruction.opcode == EVENT_SpeakNPC && instruction.data.npc_descr.npc_id == 295;
    }, [] { return current_screen_type == SCREEN_NPC_DIALOGUE && speakingNpcId == 295; }, "d20.blv originalNPC295");
}

static void pressTopic(EngineController &game, DialogueId topic) {
    ASSERT_NE(pDialogueWindow, nullptr);
    const auto button = std::ranges::find_if(pDialogueWindow->vButtons, [topic](const GUIButton *candidate) {
        return (candidate->msg == UIMSG_SelectNPCDialogueOption || candidate->msg == UIMSG_SelectHouseNPCDialogueOption) &&
            candidate->msg_param == std::to_underlying(topic);
    });
    ASSERT_NE(button, pDialogueWindow->vButtons.end()) << std::to_underlying(topic);
    const std::string id = (*button)->id;
    game.pressGuiButton(id);
    game.tick();
}

static void chooseEvent(EngineController &game, int npcId, int event) {
    const auto events = topics(pNPCStats->pNPCData[npcId]);
    const auto source = std::ranges::find(events, event);
    ASSERT_NE(source, events.end()) << "original NPC " << npcId << " event " << event;
    pressTopic(game, static_cast<DialogueId>(std::to_underlying(DIALOGUE_SCRIPTED_LINE_1) + source - events.begin()));
}

static void declineOffer(EngineController &game, OfferTapes &observed, int npc, int roster) {
    game.tick();
    const auto first = observed.mark();
    ASSERT_FALSE(pNPCStats->pNPCData[npc].Hired());
    ASSERT_FALSE(pParty->_questBits[static_cast<QuestBit>(400 + roster)]);
    chooseEvent(game, npc, 600 + roster);
    EXPECT_EQ(current_npc_text, pNPCTopics[197 + 2 * roster].pText);
    ASSERT_NE(pDialogueWindow, nullptr);
    for (DialogueId option : {DIALOGUE_MM8_RECRUIT_JOIN, DIALOGUE_MM8_RECRUIT_DECLINE})
        ASSERT_TRUE(std::ranges::any_of(pDialogueWindow->vButtons, [option](const GUIButton *button) {
            return button->msg_param == std::to_underlying(option);
        }));
    expectConserved(observed, first);
    auto expectedQuest = observed.quest.back();
    expectedQuest[399 + roster] = 1;
    auto expectedNpc = observed.npc.back();
    expectedNpc[npc - 1][1] = 1;
    pressTopic(game, DIALOGUE_MM8_RECRUIT_DECLINE);
    expectConstant(observed.bodies, first[0]);
    expectConstant(observed.order, first[1]);
    expectChange(observed.quest, first[2], expectedQuest);
    expectChange(observed.npc, first[3], expectedNpc);
    expectConstant(observed.gold, first[4]);
    expectConstant(observed.held, first[5]);
    EXPECT_EQ(occupied(), std::vector<size_t>{0});
    EXPECT_TRUE(pNPCStats->pNPCData[npc].Hired());
    EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(400 + roster)]);
    if (current_screen_type == SCREEN_HOUSE)
        EXPECT_EQ(std::ranges::find(houseNpcs, &pNPCStats->pNPCData[npc], &HouseNpcDesc::npc), houseNpcs.end());
}

static void exerciseSimpleSource(EngineController &game, OfferTapes &observed, const NativeOfferSource &source) {
    SCOPED_TRACE(fmt::format("native roster{} NPC{} house{}", source.roster, source.npc, source.house));
    if (source.quest)
        pParty->_questBits.reset(static_cast<QuestBit>(source.quest)); // Declared original quest boundary.
    if (source.map == "d24.blv")
        pParty->_questBits.set(static_cast<QuestBit>(23)); // Original intact-house admission prerequisite.
    enterHouse(game, source.map, source.house, source.npc);
    if (source.gate) {
        game.tick();
        const auto before = observed.mark();
        ASSERT_EQ(pNPCStats->pNPCData[source.npc].dialogue_1_evt_id, source.gate);
        chooseEvent(game, source.npc, source.gate);
        expectConserved(observed, before);
        ASSERT_EQ(pNPCStats->pNPCData[source.npc].dialogue_1_evt_id, source.gate);
        pParty->_questBits.set(static_cast<QuestBit>(source.quest)); // Same actual NPC with the prerequisite supplied.
        game.tick();
        const auto positive = observed.mark();
        auto expectedNpc = observed.npc.back();
        expectedNpc[source.npc - 1][3] = 600 + source.roster;
        chooseEvent(game, source.npc, source.gate);
        expectConstant(observed.bodies, positive[0]);
        expectConstant(observed.order, positive[1]);
        expectConstant(observed.quest, positive[2]);
        expectChange(observed.npc, positive[3], expectedNpc);
        expectConstant(observed.gold, positive[4]);
        expectConstant(observed.held, positive[5]);
    }
    declineOffer(game, observed, source.npc, source.roster);
    game.goToGame();
}


static void expectPublication(const OfferTapes &observed, const std::array<size_t, 6> &first,
                              const std::vector<std::array<int, 9>> &npc, const std::vector<int> &quest) {
    expectConstant(observed.bodies, first[0]);
    expectConstant(observed.order, first[1]);
    expectChange(observed.quest, first[2], quest);
    expectChange(observed.npc, first[3], npc);
    expectConstant(observed.gold, first[4]);
    expectConstant(observed.held, first[5]);
}

static void expectOpenOffer(EngineController &game, OfferTapes &observed, int npc, int roster) {
    game.tick();
    const auto before = observed.mark();
    chooseEvent(game, npc, 600 + roster);
    EXPECT_EQ(current_npc_text, pNPCTopics[197 + 2 * roster].pText);
    expectConserved(observed, before);
    game.goToGame();
    EXPECT_FALSE(pParty->_questBits[static_cast<QuestBit>(400 + roster)]);
    EXPECT_FALSE(pNPCStats->pNPCData[npc].Hired());
}

static void prepareArtifactGate(EngineController &game, OfferTapes &observed) {
    ASSERT_FALSE(pParty->_questBits[static_cast<QuestBit>(435)]);
    ASSERT_FALSE(pParty->hasItem(static_cast<ItemId>(539)));
    ASSERT_FALSE(pParty->pCharacters[0]._achievedAwardsBits[static_cast<AwardId>(24)]);
    enterHouse(game, "out05.odm", 316, 62);
    game.tick();
    const auto intro = observed.mark();
    auto expectedNpc = observed.npc.back();
    auto expectedQuest = observed.quest.back();
    expectedNpc[61][3] = 59;
    expectedQuest[69] = 1;
    chooseEvent(game, 62, 52);
    expectPublication(observed, intro, expectedNpc, expectedQuest);
    const auto missingRegistration = observed.mark();
    chooseEvent(game, 62, 59);
    expectConserved(observed, missingRegistration);
    auto &hero = pParty->pCharacters.rosterAt(0);
    auto artifact = mm8::addItemById(&hero.inventory, static_cast<ItemId>(539)); // Declared original item prerequisite.
    ASSERT_TRUE(artifact);
    game.tick();
    const auto presentButUnregistered = observed.mark();
    chooseEvent(game, 62, 59);
    expectConserved(observed, presentButUnregistered);
    hero.inventory.take(artifact); // Restore the declared item boundary before the earned registration source.
    game.goToGame();
}

static void itemRegistrationChain(EngineController &game, OfferTapes &observed, const MM8PartyRecord &backing) {
    ASSERT_FALSE(pParty->hasItem(static_cast<ItemId>(623)));
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    enterPrisoner(game);
    game.tick();
    const auto missingItem = observed.mark();
    auto expectedQuest = observed.quest.back();
    expectedQuest[71] = 1;
    chooseEvent(game, 295, 54);
    expectPublication(observed, missingItem, observed.npc[missingItem[3]], expectedQuest);
    pParty->_questBits.reset(static_cast<QuestBit>(37)); // Independent original Vampire offer prerequisite.
    enterHouse(game, "out02.odm", 285, 63);
    ASSERT_TRUE(pParty->_questBits[static_cast<QuestBit>(72)]);
    game.tick();
    const auto itemSource = observed.mark();
    auto expectedNpc = observed.npc.back();
    expectedQuest = observed.quest.back();
    expectedNpc[62][3] = 743;
    expectedQuest[71] = 0;
    expectedQuest[72] = 1;
    expectedQuest[216] = 1;
    chooseEvent(game, 63, 50);
    expectConstant(observed.bodies, itemSource[0]);
    expectConstant(observed.order, itemSource[1]);
    expectChange(observed.quest, itemSource[2], expectedQuest);
    expectChange(observed.npc, itemSource[3], expectedNpc);
    expectConstant(observed.gold, itemSource[4]);
    ASSERT_EQ(pParty->pPickedItem.itemId, static_cast<ItemId>(623));
    EXPECT_EQ(observed.held.size() - itemSource[5], 2u);
    const auto stow = observed.mark();
    const Item heldGift = pParty->pPickedItem;
    Character storedHero = pParty->pCharacters.rosterAt(0);
    const auto giftSpace = storedHero.inventory.findSpace(heldGift);
    ASSERT_TRUE(giftSpace);
    storedHero.inventory.add(*giftSpace, heldGift);
    const auto storedOwners = retainedOwners(backing, &storedHero);
    std::string emptyGift(MM8ItemRecord::byteSize, '\0');
    emptyGift[25] = observed.held.back()[25]; // Native reset retains maximum charges and padding only.
    emptyGift[27] = observed.held.back()[27];
    game.goToGame(); // Observe ordinary gift stow before the independent offer gate.
    game.tick();
    expectChange(observed.bodies, stow[0], storedOwners);
    expectConstant(observed.order, stow[1]);
    expectConstant(observed.quest, stow[2]);
    expectConstant(observed.npc, stow[3]);
    expectConstant(observed.gold, stow[4]);
    expectChange(observed.held, stow[5], emptyGift);
    ASSERT_NO_FATAL_FAILURE(enterHouse(game, "out02.odm", 285, 63));
    game.tick();
    const auto beforeGate = observed.mark();
    chooseEvent(game, 63, 743);
    expectConserved(observed, beforeGate);
    pParty->_questBits.set(static_cast<QuestBit>(37));
    game.tick();
    const auto gate = observed.mark();
    expectedNpc = observed.npc.back();
    expectedNpc[62][3] = 626;
    chooseEvent(game, 63, 743);
    expectPublication(observed, gate, expectedNpc, observed.quest[gate[2]]);
    declineOffer(game, observed, 63, 26);
    game.goToGame();
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    ASSERT_TRUE(pParty->pCharacters[0].inventory.find(static_cast<ItemId>(623)));
    enterPrisoner(game);
    game.tick();
    const auto handIn = observed.mark();
    Character expectedHero = pParty->pCharacters.rosterAt(0);
    const auto sourceItem = expectedHero.inventory.find(static_cast<ItemId>(623));
    ASSERT_TRUE(sourceItem);
    expectedHero.inventory.take(sourceItem);
    expectedHero.experience += 15000;
    expectedHero._achievedAwardsBits.set(static_cast<AwardId>(25));
    const auto expectedBodies = retainedOwners(backing, &expectedHero);
    expectedNpc = observed.npc.back();
    expectedNpc[294][4] = 0;
    expectedQuest = observed.quest.back();
    expectedQuest[133] = 1;
    expectedQuest[434] = 1;
    expectedQuest[216] = 0;
    chooseEvent(game, 295, 54);
    expectChange(observed.bodies, handIn[0], expectedBodies);
    expectConstant(observed.order, handIn[1]);
    expectChange(observed.quest, handIn[2], expectedQuest);
    expectChange(observed.npc, handIn[3], expectedNpc);
    expectConstant(observed.gold, handIn[4]);
    expectConstant(observed.held, handIn[5]);
    ASSERT_FALSE(pParty->hasItem(static_cast<ItemId>(623)));
    EXPECT_FALSE(pNPCStats->pNPCData[295].Hired());
    game.goToGame();
}

static void finishArtifactGate(EngineController &game, OfferTapes &observed, const MM8PartyRecord &backing) {
    ASSERT_TRUE(pParty->_questBits[static_cast<QuestBit>(435)]);
    enterHouse(game, "out05.odm", 316, 62);
    game.tick();
    const auto noAlternative = observed.mark();
    chooseEvent(game, 62, 59);
    expectConserved(observed, noAlternative);
    ASSERT_TRUE(mm8::addItemById(&pParty->pCharacters[0].inventory, static_cast<ItemId>(539)));
    game.tick();
    const auto grant = observed.mark();
    Character expectedHero = pParty->pCharacters.rosterAt(0);
    expectedHero.experience += 5000;
    const auto expectedBodies = retainedOwners(backing, &expectedHero);
    auto expectedNpc = observed.npc.back();
    expectedNpc[61][3] = 611;
    chooseEvent(game, 62, 59);
    expectChange(observed.bodies, grant[0], expectedBodies);
    expectConstant(observed.order, grant[1]);
    expectConstant(observed.quest, grant[2]);
    expectChange(observed.npc, grant[3], expectedNpc);
    expectConstant(observed.gold, grant[4]);
    expectConstant(observed.held, grant[5]);
    declineOffer(game, observed, 62, 11);
    game.goToGame();
}

static void originalAlias(EngineController &game, OfferTapes &observed) {
    pParty->_questBits.reset(static_cast<QuestBit>(23)); // NPC13's original pre-relocation source.
    enterHouse(game, "d24.blv", 183, 13);
    game.tick();
    const auto initial = observed.mark();
    auto expectedNpc = observed.npc.back();
    expectedNpc[69][3] = 613;
    expectedNpc[69][4] = 0;
    expectedNpc[69][5] = 0;
    chooseEvent(game, 13, 744);
    expectPublication(observed, initial, expectedNpc, observed.quest[initial[2]]);
    enterHouse(game, "d24.blv", 402, 70);
    declineOffer(game, observed, 70, 13);
    enterHouse(game, "d24.blv", 183, 13);
    game.tick();
    const auto repeat = observed.mark();
    chooseEvent(game, 13, 744);
    expectConserved(observed, repeat);
    enterHouse(game, "d24.blv", 402, 70, true);
    EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(413)]);
    EXPECT_TRUE(pNPCStats->pNPCData[70].Hired());
    game.goToGame();
}

static void knightAlternatives(EngineController &game, OfferTapes &observed) {
    for (int quest : {26, 28, 89, 90})
        pParty->_questBits.reset(static_cast<QuestBit>(quest)); // Declared original branch endpoints.
    enterHouse(game, "d19.blv", 181, 11);
    ASSERT_EQ(pNPCStats->pNPCData[11].dialogue_4_evt_id, 0);
    game.tick();
    const auto firstProof = observed.mark();
    auto expectedQuest = observed.quest.back();
    expectedQuest[88] = 1;
    chooseEvent(game, 11, 97);
    expectPublication(observed, firstProof, observed.npc[firstProof[3]], expectedQuest);
    pParty->_questBits.reset(static_cast<QuestBit>(89));
    game.tick();
    const auto secondProof = observed.mark();
    expectedQuest = observed.quest.back();
    expectedQuest[89] = 1;
    chooseEvent(game, 11, 98);
    expectPublication(observed, secondProof, observed.npc[secondProof[3]], expectedQuest);
    enterHouse(game, "d19.blv", 181, 11);
    ASSERT_FALSE(pParty->_questBits[static_cast<QuestBit>(89)]);
    ASSERT_TRUE(pParty->_questBits[static_cast<QuestBit>(90)]);
    ASSERT_EQ(pNPCStats->pNPCData[11].dialogue_4_evt_id, 634); // Door203 uses OR, independently of97/98.
    expectOpenOffer(game, observed, 11, 34);
    enterHouse(game, "d19.blv", 181, 11);
    pParty->_questBits.set(static_cast<QuestBit>(89));
    game.tick();
    const auto bothWithoutStory = observed.mark();
    auto expectedNpc = observed.npc.back();
    expectedNpc[10][6] = 100;
    chooseEvent(game, 11, 98);
    expectPublication(observed, bothWithoutStory, expectedNpc, observed.quest[bothWithoutStory[2]]);
    pParty->_questBits.set(static_cast<QuestBit>(26));
    game.tick();
    const auto story = observed.mark();
    expectedNpc = observed.npc.back();
    expectedNpc[10][6] = 634;
    chooseEvent(game, 11, 97);
    expectPublication(observed, story, expectedNpc, observed.quest[story[2]]);
    pParty->_questBits.reset(static_cast<QuestBit>(26));
    game.tick();
    const auto clearOffer = observed.mark();
    expectedNpc = observed.npc.back();
    expectedNpc[10][6] = 100;
    chooseEvent(game, 11, 98);
    expectPublication(observed, clearOffer, expectedNpc, observed.quest[clearOffer[2]]);
    pParty->_questBits.set(static_cast<QuestBit>(14));
    pParty->_questBits.reset(static_cast<QuestBit>(90));
    // Earlier independent recruit routes supplied Q20. Native door201 refuses that later-story endpoint.
    pParty->_questBits.reset(static_cast<QuestBit>(20));
    pParty->_questBits.reset(static_cast<QuestBit>(27));
    engine->_persistentVariables.mapVars[9] = 0; // Declared original door201 admission, not its quest reward.
    enterHouse(game, "d19.blv", 180, 9);
    game.tick();
    const auto introduce = observed.mark();
    expectedNpc = observed.npc.back();
    expectedNpc[8][3] = 95;
    chooseEvent(game, 9, 94);
    expectPublication(observed, introduce, expectedNpc, observed.quest[introduce[2]]);
    const auto reward = observed.mark();
    expectedNpc = observed.npc.back();
    expectedNpc[10][6] = 634;
    expectedQuest = observed.quest.back();
    expectedQuest[27] = 1;
    chooseEvent(game, 9, 95);
    expectPublication(observed, reward, expectedNpc, expectedQuest);
    enterHouse(game, "d19.blv", 181, 11);
    declineOffer(game, observed, 11, 34);
    game.goToGame();
}

GAME_TEST(MM8RecruitOfferMatrix, OriginalHouseQuestAndRegistrationSourcesComposeWithoutReplacingRetainedBodies) {
    // This cohort selects the original Dyson OR rule before resource/session initialization.
    // The default repaired story-and-both-later-flags rule has its own actual door matrix.
    ASSERT_NO_FATAL_FAILURE(final_quest_test::policies(game, true, false));
    createClassProfileHero(game);
    ASSERT_EQ(pParty->pCharacters.rosterSize(), 50u);
    ASSERT_EQ(occupied(), std::vector<size_t>{0});
    ASSERT_TRUE(pParty->_questBits[static_cast<QuestBit>(401)]);
    ASSERT_TRUE(pParty->_questBits[static_cast<QuestBit>(407)]);
    const bool noDamage = engine->config->debug.NoDamage.value();
    const bool noActors = engine->config->debug.NoActors.value();
    ScopeGuard restore([&] {
        engine->config->debug.NoDamage.setValue(noDamage);
        engine->config->debug.NoActors.setValue(noActors);
    });
    engine->config->debug.NoDamage.setValue(true);
    engine->config->debug.NoActors.setValue(true); // Declared encounter suppression, preserving original house/EVT NPCs.
    pParty->playing_time = Time::fromDays(pParty->GetPlayingTime().toDays()) + Duration::fromHours(12);
    auto &canary = pParty->pCharacters.rosterAt(8);
    canary.health = 17;
    canary.mana = 11;
    canary.experience += 321;
    canary.uSkillPoints += 3;
    canary.conditions.set(CONDITION_WEAK, pParty->GetPlayingTime());
    auto item = *canary.inventory.entries().begin();
    ASSERT_TRUE(item->mm8RawRecord);
    item->mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 0xD3);
    Character finalHero = pParty->pCharacters.rosterAt(0);
    finalHero.experience += 20000;
    finalHero._achievedAwardsBits.set(static_cast<AwardId>(25));
    ASSERT_TRUE(mm8::addItemById(&finalHero.inventory, static_cast<ItemId>(539)));
    const auto backing = retainMM8NewSessionBacking(*pParty);
    OfferTapes observed(tapes, backing);
    test.startTaping();
    ScopeGuard stopTapes([&] { if (test.isTaping()) test.stopTaping(); });
    game.tick();
    // Original NPC13 must be met before the intact-lair leave callback relocates it.
    originalAlias(game, observed);
    for (const auto &source : sources)
        exerciseSimpleSource(game, observed, source);
    prepareArtifactGate(game, observed);
    itemRegistrationChain(game, observed, backing);
    finishArtifactGate(game, observed, backing);
    knightAlternatives(game, observed);
    const auto finalBodies = retainedOwners(backing, &finalHero);
    EXPECT_EQ(observed.bodies.back(), finalBodies);
    for (const auto &state : observed.bodies)
        for (size_t roster = 1; roster < 50; ++roster)
            EXPECT_EQ(state[roster], observed.bodies.front()[roster]) << "inactive owner " << roster;
    std::vector<int> registered;
    for (int roster = 1; roster < 50; ++roster)
        if (pParty->_questBits[static_cast<QuestBit>(400 + roster)])
            registered.push_back(roster);
    std::vector<int> expectedRegistered = {1, 7, 11, 13, 26, 34, 35};
    for (const auto &source : sources)
        expectedRegistered.push_back(source.roster);
    std::ranges::sort(expectedRegistered);
    EXPECT_EQ(registered, expectedRegistered);
    testing::Test::RecordProperty("inn02.joined_unconditional", 5);
    testing::Test::RecordProperty("inn02.joined_simple_and_council", 16);
    testing::Test::RecordProperty("inn02.authored_positive_routes", 26);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("inn02.reused_body_ids", "1,2,3,4,7,8,12,25,30");
    testing::Test::RecordProperty("inn02.pending_sources", "11 award24-only success,13 alternate65 story reward, additional34 predicate endpoints");
}
