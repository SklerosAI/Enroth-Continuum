#include <algorithm>
#include <array>
#include <bit>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <functional>
#include <numbers>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8DungeonFaceTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Application/GameConfig.h"
#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Lighting.h"
#include "Engine/Graphics/LightsStack.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8Arena.h"
#include "Engine/MM8/MM8ArenaTorch.h"
#include "Engine/MM8/MM8SessionPersistence.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8TravelRules.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Party.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Resources/LOD.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/SaveLoad.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Engine/Snapshots/TableSerialization.h"
#include "Engine/Tables/DecorationTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/GUIProgressBar.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/NPCTopics.h"
#include "GUI/UI/UIDialogue.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UISaveLoad.h"
#include "GUI/UI/UIGame.h"

#include "Library/Platform/Application/PlatformApplication.h"
#include "Library/Platform/Interface/PlatformWindow.h"

#include "Utility/Exception.h"
#include "Utility/ScopeGuard.h"

void MM7_LoadLods(); // Reopens the game resources with the current gameplay config, as startup does.

static constexpr Vec3f kHallTorch(3568, 3080, 320); // One of the two torch01 nearest to where the Arena transport arrives.

static void createArenaHero(EngineController &game) {
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (int face = 0; face < 30 && pParty->pCharacters[0].classType != CLASS_MM8_KNIGHT; ++face) {
        game.pressGuiButton("PartyCreation_FaceNext");
        game.tick();
    }
    ASSERT_EQ(pParty->pCharacters[0].classType, CLASS_MM8_KNIGHT);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_A);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    game.pressGuiButton("PartyCreation_Skill0");
    game.tick();
    game.pressGuiButton("PartyCreation_Skill1");
    game.tick();
    while (CharacterCreation_GetUnspentAttributePointCount() > 0) {
        const int before = CharacterCreation_GetUnspentAttributePointCount();
        for (Attribute stat : allStatAttributes()) {
            game.pressGuiButton(fmt::format("PartyCreation_Plus{}", std::to_underlying(stat)));
            game.tick();
            if (CharacterCreation_GetUnspentAttributePointCount() < before)
                break;
        }
        ASSERT_LT(CharacterCreation_GetUnspentAttributePointCount(), before);
    }
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.tick(12);
    game.goToGame();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

static void pressTopic(EngineController &game, DialogueId topic) {
    ASSERT_NE(pDialogueWindow, nullptr);
    std::string id;
    for (const GUIButton *button : pDialogueWindow->vButtons)
        if (button->msg_param == std::to_underlying(topic) && !button->id.empty())
            id = button->id;
    ASSERT_FALSE(id.empty());
    game.pressGuiButton(id);
    game.tick();
}

static void clickNativeFace(EngineController &game, int event, ScreenType expected, MapId destination = MAP_INVALID) {
    const MapId source = engine->_currentLoadedMapId;
    const auto &faces = uCurrentlyLoadedLevelType == LEVEL_INDOOR ? pIndoor->faces : pOutdoor->faces;
    for (size_t i = 0; i < faces.size(); ++i) {
        const BLVFace face = faces[i];
        if (face.eventId != event || !face.Clickable() || (face.attributes & FACE_EVENT_IS_HINT))
            continue;
        const Vec3f center = face.boundingBox.center();
        for (int side : {1, -1}) {
            Vec3f approach = center + face.facePlane.normal * (side * 200);
            approach.z -= pParty->eyeLevel;
            const Vec2f delta = center.xy() - approach.xy();
            const int yaw = std::lround(std::atan2(delta.y, delta.x) * 180 / std::numbers::pi);
            game.teleportTo(engine->_currentLoadedMapId, approach, yaw);
            game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
            game.tick();
            if (current_screen_type == expected || (destination != MAP_INVALID && engine->_currentLoadedMapId == destination))
                return;
            ASSERT_EQ(engine->_currentLoadedMapId, source);
            if (current_screen_type != SCREEN_GAME)
                game.goToGame();
            try {
                game.pointMouseAtFace(i);
                game.pressAndReleaseButton(BUTTON_LEFT);
                game.tick();
                if (current_screen_type == expected || (destination != MAP_INVALID && engine->_currentLoadedMapId == destination))
                    return;
                ASSERT_EQ(engine->_currentLoadedMapId, source);
            } catch (const std::exception &) {
            }
        }
    }
    FAIL() << "No original face dispatched native event " << event;
}

static void enterArenaByNativeTransport(EngineController &game) {
    game.goToGame();
    game.teleportTo(pMapTable->GetMapInfo("out02.odm"), Vec3f(8315, -15562, 277), 0);
    game.tick();
    game.goToGame();
    // Calendar/progression fixture only: Sunday makes the ORIGINAL stable's fourth route available.
    pParty->playing_time = Time::fromDays(6) + Duration::fromHours(9);
    restAndHeal(0_ticks);
    pParty->_questBits.reset(static_cast<QuestBit>(57));
    pParty->uNumGold = 10000;
    ASSERT_EQ(pParty->uCurrentDayOfMonth % 7, 6);
    ASSERT_EQ(mm8::travelRules().houseRoutes[0][3], 15);
    ASSERT_EQ(mm8::travelRules().routes[15].map, std::to_underlying(pMapTable->GetMapInfo("d42.blv")));
    clickNativeFace(game, 181, SCREEN_HOUSE);
    ASSERT_EQ(window_SpeakInHouse->houseId(), static_cast<HouseId>(54));
    const int days = pParty->GetPlayingTime().toDays();
    pressTopic(game, DIALOGUE_TRANSPORT_SCHEDULE_4);
    game.tick(25);
    // The real transport can already have completed during the dialogue ticks. Do not await a second load.
    if (pGameLoadingUI_ProgressBar->IsActive() || engine->_currentLoadedMapId != pMapTable->GetMapInfo("d42.blv"))
        game.skipLoadingScreen();
    game.tick(3);
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("d42.blv"));
    ASSERT_EQ(pParty->GetPlayingTime().toDays(), days + 5);
    EXPECT_EQ(pParty->arenaState, ARENA_STATE_INITIAL);
    EXPECT_EQ(pParty->arenaLevel, ARENA_LEVEL_INVALID);
    game.goToGame();
}

static void openArenaMaster(EngineController &game) {
    game.goToGame();
    ASSERT_TRUE(isCurrentMapArena());
    clickNativeFace(game, 131, SCREEN_NPC_DIALOGUE);
    ASSERT_EQ(speakingNpcId, 501);
    ASSERT_EQ(pNPCStats->pNPCData[501].dialogue_1_evt_id, 704);
    pressTopic(game, DIALOGUE_SCRIPTED_LINE_1);
}

static void startTier(EngineController &game, ArenaLevel tier) {
    openArenaMaster(game);
    ASSERT_EQ(static_cast<GUIWindow_Dialogue *>(pDialogueWindow.get())->displayedDialogueType(), DIALOGUE_ARENA_WELCOME);
    pressTopic(game, static_cast<DialogueId>(84 + std::to_underlying(tier)));
    game.tick(2);
    game.goToGame();
    ASSERT_EQ(pParty->arenaState, ARENA_STATE_FIGHTING);
    ASSERT_EQ(pParty->arenaLevel, tier);
}

static void exitArena(EngineController &game) {
    game.goToGame();
    clickNativeFace(game, 501, SCREEN_CHANGE_LOCATION, pMapTable->GetMapInfo("out02.odm"));
    // The original exit is a direct MoveToMap; transition confirmation is handled only when actually presented.
    if (current_screen_type == SCREEN_INPUT_BLV || current_screen_type == SCREEN_CHANGE_LOCATION) {
        game.pressGuiButton("Transition_Yes");
    }
    if (pGameLoadingUI_ProgressBar->IsActive() || engine->_currentLoadedMapId != pMapTable->GetMapInfo("out02.odm"))
        game.skipLoadingScreen();
    game.tick(3);
    EXPECT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out02.odm"));
}

static void reopenArenaTorchTables(bool fixed, const char *mm7Data) {
    // Startup reads the option and the MM7 folder when it opens the resources, adds the torch to the decoration and
    // sprite frame tables it reads next, and opens games.lod last.
    engine->config->gameplay.FixMM8ArenaTorches.setValue(fixed);
    if (mm7Data)
        ::setenv("ENROTH_MM8_MM7_DATA", mm7Data, 1);
    else
        ::unsetenv("ENROTH_MM8_MM7_DATA");
    MM7_LoadLods();
    SpriteFrameTable frames;
    deserialize(engine->resources()->eventsData("dsft.bin"), &frames, GameTitle::MM8);
    DecorationTable decorations;
    deserialize(engine->resources()->eventsData("ddeclist.bin"), &decorations, GameTitle::MM8);
    engine->resources()->addMM8ArenaTorch(&decorations, &frames);
    *pSpriteFrameTable = std::move(frames);
    *pDecorationTable = std::move(decorations);
    Initialize_GamesLOD_NewLOD();
}

static void faceHallTorch(EngineController &game) {
    // Turns the party, where the transport left it, to look at the torch.
    const Vec3f toTorch = kHallTorch - (pParty->pos + Vec3f(0, 0, pParty->eyeLevel));
    const float degrees = 180 / std::numbers::pi;
    const int yaw = std::lround(std::atan2(toTorch.y, toTorch.x) * degrees);
    const int pitch = std::clamp<int>(std::lround(std::atan2(toTorch.z, toTorch.xy().length()) * degrees), -40, 40);
    game.teleportTo(engine->_currentLoadedMapId, pParty->pos, yaw, pitch); // Camera placement fixture.
}

static int shownTorches() {
    // Placed decorations that resolve to torch01 and aren't hidden.
    return std::ranges::count_if(pLevelDecorations, [](const LevelDecoration &decoration) {
        return !(decoration.uFlags & LEVEL_DECORATION_INVISIBLE) &&
               pDecorationTable->decoration(decoration.uDecorationDescID)->internalName == mm8::arenaTorchName;
    });
}

static std::vector<int> drawnMM7TorchIds() {
    std::vector<int> ids;
    for (int i = 0; i < uNumBillboardsToDraw; ++i) {
        const RenderBillboard &billboard = pBillboardRenderList[i];
        if (billboard.object_pid.type() == OBJECT_Decoration && billboard.sprite &&
            billboard.sprite->name().starts_with(mm8::arenaTorchSpritePrefix))
            ids.push_back(billboard.object_pid.id());
    }
    return ids;
}

GAME_TEST(MM8Arena, AuthoredTransportAndMasterAllTiersNativePoolPrizeAndRepeat) {
    createArenaHero(game);
    engine->config->debug.NoDamage.setValue(true);
    // Progression fixture raises the genuine input-created character, without replacing native map/NPC routes.
    pParty->pCharacters[0].uLevel = 20;
    const auto &rules = mm8::arenaRules();
    for (ArenaLevel tier : {ARENA_LEVEL_PAGE, ARENA_LEVEL_SQUIRE, ARENA_LEVEL_KNIGHT, ARENA_LEVEL_LORD}) {
        enterArenaByNativeTransport(game);
        const size_t oldActors = pActors.size();
        startTier(game, tier);
        const size_t count = pActors.size() - oldActors;
        const int index = std::to_underlying(tier) - 1;
        EXPECT_GE(count, rules.countMinimum[index]);
        EXPECT_LE(count, rules.countMinimum[index] + std::max(0, rules.countRandomRange[index] - 1));
        for (size_t i = oldActors; i < pActors.size(); ++i) {
            const Actor &actor = pActors[i];
            const int id = std::to_underlying(actor.monsterInfo.id);
            ASSERT_GT(id, 0);
            ASSERT_LT(id, rules.excludedMonsters.size());
            EXPECT_FALSE(rules.excludedMonsters[id]);
            EXPECT_NE(actor.monsterInfo.aiType, MONSTER_AI_WIMP);
            EXPECT_GE(actor.monsterInfo.level, tier == ARENA_LEVEL_LORD ? 20 : 10);
            EXPECT_LE(actor.monsterInfo.level, tier == ARENA_LEVEL_PAGE ? 20 : tier == ARENA_LEVEL_SQUIRE ? 30 : 40);
            EXPECT_EQ(actor.initialPosition, rules.placements[i - oldActors].toFloat());
            EXPECT_EQ(actor.monsterInfo.treasureDropChance, 0);
            EXPECT_EQ(actor.monsterInfo.goldDiceRolls, 0);
            EXPECT_EQ(actor.group, 1);
        }
        openArenaMaster(game); // Unfinished fight sends the party back, not a premature prize.
        game.goToGame();
        EXPECT_EQ(pParty->arenaState, ARENA_STATE_FIGHTING);
        // Aggregate state fixture: this case verifies settlement for all tiers, not four end-to-end combats.
        for (Actor &actor : pActors)
            actor.aiState = Dead;
        const uint8_t wins = pParty->uNumArenaWins[tier];
        const uint32_t gold = pParty->uNumGold;
        openArenaMaster(game);
        EXPECT_EQ(pParty->arenaState, ARENA_STATE_WON);
        EXPECT_EQ(pParty->arenaLevel, ARENA_LEVEL_INVALID);
        EXPECT_EQ(pParty->uNumArenaWins[tier], static_cast<uint8_t>(wins + 1));
        EXPECT_EQ(static_cast<uint32_t>(pParty->uNumGold), gold + 20u * rules.rewardMultipliers[index]);
        EXPECT_TRUE(pParty->pCharacters[0]._achievedAwardsBits[static_cast<AwardId>(46 + index)]);
        const int received = pParty->uNumGold;
        openArenaMaster(game);
        EXPECT_EQ(static_cast<GUIWindow_Dialogue *>(pDialogueWindow.get())->displayedDialogueType(), DIALOGUE_ARENA_ALREADY_WON);
        EXPECT_EQ(pParty->uNumGold, received);
        EXPECT_EQ(pParty->uNumArenaWins[tier], static_cast<uint8_t>(wins + 1));
        exitArena(game);
    }
}

GAME_TEST(MM8Arena, WalkingHomeFromTheArenaTakesFiveDaysOfFood) {
    // Leaving the Arena took no time, so the party came home with its wounds and all its food.
    for (int food : {5, 4}) {
        SCOPED_TRACE(food);
        test.prepareForNextTest();
        createArenaHero(game);
        engine->config->debug.NoDamage.setValue(true); // Ravenshore's monsters can't wound the party on arrival.
        enterArenaByNativeTransport(game);
        pParty->SetFood(food);
        pParty->pCharacters[0].health = 1;
        auto mapTape = tapes.map();
        auto dayTape = tapes.custom([] { return pParty->GetPlayingTime().toDays(); });
        auto foodTape = tapes.food();
        auto healedTape = charTapes.custom(0, [](const Character &character) { return character.health == character.GetMaxHealth(); });
        auto conditionTape = charTapes.condition(0);
        test.startTaping();
        game.tick(); // Record the party before it leaves.
        exitArena(game);
        test.stopTaping();
        EXPECT_EQ(mapTape, tape(pMapTable->GetMapInfo("d42.blv"), pMapTable->GetMapInfo("out02.odm")));
        EXPECT_EQ(dayTape.delta(), 5);
        EXPECT_EQ(foodTape, tape(food, 0));
        EXPECT_EQ(healedTape, tape(false, true));
        if (food == 5)
            EXPECT_EQ(conditionTape, tape(CONDITION_GOOD)); // Five rations last the five days.
        else
            EXPECT_EQ(conditionTape, tape(CONDITION_GOOD, CONDITION_WEAK));
    }
}

GAME_TEST(MM8Arena, OneRemainingNativeEnemyDiesThroughOrdinaryAttackBeforePrize) {
    createArenaHero(game);
    engine->config->debug.NoDamage.setValue(true);
    enterArenaByNativeTransport(game);
    startTier(game, ARENA_LEVEL_PAGE);
    ASSERT_FALSE(pActors.empty());
    // Combat fixture softens one real generated enemy. Other enemies are explicit aggregate setup, not a claim
    // that a synthetic death state demonstrates combat. The final live enemy still needs real attack/HP/Die logic.
    for (size_t i = 1; i < pActors.size(); ++i)
        pActors[i].aiState = Dead;
    Actor &target = pActors[0];
    target.hp = 1;
    target.monsterInfo.hp = 1;
    target.monsterInfo.ac = 0;
    target.monsterInfo.level = 1;
    target.monsterInfo.movementType = MONSTER_MOVEMENT_TYPE_STATIONARY;
    pParty->pCharacters[0].setSkillValue(SKILL_SWORD, CombinedSkillValue(60, MASTERY_GRANDMASTER));
    // Geometry fixture only: aim at the generated actor's actual center from a melee-distance approach.
    // A level camera100 units away can put that center behind the HUD, especially for a short native monster.
    bool visible = false;
    for (const Vec3f offset : {Vec3f(-240, 0, 0), Vec3f(0, -240, 0), Vec3f(240, 0, 0), Vec3f(0, 240, 0)}) {
        const int yaw = std::lround(std::atan2(-offset.y, -offset.x) * 180 / std::numbers::pi);
        game.teleportTo(engine->_currentLoadedMapId, target.pos + offset, yaw);
        const Vec3f eye = pParty->pos + Vec3f(0, 0, pParty->eyeLevel);
        const Vec3f delta = target.pos + Vec3f(0, 0, target.height / 2.0f) - eye;
        const int aimedYaw = std::lround(std::atan2(delta.y, delta.x) * 180 / std::numbers::pi);
        const int aimedPitch = std::clamp<int>(std::lround(std::atan2(delta.z, delta.xy().length()) * 180 / std::numbers::pi), -40, 40);
        game.teleportTo(engine->_currentLoadedMapId, pParty->pos, aimedYaw, aimedPitch);
        try {
            game.pointMouseAtActor(target.id);
            visible = true;
            break;
        } catch (const Exception &) {
            // Native walls/corpses can occlude one approach. The remaining enemy itself is never moved/replaced.
        }
    }
    ASSERT_TRUE(visible) << "Could not aim at actual Arena actor " << target.id << " height " << target.height;
    ASSERT_TRUE(target.CanAct());
    ASSERT_FALSE(mm8::arenaFightComplete(pActors));
    for (int attempt = 0; attempt < 30 && target.CanAct(); ++attempt) {
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick(32);
    }
    for (int frame = 0; frame < 300 && target.aiState == Dying; ++frame)
        game.tick();
    EXPECT_LE(target.hp, 0);
    EXPECT_FALSE(target.CanAct());
    EXPECT_EQ(target.aiState, Dead);
    ASSERT_TRUE(mm8::arenaFightComplete(pActors));
    openArenaMaster(game);
    EXPECT_EQ(pParty->arenaState, ARENA_STATE_WON);
    EXPECT_EQ(pParty->uNumArenaWins[ARENA_LEVEL_PAGE], 1);
}

GAME_TEST(MM8Arena, StaleTierCapacityAndMissingResourceDoNotChangeFightOrRandomness) {
    createArenaHero(game);
    enterArenaByNativeTransport(game);
    openArenaMaster(game);
    const auto rng = application->component<EngineRandomComponent>()->captureGameplayState();
    const size_t actors = pActors.size();
    const Vec3f position = pParty->pos;
    pActors.resize(mm8::arenaRules().actorLimit); // Temporary capacity fixture; never tick/render synthetic entries.
    EXPECT_THROW((void) completeMM8ArenaSelection(DIALOGUE_ARENA_SELECT_PAGE, &pNPCStats->pNPCData[501]), Exception);
    pActors.resize(actors);
    EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), rng);
    EXPECT_EQ(pActors.size(), actors);
    EXPECT_EQ(pParty->pos, position);
    EXPECT_EQ(pParty->arenaState, ARENA_STATE_INITIAL);
    const auto &rules = mm8::arenaRules();
    MonsterInfo *bad = nullptr;
    for (size_t id = 1; id < rules.excludedMonsters.size(); ++id) {
        auto &candidate = pMonsterStats->infos[static_cast<MonsterId>(id)];
        if (!rules.excludedMonsters[id] && candidate.aiType != MONSTER_AI_WIMP && candidate.level == 2) {
            bad = &candidate;
            break;
        }
    }
    ASSERT_NE(bad, nullptr);
    const auto original = *bad;
    ScopeGuard restoreMonster([&] { *bad = original; });
    bad->specialAbilityType = MONSTER_SPECIAL_ABILITY_SUMMON;
    bad->field_3C_some_special_attack = 9999;
    EXPECT_THROW((void) completeMM8ArenaSelection(DIALOGUE_ARENA_SELECT_PAGE, &pNPCStats->pNPCData[501]), Exception);
    *bad = original;
    EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), rng);
    EXPECT_EQ(pActors.size(), actors);
    EXPECT_EQ(pParty->arenaState, ARENA_STATE_INITIAL);
    const auto portrait = pNPCStats->pNPCData[501].portraitId;
    ScopeGuard restorePortrait([&] { pNPCStats->pNPCData[501].portraitId = portrait; });
    ++pNPCStats->pNPCData[501].portraitId;
    EXPECT_FALSE(completeMM8ArenaSelection(DIALOGUE_ARENA_SELECT_PAGE, &pNPCStats->pNPCData[501]));
    pNPCStats->pNPCData[501].portraitId = portrait;
    game.goToGame();
    game.runGameRoutine([&] {
        selectNPCDialogueOption(DIALOGUE_ARENA_SELECT_LORD); // Queued old payload after the NPC window was retired.
        selectHouseNPCDialogueOption(DIALOGUE_ARENA_SELECT_PAGE); // Must not index a stale house or downcast a menu.
    });
    EXPECT_EQ(pParty->arenaState, ARENA_STATE_INITIAL);
    EXPECT_EQ(pActors.size(), actors);
    EXPECT_EQ(application->component<EngineRandomComponent>()->captureGameplayState(), rng);
}

GAME_TEST(MM8Arena, FifthAdditionalMemberReceivesAwardWhileInactiveNativeBodyDoesNot) {
    createArenaHero(game);
    game.goToGame();
    // Explicit storage/membership fixture. No manifest or campaign admission claim: the ordinary Arena UI must
    // operate on occupied retained identities, including an already validated additional body beyond native50.
    Character extra = pParty->pCharacters[0];
    extra.name = "Arena additional body fixture";
    const std::array<MM8ForkCharacterBinding, 1> bindings = {{{"test:arena-extra", "test:definition", 1, 50}}};
    pParty->pCharacters = pParty->pCharacters.withMM8AdditionalCharacters(std::span(&extra, 1), bindings, std::array<uint8_t, 1>{0});
    for (size_t i : {2u, 17u, 49u})
        pParty->pCharacters.rosterAt(i) = pParty->pCharacters.rosterAt(0);
    game.runGameRoutine([] {
        pParty->pCharacters.setActiveRosterIds(std::array<size_t, 5>{0, 2, 17, 49, 50});
        pParty->setActiveCharacterIndex(0);
        // This explicit membership fixture must initialize the same portrait cache ordinary recruitment fills.
        for (size_t slot = 0; slot < pParty->pCharacters.size(); ++slot)
            GameUI_ReloadPlayerPortraits(slot, pParty->pCharacters[slot].uCurrentFace);
    });
    engine->config->debug.NoDamage.setValue(true);
    enterArenaByNativeTransport(game);
    startTier(game, ARENA_LEVEL_SQUIRE);
    for (Actor &actor : pActors)
        actor.aiState = Dead; // Explicit settlement fixture, independent from the separate actual-attack control.
    const auto inactive = pParty->pCharacters.rosterAt(1)._achievedAwardsBits;
    openArenaMaster(game);
    for (const Character &member : pParty->pCharacters)
        EXPECT_TRUE(member._achievedAwardsBits[static_cast<AwardId>(47)]);
    EXPECT_EQ(pParty->pCharacters.rosterAt(1)._achievedAwardsBits, inactive);
    EXPECT_EQ(pParty->pCharacters.rosterSize(), 51u);
    EXPECT_EQ(pParty->pCharacters.mm8BindingForRoster(50).instanceId, "test:arena-extra");
    EXPECT_FALSE(pParty->pCharacters.mm8FirstHirePaid(50));
}

GAME_TEST(MM8Arena, ActualCombatDefeatLeavesArenaThroughNativeWeekAndRespawn) {
    createArenaHero(game);
    enterArenaByNativeTransport(game);
    startTier(game, ARENA_LEVEL_PAGE);
    pParty->_questBits.set(static_cast<QuestBit>(93));
    const int deaths = pParty->uNumDeaths;
    const Time time = pParty->GetPlayingTime();
    const auto wins = pParty->uNumArenaWins;
    // Explicit strong-enemy fixture, following the ordinary melee damage/CanAct/party-death route.
    // No party health, conditions or GAME_STATE_PARTY_DIED is injected.
    Actor *killer = game.spawnMonster(pParty->pos + Vec3f(100, 0, 0), static_cast<MonsterId>(1), SPAWN_STATIONARY);
    ASSERT_NE(killer, nullptr);
    killer->monsterInfo.aiType = MONSTER_AI_NORMAL;
    killer->monsterInfo.level = 255;
    killer->monsterInfo.attack1Type = DAMAGE_PHYSICAL;
    killer->monsterInfo.attack1DamageDiceRolls = 100;
    killer->monsterInfo.attack1DamageDiceSides = 255;
    killer->monsterInfo.attack1DamageBonus = 255;
    killer->monsterInfo.attack1MissileType = MONSTER_PROJECTILE_NONE;
    killer->monsterInfo.attack2Chance = 0;
    killer->monsterInfo.specialAttackType = SPECIAL_ATTACK_NONE;
    killer->monsterInfo.spell1UseChance = 0;
    killer->monsterInfo.spell2UseChance = 0;
    killer->monsterInfo.recoveryTime = 16_ticks;
    for (int frame = 0; frame < 1800; ++frame) {
        if (pParty->uNumDeaths == deaths + 1 && engine->_currentLoadedMapId == pMapTable->GetMapInfo("out02.odm") &&
            current_screen_type == SCREEN_GAME && !pGameLoadingUI_ProgressBar->IsActive() && !(engineFlags & ENGINE_SKIP_NEXT_USER_INPUT))
            break;
        if (current_screen_type == SCREEN_NPC_DIALOGUE)
            game.goToGame();
        game.tick();
    }
    EXPECT_EQ(pParty->uNumDeaths, deaths + 1);
    EXPECT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out02.odm"));
    EXPECT_GE(pParty->GetPlayingTime() - time, Duration::fromDays(7));
    EXPECT_EQ(pParty->uNumGold, 0);
    EXPECT_EQ(pParty->uNumArenaWins, wins);
    EXPECT_EQ(pParty->arenaState, ARENA_STATE_INITIAL);
    EXPECT_EQ(pParty->arenaLevel, ARENA_LEVEL_INVALID);
    EXPECT_TRUE(pParty->pCharacters[0]._achievedAwardsBits[static_cast<AwardId>(43)]);
}

static void manualSave(EngineController &game) {
    game.goToGame();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_SaveGame");
    game.tick(3);
    ASSERT_EQ(current_screen_type, SCREEN_SAVEGAME);
    game.pressGuiButton("SaveMenu_Save");
    game.tick(3);
    game.pressAndReleaseKey(PlatformKey::KEY_A);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick(8);
}

GAME_TEST(MM8Arena, DISABLED_NativeProfileRefusal) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    createArenaHero(game);
    manualSave(game);
    ASSERT_TRUE(ufs->exists("saves/save000.mm8"));
    const std::string primary(ufs->read("saves/save000.mm8").str());
    enterArenaByNativeTransport(game);
    ASSERT_TRUE(isCurrentMapArena());
    const std::string autosave(ufs->read("saves/autosave.mm8").str());
    const auto receipt = retainMM8SessionPacket(*pParty);
    ASSERT_TRUE(receipt);
    const int rotation = engine->config->gameplay.QuickSavesCount.value();
    game.pressAndReleaseKey(PlatformKey::KEY_F5);
    game.tick(3);
    EXPECT_EQ(engine->config->gameplay.QuickSavesCount.value(), rotation);
    EXPECT_FALSE(ufs->exists("saves/quicksave0.mm8"));
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick(2);
    game.pressGuiButton("GameMenu_SaveGame");
    game.tick(3);
    EXPECT_EQ(current_screen_type, SCREEN_MENU); // Actual manual UI refuses before opening a Save window.
    game.goToGame();
    game.runGameRoutine([&] {
        EXPECT_FALSE(mm8::saveSession("save000.mm8", "Arena refuses", mm8::SessionSaveBoundary::BeforeTransition));
        autoSave(); // The normal automatic request also refuses the Arena.
    });
    EXPECT_EQ(ufs->read("saves/save000.mm8").str() == primary, true);
    EXPECT_EQ(ufs->read("saves/autosave.mm8").str() == autosave, true);
    requireMM8ImportedSessionPacket(*pParty, *receipt);
    EXPECT_TRUE(isCurrentMapArena());
    EXPECT_EQ(pParty->arenaState, ARENA_STATE_INITIAL);
}

GAME_TEST(MM8Arena, DISABLED_LeavingSaysNothingAboutSaving) {
    // Leaving the Arena by its exit said "No saving in the Arena", though the player never asked to save.
    ASSERT_TRUE(mm8::startupSessionProfile());
    createArenaHero(game);
    enterArenaByNativeTransport(game);
    auto map = tapes.map();
    auto status = tapes.statusBar();
    auto autosave = tapes.custom([] { return std::hash<std::string_view>{}(ufs->read("saves/autosave.mm8").str()); });
    test.startTaping();
    exitArena(game);
    EXPECT_EQ(map, tape(pMapTable->GetMapInfo("d42.blv"), pMapTable->GetMapInfo("out02.odm")));
    EXPECT_MISSES(status, localization->str(LSTR_NO_SAVING_IN_THE_ARENA));
    EXPECT_EQ(autosave.size(), 1); // The autosave from the ride in stays as it was.
}

GAME_TEST(MM8Arena, WallTorchesBurnWithMM7Art) {
    // The Arena's hidden wall torches should burn orange and let the party walk through them.
    const char *named = std::getenv("ENROTH_MM8_MM7_DATA");
    if (!named || !*named)
        GTEST_SKIP() << "ENROTH_MM8_MM7_DATA must name an original MM7 installation";
    const std::string mm7(named);
    const bool coloredLights = engine->config->graphics.ColoredLights.value();
    engine->config->graphics.ColoredLights.setValue(true);
    MM_AT_SCOPE_EXIT({
        engine->config->graphics.ColoredLights.setValue(coloredLights);
        test.prepareForNextTest(); // Leave the Arena before its tables are replaced.
        reopenArenaTorchTables(true, mm7.c_str());
    });
    struct Case { bool fixed; bool mm7; bool startup = false; };
    for (const Case &c : {Case{true, true, true}, Case{false, true}, Case{true, false}}) { // Startup's tables last until the first reopen.
        SCOPED_TRACE(fmt::format("fixed {}, MM7 data {}, startup tables {}", c.fixed, c.mm7, c.startup));
        test.prepareForNextTest();
        if (!c.startup)
            reopenArenaTorchTables(c.fixed, c.mm7 ? mm7.c_str() : nullptr);
        createArenaHero(game);
        enterArenaByNativeTransport(game);
        const Vec3f arrival = pParty->pos;
        faceHallTorch(game);
        auto lights = tapes.custom([] { return pStationaryLightsStack->uNumLightsActive; });
        auto orangeLights = tapes.custom([] {
            auto active = std::span(pStationaryLightsStack->pLights).first(pStationaryLightsStack->uNumLightsActive);
            return static_cast<int>(std::ranges::count_if(active, [](const StationaryLight &light) {
                return light.uLightColor == Color(255, 128, 0) && light.uRadius == 512;
            }));
        });
        auto shown = tapes.custom([] { return shownTorches(); });
        auto drawn = tapes.custom([] { return !drawnMM7TorchIds().empty(); });
        test.startTaping();
        game.tick();
        test.stopTaping();
        const bool lit = c.fixed && c.mm7;
        EXPECT_EQ(lights, tape(lit ? 31u : 0u));
        EXPECT_EQ(orangeLights, tape(lit ? 31 : 0));
        EXPECT_EQ(shown, tape(lit ? 31 : 0));
        EXPECT_EQ(drawn, tape(lit));

        auto texts = tapes.allGUIWindowsText();
        test.startTaping();
        game.tick();
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
        ASSERT_EQ(current_screen_type, SCREEN_MENU);
        game.pressGuiButton("GameMenu_SessionMods");
        game.tick(2); // The pause menu handles its message after the first draw.
        ASSERT_NE(pGUIWindow_CurrentMenu, nullptr);
        ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_MM7_SESSION_MODS);
        EXPECT_CONTAINS(texts.back(), std::string("Arena torches: ") + (lit ? "On" : c.fixed ? "Needs MM7 art" : "Off"));
        test.stopTaping();
        game.goToGame();

        if (!lit)
            continue;

        ASSERT_GT(pLevelDecorations.size(), 29u);
        LevelDecoration &torch = pLevelDecorations[29];
        ASSERT_EQ(torch.vPosition, kHallTorch);
        ASSERT_EQ(pDecorationTable->decoration(torch.uDecorationDescID)->internalName, mm8::arenaTorchName);
        ASSERT_FALSE(torch.uFlags & LEVEL_DECORATION_INVISIBLE);
        game.teleportTo(engine->_currentLoadedMapId, arrival, 0);
        // The wall prevents crossing the authored center, so use the aisle beside the transport arrival.
        const Vec3f torchSpot = arrival + Vec3f(96, 0, 0);
        MM_AT_SCOPE_EXIT(torch.vPosition = kHallTorch);
        torch.vPosition = torchSpot;
        auto passedTorch = tapes.custom([torchSpot] { return pParty->pos.x > torchSpot.x; });
        auto onCourse = tapes.custom([torchSpot] { return pParty->pos.y == torchSpot.y; });
        test.startTaping();
        game.tick();
        game.pressKey(PlatformKey::KEY_UP);
        for (int frame = 0; frame < 8 && !passedTorch.back(); ++frame)
            game.tick();
        game.releaseKey(PlatformKey::KEY_UP);
        test.stopTaping();
        EXPECT_EQ(passedTorch, tape(false, true));
        EXPECT_EQ(onCourse, tape(true));
    }
}

GAME_TEST(MM8Arena, DISABLED_WallTorchCapture) {
    const char *capture = std::getenv("ENROTH_MM8_ARENA_TORCH_CAPTURE");
    ASSERT_NE(capture, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(capture));
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    ASSERT_FALSE(application->window()->isVisible());
    ASSERT_TRUE(engine->resources()->hasMM8ArenaTorch()); // ENROTH_MM8_MM7_DATA names an original MM7 installation.
    createArenaHero(game);
    ASSERT_NO_FATAL_FAILURE(enterArenaByNativeTransport(game));
    const Vec3f stand(3310, 3380, 0);
    ASSERT_TRUE(hasIndoorFloor(stand));
    game.teleportTo(engine->_currentLoadedMapId, stand, 294, 24);
    auto drawn = tapes.custom(drawnMM7TorchIds);
    test.startTaping();
    game.tick();
    test.stopTaping();
    ASSERT_NE(drawn.size(), 0u);
    for (int torch : {26, 29, 30})
        EXPECT_TRUE(std::ranges::contains(drawn.back(), torch)) << "Decoration " << torch;
    const auto frame = drawOffscreenGameFrame(game);
    EXPECT_EQ(frame.size(), Sizei(640, 480));
    writeOffscreenCapture(capture, frame);
}
