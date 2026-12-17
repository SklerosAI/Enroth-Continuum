#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <numbers>
#include <string>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8BankTempleTestHelpers.h"
#include "MM8ChestTestHelpers.h"
#include "MM8ClassPackTestHelpers.h"
#include "MM8DungeonJourneyTestHelpers.h"
#include "MM8OreTestHelpers.h"
#include "MM8SystemsActionLedger.h"
#include "OffscreenCaptureForTest.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Library/Platform/Application/PlatformApplication.h"
#include "Engine/SaveLoad.h"
#include "Engine/Graphics/Indoor.h"
#include "GUI/UI/UICharacter.h"

namespace systems_journey {
constexpr ItemId remains = static_cast<ItemId>(603);
constexpr size_t parkedRoster = 3;
constexpr std::array<size_t, 5> originalOrder = {0, 2, 1, 7, parkedRoster};
constexpr std::array<size_t, 5> witnessOrder = {0, 2, 1, 7, 4};

std::vector<uint64_t> allXP() {
    std::vector<uint64_t> result;
    for (const Character& body : pParty->pCharacters.roster()) result.push_back(body.experience);
    return result;
}

std::vector<size_t> order() {
    std::vector<size_t> result;
    for (size_t slot = 0; slot < pParty->pCharacters.size(); ++slot) result.push_back(pParty->pCharacters.rosterIdAt(slot));
    return result;
}

void requireWarpWorld() {
    ASSERT_TRUE(engine->config->debug.NoDamage.value());
    ASSERT_FALSE(engine->config->debug.NoActors.value());
    ASSERT_FALSE(engine->config->debug.InfiniteGold.value());
    ASSERT_FALSE(engine->config->debug.AllMagic.value());
    ASSERT_EQ(pParty->uNumDeaths, 0);
    ASSERT_NO_FATAL_FAILURE(journey_test::alive());
}

void load(EngineController& game) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    engine->config->debug.NoDamage.setValue(true); // Declared warp protection, no combat or natural travel credit.
    const auto saved = journey_test::saved("save000.mm8");
    loadClassProfile(game, "save000.mm8");
    ASSERT_NO_FATAL_FAILURE(dungeon_journey_test::expectLoaded(*saved));
    ASSERT_EQ(pParty->pCharacters.size(), 5u);
    ASSERT_NO_FATAL_FAILURE(requireWarpWorld());
}

void checkpoint(EngineController& game, std::string_view label) {
    journey_test::closeToGame(game);
    journey_test::phase(label);
    ASSERT_NO_FATAL_FAILURE(requireWarpWorld());
    const auto previous = Blob::copy(ufs->read("saves/save000.mm8"));
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, false));
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), previous.str());
    const auto saved = journey_test::saved("save000.mm8");
    EXPECT_EQ(pMapTable->GetMapInfo(saved->header().mapName()), engine->_currentLoadedMapId);
    EXPECT_EQ(saved->party()._questBits, pParty->_questBits);
    EXPECT_EQ(saved->party().GetGold(), pParty->GetGold());
    EXPECT_EQ(saved->party().uNumDeaths, 0);
}

void house(EngineController& game, std::string_view map, int houseId, int event, int npc) {
    journey_test::closeToGame(game);
    autoSave();  // Spatial fixtures use the production MM8 parking boundary before changing maps.
    ASSERT_NO_FATAL_FAILURE(pack_test::enterOutdoorHouse(game, map, static_cast<HouseId>(houseId), event));
    ASSERT_NO_FATAL_FAILURE(journey_test::resident(game, npc));
}

void witness(EngineController& game) { ASSERT_NO_FATAL_FAILURE(house(game, "out04.odm", 177, 11, 7)); }

void council(EngineController& game) { ASSERT_NO_FATAL_FAILURE(house(game, "out03.odm", 176, 197, 5)); }

void tomb(EngineController& game) {
    journey_test::closeToGame(game);
    autoSave();
    game.teleportTo(pMapTable->GetMapInfo("d13.blv"), {320, 6608, -1456}, 180, -25);
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("d13.blv"));
    ASSERT_EQ(uCurrentlyLoadedLevelType, LEVEL_INDOOR);
}

void clickRemainsAltar(EngineController& game) {
    // Native event131 belongs to the physical sarcophagus in sector37, not a synthetic interpreter event.
    for (size_t index = 0; index < pIndoor->faces.size(); ++index) {
        const BLVFace& face = pIndoor->faces[index];
        if (face.eventId != 131 || !face.Clickable() || face.facePlane.normal.xy().length() < 0.5f) continue;
        const Vec3f center = face.boundingBox.center();
        const Vec2f normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
        for (int side : {1, -1}) {
            Vec3f position(center.x + side * normal.x * 300, center.y + side * normal.y * 300, -1456);
            if (!pIndoor->GetSector(position)) continue;
            const Vec3f aim = center - position - Vec3f(0, 0, pParty->eyeLevel);
            const int yaw = std::lround(std::atan2(aim.y, aim.x) * 180 / std::numbers::pi);
            const int pitch = std::clamp<int>(std::lround(std::atan2(aim.z, aim.xy().length()) * 180 / std::numbers::pi), -40, 40);
            pParty->velocity = Vec3f();
            game.teleportTo(engine->_currentLoadedMapId, position, yaw, pitch);
            try {
                game.pointMouseAtFace(index);
            } catch (const Exception&) {
                continue;
            }
            ASSERT_EQ(engine->PickMouseForInteraction().pid, Pid::face(index));
            game.pressAndReleaseButton(BUTTON_LEFT);
            game.tick();
            return;
        }
    }
    throw Exception("No physical native Troll Tomb sarcophagus face accepts the objective click");
}

void inn(EngineController& game) {
    journey_test::closeToGame(game);
    autoSave();
    ASSERT_NO_FATAL_FAILURE(pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(185)));
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
}

void dismiss(EngineController& game, size_t roster) {
    const auto slot = pParty->pCharacters.activeIndexForRoster(roster);
    ASSERT_TRUE(slot);
    ASSERT_GT(*slot, 0u);
    if (!pParty->hasActiveCharacter() || pParty->activeCharacterIndex() != *slot) {
        game.pressGuiButton(fmt::format("Game_Character{}", *slot + 1));
        game.tick();
    }
    ASSERT_TRUE(pParty->hasActiveCharacter());
    ASSERT_EQ(pParty->pCharacters.rosterIdAt(pParty->activeCharacterIndex()), roster);
    const auto size = pParty->pCharacters.size();
    game.pressGuiButton("MM8Inn_Dismiss");
    game.tick();
    ASSERT_EQ(pParty->pCharacters.size(), size);
    game.pressGuiButton("MM8Inn_Dismiss");
    game.tick();
    ASSERT_EQ(pParty->pCharacters.size(), size - 1);
    ASSERT_FALSE(pParty->pCharacters.activeIndexForRoster(roster));
}

void hire(EngineController& game, size_t roster) {
    const std::string name = pParty->pCharacters.rosterAt(roster).name;
    for (int page = 0; page < 30; ++page) {
        const auto offer = std::ranges::find_if(window_SpeakInHouse->vButtons, [&name](const GUIButton* button) {
            return button->id.starts_with("MM8Inn_Offer") && button->label == name;
        });
        if (offer != window_SpeakInHouse->vButtons.end()) {
            game.pressGuiButton((*offer)->id);
            game.tick();
            game.pressGuiButton("MM8Inn_Hire");
            game.tick();
            ASSERT_TRUE(pParty->pCharacters.activeIndexForRoster(roster));
            return;
        }
        const auto next = std::ranges::find(window_SpeakInHouse->vButtons, "MM8Inn_Next", &GUIButton::id);
        ASSERT_NE(next, window_SpeakInHouse->vButtons.end());
        game.pressGuiButton("MM8Inn_Next");
        game.tick();
    }
    throw Exception("Native registered roster owner is absent from all Inn offer pages");
}

void stableCouncil(const std::vector<uint64_t>& xp, uint32_t gold) {
    ASSERT_EQ(allXP(), xp);
    ASSERT_EQ(pParty->GetGold(), gold);
    ASSERT_FALSE(pParty->_questBits[static_cast<QuestBit>(59)]);
    ASSERT_TRUE(pParty->_questBits[static_cast<QuestBit>(25)]);
    ASSERT_EQ(pNPCStats->pNPCData[5].dialogue_1_evt_id, 42);
}
}  // namespace systems_journey

GAME_TEST(MM8SystemsJourney, DISABLED_A_EarnRemainsObjective) {
    namespace sj = systems_journey;
    ASSERT_NO_FATAL_FAILURE(sj::load(game));
    ASSERT_EQ(sj::order(), std::vector<size_t>(sj::originalOrder.begin(), sj::originalOrder.end()));
    ASSERT_TRUE(pParty->_questBits[static_cast<QuestBit>(61)]);
    ASSERT_TRUE(pParty->_questBits[static_cast<QuestBit>(202)]);
    ASSERT_FALSE(pParty->_questBits[static_cast<QuestBit>(62)]);
    ASSERT_EQ(dungeon_journey_test::count(sj::remains), 1);
    ASSERT_NO_FATAL_FAILURE(sj::tomb(game));
    auto source = tapes.custom([] { return dungeon_journey_test::count(sj::remains); });
    auto complete = tapes.questBit(static_cast<QuestBit>(62));
    auto journal = tapes.questBit(static_cast<QuestBit>(202));
    auto xp = tapes.custom(sj::allXP);
    auto gold = tapes.goldWord();
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(sj::clickRemainsAltar(game));
    ASSERT_EQ(source, tape(1, 0));
    ASSERT_EQ(complete, tape(false, true));
    ASSERT_EQ(journal, tape(true, false));
    ASSERT_EQ(xp, tape(xp.front()));
    ASSERT_EQ(gold, tape(gold.front()));
    systemsAction(241, "actual native Troll Tomb remains altar consumes the earned source and completes its objective");
    ASSERT_NO_FATAL_FAILURE(sj::clickRemainsAltar(game));
    ASSERT_EQ(source, tape(1, 0));
    ASSERT_EQ(complete, tape(false, true));
    ASSERT_EQ(xp, tape(xp.front()));
    ASSERT_EQ(gold, tape(gold.front()));
    systemsAction(242, "completed native remains altar refuses source/reward replay through the physical face");
    test.stopTaping();
    ASSERT_NO_FATAL_FAILURE(sj::checkpoint(game, "systems-native-remains-objective"));
    systemsActionsComplete({241, 242});
}

GAME_TEST(MM8SystemsJourney, DISABLED_B_WitnessRewardAndFullRefusal) {
    namespace sj = systems_journey;
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    ASSERT_NO_FATAL_FAILURE(sj::load(game));
    ASSERT_TRUE(pParty->_questBits[static_cast<QuestBit>(62)]);
    ASSERT_FALSE(pParty->_questBits[static_cast<QuestBit>(202)]);
    ASSERT_EQ(dungeon_journey_test::count(sj::remains), 0);
    const auto before = sj::allXP();
    auto expected = before;
    for (size_t roster : sj::order()) expected[roster] += 20000;
    const auto priorGold = pParty->GetGold();
    ASSERT_NO_FATAL_FAILURE(sj::witness(game));
    ASSERT_EQ(pNPCStats->pNPCData[7].dialogue_1_evt_id, 46);
    auto xp = tapes.custom(sj::allXP);
    auto gold = tapes.goldWord();
    test.startTaping();
    game.tick();
    journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_1);
    ASSERT_EQ(xp, tape(before, expected));
    ASSERT_EQ(gold, tape(priorGold, priorGold + 7500));
    ASSERT_TRUE(pParty->_questBits[static_cast<QuestBit>(63)]);
    ASSERT_FALSE(pParty->_questBits[static_cast<QuestBit>(61)]);
    ASSERT_EQ(pNPCStats->pNPCData[7].dialogue_1_evt_id, 604);
    ASSERT_EQ(pNPCStats->pNPCData[60].dialogue_1_evt_id, 47);
    for (const Character& body : pParty->pCharacters) ASSERT_TRUE(body._achievedAwardsBits[static_cast<AwardId>(6)]);
    const auto owners = sj::order();
    const auto items = ore_test::ownedItems(*pParty);
    journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_1);
    journey_test::topic(game, DIALOGUE_MM8_RECRUIT_JOIN);
    ASSERT_EQ(sj::order(), owners);
    ASSERT_FALSE(pParty->pCharacters.activeIndexForRoster(4));
    ASSERT_EQ(ore_test::ownedItems(*pParty), items);
    ASSERT_EQ(xp, tape(before, expected));
    ASSERT_EQ(gold, tape(priorGold, priorGold + 7500));
    ASSERT_TRUE(pParty->_questBits[static_cast<QuestBit>(404)]);
    ASSERT_TRUE(pNPCStats->pNPCData[7].Hired());
    systemsAction(244, "full earned party refuses sixth story participant while registering the native retained recruit");
    test.stopTaping();
    ASSERT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    systemsActionsComplete({244});
}

GAME_TEST(MM8SystemsJourney, DISABLED_C_MakeRoomAndRecruitWitness) {
    namespace sj = systems_journey;
    ASSERT_NO_FATAL_FAILURE(sj::load(game));
    ASSERT_EQ(sj::order(), std::vector<size_t>(sj::originalOrder.begin(), sj::originalOrder.end()));
    ASSERT_FALSE(pParty->pCharacters.activeIndexForRoster(4));
    ASSERT_FALSE(pParty->_questBits[static_cast<QuestBit>(404)]);
    ASSERT_TRUE(pParty->_questBits[static_cast<QuestBit>(62)]);
    const auto unpaid = sj::allXP();
    auto rewarded = unpaid;
    for (size_t roster : sj::order()) rewarded[roster] += 20000;
    const auto unpaidGold = pParty->GetGold();
    ASSERT_NO_FATAL_FAILURE(sj::witness(game));
    ASSERT_EQ(pNPCStats->pNPCData[7].dialogue_1_evt_id, 46);
    journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_1);
    ASSERT_EQ(sj::allXP(), rewarded);
    ASSERT_EQ(pParty->GetGold(), unpaidGold + 7500);
    ASSERT_TRUE(pParty->_questBits[static_cast<QuestBit>(63)]);
    ASSERT_FALSE(pParty->_questBits[static_cast<QuestBit>(61)]);
    ASSERT_EQ(pNPCStats->pNPCData[7].dialogue_1_evt_id, 604);
    for (const Character& body : pParty->pCharacters) ASSERT_TRUE(body._achievedAwardsBits[static_cast<AwardId>(6)]);
    systemsAction(243, "earned witness objective hand-in publishes its exact native XP/gold/award and recruit topic");
    ASSERT_NO_FATAL_FAILURE(sj::inn(game));
    const Character parked = pParty->pCharacters.rosterAt(sj::parkedRoster);
    const auto binding = pParty->pCharacters.mm8BindingForRoster(sj::parkedRoster);
    const auto items = ore_test::ownedItems(*pParty);
    const auto xp = sj::allXP();
    const auto gold = pParty->GetGold();
    ASSERT_NO_FATAL_FAILURE(sj::dismiss(game, sj::parkedRoster));
    ASSERT_EQ(ore_test::ownedItems(*pParty), items);
    ASSERT_EQ(sj::allXP(), xp);
    ASSERT_EQ(pParty->GetGold(), gold);
    const auto& afterBinding = pParty->pCharacters.mm8BindingForRoster(sj::parkedRoster);
    ASSERT_EQ(afterBinding.instanceId, binding.instanceId);
    ASSERT_EQ(afterBinding.definitionId, binding.definitionId);
    ASSERT_EQ(afterBinding.definitionVersion, binding.definitionVersion);
    ASSERT_EQ(afterBinding.rosterIndex, binding.rosterIndex);
    const Character& retained = pParty->pCharacters.rosterAt(sj::parkedRoster);
    ASSERT_EQ(retained.health, parked.health);
    ASSERT_EQ(retained.mana, parked.mana);
    ASSERT_EQ(retained.uLevel, parked.uLevel);
    ASSERT_EQ(retained.uSkillPoints, parked.uSkillPoints);
    systemsAction(245, "native Inn dismissal makes story room while preserving the earned retained member and physical items");
    ASSERT_NO_FATAL_FAILURE(sj::witness(game));
    ASSERT_EQ(pNPCStats->pNPCData[7].dialogue_1_evt_id, 604);
    journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_1);
    journey_test::topic(game, DIALOGUE_MM8_RECRUIT_JOIN);
    ASSERT_EQ(sj::order(), std::vector<size_t>(sj::witnessOrder.begin(), sj::witnessOrder.end()));
    ASSERT_EQ(sj::allXP(), xp);
    ASSERT_EQ(pParty->GetGold(), gold);
    ASSERT_EQ(ore_test::ownedItems(*pParty), items);
    ASSERT_TRUE(pParty->pCharacters.rosterAt(4).CanAct());
    systemsAction(246, "actual native witness dialogue recruits initialized roster4 into the earned party");
    ASSERT_NO_FATAL_FAILURE(sj::checkpoint(game, "systems-native-witness-recruited"));
    systemsActionsComplete({243, 245, 246});
}

GAME_TEST(MM8SystemsJourney, DISABLED_D_CouncilMembershipCapabilityAndReward) {
    namespace sj = systems_journey;
    ASSERT_NO_FATAL_FAILURE(sj::load(game));
    ASSERT_EQ(sj::order(), std::vector<size_t>(sj::witnessOrder.begin(), sj::witnessOrder.end()));
    ASSERT_FALSE(pParty->_questBits[static_cast<QuestBit>(59)]);
    const auto before = sj::allXP();
    const auto gold = pParty->GetGold();
    ASSERT_NO_FATAL_FAILURE(sj::inn(game));
    ASSERT_NO_FATAL_FAILURE(sj::dismiss(game, 4));
    ASSERT_NO_FATAL_FAILURE(sj::hire(game, sj::parkedRoster));
    ASSERT_NO_FATAL_FAILURE(sj::council(game));
    ASSERT_FALSE(pParty->pCharacters.activeIndexForRoster(4));
    ASSERT_TRUE(pParty->pCharacters.rosterAt(4).CanAct());
    ASSERT_NO_FATAL_FAILURE(sj::stableCouncil(before, gold));
    systemsAction(247, "council refuses an inactive capable story witness after actual native Inn dismissal/rehire");
    ASSERT_NO_FATAL_FAILURE(sj::inn(game));
    ASSERT_NO_FATAL_FAILURE(sj::dismiss(game, sj::parkedRoster));
    ASSERT_NO_FATAL_FAILURE(sj::hire(game, 4));
    const auto conditions = pParty->pCharacters.rosterAt(4).conditions;
    // Declared incapacity prerequisite isolates native opcode68 without fabricating objective or council flags.
    pParty->pCharacters.rosterAt(4).conditions.set(CONDITION_PARALYZED, pParty->GetPlayingTime());
    ASSERT_FALSE(pParty->pCharacters.rosterAt(4).CanAct());
    ASSERT_NO_FATAL_FAILURE(sj::council(game));
    ASSERT_TRUE(pParty->pCharacters.activeIndexForRoster(4));
    ASSERT_NO_FATAL_FAILURE(sj::stableCouncil(before, gold));
    systemsAction(248, "council separately refuses the genuinely recruited active witness under declared CanAct incapacity");
    pParty->pCharacters.rosterAt(4).conditions = conditions;
    ASSERT_TRUE(pParty->pCharacters.rosterAt(4).CanAct());
    auto expected = before;
    for (size_t roster : sj::order()) expected[roster] += 10000;
    ASSERT_NO_FATAL_FAILURE(sj::council(game));
    ASSERT_EQ(sj::allXP(), expected);
    ASSERT_EQ(pParty->GetGold(), gold + 4000);
    ASSERT_FALSE(pParty->_questBits[static_cast<QuestBit>(25)]);
    for (int quest : {13, 14, 15, 16, 17, 18, 59}) ASSERT_TRUE(pParty->_questBits[static_cast<QuestBit>(quest)]);
    for (const Character& body : pParty->pCharacters) ASSERT_TRUE(body._achievedAwardsBits[static_cast<AwardId>(5)]);
    ASSERT_EQ(pNPCStats->pNPCData[5].dialogue_1_evt_id, 43);
    ASSERT_EQ(pNPCStats->pNPCData[13].dialogue_1_evt_id, 65);
    systemsAction(249, "genuinely recruited capable witness earns the native Alvar council reward and alliance unlock once");
    ASSERT_NO_FATAL_FAILURE(sj::checkpoint(game, "systems-earned-council-unlock"));
    systemsActionsComplete({247, 248, 249});
}

GAME_TEST(MM8SystemsJourney, DISABLED_E_VerifyCouncilAndEnterUnlockedGuild) {
    namespace sj = systems_journey;
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    ASSERT_NO_FATAL_FAILURE(sj::load(game));
    ASSERT_TRUE(pParty->_questBits[static_cast<QuestBit>(59)]);
    ASSERT_TRUE(pParty->pCharacters.activeIndexForRoster(4));
    const auto before = sj::allXP();
    const auto gold = pParty->GetGold();
    ASSERT_NO_FATAL_FAILURE(sj::council(game));
    ASSERT_EQ(pNPCStats->pNPCData[5].dialogue_1_evt_id, 43);
    journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_1);
    ASSERT_EQ(sj::allXP(), before);
    ASSERT_EQ(pParty->GetGold(), gold);
    journey_test::closeToGame(game);
    autoSave();
    game.teleportTo(pMapTable->GetMapInfo("out02.odm"), {0, 0, 1000}, 0);
    ASSERT_NO_FATAL_FAILURE(standAtEventFace(game, 503));
    pressSpace(game);
    if (current_screen_type == SCREEN_INPUT_BLV || current_screen_type == SCREEN_CHANGE_LOCATION) {
        game.pressGuiButton("Transition_Yes");
        game.tick();
    }
    for (int frame = 0; frame < 200 && engine->_currentLoadedMapId != pMapTable->GetMapInfo("d09.blv"); ++frame) {
        if (pGameLoadingUI_ProgressBar->IsActive()) game.skipLoadingScreen();
        game.tick();
    }
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("d09.blv"));
    ASSERT_EQ(sj::allXP(), before);
    ASSERT_EQ(pParty->GetGold(), gold);
    ASSERT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    systemsAction(250, "fresh council continuation rejects repeat payout and actual earned guild door now enters Ravenshore interior");
    systemsActionsComplete({250});
}

GAME_TEST(MM8SystemsJourney, DISABLED_CaptureEarnedCouncil) {
    const char *path = std::getenv("MM8_SYSTEMS_CAPTURE_PATH");
    ASSERT_NE(path, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(path));
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    ASSERT_FALSE(application->window()->isVisible());
    ASSERT_NO_FATAL_FAILURE(systems_journey::load(game));
    ASSERT_TRUE(pParty->_questBits[static_cast<QuestBit>(59)]);
    ASSERT_TRUE(pParty->pCharacters.activeIndexForRoster(4));
    writeOffscreenCapture(path, drawOffscreenGameFrame(game));
    game.goToInventory(4);
    const auto inventoryPath = (Path(path).parent() / (std::string(Path(path).stem()) + "-inventory.png")).str();
    ASSERT_TRUE(isOffscreenCapturePath(inventoryPath.c_str()));
    writeOffscreenCapture(inventoryPath.c_str(), drawOffscreenGameFrame(game, true));
}
