#include "GUI/UI/MM8Hud.h"

#include <algorithm>
#include <array>
#include <string>
#include <utility>
#include <vector>

#include "Engine/Mods/MM8PrivateMods.h"
#include "Engine/AssetsManager.h"
#include "Engine/Engine.h"
#include "Engine/EngineIocContainer.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/MM8AppearanceGraphics.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Graphics/Viewport.h"
#include "Engine/Localization.h"
#include "Engine/mm7_data.h"
#include "Engine/Objects/Character.h"
#include "Engine/Party.h"
#include "Engine/SpellFxRenderer.h"
#include "Engine/Tables/IconFrameTable.h"
#include "Engine/Tables/PortraitFrameTable.h"
#include "Engine/Timer.h"
#include "Engine/TurnEngine/TurnEngine.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIFont.h"
#include "GUI/GUIWindow.h"
#include "GUI/HudPortraitAlertResources.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/UICharacter.h"
#include "GUI/UI/UIInventory.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UIMonsterLoot.h"
#include "GUI/UI/UIPopup.h"
#include "GUI/UI/UIStatusBar.h"

#include "Media/MediaPlayer.h"

#include "Utility/Math/TrigLut.h"

static int mm8LevitateIcon = -1;

static bool fullScreenMM8Window() {
    if (current_screen_type == SCREEN_BOOKS || current_screen_type == SCREEN_SPELL_BOOK ||
        current_screen_type == SCREEN_MENU || current_screen_type == SCREEN_OPTIONS || current_screen_type == SCREEN_KEYBOARD_OPTIONS ||
        current_screen_type == SCREEN_VIDEO_OPTIONS || current_screen_type == SCREEN_SAVEGAME || current_screen_type == SCREEN_LOADGAME)
        return true;
    const auto *record = dynamic_cast<GUIWindow_CharacterRecord *>(pGUIWindow_CurrentMenu.get());
    return record && record->isMM8Inspection() && record->inspectionSpellbookOpen();
}

void setMM8UserInterface() {
    game_ui_rightframe = nullptr;
    game_ui_bottomframe = nullptr;
    game_ui_topframe = nullptr;
    game_ui_leftframe = nullptr;
    game_ui_statusbar = nullptr;
    game_ui_minimap_frame = assets->getIcon(mm8HudMinimapFrame.name);
    game_ui_minimap_compass = assets->getIcon(mm8HudCompassStrip);
    game_ui_right_panel_frame = assets->getIcon("ib-mb-A");

    game_ui_player_alert_green = assets->getIcon(mm8HudAlertResources.green);
    game_ui_player_alert_yellow = assets->getIcon(mm8HudAlertResources.yellow);
    game_ui_player_alert_red = assets->getIcon(mm8HudAlertResources.red);
    game_ui_player_selection_frame = assets->getIcon(mm8HudSelectionRing);

    if (engine->config->gameplay.FixMM8InterfaceResources.value()) {
        ui_btn_npc_left = nullptr;
        ui_btn_npc_right = nullptr;
        ui_exit_cancel_button_background = assets->getLocalizedIcon(mm8SharedExitIcon);
    } else {
        ui_btn_npc_left = assets->getIcon("IB-NPCLD-A");
        ui_btn_npc_right = assets->getIcon("IB-NPCRD-A");
        ui_exit_cancel_button_background = assets->getIcon("ib-bcu-a");
    }

    game_ui_btn_cast = nullptr;
    game_ui_btn_rest = assets->getIcon(mm8HudTopBarButtons[1].normal);
    game_ui_btn_quickref = assets->getIcon(mm8HudTopBarButtons[2].normal);
    game_ui_btn_settings = assets->getIcon(mm8HudTopBarButtons[3].normal);
    game_ui_btn_zoomin = assets->getIcon(mm8HudMapPlusButton.normal);
    game_ui_btn_zoomout = assets->getIcon(mm8HudMapMinusButton.normal);

    game_ui_playerbuff_bless = nullptr;
    game_ui_playerbuff_preservation = nullptr;
    game_ui_playerbuff_hammerhands = nullptr;
    game_ui_playerbuff_pain_reflection = nullptr;

    game_ui_evtnpc = assets->getIcon("evtnpc");
    ui_character_inventory_background = assets->getIcon("fr_inven");

    messagebox_corner_y = assets->getIcon("cornr_ll");
    messagebox_corner_w = assets->getIcon("cornr_lr");
    messagebox_corner_x = assets->getIcon("cornr_ul");
    messagebox_corner_z = assets->getIcon("cornr_ur");
    messagebox_border_bottom = assets->getIcon("edge_btm");
    messagebox_border_left = assets->getIcon("edge_lf");
    messagebox_border_right = assets->getIcon("edge_rt");
    messagebox_border_top = assets->getIcon("edge_top");
    _591428_endcap = assets->getIcon("endcap");

    uGameUIFontMain = colorTable.White;
    uGameUIFontShadow = colorTable.Black;
}

/**
 * @param id                            Button id for tests.
 * @param rect                          Hit box as MM8-Rel.exe gives it, `w` by `h` pixels.
 * @param msg                           Message sent on click.
 * @param action                        Input action that also presses the button.
 * @param label                         Status bar text while the mouse is over the button.
 * @param textures                      The first one is drawn while the button is pressed.
 * @return                              The button, on the primary window.
 */
static GUIButton *createExactButton(std::string id, const Recti &rect, UIMessageType msg, InputAction action, std::string_view label,
                                    const std::vector<GraphicsImage *> &textures = {}) {
    return pPrimaryWindow->CreateButton(std::move(id), rect.topLeft(), {rect.w - 1, rect.h - 1}, BUTTON_TYPE_NORMAL, 0, msg, 0, action,
                                        label, textures);
}

static GUIButton *createTopBarButton(std::string id, const MM8HudButton &button, UIMessageType msg, InputAction action,
                                     std::string_view label) {
    GraphicsImage *pressed = assets->getIcon(button.pressed);
    return createExactButton(std::move(id), Recti(button.position, assets->getIcon(button.normal)->size()), msg, action, label, {pressed});
}

void createMM8HudButtons() {
    // MM8-Rel.exe gives these books one-pixel hot spots that only their keys reach, and binds the calendar key to the history book.
    pBtn_Quests = createExactButton("Game_QuestBook", {0, 0, 1, 1}, UIMSG_OpenQuestBook, INPUT_ACTION_OPEN_QUESTS, {});
    pBtn_Autonotes = createExactButton("Game_NotesBook", {2, 2, 1, 1}, UIMSG_OpenAutonotes, INPUT_ACTION_OPEN_AUTONOTES, {});
    pBtn_History = createExactButton("Game_HistoryBook", {580, 2, 1, 1}, UIMSG_OpenHistoryBook, INPUT_ACTION_OPEN_CALENDAR, {});
    pBtn_Calendar = nullptr;

    pBtn_CastSpell = createExactButton("Game_CastSpell", Recti(mm8HudRightBuffPanel.base.position, Sizei(64, 64)), UIMSG_SpellBookWindow,
                                       INPUT_ACTION_OPEN_SPELLBOOK, localization->str(LSTR_CAST_SPELL));
    const Recti minimapHover(498, 381, 125, 85);
    pPrimaryWindow->CreateButton("Game_Minimap", minimapHover.topLeft(), {minimapHover.w - 1, minimapHover.h - 1}, BUTTON_TYPE_NORMAL,
                                 UIMSG_ShowStatus_DateTime, UIMSG_MinimapHint, 0); // MM8-Rel.exe 0x4C9B46.

    // The native gold display is in the top score panel, not MM7's lower-right funds rectangle.
    pPrimaryWindow->CreateButton("Game_Gold", mm8HudGoldHoverRect.topLeft(),
        {mm8HudGoldHoverRect.w - 1, mm8HudGoldHoverRect.h - 1}, BUTTON_TYPE_NORMAL, UIMSG_ShowStatus_Funds, UIMSG_0, 0);

    pBtn_Maps = createTopBarButton("Game_MapBook", mm8HudTopBarButtons[0], UIMSG_OpenMapBook, INPUT_ACTION_OPEN_MAP, localization->str(LSTR_MAPS));
    pBtn_Rest = createTopBarButton("Game_Rest", mm8HudTopBarButtons[1], UIMSG_RestWindow, INPUT_ACTION_REST, localization->str(LSTR_REST));
    pBtn_QuickReference = createTopBarButton("Game_QuickReference", mm8HudTopBarButtons[2], UIMSG_QuickReference,
                                             INPUT_ACTION_OPEN_QUICK_REFERENCE, localization->str(LSTR_QUICK_REFERENCE));
    pBtn_GameSettings = createTopBarButton("Game_Options", mm8HudTopBarButtons[3], UIMSG_GameMenuButton, INPUT_ACTION_INVALID,
                                           localization->str(LSTR_GAME_OPTIONS));

    // MM8-Rel.exe's map+ zooms in and map- zooms out, the engine's messages are named the other way round.
    pBtn_ZoomIn = createExactButton("Game_ZoomIn", Recti(mm8HudMapPlusButton.position, game_ui_btn_zoomin->size()), UIMSG_ClickZoomInBtn,
                                    INPUT_ACTION_ZOOM_IN, localization->str(LSTR_ZOOM_IN));
    pBtn_ZoomOut = createExactButton("Game_ZoomOut", Recti(mm8HudMapMinusButton.position, game_ui_btn_zoomout->size()), UIMSG_ClickZoomOutBtn,
                                     INPUT_ACTION_ZOOM_OUT, localization->str(LSTR_ZOOM_OUT));

    pBtn_NPCLeft = nullptr;
    pBtn_NPCRight = nullptr;

    for (int i = 0; i < mm8HudPartySlotCount; i++) {
        constexpr std::array<InputAction, mm8HudPartySlotCount> actions = {
            INPUT_ACTION_SELECT_CHAR_1, INPUT_ACTION_SELECT_CHAR_2, INPUT_ACTION_SELECT_CHAR_3, INPUT_ACTION_SELECT_CHAR_4, INPUT_ACTION_SELECT_CHAR_5
        };
        const Recti rect(mm8HudPortraitPosition(i), mm8HudPortraitHitSize);
        pPrimaryWindow->CreateButton(fmt::format("Game_Character{}", i + 1), rect.topLeft(), {rect.w - 1, rect.h - 1}, BUTTON_TYPE_CHARACTER,
                                     UIMSG_ShowStatus_Player, UIMSG_SelectCharacter, i, actions[i]);
    }

    uIconIdx_FlySpell = pIconsFrameTable->animationId("spell21");
    uIconIdx_WaterWalk = pIconsFrameTable->animationId("spell27");
    mm8LevitateIcon = pIconsFrameTable->animationId("sp109");
}

static void drawImage(const MM8HudImage &image) {
    render->DrawQuad2D(assets->getIcon(image.name), image.position);
}

static void drawBuffPanel(const MM8HudBuffPanel &panel) {
    drawImage(panel.base);
    for (int i = 0; i < panel.count; i++)
        if (pParty->pPartyBuffs[static_cast<PartyBuff>(panel.buffs[i])].Active()) // MM8 numbers party buffs as MM7 does.
            render->DrawQuad2D(assets->getIcon(panel.overlays[i]), panel.base.position);
}

static void drawMovementIcons() {
    if (current_screen_type != SCREEN_GAME && current_screen_type != SCREEN_NPC_DIALOGUE)
        return;

    // Flight and water walk animations are slowed down as in MM7.
    const Duration frameTime = animTimer->time() * 50 / 128;
    Pointi position(8, 76);
    if (pParty->FlyActive()) {
        render->DrawQuad2D(pIconsFrameTable->animationFrame(uIconIdx_FlySpell, pParty->bFlying ? frameTime : 0_ticks), position);
        position.y += 76;
    }
    if (pParty->WaterWalkActive()) {
        const bool onWater = pParty->uFlags & PARTY_FLAG_STANDING_ON_WATER;
        render->DrawQuad2D(pIconsFrameTable->animationFrame(uIconIdx_WaterWalk, onWater ? frameTime : 0_ticks), position);
        position.y += 76;
    }
    const bool levitating = std::ranges::any_of(pParty->pCharacters, [](const Character &character) {
        return character.mm8CharacterBuffs[CHARACTER_BUFF_MM8_LEVITATE].Active();
    });
    if (levitating)
        render->DrawQuad2D(pIconsFrameTable->animationFrame(mm8LevitateIcon, frameTime), position);
}

static GraphicsImage *portraitImage(int index) {
    Character &character = pParty->pCharacters[index];
    GraphicsImage *optional = optionalMM8Portrait(character);
    if (optional)
        return optional;
    if (character.IsEradicated())
        return game_ui_player_face_eradicated;
    if (character.IsDead())
        return game_ui_player_face_dead;

    const int frame = character.portrait == PORTRAIT_TALK ? character.talkAnimation.currentFrameIndex() :
        pPortraitFrameTable->animationFrameIndex(pPortraitFrameTable->animationId(character.portrait), character.portraitTimePassed);
    character.portraitImageIndex = frame - 1;
    if (auto *registered = registeredMM8Portrait(character, character.portraitImageIndex))
        return registered;
    return game_ui_player_faces[index][character.portraitImageIndex];
}

static void drawAlerts() {
    GraphicsImage *alert = hudPortraitAlertForFlags(game_ui_player_alert_green, game_ui_player_alert_yellow, game_ui_player_alert_red,
                                                    pParty->GetRedAlert(), pParty->GetYellowAlert());
    if (pParty->bTurnBasedModeOn) {
        if (pTurnEngine->turn_stage == TE_WAIT || pTurnEngine->pQueue[0].uPackedID.type() != OBJECT_Character)
            return;
        for (const TurnBased_QueueElem &element : pTurnEngine->pQueue) {
            if (element.uPackedID.type() != OBJECT_Character)
                break;
            render->DrawQuad2D(alert, mm8HudAlertPosition(element.uPackedID.id()));
        }
    } else {
        for (int i = 0; i < pParty->pCharacters.size(); i++)
            if (pParty->pCharacters[i].CanAct() && !pParty->pCharacters[i].timeToRecovery)
                render->DrawQuad2D(alert, mm8HudAlertPosition(i));
    }
}

static bool showsBuffMarker(const Character &character) {
    for (CharacterBuff buff : {CHARACTER_BUFF_BLESS, CHARACTER_BUFF_HAMMERHANDS, CHARACTER_BUFF_PAIN_REFLECTION, CHARACTER_BUFF_PRESERVATION})
        if (character.pCharacterBuffs[buff].Active())
            return true;
    return character.mm8CharacterBuffs[CHARACTER_BUFF_MM8_GLAMOUR].Active();
}

/**
 * @param image                         Bar image.
 * @param position                      Top left of the full bar.
 * @param ratio                         Part of the bar to show, from the bottom. Values above 1 show all of it.
 */
static void drawVitalBar(GraphicsImage *image, Pointi position, double ratio) {
    const int skip = static_cast<int>((1.0 - std::min(ratio, 1.0)) * image->height()); // MM8-Rel.exe truncates.
    render->DrawQuad2D(image, Recti(0, skip, image->width(), image->height() - skip), position + Pointi(0, skip));
}

static void drawVitalBars() {
    for (int i = 0; i < pParty->pCharacters.size(); i++) {
        const Character &character = pParty->pCharacters[i];
        if (character.health > 0) {
            const double ratio = static_cast<double>(character.health) / character.GetMaxHealth();
            GraphicsImage *bar = ratio > 0.5 ? game_ui_bar_green : ratio > 0.25 ? game_ui_bar_yellow : game_ui_bar_red;
            drawVitalBar(bar, mm8HudHealthBarPositions[i], ratio);
        }
        if (character.mana > 0)
            drawVitalBar(game_ui_bar_blue, mm8HudManaBarPositions[i], static_cast<double>(character.mana) / character.GetMaxMana());
    }
}

/**
 * Averages a portrait with the Mistform shimmer, tiled from the portrait's top left over its whole rect, as
 * MM8-Rel.exe 0x4A7384 does. MM8-Rel.exe also cycles the shimmer's palette with the clock.
 *
 * @param portrait                      Portrait already drawn at `position`.
 * @param position                      Top left of the portrait.
 */
static void drawMistformShimmer(GraphicsImage *portrait, Pointi position) {
    GraphicsImage *shimmer = assets->getIcon(mm8HudMistformShimmer);
    for (int y = 0; y < portrait->height(); y += shimmer->height()) {
        for (int x = 0; x < portrait->width(); x += shimmer->width()) {
            const Recti part(0, 0, std::min(shimmer->width(), portrait->width() - x), std::min(shimmer->height(), portrait->height() - y));
            render->DrawQuad2D(shimmer, part, position + Pointi(x, y), Color(255, 255, 255, 128));
        }
    }
}

static void drawPortraits() {
    const bool invisible = pParty->pPartyBuffs[PARTY_BUFF_INVISIBILITY].Active();
    for (int i = 0; i < pParty->pCharacters.size(); i++) {
        GraphicsImage *portrait = portraitImage(i);
        const Pointi position = mm8HudPortraitPosition(i);
        const bool mistform = pParty->pCharacters[i].mm8CharacterBuffs[CHARACTER_BUFF_MM8_MISTFORM].Active();
        render->DrawQuad2D(portrait, position);
        if (mistform)
            drawMistformShimmer(portrait, position);
        else if (invisible)
            render->DrawQuad2D(portrait, position, Color(0, 0, 0, 128)); // MM8-Rel.exe 0x4A71C2 halves the portrait's opaque pixels.
        if (mistform || invisible)
            render->DrawQuad2D(assets->getIcon(mm8HudPortraitMask), position); // Repaints the panel around the face oval.
    }
}

static void drawPartyPanel() {
    pParty->updateDelayedReaction();

    drawPortraits();
    if (pParty->hasActiveCharacter())
        render->DrawQuad2D(game_ui_player_selection_frame, mm8HudPortraitPosition(pParty->activeCharacterIndex()));
    drawAlerts();

    for (int i = 0; i < pParty->pCharacters.size(); i++)
        if (showsBuffMarker(pParty->pCharacters[i]))
            render->DrawQuad2D(assets->getIcon(mm8HudBuffMarker), mm8HudBuffMarkerPosition(i));
    for (int i = 0; i < pParty->pCharacters.size(); i++)
        render->DrawQuad2D(assets->getIcon(mm8HudVitalBarResources.frame), mm8HudVitalFramePositions[i]);
    for (int i = std::max<int>(pParty->pCharacters.size(), 1); i < mm8HudPartySlotCount; i++)
        drawImage(mm8HudEmptySlotCovers[i - 1]);
    drawVitalBars();
}

void drawMM8Hud() {
    if (fullScreenMM8Window())
        return;
    const bool characterScreen = current_screen_type == SCREEN_CHARACTERS || current_screen_type == SCREEN_QUICK_REFERENCE ||
        current_screen_type == SCREEN_NPC_DIALOGUE || current_screen_type == SCREEN_HOUSE ||
        current_screen_type == SCREEN_CHANGE_LOCATION || current_screen_type == SCREEN_INPUT_BLV ||
        current_screen_type == SCREEN_SHOP_INVENTORY || current_screen_type == SCREEN_MONSTER_LOOT || current_screen_type == SCREEN_CHEST || current_screen_type == SCREEN_CHEST_INVENTORY ||
        dynamic_cast<GUIWindow_Inventory_CastSpell *>(pGUIWindow_CastTargetedSpell.get());
    if (current_screen_type == SCREEN_NPC_DIALOGUE)
        drawImage(mm8HudConversationSideBar); // MM8-Rel.exe 0x4434C5 draws it under the top bar.
    else if (current_screen_type == SCREEN_BRANCHLESS_NPC_DIALOG)
        drawImage(mm8HudMessageSideBar);
    if (current_screen_type != SCREEN_HOUSE)
        drawImage(mm8HudTopBar); // Houses draw their own shorter bar.
    drawImage(mm8HudBaseBar);
    if (!characterScreen) {
        if (!pMovie_Track && uGameState != GAME_STATE_CHANGE_LOCATION) {
            const bool centered = engine->config->gameplay.FixMM8MinimapCentering.value();
            GameUI_DrawMinimap(mm8HudMinimapDrawRect(centered), viewparams->uMinimapZoom);
        }
        render->SetUIClipRect(mm8HudCompassClipRect);
        render->DrawQuad2D(game_ui_minimap_compass, mm8HudCompassPosition(pParty->_viewYaw & TrigLUT.uDoublePiMask));
        render->ResetUIClipRect();
        drawImage(mm8HudCompassCover);
        render->DrawQuad2D(game_ui_minimap_frame, mm8HudMinimapFrame.position);
        drawBuffPanel(mm8HudLeftBuffPanel);
        drawBuffPanel(mm8HudRightBuffPanel);
        drawMovementIcons();
        for (const MM8HudButton &button : mm8HudTopBarButtons)
            render->DrawQuad2D(assets->getIcon(button.normal), button.position);
        render->DrawQuad2D(game_ui_btn_zoomin, mm8HudMapPlusButton.position);
        render->DrawQuad2D(game_ui_btn_zoomout, mm8HudMapMinusButton.position);
    }
    engine->_statusBar->draw();
    drawPartyPanel();
    updateFortunesTurnToggles();
}

void drawMM8PortraitSparkles() {
    if (fullScreenMM8Window() || current_screen_type == SCREEN_REST)
        return;
    std::array<Pointi, mm8HudPartySlotCount> positions;
    for (int i = 0; i < mm8HudPartySlotCount; i++)
        positions[i] = mm8HudPortraitPosition(i); // MM8-Rel.exe 0x4A96EA draws at each portrait widget's top left.
    EngineIocContainer::ResolveSpellFxRenderer()->DrawPlayerBuffAnims(positions);
}

void drawMM8FoodAndGold() {
    // The native quick-reference sheet covers the resource row, but its 367px height leaves the party footer live.
    if (fullScreenMM8Window() || current_screen_type == SCREEN_QUICK_REFERENCE)
        return;
    drawImage(mm8HudFoodGoldBackground);
    const Recti screen(0, 0, 640, 480);
    GUIWindow::DrawText(assets->pFontSmallnum.get(), mm8HudFoodTextPosition, uGameUIFontMain, fmt::format("{}", pParty->GetFood()), screen, 0,
                        uGameUIFontShadow);
    const std::string gold = fmt::format("{}", pParty->GetGold());
    const int goldWidth = assets->pFontSmallnum->GetLineWidth(gold);
    Pointi goldPosition = mm8HudGoldTextPosition;
    // Keep the original anchor for short balances. Leave one pixel for the shadow before the compass cover.
    goldPosition.x = std::min(goldPosition.x, mm8HudCompassCover.position.x - 1 - goldWidth);
    GUIWindow::DrawText(assets->pFontSmallnum.get(), goldPosition, uGameUIFontMain, gold, screen, 0, uGameUIFontShadow);
}
