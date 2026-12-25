#include <array>

#include <algorithm>
#include <bit>
#include <cassert>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "Engine/Mods/MinotaurCleric.h"
#include "Engine/Snapshots/MM8LiveItems.h"

#include "Engine/Engine.h"
#include "Engine/MM8/MM8Currency.h"
#include "Engine/MM8/MM8Executable.h"
#include "Engine/Mods/ArcomageArtifacts.h"
#include "Engine/AssetsManager.h"
#include "Engine/EngineIocContainer.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/Graphics/Viewport.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Localization.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Tables/ObjectTable.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Objects/NPC.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/MonsterEnumFunctions.h"
#include "Engine/Random/Random.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/PortraitFrameTable.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Spells/MM6SpellRules.h"
#include "Engine/Party.h"
#include "Engine/MapEnumFunctions.h"
#include "Engine/MM6/MM6ChestRuntimeProjection.h"
#include "Engine/MM6/MM6Portraits.h"
#include "Engine/MM6/MM6PartyBuffs.h"
#include "Engine/MM6/MM6SpellItems.h"
#include "Engine/MM6/MM6ConsumableRules.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/MM6/MM6PlainItemProjection.h"
#include "Engine/Evt/MM6AutonoteState.h"
#include "Engine/Tables/ChestTable.h"
#include "Engine/Timer.h"
#include "Engine/Conditions.h"
#include "Engine/Objects/ActorEnumFunctions.h"
#include "Engine/Spells/SpellEnumFunctions.h"

#include "Io/Mouse.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIFont.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/Books/MapBook.h"
#include "GUI/UI/UIBooks.h"
#include "GUI/UI/MM6Spellbook.h"
#include "GUI/UI/MM8PartyCreation.h"
#include "GUI/UI/MM8Spellbook.h"
#include "GUI/UI/UICharacter.h"
#include "GUI/UI/MM8SkillScreen.h"
#include "GUI/UI/MM8CharacterLayout.h"
#include "GUI/UI/UIPopup.h"
#include "GUI/UI/MM6MonsterPopup.h"

#include "ItemGrid.h"
#include "MM8Paperdoll.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UIStatusBar.h"
#include "GUI/UI/UIChest.h"
#include "GUI/UI/MM8ChestLayout.h"
#include "GUI/UI/Houses/MM6House.h"
#include "GUI/UI/Houses/Shops.h"
#include "GUI/UI/Houses/MagicGuild.h"

#include "Media/Audio/AudioPlayer.h"

#include "Library/Logger/Logger.h"

#include "Utility/Exception.h"

GraphicsImage *parchment = nullptr;
GraphicsImage *messagebox_corner_x = nullptr;       // 5076AC
GraphicsImage *messagebox_corner_y = nullptr;       // 5076B4
GraphicsImage *messagebox_corner_z = nullptr;       // 5076A8
GraphicsImage *messagebox_corner_w = nullptr;       // 5076B0
GraphicsImage *messagebox_border_top = nullptr;     // 507698
GraphicsImage *messagebox_border_bottom = nullptr;  // 5076A4
GraphicsImage *messagebox_border_left = nullptr;    // 50769C
GraphicsImage *messagebox_border_right = nullptr;   // 5076A0

bool holdingMouseRightButton = false;
bool rightClickItemActionPerformed = false;
bool identifyOrRepairReactionPlayed = false;
bool monsterIdReactionPlayed = false;

struct stat_coord {
    int16_t x;
    int16_t y;
    int16_t width;
    int16_t height;
};

std::array<stat_coord, 26> stat_string_coord =  // 4E2940
{{
     {0x1A, 0x39, 0xDC, 0x12},   {0x1A, 0x4A, 0xDC, 0x12},
     {0x1A, 0x5B, 0xDC, 0x12},   {0x1A, 0x6C, 0xDC, 0x12},
     {0x1A, 0x7D, 0xDC, 0x12},   {0x1A, 0x8E, 0xDC, 0x12},
     {0x1A, 0x9F, 0xDC, 0x12},   {0x1A, 0xC6, 0xDC, 0x12},
     {0x1A, 0xD7, 0xDC, 0x12},   {0x1A, 0xE8, 0xDC, 0x12},
     {0x1A, 0x10C, 0xDC, 0x12},  {0x1A, 0x11E, 0xDC, 0x12},
     {0x111, 0x36, 0xBA, 0x12},  {0x111, 0x47, 0xBA, 0x12},
     {0x111, 0x58, 0xBA, 0x12},  {0x111, 0x7E, 0xBA, 0x12},
     {0x111, 0x8F, 0xBA, 0x12},  {0x111, 0xA0, 0xBA, 0x12},
     {0x111, 0xB1, 0xBA, 0x12},  {0x111, 0xCA, 0xBA, 0x12},
     {0x111, 0xDD, 0xBA, 0x12},  {0x111, 0xF0, 0xBA, 0x12},
     {0x111, 0x103, 0xBA, 0x12}, {0x111, 0x116, 0xBA, 0x12},
     {0x111, 0x129, 0xBA, 0x12}, {0x13E, 0x12, 0x89, 0x12},
}};

std::array<int16_t, 4> RightClickPortraitXmin = {{20, 131, 242, 357}};
std::array<int16_t, 4> RightClickPortraitXmax = {{83, 198, 312, 423}};

bool tryUseItemOnPortrait(Pointi mousePos) {
    if (auto *record = dynamic_cast<GUIWindow_CharacterRecord *>(pGUIWindow_CurrentMenu.get()); record && record->isMM8Inspection())
        return false;
    if (pParty->pPickedItem.itemId == ITEM_NULL)
        return false;
    if (engine->gameTitle() == GameTitle::MM8) {
        for (int slot = 0; slot < std::ssize(pParty->pCharacters); ++slot) {
            if (Recti(mm8HudPortraitPosition(slot), mm8HudPortraitHitSize).contains(mousePos)) {
                Character &reader = pParty->hasActiveCharacter() ? pParty->activeCharacter() : pParty->pCharacters[slot];
                reader.useItem(slot, true);
                return true;
            }
        }
        return false;
    }
    for (int i = 0; i < pParty->pCharacters.size(); ++i) {
        if (mousePos.x > RightClickPortraitXmin[i] && mousePos.x < RightClickPortraitXmax[i] &&
            mousePos.y > 375 && mousePos.y < 466) {
            pParty->activeCharacter().useItem(i, true);
            return true;
        }
    }
    return false;
}

IndexedArray<int, MONSTER_TYPE_FIRST, MONSTER_TYPE_LAST> monster_popup_y_offsets = {
    {MONSTER_TYPE_ANGEL,                    -20},
    {MONSTER_TYPE_ARCHER,                   20},
    {MONSTER_TYPE_BAT,                      0},
    {MONSTER_TYPE_BEHEMOTH,                 -40},
    {MONSTER_TYPE_BEHOLDER,                 0},
    {MONSTER_TYPE_CLERIC_MOON,              0},
    {MONSTER_TYPE_CLERIC_SUN,               0},
    {MONSTER_TYPE_DEVIL,                    0},
    {MONSTER_TYPE_DRAGON,                   0},
    {MONSTER_TYPE_DRAGONFLY,                0},
    {MONSTER_TYPE_DWARF,                    -50},
    {MONSTER_TYPE_ELEMENTAL_AIR,            20},
    {MONSTER_TYPE_ELEMENTAL_EARTH,          0},
    {MONSTER_TYPE_ELEMENTAL_FIRE,           -10},
    {MONSTER_TYPE_ELEMENTAL_LIGHT,          -10},
    {MONSTER_TYPE_ELEMENTAL_WATER,          -20},
    {MONSTER_TYPE_ELF_ARCHER,               10},
    {MONSTER_TYPE_ELF_SPEARMAN,             -10},
    {MONSTER_TYPE_FIGHTER_CHAIN,            0},
    {MONSTER_TYPE_FIGHTER_LEATHER,          0},
    {MONSTER_TYPE_FIGHTER_PLATE,            0},
    {MONSTER_TYPE_GARGOYLE,                 -20},
    {MONSTER_TYPE_GENIE,                    10},
    {MONSTER_TYPE_GHOST,                    -10},
    {MONSTER_TYPE_GOBLIN,                   0},
    {MONSTER_TYPE_GOG,                      0},
    {MONSTER_TYPE_GOLEM,                    0},
    {MONSTER_TYPE_GRIFFIN,                  -20},
    {MONSTER_TYPE_HARPY,                    -10},
    {MONSTER_TYPE_HYDRA,                    0},
    {MONSTER_TYPE_LICH,                     0},
    {MONSTER_TYPE_MAGE,                     0},
    {MONSTER_TYPE_MANTICORE,                -40},
    {MONSTER_TYPE_MEDUSA,                   -20},
    {MONSTER_TYPE_MINOTAUR,                 0},
    {MONSTER_TYPE_MONK,                     0},
    {MONSTER_TYPE_NECROMANCER,              0},
    {MONSTER_TYPE_OOZE,                     -50},
    {MONSTER_TYPE_PEASANT_DWARF_FEMALE_A,   -30},
    {MONSTER_TYPE_PEASANT_DWARF_FEMALE_B,   -30},
    {MONSTER_TYPE_PEASANT_DWARF_FEMALE_C,   -30},
    {MONSTER_TYPE_PEASANT_DWARF_MALE_A,     -30},
    {MONSTER_TYPE_PEASANT_DWARF_MALE_B,     -30},
    {MONSTER_TYPE_PEASANT_DWARF_MALE_C,     -30},
    {MONSTER_TYPE_PEASANT_ELF_FEMALE_A,     0},
    {MONSTER_TYPE_PEASANT_ELF_FEMALE_B,     0},
    {MONSTER_TYPE_PEASANT_ELF_FEMALE_C,     0},
    {MONSTER_TYPE_PEASANT_ELF_MALE_A,       0},
    {MONSTER_TYPE_PEASANT_ELF_MALE_B,       0},
    {MONSTER_TYPE_PEASANT_ELF_MALE_C,       0},
    {MONSTER_TYPE_PEASANT_HUMAN1_FEMALE_A,  -20},
    {MONSTER_TYPE_PEASANT_HUMAN1_FEMALE_B,  -20},
    {MONSTER_TYPE_PEASANT_HUMAN1_FEMALE_C,  -20},
    {MONSTER_TYPE_PEASANT_HUMAN1_MALE_A,    20},
    {MONSTER_TYPE_PEASANT_HUMAN1_MALE_B,    20},
    {MONSTER_TYPE_PEASANT_HUMAN1_MALE_C,    20},
    {MONSTER_TYPE_PEASANT_HUMAN2_MALE_A,    10},
    {MONSTER_TYPE_PEASANT_HUMAN2_MALE_B,    10},
    {MONSTER_TYPE_PEASANT_HUMAN2_MALE_C,    10},
    {MONSTER_TYPE_PEASANT_HUMAN2_FEMALE_A,  10},
    {MONSTER_TYPE_PEASANT_HUMAN2_FEMALE_B,  10},
    {MONSTER_TYPE_PEASANT_HUMAN2_FEMALE_C,  10},
    {MONSTER_TYPE_RAT,                      -90},
    {MONSTER_TYPE_ROBOT,                    -60},
    {MONSTER_TYPE_ROC,                      -40},
    {MONSTER_TYPE_SEA_MONSTER,              -20},
    {MONSTER_TYPE_SKELETON_WARRIOR,         -20},
    {MONSTER_TYPE_SPIDER,                   -80},
    {MONSTER_TYPE_SWORDSMAN,                -10},
    {MONSTER_TYPE_THIEF,                    0},
    {MONSTER_TYPE_TITAN,                    0},
    {MONSTER_TYPE_TROGLODYTE,               -40},
    {MONSTER_TYPE_VAMPIRE,                  0},
    {MONSTER_TYPE_WARLOCK,                  0},
    {MONSTER_TYPE_WIGHT,                    0},
    {MONSTER_TYPE_WYVERN,                   -20},
    {MONSTER_TYPE_ZOMBIE,                   10},
    {MONSTER_TYPE_PEASANT_GOBLIN_FEMALE_A,  0},
    {MONSTER_TYPE_PEASANT_GOBLIN_FEMALE_B,  0},
    {MONSTER_TYPE_PEASANT_GOBLIN_FEMALE_C,  0},
    {MONSTER_TYPE_PEASANT_GOBLIN_MALE_A,    0},
    {MONSTER_TYPE_PEASANT_GOBLIN_MALE_B,    0},
    {MONSTER_TYPE_PEASANT_GOBLIN_MALE_C,    0},
    {MONSTER_TYPE_TROLL,                    -60},
    {MONSTER_TYPE_TREANT,                   0},
    {MONSTER_TYPE_GHOUL,                    0},
    {MONSTER_TYPE_BLASTERGUY,               0},
    {MONSTER_TYPE_ULTRA_DRAGON,             0},

    // OE addition, original data table was smaller:
    {MONSTER_TYPE_UNUSED_CAT,               0},
    {MONSTER_TYPE_UNUSED_CHICKEN,           0},
    {MONSTER_TYPE_UNUSED_DOG,               0},
    {MONSTER_TYPE_UNUSED_RAT,               0},
};

// OE addition - colors for monster special attack text.
static constexpr IndexedArray<Color, SPECIAL_ATTACK_FIRST, SPECIAL_ATTACK_LAST> monsterSpecialAttackColors = {
    {SPECIAL_ATTACK_CURSE,          colorTable.Cioccolato},
    {SPECIAL_ATTACK_WEAK,           colorTable.Mimosa},
    {SPECIAL_ATTACK_SLEEP,          colorTable.ScienceBlue},
    {SPECIAL_ATTACK_DRUNK,          colorTable.NavyBlue},
    {SPECIAL_ATTACK_INSANE,         colorTable.JazzberryJam},
    {SPECIAL_ATTACK_POISON_WEAK,    colorTable.Eucalyptus},
    {SPECIAL_ATTACK_POISON_MEDIUM,  colorTable.GreenTeal},
    {SPECIAL_ATTACK_POISON_SEVERE,  colorTable.VibrantGreen},
    {SPECIAL_ATTACK_DISEASE_WEAK,   colorTable.FlushOrange},
    {SPECIAL_ATTACK_DISEASE_MEDIUM, colorTable.DarkOrange},
    {SPECIAL_ATTACK_DISEASE_SEVERE, colorTable.OrangeyRed},
    {SPECIAL_ATTACK_PARALYZED,      colorTable.Primrose},
    {SPECIAL_ATTACK_UNCONSCIOUS,    colorTable.StarkWhite},
    {SPECIAL_ATTACK_DEAD,           colorTable.BloodRed},
    {SPECIAL_ATTACK_PETRIFIED,      colorTable.MediumGrey},
    {SPECIAL_ATTACK_ERADICATED,     colorTable.MoonRaker},
    {SPECIAL_ATTACK_BREAK_ANY,      colorTable.LaserLemon},
    {SPECIAL_ATTACK_BREAK_ARMOR,    colorTable.LaserLemon},
    {SPECIAL_ATTACK_BREAK_WEAPON,   colorTable.LaserLemon},
    {SPECIAL_ATTACK_STEAL,          colorTable.DirtyYellow},
    {SPECIAL_ATTACK_AGING,          colorTable.White},
    {SPECIAL_ATTACK_MANA_DRAIN,     colorTable.BoltBlue},
    {SPECIAL_ATTACK_FEAR,           colorTable.CornFlowerBlue}
};

// OE addition - colors for monster special ability text.
static constexpr IndexedArray<Color, MONSTER_SPECIAL_ABILITY_FIRST, MONSTER_SPECIAL_ABILITY_LAST> monsterSpecialAbilityColors = {
    {MONSTER_SPECIAL_ABILITY_MULTI_SHOT, colorTable.Mercury},
    {MONSTER_SPECIAL_ABILITY_SUMMON, colorTable.EasternBlue},
    {MONSTER_SPECIAL_ABILITY_EXPLODE, colorTable.Sunflower}
};

void Inventory_ItemPopupAndAlchemy();
Color GetSpellColor(SpellId spellId);
uint64_t GetExperienceRequiredForLevel(int level);

/**
 * @offset 0x4179BC
 */
static void CharacterUI_DrawTooltip(std::string_view title, std::string_view content) {
    Pointi pt = mouse->position();

    Recti popup_window(128, pt.y + 30, 384, 256);
    popup_window.h = assets->pFontSmallnum->CalcTextHeight(content, popup_window.w, 24) + 2 * assets->pFontLucida->GetHeight() + 24;
    GUIWindow::DrawMessageBox(popup_window, "");

    popup_window.x += 12;
    popup_window.w -= 28;
    popup_window.y += 12;
    popup_window.h -= 12;

    auto colored_title = fmt::format(
        "{::}{}\f00000\n", ui_character_tooltip_header_default_color.tag(), title);
    GUIWindow::DrawTitleText(assets->pFontCreate.get(), 0, 0, colorTable.White, colored_title, 3, popup_window);
    GUIWindow::DrawText(assets->pFontSmallnum.get(), {1, assets->pFontLucida->GetHeight()}, colorTable.White, content, popup_window);  // popup_window.uFrameY + popup_window.uFrameHeight
}

//----- (004151D9) --------------------------------------------------------
void DrawPopupWindow(int uX, int uY, int uWidth, int uHeight) {
    if (!parchment) return;

    render->SetUIClipRect(Recti(uX, uY, uWidth, uHeight));

    int parchment_width = parchment->width();
    int parchment_height = parchment->height();

    int uNumTiles = uWidth / parchment_width;
    if (uWidth % parchment_width) ++uNumTiles;
    int coord_y = uY;
    for (int j = 0; j <= uHeight / parchment_height; j++) {
        int coord_x = uX - parchment_width;
        for (int i = uNumTiles + 1; i; --i) {
            coord_x += parchment_width;
            render->DrawQuad2D(parchment, {coord_x, coord_y});
        }
        coord_y += parchment_height;
    }

    render->DrawQuad2D(messagebox_corner_x, {uX, uY});
    render->DrawQuad2D(messagebox_corner_y, {uX, uY + uHeight - messagebox_corner_y->height()});
    render->DrawQuad2D(messagebox_corner_z, {uX + uWidth - messagebox_corner_z->width(), uY});
    render->DrawQuad2D(messagebox_corner_w, {uX + uWidth - messagebox_corner_z->width(), uY + uHeight - messagebox_corner_y->height()});

    if (uWidth > messagebox_corner_x->width() + messagebox_corner_z->width()) {
        render->SetUIClipRect(Recti(uX + messagebox_corner_x->width(), uY,
                              uWidth - messagebox_corner_z->width() - messagebox_corner_x->width(),
                              uHeight));

        // horizontal borders
        for (int x = uX + messagebox_corner_x->width();
             x < uX + uWidth - messagebox_corner_x->width();
             x += messagebox_border_top->width()) {
            render->DrawQuad2D(messagebox_border_top, {x, uY});
            render->DrawQuad2D(messagebox_border_bottom, {x, uY + uHeight - messagebox_border_bottom->height()});
        }
    }

    // vertical borders
    if (uHeight > messagebox_corner_x->height() + messagebox_corner_y->height()) {
        render->SetUIClipRect(Recti(uX, uY + messagebox_corner_x->height(),
                              uWidth,
                              uHeight - messagebox_corner_y->height() - messagebox_corner_x->height()));

        for (int y = uY + messagebox_corner_x->height();
             y < uY + uHeight - messagebox_corner_y->height();
             y += messagebox_border_right->height()) {
            render->DrawQuad2D(messagebox_border_left, {uX, y});
            render->DrawQuad2D(messagebox_border_right, {uX + uWidth - messagebox_border_right->width() - 1, y});
        }
    }
    render->ResetUIClipRect();
}

//----- (0041D895) --------------------------------------------------------
void GameUI_DrawItemInfo(Item *inspect_item, bool inspectionOnly) {
    int v34;             // esi@81
    int v85;

    if (inspect_item->itemId == ITEM_NULL)
        return;

    auto inspect_item_image = assets->getIcon(inspect_item->GetIconName());

    Recti iteminfo_window(0, 40, 384, 180);

    Pointi pt = mouse->position();
    iteminfo_window.x = pt.x <= 320 ? pt.x + 30 : pt.x - iteminfo_window.w - 30;
    if (engine->gameTitle() == GameTitle::MM8 && engine->config->gameplay.FixMM8ItemPopupBounds.value())
        iteminfo_window.x = std::clamp(iteminfo_window.x, 0, std::max(0, render->GetRenderDimensions().w - iteminfo_window.w));
    int itemXspacing = 100 - inspect_item_image->width();
    int itemYspacing = 144 - inspect_item_image->height();
    if (itemXspacing > 0) itemXspacing = itemXspacing / 2;
    if (itemYspacing <= 0)
        itemYspacing = 0;
    else
        itemYspacing = itemYspacing / 2;

    // added so window is correct size with broken items
    iteminfo_window.h = inspect_item_image->height() + itemYspacing + 54;

    if (!pItemTable->items[inspect_item->itemId].identifyAndRepairDifficulty)
        inspect_item->SetIdentified();

    int64_t GoldAmount = 0;
    if (inspect_item->isGold()) {
        GoldAmount = engine->gameTitle() == GameTitle::MM8 ? mm8::currencyBalance(inspect_item->goldAmount) : inspect_item->goldAmount;
    }

    const bool canUseSkills = (engine->gameTitle() != GameTitle::MM6 && engine->gameTitle() != GameTitle::MM8) ||
                              !engine->config->gameplay.FixIncapacitatedSkillIdentify.value() ||
                              (pParty->hasActiveCharacter() && pParty->activeCharacter().CanAct());
    if (pParty->hasActiveCharacter() && canUseSkills && !inspectionOnly) {
        SpeechId speech = SPEECH_NONE;

        // try to identify
        if (!inspect_item->IsIdentified()) {
            if (pParty->activeCharacter().CanIdentify(*inspect_item) == 1)
                inspect_item->SetIdentified();
            speech = SPEECH_ID_ITEM_FAIL;
            if (!inspect_item->IsIdentified()) {
                engine->_statusBar->setEvent(LSTR_IDENTIFY_FAILED);
            } else {
                speech = SPEECH_ID_ITEM_STRONG;
                if (inspect_item->GetValue() < 100 * (pParty->activeCharacter().uLevel + 5)) {
                    speech = SPEECH_ID_ITEM_WEAK;
                }
            }
        }
        inspect_item->UpdateTempBonus(pParty->GetPlayingTime());
        if (inspect_item->IsBroken()) {
            if (pParty->activeCharacter().CanRepair(*inspect_item) == 1)
                inspect_item->SetRepaired();
            if (!inspect_item->IsBroken()) { // Repair success outranks any identification speech, repair failure yields to it.
                speech = SPEECH_REPAIR_SUCCESS;
            } else {
                engine->_statusBar->setEvent(LSTR_REPAIR_FAILED);
                if (speech == SPEECH_NONE)
                    speech = SPEECH_REPAIR_FAIL;
            }
        }
        // TODO(pskelton): replace identifyOrRepairReactionPlayed with a check that the character is already reacting.
        if (speech != SPEECH_NONE && !identifyOrRepairReactionPlayed) {
            pParty->activeCharacter().playReaction(speech);
            identifyOrRepairReactionPlayed = true;
        }
    }

    if (inspect_item->IsBroken()) {
        GUIWindow::DrawMessageBox(iteminfo_window, "");
        render->SetUIClipRect(Recti(
            iteminfo_window.x + 12, iteminfo_window.y + 12,
            iteminfo_window.w - 24, iteminfo_window.h - 24));
        iteminfo_window.w -= 24;
        iteminfo_window.h -= 12;

        render->DrawQuad2D(inspect_item_image, {iteminfo_window.x + itemXspacing, itemYspacing + iteminfo_window.y + 30}, colorTable.Red);

        GUIWindow::DrawTitleText(assets->pFontArrus.get(), 0, 0xCu, colorTable.PaleCanary, inspect_item->GetDisplayName(), 3, iteminfo_window);
        GUIWindow::DrawTitleText(assets->pFontArrus.get(), 0x64u,
            (iteminfo_window.h >> 1) - assets->pFontArrus->CalcTextHeight(localization->str(LSTR_BROKEN_ITEM), iteminfo_window.w, 0) / 2,
                                      colorTable.TorchRed, localization->str(LSTR_BROKEN_ITEM), 3, iteminfo_window);
        render->ResetUIClipRect();

        return;
    }

    if (!inspect_item->IsIdentified()) {
        GUIWindow::DrawMessageBox(iteminfo_window, "");
        render->SetUIClipRect(Recti(
            iteminfo_window.x + 12, iteminfo_window.y + 12,
            iteminfo_window.w - 24, iteminfo_window.h - 24));
        iteminfo_window.w -= 24;
        iteminfo_window.h -= 12;
        render->DrawQuad2D(inspect_item_image, {iteminfo_window.x + itemXspacing, itemYspacing + iteminfo_window.y + 30});
        GUIWindow::DrawTitleText(
            assets->pFontArrus.get(), 0, 0xCu, colorTable.PaleCanary,
            pItemTable->items[inspect_item->itemId].unidentifiedName, 3, iteminfo_window);
        GUIWindow::DrawTitleText(
            assets->pFontArrus.get(), 0x64u,
            ((int)iteminfo_window.h >> 1) -
                assets->pFontArrus->CalcTextHeight(localization->str(LSTR_NOT_IDENTIFIED),
                                           iteminfo_window.w, 0) / 2, colorTable.TorchRed, localization->str(LSTR_NOT_IDENTIFIED), 3, iteminfo_window);
        render->ResetUIClipRect();
        return;
    }

    std::array<std::string, 3> text;

    text[0] = localization->format(
        LSTR_TYPE_S,
        pItemTable->items[inspect_item->itemId].unidentifiedName);

    switch (inspect_item->type()) {
        case ITEM_TYPE_SINGLE_HANDED:
        case ITEM_TYPE_TWO_HANDED: {
            text[1] = fmt::format("{}: +{}   {}: {}d{}",
                                  localization->str(LSTR_ATTACK),
                                  inspect_item->GetDamageMod(),
                                  localization->str(LSTR_DAMAGE),
                                  inspect_item->GetDamageDice(),
                                  inspect_item->GetDamageRoll());
            if (inspect_item->GetDamageMod())
                text[1] += fmt::format("+{}", inspect_item->GetDamageMod());
            break;
        }

        case ITEM_TYPE_BOW:
            text[1] = fmt::format("{}: +{}   {}: {}d{}",
                                  localization->str(LSTR_SHOOT),
                                  inspect_item->GetDamageMod(),
                                  localization->str(LSTR_DAMAGE),
                                  inspect_item->GetDamageDice(),
                                  inspect_item->GetDamageRoll());
            if (inspect_item->GetDamageMod())
                text[1] += fmt::format("+{}", inspect_item->GetDamageMod());
            break;

        case ITEM_TYPE_ARMOUR:
        case ITEM_TYPE_SHIELD:
        case ITEM_TYPE_HELMET:
        case ITEM_TYPE_BELT:
        case ITEM_TYPE_CLOAK:
        case ITEM_TYPE_GAUNTLETS:
        case ITEM_TYPE_BOOTS:
        case ITEM_TYPE_RING:
        case ITEM_TYPE_AMULET:
            if (inspect_item->GetDamageDice() || inspect_item->GetDamageMod())
                text[1] = fmt::format("{}: +{}",
                                      localization->str(LSTR_ARMOR),
                                      inspect_item->GetDamageDice() + inspect_item->GetDamageMod());
            break;

        default:
            break;
    }

    if (!GoldAmount) {
        // this is CORRECT! do not move to switch!
        if (inspect_item->isPotion()) {
            if (inspect_item->potionPower)
                text[2] = fmt::format("{}: {}", localization->str(LSTR_POWER), inspect_item->potionPower);
        } else if (inspect_item->isReagent()) {
            text[2] = fmt::format("{}: {}", localization->str(LSTR_POWER), inspect_item->GetReagentPower());
        } else if (inspect_item->standardEnchantment) {
            text[2] = fmt::format("{}: {} +{}",
                                  localization->str(LSTR_SPECIAL),
                                  pItemTable->standardEnchantments[*inspect_item->standardEnchantment].attributeName,
                                  inspect_item->standardEnchantmentStrength);
        } else if (inspect_item->specialEnchantment != ITEM_ENCHANTMENT_NULL) {
            text[2] = fmt::format("{}: {}",
                                  localization->str(LSTR_SPECIAL),
                                  pItemTable->specialEnchantments[inspect_item->specialEnchantment].description);
        } else if (inspect_item->isWand()) {
            text[2] = fmt::sprintf(localization->str(LSTR_FMT_S_U_OUT_OF_U),
                                   localization->str(LSTR_CHARGES),
                                   inspect_item->numCharges,
                                   inspect_item->maxCharges);
        }
    }
    iteminfo_window.w -= 12;
    int Str_int = (3 * (assets->pFontArrus->GetHeight() + 8));
    for (const std::string &s : text)
        if (!s.empty())
            Str_int += assets->pFontComic->CalcTextHeight(s, iteminfo_window.w, 100) + 3;
    if (!pItemTable->items[inspect_item->itemId].description.empty())
        Str_int += assets->pFontSmallnum->CalcTextHeight(
            pItemTable->items[inspect_item->itemId].description,
            iteminfo_window.w, 100);
    iteminfo_window.h = inspect_item_image->height() + itemYspacing + 54;
    if ((signed int)Str_int > (signed int)iteminfo_window.h)
        iteminfo_window.h = (unsigned int)Str_int;
    if (inspect_item->flags & ITEM_TEMP_BONUS &&
        (inspect_item->specialEnchantment != ITEM_ENCHANTMENT_NULL || inspect_item->standardEnchantment))
        iteminfo_window.h += assets->pFontComic->GetHeight();
    v85 = 0;
    if (assets->pFontArrus->GetHeight()) {
        iteminfo_window.w -= 24;
        if (assets->pFontArrus->CalcTextHeight(inspect_item->GetIdentifiedName(),
                                       iteminfo_window.w, 0) /
            (signed int)assets->pFontArrus->GetHeight())
            v85 = assets->pFontArrus->GetHeight();
        iteminfo_window.w += 24;
    }
    iteminfo_window.w += 12;
    iteminfo_window.h += (unsigned int)v85;

    // flush draw before starting popup window
    render->DrawTwodVerts();

    GUIWindow::DrawMessageBox(iteminfo_window, "");
    render->SetUIClipRect(Recti(
        iteminfo_window.x + 12, iteminfo_window.y + 12,
        iteminfo_window.w - 24, iteminfo_window.h - 24));
    iteminfo_window.w -= 12;
    iteminfo_window.h -= 12;
    render->DrawQuad2D(inspect_item_image, {iteminfo_window.x + itemXspacing,
                                           iteminfo_window.y + (iteminfo_window.h - inspect_item_image->height()) / 2});

    v34 = (int)(v85 + 35);

    for (const std::string &s : text) {
        if (!s.empty()) {
            GUIWindow::DrawText(assets->pFontComic.get(), {100, v34}, colorTable.White, s, iteminfo_window);
            v34 += assets->pFontComic->CalcTextHeight(s, iteminfo_window.w, 100) + 3;
        }
    }
    if (!pItemTable->items[inspect_item->itemId].description.empty())
        GUIWindow::DrawText(assets->pFontSmallnum.get(), {100, v34}, colorTable.White, pItemTable->items[inspect_item->itemId].description, iteminfo_window);
    iteminfo_window.x += 12;
    iteminfo_window.w -= 24;
    GUIWindow::DrawTitleText(assets->pFontArrus.get(), 0, 0xCu, colorTable.PaleCanary,
                                  inspect_item->GetIdentifiedName(), 3, iteminfo_window);
    iteminfo_window.w += 24;
    iteminfo_window.x -= 12;

    if (GoldAmount) {
        auto txt = fmt::format("{}: {}", localization->str(LSTR_VALUE), GoldAmount);
        GUIWindow::DrawText(assets->pFontComic.get(), {100, iteminfo_window.h - assets->pFontComic->GetHeight()}, colorTable.White, txt, iteminfo_window);
        render->ResetUIClipRect();
    } else {
        if ((inspect_item->flags & ITEM_TEMP_BONUS) &&
            (inspect_item->specialEnchantment != ITEM_ENCHANTMENT_NULL || inspect_item->standardEnchantment)) {
            LongCivilDuration d = (inspect_item->enchantmentExpirationTime - pParty->GetPlayingTime()).toLongCivilDuration();

            std::string txt4 = "Duration:";
            bool formatting = false;

            // TODO(captainurist): check how other durations are formatted, this is not the only place that creates
            //                     a CivilDuration. Unify the code?

            formatting |= d.years != 0;
            if (formatting)
                txt4 += fmt::format(" {}:yr", d.years);

            formatting |= d.months != 0;
            if (formatting)
                txt4 += fmt::format(" {}:mo", d.months);

            formatting |= d.days != 0;
            if (formatting)
                txt4 += fmt::format(" {}:dy", d.days);

            formatting |= d.hours != 0;
            if (formatting)
                txt4 += fmt::format(" {}:hr", d.hours);

            formatting |= d.minutes != 0;
            if (formatting)
                txt4 += fmt::format(" {}:mn", d.minutes);

            GUIWindow::DrawText(assets->pFontComic.get(), {100, iteminfo_window.h - 2 * assets->pFontComic->GetHeight()}, colorTable.White, txt4, iteminfo_window);
        }

        auto txt2 = fmt::format(
            "{}: {}", localization->str(LSTR_VALUE),
            inspect_item->GetValue()
        );
        GUIWindow::DrawText(assets->pFontComic.get(), {100, iteminfo_window.h - assets->pFontComic->GetHeight()}, colorTable.White, txt2, iteminfo_window);

        std::string txt3;
        if (inspect_item->flags & ITEM_STOLEN) {
            txt3 = localization->str(LSTR_STOLEN);
        } else {
            if (!(inspect_item->flags & ITEM_HARDENED)) {
                render->ResetUIClipRect();
                return;
            }
            txt3 = localization->str(LSTR_HARDENED);
        }

        GUIWindow::DrawText(assets->pFontComic.get(),
            {assets->pFontComic->GetLineWidth(txt2) + 132, iteminfo_window.h - assets->pFontComic->GetHeight()}, colorTable.Red, txt3, iteminfo_window);
        render->ResetUIClipRect();
    }
}

/**
 * Render the monster info popup
 * @param uActorID ID of the actor to show info for
 * @param pWindow The window to render into, or `null` to measure content only
 * @return Actual width/height needed to render
 */
std::pair<int, int> MonsterPopup_Draw(unsigned int uActorID, Recti* pWindow) {
    /// Geometry hardcoded constants
    const int X_LEFT_COLUMN = 12                            // "Effects" label
        , X_EFFECT_LIST = X_LEFT_COLUMN + 16                // Effects list
        , X_RIGHT_COLUMN = 150                              // Most right-side labels
        , X_RIGHT_INDENTED = X_RIGHT_COLUMN + 20            // Resistance labels & extended spells/specials
        , X_RIGHT_DEFAULT_SPELLS = X_RIGHT_COLUMN + 70      // Spells when "extended" is off
        , X_RIGHT_DATA = X_RIGHT_COLUMN + 91                // Numbers
        , X_POS_DOLL = X_LEFT_COLUMN + 1                    // 1px frame
        , Y_POS_DOLL = 52
        , SIZE_DOLL = 128
        , Y_EFFECT_LIST = Y_POS_DOLL + SIZE_DOLL            // Lower edge doll frame - add an empty line!
        , RIGHT_BOTTOM_MARGIN = 16;                         // Added to measured bottom and right edge of rendered text

    // TODO(captainurist): function-local static, the doll's animation state should live in the popup window.
    static Actor pMonsterInfoUI_Doll;
    MonsterInfo &monsterInfo = pActors[uActorID].monsterInfo;

    /*------------------------------- Top and Doll -------------------------------*/
    if (pWindow) {
        Duration actionLen;
        if (monsterInfo.id == pMonsterInfoUI_Doll.monsterInfo.id) {
            actionLen = pMonsterInfoUI_Doll.currentActionLength;
        } else {
            // copy actor info if different
            pMonsterInfoUI_Doll = pActors[uActorID];
            pMonsterInfoUI_Doll.currentActionAnimation = ANIM_Bored;
            pMonsterInfoUI_Doll.currentActionTime = 0_ticks;
            actionLen = Duration::randomRealtimeSeconds(vrng, 1, 3);
            pMonsterInfoUI_Doll.currentActionLength = actionLen;
        }

        if (pMonsterInfoUI_Doll.currentActionTime > actionLen) {
            pMonsterInfoUI_Doll.currentActionTime = 0_ticks;
            if (pMonsterInfoUI_Doll.currentActionAnimation == ANIM_Bored ||
                pMonsterInfoUI_Doll.currentActionAnimation == ANIM_AtkMelee) {
                pMonsterInfoUI_Doll.currentActionAnimation = ANIM_Standing;
                pMonsterInfoUI_Doll.currentActionLength = Duration::randomRealtimeSeconds(vrng, 1, 2);
            } else {
                // rand();
                pMonsterInfoUI_Doll.currentActionAnimation = ANIM_Bored;
                if (engine->gameTitle() == GameTitle::MM6 ? vrng->random(100) < 30 :
                    !isPeasant(pMonsterInfoUI_Doll.monsterInfo.id) && vrng->random(30) < 100)
                    pMonsterInfoUI_Doll.currentActionAnimation = ANIM_AtkMelee;
                pMonsterInfoUI_Doll.currentActionLength =
                        pSpriteFrameTable
                                ->pSpriteSFrames[pActors[uActorID].spriteIds[pMonsterInfoUI_Doll.currentActionAnimation]]
                                .animationLength;
            }
        }

            Recti doll_rect(pWindow->x + X_POS_DOLL, pWindow->y + Y_POS_DOLL, SIZE_DOLL, SIZE_DOLL);

        {
            SpriteFrame *Portrait_Sprite = pSpriteFrameTable->GetFrame(
                    pActors[uActorID]
                            .spriteIds[pMonsterInfoUI_Doll.currentActionAnimation],
                    pMonsterInfoUI_Doll.currentActionTime);

            // Draw portrait border
            render->ResetUIClipRect();
            render->FillRect(doll_rect, colorTable.Black);

            Recti frameRect(doll_rect.topLeft() - Pointi(1, 1), doll_rect.bottomRight() + Pointi(1, 1));
            render->BeginLines2D();
            render->RasterLine2D(frameRect.topLeft(), frameRect.topRight(), colorTable.Jonquil);
            render->RasterLine2D(frameRect.topRight(), frameRect.bottomRight(), colorTable.Jonquil);
            render->RasterLine2D(frameRect.bottomRight(), frameRect.bottomLeft(), colorTable.Jonquil);
            render->RasterLine2D(frameRect.bottomLeft(), frameRect.topLeft(), colorTable.Jonquil);
            render->EndLines2D();

            // Draw portrait
            int portraitOffset = -40;
            if (engine->gameTitle() == GameTitle::MM6) {
                portraitOffset = mm6::monsterPopupPictureOffset(monsterInfo.id);
            } else if (engine->gameTitle() == GameTitle::MM8 && engine->config->gameplay.FixMM8MonsterPortraitOffset.value()) {
                const int id = std::to_underlying(monsterInfo.id);
                if (id >= 1 && id <= 198)
                    portraitOffset += std::bit_cast<int8_t>(mm8::executable().u8(0x4f5a70 + (id - 1) / 3)); // MM8-Rel.exe 0x41e113.
            } else {
                portraitOffset += monster_popup_y_offsets[monsterTypeForMonsterId(monsterInfo.id)];
            }
            render->DrawMonsterPortrait(doll_rect, Portrait_Sprite, portraitOffset);
        }
        pMonsterInfoUI_Doll.currentActionTime += animTimer->dt();

        // Draw name and profession
        std::string str = pActors[uActorID].GetDisplayName();
        GUIWindow::DrawTitleText(assets->pFontComic.get(), 0, 12, colorTable.PaleCanary, str, 3, *pWindow);

        // health bar
        Actor::DrawHealthBar(&pActors[uActorID], *pWindow);
    }

    /*------------------------------- Determine Detail Level -------------------------------*/
    // Debug option for full info
    bool monster_full_informations = engine->config->debug.FullMonsterID.value();
    bool normal_level = monster_full_informations;
    bool expert_level = monster_full_informations;
    bool master_level = monster_full_informations;
    bool grandmaster_level = monster_full_informations;
    bool for_effects = monster_full_informations;
    bool showCurrentHp = monster_full_informations || pParty->pPartyBuffs[PARTY_BUFF_DETECT_LIFE].Active();

    if (pParty->hasActiveCharacter()) {
        Mastery skill_mastery = MASTERY_NONE;
        CombinedSkillValue idMonsterSkill = pParty->activeCharacter().getActualSkillValue(SKILL_MONSTER_ID);
        int skill_points = idMonsterSkill.level();

        if (skill_points > 0) {
            skill_mastery = idMonsterSkill.mastery();
            if (skill_mastery == MASTERY_NOVICE) {
                if (skill_points + 10 >= monsterInfo.level) {
                    normal_level = true;
                }
            } else if (skill_mastery == MASTERY_EXPERT) {
                if (2 * skill_points + 10 >= monsterInfo.level) {
                    normal_level = true;
                    expert_level = true;
                }
            } else if (skill_mastery == MASTERY_MASTER) {
                if (3 * skill_points + 10 >= monsterInfo.level) {
                    normal_level = true;
                    expert_level = true;
                    master_level = true;
                    for_effects = true;
                }
            } else if (skill_mastery == MASTERY_GRANDMASTER) {
                normal_level = true;
                expert_level = true;
                master_level = true;
                grandmaster_level = true;
                for_effects = true;
            }
        }

        // Only play reaction once per right click.
        if (pActors[uActorID].aiState != Dead && pActors[uActorID].aiState != Dying &&
            !monsterIdReactionPlayed && skill_mastery != MASTERY_NONE) {
            SpeechId speech;
            if (normal_level || expert_level || master_level || grandmaster_level) {
                if (monsterInfo.level >= pParty->activeCharacter().uLevel - 5)
                    speech = SPEECH_ID_MONSTER_STRONG;
                else
                    speech = SPEECH_ID_MONSTER_WEAK;
            } else {
                speech = SPEECH_ID_MONSTER_FAIL;
            }
            pParty->activeCharacter().playReaction(speech);
            monsterIdReactionPlayed = true;
        }
    }

    // Additionally show Attack2 if Attack1 is visible, and Special Attack (Break, Insanity...) if Spells are visible:
    bool extended = engine->config->settings.ExtendedMonsterInfo.value();

    /*------------------------------- Left side -------------------------------*/
    GUIFont *font = assets->pFontSmallnum.get();
    int lineAdvance = assets->pFontSmallnum->GetHeight() - 3;
    int pTextHeight = Y_EFFECT_LIST + lineAdvance;  // Start effects below portrait
    if (pWindow) GUIWindow::DrawText(font, {X_LEFT_COLUMN, pTextHeight}, colorTable.Jonquil, localization->str(LSTR_EFFECTS), *pWindow);
    pTextHeight += lineAdvance;
    if (!for_effects) {
        if (pWindow) GUIWindow::DrawText(font, {X_EFFECT_LIST, pTextHeight}, colorTable.White, localization->str(LSTR_UNKNOWN_VALUE), *pWindow);
        pTextHeight += lineAdvance;
    } else {
        bool hasBuffs = false;
        for (ActorBuff buff : pActors[uActorID].buffs.indices()) {
            if (pActors[uActorID].buffs[buff].Active()) {
                hasBuffs = true;
                std::string text = localization->actorBuffName(buff);
                if (!text.empty()) {
                    if (pWindow)
                        GUIWindow::DrawText(font, {X_EFFECT_LIST, pTextHeight}, GetSpellColor(spellForActorBuff(buff)), text, *pWindow);
                    pTextHeight += lineAdvance;
                }
            }
        }
        if (!hasBuffs) {
            if (pWindow)
                GUIWindow::DrawText(font, {X_EFFECT_LIST, pTextHeight}, colorTable.White, localization->str(LSTR_NONE), *pWindow);
            pTextHeight += lineAdvance;
        }
    }

    /*------------------------------- Right side -------------------------------*/
    int leftTextHeight = pTextHeight;
    pTextHeight = Y_POS_DOLL;
    int maxWidth = 0; // The max width of the info at X_RIGHT_DATA
    auto measureWidth = [font, &maxWidth](std::string_view s) {
        int w = font->GetLineWidth(s);
        if (w > maxWidth) maxWidth = w;
    };

    std::string hpStr, acStr;
    if (normal_level) {
        hpStr = fmt::format("{}", monsterInfo.hp);
        acStr = fmt::format("{}", monsterInfo.ac);
    } else {
        hpStr = acStr = localization->str(LSTR_UNKNOWN_VALUE);
    }
    if (showCurrentHp && extended)
        hpStr = fmt::format("{} / {}", pActors[uActorID].hp, hpStr);
    if (pWindow) {
        GUIWindow::DrawText(font, {X_RIGHT_COLUMN, pTextHeight}, colorTable.Jonquil, localization->str(LSTR_HIT_POINTS), *pWindow);
        GUIWindow::DrawText(font, {X_RIGHT_DATA, pTextHeight}, colorTable.White, hpStr, *pWindow);
    } else {
        measureWidth(hpStr);
    }
    pTextHeight += lineAdvance;
    if (pWindow) {
        GUIWindow::DrawText(font, {X_RIGHT_COLUMN, pTextHeight}, colorTable.Jonquil, localization->str(LSTR_ARMOR_CLASS), *pWindow);
        GUIWindow::DrawText(font, {X_RIGHT_DATA, pTextHeight}, colorTable.White, acStr, *pWindow);
    } else {
        measureWidth(acStr);
    }
    pTextHeight += 2 * lineAdvance;


    // TODO(captainurist): Display ranged attack as "Ranged attack". This currently doesn't fit in the table, we used to
    //                     just do attackStr + " R" but that's cryptic. Redo properly with dynamic alignment.

    std::string attackStr, damageStr;
    if (expert_level) {
        attackStr = displayNameForDamageType(monsterInfo.attack1Type, localization);
        if (monsterInfo.attack1DamageBonus) {
            damageStr = fmt::format("{}d{}+{}", monsterInfo.attack1DamageDiceRolls, monsterInfo.attack1DamageDiceSides, monsterInfo.attack1DamageBonus);
        } else {
            damageStr = fmt::format("{}d{}", monsterInfo.attack1DamageDiceRolls, monsterInfo.attack1DamageDiceSides);
        }
    } else {
        attackStr = damageStr = localization->str(LSTR_UNKNOWN_VALUE);
    }
    if (pWindow) {
        GUIWindow::DrawText(font, {X_RIGHT_COLUMN, pTextHeight}, colorTable.Jonquil, localization->str(LSTR_ATTACK), *pWindow);
        GUIWindow::DrawText(font, {X_RIGHT_DATA, pTextHeight}, colorTable.White, attackStr, *pWindow);
    } else {
        measureWidth(attackStr);
    }
    pTextHeight += lineAdvance;
    if (pWindow) {
        GUIWindow::DrawText(font, {X_RIGHT_COLUMN, pTextHeight}, colorTable.Jonquil, localization->str(LSTR_DAMAGE), *pWindow);
        GUIWindow::DrawText(font, {X_RIGHT_DATA, pTextHeight}, colorTable.White, damageStr, *pWindow);
    } else {
        measureWidth(damageStr);
    }
    if (expert_level && extended && monsterInfo.attack2Chance > 0 && (monsterInfo.attack2DamageDiceRolls > 0 || monsterInfo.attack2DamageBonus > 0)) {
        attackStr = displayNameForDamageType(monsterInfo.attack2Type, localization);
        if (monsterInfo.attack2DamageBonus) {
            damageStr = fmt::format("{}d{}+{}", monsterInfo.attack2DamageDiceRolls, monsterInfo.attack2DamageDiceSides, monsterInfo.attack2DamageBonus);
        } else {
            damageStr = fmt::format("{}d{}", monsterInfo.attack2DamageDiceRolls, monsterInfo.attack2DamageDiceSides);
        }
        pTextHeight += lineAdvance;
        if (pWindow) {
            GUIWindow::DrawText(font, {X_RIGHT_COLUMN, pTextHeight}, colorTable.Jonquil, localization->str(LSTR_ATTACK), *pWindow);
            GUIWindow::DrawText(font, {X_RIGHT_DATA, pTextHeight}, colorTable.White, attackStr, *pWindow);
        } else {
            measureWidth(attackStr);
        }
        pTextHeight += lineAdvance;
        if (pWindow) {
            GUIWindow::DrawText(font, {X_RIGHT_COLUMN, pTextHeight}, colorTable.Jonquil, localization->str(LSTR_DAMAGE), *pWindow);
            GUIWindow::DrawText(font, {X_RIGHT_DATA, pTextHeight}, colorTable.White, damageStr, *pWindow);
        } else {
            measureWidth(damageStr);
        }
    }
    if (master_level && extended && monsterInfo.specialAttackType != SPECIAL_ATTACK_NONE) {
        pTextHeight += lineAdvance;
        if (pWindow) {
            GUIWindow::DrawText(font, {X_RIGHT_INDENTED, pTextHeight},
                              monsterSpecialAttackColors[monsterInfo.specialAttackType],
                              localization->specialAttackName(monsterInfo.specialAttackType), *pWindow);
        }
    }
    if (master_level && extended && monsterInfo.specialAbilityType != MONSTER_SPECIAL_ABILITY_NONE) {
        pTextHeight += lineAdvance;
        if (pWindow) {
            GUIWindow::DrawText(font, {X_RIGHT_INDENTED, pTextHeight},
                              monsterSpecialAbilityColors[monsterInfo.specialAbilityType],
                              localization->monsterSpecialAbilityName(monsterInfo.specialAbilityType), *pWindow);
        }
    }
    pTextHeight += 2 * lineAdvance;

    std::string spellTitleStr = localization->str(LSTR_SPELL);
    std::string spell1Str, spell2Str, spell3Str; // 1 is in-line with spellTitleStr (only non-extended), 2 and 3 own lines
    int spellX = extended ? X_RIGHT_INDENTED : X_RIGHT_DEFAULT_SPELLS;
    if (master_level) {
        auto popupSpellName = [](SpellId id) -> const std::string & {
            if (id < SPELL_FIRST_REGULAR || id > SPELL_LAST_REGULAR)
                return localization->str(LSTR_UNKNOWN_VALUE);
            return pSpellStats->pInfos[id].pShortName;
        };
        if (monsterInfo.spell1Id == SPELL_NONE && monsterInfo.spell2Id == SPELL_NONE) {
            spell1Str = localization->str(LSTR_NONE);
            spellX = X_RIGHT_DATA;
        }
        if (monsterInfo.spell1Id != SPELL_NONE && monsterInfo.spell2Id != SPELL_NONE) {
            spellTitleStr = localization->str(LSTR_SPELLS);
        }
        if (monsterInfo.spell1Id != SPELL_NONE) {
            if (extended)
                spell2Str = fmt::format("{} {}", popupSpellName(monsterInfo.spell1Id), localization->skillValueShortString(monsterInfo.spell1SkillMastery));
            else
                spell1Str = popupSpellName(monsterInfo.spell1Id);
        }
        if (monsterInfo.spell2Id != SPELL_NONE) {
            if (extended)
                spell3Str = fmt::format("{} {}", popupSpellName(monsterInfo.spell2Id), localization->skillValueShortString(monsterInfo.spell2SkillMastery));
            else
                spell2Str = popupSpellName(monsterInfo.spell2Id);
        }
    } else {
        spell1Str = localization->str(LSTR_UNKNOWN_VALUE);
        spellX = X_RIGHT_DATA;
    }
    if (pWindow) {
        GUIWindow::DrawText(font, {X_RIGHT_COLUMN, pTextHeight}, colorTable.Jonquil, spellTitleStr, *pWindow);
        if (!spell1Str.empty())
            GUIWindow::DrawText(font, {spellX, pTextHeight}, colorTable.White, spell1Str, *pWindow);
    }
    if (!spell2Str.empty()) {
        pTextHeight += lineAdvance;
        if (pWindow) GUIWindow::DrawText(font, {spellX, pTextHeight}, colorTable.White, spell2Str, *pWindow);
    }
    if (!spell3Str.empty()) {
        pTextHeight += lineAdvance;
        if (pWindow) GUIWindow::DrawText(font, {spellX, pTextHeight}, colorTable.White, spell3Str, *pWindow);
    }
    pTextHeight += 2 * lineAdvance;

    std::array<std::string, 10> resTypes = {
        localization->spellSchoolName(MAGIC_SCHOOL_FIRE),
        localization->spellSchoolName(MAGIC_SCHOOL_AIR),
        localization->spellSchoolName(MAGIC_SCHOOL_WATER),
        localization->spellSchoolName(MAGIC_SCHOOL_EARTH),
        localization->spellSchoolName(MAGIC_SCHOOL_SPIRIT),
        localization->spellSchoolName(MAGIC_SCHOOL_MIND),
        localization->spellSchoolName(MAGIC_SCHOOL_BODY),
        localization->spellSchoolName(MAGIC_SCHOOL_LIGHT),
        localization->spellSchoolName(MAGIC_SCHOOL_DARK),
        localization->str(LSTR_PHYSICAL)
    };

    std::array<int, 10> resValues = {
        monsterInfo.resFire,
        monsterInfo.resAir,
        monsterInfo.resWater,
        monsterInfo.resEarth,
        monsterInfo.resSpirit,
        monsterInfo.resMind,
        monsterInfo.resBody,
        monsterInfo.resLight,
        monsterInfo.resDark,
        monsterInfo.resPhysical, // Physical & Dark were switched, was a bug?
    };

    if (pWindow) GUIWindow::DrawText(font, {X_RIGHT_COLUMN, pTextHeight}, colorTable.Jonquil, localization->str(LSTR_RESISTANCES), *pWindow);
    pTextHeight += lineAdvance;

    std::string resStr;
    for (int i = 0; i < 10; i++) {
        if (!grandmaster_level) {
            resStr = localization->str(LSTR_UNKNOWN_VALUE);
        } else if (resValues[i] == 200) {
            resStr = localization->str(LSTR_IMMUNE);
        } else {
            if (resValues[i]) {
                if (extended)
                    resStr = fmt::format("{}", resValues[i]);
                else
                    resStr = localization->str(LSTR_RESISTANT);
            } else {
                resStr = localization->str(LSTR_NONE);
            }
        }

        if (pWindow) {
            GUIWindow::DrawText(font, {X_RIGHT_INDENTED, pTextHeight}, colorTable.Jonquil, resTypes[i], *pWindow);
            GUIWindow::DrawText(font, {X_RIGHT_DATA, pTextHeight}, colorTable.White, resStr, *pWindow);
        } else {
            measureWidth(resStr);
        }
        pTextHeight += lineAdvance;
    }

    /*------------------------------- Bottom -------------------------------*/
    if (leftTextHeight > pTextHeight) pTextHeight = leftTextHeight;
    pTextHeight += lineAdvance;

    // cast spell: Detect life
    if (showCurrentHp && !extended) {
        if (pWindow) {
            std::string str = fmt::format("{}: {}", localization->str(LSTR_CURRENT_HIT_POINTS), pActors[uActorID].hp);
            GUIWindow::DrawTitleText(font, 0, pTextHeight, colorTable.White, str, 3, *pWindow);
        }
        pTextHeight += lineAdvance;
    }

    // Debug - show actor AI state with full information
    if (monster_full_informations) {
        if (pWindow) {
            std::string str = fmt::format("ActorId: {}   AI State: {}", uActorID, std::to_underlying(pActors[uActorID].aiState));
            GUIWindow::DrawTitleText(font, 0, pTextHeight, colorTable.White, str, 3, *pWindow);
        }
        pTextHeight += lineAdvance;
    }

    return std::make_pair(X_RIGHT_DATA + maxWidth + RIGHT_BOTTOM_MARGIN, pTextHeight + RIGHT_BOTTOM_MARGIN);
}

/**
  * @offset 0x00417BB5
  *
  * @brief Generating message for skill description popup.
  *
  * @param character                     Character whose learned and effective skills are described.
  * @param uPlayerSkillType              Skill type identifier.
  */
std::string CharacterUI_GetSkillDescText(const Character &character, Skill uPlayerSkillType) {
    if (engine->gameTitle() == GameTitle::MM8 &&
        !mm8::nativeSkill(uPlayerSkillType))
        return {};
    const bool isMM6 = engine->gameTitle() == GameTitle::MM6;
    size_t line_width = std::max({
        assets->pFontSmallnum->GetLineWidth(localization->str(LSTR_NORMAL)),
        assets->pFontSmallnum->GetLineWidth(localization->str(LSTR_EXPERT)),
        assets->pFontSmallnum->GetLineWidth(localization->str(LSTR_MASTER)),
        isMM6 ? 0 : assets->pFontSmallnum->GetLineWidth(localization->str(LSTR_GRAND_1)),
        assets->pFontSmallnum->GetLineWidth(localization->str(LSTR_BONUS_2))
    });

    int base_skill = character.getSkillValue(uPlayerSkillType).level();
    int actual_skill = character.getActualSkillValue(uPlayerSkillType).level();

    std::string Description = localization->skillDescription(uPlayerSkillType);
    if (!localization->skillDescriptionNormal(uPlayerSkillType).empty()) {
        Description = fmt::format("{}\n\n", Description);

        for (Mastery mastery : allSkillMasteries()) {
            if (isMM6 && mastery > MASTERY_MASTER)
                continue;
            Description += fmt::format(
                "{::}{}\t{:03}:\t{:03}{}\t000\n",
                GetSkillColor(character, uPlayerSkillType, mastery).tag(),
                localization->masteryName(mastery),
                line_width + 3,
                line_width + 10,
                localization->skillDescription(uPlayerSkillType, mastery)
            );
        }
    }

    if (base_skill != actual_skill)
        Description += fmt::format("{::}\n{}\t{:03}:\t{:03}+{}\n", colorTable.White.tag(), localization->str(LSTR_BONUS_2), line_width + 3, line_width + 10, actual_skill - base_skill);

    return Description;
}

void CharacterUI_SkillsTab_ShowHint() {
    const auto *character = characterScreenCharacter();
    if (!character)
        return;
    Pointi mousePos = mouse->position();
    int pX = mousePos.x;
    int pY = mousePos.y;

    const bool header = engine->gameTitle() == GameTitle::MM8 ? mm8SkillsHeaderHintRect.contains(mousePos) :
        pX >= 24 && pX <= 455 && pY >= 18 && pY <= 36;
    if (!header) {
        for (GUIButton *pButton : pGUIWindow_CurrentMenu->vButtons) {
            if (pButton->msg == UIMSG_SkillUp && pButton->Contains(pX, pY)) {
                if (engine->gameTitle() == GameTitle::MM8 && !isCurrentMM8SkillScreenRow(pButton->msg_param))
                    continue;
                Skill skill = static_cast<Skill>(pButton->msg_param);
                std::string pSkillDescText = CharacterUI_GetSkillDescText(*character, skill);
                CharacterUI_DrawTooltip(localization->skillName(skill), pSkillDescText);
                return;
            }
        }
    } else {
        CharacterUI_DrawTooltip(localization->str(LSTR_SKILL_POINTS), localization->skillPointsDescription());
    }
}

//----- (00418083) --------------------------------------------------------
void CharacterUI_StatsTab_ShowHint() {
    const auto *character = characterScreenCharacter();
    if (!character)
        return;
    int pStringNum;         // edi@1
    Color pTextColor;  // eax@15
    std::string pHourWord;  // ecx@17
    std::string pDayWord;   // eax@20

    Pointi pt = mouse->position();
    if (engine->gameTitle() == GameTitle::MM8)
        pt.y -= 15; // Native MM8's complete 26-row hint table retains x/width and moves every y by +15.
    for (pStringNum = 0; pStringNum < stat_string_coord.size(); ++pStringNum) {
        if (pt.x >= stat_string_coord[pStringNum].x &&
            pt.x <= stat_string_coord[pStringNum].x +
                        stat_string_coord[pStringNum].width) {
            if (pt.y >= stat_string_coord[pStringNum].y &&
                pt.y <= stat_string_coord[pStringNum].y +
                            stat_string_coord[pStringNum].height)
                break;
        }
    }

    if (engine->gameTitle() == GameTitle::MM8 && pStringNum == stat_string_coord.size() &&
        !mm8StatsClassHintRect.contains(mouse->position()))
        return;

    switch (pStringNum) {
        case 0:  // Attributes
        case 1:
        case 2:
        case 3:
        case 4:
        case 5:
        case 6:
            CharacterUI_DrawTooltip(
                localization->attributeName(static_cast<Attribute>(pStringNum)),
                localization->attributeDescription(static_cast<Attribute>(pStringNum)));
            break;
        case 7:  // Health Points
            CharacterUI_DrawTooltip(localization->str(LSTR_HIT_POINTS), localization->hpDescription());
            break;
        case 8:  // Spell Points
            CharacterUI_DrawTooltip(localization->str(LSTR_SPELL_POINTS), localization->spDescription());
            break;
        case 9:  // Armour class
            CharacterUI_DrawTooltip(localization->str(LSTR_ARMOR_CLASS), localization->armourClassDescription());
            break;
        case 10:  // Character Condition
        {
            std::string str = std::string(localization->characterConditionDescription()) + "\n";

            for (Condition condition : conditionImportancyTable()) {
                if (character->conditions.has(condition)) {
                    str += " \n";
                    Duration condition_time = pParty->GetPlayingTime() - character->conditions.get(condition);
                    CivilDuration d = condition_time.toCivilDuration();
                    pTextColor = GetConditionDrawColor(condition);
                    str += fmt::format("{::}{}\f00000 - ", pTextColor.tag(), localization->characterConditionName(condition));
                    if (d.hours && d.hours <= 1)
                        pHourWord = localization->str(LSTR_HOUR);
                    else
                        pHourWord = localization->str(LSTR_HOURS);
                    if (d.days && d.days <= 1)
                        pDayWord = localization->str(LSTR_DAY_CAPITALIZED);
                    else
                        pDayWord = localization->str(LSTR_DAYS);
                    str += fmt::format("{} {}, {} {}", d.days, pDayWord, d.hours, pHourWord);
                }
            }

            if (!str.empty())
                CharacterUI_DrawTooltip(localization->str(LSTR_CONDITION), str);
            break;
        }

        case 11:  // Fast Spell
            CharacterUI_DrawTooltip(localization->str(LSTR_QUICK_SPELL), localization->fastSpellDescription());
            break;

        case 12:  // Character Age
            CharacterUI_DrawTooltip(localization->str(LSTR_AGE), localization->ageDescription());
            break;

        case 13:  // Character Level
            CharacterUI_DrawTooltip(localization->str(LSTR_LEVEL), localization->levelDescription());
            break;

        case 14:  // Experience
        {
            int eligbleLevel = character->uLevel;
            do {
                if (character->experience < GetExperienceRequiredForLevel(eligbleLevel)) {
                    break;
                }
                ++eligbleLevel;
            } while (eligbleLevel <= 10000);

            std::string str;
            if (eligbleLevel > character->uLevel) {
                str = localization->format(LSTR_YOU_ARE_ELIGIBLE_TO_TRAIN_TO_U, eligbleLevel);
            }
            int nextLevelExp = GetExperienceRequiredForLevel(eligbleLevel) - character->experience;
            str += "\n" + localization->format(LSTR_YOU_NEED_D_MORE_EXPERIENCE_TO_TRAIN_TO, nextLevelExp, eligbleLevel + 1);
            str = std::string(localization->expDescription()) + "\n \n" + str;

            CharacterUI_DrawTooltip(localization->str(LSTR_EXPERIENCE), str);
            break;
        }

        case 15:  // Attack Bonus
        {
            Duration meleerecov = character->GetAttackRecoveryTime(false);
            // TODO(captainurist): fmt can throw
            // TODO(captainurist): write it out in game seconds?
            std::string description = fmt::sprintf(localization->str(LSTR_FMT_RECOVERY_TIME_D), meleerecov.ticks());
            description = fmt::format("{}\n\n{}", localization->meleeAttackDescription(), description);
            CharacterUI_DrawTooltip(localization->str(LSTR_ATTACK_BONUS), description);
            break;
        }
        case 16:  // Attack Damage
            CharacterUI_DrawTooltip(localization->str(LSTR_ATTACK_DAMAGE), localization->meleeDamageDescription());
            break;

        case 17:  // Missle Bonus
        {
            bool hasBow = !!character->inventory.entry(ITEM_SLOT_BOW);
            InventoryConstEntry weapon = character->inventory.entry(ITEM_SLOT_MAIN_HAND);
            bool hasBlaster = weapon && weapon->skill() == SKILL_BLASTER;
            // TODO(captainurist): fmt can throw
            std::string description;
            if (hasBow || hasBlaster) {
                // Blaster takes precendence in the event both are equipped
                Duration missRecov = character->GetAttackRecoveryTime(!hasBlaster);
                description = fmt::sprintf(localization->str(LSTR_FMT_RECOVERY_TIME_D), missRecov.ticks()); // NOLINT: this is not ::sprintf.
            } else {
                description = localization->str(LSTR_RECOVERY_TIME_NA);
            }
            description = fmt::format("{}\n\n{}", localization->rangedAttackDescription(), description);
            CharacterUI_DrawTooltip(localization->str(LSTR_SHOOT_BONUS), description);
            break;
        }
        case 18:  // Missle Damage
            CharacterUI_DrawTooltip(localization->str(LSTR_SHOOT_DAMAGE), localization->rangedDamageDescription());
            break;

        case 19:  // Fire Resistance
            CharacterUI_DrawTooltip(localization->str(LSTR_FIRE), localization->fireResistanceDescription());
            break;

        case 20:  // Air Resistance
            CharacterUI_DrawTooltip(localization->str(LSTR_AIR), localization->airResistanceDescription());
            break;

        case 21:  // Water Resistance
            CharacterUI_DrawTooltip(localization->str(LSTR_WATER), localization->waterResistanceDescription());
            break;

        case 22:  // Earth Resistance
            CharacterUI_DrawTooltip(localization->str(LSTR_EARTH), localization->earthResistanceDescription());
            break;

        case 23:  // Mind Resistance
            CharacterUI_DrawTooltip(localization->str(LSTR_MIND), localization->mindResistanceDescription());
            break;

        case 24:  // Body Resistance
            CharacterUI_DrawTooltip(localization->str(LSTR_BODY), localization->bodyResistanceDescription());
            break;

        case 25:  // Skill Points
            CharacterUI_DrawTooltip(localization->str(LSTR_SKILL_POINTS), localization->skillPointsDescription());
            break;

        case 26:  // Class description
            CharacterUI_DrawTooltip(localization->expand(localization->className(*character)),
                                    localization->classDescription(*character));
            break;

        default:
            break;
    }
}

//----- (00410B28) --------------------------------------------------------
void DrawSpellDescriptionPopup(SpellId spell_id, const Character *inspection = nullptr) {
    SpellInfo *spell;             // esi@1
    unsigned int v3;              // eax@2

    Pointi pt = mouse->position();

    spell = &pSpellStats->pInfos[spell_id];
    if (pt.y <= 250)
        v3 = pt.y + 30;
    else
        v3 = 30;

    Recti frameRect(90, v3, 328, 68);

    int v5 = std::max({
        assets->pFontSmallnum->GetLineWidth(localization->str(LSTR_NORMAL)),
        assets->pFontSmallnum->GetLineWidth(localization->str(LSTR_EXPERT)),
        assets->pFontSmallnum->GetLineWidth(localization->str(LSTR_MASTER)),
        assets->pFontSmallnum->GetLineWidth(localization->str(LSTR_GRAND_1))
    });

    std::string str = fmt::format(
        "{}\n\n{}\t{:03}:\t{:03}{}\t000\n{}\t{:03}:\t{:03}{}\t000\n{}\t{:03}:\t{:03}{}\t000\n{}\t{:03}:\t{:03}{}",
        spell->pDescription,
        localization->str(LSTR_NORMAL), v5 + 3, v5 + 10, spell->pBasicSkillDesc,
        localization->str(LSTR_EXPERT), v5 + 3, v5 + 10, spell->pExpertSkillDesc,
        localization->str(LSTR_MASTER), v5 + 3, v5 + 10, spell->pMasterSkillDesc,
        localization->str(LSTR_GRAND_1), v5 + 3, v5 + 10, spell->pGrandmasterSkillDesc
    );
    frameRect.h += assets->pFontSmallnum->CalcTextHeight(str, frameRect.w, 0);
    if (frameRect.h < 150)
        frameRect.h = 150;
    // MM8-Rel.exe 0x4125D2 keeps the spell popup at 460 pixels independently of the world viewport.
    frameRect.w = engine->gameTitle() == GameTitle::MM8 ? 460 : pViewport.w;
    render->EndTextNew();
    GUIWindow::DrawMessageBox(frameRect, "");
    frameRect.w -= 12;
    frameRect.h -= 12;
    GUIWindow::DrawTitleText(
        assets->pFontArrus.get(), 0x78u, 0xCu, colorTable.PaleCanary, spell->name, 3, frameRect);
    GUIWindow::DrawText(assets->pFontSmallnum.get(), {120, 44}, colorTable.White, str, frameRect);
    frameRect.w = 108;
    const Character &reader = inspection ? *inspection : pParty->activeCharacter();
    Skill skill = engine->gameTitle() == GameTitle::MM8 ? skillForMM8SpellbookPage(reader.mm8SpellbookPage) :
        skillForMagicSchool(reader.lastOpenedSpellbookPage);
    Mastery skill_mastery = engine->gameTitle() == GameTitle::MM8 ? reader.getActualSkillValue(skill).mastery() : reader.getSkillValue(skill).mastery();
    GUIWindow::DrawTitleText(assets->pFontComic.get(), 12, 75, colorTable.White, localization->skillName(skill), 3, frameRect);

    if (skill_mastery == Mastery::MASTERY_NONE) {
        if (!inspection && engine->config->debug.AllMagic.value()) {
            skill_mastery = Mastery::MASTERY_GRANDMASTER;
        } else if (!inspection && engine->gameTitle() != GameTitle::MM8) {
            assert(false && "Character doesnt have this magic skill!");
        }
    }

    const bool unavailableCost = skill_mastery == MASTERY_NONE && (inspection || engine->gameTitle() == GameTitle::MM8);
    const std::string manaCost = unavailableCost ? "N/A" : std::to_string(
        engine->gameTitle() == GameTitle::MM6 ? mm6::spellManaRecovery(spell_id, skill_mastery).mana : pSpellDatas[spell_id].mana_per_skill[skill_mastery]);
    auto str2 = fmt::format("{}\n{}", localization->str(LSTR_SP_COST), manaCost);
    GUIWindow::DrawTitleText(
        assets->pFontComic.get(), 12,
        frameRect.h - assets->pFontComic->GetHeight() - 16, colorTable.White, str2,
        3, frameRect);
    dword_507B00_spell_info_to_draw_in_popup = SPELL_NONE;
}

void GUIWindow_CharacterRecord::showInspectionHint(Pointi position) {
    auto *character = displayedCharacter();
    if (!isMM8Inspection() || !character)
        return;
    if (_inspectionTab == 2) {
        if (const auto spell = mm8InspectionSpellAt(*character, position); spell != SPELL_NONE)
            DrawSpellDescriptionPopup(spell, character);
        return;
    }
    if (_inspectionTab == 1)
        return;
    if (mm8PaperdollViewport.contains(position) || current_character_screen_window == WINDOW_CHARACTER_INVENTORY) {
        int index = -1;
        if (mm8PaperdollViewport.contains(position)) {
            index = mm8PaperdollItemAt(*character, position);
        } else if (characterInventoryGridRect(GameTitle::MM8).contains(position)) {
            if (auto entry = character->inventory.entry(mapToInventoryGrid(position, characterInventoryGridOrigin(GameTitle::MM8))))
                index = entry.index();
        }
        if (index >= 0) {
            if (auto entry = character->inventory.entry(index)) {
                Item copy = *entry;
                GameUI_DrawItemInfo(&copy, true);
            }
        }
        return;
    }
    if (current_character_screen_window == WINDOW_CHARACTER_STATS)
        CharacterUI_StatsTab_ShowHint();
    else if (current_character_screen_window == WINDOW_CHARACTER_SKILLS)
        CharacterUI_SkillsTab_ShowHint();
}

/**
 * @offset 0x41D73D
 */
static void drawBuffPopupWindow() {
    int stringCount;

    static constexpr IndexedArray<Color, PARTY_BUFF_FIRST, PARTY_BUFF_LAST> spellTooltipColors = {
        {PARTY_BUFF_RESIST_AIR,             colorTable.Anakiwa},
        {PARTY_BUFF_RESIST_BODY,            colorTable.FlushOrange},
        {PARTY_BUFF_DAY_OF_GODS,            colorTable.PaleCanary},
        {PARTY_BUFF_DETECT_LIFE,            colorTable.Mercury},
        {PARTY_BUFF_RESIST_EARTH,           colorTable.Gray},
        {PARTY_BUFF_FEATHER_FALL,           colorTable.Anakiwa},
        {PARTY_BUFF_RESIST_FIRE,            colorTable.DarkOrange},
        {PARTY_BUFF_FLY,                    colorTable.Anakiwa},
        {PARTY_BUFF_HASTE,                  colorTable.DarkOrange},
        {PARTY_BUFF_HEROISM,                colorTable.Mercury},
        {PARTY_BUFF_IMMOLATION,             colorTable.DarkOrange},
        {PARTY_BUFF_INVISIBILITY,           colorTable.Anakiwa},
        {PARTY_BUFF_RESIST_MIND,            colorTable.PurplePink},
        {PARTY_BUFF_PROTECTION_FROM_MAGIC,  colorTable.FlushOrange},
        {PARTY_BUFF_SHIELD,                 colorTable.Anakiwa},
        {PARTY_BUFF_STONE_SKIN,             colorTable.Gray},
        {PARTY_BUFF_TORCHLIGHT,             colorTable.DarkOrange},
        {PARTY_BUFF_RESIST_WATER,           colorTable.AzureRadiance},
        {PARTY_BUFF_WATER_WALK,             colorTable.AzureRadiance},
        {PARTY_BUFF_WIZARD_EYE,             colorTable.Anakiwa}
    };

    Recti frameRect(38, 60, 400, 0);

    stringCount = 0;
    for (SpellBuff &spellBuff : pParty->pPartyBuffs) {
        stringCount += (spellBuff.Active()) ? 1 : 0;
    }

    frameRect.h = assets->pFontArrus->GetHeight() + 72;
    frameRect.h += (stringCount - 1) * assets->pFontArrus->GetHeight();
    GUIWindow::DrawMessageBox(frameRect, "");
    GUIWindow::DrawTitleText(assets->pFontArrus.get(), 0, 12, colorTable.White, localization->str(LSTR_ACTIVE_PARTY_SPELLS), 3, frameRect);
    if (!stringCount) {
        GUIWindow::DrawTitleText(assets->pFontComic.get(), 0, 40, colorTable.White, localization->str(LSTR_NONE), 3, frameRect);
    }

    stringCount = 0;
    for (PartyBuff i : pParty->pPartyBuffs.indices()) {
        if (pParty->pPartyBuffs[i].Active()) {
            Duration remaingTime = pParty->pPartyBuffs[i].GetExpireTime() - pParty->GetPlayingTime();
            int yPos = stringCount * assets->pFontComic->GetHeight() + 40;
            const SpellId mm6Spell = engine->gameTitle() == GameTitle::MM6 ? mm6::partyBuffSpell(i) : SPELL_NONE;
            const std::string_view name = mm6Spell != SPELL_NONE ? pSpellStats->pInfos[mm6Spell].name : localization->partyBuffName(i);
            GUIWindow::DrawText(assets->pFontComic.get(), {52, yPos}, spellTooltipColors[i], name, frameRect);
            DrawBuff_remaining_time_string(yPos, frameRect, remaingTime, assets->pFontComic.get());
            stringCount++;
            if (engine->gameTitle() != GameTitle::MM6 && i == PARTY_BUFF_PROTECTION_FROM_MAGIC && engine->config->gameplay.ShowProtectionMagicPower.value()) {
                yPos = stringCount * assets->pFontComic->GetHeight() + 40;
                GUIWindow::DrawText(assets->pFontComic.get(), {32, yPos}, colorTable.White, "\r020" + localization->format(LSTR_REMAINING_POWER, pParty->pPartyBuffs[i].power), frameRect);
                stringCount++;
            }
        }
    }
}

/**
 * @offset 0x4B1523
 */
void showSpellbookInfo(ItemId spellbook) {
    const bool isMM6 = engine->gameTitle() == GameTitle::MM6;
    if (!isMM6)
        assert(isSpellbook(spellbook));
    SpellId spell;
    if (isMM6)
        spell = mm6::spellForSpellbook(spellbook);
    else if (engine->gameTitle() == GameTitle::MM8)
        spell = mm8::spellForSpellbook(spellbook); // The shelf description must match the native spell the book teaches.
    else
        spell = spellForSpellbook(spellbook);

    Pointi cursorPos = EngineIocContainer::ResolveMouse()->position();
    int popupVertPos = 30;
    if (cursorPos.y <= 320) {
        popupVertPos = cursorPos.y + 30;
    }

    Recti popup(90, popupVertPos, 328, 68);

    int maxLineWidth = std::max({
        assets->pFontSmallnum->GetLineWidth(localization->str(LSTR_NORMAL)),
        assets->pFontSmallnum->GetLineWidth(localization->str(LSTR_EXPERT)),
        assets->pFontSmallnum->GetLineWidth(localization->str(LSTR_MASTER)),
        isMM6 ? 0 : assets->pFontSmallnum->GetLineWidth(localization->str(LSTR_GRAND_1))});

    std::string str = fmt::format("{}\n\n{}\t{:03}:\t{:03}{}\t000\n{}\t{:03}:\t{:03}{}\t000\n{}\t{:03}:\t{:03}{}",
                                  pSpellStats->pInfos[spell].pDescription,
                                  localization->str(LSTR_NORMAL), maxLineWidth + 3, maxLineWidth + 10, pSpellStats->pInfos[spell].pBasicSkillDesc,
                                  localization->str(LSTR_EXPERT), maxLineWidth + 3, maxLineWidth + 10, pSpellStats->pInfos[spell].pExpertSkillDesc,
                                  localization->str(LSTR_MASTER), maxLineWidth + 3, maxLineWidth + 10, pSpellStats->pInfos[spell].pMasterSkillDesc);
    if (!isMM6)
        str += fmt::format("\n{}\t{:03}:\t{:03}{}\t000", localization->str(LSTR_GRAND_1), maxLineWidth + 3,
                           maxLineWidth + 10, pSpellStats->pInfos[spell].pGrandmasterSkillDesc);

    popup.h += assets->pFontSmallnum->CalcTextHeight(str, popup.w, 0);
    if (popup.h < 150) {
        popup.h = 150;
    }
    popup.w = pViewport.w;
    GUIWindow::DrawMessageBox(popup, "");
    popup.w -= 12;
    popup.h -= 12;
    GUIWindow::DrawTitleText(assets->pFontArrus.get(), 0x78u, 0xCu, colorTable.PaleCanary, pSpellStats->pInfos[spell].name, 3u, popup);
    GUIWindow::DrawText(assets->pFontSmallnum.get(), {120, 44}, colorTable.White, str, popup);
    popup.w = 108;
    GUIWindow::DrawTitleText(assets->pFontComic.get(), 0xCu, 0x4Bu, colorTable.White, localization->skillName(skillForSpell(spell)), 3u, popup);

    const int manaCost = engine->gameTitle() == GameTitle::MM6
        ? mm6::spellManaRecovery(spell, MASTERY_NOVICE).mana
        : pSpellDatas[spell].mana_per_skill[MASTERY_NOVICE];
    str = fmt::format("{}\n{}", localization->str(LSTR_SP_COST), manaCost);
    GUIWindow::DrawTitleText(assets->pFontComic.get(), 0xCu, popup.h - assets->pFontComic->GetHeight() - 16, colorTable.White, str, 3, popup);
}

//----- new function
void ShowPopupShopSkills() {
    Pointi mousePos = mouse->position();
    int pX = mousePos.x;
    int pY = mousePos.y;

    if (pDialogueWindow && pDialogueWindow->pNumPresenceButton != 0) {
        for (GUIButton *pButton : pDialogueWindow->vButtons) {
            if (pButton->Contains(pX, pY)) {
                if (IsSkillLearningDialogue((DialogueId)pButton->msg_param)) {
                    auto skill_id = GetLearningDialogueSkill((DialogueId)pButton->msg_param);
                    if (minotaur::masteryCap(pParty->activeCharacter().classType, skill_id) != MASTERY_NONE &&
                        !pParty->activeCharacter().pActiveSkills[skill_id]) {
                        // is this skill visible
                        std::string pSkillDescText = CharacterUI_GetSkillDescText(pParty->activeCharacter(), skill_id);
                        CharacterUI_DrawTooltip(localization->skillName(skill_id), pSkillDescText);
                        return;
                    }
                }
            }
        }
    }
}


//----- (004B1A2D) --------------------------------------------------------
void ShowPopupShopItem() {
    // TODO(pskelton): Extract common item picking code
    Item *item;  // ecx@13
    int invindex;
    int testpos;
    HouseType houseType = window_SpeakInHouse->buildingType();
    DialogueId dialogue = window_SpeakInHouse->currentDialogue();

    if (engine->gameTitle() == GameTitle::MM8 && isGuildBuyBooksDialogue(dialogue)) {
        if (auto *guild = dynamic_cast<GUIWindow_MagicGuild *>(window_SpeakInHouse.get()))
            guild->showMM8SpellbookInfo(EngineIocContainer::ResolveMouse()->position());
        return; // MM8 school shelves use their own records and the same hit boxes as drawing and buying.
    }

    if (houseType == HOUSE_TYPE_INVALID)
        return;

    if (dialogue < DIALOGUE_SHOP_BUY_STANDARD)
        return;

    Pointi pt = EngineIocContainer::ResolveMouse()->position();
    int testx;

    if (houseType <= HOUSE_TYPE_ALCHEMY_SHOP) {
        if ((dialogue == DIALOGUE_SHOP_BUY_STANDARD || dialogue == DIALOGUE_SHOP_BUY_SPECIAL) &&
            engine->gameTitle() == GameTitle::MM8 && houseType != HOUSE_TYPE_WEAPON_SHOP) {
            HouseId house = window_SpeakInHouse->houseId();
            std::array<Item, 12> &wares = dialogue == DIALOGUE_SHOP_BUY_STANDARD ? pParty->standartItemsInShops[house] : pParty->specialItemsInShops[house];
            if (const std::optional<int> slot = mm8ShopWareAt(houseType, wares, pt))
                GameUI_DrawItemInfo(&wares[*slot]);
            return;
        }
        if (dialogue == DIALOGUE_SHOP_BUY_STANDARD || dialogue == DIALOGUE_SHOP_BUY_SPECIAL) {
            switch (houseType) {
                case HOUSE_TYPE_WEAPON_SHOP: {
                    testx = (pt.x - 30) / 70;
                    if (testx >= 0 && testx < 6) {
                        if (dialogue == DIALOGUE_SHOP_BUY_STANDARD)
                            item = &pParty->standartItemsInShops[window_SpeakInHouse->houseId()][testx];
                        else
                            item = &pParty->specialItemsInShops[window_SpeakInHouse->houseId()][testx];

                        if (item->itemId != ITEM_NULL) {
                            testpos = ((60 - (shop_ui_items_in_store[testx]->width() / 2)) + testx * 70);
                            if (pt.x >= testpos && pt.x < (testpos + (shop_ui_items_in_store[testx]->width()))) {
                                if (pt.y >= weaponYPos[testx] + 30 && pt.y < (weaponYPos[testx] + 30 + (shop_ui_items_in_store[testx]->height()))) {
                                    GameUI_DrawItemInfo(item);
                                }
                            } else {
                                return;
                            }
                        }
                    } else {
                        return;
                    }

                    break;
                }

                case HOUSE_TYPE_ARMOR_SHOP:
                    testx = (pt.x - 40) / 105;
                    if (testx >= 0 && testx < 4) {
                        if (pt.y >= 126) {
                            testx += 4;
                        }

                        if (dialogue == DIALOGUE_SHOP_BUY_STANDARD)
                            item = &pParty->standartItemsInShops[window_SpeakInHouse->houseId()][testx];
                        else
                            item = &pParty->specialItemsInShops[window_SpeakInHouse->houseId()][testx];

                        if (item->itemId != ITEM_NULL) {
                            if (testx >= 4) {
                                testpos = ((90 - (shop_ui_items_in_store[testx]->width() / 2)) + (testx * 105) - 420);  // low row
                            } else {
                                testpos = ((86 - (shop_ui_items_in_store[testx]->width() / 2)) + testx * 105);
                            }

                            if (pt.x >= testpos && pt.x <= testpos + (shop_ui_items_in_store[testx]->width())) {
                                if ((pt.y >= 126 && pt.y < (126 + (shop_ui_items_in_store[testx]->height()))) ||
                                    (pt.y <= 98 && pt.y >= (98 - (shop_ui_items_in_store[testx]->height())))) {
                                    GameUI_DrawItemInfo(item);
                                } else {
                                    return;
                                }
                            }
                        } else {
                            return;
                        }
                    }
                    break;

                case HOUSE_TYPE_ALCHEMY_SHOP:
                case HOUSE_TYPE_MAGIC_SHOP:
                    testx = (pt.x) / 75;
                    // testx limits check
                    if (testx >= 0 && testx < 6) {
                        if (pt.y >= 152) {
                            testx += 6;
                        }

                        if (dialogue == DIALOGUE_SHOP_BUY_STANDARD)
                            item = &pParty->standartItemsInShops[window_SpeakInHouse->houseId()][testx];
                        else
                            item = &pParty->specialItemsInShops[window_SpeakInHouse->houseId()][testx];

                        if (item->itemId != ITEM_NULL) {
                            if (pt.y > 152) {
                                testpos = 75 * testx - (shop_ui_items_in_store[testx]->width() / 2) + 40 - 450;
                            } else {
                                testpos = 75 * testx - (shop_ui_items_in_store[testx]->width() / 2) + 40;
                            }

                            if (pt.x >= testpos && pt.x <= testpos + (shop_ui_items_in_store[testx]->width())) {
                                if ((pt.y <= 308 && pt.y >= (308 - (shop_ui_items_in_store[testx]->height()))) ||
                                    (pt.y <= 152 && pt.y >= (152 - (shop_ui_items_in_store[testx]->height())))) {
                                    GameUI_DrawItemInfo(item);
                                } else {
                                    return;
                                }
                            }
                        } else {
                            return;
                        }
                    }
                    break;

                default:
                    // v3 = render->pActiveZBuffer[mouse.x +
                    // pSRZBufferLineOffsets[mouse.y]] & 0xFFFF; if (!v3)
                    // return;
                    // v7 = &pParty->StandartItemsInShops[(unsigned
                    // int)window_SpeakInHouse->ptr_1C][v3 - 1]; if
                    // (dialogue == DIALOGUE_SHOP_BUY_SPECIAL) v7 =
                    // &pParty->SpecialItemsInShops[(unsigned
                    // int)window_SpeakInHouse->ptr_1C][v3 - 1];
                    // GameUI_DrawItemInfo(v7);
                    return;
                    break;
            }
        }

        if (dialogue >= DIALOGUE_SHOP_SELL && dialogue <= DIALOGUE_SHOP_REPAIR || dialogue == DIALOGUE_SHOP_DISPLAY_EQUIPMENT) {
            Pointi pos = mapToInventoryGrid(pt, characterInventoryGridOrigin(engine->gameTitle()));
            if (!characterInventoryGridRect(engine->gameTitle()).contains(pt) || !pParty->activeCharacter().inventory.entry(pos))
                return;

            GameUI_DrawItemInfo(pParty->activeCharacter().inventory.entry(pos).get());
            return;
        }
    }

    if (houseType <= HOUSE_TYPE_MIRRORED_PATH_GUILD && dialogue == DIALOGUE_GUILD_BUY_BOOKS) {
        int testx = (pt.x - 32) / 70;
        if (testx >= 0 && testx < 6) {
            if (pt.y >= 250) {
                testx += 6;
            }

            item = &pParty->spellBooksInGuilds[window_SpeakInHouse->houseId()][testx];

            if (item->itemId != ITEM_NULL) {
                int testpos;
                if (pt.y >= 250) {
                    testpos = 32 + 70 * testx - 420;
                } else {
                    testpos = 32 + 70 * testx;
                }

                if (pt.x >= testpos && pt.x <= testpos + (shop_ui_items_in_store[testx]->width())) {
                    if ((pt.y >= 90 && pt.y <= (90 + (shop_ui_items_in_store[testx]->height()))) || (pt.y >= 250 && pt.y <= (250 + (shop_ui_items_in_store[testx]->height())))) {
                        showSpellbookInfo(pParty->spellBooksInGuilds[window_SpeakInHouse->houseId()][testx].itemId);
                    }
                }
            }
        }
    }
}

//----- (0041D3B7) --------------------------------------------------------
void GameUI_CharacterQuickRecord_Draw(Recti window, int characterIndex) {
    if (characterIndex < 0 || characterIndex >= std::ssize(pParty->pCharacters))
        return;
    GraphicsImage *v13;              // eax@6
    std::string spellName;   // eax@16
    int v36;                 // esi@22
    int uFramesetIDa;        // [sp+20h] [bp-8h]@18
    Character *player = &pParty->pCharacters[characterIndex];

    unsigned numActivePlayerBuffs = 0;
    for (const SpellBuff &buff : player->pCharacterBuffs)
        if (buff.Active())
            ++numActivePlayerBuffs;

    window.h = ((assets->pFontArrus->GetHeight() + 162) + ((numActivePlayerBuffs - 1) * assets->pFontArrus->GetHeight()));
    GUIWindow::DrawMessageBox(window, "");

    if (player->IsEradicated()) {
        v13 = game_ui_player_face_eradicated;
    } else if (player->IsDead()) {
        v13 = game_ui_player_face_dead;
    } else {
        int faceTextureIndex = 1;
        if (player->portrait == PORTRAIT_TALK)
            faceTextureIndex = player->talkAnimation.currentFrameIndex();
        else
            faceTextureIndex = pPortraitFrameTable->animationFrameIndex(pPortraitFrameTable->animationId(player->portrait),
                                                                        animTimer->time());
        if (engine->gameTitle() == GameTitle::MM6 && !mm6::isValidPortraitFrame(faceTextureIndex))
            faceTextureIndex = 1;
        player->portraitImageIndex = faceTextureIndex - 1;
        v13 = game_ui_player_faces[characterIndex][faceTextureIndex - 1];
    }

    Pointi portraitPosition(window.x + 24, window.y + 24);
    PortraitId modPortrait = player->portrait == PORTRAIT_TALK ? player->talkAnimation.currentPortrait() : player->portrait;
    if (GraphicsImage *custom = assets->getCustomPortrait(characterIndex, modPortrait, player->GetMajorConditionIdx()))
        render->DrawQuad2D(custom, Recti(Pointi(), custom->size()), Recti(portraitPosition, v13->size()));
    else
        render->DrawQuad2D(v13, portraitPosition);

    // TODO(captainurist): do a 2nd rewrite here
    auto str =
        fmt::format("{::}{}\f00000\n", ui_character_header_text_color.tag(), NameAndTitle(*player))
        + fmt::format("{} : {::}{}\f00000 / {}\n",
                      localization->str(LSTR_HIT_POINTS),
                      UI_GetHealthManaAndOtherQualitiesStringColor(player->health, player->GetMaxHealth()).tag(),
                      player->health, player->GetMaxHealth())
        + fmt::format("{} : {::}{}\f00000 / {}\n",
                      localization->str(LSTR_SPELL_POINTS),
                      UI_GetHealthManaAndOtherQualitiesStringColor(player->mana, player->GetMaxMana()).tag(),
                      player->mana, player->GetMaxMana())
        + fmt::format("{}: {::}{}\f00000\n",
                     localization->str(LSTR_CONDITION),
                     GetConditionDrawColor(player->GetMajorConditionIdx()).tag(),
                     localization->characterConditionName(player->GetMajorConditionIdx()));

    if (player->uQuickSpell != SPELL_NONE)
        spellName = pSpellStats->pInfos[player->uQuickSpell].pShortName;
    else
        spellName = localization->str(LSTR_NONE);

    str += fmt::format("{}: {}", localization->str(LSTR_QUICK_SPELL), spellName);

    GUIWindow::DrawText(assets->pFontArrus.get(), {120, 22}, colorTable.White, str, window);

    uFramesetIDa = 0;
    for (CharacterBuff i : player->pCharacterBuffs.indices()) {
        SpellBuff *buff = &player->pCharacterBuffs[i];
        if (buff->Active()) {
            v36 = uFramesetIDa++ * assets->pFontComic->GetHeight() + 134;
            GUIWindow::DrawText(assets->pFontComic.get(), {52, v36},
                             ui_game_character_record_playerbuff_colors[i],
                             localization->characterBuffName(i), window);
            DrawBuff_remaining_time_string(
                v36, window, buff->GetExpireTime() - pParty->GetPlayingTime(),
                assets->pFontComic.get());
        }
    }

    auto active_spells = localization->format(
        LSTR_ACTIVE_SPELLS_S,
        uFramesetIDa == 0 ? localization->str(LSTR_NONE) : "");
    GUIWindow::DrawText(assets->pFontArrus.get(), {14, 114}, colorTable.White, active_spells, window);
}

void GameUI_DrawNPCPopup(int _this) {  // PopupWindowForBenefitAndJoinText
    if (!isHirelingsBlockedOnMap(engine->gameTitle(), engine->_currentLoadedMapId)) {
        FlatHirelings buf;
        buf.Prepare();

        if (_this + pParty->hirelingScrollPosition < buf.Size()) {
            NPCData *pNPC = getNPCData(-1 - pParty->hirelingScrollPosition - _this);
            std::string pText;

            if (pNPC) {
                // TODO(captainurist): we need a saner check for baby dragon, comparing pointers here is questionable.
                if (pNPC == &pNPCStats->pNPCData[57]) {
                    pText = pNPCTopics[512].pText; // Baby dragon text.
                } else if (pNPC->profession != NPC_PROFESSION_NONE) {
                    pText = pNPCStats->pProfessions[pNPC->profession].pBenefits;
                    if (pText.empty())
                        pText = pNPCStats->pProfessions[pNPC->profession].pJoinText;
                }

                Recti popup_window(38, 60, 276, 0);
                popup_window.h = assets->pFontArrus->CalcTextHeight(pText, popup_window.w, 0) + 2 * assets->pFontArrus->GetHeight() + 24;
                if (popup_window.h < 130)
                    popup_window.h = 130;
                popup_window.w = 400;
                GUIWindow::DrawMessageBox(popup_window, "");
                auto tex_name = fmt::format("NPC{:03}", pNPC->portraitId);
                render->DrawQuad2D(assets->getIcon(tex_name),
                                   {popup_window.x + 22, popup_window.y + 36});

                GUIWindow::DrawTitleText(assets->pFontArrus.get(), 0, 12, colorTable.PaleCanary, NameAndTitle(pNPC), 3, popup_window);
                popup_window.w -= 24;
                GUIWindow::DrawText(assets->pFontArrus.get(), {100, 36}, colorTable.White, BuildDialogueString(pText, 0, pNPC), popup_window);
            }
        }
    }
}

/**
 * @param point                         Mouse position in an open MM8 book.
 * @return                              Name MM8-Rel.exe 0x416C3B shows for the book button there, if that button has one.
 */
static std::optional<LstrId> mm8BookButtonName(Pointi point) {
    GUIWindow *book = pGUIWindow_CurrentMenu.get();
    const WindowType type = book->eWindowType;
    if (type != WINDOW_QUEST_BOOK && type != WINDOW_AUTONOTES_BOOK && type != WINDOW_MAPS_BOOK && type != WINDOW_JOURNAL_BOOK)
        return std::nullopt; // Lloyd's Beacon and Town Portal close through buttons of their own, which have no name.
    for (GUIButton *button : book->vButtons) {
        if (!button->Contains(point))
            continue;
        if (button->msg == UIMSG_Escape)
            return LSTR_EXIT_DIALOGUE;
        if (button->msg == UIMSG_OpenMapBook)
            return LSTR_MAPS;
        if (button->msg == UIMSG_OpenQuestBook)
            return LSTR_CURRENT_QUESTS;
        if (button->msg == UIMSG_OpenHistoryBook)
            return LSTR_HISTORY;
        if (button->msg == UIMSG_OpenAutonotes)
            return LSTR_AUTO_NOTES;
        const int first = std::to_underlying(BOOK_NOTES_POTION);
        if (type == WINDOW_AUTONOTES_BOOK && button->msg == UIMSG_ClickBooksBtn && button->msg_param >= first &&
            button->msg_param <= std::to_underlying(BOOK_NOTES_INSTRUCTORS))
            return static_cast<LstrId>(741 + button->msg_param - first); // MM8's global.txt names the six categories from 741.
    }
    return std::nullopt;
}

/**
 * Draws MM8's right-click popup for a book button, its name centered in a box at the top of the page.
 *
 * @param name                          The button's name.
 */
static void drawMM8BookButtonPopup(std::string_view name) {
    GUIFont *font = assets->pFontComic.get();
    const int margin = assets->pFontCreate->GetHeight();
    Recti popup(128, 40, 384, font->CalcTextHeight(name, 384, 24) + 2 * margin + 24); // MM8-Rel.exe 0x416CEA.
    GUIWindow::DrawMessageBox(popup, "");
    GUIWindow::DrawTitleText(font, 1, margin, colorTable.White, name, 3, Recti(popup.x + 12, popup.y + 12, popup.w - 24, popup.h - 12));
}

//----- (00416D62) --------------------------------------------------------
void UI_OnMouseRightClick(Pointi mousePos) {
    if (auto *record = dynamic_cast<GUIWindow_CharacterRecord *>(pGUIWindow_CurrentMenu.get()); record && record->isMM8Inspection()) {
        record->showInspectionHint(mousePos);
        return;
    }
    unsigned int pX = mousePos.x;
    unsigned int pY = mousePos.y;

    switch (current_screen_type) {
        case SCREEN_CASTING: {
            Inventory_ItemPopupAndAlchemy();
            break;
        }
        case SCREEN_CHEST: {
            if (engine->gameTitle() == GameTitle::MM8 && !mm8ChestItemArea.contains(mousePos))
                break;
            if (!pParty->activeCharacter().CanAct()) {
                Recti popup_window(0, 40, 384, 180);
                if ((signed int)pX <= 320)
                    popup_window.x = pX + 30;
                else
                    popup_window.x = pX - 414;
                GUIWindow::DrawMessageBox(popup_window, localization->format(
                    LSTR_S_IS_IN_NO_CONDITION_TO_S,
                    pParty->activeCharacter().name,
                    localization->str(LSTR_IDENTIFY_ITEMS)));
            } else {
                // this could be put into a chest function

                Chest &chest = vChests[pGUIWindow_CurrentChest->chestId()];
                const Pointi cell = mapToInventoryGrid(mousePos, chestTable[chest.chestTypeId].inventoryOffset);
                InventoryEntry entry = engine->gameTitle() == GameTitle::MM6
                                           ? mm6::chestPageEntry(chest, pGUIWindow_CurrentChest->page(), cell)
                                           : engine->gameTitle() == GameTitle::MM8
                                           ? mm8::chestPageEntry(chest, pGUIWindow_CurrentChest->page(), cell)
                                           : chest.inventory.entry(Pointi((pX - 42) / 32, (pY - 34) / 32));
                if (entry) {
                    if (engine->gameTitle() == GameTitle::MM6) {
                        const int slot = entry.index();
                        const ItemFlags before = entry->flags;
                        Item inspected = *entry;
                        GameUI_DrawItemInfo(&inspected);
                        if (inspected.flags != before)
                            mm6::commitChestItemInspection(pGUIWindow_CurrentChest->chestId(), slot, inspected);
                    } else {
                        GameUI_DrawItemInfo(entry.get());
                    }
                }
            }
            break;
        }

        case SCREEN_GAME: {
            if (GetCurrentMenuID() > MENU_MAIN) break;

            if (engine->gameTitle() == GameTitle::MM8 && mousePos.y >= mm8HudViewport.bottomLeft().y) {
                for (int slot = 0; slot < std::ssize(pParty->pCharacters); ++slot)
                    if (Recti(mm8HudPortraitPosition(slot), mm8HudPortraitHitSize).contains(mousePos))
                        GameUI_CharacterQuickRecord_Draw(Recti(38, 60, 400, 200), slot);
                break;
            }

            if ((signed int)pY > pViewport.y + pViewport.h - 1) {
                int characterIndex = pX / 118;
                if (characterIndex < 4) { // portaits zone
                    GameUI_CharacterQuickRecord_Draw(Recti(38, 60, 400, 200), characterIndex);
                }
            } else if ((int)pX > pViewport.x + pViewport.w - 1) {
                if (pY >= 130) {
                    if (pX >= 476 && pX <= 636 && pY >= 240 && pY <= 300) {  // buff_tooltip zone
                        drawBuffPopupWindow();
                    } else if ((int)pX < 485 || (int)pX > 548 ||
                               (int)pY < 156 || (int)pY > 229) {  // NPC zone
                        if (!((signed int)pX < 566 || (signed int)pX > 629 ||
                              (signed int)pY < 156 || (signed int)pY > 229)) {
                            GameUI_DrawNPCPopup(1);  // NPC 2
                        }
                    } else {
                        GameUI_DrawNPCPopup(0);  // NPC 1
                    }
                } else {  // minimap zone
                    Recti popupRect(130, 140, 256, 64);
                    GUIWindow::DrawMessageBox(popupRect, GameUI_GetMinimapHintText());
                }
            } else {  // game zone
                Recti popup_window(pX - 350, 40, 320, 320);
                if ((signed int)pX <= 320) popup_window.x = pX + 30;
                // if ( render->pRenderD3D )

                Pid pointedObject = engine->PickMouseForInfo().pid;
                /*else
                pointedObject = render->pActiveZBuffer[pX + pSRZBufferLineOffsets[pY]];*/
                if (pointedObject.type() == OBJECT_Actor) {
                    render->BeginScene2D();
                    auto [w, h] = MonsterPopup_Draw(pointedObject.id(), nullptr);
                    popup_window.w = w;
                    popup_window.h = h;
                    GUIWindow::DrawMessageBox(popup_window, "");
                    MonsterPopup_Draw(pointedObject.id(), &popup_window);
                }
                if (pointedObject.type() == OBJECT_Sprite) {
                    if (!(pObjectTable->pObjects[pSpriteObjects[pointedObject.id()].uObjectDescID].uFlags & OBJECT_DESC_UNPICKABLE)) {
                        GameUI_DrawItemInfo(&pSpriteObjects[pointedObject.id()].containing_item);
                    }
                }
            }
            break;
        }
        case SCREEN_BOOKS: {
            if (engine->gameTitle() == GameTitle::MM8) {
                if (std::optional<LstrId> name = mm8BookButtonName(mousePos)) {
                    drawMM8BookButtonPopup(localization->str(*name));
                    break;
                }
            }
            if (pGUIWindow_CurrentMenu->eWindowType != WINDOW_MAPS_BOOK || !pViewport.contains(mousePos)) {
                break;
            }

            auto hint = GetMapBookHintText(mousePos.x, mousePos.y);
            if (!hint.empty()) {
                Recti popupRect(pX + 5, pY + 5, assets->pFontArrus->GetLineWidth(hint) + 32, 64);
                GUIWindow::DrawMessageBox(popupRect, hint);
            }
            break;
        }
        case SCREEN_CHARACTERS:
        case SCREEN_SHOP_INVENTORY:
        case SCREEN_CHEST_INVENTORY: {
            if ((signed int)pX > 467 && current_screen_type != SCREEN_SHOP_INVENTORY)
                Inventory_ItemPopupAndAlchemy();
            else if ((signed int)pY >= 345)
                break;
            else if (current_character_screen_window ==
                     WINDOW_CHARACTER_STATS)  // 2DEvent -
                                                    // CharacerScreenStats
                CharacterUI_StatsTab_ShowHint();
            else if (current_character_screen_window ==
                     WINDOW_CHARACTER_SKILLS)  // 2DEvent -
                                                     // CharacerScreenSkills
                CharacterUI_SkillsTab_ShowHint();
            else if (
                current_character_screen_window ==
                WINDOW_CHARACTER_INVENTORY)  // 2DEvent -
                                                   // CharacerScreenInventory
                Inventory_ItemPopupAndAlchemy();
            break;
        }
        case SCREEN_SPELL_BOOK: {
            if (dword_507B00_spell_info_to_draw_in_popup == SPELL_NONE)
                break;
            if (engine->gameTitle() == GameTitle::MM6) {
                drawMM6SpellPopup(dword_507B00_spell_info_to_draw_in_popup);
                dword_507B00_spell_info_to_draw_in_popup = SPELL_NONE;
            } else {
                DrawSpellDescriptionPopup(dword_507B00_spell_info_to_draw_in_popup);
            }
            break;
        }
        case SCREEN_HOUSE: {
            if (engine->gameTitle() == GameTitle::MM6) {
                if (GUIWindow_MM6House *house = mm6HouseWindow())
                    house->showItemInfo();
                break;
            }
            if ((signed int)pY < houseDialogueWindowHeight() && (signed int)pX < 469)
                ShowPopupShopItem();
            if ((signed int)pX >= 469)
                ShowPopupShopSkills();
            break;
        }
        case SCREEN_PARTY_CREATION: {
            if (engine->gameTitle() == GameTitle::MM8) {
                if (auto *creation = dynamic_cast<GUIWindow_MM8PartyCreation *>(pGUIWindow_CurrentMenu.get()))
                    creation->showHint(mousePos);
                break;
            }
            std::string sHint;
            std::string pStr;
            for (GUIButton *pButton : pGUIWindow_CurrentMenu->vButtons) {
                if (pButton->uButtonType == BUTTON_TYPE_NORMAL && pButton->Contains(pX, pY)) {
                    switch (pButton->msg) {
                        case UIMSG_0:  // stats info
                            sHint = localization->attributeDescription(static_cast<Attribute>(pButton->msg_param % 7));
                            pStr = localization->attributeName(static_cast<Attribute>(pButton->msg_param % 7));
                            break;
                        case UIMSG_PlayerCreationClickPlus:  // Plus button info
                            pStr = localization->str(LSTR_ADD);
                            sHint = localization->str(LSTR_ADDS_A_POINT_FROM_THE_HIGHLIGHTED_SKILL);
                            break;
                        case UIMSG_PlayerCreationClickMinus:  // Minus button
                                                              // info
                            pStr = localization->str(LSTR_SUBTRACT);
                            sHint = localization->str(LSTR_SUBTRACTS_A_POINT_FROM_THE_HIGHLIGHTED);
                            break;
                        case UIMSG_PlayerCreationSelectActiveSkill:  // Available
                                                                     // skill
                                                                     // button
                                                                     // info
                            if (pParty->pCharacters[uPlayerCreationUI_SelectedCharacter].GetSkillIdxByOrder(pButton->msg_param + 4) == SKILL_INVALID)
                                break;
                            pStr = localization->skillName(
                                pParty->pCharacters
                                        [uPlayerCreationUI_SelectedCharacter]
                                    .GetSkillIdxByOrder(pButton->msg_param +
                                                        4));
                            sHint = localization->skillDescription(
                                pParty->pCharacters
                                        [uPlayerCreationUI_SelectedCharacter]
                                    .GetSkillIdxByOrder(pButton->msg_param +
                                                        4));
                            break;
                        case UIMSG_PlayerCreationSelectClass:  // Available
                                                               // Class Info
                            sHint = localization->classDescription(static_cast<Class>(pButton->msg_param));
                            pStr = localization->expand(localization->className(static_cast<Class>(pButton->msg_param)));
                            break;
                        case UIMSG_PlayerCreationClickOK:  // OK Info
                            sHint = localization->str(
                                LSTR_CLICK_HERE_TO_ACCEPT_THIS_PARTY_AND);
                            pStr = localization->str(LSTR_OK_BUTTON);
                            break;
                        case UIMSG_PlayerCreationClickReset:  // Clear info
                            sHint = localization->str(
                                LSTR_CLEARS_ALL_PARTY_STATS_AND_SKILLS);
                            pStr = localization->str(LSTR_CLEAR_BUTTON);
                            break;
                        case UIMSG_PlayerCreation_SelectAttribute:  // Character
                                                                    // info
                            pStr = pParty->pCharacters[pButton->msg_param].name;
                            sHint = localization->classDescription(
                                pParty->pCharacters[pButton->msg_param].classType);
                            break;
                        default:
                            break;
                    }
                    if (pButton->msg > UIMSG_44 &&
                        pButton->msg <=
                            UIMSG_PlayerCreationRemoveDownSkill) {  // Sellected
                                                                    // skills info
                        pY = 0;
                        if (pParty->pCharacters[pButton->msg_param].GetSkillIdxByOrder(pButton->msg - UIMSG_48) != SKILL_INVALID) {
                            sHint = CharacterUI_GetSkillDescText(
                                pParty->pCharacters[pButton->msg_param],
                                pParty->pCharacters[pButton->msg_param]
                                    .GetSkillIdxByOrder(pButton->msg -
                                                        UIMSG_48));

                            pStr = localization->skillName(
                                pParty->pCharacters[pButton->msg_param]
                                    .GetSkillIdxByOrder(pButton->msg -
                                                        UIMSG_48));
                        }
                    }
                }
            }
            if (!sHint.empty()) {
                Recti popup_window(128, 40, 384, 256);
                popup_window.h =
                    assets->pFontSmallnum->CalcTextHeight(
                        sHint, popup_window.w, 24) +
                    2 * assets->pFontLucida->GetHeight() + 24;
                GUIWindow::DrawMessageBox(popup_window, "");
                popup_window.x += 12;
                popup_window.w -= 24;
                popup_window.y += 12;
                popup_window.h -= 12;

                std::string str = fmt::format("{::}{}\f00000\n", colorTable.PaleCanary.tag(), pStr);
                GUIWindow::DrawTitleText(assets->pFontCreate.get(), 0, 0, colorTable.White, str, 3, popup_window);
                GUIWindow::DrawText(assets->pFontSmallnum.get(), {1, assets->pFontLucida->GetHeight()}, colorTable.White, sHint, popup_window);
            }
            break;
        }
        default:
            break;
    }
}

//----- (00416196) --------------------------------------------------------
/**
 * Blows up a potion mix in the active character's hands. The clicked item and the item in hand are lost.
 *
 * @param entry                         Item the character clicked with the other in hand.
 * @param level                         Explosion level, 1 to 4.
 */
static void explodePotionMix(InventoryEntry entry, int level) {
    if (engine->gameTitle() == GameTitle::MM8) {
        // Validate both owned inputs before the first take, damage, random draw or equipment consequence.
        (void) captureMM8ItemFields(*entry, mm8::liveItemDefinition(entry->itemId));
        (void) captureMM8ItemFields(pParty->pPickedItem, mm8::liveItemDefinition(pParty->pPickedItem.itemId));
    }
    Character &character = pParty->activeCharacter();
    character.inventory.take(entry);

    if (level == 1) {
        character.receiveDamage(grng->random(11) + 10, DAMAGE_FIRE);
    } else if (level == 2) {
        character.receiveDamage(grng->random(71) + 30, DAMAGE_FIRE);
        character.ItemsPotionDmgBreak(1);  // break 1
    } else if (level == 3) {
        character.receiveDamage(grng->random(201) + 50, DAMAGE_FIRE);
        character.ItemsPotionDmgBreak(5);  // break 5
    } else if (level >= 4) {
        character.SetCondition(CONDITION_ERADICATED, 0);
        if (engine->gameTitle() == GameTitle::MM6) { // MM6.exe 0x410E9C.
            character.health = 0;
            character.mana = 0;
        }
        character.ItemsPotionDmgBreak(0);  // break everything
    }

    pAudioPlayer->playUISound(SOUND_fireBall);
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 0, 0);

    Vec3f pos = pParty->pos + Vec3f(0, 0, pParty->eyeLevel) + Vec3f::fromPolar(64, pParty->_viewYaw, pParty->_viewPitch);
    SpriteObject::dropItemAt(SPRITE_SPELL_FIRE_FIREBALL_IMPACT, pos, 0);
    if (character.CanAct()) {
        character.playReaction(SPEECH_POTION_EXPLODE);
    }
    engine->_statusBar->setEvent(LSTR_OOOPS);
    pParty->takeHoldingItem();
    rightClickItemActionPerformed = true;
}

static Item makeMM6MixedPotion(ItemId id, const std::optional<mm6::ItemRecord28> &source = std::nullopt) {
    // MM6.exe 0x410FC7 clears bytes 0..24, retaining the source's three tail bytes, before writing the product.
    mm6::ItemRecord28 raw = source.value_or(mm6::ItemRecord28());
    std::fill(raw.begin(), raw.begin() + 25, 0);
    raw.setWord(0, std::to_underlying(id));
    if (!pItemTable->items[id].identifyAndRepairDifficulty)
        raw.setWord(20, std::to_underlying(ITEM_IDENTIFIED));
    const auto item = mm6::stagePlainItem(raw, *pItemTable, GameTitle::MM6);
    assert(item);
    return item->item;
}

/**
 * @offset 0x410A40
 *
 * Mixes the MM6 herb or bottle in hand into the clicked backpack item, as the useitems.txt table says.
 *
 * @param entry                         Item the active character clicked with the herb or bottle in hand.
 */
static void mixMM6Potions(InventoryEntry entry) {
    const mm6::PotionMix mix = mm6::mixPotions(pParty->pPickedItem.itemId, entry->itemId, pItemTable->mm6PotionCombinations);
    if (entry->itemId >= static_cast<ItemId>(189) && entry->itemId <= static_cast<ItemId>(196)) {
        entry->itemId = static_cast<ItemId>(163); // MM6.exe turns a clicked bottle variant into the plain empty bottle.
        if (entry->mm6RawRecord)
            entry->mm6RawRecord->setWord(0, 163);
    }

    if (mix.kind == mm6::PotionMix::Kind::ShowInfo) {
        GameUI_DrawItemInfo(entry.get());
        return;
    }
    if (mix.kind == mm6::PotionMix::Kind::Explosion) {
        explodePotionMix(entry, mix.explosionLevel);
        return;
    }

    Character &character = pParty->activeCharacter();
    if (mix.emptyBottle) {
        Item bottle = makeMM6MixedPotion(static_cast<ItemId>(163));
        bottle.flags = ITEM_IDENTIFIED;
        bottle.mm6RawRecord->setWord(20, std::to_underlying(ITEM_IDENTIFIED));
        character.inventory.tryAdd(bottle); // A full backpack loses the bottle.
    }
    *entry = makeMM6MixedPotion(mix.product, entry->mm6RawRecord);
    MM6AutonoteState(pParty->_autonoteBits).set(205, std::to_underlying(mix.product) - 110);
    character.playReaction(SPEECH_POTION_SUCCESS);
    pParty->takeHoldingItem();
    rightClickItemActionPerformed = true;
}

/** Keeps the existing inventory owner/footprint while applying an audited MM8 NUMBER-only alchemy write. */
static Item stageMM8AlchemyTransform(InventoryConstEntry entry, ItemId product) {
    const auto context = mm8::liveInventoryContext();
    if (entry.zone() != INVENTORY_ZONE_GRID || entry.geometry().size() != context.definition(product).footprint)
        throw Exception("MM8 alchemy cannot replace an item with a different inventory footprint");
    Item staged = *entry;
    mm8::replaceItemIdPreservingUnion(&staged, product);
    return staged;
}

void Inventory_ItemPopupAndAlchemy() {
    if (rightClickItemActionPerformed) {
        // Forbid doing anything until right click has beed released
        return;
    }

    InventoryEntry entry;

    static const std::array<int, 6> ringsX = {0x1EA, 0x21A, 0x248, 0x1EA, 0x21A, 0x248};
    static const std::array<int, 6> ringsY = {0x0CA, 0x0CA, 0x0CA, 0x0FA, 0x0FA, 0x0FA};

    Pointi mousePos = mouse->position();
    int pX = mousePos.x;
    int pY = mousePos.y;

    Pointi gridPos = mapToInventoryGrid(mousePos, characterInventoryGridOrigin(engine->gameTitle()));

    if (!characterInventoryGridRect(engine->gameTitle()).contains(mousePos)) { // Items on the paperdoll.
        static const int glovex = 586;
        static const int glovey = 88;

        static const int amuletx = 493;
        static const int amulety = 91;

        static const int slotSize = 32;

        if (!ringscreenactive()) { // rings not displayed
            int item_pid = engine->gameTitle() == GameTitle::MM8 ? mm8PaperdollItemAt({pX, pY}) : equipmentHitMap.query({pX, pY}, -1);
            entry = pParty->activeCharacter().inventory.entry(item_pid);
        } else {  // rings displayed
            ItemSlot pos = ITEM_SLOT_INVALID;

            if (mouse->position().x < 490 || mouse->position().x > 618) {
                return;
            }

            if (mouse->position().y < 88 || mouse->position().y > 282) {
                return;
            }

            if (mouse->position().x >= amuletx && mouse->position().x <= (amuletx + slotSize) &&
                mouse->position().y >= amulety && mouse->position().y <= (amulety + 2 * slotSize)) {
                pos = ITEM_SLOT_AMULET;
            }

            if (mouse->position().x >= glovex && mouse->position().x <= (glovex + slotSize) &&
                mouse->position().y >= glovey && mouse->position().y <= (glovey + 2 * slotSize)) {
                pos = ITEM_SLOT_GAUNTLETS;
            }

            for (int i = 0; i < 6; ++i) {
                if (mouse->position().x >= ringsX[i] && mouse->position().x <= (ringsX[i] + slotSize) &&
                    mouse->position().y >= ringsY[i] && mouse->position().y <= (ringsY[i] + slotSize)) {
                    pos = ringSlot(i);
                }
            }

            if (pos != ITEM_SLOT_INVALID) {
                entry = pParty->activeCharacter().inventory.entry(pos);
            }
        }
    } else {
        entry = pParty->activeCharacter().inventory.entry(gridPos);
    }

    if (!entry) {  // no item
        return;
    }

    // check character condition
    if (!pParty->activeCharacter().CanAct()) {
        std::string hint_reference = localization->format(LSTR_S_IS_IN_NO_CONDITION_TO_S, pParty->activeCharacter().name, localization->str(LSTR_IDENTIFY_ITEMS));

        Recti frameRect(0, 40, 384, 180);
        if (pX <= 320) {
            frameRect.x = pX + 30;
        } else {
            frameRect.x = pX - 414;
        }
        GUIWindow::DrawMessageBox(frameRect, hint_reference);
        return;
    }

    if (engine->gameTitle() == GameTitle::MM6 &&
        mm6::classifyConsumable(pParty->pPickedItem.itemId, pParty->pPickedItem.type()) != mm6::ConsumableKind::Other) {
        mixMM6Potions(entry);
        return;
    }

    if (engine->gameTitle() == GameTitle::MM6 &&
        mm6::shouldBlockItemOnItemUse(pParty->pPickedItem.itemId, pParty->pPickedItem.type())) {
        // MM6 ingredients and scroll IDs overlap MM7's raw potion ranges.
        // Keep both items unchanged until the title-specific effects are known.
        engine->_statusBar->setEvent(LSTR_S_CAN_NOT_BE_USED_THAT_WAY, pParty->pPickedItem.GetDisplayName());
        pAudioPlayer->playUISound(SOUND_error);
        rightClickItemActionPerformed = true;
        return;
    }

    CombinedSkillValue alchemySkill = pParty->activeCharacter().getActualSkillValue(SKILL_ALCHEMY);

    if (pParty->pPickedItem.itemId == ITEM_POTION_BOTTLE) {
        GameUI_DrawItemInfo(entry.get());
        return;
    }

    if (isPotion(pParty->pPickedItem.itemId) && isPotion(entry->itemId)) { // potion mixing
        ItemId potionSrc1 = entry->itemId;
        ItemId potionSrc2 = pParty->pPickedItem.itemId;

        ItemId potionID;
        if (pParty->pPickedItem.itemId == ITEM_POTION_CATALYST || entry->itemId == ITEM_POTION_CATALYST) {
            potionID = ITEM_POTION_CATALYST;
        } else {
            potionID = pItemTable->potionCombination[potionSrc2][potionSrc1];
        }

        if (potionID == ITEM_NULL) {
            // Combining same potions
            GameUI_DrawItemInfo(entry.get());
            return;
        }

        int damage_level = 0;
        if (!isPotion(potionID)) {
            // In this case potionID represent damage level
            damage_level = std::to_underlying(potionID);
        } else {
            // potionID >= ITEM_POTION_CURE_WOUNDS && potionID <= ITEM_POTION_CURE_WEAKNESS does not require skill
            if (potionID >= ITEM_POTION_CURE_DISEASE &&
                    potionID <= ITEM_POTION_AWAKEN &&
                    alchemySkill.mastery() == MASTERY_NONE) {
                damage_level = 1;
            }
            if (potionID >= ITEM_POTION_HASTE &&
                    potionID <= ITEM_POTION_CURE_INSANITY &&
                    alchemySkill.mastery() <= MASTERY_NOVICE) {
                damage_level = 2;
            }
            if (potionID >= ITEM_POTION_MIGHT_BOOST &&
                    potionID <= ITEM_POTION_BODY_RESISTANCE &&
                    alchemySkill.mastery() <= MASTERY_EXPERT) {
                damage_level = 3;
            }
            if (potionID >= ITEM_POTION_STONE_TO_FLESH &&
                    alchemySkill.mastery() <= MASTERY_MASTER) {
                damage_level = 4;
            }
        }

        if (damage_level > 0) {
            explodePotionMix(entry, damage_level);
            return;
        } else {  // if ( damage_level == 0 )
            if (engine->gameTitle() == GameTitle::MM8) {
                const ItemId product = entry->itemId == ITEM_POTION_CATALYST ? pParty->pPickedItem.itemId :
                    pParty->pPickedItem.itemId == ITEM_POTION_CATALYST ? entry->itemId : potionID;
                Item mixed = stageMM8AlchemyTransform(entry, product);
                if (entry->itemId == ITEM_POTION_CATALYST && pParty->pPickedItem.itemId == ITEM_POTION_CATALYST) {
                    mixed.potionPower = std::max(entry->potionPower, pParty->pPickedItem.potionPower);
                } else if (entry->itemId == ITEM_POTION_CATALYST) {
                    // Native NUMBER-only replacement retains the clicked catalyst's power.
                } else if (pParty->pPickedItem.itemId == ITEM_POTION_CATALYST) {
                    mixed.potionPower = pParty->pPickedItem.potionPower;
                } else {
                    const uint32_t sum = static_cast<uint32_t>(pParty->pPickedItem.potionPower) + static_cast<uint32_t>(entry->potionPower);
                    mixed.potionPower = std::bit_cast<int32_t>(sum) / 2; // Native dword wrap, then signed division.
                }
                (void) captureMM8ItemFields(mixed, mm8::liveItemDefinition(mixed.itemId));
                (void) captureMM8ItemFields(pParty->pPickedItem, mm8::liveItemDefinition(potionSrc2));
                if (!pItemTable->items[mixed.itemId].identifyAndRepairDifficulty)
                    mixed.flags |= ITEM_IDENTIFIED;
                Character &character = pParty->activeCharacter();
                CharacterInventory inventory = character.inventory;
                *inventory.entry(entry.index()) = std::move(mixed);
                // MM8-Rel.exe0x4160A7/0x416149: retain the destination seed; a full pack loses the bottle.
                (void) mm8::addItemById(&inventory, ITEM_POTION_BOTTLE, std::to_underlying(ITEM_IDENTIFIED));
                character.inventory = std::move(inventory);
                pParty->takeHoldingItem();
                if (potionSrc1 != ITEM_POTION_CATALYST && potionSrc2 != ITEM_POTION_CATALYST &&
                    pItemTable->potionNotes[potionSrc1][potionSrc2] != 0)
                    character.giveAutonote(pItemTable->potionNotes[potionSrc1][potionSrc2]);
                character.playReaction(SPEECH_POTION_SUCCESS);
                rightClickItemActionPerformed = true;
                return;
            } else {
                if (entry->itemId == ITEM_POTION_CATALYST && pParty->pPickedItem.itemId == ITEM_POTION_CATALYST) {
                    // Both potions are catalyst: power is maximum of two
                    entry->potionPower = std::max(entry->potionPower, pParty->pPickedItem.potionPower);
                } else if (entry->itemId == ITEM_POTION_CATALYST || pParty->pPickedItem.itemId == ITEM_POTION_CATALYST) {
                    // One of the potion is catalyst: power of potion is replaced by power of catalyst
                    if (entry->itemId == ITEM_POTION_CATALYST) {
                        entry->itemId = pParty->pPickedItem.itemId;
                    } else {
                        entry->potionPower = pParty->pPickedItem.potionPower;
                    }
                } else {
                    entry->itemId = potionID;
                    entry->potionPower = (pParty->pPickedItem.potionPower + entry->potionPower) / 2;
                    // Can be zero even for valid potion combination when resulting potion is of lower grade than it's components
                    // Example: "Cure Paralysis(white) + Cure Wounds(red) = Cure Wounds(red)"
                    if (pItemTable->potionNotes[potionSrc1][potionSrc2] != 0) {
                        pParty->activeCharacter().giveAutonote(pItemTable->potionNotes[potionSrc1][potionSrc2]);
                    }
                }
            }
            if (!(pItemTable->items[entry->itemId].identifyAndRepairDifficulty)) {
                entry->flags |= ITEM_IDENTIFIED;
            }
            pParty->activeCharacter().playReaction(SPEECH_POTION_SUCCESS);
            pParty->takeHoldingItem();
            rightClickItemActionPerformed = true;
            InventoryEntry bottle = pParty->activeCharacter().inventory.tryAdd(Item(ITEM_POTION_BOTTLE));
            if (bottle) {
                bottle->flags = ITEM_IDENTIFIED;
            } else {
                // Can't fit bottle in inventory - place it in hand
                Item bottle;
                bottle.itemId = ITEM_POTION_BOTTLE;
                bottle.flags = ITEM_IDENTIFIED;
                pParty->setHoldingItem(bottle);
            }
            return;
        }
    }

    if (pParty->pPickedItem.itemId == ITEM_POTION_RECHARGE_ITEM) {
        if (engine->gameTitle() == GameTitle::MM8 && entry->isWand()) {
            // MM8-Rel.exe41684A..416890: proper wands are always rewritten, even full or broken ones.
            // Preserve the native operation order and low-byte MAX publication; the shared MM7 no-loss rule differs.
            const auto context = mm8::liveInventoryContext();
            (void) captureMM8WorldItem(*entry, context);
            (void) captureMM8WorldItem(pParty->pPickedItem, context);
            const double loss = std::max(0.0, (70.0 - pParty->pPickedItem.potionPower) * 0.01);
            const double lostCharges = entry->maxCharges * loss;
            const int64_t remaining = static_cast<int64_t>(entry->maxCharges - lostCharges);
            const int charges = static_cast<uint8_t>(remaining);
            Item staged = *entry;
            staged.maxCharges = staged.numCharges = charges;
            (void) captureMM8WorldItem(staged, mm8::liveInventoryContext());
            Item consumed = pParty->pPickedItem;
            consumed.Reset();
            *entry = std::move(staged);
            pParty->takeHoldingItem();
            rightClickItemActionPerformed = true;
            return;
        }
        if (entry->isWand()) { // can recharge only wands
            int maxChargesDecreasePercent = 70 - pParty->pPickedItem.potionPower;
            if (maxChargesDecreasePercent < 0) {
                maxChargesDecreasePercent = 0;
            }

            float invMaxChargesDecrease = (100 - maxChargesDecreasePercent) * 0.01;
            int newCharges = entry->maxCharges * invMaxChargesDecrease;

            // Disallow if wand will lose charges
            if (newCharges <= entry->numCharges) {
                engine->_statusBar->setEvent(LSTR_WAND_ALREADY_CHARGED);
                pAudioPlayer->playUISound(SOUND_spellfail0201);
            } else {
                entry->maxCharges = entry->numCharges = newCharges;
                // Effect and sound was not present previously
                entry->flags |= ITEM_AURA_EFFECT_GREEN;
                ItemEnchantmentTimer = Duration::fromRealtimeSeconds(2);
                pAudioPlayer->playSpellSound(SPELL_WATER_RECHARGE_ITEM, false, SOUND_MODE_UI);
            }

            pParty->takeHoldingItem();
            rightClickItemActionPerformed = true;
            return;
        }
        GameUI_DrawItemInfo(entry.get());
        return;
    }

    if (pParty->pPickedItem.itemId == ITEM_POTION_HARDEN_ITEM) {
        if (engine->gameTitle() == GameTitle::MM8) {
            const auto context = mm8::liveInventoryContext();
            (void) captureMM8WorldItem(*entry, context);
            (void) captureMM8WorldItem(pParty->pPickedItem, context);
            const auto type = std::to_underlying(entry->type());
            const int cutoff = engine->config->gameplay.FixMM8HardenArtifacts.value() ? 600 : 500;
            const bool eligible = !entry->IsBroken() && type >= 0 && type <= 12 && std::to_underlying(entry->itemId) < cutoff;
            Item consumed = pParty->pPickedItem;
            consumed.Reset();
            if (eligible) {
                Item staged = *entry;
                staged.flags |= ITEM_AURA_EFFECT_RED | ITEM_HARDENED;
                (void) captureMM8WorldItem(staged, mm8::liveInventoryContext());
                *entry = std::move(staged);
                pAudioPlayer->playSpellSound(SPELL_WATER_ENCHANT_ITEM, false, SOUND_MODE_UI);
                ItemEnchantmentTimer = Duration::fromRealtimeSeconds(2);
                pParty->takeHoldingItem();
            } else {
                pAudioPlayer->playUISound(SOUND_error);
                if (!engine->config->gameplay.FixMM8WastedItemPotions.value())
                    pParty->takeHoldingItem(); // Native416812..416836 refusals join41664B's held reset.
            }
            rightClickItemActionPerformed = true;
            return;
        }
        if (entry->IsBroken() || isArtifact(entry->itemId) || arcomage::isChampionshipRing(engine->gameTitle(), entry->itemId)) {
            // Sound error and stop right click item actions until button is released
            pAudioPlayer->playUISound(SOUND_error);
            rightClickItemActionPerformed = true;
            return;
        }
        if (entry->isWeapon() || entry->isPassiveEquipment() || entry->isWand()) {
            entry->flags |= ITEM_AURA_EFFECT_RED | ITEM_HARDENED;

            // Sound was missing previously
            pAudioPlayer->playSpellSound(SPELL_WATER_ENCHANT_ITEM, false, SOUND_MODE_UI);

            ItemEnchantmentTimer = Duration::fromRealtimeSeconds(2);
            pParty->takeHoldingItem();
            rightClickItemActionPerformed = true;
            return;
        }
        GameUI_DrawItemInfo(entry.get());
        return;
    }

    if (isEnchantingPotion(pParty->pPickedItem.itemId)) {
        if (engine->gameTitle() == GameTitle::MM8) {
            // Native 0x4167A1 cleans expiry before eligibility; 64/65 are ordinary MM8 crossbows.
            (void) captureMM8ItemFields(pParty->pPickedItem, mm8::liveItemDefinition(pParty->pPickedItem.itemId));
            (void) captureMM8ItemFields(*entry, mm8::liveItemDefinition(entry->itemId));
            Item changed = *entry;
            changed.UpdateTempBonus(pParty->GetPlayingTime());
            const bool eligible = changed.isWeapon() && std::to_underlying(changed.itemId) < 500 && !changed.IsBroken() &&
                !changed.standardEnchantment && changed.specialEnchantment == ITEM_ENCHANTMENT_NULL;
            if (eligible) {
                changed.specialEnchantment = potionEnchantment(pParty->pPickedItem.itemId);
                changed.enchantmentExpirationTime = pParty->GetPlayingTime() + Duration::fromMinutes(30 * pParty->pPickedItem.potionPower);
                changed.flags |= ITEM_TEMP_BONUS | ITEM_AURA_EFFECT_RED;
                (void) captureMM8ItemFields(changed, mm8::liveItemDefinition(changed.itemId));
                pAudioPlayer->playSpellSound(SPELL_WATER_ENCHANT_ITEM, false, SOUND_MODE_UI);
                ItemEnchantmentTimer = Duration::fromRealtimeSeconds(2);
            }
            *entry = std::move(changed);
            // GrayFace P7 redirects the improper-target exits past native cursor clear 0x41664B.
            if (eligible || !engine->config->gameplay.FixMM8WastedItemPotions.value())
                pParty->takeHoldingItem();
            else
                pAudioPlayer->playUISound(SOUND_error);
            rightClickItemActionPerformed = true;
            return;
        }
        if (entry->IsBroken() || isArtifact(entry->itemId) || arcomage::isChampionshipRing(engine->gameTitle(), entry->itemId) ||
            entry->isPassiveEquipment() || entry->isWand() || isAncientWeapon(entry->itemId)) {
            // Sound error and stop right click item actions until button is released
            pAudioPlayer->playUISound(SOUND_error);
            rightClickItemActionPerformed = true;
            return;
        }
        if (entry->isWeapon()) {
            if (entry->specialEnchantment != ITEM_ENCHANTMENT_NULL || entry->standardEnchantment) {
                // Sound error and stop right click item actions until button is released
                pAudioPlayer->playUISound(SOUND_error);
                rightClickItemActionPerformed = true;
                return;
            }

            Duration effectTime = Duration::fromMinutes(30 * pParty->pPickedItem.potionPower);
            entry->UpdateTempBonus(pParty->GetPlayingTime());
            entry->specialEnchantment = potionEnchantment(pParty->pPickedItem.itemId);
            entry->enchantmentExpirationTime = pParty->GetPlayingTime() + effectTime;
            // Sound was missing previously
            entry->flags |= ITEM_TEMP_BONUS | ITEM_AURA_EFFECT_RED;
            pAudioPlayer->playSpellSound(SPELL_WATER_ENCHANT_ITEM, false, SOUND_MODE_UI);

            ItemEnchantmentTimer = Duration::fromRealtimeSeconds(2);
            pParty->takeHoldingItem();
            rightClickItemActionPerformed = true;
            return;
        }
        GameUI_DrawItemInfo(entry.get());
        return;
    }

    if (isReagent(pParty->pPickedItem.itemId) && entry->itemId == ITEM_POTION_BOTTLE) {
        const int power = alchemySkill.level() + pParty->pPickedItem.GetReagentPower();
        ItemId product = entry->itemId;
        switch (pParty->pPickedItem.itemId) {
            case ITEM_REAGENT_WIDOWSWEEP_BERRIES:
            case ITEM_REAGENT_CRUSHED_ROSE_PETALS:
            case ITEM_REAGENT_VIAL_OF_TROLL_BLOOD:
            case ITEM_REAGENT_RUBY:
            case ITEM_REAGENT_DRAGONS_EYE:
                product = ITEM_POTION_CURE_WOUNDS;
                break;

            case ITEM_REAGENT_PHIRNA_ROOT:
            case ITEM_REAGENT_METEORITE_FRAGMENT:
            case ITEM_REAGENT_HARPY_FEATHER:
            case ITEM_REAGENT_MOONSTONE:
            case ITEM_REAGENT_ELVISH_TOADSTOOL:
                product = ITEM_POTION_MAGIC;
                break;

            case ITEM_REAGENT_POPPYSNAPS:
            case ITEM_REAGENT_FAE_DUST:
            case ITEM_REAGENT_SULFUR:
            case ITEM_REAGENT_GARNET:
            case ITEM_REAGENT_VIAL_OF_DEVIL_ICHOR:
                product = ITEM_POTION_CURE_WEAKNESS;
                break;

            case ITEM_REAGENT_MUSHROOM:
            case ITEM_REAGENT_OBSIDIAN:
            case ITEM_REAGENT_VIAL_OF_OOZE_ENDOPLASM:
            case ITEM_REAGENT_MERCURY:
            case ITEM_REAGENT_PHILOSOPHERS_STONE:
                product = ITEM_POTION_CATALYST;
                break;
            default:
                break;
        }

        if (engine->gameTitle() == GameTitle::MM8) {
            Item brewed = stageMM8AlchemyTransform(entry, product);
            brewed.potionPower = power;
            (void) captureMM8ItemFields(brewed, mm8::liveItemDefinition(product));
            (void) captureMM8ItemFields(pParty->pPickedItem, mm8::liveItemDefinition(pParty->pPickedItem.itemId));
            *entry = std::move(brewed);
        } else {
            entry->itemId = product;
            entry->potionPower = power;
        }

        pParty->activeCharacter().playReaction(SPEECH_POTION_SUCCESS);
        pParty->takeHoldingItem();
        rightClickItemActionPerformed = true;
        return;
    }

    GameUI_DrawItemInfo(entry.get());
}

//----- (0045828B) --------------------------------------------------------
Color GetSpellColor(SpellId spellId) {
    if (spellId == SPELL_NONE)
        return colorTable.White;

    switch (magicSchoolForSpell(spellId)) {
    case MAGIC_SCHOOL_FIRE: return colorTable.DarkOrange;
    case MAGIC_SCHOOL_AIR: return colorTable.Anakiwa;
    case MAGIC_SCHOOL_WATER: return colorTable.AzureRadiance;
    case MAGIC_SCHOOL_EARTH: return colorTable.Gray;
    case MAGIC_SCHOOL_SPIRIT: return colorTable.Mercury;
    case MAGIC_SCHOOL_MIND: return colorTable.PurplePink;
    case MAGIC_SCHOOL_BODY: return colorTable.FlushOrange;
    case MAGIC_SCHOOL_LIGHT: return colorTable.PaleCanary;
    case MAGIC_SCHOOL_DARK: return colorTable.MoonRaker;
    default:
        assert(false);
        return colorTable.White;
    }
}

//----- (004B46F8) --------------------------------------------------------
uint64_t GetExperienceRequiredForLevel(int level) {
    int effectiveLevel = 0;
    for (int i = 0; i < level; ++i)
        effectiveLevel += i + 1;
    return 1000ULL * effectiveLevel;
}
