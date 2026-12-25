#include "MM8Spellbook.h"

#include <array>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "Engine/AssetsManager.h"
#include "Engine/Data/InterfaceSound.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Random/Random.h"
#include "Engine/Spells/SpellEnumFunctions.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UISpellbook.h"
#include "GUI/UI/UIStatusBar.h"

#include "Io/KeyboardInputHandler.h"
#include "Io/Mouse.h"

#include "Media/Audio/AudioPlayer.h"

static constexpr std::array<const char *, MM8_SPELLBOOK_PAGE_COUNT> mm8PageArtNames = {"f", "a", "w", "e", "s", "m", "b", "l", "dk", "de", "v", "d"};
static constexpr std::array<const char *, MM8_SPELLBOOK_PAGE_COUNT> mm8TabArtNames = {"f", "a", "w", "e", "s", "m", "b", "l", "d", "de", "v", "dr"};

/**
 * Top left corners of the spell pictures by page and picture number, from MM8-Rel.exe's table at 0x503638. Index 0 is
 * unused and the racial pages have four pictures.
 */
static constexpr std::array<std::array<Pointi, 12>, MM8_SPELLBOOK_PAGE_COUNT> mm8SpellIconPositions = {{
    {{{0, 0}, {330, 297}, {190, 165}, {341, 38}, {335, 192}, {47, 324}, {42, 163}, {468, 46}, {478, 176}, {172, 340}, {159, 22}, {442, 333}}},
    {{{0, 0}, {42, 149}, {443, 37}, {458, 194}, {173, 168}, {468, 333}, {183, 31}, {38, 268}, {326, 331}, {180, 327}, {322, 175}, {329, 36}}},
    {{{0, 0}, {452, 333}, {425, 218}, {186, 39}, {323, 36}, {323, 140}, {33, 249}, {138, 154}, {320, 270}, {40, 369}, {167, 294}, {472, 47}}},
    {{{0, 0}, {43, 152}, {56, 320}, {452, 181}, {472, 334}, {331, 322}, {336, 35}, {183, 73}, {458, 49}, {134, 404}, {338, 163}, {169, 234}}},
    {{{0, 0}, {327, 37}, {161, 34}, {463, 41}, {328, 183}, {461, 189}, {184, 168}, {498, 324}, {347, 346}, {40, 292}, {41, 149}, {85, 348}}},
    {{{0, 0}, {469, 114}, {338, 158}, {52, 162}, {323, 342}, {478, 336}, {176, 37}, {191, 172}, {342, 39}, {175, 313}, {440, 243}, {37, 314}}},
    {{{0, 0}, {163, 35}, {178, 180}, {40, 282}, {327, 322}, {139, 340}, {434, 44}, {356, 174}, {329, 37}, {441, 325}, {432, 174}, {39, 141}}},
    {{{0, 0}, {53, 245}, {340, 142}, {180, 315}, {170, 41}, {334, 291}, {451, 338}, {454, 132}, {382, 35}, {39, 332}, {39, 152}, {462, 214}}},
    {{{0, 0}, {408, 33}, {181, 39}, {474, 284}, {328, 324}, {48, 281}, {324, 22}, {323, 223}, {184, 176}, {35, 153}, {446, 142}, {110, 362}}},
    {{{0, 0}, {134, 110}, {355, 292}, {57, 241}, {344, 79}}},
    {{{0, 0}, {130, 132}, {399, 258}, {54, 318}, {350, 49}}},
    {{{0, 0}, {52, 294}, {123, 96}, {363, 261}, {344, 59}}},
}};

static constexpr std::array<int, MM8_SPELLBOOK_PAGE_COUNT> mm8TabY = {0, 40, 80, 120, 159, 198, 237, 276, 315, 354, 393, 432}; // MM8-Rel.exe 0x4CCE84 to 0x4CD419.
static constexpr int MM8_TAB_X = 591;
static constexpr Pointi MM8_SET_QUICK_SPELL_POSITION = {0, 380}; // MM8-Rel.exe 0x4CD481.
static constexpr Pointi MM8_EXIT_POSITION = {0, 430}; // MM8-Rel.exe 0x4CD503.
static constexpr int MM8_FIRST_RACIAL_PAGE = 9;

int mm8SpellbookSpellCount(int page) {
    return page < MM8_FIRST_RACIAL_PAGE ? 11 : 4;
}

static int pictureForSlot(int page, int slot) {
    if (page == 0 && (slot == 2 || slot == 4))
        return 6 - slot; // MM8-Rel.exe's picture order table at 0x503AB8 swaps Fire's second and fourth pictures.
    return slot;
}

static SpellId spellInSlot(int page, int slot) {
    return mm8::engineSpell(11 * page + slot).value_or(SPELL_NONE);
}

bool mm8HasSpellbookPage(const Character &character, int page) {
    if (page < 0 || page >= MM8_SPELLBOOK_PAGE_COUNT)
        return false;
    return character.getSkillValue(skillForMM8SpellbookPage(page)) || engine->config->debug.AllMagic.value();
}

static bool knowsSpell(const Character &character, SpellId spell) {
    return spell != SPELL_NONE && (character.knowsSpell(spell) || engine->config->debug.AllMagic.value());
}

std::string mm8SpellbookPictureName(int page, int slot, bool highlighted) {
    return fmt::format("sb{}{:02}{}", mm8PageArtNames[page], pictureForSlot(page, slot), highlighted ? "a" : "b");
}

std::string mm8SpellbookTabName(int page, bool selected) {
    return fmt::format("st{}{}", mm8TabArtNames[page], selected ? "u" : "d");
}

std::string mm8SpellbookPageName(int page) {
    return fmt::format("sb{}000", mm8PageArtNames[page]);
}

static GraphicsImage *spellPicture(int page, int slot, bool highlighted) {
    return assets->getIcon(mm8SpellbookPictureName(page, slot, highlighted));
}

static Pointi spellPosition(int page, int slot) {
    return mm8SpellIconPositions[page][pictureForSlot(page, slot)];
}

Skill skillForMM8SpellbookPage(int page) {
    switch (page) {
    case 9: return SKILL_DARK_ELF_ABILITY;
    case 10: return SKILL_VAMPIRE_ABILITY;
    case 11: return SKILL_DRAGON_ABILITY;
    default: return skillForMagicSchool(static_cast<MagicSchool>(page));
    }
}

bool mm8InspectionHasSpellPage(const Character &character, int page) {
    if (page < 0 || page >= MM8_SPELLBOOK_PAGE_COUNT)
        return false;
    if (character.getSkillValue(skillForMM8SpellbookPage(page)))
        return true;
    for (int slot = 1; slot <= mm8SpellbookSpellCount(page); ++slot)
        if (character.knowsSpell(spellInSlot(page, slot)))
            return true;
    return false;
}

void createMM8SpellbookButtons(GUIWindow *window) {
    const Character &character = pParty->activeCharacter();
    const int page = character.mm8SpellbookPage;

    int pageSpells = 0;
    for (int slot = 1; slot <= mm8SpellbookSpellCount(page); slot++) {
        SpellId spell = spellInSlot(page, slot);
        if (!knowsSpell(character, spell))
            continue;
        window->CreateButton(fmt::format("SpellBook_Spell{}", slot - 1), spellPosition(page, slot), spellPicture(page, slot, false)->size(),
                             BUTTON_TYPE_NORMAL, UIMSG_Spellbook_ShowHightlightedSpellInfo, UIMSG_SelectSpell, std::to_underlying(spell));
        pageSpells++;
    }

    window->CreateButton({0, 0}, {0, 0}, BUTTON_TYPE_NORMAL, 0, UIMSG_SpellBook_PressTab, 0, INPUT_ACTION_NEXT_CHAR);
    if (pageSpells)
        window->setKeyboardControlGroup(pageSpells, true, 0, 0);

    for (int tab = 0; tab < MM8_SPELLBOOK_PAGE_COUNT; tab++) {
        if (!mm8HasSpellbookPage(character, tab))
            continue;
        const std::string &hint = tab < MM8_FIRST_RACIAL_PAGE ? localization->spellSchoolName(static_cast<MagicSchool>(tab))
                                                              : localization->skillName(skillForMM8SpellbookPage(tab));
        window->CreateButton(fmt::format("SpellBook_School{}", tab), {MM8_TAB_X, mm8TabY[tab]}, assets->getIcon(mm8SpellbookTabName(tab, false))->size(),
                             BUTTON_TYPE_NORMAL, 0, UIMSG_OpenSpellbookPage, tab, INPUT_ACTION_INVALID, hint);
    }

    GraphicsImage *quickSpell = assets->getIcon("stssu");
    pBtn_InstallRemoveSpell = window->CreateButton("SpellBook_SetQuickSpell", MM8_SET_QUICK_SPELL_POSITION, quickSpell->size(), BUTTON_TYPE_NORMAL,
                                                   UIMSG_HintSelectRemoveQuickSpellBtn, UIMSG_ClickInstallRemoveQuickSpellBtn, 0, INPUT_ACTION_INVALID, "",
                                                   {assets->getIcon("stssd")});
    GraphicsImage *exit = assets->getIcon("stxtu");
    pBtn_CloseBook = window->CreateButton("SpellBook_Exit", MM8_EXIT_POSITION, exit->size(), BUTTON_TYPE_NORMAL, 0, UIMSG_Escape, 0, INPUT_ACTION_INVALID,
                                          localization->str(LSTR_EXIT_DIALOGUE), {assets->getIcon("stxtd")});
}

static void drawMM8SpellbookForCharacter(const Character &character, bool inspection) {
    const int page = character.mm8SpellbookPage;

    render->DrawQuad2D(assets->getLocalizedIcon(mm8SpellbookPageName(page)), {0, 0});

    for (int tab = 0; tab < MM8_SPELLBOOK_PAGE_COUNT; tab++)
        if (inspection ? mm8InspectionHasSpellPage(character, tab) : mm8HasSpellbookPage(character, tab))
            render->DrawQuad2D(assets->getIcon(mm8SpellbookTabName(tab, tab == page)), {MM8_TAB_X, mm8TabY[tab]});

    if (!inspection)
        render->DrawQuad2D(assets->getIcon("stssu"), MM8_SET_QUICK_SPELL_POSITION);
    render->DrawQuad2D(assets->getIcon("stxtu"), MM8_EXIT_POSITION);

    const Pointi mousePos = mouse->position();
    for (int slot = 1; slot <= mm8SpellbookSpellCount(page); slot++) {
        SpellId spell = spellInSlot(page, slot);
        if (inspection ? !character.knowsSpell(spell) : !knowsSpell(character, spell))
            continue;
        const Pointi position = spellPosition(page, slot);
        const Recti rect(position, spellPicture(page, slot, false)->size());
        render->DrawQuad2D(spellPicture(page, slot, (!inspection && spell == spellbookSelectedSpell) || rect.contains(mousePos)), position);
    }
}

void drawMM8Spellbook() {
    drawMM8SpellbookForCharacter(pParty->activeCharacter(), false);
    engine->_statusBar->draw(); // MM8-Rel.exe 0x4CCD26 draws the status line over the book.
    GUIWindow::DrawText(assets->pFontLucida.get(), {442, 13}, Color::fromC16(1), pParty->activeCharacter().name, Recti(0, 0, 640, 480), 0,
                        colorTable.White); // MM8-Rel.exe 0x4CCD68 writes the book owner's name at the top right.
}

void createMM8SpellbookInspectionButtons(GUIWindow *window, const Character &character, uint32_t controlBase) {
    for (int tab = 0; tab < MM8_SPELLBOOK_PAGE_COUNT; ++tab) {
        if (!mm8InspectionHasSpellPage(character, tab))
            continue;
        const auto &hint = tab < MM8_FIRST_RACIAL_PAGE ? localization->spellSchoolName(static_cast<MagicSchool>(tab)) :
            localization->skillName(skillForMM8SpellbookPage(tab));
        window->CreateButton(fmt::format("MM8Inspect_School{}", tab), {MM8_TAB_X, mm8TabY[tab]},
            assets->getIcon(mm8SpellbookTabName(tab, false))->size(), BUTTON_TYPE_NORMAL, 0,
            UIMSG_MM8InspectControl, controlBase | (16 + tab), INPUT_ACTION_INVALID, hint);
    }
    window->CreateButton("MM8Inspect_BookExit", MM8_EXIT_POSITION, assets->getIcon("stxtu")->size(), BUTTON_TYPE_NORMAL, 0,
        UIMSG_MM8InspectControl, controlBase | 2, INPUT_ACTION_INVALID, localization->str(LSTR_EXIT_DIALOGUE));
}

void drawMM8SpellbookInspection(const Character &character) {
    drawMM8SpellbookForCharacter(character, true);
    std::string name = character.name;
    for (char &c : name)
        if (static_cast<unsigned char>(c) < 32)
            c = ' ';
    GUIWindow::DrawText(assets->pFontSmallnum.get(), {110, 452}, colorTable.White, name, {0, 0, 640, 480});
}

SpellId mm8InspectionSpellAt(const Character &character, Pointi position) {
    const int page = character.mm8SpellbookPage;
    if (page < 0 || page >= MM8_SPELLBOOK_PAGE_COUNT)
        return SPELL_NONE;
    for (int slot = 1; slot <= mm8SpellbookSpellCount(page); ++slot) {
        const auto spell = spellInSlot(page, slot);
        if (character.knowsSpell(spell) && Recti(spellPosition(page, slot), spellPicture(page, slot, false)->size()).contains(position))
            return spell;
    }
    return SPELL_NONE;
}

void pressMM8SpellbookTab() {
    const Character &character = pParty->activeCharacter();
    std::vector<int> pages;
    int current = 0;
    for (int tab = 0; tab < MM8_SPELLBOOK_PAGE_COUNT; tab++) {
        if (!mm8HasSpellbookPage(character, tab))
            continue;
        if (tab == character.mm8SpellbookPage)
            current = pages.size();
        pages.push_back(tab);
    }

    if (pages.empty()) {
        pAudioPlayer->playUISound(vrng->randomBool() ? INTERFACE_SOUND_TURN_PAGE_DOWN : INTERFACE_SOUND_TURN_PAGE_UP);
        return;
    }

    const int step = keyboardInputHandler->IsSpellBackcycleToggled() ? -1 : 1;
    const int next = (current + step + std::ssize(pages)) % std::ssize(pages);
    dynamic_cast<GUIWindow_Spellbook *>(pGUIWindow_CurrentMenu.get())->openMM8SpellbookPage(pages[next]);
}

SpellId mm8SpellbookPreselectedSpell() {
    const Character &character = pParty->activeCharacter();
    std::optional<int> native = mm8::nativeSpellNumber(character.uQuickSpell);
    return native && (*native - 1) / 11 == character.mm8SpellbookPage ? character.uQuickSpell : SPELL_NONE;
}
