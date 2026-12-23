#include <array>
#include <cstdint>
#include <string>
#include <utility>

#include "Application/GameConfig.h"

#include "Engine/AssetsManager.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Localization.h"
#include "Engine/Party.h"
#include "Engine/Timer.h"
#include "Engine/Engine.h"
#include "Engine/Evt/MM6ReputationEvent.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Objects/NPC.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIFont.h"
#include "GUI/UI/MM6CharacterScreen.h"
#include "GUI/UI/UIQuickReference.h"

#include "Media/Audio/AudioPlayer.h"

#include "Utility/AcceptanceRed.h"

GraphicsImage *ui_game_quickref_background = nullptr;

GUIWindow_QuickReference::GUIWindow_QuickReference() : GUIWindow(WINDOW_QUICK_REFERENCE, {0, 0}, render->GetRenderDimensions()) {
    // 004304E7 Game_EventLoop --- part
    gameTimer->setPaused(true);
    current_screen_type = SCREEN_QUICK_REFERENCE;

    // paperdoll_dbrds[2] = assets->GetImage_16BitAlpha(L"BUTTEXI1");

    if (!ui_game_quickref_background)
        ui_game_quickref_background = assets->getIcon("quikref");

    if (engine->gameTitle() == GameTitle::MM6) {
        pBtn_ExitCancel = CreateButton({391, 316}, {74, 32}, BUTTON_TYPE_NORMAL, 0, UIMSG_Escape, 0, // CreateButton adds a pixel, MM6's is 75x33.
                                       INPUT_ACTION_INVALID, localization->str(LSTR_EXIT_DIALOGUE), mm6CharacterScreenExitTextures());
    } else if (engine->gameTitle() == GameTitle::MM8) {
        GraphicsImage *exit = assets->getLocalizedIcon("but24u");
        pBtn_ExitCancel = CreateButton("QuickReference_Exit", {520, 450}, {exit->width() - 1, exit->height() - 1}, BUTTON_TYPE_NORMAL, 0,
            UIMSG_Escape, 0, INPUT_ACTION_INVALID, localization->str(LSTR_EXIT_DIALOGUE), {exit});
        CreateCharacterButtons();
    } else {
        pBtn_ExitCancel = CreateButton({0x187u, 0x13Cu}, {0x4Bu, 0x21u}, BUTTON_TYPE_NORMAL, 0, UIMSG_Escape, 0,
                                       INPUT_ACTION_INVALID, localization->str(LSTR_EXIT_DIALOGUE), {ui_buttdesc2});
    }
}

/**
 * @param reputation                    MM6 party reputation with hirelings counted, positive is good.
 * @return                              Label MM6 shows for it.
 */
static LstrId mm6ReputationLabel(int reputation) {
    static constexpr std::array<std::pair<int, LstrId>, 10> labels = {{
        {1000, LSTR_SAINTLY}, {800, LSTR_ANGELIC}, {600, LSTR_GLORIOUS}, {400, LSTR_HONORABLE}, {200, LSTR_RESPECTABLE},
        {0, LSTR_AVERAGE}, {-299, LSTR_BAD}, {-599, LSTR_VILE}, {-799, LSTR_DESPICABLE}, {-999, LSTR_MONSTROUS}}};
    for (auto [threshold, label] : labels)
        if (reputation >= threshold)
            return label;
    return LSTR_NOTORIOUS;
}

std::string GUIWindow_QuickReference::reputationLine() {
    Color color;
    std::string label;
    int64_t displayedReputation;
    if (engine->gameTitle() == GameTitle::MM6) {
        int reputation = mm6::effectiveReputation(pParty->mm6Reputation, &CheckHiredNPCSpeciality);
        color = reputation < 0 ? colorTable.Red : reputation < 200 ? colorTable.White : Color(0, 255, 0);
        label = localization->str(mm6ReputationLabel(reputation));
        displayedReputation = reputation;
    } else {
        int reputation = pParty->GetPartyReputation();
        if (reputation >= 0) {
            color = (reputation <= 5) ? ui_character_default_text_color : ui_character_bonus_text_color_neg;
        } else {
            color = ui_character_bonus_text_color;
        }
        label = GetReputationString(reputation);
        displayedReputation = -static_cast<int64_t>(reputation);
    }
    if (engine->config->gameplay.FixNumericReputation.value() && !acceptanceRed("rep-number"))
        label = fmt::format("{} ({})", label, displayedReputation);
    return fmt::format("{}: {::}{}\f00000", localization->str(LSTR_REPUTATION), color.tag(), label);
}

void GUIWindow_QuickReference::Update() {
    // -----------------------------------
    // 004156F0 GUI_UpdateWindows --- part
    // {
    //     GameUI_QuickRef_Draw();
    // }

    //----- (0041A57E) --------------------------------------------------------
    // void GameUI_QuickRef_Draw()

    Color pTextColor;
    int pFontHeight = assets->pFontArrus->GetHeight() + 1;

    if (engine->gameTitle() == GameTitle::MM6) {
        render->DrawQuad2D(assets->getIcon("leather"), {8, 8});
        drawMM6CharacterScreenBorders();
        render->DrawQuad2D(ui_game_quickref_background, {0, 0}); // MM6's quikref is only the box outlines.
        render->DrawQuad2D(mm6CharacterScreenExitTextures()[0], pBtn_ExitCancel->rect.topLeft());
    } else if (engine->gameTitle() == GameTitle::MM8) {
        // MM8-Rel.exe 0x41ACE1 draws the full-width 640x367 background at the screen origin.
        render->DrawQuad2D(ui_game_quickref_background, {0, 0});
        render->DrawQuad2D(pBtn_ExitCancel->vTextures[0], pBtn_ExitCancel->rect.topLeft());
    } else {
        render->DrawQuad2D(ui_game_quickref_background, {8, 8});
    }

    pGUIWindow_CurrentMenu->DrawTextInRect(assets->pFontArrus.get(), {22, 18}, colorTable.White, localization->str(LSTR_NAME), 60, 0);
    pGUIWindow_CurrentMenu->DrawTextInRect(assets->pFontArrus.get(), {22, 47}, colorTable.White, localization->str(LSTR_LEVEL), 60, 0);
    int pY = pFontHeight + 47;
    pGUIWindow_CurrentMenu->DrawTextInRect(assets->pFontArrus.get(), {22, pY}, colorTable.White, localization->str(LSTR_CLASS), 60, 0);
    pY += pFontHeight;
    pGUIWindow_CurrentMenu->DrawTextInRect(assets->pFontArrus.get(), {22, pY}, colorTable.White, localization->str(LSTR_HP), 60, 0);
    pY += pFontHeight;
    pGUIWindow_CurrentMenu->DrawTextInRect(assets->pFontArrus.get(), {22, pY}, colorTable.White, localization->str(LSTR_SP), 60, 0);
    pY += pFontHeight;
    pGUIWindow_CurrentMenu->DrawTextInRect(assets->pFontArrus.get(), {22, pY}, colorTable.White, localization->str(LSTR_AC), 60, 0);
    pY += pFontHeight;
    pGUIWindow_CurrentMenu->DrawTextInRect(assets->pFontArrus.get(), {22, pY}, colorTable.White, localization->str(LSTR_ATTACK), 60, 0);
    pY += pFontHeight;
    pGUIWindow_CurrentMenu->DrawTextInRect(assets->pFontArrus.get(), {22, pY}, colorTable.White, localization->str(LSTR_DMG), 60, 0);
    pY += pFontHeight;
    pGUIWindow_CurrentMenu->DrawTextInRect(assets->pFontArrus.get(), {22, pY}, colorTable.White, localization->str(LSTR_SHOOT), 60, 0);
    pY += pFontHeight;
    pGUIWindow_CurrentMenu->DrawTextInRect(assets->pFontArrus.get(), {22, pY}, colorTable.White, localization->str(LSTR_DMG), 60, 0);
    pY += pFontHeight;
    pGUIWindow_CurrentMenu->DrawTextInRect(assets->pFontArrus.get(), {22, pY}, colorTable.White, localization->str(LSTR_SKILLS), 60, 0);
    pY += pFontHeight;
    pGUIWindow_CurrentMenu->DrawTextInRect(assets->pFontArrus.get(), {22, pY}, colorTable.White, localization->str(LSTR_POINTS), 60, 0);
    pY += pFontHeight;
    pGUIWindow_CurrentMenu->DrawTextInRect(assets->pFontArrus.get(), {22, pY}, colorTable.White, localization->str(LSTR_COND), 60, 0);
    pY += pFontHeight;
    pGUIWindow_CurrentMenu->DrawTextInRect(assets->pFontArrus.get(), {22, pY}, colorTable.White, localization->str(LSTR_QSPELL), 60, 0);

    const bool isMM8 = engine->gameTitle() == GameTitle::MM8;
    // Native 0x41AD21 uses 102 + 108*occupiedSlot, with an 84-pixel text column for each of five members.
    int pX = isMM8 ? 102 : engine->gameTitle() == GameTitle::MM6 ? 91 : 89;
    for (Character &player : pParty->pCharacters) {
        pGUIWindow_CurrentMenu->DrawTextInRect(assets->pFontArrus.get(), {pX, 18}, ui_character_header_text_color, player.name, 84, 0);

        pTextColor = (player.GetActualLevel() <= player.GetBaseLevel()) ? player.GetExperienceDisplayColor() : ui_character_bonus_text_color;
        pGUIWindow_CurrentMenu->DrawTextInRect(assets->pFontArrus.get(), {pX, 47}, pTextColor, fmt::format("{}", player.GetActualLevel()), 84, 0);

        pY = pFontHeight + 47;
        pGUIWindow_CurrentMenu->DrawTextInRect(assets->pFontArrus.get(), {pX, pY}, colorTable.White, localization->expand(localization->className(player)), 84, 0);
        pY += pFontHeight;

        pTextColor = UI_GetHealthManaAndOtherQualitiesStringColor(player.health, player.GetMaxHealth());
        pGUIWindow_CurrentMenu->DrawTextInRect(assets->pFontArrus.get(), {pX, pY}, pTextColor, fmt::format("{}", player.health), 84, 0);
        pY += pFontHeight;

        pTextColor = UI_GetHealthManaAndOtherQualitiesStringColor(player.mana, player.GetMaxMana());
        pGUIWindow_CurrentMenu->DrawTextInRect(assets->pFontArrus.get(), {pX, pY}, pTextColor, fmt::format("{}", player.mana), 84, 0);
        pY += pFontHeight;

        pTextColor = UI_GetHealthManaAndOtherQualitiesStringColor(player.GetActualAC(), player.GetBaseAC());
        pGUIWindow_CurrentMenu->DrawTextInRect(assets->pFontArrus.get(), {pX, pY}, pTextColor, fmt::format("{}", player.GetActualAC()), 84, 0);
        pY += pFontHeight;

        pGUIWindow_CurrentMenu->DrawTextInRect(assets->pFontArrus.get(), {pX, pY}, colorTable.White, fmt::format("{:+}", player.GetActualAttack(false)), 84, 0);
        pY += pFontHeight;

        pGUIWindow_CurrentMenu->DrawTextInRect(assets->pFontArrus.get(), {pX, pY}, colorTable.White, player.GetMeleeDamageString(), 84, 0);
        pY += pFontHeight;

        pGUIWindow_CurrentMenu->DrawTextInRect(assets->pFontArrus.get(), {pX, pY}, colorTable.White, fmt::format("{:+}", player.GetRangedAttack()), 84, 0);
        pY += pFontHeight;

        pGUIWindow_CurrentMenu->DrawTextInRect(assets->pFontArrus.get(), {pX, pY}, colorTable.White, player.GetRangedDamageString(), 84, 0);
        pY += pFontHeight;

        int pSkillsCount = 0;
        if (isMM8) {
            // Native 0x41B10F counts all 39 MM8 skills, including racial abilities and Regeneration.
            for (int native = 0; native < 39; ++native)
                if (player.pActiveSkills[*mm8::engineSkill(native)])
                    ++pSkillsCount;
        } else {
            for (Skill j : allVisibleSkills())
                if (player.pActiveSkills[j])
                    ++pSkillsCount;
        }
        pGUIWindow_CurrentMenu->DrawTextInRect(assets->pFontArrus.get(), {pX, pY}, colorTable.White, fmt::format("{}", pSkillsCount), 84, 0);
        pY += pFontHeight;

        pTextColor = player.uSkillPoints ? ui_character_bonus_text_color : ui_character_default_text_color;
        pGUIWindow_CurrentMenu->DrawTextInRect(assets->pFontArrus.get(), {pX, pY}, pTextColor, fmt::format("{}", player.uSkillPoints), 84, 0);
        pY += pFontHeight;

        pTextColor = GetConditionDrawColor(player.GetMajorConditionIdx());
        pGUIWindow_CurrentMenu->DrawTextInRect(assets->pFontArrus.get(), {pX, pY}, pTextColor, localization->characterConditionName(player.GetMajorConditionIdx()), 84, 0);
        pY += pFontHeight;

        std::string pText = (player.uQuickSpell != SPELL_NONE) ? pSpellStats->pInfos[player.uQuickSpell].pShortName : localization->str(LSTR_NONE);
        pGUIWindow_CurrentMenu->DrawTextInRect(assets->pFontArrus.get(), {pX, pY}, colorTable.White, pText, 84, 0);

        pX += isMM8 ? 108 : 94;
    }

    GUIWindow::DrawText(assets->pFontArrus.get(), {22, 323}, colorTable.White, reputationLine(), pGUIWindow_CurrentMenu->frameRect);
    std::string fame = fmt::format("\r261{}: {}", localization->str(LSTR_FAME), pParty->fame());
    GUIWindow::DrawText(assets->pFontArrus.get(), {0, 323}, colorTable.White, fame, pGUIWindow_CurrentMenu->frameRect);
}
