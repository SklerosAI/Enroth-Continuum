#include <array>
#include <bit>
#include <cassert>
#include <cstdint>
#include <cmath>
#include <cstring>
#include <string>
#include <algorithm>
#include <memory>
#include <optional>
#include <span>
#include <unordered_set>
#include <vector>

#include "Engine/Engine.h"
#include "Engine/MM8/MM8SpecialJump.h"
#include "Engine/MM8/MM8RegenerationRules.h"

#include "Engine/EngineGlobals.h"
#include "Engine/MM8/MM8HazardRules.h"
#include "Engine/MM8/MM8SessionRestore.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/MM8/MM8SessionPack.h"
#include "Engine/MM8/MM8TravelDeparture.h"
#include "GUI/UI/MM8Paperdoll.h"
#include "Engine/Snapshots/MM8NpcResources.h"
#include "Engine/MM8/MM8Portraits.h"
#include "Engine/MM8/MM8CustomRecruits.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8ClassForms.h"
#include "Engine/MM8/MM8CombatRules.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/Interaction.h"
#include "Engine/AssetsManager.h"

#include "Engine/Evt/Processor.h"
#include "Engine/Graphics/Camera.h"
#include "Engine/Graphics/DecalBuilder.h"
#include "Engine/Tables/DecorationTable.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Graphics/Lighting.h"
#include "Engine/Graphics/LightsStack.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/BspRenderer.h"
#include "Engine/Graphics/Overlays.h"
#include "Engine/Graphics/ParticleEngine.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/Tables/TextureFrameTable.h"
#include "Engine/Graphics/Viewport.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/Graphics/Weather.h"
#include "Engine/Graphics/TurnBasedOverlay.h"
#include "Engine/Localization.h"
#include "Engine/mm7_data.h"
#include "Engine/Mods/PrivateMods.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Tables/ObjectTable.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Objects/NPC.h"
#include "Engine/Objects/MonsterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/PartyPlacement.h"
#include "Engine/Random/Random.h"
#include "Engine/SaveLoad.h"
#include "Engine/Snapshots/TableSerialization.h"
#include "Engine/SpellFxRenderer.h"
#include "Engine/Spells/CastSpellInfo.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Spells/MM6SpellRules.h"
#include "Engine/Spells/MM8SpellData.h"
#include "Engine/Spells/MM8RacialSpells.h"
#include "Engine/MM8/MM8WorldSource.h"
#include "Engine/Tables/AwardTable.h"
#include "Engine/Tables/ChestTable.h"
#include "Engine/Tables/HouseTable.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/IconFrameTable.h"
#include "Engine/Tables/OverlayTable.h"
#include "Engine/Tables/PortraitFrameTable.h"
#include "Engine/Tables/TileTable.h"
#include "Engine/Tables/HostilityTable.h"
#include "Engine/Tables/HistoryTable.h"
#include "Engine/Tables/AutonoteTable.h"
#include "Engine/Tables/QuestTable.h"
#include "Engine/Tables/TransitionTable.h"
#include "Engine/Tables/MerchantTable.h"
#include "Engine/Tables/MessageScrollTable.h"
#include "Engine/Timer.h"
#include "Engine/TurnEngine/TurnEngine.h"
#include "Engine/AttackList.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/MapEnumFunctions.h"
#include "Engine/MM6/MM6ArtifactBonus.h"
#include "Engine/MM6/MM6ArtifactEffects.h"
#include "Engine/MM6/MM6ScreenOverlays.h"
#include "Engine/MM6/MM6CreationRules.h"
#include "Engine/MM6/MM6Executable.h"
#include "Engine/MM6/MM6ChestMapLoadRoute.h"
#include "Engine/MM6/MM6Finale.h"
#include "Engine/MM6/MM6NewDay.h"
#include "Engine/MM6/MM6PostMapGeneratedNpcLinks.h"
#include "Engine/MM6/MM6NativeActorNpcPolicy.h"
#include "Engine/MM6/MM6PreEventCheckpointForTest.h"
#include "Engine/MM6/MM6EventRuntimeRestoreForTest.h"
#include "Engine/MM6/MM6V3PreEventReplayForTest.h"
#include "Engine/MM6/MM6V5PreEventActorReplayForTest.h"
#include "Engine/MM6/MM6V5PreEventDecorationReplayForTest.h"
#include "Engine/MM6/MM6V5PreEventSpriteReplayForTest.h"
#include "Engine/MM6/MM6V5FirstMapLoadAttempt.h"
#include "Engine/MM6/MM6SessionSave.h"
#include "Engine/MM6/MM6MapTransition.h"
#include "Engine/MM8/MM8Executable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Resources/LOD.h"

#include "GUI/GUIProgressBar.h"
#include "GUI/GUIWindow.h"
#include "GUI/MM6HudLayout.h"
#include "GUI/UI/MM8FortunesTurn.h"
#include "GUI/UI/MM8Hud.h"
#include "GUI/UI/UIStatusBar.h"
#include "GUI/UI/UIPopup.h"
#include "GUI/UI/UIMonsterLoot.h"
#include "GUI/UI/UIMessageScroll.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/Overlay/OverlaySystem.h"

#include "Media/Audio/AudioPlayer.h"
#include "Media/Audio/SoundList.h"
#include "Media/MediaPlayer.h"

#include "Io/Mouse.h"

#include "Library/Logger/Logger.h"
#include "Library/BuildInfo/BuildInfo.h"
#include "Library/Platform/Application/PlatformApplication.h"

#include "Utility/String/Transformations.h"
#include "Utility/Exception.h"
#include "Utility/ScopeGuard.h"

/*

static bool b = false;
static UIAnimation torchA;
static UIAnimation torchB;
static UIAnimation torchC;
if (!b)
{
torchA.icon = pIconsFrameTable->GetIcon("torchA");
torchA.uAnimTime = 0;
torchA.uAnimLength = torchA.icon->GetAnimLength();

torchB.icon = pIconsFrameTable->GetIcon("torchB");
torchB.uAnimTime = 0;
torchB.uAnimLength = torchB.icon->GetAnimLength();

torchC.icon = pIconsFrameTable->GetIcon("torchC");
torchC.uAnimTime = 0;
torchC.uAnimLength = torchC.icon->GetAnimLength();

b = true;
}

auto icon = pIconsFrameTable->GetFrame(torchA.icon->id, GetTickCount()/2);
render->DrawTextureNew(64 / 640.0f, 48 / 480.0f, icon->texture);

icon = pIconsFrameTable->GetFrame(torchB.icon->id, GetTickCount() / 2);
render->DrawTextureNew((64 + torchA.icon->texture->GetWidth())/ 640.0f, 48
/ 480.0f, icon->texture);

icon = pIconsFrameTable->GetFrame(torchC.icon->id, GetTickCount() / 2);
render->DrawTextureNew((64 + torchA.icon->texture->GetWidth() +
torchB.icon->texture->GetWidth()) / 640.0f, 48 / 480.0f, icon->texture);

*/

Engine *engine;
GameState uGameState;

void Engine::drawWorld() {
    engine->SetSaturateFaces(pParty->checkPartyPerceptionAgainstCurrentMap());

    pCamera3D->_viewPitch = pParty->_viewPitch;
    pCamera3D->_viewYaw = pParty->_viewYaw;
    pCamera3D->vCameraPos.x = pParty->pos.x - pParty->_yawGranularity * cosf(2 * M_PI * pParty->_viewYaw / 2048.0);
    pCamera3D->vCameraPos.y = pParty->pos.y - pParty->_yawGranularity * sinf(2 * M_PI * pParty->_viewYaw / 2048.0);
    pCamera3D->vCameraPos.z = pParty->pos.z + pParty->eyeLevel;  // 193, but real 353

    pCamera3D->CalculateRotations(pParty->_viewYaw, pParty->_viewPitch);
    pCamera3D->CreateViewMatrixAndProjectionScale();
    pCamera3D->BuildViewFrustum();

    if (pMovie_Track) {
        /*if ( !render->pRenderD3D )
        {
        render->BeginScene3D();
        pMouse->DrawCursorToTarget();
        render->DrawBillboards_And_MaybeRenderSpecialEffects_And_EndScene();
        }*/
    } else {
        render->BeginScene3D();

        // if ( !render->pRenderD3D )
        // pMouse->DrawCursorToTarget();
        if (!PauseGameDrawing()) {
            if (uCurrentlyLoadedLevelType == LEVEL_INDOOR) {
                pIndoor->Draw();
            } else {
                assert(uCurrentlyLoadedLevelType == LEVEL_OUTDOOR);
                render->uFogColor = GetLevelFogColor();
                pOutdoor->Draw();
            }

            decal_builder->DrawBloodsplats();
        }
        render->DrawBillboards_And_MaybeRenderSpecialEffects_And_EndScene();
    }
}

void Engine::drawOverlay() {
    _overlaySystem.drawOverlays();
}

void Engine::drawHUD() {
    // 2d from now on
    render->BeginScene2D();

    DrawGUI();
    GUI_UpdateWindows();
    pParty->updateCharactersAndHirelingsEmotions();

    // mouse->DrawPickedItem();
    mouse->DrawCursor();
}

//----- (0044103C) --------------------------------------------------------
void Engine::Draw() {
    drawWorld();
    drawHUD();
    render->flushAndScale();
    drawOverlay();
    render->swapBuffers();
}


void Engine::DrawGUI() {
    render->ResetUIClipRect();

    if (gameTitle() == GameTitle::MM8) {
        drawMM8Hud();
        drawMM8PortraitSparkles();
    } else {
        GameUI_DrawRightPanelFrames();
        _statusBar->draw();

        if (!pMovie_Track && uGameState != GAME_STATE_CHANGE_LOCATION) {  // ! pVideoPlayer->pSmackerMovie)
            GameUI_DrawMinimap(gameTitle() == GameTitle::MM6 ? mm6HudMinimapRect : Recti(488, 16, 137, 117), viewparams->uMinimapZoom);
        }

        GameUI_DrawPartySpells();
        GameUI_DrawHiredNPCs();

        GameUI_DrawPortraits();
        GameUI_DrawLifeManaBars();
        GameUI_DrawCharacterSelectionFrame();
        if (_44100D_should_alter_right_panel()) GameUI_DrawRightPanel();
    }

    if (!pMovie_Track) {
        if (gameTitle() == GameTitle::MM6) {
            mm6::drawScreenOverlays();
        } else if (gameTitle() == GameTitle::MM7) {
            std::array<Pointi, 4> positions;
            for (int i = 0; i < positions.size(); i++)
                positions[i] = {pPlayerPortraitsXCoords_For_PlayerBuffAnimsDrawing[i], 385};
            spell_fx_renedrer->DrawPlayerBuffAnims(positions);
        }
        turnBasedOverlay.draw();
        if (gameTitle() != GameTitle::MM8)
            GameUI_DrawTorchlightAndWizardEye(); // MM8 shows torch light and wizard eye in its buff panels.
    }

    // TODO(captainurist): function-local statics, move the FPS counter state into Engine.
    static bool render_framerate = false;
    static float framerate = 0.0f;
    static unsigned frames_this_second = 0;
    static unsigned last_frame_time = platform->tickCount();
    static unsigned framerate_time_elapsed = 0;

    if (current_screen_type == SCREEN_GAME &&
        uCurrentlyLoadedLevelType == LEVEL_OUTDOOR)
        pWeather->Draw();  // Ritor1: my include

    // while(GetTickCount() - last_frame_time < 33 );//FPS control
    unsigned frame_dt = platform->tickCount() - last_frame_time;
    last_frame_time = platform->tickCount();
    framerate_time_elapsed += frame_dt;
    if (framerate_time_elapsed >= 1000) {
        framerate = frames_this_second * (1000.0f / framerate_time_elapsed);

        framerate_time_elapsed = 0;
        frames_this_second = 0;
        render_framerate = true;
    }

    ++frames_this_second;

    if (engine->config->debug.ShowFPS.value()) {
        if (render_framerate) {
            GUIWindow::DrawText(assets->pFontArrus.get(), {494, 0}, colorTable.White, fmt::format("FPS: {: .4f}", framerate), pPrimaryWindow->frameRect);
        }

        GUIWindow::DrawText(assets->pFontArrus.get(), {300, 0}, colorTable.White, fmt::format("DrawCalls: {}", render->drawcalls), pPrimaryWindow->frameRect);
        render->drawcalls = 0;


        int debug_info_offset = 16;
        GUIWindow::DrawText(assets->pFontArrus.get(), {16, debug_info_offset}, colorTable.White,
                                 fmt::format("Party position:         {:.2f} {:.2f} {:.2f}", pParty->pos.x, pParty->pos.y, pParty->pos.z), pPrimaryWindow->frameRect);
        debug_info_offset += 16;

        GUIWindow::DrawText(assets->pFontArrus.get(), {16, debug_info_offset}, colorTable.White,
                                 fmt::format("Party yaw/pitch:     {} {}", pParty->_viewYaw, pParty->_viewPitch), pPrimaryWindow->frameRect);
        debug_info_offset += 16;

        if (uCurrentlyLoadedLevelType == LEVEL_INDOOR) {
            int sector_id = pBLVRenderParams->uPartySectorID;
            GUIWindow::DrawText(assets->pFontArrus.get(), { 16, debug_info_offset }, colorTable.White,
                                     fmt::format("Party Sector ID:       {}/{} ({})\n", sector_id, pIndoor->sectors.size(), pBLVRenderParams->uPartyEyeSectorID), pPrimaryWindow->frameRect);
            debug_info_offset += 16;
        }

        std::string floor_level_str;

        if (uGameState == GAME_STATE_CHANGE_LOCATION) {
            floor_level_str = "Loading Level!";
        } else if (uCurrentlyLoadedLevelType == LEVEL_INDOOR) {
            int uFaceID;
            int sector_id = pBLVRenderParams->uPartySectorID;
            float floor_level = BLV_GetFloorLevel(pParty->pos/* + Vec3f(0,0,40) */, sector_id, &uFaceID);
            floor_level_str = fmt::format("BLV_GetFloorLevel: {}   face_id {}\nNodes: {}, Faces: {} ({}), Sectors: {}\n",
                                          floor_level, uFaceID, pBspRenderer->num_nodes, pBspRenderer->num_faces,
                                          pBLVRenderParams->uNumFacesRenderedThisFrame, pBspRenderer->uNumVisibleNotEmptySectors);
        } else if (uCurrentlyLoadedLevelType == LEVEL_OUTDOOR) {
            bool on_water = false;
            int floor_face_id;
            float floor_level = ODM_GetFloorLevel(pParty->pos, &on_water, &floor_face_id);
            floor_level_str = fmt::format(
                "ODM_GetFloorLevel: {}   on_water: {}  on: {}\n",
                floor_level, on_water ? "true" : "false",
                floor_face_id == -1
                    ? "---"
                    : fmt::format("Face={}", floor_face_id)
            );
        }

        GUIWindow::DrawText(assets->pFontArrus.get(), {16, debug_info_offset}, colorTable.White, floor_level_str, pPrimaryWindow->frameRect);
    }
}

//----- (0047A815) --------------------------------------------------------
void Engine::DrawParticles() {
    particle_engine->Draw();
}

void Engine::StackPartyTorchLight() {
    int TorchLightDistance = engine->config->graphics.TorchlightDistance.value();
    // TODO(pskelton): set this on level load
    if (uCurrentlyLoadedLevelType == LEVEL_OUTDOOR || gameTitle() == GameTitle::MM6) TorchLightDistance = 1024; // MM6.exe 0x46B798 lights 1024 units per point of Torch Light power.
    if (TorchLightDistance > 0) {  // lightspot around party
        if (pParty->TorchlightActive()) {
            // max is 800 * torchlight
            // min is 800
            int MinTorch = TorchLightDistance;
            int MaxTorch = TorchLightDistance * pParty->pPartyBuffs[PARTY_BUFF_TORCHLIGHT].power;

            int torchLightFlicker = engine->config->graphics.TorchlightFlicker.value();
            if (torchLightFlicker > 0) {
                // torchlight flickering effect
                // TorchLightPower *= pParty->pPartyBuffs[PARTY_BUFF_TORCHLIGHT].uPower;  // 2,3,4
                int ran = vrng->random(RAND_MAX);
                int mod = ((ran - (RAND_MAX * .4)) / torchLightFlicker); // TODO(captainurist): this math makes no sense
                TorchLightDistance = (pParty->TorchLightLastIntensity + mod);

                // clamp
                if (TorchLightDistance < MinTorch)
                    TorchLightDistance = MinTorch;
                if (TorchLightDistance > MaxTorch)
                    TorchLightDistance = MaxTorch;
            } else {
                TorchLightDistance = MaxTorch;
            }
        }

        // TODO(pskelton): move this
        // if outdoors and its day turn off
        if (uCurrentlyLoadedLevelType == LEVEL_OUTDOOR && !pWeather->bNight)
            TorchLightDistance = 0;

        pParty->TorchLightLastIntensity = TorchLightDistance;

        // TODO: either add conversion functions, or keep only glm / only Vec3_* classes.
        Vec3f pos(pCamera3D->vCameraPos.x, pCamera3D->vCameraPos.y, pCamera3D->vCameraPos.z);

        pMobileLightsStack->AddLight(
            pos, pBLVRenderParams->uPartySectorID, TorchLightDistance,
            colorTable.CarbonGray, _4E94D0_light_type);
    }
}

//----- (0044EE7C) --------------------------------------------------------
static void drawDebugCylinder(Vec3f center_lo, float radius, float height, Color color) {
    static constexpr int SEGMENTS = 12;
    RenderVertexSoft prev_lo, prev_hi, cur_lo, cur_hi;
    for (int i = 0; i <= SEGMENTS; ++i) {
        float angle = 2.0f * M_PI * i / SEGMENTS;
        float dx = radius * std::cos(angle);
        float dy = radius * std::sin(angle);
        cur_lo.vWorldPosition = Vec3f(center_lo.x + dx, center_lo.y + dy, center_lo.z);
        cur_hi.vWorldPosition = Vec3f(center_lo.x + dx, center_lo.y + dy, center_lo.z + height + radius);
        if (i > 0) {
            pCamera3D->do_draw_debug_line_sw(&prev_lo, color, &cur_lo, color, 0);
            pCamera3D->do_draw_debug_line_sw(&prev_hi, color, &cur_hi, color, 0);
        }
        if (i % (SEGMENTS / 4) == 0)
            pCamera3D->do_draw_debug_line_sw(&cur_lo, color, &cur_hi, color, 0);
        prev_lo = cur_lo;
        prev_hi = cur_hi;
    }
}

bool Engine::draw_debug_outlines() {
    if (/*uFlags & 0x04*/ engine->config->debug.LightmapDecals.value()) {
        DrawLightsDebugOutlines(-1);
        decal_builder->DrawDecalDebugOutlines();
    }

    if (engine->config->debug.CollisionOutlines.value()) {
        for (const Actor &actor : pActors) {
            if (actor.aiState == Removed || actor.aiState == Disabled || actor.aiState == Summoned || actor.aiState == Dead || actor.aiState == Dying)
                continue;
            Color col = actor.monsterInfo.flying ? colorTable.Yellow : colorTable.NeonGreen;
            drawDebugCylinder(actor.pos, actor.radius, actor.height, col);
        }
        drawDebugCylinder(pParty->pos, pParty->radius, pParty->height, colorTable.Azure);

        for (const LevelDecoration &decor : pLevelDecorations) {
            if (decor.uFlags & LEVEL_DECORATION_INVISIBLE)
                continue;
            const DecorationData *desc = pDecorationTable->decoration(decor.uDecorationDescID);
            if (desc->canMoveThrough())
                continue;
            drawDebugCylinder(decor.vPosition, desc->uRadius, desc->uDecorationHeight, colorTable.OrangeyRed);
        }
    }

    return true;
}

//----- (0044E4B7) --------------------------------------------------------
Engine::Engine(std::shared_ptr<GameConfig> config, OverlaySystem &overlaySystem, GameTitle gameTitle)
    : _overlaySystem(overlaySystem), _gameTitle(gameTitle) {
    this->config = config;
    this->bloodsplat_container = EngineIocContainer::ResolveBloodsplatContainer();
    this->decal_builder = EngineIocContainer::ResolveDecalBuilder();
    this->spell_fx_renedrer = EngineIocContainer::ResolveSpellFxRenderer();
    this->mouse = EngineIocContainer::ResolveMouse();
    this->particle_engine = EngineIocContainer::ResolveParticleEngine();
    this->vis = EngineIocContainer::ResolveVis();

    uNumStationaryLights_in_pStationaryLightsStack = 0;

    pCamera3D = std::make_unique<Camera3D>();

    keyboardInputHandler = ::keyboardInputHandler;
    keyboardActionMapping = ::keyboardActionMapping;

    _resourceManager = std::make_unique<ResourceManager>();
}

//----- (0044E7F3) --------------------------------------------------------
Engine::~Engine() {
    pPrimaryWindow.reset(); // Still alive if Game::run was never called.
    delete gameTimer;
    pCamera3D.reset();
    pAudioPlayer.reset();
}

void Engine::LogEngineBuildInfo([[maybe_unused]] GameTitle title, [[maybe_unused]] bool mm7AppIdentity) {
    const char *name = "OpenEnroth";
#if defined(__APPLE__)
    if (title == GameTitle::MM7 && mm7AppIdentity)
        name = "Enroth Continuum MM7 (based on OpenEnroth)";
#endif
    MM_INFO("{}, revision {} built on {}", name, gitRevision(), buildTime());
    MM_INFO("Extra build information: {}/{}/{} {}", OE_BUILD_PLATFORM, OE_BUILD_ARCHITECTURE, OE_BUILD_COMPILER, PROJECT_VERSION);
}

//----- (0044EA5E) --------------------------------------------------------
Vis_PIDAndDepth Engine::PickMouse(float fPickDepth, int uMouseX, int uMouseY,
                                  Vis_SelectionFilter *sprite_filter, Vis_SelectionFilter *face_filter) {
    if (pViewport.contains(Pointi(uMouseX, uMouseY))) {
        return vis->PickMouse(fPickDepth, uMouseX, uMouseY, sprite_filter, face_filter);
    } else {
        return Vis_PIDAndDepth();
    }
}

//----- (0044EB12) --------------------------------------------------------
Vis_PIDAndDepth Engine::PickKeyboard(float pick_depth, Vis_SelectionFilter *sprite_filter, Vis_SelectionFilter *face_filter) {
    if (current_screen_type == SCREEN_GAME) {
        return vis->PickKeyboard(pick_depth, sprite_filter, face_filter);
    } else {
        return Vis_PIDAndDepth();
    }
}

Vis_PIDAndDepth Engine::PickMouseForInfo() {
    Pointi pt = mouse->position();
    return PickMouse(pCamera3D->GetMouseInfoDepth(), pt.x, pt.y, &vis_anything_filter, &vis_face_filter);
}

Vis_PIDAndDepth Engine::PickMouseForTargeting() {
    Pointi pt = mouse->position();
    return PickMouse(config->gameplay.RangedAttackDepth.value(), pt.x, pt.y, &vis_anything_filter, &vis_face_filter);
}

Vis_PIDAndDepth Engine::PickMouseForInteraction() {
    Pointi pt = mouse->position();
    return PickMouse(config->gameplay.MouseInteractionDepth.value(), pt.x, pt.y, &vis_anything_filter, &vis_face_filter);
}

void Engine::onGameViewportClick() {
    int clickable_distance = engine->config->gameplay.MouseInteractionDepth.value();

    // bug fix - stops you entering shops while dialog still open.
    // was SCREEN_NPC_DIALOGUE
    if (current_screen_type != SCREEN_GAME) {
        return;
    }

    const bool ignoreScenery = gameTitle() != GameTitle::MM6 && config->gameplay.FixDecorationInteractionObstruction.value();
    const Pointi position = mouse->position();
    auto pidAndDepth = PickMouse(config->gameplay.RangedAttackDepth.value(), position.x, position.y,
                                 ignoreScenery ? &vis_decoration_noevent_filter : &vis_anything_filter, &vis_face_filter);
    Pid pid = pidAndDepth.pid;
    int distance = pidAndDepth.depth;
    bool in_range = distance < clickable_distance;

    if (pid.type() == OBJECT_Sprite) {
        int item_id = pid.id();
        if (pSpriteObjects[item_id].IsUnpickable() || !pSpriteObjects[item_id].uObjectDescID || !in_range) {
            pParty->dropHeldItem();
        } else {
            ItemInteraction(item_id);
        }
    } else if (pid.type() == OBJECT_Actor) {
        int mon_id = pid.id();

        if (pActors[mon_id].aiState == Dead) {
            if (in_range) {
                pActors[mon_id].LootActor();
            } else {
                pParty->dropHeldItem();
            }
        } else if (!keyboardInputHandler->IsCastOnClickToggled()) {
            if (pActors[mon_id].GetActorsRelation(nullptr) == HOSTILITY_FRIENDLY && pActors[mon_id].ActorFriend()) {
                if (!in_range) {
                    pParty->dropHeldItem();
                } else if (pActors[mon_id].CanAct()) {
                    if (pParty->hasActiveCharacter()) {
                        InteractWithActor(mon_id);
                    } else {
                        // Do not interact with actors with no active character
                        engine->_statusBar->setEvent(LSTR_NOBODY_IS_IN_CONDITION);
                    }
                }
            } else {
                if (pParty->bTurnBasedModeOn && pTurnEngine->turn_stage == TE_MOVEMENT) {
                    pTurnEngine->flags |= TE_FLAG_8_finished;
                } else {
                    engine->_messageQueue->addMessageCurrentFrame(UIMSG_Attack, 0, 0);
                }
            }
        } else if (pParty->bTurnBasedModeOn && pTurnEngine->turn_stage == TE_MOVEMENT) {
            pParty->setAirborne(true);
        } else if (pParty->hasActiveCharacter() &&
                   pParty->activeCharacter().uQuickSpell != SPELL_NONE &&
                   IsSpellQuickCastableOnShiftClick(pParty->activeCharacter().uQuickSpell)) {
            engine->_messageQueue->addMessageCurrentFrame(UIMSG_CastQuickSpellAtActor, mon_id, 0);
        } else if (pParty->pPickedItem.itemId != ITEM_NULL) {
            pParty->dropHeldItem();
        } else if (!pParty->hasActiveCharacter()) {
            engine->_statusBar->setEvent(LSTR_NOBODY_IS_IN_CONDITION);
            pAudioPlayer->playUISound(SOUND_error);
        } else {
            engine->_statusBar->setEvent(LSTR_SET_A_QUICK_SPELL);
            pAudioPlayer->playUISound(SOUND_error);
        }
    } else if (pid.type() == OBJECT_Decoration) {
        int id = pid.id();
        if (distance - pDecorationTable->decoration(pLevelDecorations[id].uDecorationDescID)->uRadius < clickable_distance) {
            if (canRunInteractionEvent()) {
                DecorationInteraction(id, pid);
            } else {
                engine->_statusBar->setEvent(LSTR_NOBODY_IS_IN_CONDITION);
            }
        } else {
            pParty->dropHeldItem();
        }
    } else if (pid.type() == OBJECT_Face && in_range) {
        int eventId = 0;

        if (uCurrentlyLoadedLevelType == LEVEL_INDOOR) {
            if (!pIndoor->faces[pid.id()].Clickable()) {
                if (pParty->pPickedItem.itemId == ITEM_NULL) {
                    engine->_statusBar->nothingHere();
                } else {
                    pParty->dropHeldItem();
                }
                return;
            } else {
                eventId = pIndoor->faces[pid.id()].eventId;
            }
        } else if (uCurrentlyLoadedLevelType == LEVEL_OUTDOOR) {
            const BLVFace &model = pOutdoor->face(pid);
            if (!model.Clickable()) {
                if (pParty->pPickedItem.itemId == ITEM_NULL) {
                    engine->_statusBar->nothingHere();
                } else {
                    pParty->dropHeldItem();
                }
                return;
            } else {
                eventId = model.eventId;
            }
        }

        if (gameTitle() == GameTitle::MM8 && config->gameplay.FixMM8ScriptlessFaceFeedback.value() &&
            eventId != 0 && !_localEventMap.hasEvent(eventId)) {
            _statusBar->setEvent(LSTR_NOTHING_HERE);
            return;
        }

        if (canRunInteractionEvent()) {
            beginClickedLootCapture();
            runEvent(EvtContext(EVT_SOURCE_MAP, eventId, pid));
            finishClickedLootCapture();
        } else {
            engine->_statusBar->setEvent(LSTR_NOBODY_IS_IN_CONDITION);
        }
    } else {
        pParty->dropHeldItem();
    }
}

void Engine::toggleOverlays() {
    bool isEnabled = _overlaySystem.isEnabled();
    _overlaySystem.setEnabled(!isEnabled);
    if (!isEnabled) {
        // Opening overlay: suspend mouselook. No-op if it was already Disabled.
        mouse->SetMouseLook(Io::Mouse::MouseLookState::Suspended);
    } else {
        // Closing overlay: restore mouselook if it was suspended before we opened.
        mouse->RestoreMouseLook();
    }
}

bool Engine::isOverlayOpen() const {
    return _overlaySystem.isEnabled();
}

void Engine::disableOverlays() {
    _overlaySystem.setEnabled(false);
}

/*
Result::Code Game::PickKeyboard(bool bOutline, struct unnamed_F93E6C *a3, struct
unnamed_F93E6C *a4)
{
if (dword_4E28F8_PartyCantJumpIfTrue)
return Result::Generic;

pVis->PickKeyboard(a3, a4);
if (bOutline)
Game_outline_selection((int)this);
return Result::Success;
}
*/
// 4E28F8: using guessed type int current_screen_type;

void PlayButtonClickSound() {
    pAudioPlayer->playNonResetableSound(SOUND_StartMainChoice02);
}

//----- (0046BDC0) --------------------------------------------------------
void UpdateUserInput_and_MapSpecificStuff() {
    if (engineFlags & ENGINE_SKIP_NEXT_USER_INPUT) {
        engineFlags &= ~ENGINE_SKIP_NEXT_USER_INPUT;
        return;
    }

    UpdateObjects();

    if (uCurrentlyLoadedLevelType == LEVEL_INDOOR) {
        BLV_UpdateUserInputAndOther();
    } else if (uCurrentlyLoadedLevelType == LEVEL_OUTDOOR) {
        ODM_UpdateUserInputAndOther();
    }

    checkDecorationEvents();
    evaluateAoeDamage();
}

//----- (004646F0) --------------------------------------------------------
void PrepareWorld(int _0_box_loading_1_fullscreen) {
    Vis *vis = EngineIocContainer::ResolveVis();

    CastSpellInfoHelpers::cancelSpellCastInProgress();
    gameTimer->setPaused(true);
    animTimer->setPaused(true);
    engine->_statusBar->beginMapLoad();
    MM_AT_SCOPE_EXIT(engine->_statusBar->endMapLoad());
    DoPrepareWorld(false, (_0_box_loading_1_fullscreen == 0) + 1);

    assert(gameTimer->isPaused()); // DoPrepareWorld shouldn't un-pause.
    assert(animTimer->isPaused());
    animTimer->setPaused(false);
    gameTimer->setPaused(false);
}

/**
 * Adds `FACE_CLICKABLE` to faces that the map data left unclickable although their event does something when run.
 * Pressure plates and faces triggered by objects or monsters are left alone. So are all faces of an event that such
 * a face triggers, unless another face of that event is already clickable.
 *
 * @param faces                         All faces of the location, with the map delta already applied.
 * @param events                        The location's events.
 */
static void repairClickableFaces(std::span<BLVFace> faces, const EvtProgram &events) {
    constexpr FaceAttributes triggers = FACE_PRESSURE_PLATE | FACE_TriggerByObject | FACE_TriggerByMonster;

    std::unordered_set<int> clickableEvents;
    std::unordered_set<int> triggeredEvents;
    for (const BLVFace &face : faces) {
        if (!face.eventId)
            continue;
        if (face.attributes & FACE_CLICKABLE)
            clickableEvents.insert(face.eventId);
        if (face.attributes & triggers)
            triggeredEvents.insert(face.eventId);
    }

    for (BLVFace &face : faces) {
        if (!face.eventId || (face.attributes & (FACE_CLICKABLE | triggers)))
            continue;
        if (triggeredEvents.contains(face.eventId) && !clickableEvents.contains(face.eventId))
            continue;
        if (events.isInteractive(face.eventId))
            face.attributes |= FACE_CLICKABLE;
    }
}

//----- (00464866) --------------------------------------------------------
void DoPrepareWorld(bool bLoading, int _1_fullscreen_loading_2_box) {
    if (engine->gameTitle() == GameTitle::MM8 && !bLoading && (pParty->uFlags & static_cast<PartyFlag>(0x800)))
        mm8::releaseSpriteCarrier(pParty); // A source-map index cannot bind an unrelated destination sprite.
    engine->ResetCursor_Palettes_LODs_Level_Audio_SFT_Windows();
    pGameLoadingUI_ProgressBar->Initialize(_1_fullscreen_loading_2_box == 1 ? GUIProgressBar::TYPE_Fullscreen : GUIProgressBar::TYPE_Box);

    engine->_OE_transientVariables.fill(0);
    assert(engine->_pendingTransition); // Nothing gets here without a map change in flight.
    assert(engine->_pendingTransition->map() != MAP_INVALID);
    MapId transitionMapId = engine->_pendingTransition->map();
    loadMapEventsAndStrings(transitionMapId);

    // TODO(captainurist): need to zero this one out when loading a save, but is this a proper place to do that?
    attackList.clear();
    // Clearing actors lists mean turn engine queue will have invalid actor ids
    std::erase_if(pTurnEngine->pQueue, [](const auto& item) { return item.uPackedID.type() == OBJECT_Actor; });
    // The AI list still describes the map we are leaving until the first world
    // update on the new map. Input can be processed before that update (for
    // example, a held combat key while accepting an indoor transition), so do
    // not let turn-based startup consume actor ids from the previous map.
    ai_arrays_size = 0;
    int configLimit = engine->config->gameplay.MaxActors.value();
    ai_near_actors_targets_pid.resize(configLimit, Pid());
    ai_near_actors_ids.resize(configLimit);

    engine->SetUnderwater(isMapUnderwater(engine->gameTitle(), transitionMapId));

    // Contact history is per-map, never a saved geometry reference. Native MM8 DoPrepareWorld4641FB
    // clears its word before either map loader, including file loads. Indoors that zero is the comparison
    // seed for the first pressure plate; outdoor packed zero is represented by the port's no-face sentinel.
    // Legacy titles retain their existing first-contact policy.
    pParty->floor_face_id = engine->gameTitle() == GameTitle::MM8 && isMapIndoor(GameTitle::MM8, transitionMapId) ? 0 : -1;

    engine->_currentLoadedMapId = transitionMapId;

    try {
        if (bLoading && engine->_mm8SessionRestore) {
            engine->_mm8SessionRestore->buildWorld();
        } else if (isMapIndoor(engine->gameTitle(), transitionMapId)) {
            loadAndPrepareBLV(transitionMapId, bLoading);
        } else {
            loadAndPrepareODM(transitionMapId, bLoading);
        }
        if (!bLoading && engine->gameTitle() == GameTitle::MM8)
            mm8::testing::runArmedDestinationLoadFailureForTest(transitionMapId);
    } catch (const mm6::testing::EventRuntimeRestoreRefusalForTest &) {
        // This test-only refusal precedes the ordinary pre-event checkpoint.
        // Clear the pending load before returning to Main Menu, without
        // allowing a partially prepared MM6 map to process events or input.
        engine->_pendingTransition.reset();
        pGameLoadingUI_ProgressBar->Release();
        throw mm6::testing::PreEventCheckpointAbortForTest();
    }

    // After the load, because the map delta overwrites face attributes.
    repairClickableFaces(isMapIndoor(engine->gameTitle(), transitionMapId) ? std::span(pIndoor->faces) : std::span(pOutdoor->faces), engine->_localEventMap);

    setNPCNamesOnLoad();
    if (bLoading && engine->gameTitle() == GameTitle::MM6) {
        try {
            const auto checkpoint = mm6::testing::runArmedPreEventCheckpointForTest(GameTitle::MM6);
            if (checkpoint == mm6::testing::PreEventCheckpointResult::AbortToMainMenu)
                throw mm6::testing::PreEventCheckpointAbortForTest();
            const bool firstMapAttempt = engine->_mm6FirstMapLoadAttempt != nullptr;
            if (firstMapAttempt)
                engine->_mm6FirstMapLoadAttempt->publishWorldAtNativeMap(GameTitle::MM6);
            const bool actorPublished = firstMapAttempt || mm6::testing::runArmedV3PreEventReplayForTest(
                checkpoint, pActors, &pActors, pNPCStats,
                application->component<EngineRandomComponent>()->type(),
                pMapTable->pInfos[engine->_currentLoadedMapId].fileName,
                std::max(0, engine->config->gameplay.MaxActors.value()),
                nextActorReuseScanStart, engine->config->debug.NoActors.value(),
                uCurrentlyLoadedLevelType == LEVEL_OUTDOOR,
                mm6::chestMapLoadOptedIn(), &mm6::chestTitleState(),
                pOutdoor->mm6DeltaBytes,
                GameTitle::MM6);
            const bool dynamicActorPublished = firstMapAttempt || mm6::testing::runArmedV5PreEventActorReplayForTest(
                checkpoint, pActors, &pActors, actorPublished,
                pMapTable->pInfos[engine->_currentLoadedMapId].fileName,
                GameTitle::MM6);
            const auto *eventRuntimeScope =
                mm6::testing::detail::activeEventRuntimeRestoreScope();
            const bool eventRuntimeRestored =
                (eventRuntimeScope && eventRuntimeScope->restored()) ||
                (engine->_mm6FirstMapLoadAttempt &&
                 engine->_mm6FirstMapLoadAttempt->eventRestored());
            (void) mm6::testing::runArmedV5PreEventDecorationReplayForTest(
                checkpoint, pLevelDecorations, &pLevelDecorations,
                actorPublished && dynamicActorPublished,
                eventRuntimeRestored,
                pMapTable->pInfos[engine->_currentLoadedMapId].fileName,
                GameTitle::MM6);
            (void) mm6::testing::runArmedV5PreEventSpriteReplayForTest(
                checkpoint, pSpriteObjects, &pSpriteObjects, actorPublished,
                pMapTable->pInfos[engine->_currentLoadedMapId].fileName,
                pOutdoor->mm6DeltaBytes, GameTitle::MM6);
        } catch (...) {
            // This test-only early exit precedes the usual progress release.
            // Leave no pending transition for the resumed main menu.
            engine->_pendingTransition.reset();
            pGameLoadingUI_ProgressBar->Release();
            throw;
        }
    }
    engine->_461103_load_level_sub();
    if (engine->gameTitle() == GameTitle::MM7 && engine->_currentLoadedMapId == MAP_DRAGONS_LAIR &&
        mm7::mods::consumeMonsterLootNewGameDragon()) {
        for (Actor &actor : pActors) {
            if (actor.monsterInfo.id < MONSTER_DRAGON_A || actor.monsterInfo.id > MONSTER_DRAGON_C ||
                actor.IsNotAlive())
                continue;
            Actor::Die(actor.id);
            actor.aiState = Dead;
            actor.currentActionAnimation = ANIM_Dead;
            actor.currentActionTime = 0_ticks;
            actor.currentActionLength = 0_ticks;
            actor.UpdateAnimation();
            break;
        }
    }
    if (engine->gameTitle() == GameTitle::MM6)
        mm6::removeDefeatedFinaleBosses();
    if (engine->gameTitle() == GameTitle::MM7 &&
        (engine->_currentLoadedMapId == MAP_BREEDING_ZONE || engine->_currentLoadedMapId == MAP_WALLS_OF_MIST)) {
        // Monsters here give no exp and no gold, and their typed loot is replaced with untyped random
        // items. Item drops themselves stay. treasureDropChance and treasureLevel are untouched.
        for (Actor &actor : pActors) {
            actor.monsterInfo.treasureType = RANDOM_ITEM_ANY;
            actor.monsterInfo.goldDiceRolls = 0;
            actor.monsterInfo.exp = 0;
        }
    }

    // OE fix - reduce maximum allowed radius in the Lincoln to stop act actors getting stuck in tight corridors.
    if (engine->gameTitle() == GameTitle::MM7 && engine->_currentLoadedMapId == MAP_LINCOLN) {
        for (Actor& actor : pActors) {
            actor.radius = std::min(actor.radius, static_cast<uint16_t>(140));
        }
    }

    // OE fix - replace spirit lash with bless for clerics of the moon in the temple of baa.
    if (engine->gameTitle() == GameTitle::MM7 && engine->_currentLoadedMapId == MAP_TEMPLE_OF_BAA)
        for (Actor& actor : pActors)
            if (actor.monsterInfo.spell2Id == SPELL_SPIRIT_SPIRIT_LASH)
                actor.monsterInfo.spell2Id = SPELL_SPIRIT_BLESS;

    if (bLoading && engine->gameTitle() == GameTitle::MM6) {
        try {
            if (engine->_mm6FirstMapLoadAttempt)
                engine->_mm6FirstMapLoadAttempt->restoreRngBeforeEvents(GameTitle::MM6);
            mm6::restoreSessionRngBeforeEvents();
            mm6::testing::restoreV3RngBeforeMapLoadForTest(
                [](const GameplayRandomState &state) {
                    application->component<EngineRandomComponent>()->restoreGameplayState(state);
                },
                &mm6::chestTitleState(), pOutdoor->mm6DeltaBytes,
                GameTitle::MM6);
            mm6::testing::requireV3ReplayBeforeMapLoadForTest(GameTitle::MM6);
        } catch (...) {
            engine->_pendingTransition.reset();
            pGameLoadingUI_ProgressBar->Release();
            throw;
        }
    }
    if (bLoading && engine->_mm8SessionRestore)
        engine->_mm8SessionRestore->restoreBeforeEvents();
    bDialogueUI_InitializeActor_NPC_ID = 0;
    engine->_pendingTransition.reset();
    if (bLoading && engine->gameTitle() == GameTitle::MM6) {
        mm6::testing::notePreEventMapLoadForTest(GameTitle::MM6);
    }
    if (!bLoading && engine->gameTitle() == GameTitle::MM8)
        mm8::compactLiveFortuneOffers();
    onMapLoad();

    // OE fix - onMapLoad() above runs the reload event of d11.evt, which zeroes the inserted key count in map var 18
    // on a save load too. The used pedestal flags in map vars 15 to 17 stay set, and a used pedestal exits its event
    // before the count check.
    // TODO(captainurist): move to a patched d11.evt.
    if (engine->gameTitle() == GameTitle::MM7 && engine->_currentLoadedMapId == MAP_WALLS_OF_MIST) {
        auto &mapVars = engine->_persistentVariables.mapVars;
        mapVars[18] = (mapVars[15] != 0) + (mapVars[16] != 0) + (mapVars[17] != 0);
        if (mapVars[18] == 3) { // Doors 1 and 2 are the exit, the pedestal events open them at a count of three.
            switchDoorAnimation(1, DOOR_ACTION_OPEN);
            switchDoorAnimation(2, DOOR_ACTION_OPEN);
        }
    }

    pGameLoadingUI_ProgressBar->Progress();
    memset(&render->pBillboardRenderListD3D, 0, sizeof(render->pBillboardRenderListD3D));
    render->pSortedBillboardRenderListD3D.fill(nullptr);
    pGameLoadingUI_ProgressBar->Release();
}

//----- (004647AB) --------------------------------------------------------
void FinalInitialization() {
    InitializeTurnBasedAnimations(&stru_50C198);
}

void MM7_LoadLods() {
    const GameTitle title = engine->gameTitle();
    const auto &gameplay = engine->config->gameplay;
    engine->resources()->open(engine->config->graphics.Saturation.value(), engine->config->graphics.Lightness.value(), title,
                              title == GameTitle::MM6 && gameplay.FixDataFiles.value(),
                              title == GameTitle::MM8 && gameplay.FixMM8JuggernautRadius.value(),
                              title == GameTitle::MM8 && gameplay.FixMM8TrashPerception.value(),
                              title == GameTitle::MM8 && gameplay.FixMM8HeartDepartureRewards.value(),
                              title == GameTitle::MM8 && gameplay.FixMM8GuardHostilityReload.value(),
                              title == GameTitle::MM8 && gameplay.FixMM8DragonHuntingTopic.value(),
                              title == GameTitle::MM8 && gameplay.FixMM8CauriRescue.value(),
                              title == GameTitle::MM8 && gameplay.FixMM8DysonRecruitment.value(),
                              title == GameTitle::MM8 && gameplay.FixMM8EntranceFacing.value(),
                              title == GameTitle::MM8 && gameplay.FixMM8SecretPerception.value(),
                              title == GameTitle::MM8 && gameplay.FixMM8BlackmailWererats.value(),
                              title == GameTitle::MM8 && gameplay.FixMM8GuardCalmDown.value(),
                              title == GameTitle::MM8 && gameplay.FixMM8RavenshoreEvents.value(),
                              title == GameTitle::MM8 && gameplay.FixMM8SilverDustCargo.value(),
                              title == GameTitle::MM8 && gameplay.FixMM8CargoRefusal.value(),
                              title == GameTitle::MM8 && gameplay.FixMM8TempleProphecies.value(),
                              title == GameTitle::MM8 && gameplay.FixMM8TrollHomeClearing.value(),
                              title == GameTitle::MM8 && gameplay.FixMM8WyvernHornPrice.value(),
                              title == GameTitle::MM8 && gameplay.FixMM8VoltylBorder.value(),
                              title == GameTitle::MM8 && gameplay.FixMM8ScoreBackground.value(),
                              title == GameTitle::MM8 && gameplay.FixMM8MonsterPalettes.value(),
                              title == GameTitle::MM8 && gameplay.FixMM8EventSkills.value(),
                              title == GameTitle::MM8 && gameplay.FixMM8ArenaTorches.value(),
                              engine->config->graphics.WorldTextureScale.value());

    // TODO(captainurist):
    // on error in `open` we had this:
    // Error(localization->str(LSTR_MIGHT_AND_MAGIC_VII_IS_HAVING_TROUBLE), localization->str(LSTR_REINSTALL_NECESSARY));
    // however, at this point localization isn't initialized yet, so this was a guaranteed crash.
    // Implement proper user-facing error reporting!
}

//----- (004651F4) --------------------------------------------------------
void Engine::MM7_Initialize() {
    grng->seed(platform->tickCount());
    vrng->seed(platform->tickCount());

    if (gameTitle() == GameTitle::MM6) {
        mm6::loadCreationRules(mm6::executable());
        mm6::loadSpellRules(mm6::decodeSpellRules(mm6::executable()));
    }
    if (gameTitle() == GameTitle::MM8)
        mm8::loadSpellRules(mm8::decodeSpellRules(mm8::executable(), config->gameplay.FixMM8PsychicShock.value()));

    gameTimer = new Timer();

    pParty = new Party();

    pParty->pHirelings.fill(NPCData());
    pParty->eyeLevel = engine->config->gameplay.PartyEyeLevel.value();
    pParty->height = engine->config->gameplay.PartyHeight.value();
    pParty->walkSpeed = engine->config->gameplay.PartyWalkSpeed.value();

    _messageQueue = std::make_unique<GUIMessageQueue>();

    MM6_Initialize();

    _statusBar = std::make_unique<StatusBar>();

    MM7_LoadLods();

    localization = new Localization();
    localization->initialize();

    pSpriteFrameTable = new SpriteFrameTable;
    deserialize(engine->resources()->eventsData("dsft.bin"), pSpriteFrameTable, gameTitle());

    pTextureFrameTable = new TextureFrameTable;
    deserialize(engine->resources()->eventsData("dtft.bin"), pTextureFrameTable);

    pTileTable = new TileTable;
    deserialize(engine->resources()->eventsData("dtile.bin"), pTileTable, gameTitle());

    pPortraitFrameTable = new PortraitFrameTable;
    deserialize(engine->resources()->eventsData("dpft.bin"), pPortraitFrameTable);

    pIconsFrameTable = new IconFrameTable;
    deserialize(engine->resources()->eventsData("dift.bin"), pIconsFrameTable);

    pDecorationTable = new DecorationTable;
    deserialize(engine->resources()->eventsData("ddeclist.bin"), pDecorationTable, gameTitle());
    engine->resources()->addMM8ArenaTorch(pDecorationTable, pSpriteFrameTable);

    pObjectTable = new ObjectTable;
    deserialize(engine->resources()->eventsData("dobjlist.bin"), pObjectTable, gameTitle());

    pMonsterList = new MonsterList;
    deserialize(engine->resources()->eventsData("dmonlist.bin"), pMonsterList, gameTitle());

    pOverlayTable = std::make_unique<OverlayTable>();
    deserialize(engine->resources()->eventsData("doverlay.bin"), pOverlayTable.get());

    pSoundList = new SoundList;
    deserialize(engine->resources()->eventsData("dsounds.bin"), pSoundList, gameTitle());

    if (!config->debug.NoSound.value())
        pAudioPlayer->Initialize();

    pMediaPlayer = new MPlayer();
    pMediaPlayer->Initialize();

    if (gameTitle() != GameTitle::MM8 && engine->config->graphics.GenerateTiles.value())
        engine->resources()->addGeneratedTiles(pTileTable);

    engineFlags |= ENGINE_ESCAPE_ENABLED;
}

//----- (00465D0B) --------------------------------------------------------
void Engine::SecondaryInitialization() {
    mouse->Initialize();

    pMapTable = new MapTable();
    if (gameTitle() == GameTitle::MM6)
        MM_INFO("Loading MM6 map table.");
    pMapTable->Initialize(engine->resources()->eventsData("MapStats.txt"), gameTitle());

    pMonsterStats = new MonsterStats();
    if (gameTitle() == GameTitle::MM6)
        MM_INFO("Loading MM6 monster table.");
    pMonsterStats->Initialize(engine->resources()->eventsData("monsters.txt"), gameTitle());
    if (gameTitle() != GameTitle::MM6)
        pMonsterStats->InitializePlacements(engine->resources()->eventsData("placemon.txt"));

    pSpellStats = new SpellStats();
    if (gameTitle() == GameTitle::MM6)
        MM_INFO("Loading MM6 spell table.");
    pSpellStats->Initialize(engine->resources()->eventsData("spells.txt"), gameTitle(), gameTitle() == GameTitle::MM8 && config->gameplay.FixMM8AcidBurst.value());
    if (gameTitle() == GameTitle::MM6)
        mm6::loadSpellCosts(mm6::decodeSpellCosts(engine->resources()->eventsData("spells.txt")));

    pHostilityTable = new HostilityTable();
    if (gameTitle() == GameTitle::MM6)
        pHostilityTable->InitializeMm6();
    else
        pHostilityTable->Initialize(engine->resources()->eventsData("hostile.txt"));

    pHistoryTable = new HistoryTable();
    if (gameTitle() == GameTitle::MM7 || gameTitle() == GameTitle::MM8)
        pHistoryTable->Initialize(engine->resources()->eventsData("history.txt"));

    pItemTable = new ItemTable();
    if (gameTitle() == GameTitle::MM6)
        pItemTable->InitializeMm6(engine->resources());
    else
        pItemTable->Initialize(engine->resources(), gameTitle());

    initializeHouses(engine->resources()->eventsData("2dEvents.txt"), gameTitle());

    // TODO(captainurist): try resurrecting the food / gold animations using resource files from MM6?
    //for (unsigned i = 0; i < 4; ++i) {
    //    static const char *pUIAnimNames[4] = {"glow03", "glow05", "torchA", "wizeyeA"};
    //    static unsigned short _4E98D0[4][4] = { {479, 0, 329, 0}, {585, 0, 332, 0}, {468, 0, 0, 0}, {606, 0, 0, 0} };
    //
    //    // pUIAnims[i]->uIconID = pIconsFrameTable->FindIcon(pUIAnimNames[i]);
    //    pUIAnims[i]->icon = pIconsFrameTable->GetIcon(pUIAnimNames[i]);
    //
    //    pUIAnims[i]->uAnimLength = 0_ticks;
    //    pUIAnims[i]->uAnimTime = 0_ticks;
    //    pUIAnims[i]->x = _4E98D0[i][0];
    //    pUIAnims[i]->y = _4E98D0[i][2];
    //}

    spell_fx_renedrer->loadEffectBitmaps();

    pNPCStats = new NPCStats();
    if (gameTitle() == GameTitle::MM6)
        pNPCStats->InitializeMm6(engine->resources());
    else
        pNPCStats->Initialize(engine->resources());

    initializeQuests(engine->resources()->eventsData("quests.txt"));
    initializeAutonotes(engine->resources()->eventsData("autonote.txt"));
    initializeAwards(engine->resources()->eventsData("awards.txt"), gameTitle());
    initializeTransitions(engine->resources()->eventsData("trans.txt"));
    initializeMerchants(engine->resources()->eventsData("merchant.txt"));
    if (gameTitle() == GameTitle::MM6)
        initializeMm6MessageScrolls(engine->resources()->eventsData("scroll.txt"));
    else
        initializeMessageScrolls(engine->resources()->eventsData("scroll.txt"));
    initializeChests(gameTitle());

    if (gameTitle() == GameTitle::MM6)
        MM_INFO("Loading MM6 global events.");
    engine->_globalEventMap = EvtProgram::load(engine->resources()->eventsData("global.evt"), gameTitle());

    if (gameTitle() == GameTitle::MM6)
        MM_INFO("Loading MM6 map archive.");
    Initialize_GamesLOD_NewLOD();
    if (gameTitle() == GameTitle::MM8)
        _mm8SessionResources = loadMM8SessionResources(mm8::DRAGOON_PROVIDER_FROM_OPTION);
}

std::unique_ptr<MM8SessionResourceBundle> Engine::loadMM8SessionResources(mm8::DragoonProvider dragoon) const {
    const Blob games = dfs->read("data/games.lod");
    mm8::ClassFormNativeContext classContext;
    classContext.classes = mm8::classRules();
    classContext.combat = mm8::decodeCombatRules(mm8::executable());
    classContext.effectiveRankCaps.fill(mm8::kSkillLevelCap);
    for (int native = 0; native < mm8::kClassCount; ++native) {
        const Class cls = *mm8::engineClass(native);
        classContext.names[native] = localization->className(cls);
        classContext.descriptions[native] = localization->classDescription(cls);
    }
    MM8SessionResourceInputs inputs{games, mm8::portraitRules(), *pItemTable, *pMapTable, *pPortraitFrameTable, *pNPCStats,
        *pOverlayTable, *pMonsterStats, *pMonsterList, *pObjectTable, *pSpriteFrameTable, *pSpellStats, *pHostilityTable,
        makeMM8NpcDefinitionDomains(GameTitle::MM8, pNPCStats->pNPCGreetings, pNPCTopics, pNPCStats->pCatchPhrases, houseTable,
                                    config->gameplay.FixMM8SilentNpcGreetingSaves.value())};
    inputs.mapFixes = configuredMM8MapFixes();
    return mm8::loadMM8SessionPack(GameTitle::MM8, inputs, *ufs, classContext, _globalEventMap, pNPCTopics,
        [&](const mm8::AppearanceModelRef &model, int nativeTemplate) {
            return makeMM8NativeAppearanceRequirements(GameTitle::MM8, model, nativeTemplate, *pItemTable);
        }, dragoon);
}

void Engine::Initialize() {
    _indoor = std::make_unique<IndoorLocation>();
    _outdoor = std::make_unique<OutdoorLocation>();
    _stationaryLights = std::make_unique<LightsStack_StationaryLight_>();
    _mobileLights = std::make_unique<LightsStack_MobileLight_>();

    ::pIndoor = _indoor.get();
    ::pOutdoor = _outdoor.get();
    ::pStationaryLightsStack = _stationaryLights.get();
    ::pMobileLightsStack = _mobileLights.get();

    MM7_Initialize();

    gameTimer->setPaused(true);

    if (gameTitle() == GameTitle::MM8)
        render->Reinitialize(); // The renderer was set up before the engine knew the title, with MM7's 3D view.

    GUIWindow::InitializeGUI();
}

//----- (00466082) --------------------------------------------------------
void MM6_Initialize() {
    viewparams = std::make_unique<ViewingParams>();
    pAudioPlayer = std::make_unique<AudioPlayer>();

    pODMRenderParams = new ODMRenderParams;
    pODMRenderParams->outdoor_no_mist = 0;
    pODMRenderParams->bNoSky = 0;
    pODMRenderParams->bDoNotRenderDecorations = 0;
    pODMRenderParams->outdoor_no_wavy_water = 0;
    pODMRenderParams->terrain_gamma = 0;
    pODMRenderParams->building_gamme = 0;
    pODMRenderParams->shading_dist_shade = 2048;
    pODMRenderParams->shading_dist_shademist = 4096;

    MM7Initialization();
}

//----- (004666D5) --------------------------------------------------------
void MM7Initialization() {
    if (uCurrentlyLoadedLevelType == LEVEL_OUTDOOR) {
        pODMRenderParams->shading_dist_shade = 2048;
        pODMRenderParams->terrain_gamma = 0;
        pODMRenderParams->building_gamme = 0;
        pODMRenderParams->shading_dist_shademist = 4096;
        pODMRenderParams->outdoor_no_wavy_water = 0;
    }
}

//----- (00464479) --------------------------------------------------------
void Engine::ResetCursor_Palettes_LODs_Level_Audio_SFT_Windows() {
    if (mouse)
        mouse->SetCursorImage("MICON1");

    // Render billboards are used in hit tests, but we're releasing textures, so can't use them anymore.
    render->uNumBillboardsToDraw = 0;

    if (uCurrentlyLoadedLevelType == LEVEL_INDOOR) {
        pIndoor->Release();
    } else if (uCurrentlyLoadedLevelType == LEVEL_OUTDOOR) {
        pOutdoor->Release();
    }

    particle_engine->ResetParticles(); // Particles hold sprite images, so they go before the sprites.
    pSpriteFrameTable->resetLoadedSprites();
    assets->releaseSprites();

    pAudioPlayer->stopSounds();
    uCurrentlyLoadedLevelType = LEVEL_NULL;
    pParty->armageddon_timer = 0_ticks;

    windowManager.DeleteAllVisibleWindows();
}

//----- (00461103) --------------------------------------------------------
void Engine::_461103_load_level_sub() {
    if (engine->config->debug.NoActors.value()) {
        pActors.clear();
        nextActorReuseScanStart = 0;
    }

    // The scoped MM6 route is for integrated headless acceptance. Without a
    // complete validated chest/sidecar/title-state transaction, retain the
    // original fail-closed guard. MM7 always takes its inherited route.
    const bool firstMapChest = gameTitle() == GameTitle::MM6 &&
        _mm6FirstMapLoadAttempt &&
        _mm6FirstMapLoadAttempt->applyChestAtNativeMap(gameTitle());
    if (gameTitle() == GameTitle::MM8 && _mm8SessionRestore) {
        // Restored chest inventories and artifact receipts are authoritative.
    } else if (gameTitle() == GameTitle::MM8) {
        GenerateMM8ItemsInChest();
    } else if (!firstMapChest &&
               (gameTitle() != GameTitle::MM6 ||
                !mm6::tryActiveChestMapLoad(gameTitle(), _currentLoadedMapId, pMapTable, pItemTable, pParty))) {
        mm6::generateChestItemsForTitle(gameTitle());
    }
    UpdateChestPositions();
    pGameLoadingUI_ProgressBar->Progress();
    pParty->arenaState = ARENA_STATE_INITIAL;
    pParty->arenaLevel = ARENA_LEVEL_INVALID;
    const bool firstMapNpcs = firstMapChest &&
        _mm6FirstMapLoadAttempt->keepGeneratedNpcsAtNativeMap(gameTitle());
    const bool v3NpcBypass = gameTitle() == GameTitle::MM6 && !firstMapNpcs &&
        mm6::testing::consumeV3GeneratedNpcBypassForTest(GameTitle::MM6);
    const bool sessionNpcs = gameTitle() == GameTitle::MM6 && mm6::restoreSessionGeneratedNpcsAtNativeMap();
    if (firstMapNpcs || v3NpcBypass || sessionNpcs) {
        const std::vector<Actor> restoredActors(pActors.begin(), pActors.end());
        mm6::requirePostMapGeneratedNpcLinks(restoredActors, *pNPCStats, gameTitle());
    } else if (gameTitle() == GameTitle::MM6) {
        mm6::requirePreMapGeneratedNpcCapacity(pActors, *pNPCStats, gameTitle());
        pNPCStats->uNewlNPCBufPos = 0;
        for (Actor &actor : pActors) {
            if (!mm6::getsStreetNpc(actor.monsterInfo.id, actor.npcId)) {
                actor.npcId = 0;
                continue;
            }
            pNPCStats->InitializeAdditionalNPCs(&pNPCStats->pAdditionalNPC[pNPCStats->uNewlNPCBufPos],
                                                actor.monsterInfo.id, HOUSE_INVALID, engine->_currentLoadedMapId);
            actor.npcId = pNPCStats->uNewlNPCBufPos + 5000;
            pNPCStats->uNewlNPCBufPos++;
        }
    } else if (gameTitle() == GameTitle::MM8) {
        // MM8 authors its NPC links against npcdata.txt; it has no MM7 street-NPC generation tables.
        pNPCStats->uNewlNPCBufPos = 0;
        for (const Actor &actor : pActors)
            if (actor.npcId < 0 || static_cast<size_t>(actor.npcId) >= pNPCStats->pNPCData.size())
                throw Exception("MM8 actor has an unsupported NPC link {}", actor.npcId);
    } else {
        pNPCStats->uNewlNPCBufPos = 0;

        for (Actor &actor : pActors) {
            MonsterTier tier = monsterTierForMonsterId(actor.monsterInfo.id);
            if (tier == MONSTER_TIER_A)
                continue; // Weakest peasants are just peasants.

            if (actor.npcId && actor.npcId < 5000)
                continue;

            if (isPeasant(actor.monsterInfo.id)) {
                pNPCStats->InitializeAdditionalNPCs(
                    &pNPCStats->pAdditionalNPC[pNPCStats->uNewlNPCBufPos],
                    actor.monsterInfo.id, HOUSE_INVALID, engine->_currentLoadedMapId);
                actor.npcId = pNPCStats->uNewlNPCBufPos + 5000;
                pNPCStats->uNewlNPCBufPos++;
                continue;
            }

            actor.npcId = 0;
        }
    }

    pGameLoadingUI_ProgressBar->Progress();

    pGameLoadingUI_ProgressBar->Progress();

    if (engine->config->debug.NoActors.value()) {
        pActors.clear();
        nextActorReuseScanStart = 0;
    }
    if (engine->config->debug.NoDecorations.value())
        pLevelDecorations.clear();
    initDecorationEvents();

    pGameLoadingUI_ProgressBar->Progress();

    pCamera3D->vCameraPos.x = 0;
    pCamera3D->vCameraPos.y = 0;
    pCamera3D->vCameraPos.z = 100;
    pCamera3D->_viewPitch = 0;
    pCamera3D->_viewYaw = 0;
    if (pParty->pPickedItem.itemId != ITEM_NULL)
        mouse->SetCursorBitmapFromItemID(pParty->pPickedItem.itemId);
}

//----- (0042F3D6) --------------------------------------------------------
void InitializeTurnBasedAnimations(void *_this) {
    uSpriteID_Spell11 = pSpriteFrameTable->FastFindSprite("spell11");

    turnBasedOverlay.loadIcons();
}

//----- (0046BDA8) --------------------------------------------------------
int GetGravityStrength() {
    const int gravity = engine->config->gameplay.Gravity.value();
    if (engine->gameTitle() == GameTitle::MM8 && engine->IsUnderwater())
        return std::min(gravity, 1); // MM8-Rel.exe 0x46BAB0 pulls with 1 underwater and 5 elsewhere.
    return gravity;
}

void sub_44861E_set_texture_indoor(unsigned int uFaceCog, std::string_view filename) {
    for (unsigned i = 0; i < pIndoor->faces.size(); ++i) {
        if (pIndoor->faces[i].cogNumber == uFaceCog) {
            pIndoor->faces[i].SetTexture(filename);
        }
    }
}

void sub_44861E_set_texture_outdoor(unsigned int uFaceCog, std::string_view filename) {
    for (BLVFace &face : pOutdoor->faces)
        if (face.cogNumber == uFaceCog)
            face.SetTexture(filename);
}

void setTexture(unsigned int uFaceCog, std::string_view pFilename) {
    if (uFaceCog) {
        // unsigned int texture = pBitmaps_LOD->LoadTexture(pFilename);
        // if (texture != -1)
        {
            if (uCurrentlyLoadedLevelType == LEVEL_INDOOR) {
                sub_44861E_set_texture_indoor(uFaceCog, pFilename);
            } else {
                sub_44861E_set_texture_outdoor(uFaceCog, pFilename);
            }
        }
    }
}

void setFacesBit(int sCogNumber, FaceAttribute bit, int on) {
    if (sCogNumber) {
        if (uCurrentlyLoadedLevelType == LEVEL_INDOOR) {
            for (unsigned i = 0; i < pIndoor->faces.size(); ++i) {
                if (pIndoor->faces[i].cogNumber == sCogNumber) {
                    if (on) {
                        pIndoor->faces[i].attributes |= bit;
                    } else {
                        pIndoor->faces[i].attributes &= ~bit;
                    }
                }
            }
        } else {
            for (BLVFace &face : pOutdoor->faces) {
                if (face.cogNumber == sCogNumber) {
                    if (on) {
                        face.attributes |= bit;
                    } else {
                        face.attributes &= ~bit;
                    }
                }
            }
        }
    }
}

void setDecorationSprite(uint16_t uCog, bool bHide, std::string_view pFileName) {
    for (size_t i = 0; i < pLevelDecorations.size(); i++) {
        if (pLevelDecorations[i].uCog == uCog) {
            if (!pFileName.empty() && pFileName != "0") {
                pLevelDecorations[i].uDecorationDescID = pDecorationTable->decorationId(pFileName);
            }

            if (bHide) {
                pLevelDecorations[i].uFlags &= ~LEVEL_DECORATION_INVISIBLE;
            } else {
                pLevelDecorations[i].uFlags |= LEVEL_DECORATION_INVISIBLE;
            }
        }
    }
}

//----- (004356FF) --------------------------------------------------------
void back_to_game() {
    holdingMouseRightButton = false;
    rightClickItemActionPerformed = false;
    identifyOrRepairReactionPlayed = false;
    monsterIdReactionPlayed = false;

    pGUIWindow_ScrollWindow = nullptr;

    if (current_screen_type == SCREEN_GAME && sCurrentMenuID == MENU_NONE && !pGUIWindow_CastTargetedSpell) {
        gameTimer->setPaused(false);
    }
}

/**
 * @offset 0x4942AB
 *
 * Heals a roster character outside the party at dawn.
 *
 * @param character                     Roster character outside the party.
 */
static void restOutsideParty(Character &character) {
    for (SpellBuff &buff : character.pCharacterBuffs)
        buff.Reset();
    for (SpellBuff &buff : character.mm8CharacterBuffs)
        buff.Reset();
    character.resetTempBonuses();
    if (character.conditions.hasAny({CONDITION_DEAD, CONDITION_PETRIFIED, CONDITION_ERADICATED}))
        return;

    for (Condition condition : {CONDITION_UNCONSCIOUS, CONDITION_DRUNK, CONDITION_FEAR, CONDITION_SLEEP, CONDITION_WEAK})
        character.conditions.reset(condition);
    character.timeToRecovery = 0_ticks;
    character.health = character.GetMaxHealth();
    character.mana = character.GetMaxMana();
    int divisor = 1;
    if (character.conditions.hasAny({CONDITION_POISON_SEVERE, CONDITION_DISEASE_SEVERE}))
        divisor = 4;
    else if (character.conditions.hasAny({CONDITION_POISON_MEDIUM, CONDITION_DISEASE_MEDIUM}))
        divisor = 3;
    else if (character.conditions.hasAny({CONDITION_POISON_WEAK, CONDITION_DISEASE_WEAK}))
        divisor = 2;
    character.health /= divisor;
    character.mana /= divisor;
    if (character.conditions.has(CONDITION_INSANE))
        character.mana = 0;
}

//----- (00494035) --------------------------------------------------------
void _494035_timed_effects__water_walking_damage__etc(Duration dt) {
    Time oldTime = pParty->GetPlayingTime();
    Time newTime = oldTime + dt;
    pParty->GetPlayingTime() = newTime;
    const int oldHour = pParty->uCurrentHour;
    const int oldDayOfMonth = pParty->uCurrentDayOfMonth;

    CivilTime time = pParty->GetPlayingTime().toCivilTime();
    pParty->uCurrentTimeSecond = time.second;
    pParty->uCurrentMinute = time.minute;
    pParty->uCurrentHour = time.hour;
    pParty->uCurrentMonthWeek = time.week - 1;
    pParty->uCurrentDayOfMonth = time.day - 1;
    pParty->uCurrentMonth = time.month - 1;
    pParty->uCurrentYear = time.year;

    // New day dawns at 3am.
    Time next3am = Time::fromDurationSinceSilence((oldTime.toDurationSinceSilence() - Duration::fromHours(3)).roundedUp(Duration::fromDays(1)) + Duration::fromHours(3));
    const bool isMM6 = engine->gameTitle() == GameTitle::MM6;
    const mm6::MonthStartRule monthStartRule = engine->gameTitle() == GameTitle::MM6 && engine->config->gameplay.FixNewDayAtMonthStart.value()
        ? mm6::MONTH_START_GRAYFACE : mm6::MONTH_START_VANILLA;
    if (isMM6 ? mm6::isNewDay(oldHour, oldDayOfMonth, pParty->uCurrentHour, pParty->uCurrentDayOfMonth, monthStartRule) : oldTime < next3am && newTime >= next3am) {
        pParty->pHirelings[0].hasUsedAbility = false;
        pParty->pHirelings[1].hasUsedAbility = false;

        for (unsigned i = 0; i < pNPCStats->uNumNewNPCs; ++i)
            pNPCStats->pNPCData[i].hasUsedAbility = false;

        if (isMM6) {
            mm6::startNewDay(*pParty, *grng);
        } else if (++pParty->days_played_without_rest > 1) {
            for (Character &character : pParty->pCharacters)
                character.SetCondWeakWithBlockCheck(0);

            // starving
            if (pParty->GetFood() > 0) {
                pParty->TakeFood(1);
            } else {
                for (Character &character : pParty->pCharacters) {
                    character.health = character.health / (pParty->days_played_without_rest + 1) + 1;
                }
            }

            // players go insane without rest
            if (pParty->days_played_without_rest > 3) {
                for (Character &character : pParty->pCharacters) {
                    character.resetTempBonuses();
                    if (!character.IsPetrified() && !character.IsEradicated() && !character.IsDead()) {
                        if (grng->random(100) < 5 * pParty->days_played_without_rest) {
                            character.SetCondDeadWithBlockCheck(0);
                            if (engine->gameTitle() == GameTitle::MM8)
                                continue; // MM8-Rel.exe 0x494212 skips the madness roll for a character who dies.
                        }
                        if (grng->random(100) < 10 * pParty->days_played_without_rest)
                            character.SetCondInsaneWithBlockCheck(0);
                    }
                }
            }
        }
        if (uCurrentlyLoadedLevelType == LEVEL_OUTDOOR)
            pOutdoor->SetFog();

        for (Character &character : pParty->pCharacters) {
            character.uNumDivineInterventionCastsThisDay = 0;
            character.uNumArmageddonCasts = 0;
            character.uNumFireSpikeCasts = 0; // TODO(pskelton): adding this here for now but behaviour around firespike permanence needs checking
        }

        if (engine->gameTitle() == GameTitle::MM8) {
            for (size_t roster = 0; roster < pParty->pCharacters.rosterSize(); ++roster)
                if (!pParty->pCharacters.activeIndexForRoster(roster))
                    restOutsideParty(pParty->pCharacters.rosterAt(roster));
        }
    }

    // TODO(pskelton): do water and lava damage need to be more accurate to dt?
    const bool levitates = engine->gameTitle() == GameTitle::MM8 && mm8::partyLevitates(); // MM8-Rel.exe 0x494404 and 0x494516.

    auto hazardDue = [] {
        return engine->gameTitle() == GameTitle::MM8
            ? mm8::hazardDamageDue(pParty->_6FC_water_lava_timer, pParty->GetPlayingTime())
            : pParty->_6FC_water_lava_timer < pParty->GetPlayingTime();
    };

    // water damage
    if (pParty->uFlags & PARTY_FLAG_WATER_DAMAGE && !levitates && hazardDue()) {
        pParty->_6FC_water_lava_timer = engine->gameTitle() == GameTitle::MM8
            ? mm8::nextHazardDamageDeadline(pParty->GetPlayingTime(), false) : pParty->GetPlayingTime() + 128_ticks;
        // MM8-Rel.exe 0x494480 exempts native item 528, not the MM7 item with the same artifact role.
        const ItemId waterArtifact = engine->gameTitle() == GameTitle::MM8
            ? static_cast<ItemId>(528) : ITEM_RELIC_HARECKS_LEATHER;
        for (Character &character : pParty->pCharacters) {
            if (character.wearsItem(waterArtifact) ||
                (engine->gameTitle() == GameTitle::MM7 && character.wearsItem(ITEM_ARTIFACT_LADYS_ESCORT)) ||
                character.wearsEnchantedItem(ITEM_ENCHANTMENT_OF_WATER_WALKING) ||
                character.pCharacterBuffs[CHARACTER_BUFF_WATER_WALK].Active()) {
                character.playEmotion(PORTRAIT_SMILE, 0_ticks);
            } else if (engine->gameTitle() == GameTitle::MM8 || !character.hasUnderwaterSuitEquipped()) {
                const DamageType damageType = engine->gameTitle() == GameTitle::MM8 &&
                    engine->config->gameplay.FixMM8WaterDamage.value() ? DAMAGE_WATER : DAMAGE_FIRE;
                character.receiveDamage((int64_t)character.GetMaxHealth() * 0.1, damageType);
                engine->_statusBar->setEventShort(LSTR_YOU_ARE_DROWNING);
            } else {
                character.playEmotion(PORTRAIT_SMILE, 0_ticks);
            }
        }
    }

    // lava damage
    if (pParty->uFlags & PARTY_FLAG_BURNING && !levitates && hazardDue()) {
        pParty->_6FC_water_lava_timer = engine->gameTitle() == GameTitle::MM8
            ? mm8::nextHazardDamageDeadline(pParty->GetPlayingTime(), true) : pParty->GetPlayingTime() + 128_ticks;

        for (Character &character : pParty->pCharacters) {
            character.receiveDamage((int64_t)character.GetMaxHealth() * 0.1, DAMAGE_FIRE);
        }
        engine->_statusBar->setEventShort(LSTR_YOU_ARE_BURNING);
    }

    RegeneratePartyHealthMana();

    // TODO(captainurist): #time drop once we move to msecs in duration.
    Duration recoveryTimeDt = dt;
    recoveryTimeDt += pParty->_roundingDt;
    pParty->_roundingDt = 0_ticks;
    const bool runMark = engine->gameTitle() == GameTitle::MM8 || engine->config->gameplay.FixStandingRunRecovery.value();
    const bool running = runMark ? pParty->_ranSinceRecovery : pParty->uFlags2 & PARTY_FLAGS_2_RUNNING;
    pParty->_ranSinceRecovery = false;
    if (running && recoveryTimeDt > 0_ticks) {  // half recovery speed if party is running
        pParty->_roundingDt = recoveryTimeDt % 2_ticks;
        recoveryTimeDt /= 2;
    }

    unsigned numPlayersCouldAct = pParty->pCharacters.size();
    for (Character &character : pParty->pCharacters) {
        if (character.timeToRecovery && recoveryTimeDt > 0_ticks)
            character.Recover(recoveryTimeDt);

        if (engine->gameTitle() == GameTitle::MM6) {
            if (character.health <= -std::max(1, character.GetMaxHealth()) && !character.conditions.has(CONDITION_DEAD)) {
                character.conditions.set(CONDITION_DEAD, pParty->GetPlayingTime());
            } else if (character.health <= 0 && !character.conditions.has(CONDITION_UNCONSCIOUS)) {
                character.conditions.set(CONDITION_UNCONSCIOUS, pParty->GetPlayingTime());
            }
        } else if (character.GetBaseEndurance() + character.health >= 1 ||
                   character.pCharacterBuffs[CHARACTER_BUFF_PRESERVATION].Active()) {
            if (character.health < 1)
                character.SetCondition(CONDITION_UNCONSCIOUS, 0);
        } else {
            character.SetCondition(CONDITION_DEAD, 0);
        }

        if (!character.CanAct()) {
            --numPlayersCouldAct;
        }

        for (auto &playerBuff : character.pCharacterBuffs) {
            playerBuff.IsBuffExpiredToTime(pParty->GetPlayingTime());
        }
        for (SpellBuff &buff : character.mm8CharacterBuffs)
            buff.IsBuffExpiredToTime(pParty->GetPlayingTime());

        if (character.pCharacterBuffs[CHARACTER_BUFF_HASTE].Expired()) {
            character.SetCondition(CONDITION_WEAK, 0);
            character.pCharacterBuffs[CHARACTER_BUFF_HASTE].Reset();
        }
    }

    for (auto &partyBuff : pParty->pPartyBuffs) {
        if (partyBuff.IsBuffExpiredToTime(pParty->GetPlayingTime()) == 1) {
            /* Do nothing, check above has side effects. */
        }
    }

    if (pParty->pPartyBuffs[PARTY_BUFF_HASTE].Expired()) {
        if (engine->gameTitle() != GameTitle::MM6)
            for (Character &character : pParty->pCharacters)
                character.SetCondition(CONDITION_WEAK, 0);
        pParty->pPartyBuffs[PARTY_BUFF_HASTE].Reset();
    }

    // Check if Fly/Water Walk caster can act
    for (PartyBuff buffIdx : {PARTY_BUFF_WATER_WALK, PARTY_BUFF_FLY}) {
        SpellBuff *pBuff = &pParty->pPartyBuffs[buffIdx];
        if (pBuff->Inactive()) {
            continue;
        }

        if (!pBuff->isGM) {
            Character *caster = mm8::resolvePartyBuffCaster(pParty->pCharacters, pBuff->caster);
            if (!caster || !caster->CanAct()) {
                pBuff->Reset();
                if (buffIdx == PARTY_BUFF_FLY) {
                    pParty->bFlying = false;
                }
            }
        }
    }

    maybeWakeSoloSurvivor();
    updatePartyDeathState();
    dropFocusFromIncapacitatedCharacter();
}

void maybeWakeSoloSurvivor() {
    if (current_screen_type == SCREEN_REST)
        return;

    if (pParty->canActCount() != 0)
        return;

    // Try waking up a single character.
    for (Character &character : pParty->pCharacters) {
        if (character.conditions.has(CONDITION_SLEEP)) {
            if (character.conditions.hasNone({ CONDITION_PARALYZED, CONDITION_UNCONSCIOUS, CONDITION_DEAD, CONDITION_PETRIFIED, CONDITION_ERADICATED })) {
                character.conditions.reset(CONDITION_SLEEP);
                pParty->setActiveToFirstCanAct();
                break;
            }
        }
    }
}

void updatePartyDeathState() {
    if (current_screen_type != SCREEN_REST && pParty->canActCount() == 0)
        uGameState = GAME_STATE_PARTY_DIED;
}

void dropFocusFromIncapacitatedCharacter() {
    if (current_screen_type != SCREEN_REST && pParty->hasActiveCharacter() && !pParty->activeCharacter().CanAct())
        pParty->switchToNextActiveCharacter();
}

void RegeneratePartyHealthMana() {
    Duration newTime = pParty->GetPlayingTime().toDurationSinceSilence();
    Duration oldTime = pParty->last_regenerated.toDurationSinceSilence();

    // This used to trigger if:
    // - Current time is at a 5-min mark (time.toMinutes() % 5 == 0),
    // - Or if at least 5 mins have passed.
    //
    // And then there was a loop that went in 5-min increments to do regen several times if for example 15 minutes have
    // passed.
    //
    // New logic is:
    // - Calculate the number of 5-min ticks that have passed. E.g. there is only one 5-min tick between 1 and 9.
    // - Do a single run of the logic below.

    auto ticksBetween = [](Duration lo, Duration hi, Duration interval) {
        // Calculate # of interval-spaced ticks in [lo, hi).
        Duration loUp = lo.roundedUp(interval);
        Duration hiDn = (hi - 1_ticks).roundedDown(interval);
        return (hiDn - loUp) / interval + 1;
    };

    int ticks5 = ticksBetween(oldTime, newTime, Duration::fromMinutes(5));
    if (ticks5 <= 0)
        return;

    // TODO: actually this looks like it never triggers.
    // we get cursed_times, which is a time the character was cursed since the start of the game (a very large number),
    // and compare it with times_triggered, which is a small number

    // See #123 for discussion about this logic.
    // Curse processing seems to be broken here.
#if 0
    // chance to flight break due to a curse
    if (pParty->FlyActive()) {
        if (pParty->bFlying) {
            if (!(pParty->pPartyBuffs[PARTY_BUFF_FLY].uFlags & 1)) {
                // uPower is 0 for GM, 1 for every other skill level
                unsigned short spell_power = times_triggered * pParty->pPartyBuffs[PARTY_BUFF_FLY].uPower;

                int caster = pParty->pPartyBuffs[PARTY_BUFF_FLY].uCaster - 1;
                GameTime cursed_times = pParty->pCharacters[caster].conditions.Get(CONDITION_CURSED);
                if (cursed_times.Valid() && cursed_times.value < spell_power) {
                    // TODO: cursed_times was a pointer before, and we had cursed_times = 0 here,
                    // was this meant to cancel the curse?
                    pParty->uFlags &= 0xFFFFFFBF;
                    pParty->bFlying = false;
                }
            }
        }
    }
#endif

    // See #123 for discussion about this logic.
    // And also current code seems to be broken because it plainly curses Water Walk caster.
#if 0
    // chance to waterwalk drowning due to a curse
    if (pParty->WaterWalkActive()) {
        if (pParty->uFlags & PARTY_FLAG_STANDING_ON_WATER) {
            if (!(pParty->pPartyBuffs[PARTY_BUFF_WATER_WALK].uFlags & 1)) {  // taking on water
                int caster = pParty->pPartyBuffs[PARTY_BUFF_WATER_WALK].uCaster - 1;
                GameTime cursed_times = pParty->pCharacters[caster].conditions.Get(CONDITION_CURSED);
                cursed_times.value -= times_triggered;
                if (cursed_times.value <= 0) {
                    cursed_times.value = 0;
                    pParty->uFlags &= ~PARTY_FLAG_STANDING_ON_WATER;
                }
                pParty->pCharacters[caster].conditions.set(CONDITION_CURSED, cursed_times);
            }
        }
    }
#endif

    // Mana drain from flying
    // GM does not drain
    if (!engine->config->debug.AllMagic.value() && pParty->FlyActive() && !pParty->pPartyBuffs[PARTY_BUFF_FLY].isGM) {
        if (pParty->bFlying) {
            Character *caster = mm8::resolvePartyBuffCaster(pParty->pCharacters, pParty->pPartyBuffs[PARTY_BUFF_FLY].caster);
            if (!caster) {
                pParty->pPartyBuffs[PARTY_BUFF_FLY].Reset(); // External flag0 has no member whose mana can pay.
                pParty->bFlying = false;
            } else if (engine->gameTitle() == GameTitle::MM8) {
                // MM8-Rel.exe 0x493ACF..493AEC retains the low32 product and clamps only a negative result bit.
                const uint32_t drain = static_cast<uint32_t>(ticks5) * pParty->pPartyBuffs[PARTY_BUFF_FLY].power;
                const int32_t remaining = std::bit_cast<int32_t>(static_cast<uint32_t>(caster->mana) - drain);
                caster->mana = std::max(0, remaining);
                if (remaining < 0) {
                    pParty->bFlying = false;
                    pParty->uFlags &= ~static_cast<PartyFlag>(0x40);
                }
            } else {
                if (engine->gameTitle() == GameTitle::MM6 && caster->mana < ticks5)
                    pParty->bFlying = false; // MM6 drops the party once the drain would take the caster below zero.
                caster->mana = std::max(0, caster->mana - ticks5);
            }
        }
    }

    // Mana drain from water walk
    // GM does not drain
    if (!engine->config->debug.AllMagic.value() && pParty->WaterWalkActive() && !pParty->pPartyBuffs[PARTY_BUFF_WATER_WALK].isGM) {
        if (pParty->uFlags & PARTY_FLAG_STANDING_ON_WATER) {
            Character *caster = mm8::resolvePartyBuffCaster(pParty->pCharacters, pParty->pPartyBuffs[PARTY_BUFF_WATER_WALK].caster);

            int ticksW = ticks5;
            // Vanilla bug: Water Walk drains mana with the same speed as Fly.
            if (engine->config->gameplay.FixWaterWalkManaDrain.value())
                ticksW = ticksBetween(oldTime, newTime, Duration::fromMinutes(20));

            if (caster) {
                caster->mana = std::max(0, caster->mana - ticksW);
            } else {
                pParty->pPartyBuffs[PARTY_BUFF_WATER_WALK].Reset();
                pParty->uFlags &= ~PARTY_FLAG_STANDING_ON_WATER;
            }
        }
    }

    // Immolation fire spell aura damage.
    // Note that immolation hits only once, even if we have more than 1 tick. This is intentional, because why would you
    // care about immolation if you're traveling, or if you're in jail? You won't be getting several ticks here during
    // normal gameplay.
    if (pParty->ImmolationActive()) {
        SpriteObject spellSprite;
        spellSprite.containing_item.Reset();
        spellSprite.spell_level = pParty->pPartyBuffs[PARTY_BUFF_IMMOLATION].power;
        spellSprite.spell_skill = pParty->ImmolationSkillLevel();
        spellSprite.spriteId = SPRITE_SPELL_FIRE_IMMOLATION;
        spellSprite.uSpellID = SPELL_FIRE_IMMOLATION;
        spellSprite.uObjectDescID = pObjectTable->ObjectIDByItemID(SpellSpriteMapping[SPELL_FIRE_IMMOLATION]);
        spellSprite.field_60_distance_related_prolly_lod = 0;
        spellSprite.uAttributes = 0;
        spellSprite.uSectorID = 0;
        spellSprite.timeSinceCreated = 0_ticks;
        int caster = pParty->pPartyBuffs[PARTY_BUFF_IMMOLATION].caster;
        if (engine->gameTitle() == GameTitle::MM8 && caster != -1) {
            mm8::resolvePartyBuffCaster(pParty->pCharacters, caster); // Validate retained provenance, including inactive owners.
            spellSprite.spell_caster_pid = Pid(OBJECT_Character, caster);
        } else {
            // Existing external-effect attribution policy; this does not change the buff's external metadata.
            // Native external Immolation attribution remains a separate audit from retained member ownership.
            if (caster == -1)
                caster = pParty->hasActiveCharacter() ? pParty->activeCharacterIndex() : 0;
            spellSprite.spell_caster_pid = mm8::worldCharacterSource(pParty->pCharacters, caster);
        }
        spellSprite.uFacing = 0;

        int actorsAffectedByImmolation[100];
        size_t numberOfActorsAffected = pParty->immolationAffectedActors(actorsAffectedByImmolation, 100, 307);
        int totalDmg = 0; int hitCount = 0;
        for (size_t idx = 0; idx < numberOfActorsAffected; ++idx) {
            int actorID = actorsAffectedByImmolation[idx];
            spellSprite.vPosition.x = pActors[actorID].pos.x;
            spellSprite.vPosition.y = pActors[actorID].pos.y;
            spellSprite.vPosition.z = pActors[actorID].pos.z;
            spellSprite.spell_target_pid = Pid(OBJECT_Actor, actorID);
            int thisDmg = Actor::DamageMonsterFromParty(Pid(OBJECT_Sprite, spellSprite.Create(0, 0, 0, 0)), actorID, Vec3f());
            if (thisDmg) hitCount++;
            totalDmg += thisDmg;
        }

        // Override status bar
        if (engine->config->settings.ShowHits.value() && totalDmg > 0) {
            engine->_statusBar->setEvent(LSTR_IMMOLATION_DAMAGE, totalDmg, hitCount);
        }
    }

    for (Character &character : pParty->pCharacters) {
        if (engine->gameTitle() == GameTitle::MM8) {
            RegenData sources;
            for (const auto item : character.inventory.functionalEquipment()) {
                const auto effect = mm8::equipmentRegeneration(item->itemId, item->specialEnchantment);
                sources.hpRegen += effect.health;
                sources.spRegen += effect.mana;
            }
            // GOG493D76/493DE5/493E82 gate HP, but the SP increment493EDE does not share those gates.
            if (!character.conditions.hasAny({CONDITION_DEAD, CONDITION_ERADICATED})) {
                const auto skill = character.getActualSkillValue(SKILL_REGENERATION);
                sources.hpSkillRegen = mm8::regenerationSkillHealing(skill.level(), skill.mastery());
                const auto &buff = character.pCharacterBuffs[CHARACTER_BUFF_REGENERATION];
                if (buff.Active())
                    sources.hpSpellRegen = buff.power;
            } else {
                sources.hpRegen = 0;
            }
            character.tickRegeneration(ticks5, sources);
            if (character.health > 0 && character.conditions.has(CONDITION_UNCONSCIOUS))
                character.conditions.reset(CONDITION_UNCONSCIOUS);
            continue; // MM7's Ethric, Warlock, Lich-jar and Zombie consumers are foreign to MM8.
        }
        if (character.conditions.hasAny({CONDITION_DEAD, CONDITION_ERADICATED}))
            continue; // No HP/MP regen/drain for dead characters.

        RegenData thisChar;
        bool drainedByHades = false;
        // Item regeneration
        for (InventoryEntry item : character.inventory.functionalEquipment()) {
            if (engine->gameTitle() == GameTitle::MM6 && mm6::isArtifactOrRelic(item->itemId)) {
                if (std::to_underlying(item->itemId) == 407) // Pellinore, MM6.exe 0x487BB5.
                    thisChar.hpRegen++;
                if (std::to_underlying(item->itemId) == 415) // Hades.
                    drainedByHades = true;
            } else if (!isRegular(item->itemId)) {
                if (item->itemId == ITEM_RELIC_ETHRICS_STAFF) {
                    bool undead = character.classType == CLASS_LICH || character.conditions.has(CONDITION_ZOMBIE);
                    if (!undead) // Vanilla bug: the staff drained every wielder, while its description only has it drain mortals.
                        character.health -= ticks5;
                }
                if (item->itemId == ITEM_ARTIFACT_HERMES_SANDALS) {
                    thisChar.hpRegen++;
                    thisChar.spRegen++;
                }
                if (item->itemId == ITEM_ARTIFACT_MINDS_EYE) {
                    thisChar.spRegen++;
                }
                if (item->itemId == ITEM_ARTIFACT_HEROS_BELT) {
                    thisChar.hpRegen++;
                }
            } else {
                ItemEnchantment special_enchantment = item->specialEnchantment;
                if (special_enchantment == ITEM_ENCHANTMENT_OF_REGENERATION
                    || special_enchantment == ITEM_ENCHANTMENT_OF_LIFE
                    || special_enchantment == ITEM_ENCHANTMENT_OF_PHOENIX
                    || special_enchantment == ITEM_ENCHANTMENT_OF_TROLL) {
                    thisChar.hpRegen++;
                }

                if (special_enchantment == ITEM_ENCHANTMENT_OF_MANA
                    || special_enchantment == ITEM_ENCHANTMENT_OF_ECLIPSE
                    || special_enchantment == ITEM_ENCHANTMENT_OF_UNICORN) {
                    thisChar.spRegen++;
                }

                if (special_enchantment == ITEM_ENCHANTMENT_OF_PLENTY) {
                    thisChar.hpRegen++;
                    thisChar.spRegen++;
                }
            }
        }

        // Regeneration buff.
        if (character.pCharacterBuffs[CHARACTER_BUFF_REGENERATION].Active()) {
            const int perPower = engine->gameTitle() == GameTitle::MM8 ? 1 : 5; // MM8-Rel.exe 0x493E01 heals the power itself.
            thisChar.hpSpellRegen = perPower * character.pCharacterBuffs[CHARACTER_BUFF_REGENERATION].power;
        }

        // Warlock mana regen.
        if (PartyHasDragon() && character.classType == CLASS_WARLOCK) {
            thisChar.spRegen++;
        }

        // Lich mana/health drain/regen.
        if (character.classType == CLASS_LICH) {
            bool lich_has_jar = false;
            for (InventoryEntry jar : character.inventory.entries(ITEM_QUEST_LICH_JAR_FULL))
                if (jar->lichJarCharacterIndex == character.characterIndex())
                    lich_has_jar = true;

            if (lich_has_jar) {
                thisChar.spRegen++;
            } else {
                character.health = std::min(character.health, std::max(character.GetMaxHealth() / 2, character.health - 2 * ticks5));
                character.mana = std::min(character.mana, std::max(character.GetMaxMana() / 2, character.mana - 2 * ticks5));
            }
        }

        character.tickRegeneration(ticks5, thisChar);

        // Zombie mana/health drain.
        if (character.conditions.has(CONDITION_ZOMBIE)) {
            character.health = std::min(character.health, std::max(character.GetMaxHealth() / 2, character.health - ticks5));
            character.mana = std::max(0, character.mana - ticks5);
        }

        // Wake up unconscious chars due to hp regen.
        if (character.health > 0 && character.conditions.has(CONDITION_UNCONSCIOUS))
            character.conditions.reset(CONDITION_UNCONSCIOUS);

        if (engine->gameTitle() == GameTitle::MM6) {
            if (drainedByHades)
                mm6::drainHadesWielder(character, ticks5, pParty->GetPlayingTime());
            continue;
        }

        // Knock out / kill chars due to hp drain.
        if (character.health <= 0) {
            int enduranceCheck = character.health + character.GetBaseEndurance();
            Condition targetCondition = enduranceCheck >= 1 || character.pCharacterBuffs[CHARACTER_BUFF_PRESERVATION].Active() ? CONDITION_UNCONSCIOUS : CONDITION_DEAD;
            if (!character.conditions.has(targetCondition))
                character.conditions.set(targetCondition, pParty->GetPlayingTime());
        }
    }

    pParty->last_regenerated = pParty->GetPlayingTime();
}

Duration timeUntilDawn() {
    Time now = pParty->GetPlayingTime();
    Time next5am = Time::fromDurationSinceSilence((now.toDurationSinceSilence() - Duration::fromHours(5) + 1_ticks).roundedUp(Duration::fromDays(1)) + Duration::fromHours(5));
    return next5am - now;
}

void initLevelStrings(const Blob &blob) {
    engine->_levelStrings.clear();

    int offs = 0;
    while (offs < blob.size()) {
        const char *nextNullTerm = (const char*)memchr(&blob.str()[offs], '\0', blob.size() - offs);
        size_t stringSize = nextNullTerm ? (nextNullTerm - &blob.str()[offs]) : (blob.size() - offs);
        engine->_levelStrings.push_back(trimRemoveQuotes(std::string(&blob.str()[offs], stringSize)));
        offs += stringSize + 1;
    }
}

void loadMapEventsAndStrings(MapId mapid) {
    std::string mapName = pMapTable->pInfos[mapid].fileName;
    std::string mapNameWithoutExt = mapName.substr(0, mapName.rfind('.'));

    initLevelStrings(engine->resources()->eventsData(fmt::format("{}.str", mapNameWithoutExt)));

    engine->_localEventMap = EvtProgram::load(engine->resources()->eventsData(fmt::format("{}.evt", mapNameWithoutExt)), engine->gameTitle());
}

bool _44100D_should_alter_right_panel() {
    return current_screen_type == SCREEN_NPC_DIALOGUE ||
           current_screen_type == SCREEN_CHARACTERS ||
           current_screen_type == SCREEN_HOUSE ||
           current_screen_type == SCREEN_SHOP_INVENTORY ||
           current_screen_type == SCREEN_CHANGE_LOCATION ||
           current_screen_type == SCREEN_INPUT_BLV ||
           current_screen_type == SCREEN_CASTING;
}

// TODO(captainurist): six more sites set _pendingTransition and uGameState by hand, route them through here.
void startMapTransition(const MapDestination &destination) {
    assert(destination.map() != MAP_INVALID);

    pAudioPlayer->stopSounds();

    // pGameLoadingUI_ProgressBar->Initialize(GUIProgressBar::TYPE_None);

    if (engine->gameTitle() == GameTitle::MM6)
        mm6::leaveMap(destination.map());
    if (engine->_currentLoadedMapId != destination.map())
        autoSave();
    if (engine->gameTitle() == GameTitle::MM8 && isCurrentMapArena())
        travelOnFoot(5); // MM8-Rel.exe 0x447FC4 walks the party home from the Arena.

    uGameState = GAME_STATE_CHANGE_LOCATION;
    engine->_pendingTransition = destination;
}

//----- (0044C28F) --------------------------------------------------------
void TeleportToNWCDungeon() {
    // return if we are already in the NWC dungeon
    if (engine->_currentLoadedMapId == MAP_STRANGE_TEMPLE) {
        return;
    }

    // start tranistion to dungeon
    pGameLoadingUI_ProgressBar->Initialize(GUIProgressBar::TYPE_Fullscreen);
    startMapTransition(MapDestination(pMapTable->GetMapInfo("nwc.blv"), MAP_START_POINT_PARTY));
    current_screen_type = SCREEN_GAME;
}
