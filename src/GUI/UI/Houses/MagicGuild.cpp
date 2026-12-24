#include "MagicGuild.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdlib>
#include <optional>
#include <string>
#include <vector>

#include "Engine/Mods/MinotaurCleric.h"
#include "Engine/Mods/PrivateMods.h"

#include "Engine/Engine.h"
#include "Engine/EngineIocContainer.h"
#include "Engine/Tables/HouseTable.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Localization.h"
#include "Engine/Objects/Item.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MerchantTable.h"
#include "Engine/Party.h"
#include "Engine/PriceCalculator.h"
#include "Engine/AssetsManager.h"
#include "Engine/Data/HouseEnumFunctions.h"

#include "GUI/GUIWindow.h"
#include "GUI/GUIButton.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/UI/UIStatusBar.h"
#include "GUI/UI/UIPopup.h"
#include "GUI/UI/Houses/Shops.h"

#include "Media/Audio/AudioPlayer.h"

#include "Io/Mouse.h"

#include "Utility/Exception.h"

#include "Engine/Random/Random.h"

static constexpr IndexedArray<MagicSchool, HOUSE_TYPE_FIRE_GUILD, HOUSE_TYPE_DARK_GUILD> guildSpellsSchool = {
    {HOUSE_TYPE_FIRE_GUILD,   MAGIC_SCHOOL_FIRE},
    {HOUSE_TYPE_AIR_GUILD,    MAGIC_SCHOOL_AIR},
    {HOUSE_TYPE_WATER_GUILD,  MAGIC_SCHOOL_WATER},
    {HOUSE_TYPE_EARTH_GUILD,  MAGIC_SCHOOL_EARTH},
    {HOUSE_TYPE_SPIRIT_GUILD, MAGIC_SCHOOL_SPIRIT},
    {HOUSE_TYPE_MIND_GUILD,   MAGIC_SCHOOL_MIND},
    {HOUSE_TYPE_BODY_GUILD,   MAGIC_SCHOOL_BODY},
    {HOUSE_TYPE_LIGHT_GUILD,  MAGIC_SCHOOL_LIGHT},
    {HOUSE_TYPE_DARK_GUILD,   MAGIC_SCHOOL_DARK}
};

static constexpr IndexedArray<DialogueId, HOUSE_TYPE_FIRE_GUILD, HOUSE_TYPE_DARK_GUILD> learnableMagicSkillDialogue = {
    {HOUSE_TYPE_FIRE_GUILD,   DIALOGUE_LEARN_FIRE},
    {HOUSE_TYPE_AIR_GUILD,    DIALOGUE_LEARN_AIR},
    {HOUSE_TYPE_WATER_GUILD,  DIALOGUE_LEARN_WATER},
    {HOUSE_TYPE_EARTH_GUILD,  DIALOGUE_LEARN_EARTH},
    {HOUSE_TYPE_SPIRIT_GUILD, DIALOGUE_LEARN_SPIRIT},
    {HOUSE_TYPE_MIND_GUILD,   DIALOGUE_LEARN_MIND},
    {HOUSE_TYPE_BODY_GUILD,   DIALOGUE_LEARN_BODY},
    {HOUSE_TYPE_LIGHT_GUILD,  DIALOGUE_LEARN_LIGHT},
    {HOUSE_TYPE_DARK_GUILD,   DIALOGUE_LEARN_DARK}
};

static constexpr IndexedArray<DialogueId, HOUSE_TYPE_FIRE_GUILD, HOUSE_TYPE_DARK_GUILD> learnableAdditionalSkillDialogue = {
    {HOUSE_TYPE_FIRE_GUILD,   DIALOGUE_LEARN_LEARNING},
    {HOUSE_TYPE_AIR_GUILD,    DIALOGUE_LEARN_LEARNING},
    {HOUSE_TYPE_WATER_GUILD,  DIALOGUE_LEARN_LEARNING},
    {HOUSE_TYPE_EARTH_GUILD,  DIALOGUE_LEARN_LEARNING},
    {HOUSE_TYPE_SPIRIT_GUILD, DIALOGUE_LEARN_MEDITATION},
    {HOUSE_TYPE_MIND_GUILD,   DIALOGUE_LEARN_MEDITATION},
    {HOUSE_TYPE_BODY_GUILD,   DIALOGUE_LEARN_MEDITATION},
    {HOUSE_TYPE_LIGHT_GUILD,  DIALOGUE_NULL},
    {HOUSE_TYPE_DARK_GUILD,   DIALOGUE_NULL}
};

static constexpr IndexedArray<Mastery, HOUSE_FIRST_MAGIC_GUILD, HOUSE_LAST_MAGIC_GUILD> guildSpellsMastery = {
    {HOUSE_FIRE_GUILD_EMERALD_ISLAND,   MASTERY_NOVICE},
    {HOUSE_FIRE_GUILD_HARMONDALE,       MASTERY_EXPERT},
    {HOUSE_FIRE_GUILD_TULAREAN_FOREST,  MASTERY_MASTER},
    {HOUSE_FIRE_GUILD_MOUNT_NIGHON,     MASTERY_GRANDMASTER},
    {HOUSE_AIR_GUILD_EMERALD_ISLAND,    MASTERY_NOVICE},
    {HOUSE_AIR_GUILD_HARMONDALE,        MASTERY_EXPERT},
    {HOUSE_AIR_GUILD_TULAREAN_FOREST,   MASTERY_MASTER},
    {HOUSE_AIR_GUILD_CELESTE,           MASTERY_GRANDMASTER},
    {HOUSE_WATER_GUILD_HARMONDALE,      MASTERY_NOVICE},
    {HOUSE_WATER_GUILD_TULAREAN_FOREST, MASTERY_EXPERT},
    {HOUSE_WATER_GUILD_BRACADA_DESERT,  MASTERY_MASTER},
    {HOUSE_WATER_GUILD_EVENMORN_ISLAND, MASTERY_GRANDMASTER},
    {HOUSE_EARTH_GUILD_HARMONDALE,      MASTERY_NOVICE},
    {HOUSE_EARTH_GUILD_TULAREAN_FOREST, MASTERY_EXPERT},
    {HOUSE_EARTH_GUILD_STONE_CITY,      MASTERY_MASTER},
    {HOUSE_EARTH_GUILD_PIT,             MASTERY_GRANDMASTER},
    {HOUSE_SPIRIT_GUILD_EMERALD_ISLAND, MASTERY_NOVICE},
    {HOUSE_SPIRIT_GUILD_HARMONDALE,     MASTERY_EXPERT},
    {HOUSE_SPIRIT_GUILD_DEYJA,          MASTERY_MASTER},
    {HOUSE_SPIRIT_GUILD_ERATHIA,        MASTERY_GRANDMASTER},
    {HOUSE_MIND_GUILD_HARMONDALE,       MASTERY_NOVICE},
    {HOUSE_MIND_GUILD_ERATHIA,          MASTERY_EXPERT},
    {HOUSE_MIND_GUILD_TATALIA,          MASTERY_MASTER},
    {HOUSE_MIND_GUILD_AVLEE,            MASTERY_GRANDMASTER},
    {HOUSE_BODY_GUILD_EMERALD_ISLAND,   MASTERY_NOVICE},
    {HOUSE_BODY_GUILD_HARMONDALE,       MASTERY_EXPERT},
    {HOUSE_BODY_GUILD_ERATHIA,          MASTERY_MASTER},
    {HOUSE_BODY_GUILD_AVLEE,            MASTERY_GRANDMASTER},
    {HOUSE_LIGHT_GUILD_BRACADA_DESERT,  MASTERY_EXPERT},
    {HOUSE_LIGHT_GUILD_CELESTE,         MASTERY_GRANDMASTER},
    {HOUSE_DARK_GUILD_DEYJA,            MASTERY_EXPERT},
    {HOUSE_DARK_GUILD_PIT,              MASTERY_GRANDMASTER}
};

/**
 * @offset 0x4B496E
 */
static std::vector<DialogueId> mm8GuildShelves(HouseType type) {
    switch (type) {
    case HOUSE_TYPE_LIGHT_GUILD: return {DIALOGUE_GUILD_BUY_LIGHT_BOOKS};
    case HOUSE_TYPE_DARK_GUILD: return {DIALOGUE_GUILD_BUY_DARK_BOOKS};
    case HOUSE_TYPE_ELEMENTAL_GUILD: return {DIALOGUE_GUILD_BUY_FIRE_BOOKS, DIALOGUE_GUILD_BUY_AIR_BOOKS, DIALOGUE_GUILD_BUY_EARTH_BOOKS, DIALOGUE_GUILD_BUY_WATER_BOOKS};
    case HOUSE_TYPE_SELF_GUILD: return {DIALOGUE_GUILD_BUY_BODY_BOOKS, DIALOGUE_GUILD_BUY_MIND_BOOKS, DIALOGUE_GUILD_BUY_SPIRIT_BOOKS};
    default: throw Exception("MM8 house type {} has no spellbook shelves", std::to_underlying(type));
    }
}

static MagicSchool shelfSchool(DialogueId shelf) {
    if (!isGuildBuyBooksDialogue(shelf))
        throw Exception("Dialogue {} is not a visible MM8 guild school", std::to_underlying(shelf));
    return static_cast<MagicSchool>(std::to_underlying(shelf) - std::to_underlying(DIALOGUE_GUILD_BUY_FIRE_BOOKS));
}

static constexpr IndexedArray<LstrId, MAGIC_SCHOOL_FIRE, MAGIC_SCHOOL_DARK> shelfNames = {
    {MAGIC_SCHOOL_FIRE,   LSTR_FIRE_MAGIC},
    {MAGIC_SCHOOL_AIR,    LSTR_AIR_MAGIC},
    {MAGIC_SCHOOL_WATER,  LSTR_WATER_MAGIC},
    {MAGIC_SCHOOL_EARTH,  LSTR_EARTH_MAGIC},
    {MAGIC_SCHOOL_SPIRIT, LSTR_SPIRIT_MAGIC},
    {MAGIC_SCHOOL_MIND,   LSTR_MIND_MAGIC},
    {MAGIC_SCHOOL_BODY,   LSTR_BODY_MAGIC},
    {MAGIC_SCHOOL_LIGHT,  LSTR_LIGHT_MAGIC},
    {MAGIC_SCHOOL_DARK,   LSTR_DARK_MAGIC}
};

/**
 * @param slot                          Shelf slot, 0 to 5 on the top shelf and 6 to 11 on the bottom one.
 * @param icon                          The slot's item icon.
 * @return                              Where MM8-Rel.exe draws it, standing on its shelf.
 */
static Pointi mm8ShelfPosition(int slot, GraphicsImage *icon) {
    const int shelfY = slot < 6 ? 206 : 352;
    return {32 + 70 * (slot % 6), std::max(0, shelfY - icon->height())};
}

void GUIWindow_MagicGuild::mainDialogue() {
    Recti working_window = this->frameRect;
    working_window.x = SIDE_TEXT_BOX_POS_X;
    working_window.w = SIDE_TEXT_BOX_WIDTH;

    if (!pParty->activeCharacter()._achievedAwardsBits[membershipAwardForGuild(houseId())]) {
        // you must be a member
        int textHeight = assets->pFontArrus->CalcTextHeight(pNPCTopics[121].pText, working_window.w, 0);
        DrawTitleText(assets->pFontArrus.get(), 0, (212 - textHeight) / 2 + 101, colorTable.PaleCanary, pNPCTopics[121].pText, 3, working_window);
        pDialogueWindow->pNumPresenceButton = 0;
        return;
    }

    if (!checkIfPlayerCanInteract()) {
        return;
    }

    std::vector<std::string> optionsText;

    bool haveLearnableSkills = false;
    int buttonsLimit = pDialogueWindow->pStartingPosActiveItem + pDialogueWindow->pNumPresenceButton;
    for (int i = pDialogueWindow->pStartingPosActiveItem; i < buttonsLimit; ++i) {
        if (pDialogueWindow->GetControl(i)->msg_param == std::to_underlying(DIALOGUE_GUILD_BUY_BOOKS)) {
            optionsText.push_back(localization->str(LSTR_BUY_SPELLS));
        } else {
            Skill skill = GetLearningDialogueSkill((DialogueId)pDialogueWindow->GetControl(i)->msg_param);
            if (pParty->activeCharacter().maxSkillMastery(skill) != MASTERY_NONE &&
                !pParty->activeCharacter().pActiveSkills[skill]) {
                optionsText.push_back(localization->skillName(skill));
                haveLearnableSkills = true;
            } else {
                optionsText.push_back("");
            }
        }
    }

    int pPrice = PriceCalculator::skillLearningCostForPlayer(&pParty->activeCharacter(), houseTable[houseId()]);

    if (haveLearnableSkills) {
        std::string skill_price_label = localization->format(LSTR_SKILL_COST_LU, pPrice);
        DrawTitleText(assets->pFontArrus.get(), 0, 146, colorTable.White, skill_price_label, 3, working_window);
    }

    drawOptions(optionsText, colorTable.PaleCanary, 24);
}

void GUIWindow_MagicGuild::mm8MainDialogue() {
    if (!checkIfPlayerCanInteract())
        return;

    std::vector<std::string> optionsText;
    for (DialogueId shelf : mm8GuildShelves(buildingType()))
        optionsText.push_back(localization->str(shelfNames[shelfSchool(shelf)]));
    optionsText.push_back(localization->str(LSTR_LEARN_SKILLS));
    drawOptions(optionsText, colorTable.PaleCanary, 24);
}

std::array<Item, 12> &GUIWindow_MagicGuild::mm8Shelf() {
    return pParty->mm8SpellBooksInGuilds.at(std::to_underlying(houseId()) - std::to_underlying(HOUSE_FIRST_MAGIC_GUILD)).at(std::to_underlying(shelfSchool(_currentDialogue)));
}

void GUIWindow_MagicGuild::mm8BuyBooksDialogue() {
    Recti working_window = this->frameRect;
    working_window.x = SIDE_TEXT_BOX_POS_X;
    working_window.w = SIDE_TEXT_BOX_WIDTH;

    render->DrawQuad2D(_shopBackground, shopBackgroundPosition());
    const std::array<Item, 12> &shelf = mm8Shelf();
    for (int slot = 0; slot < shelf.size(); slot++)
        if (shelf[slot].itemId != ITEM_NULL)
            render->DrawQuad2D(shop_ui_items_in_store[slot], mm8ShelfPosition(slot, shop_ui_items_in_store[slot]));

    if (!checkIfPlayerCanInteract())
        return;

    engine->_statusBar->drawForced(localization->str(LSTR_SELECT_THE_ITEM_TO_BUY), colorTable.White);
    const bool soldOut = std::ranges::all_of(shelf, [](const Item &item) { return item.itemId == ITEM_NULL; });
    if (soldOut)
        DrawShops_next_generation_time_string(pParty->mm8GuildNextRefreshTime[houseId()] - pParty->GetPlayingTime(), working_window);
}

void GUIWindow_MagicGuild::showMM8SpellbookInfo(Pointi mousePos) {
    if (engine->gameTitle() != GameTitle::MM8 || !isGuildBuyBooksDialogue(_currentDialogue))
        return;
    const std::array<Item, 12> &shelf = mm8Shelf();
    for (int slot = 0; slot < shelf.size(); ++slot) {
        if (shelf[slot].itemId == ITEM_NULL)
            continue;
        GraphicsImage *icon = shop_ui_items_in_store[slot];
        if (icon && Recti(mm8ShelfPosition(slot, icon), icon->size()).contains(mousePos)) {
            showSpellbookInfo(shelf[slot].itemId);
            return;
        }
    }
}

void GUIWindow_MagicGuild::mm8BuyBook() {
    if (!checkIfPlayerCanInteract()) {
        pAudioPlayer->playUISound(SOUND_error);
        return;
    }

    const Pointi pt = EngineIocContainer::ResolveMouse()->position();
    std::array<Item, 12> &shelf = mm8Shelf();
    for (int slot = 0; slot < shelf.size(); slot++) {
        Item &boughtItem = shelf[slot];
        if (boughtItem.itemId == ITEM_NULL)
            continue;
        GraphicsImage *icon = shop_ui_items_in_store[slot];
        if (!Recti(mm8ShelfPosition(slot, icon), icon->size()).contains(pt))
            continue;

        const int price = PriceCalculator::itemBuyingPriceForPlayer(&pParty->activeCharacter(), boughtItem.GetValue(), houseTable[houseId()].fPriceMultiplier);
        if (pParty->GetGold() < price) {
            playHouseSound(houseId(), HOUSE_SOUND_GENERAL_NOT_ENOUGH_GOLD);
            engine->_statusBar->setEvent(LSTR_YOU_DONT_HAVE_ENOUGH_GOLD);
            return;
        }

        std::optional<Pointi> pos = pParty->activeCharacter().inventory.findSpace(boughtItem);
        if (!pos) {
            pParty->activeCharacter().playReaction(SPEECH_NO_ROOM);
            engine->_statusBar->setEvent(LSTR_PACK_IS_FULL);
            return;
        }
        boughtItem.SetIdentified();
        pParty->activeCharacter().inventory.add(*pos, boughtItem);
        pParty->recordArtifactAcquisition(boughtItem);
        _transactionPerformed = true;
        pParty->TakeGold(price);
        boughtItem.Reset();
        pParty->activeCharacter().playReaction(SPEECH_ITEM_BUY);
        return;
    }
}

void GUIWindow_MagicGuild::buyBooksDialogue() {
    // TODO(pskelton): Extract common item picking code
    Recti working_window = this->frameRect;
    working_window.x = SIDE_TEXT_BOX_POS_X;
    working_window.w = SIDE_TEXT_BOX_WIDTH;

    render->DrawQuad2D(_shopBackground, {8, 8});
    int itemxind = 0;

    for (int pX = 32; pX < 452; pX += 70) {  // top row
        if (pParty->spellBooksInGuilds[houseId()][itemxind].itemId != ITEM_NULL) {
            render->DrawQuad2D(shop_ui_items_in_store[itemxind], {pX, 90});
        }
        if (pParty->spellBooksInGuilds[houseId()][itemxind + 6].itemId != ITEM_NULL) {
            render->DrawQuad2D(shop_ui_items_in_store[itemxind + 6], {pX, 250});
        }

        ++itemxind;
    }

    if (checkIfPlayerCanInteract()) {
        int itemcount = 0;
        for (int i = 0; i < itemAmountInShop[buildingType()]; ++i) {
            if (pParty->spellBooksInGuilds[houseId()][i].itemId != ITEM_NULL)
                ++itemcount;
        }

        engine->_statusBar->drawForced(localization->str(LSTR_SELECT_THE_ITEM_TO_BUY), colorTable.White);

        if (!itemcount) {  // shop empty
            Time nextGenTime = pParty->PartyTimes.guildNextRefreshTime[houseId()];
            DrawShops_next_generation_time_string(nextGenTime - pParty->GetPlayingTime(), working_window);
            return;
        }

        Pointi pt = EngineIocContainer::ResolveMouse()->position();
        int testx = (pt.x - 32) / 70;
        if (testx >= 0 && testx < 6) {
            if (pt.y >= 250) {
                testx += 6;
            }

            Item *item = &pParty->spellBooksInGuilds[houseId()][testx];

            if (item->itemId != ITEM_NULL) {
                int testpos;
                if (pt.y >= 250) {
                    testpos = 32 + 70 * testx - 420;
                } else {
                    testpos = 32 + 70 * testx;
                }

                if (pt.x >= testpos && pt.x <= testpos + (shop_ui_items_in_store[testx]->width())) {
                    if ((pt.y >= 90 && pt.y <= (90 + (shop_ui_items_in_store[testx]->height()))) || (pt.y >= 250 && pt.y <= (250 + (shop_ui_items_in_store[testx]->height())))) {
                        MerchantPhrase phrase = pParty->activeCharacter().SelectPhrasesTransaction(item, HOUSE_TYPE_MAGIC_SHOP, houseId(), SHOP_SCREEN_BUY);
                        std::string str = BuildDialogueString(pMerchantsBuyPhrases[phrase], pParty->activeCharacterIndex(), houseNpcs[currentHouseNpc].npc, item, houseId(), SHOP_SCREEN_BUY);
                        int textHeight = assets->pFontArrus->CalcTextHeight(str, working_window.w, 0);
                        DrawTitleText(assets->pFontArrus.get(), 0, (SIDE_TEXT_BOX_BODY_TEXT_HEIGHT - textHeight) / 2 + SIDE_TEXT_BOX_BODY_TEXT_OFFSET, colorTable.White, str, 3, working_window);
                        return;
                    }
                }
            }
        }
    }
}

void GUIWindow_MagicGuild::houseDialogueOptionSelected(DialogueId option) {
    _currentDialogue = option;
    if (isGuildBuyBooksDialogue(option)) {
        if (pParty->mm8GuildNextRefreshTime[houseId()] < pParty->GetPlayingTime()) {
            generateMM8SpellBooks();
            pParty->mm8GuildNextRefreshTime[houseId()] = pParty->GetPlayingTime() + Duration::fromDays(houseTable[houseId()].generation_interval_days);
        }
        for (int slot = 0; slot < 12; slot++)
            if (mm8Shelf()[slot].itemId != ITEM_NULL)
                shop_ui_items_in_store[slot] = assets->getIcon(mm8Shelf()[slot].GetIconName());
        return;
    }
    if (option == DIALOGUE_GUILD_BUY_BOOKS) {
        if (pParty->PartyTimes.guildNextRefreshTime[houseId()] >= pParty->GetPlayingTime()) {
            for (int i = 0; i < itemAmountInShop[buildingType()]; ++i) {
                if (pParty->spellBooksInGuilds[houseId()][i].itemId != ITEM_NULL)
                    shop_ui_items_in_store[i] = assets->getIcon(pParty->spellBooksInGuilds[houseId()][i].GetIconName());
            }
        } else {
            Time nextGenTime = pParty->GetPlayingTime() + Duration::fromDays(houseTable[houseId()].generation_interval_days);
            generateSpellBooksForGuild();
            pParty->PartyTimes.guildNextRefreshTime[houseId()] = nextGenTime;
        }
    } else if (IsSkillLearningDialogue(option)) {
        learnSelectedSkill(GetLearningDialogueSkill(option));
    }
}

void GUIWindow_MagicGuild::onHouseEntered() {
    if (engine->gameTitle() == GameTitle::MM8) {
        if (_vendorRefreshVisit.takeMM8EntryRefresh(engine->gameTitle(), mm8::mods::vendorRefreshEnabled(engine->gameTitle()))) {
            generateMM8SpellBooks();
            pParty->mm8GuildNextRefreshTime[houseId()] =
                pParty->GetPlayingTime() + Duration::fromDays(houseTable[houseId()].generation_interval_days);
        }
        return;
    }
    if (buildingType() < HOUSE_TYPE_FIRE_GUILD || buildingType() > HOUSE_TYPE_DARK_GUILD)
        return;
    if (!_vendorRefreshVisit.takeMM7EntryRefresh(
            engine->gameTitle(), std::getenv("ENROTH_MM7_VENDOR_REFRESH_ON_ENTRY")))
        return;

    generateSpellBooksForGuild();
    pParty->PartyTimes.guildNextRefreshTime[houseId()] =
        pParty->GetPlayingTime() + Duration::fromDays(houseTable[houseId()].generation_interval_days);
}

void GUIWindow_MagicGuild::houseSpecificDialogue() {
    if (engine->gameTitle() == GameTitle::MM8) {
        if (_currentDialogue == DIALOGUE_MAIN) {
            mm8MainDialogue();
        } else if (isGuildBuyBooksDialogue(_currentDialogue)) {
            mm8BuyBooksDialogue();
        } else if (_currentDialogue == DIALOGUE_LEARN_SKILLS) {
            learnSkillsDialogue(colorTable.PaleCanary);
        } else {
            engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 1, 0);
        }
        return;
    }

    switch (_currentDialogue) {
      case DIALOGUE_MAIN:
        mainDialogue();
        break;
      case DIALOGUE_GUILD_BUY_BOOKS:
        buyBooksDialogue();
        break;
      default:
        engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 1, 0);
        break;
    }
}

std::vector<DialogueId> GUIWindow_MagicGuild::listDialogueOptions() {
    HouseType guildType = buildingType();

    if (engine->gameTitle() == GameTitle::MM8) {
        if (_currentDialogue == DIALOGUE_LEARN_SKILLS)
            return mm8TaughtSkillDialogues();
        if (_currentDialogue != DIALOGUE_MAIN)
            return {};
        std::vector<DialogueId> result = mm8GuildShelves(guildType);
        result.push_back(DIALOGUE_LEARN_SKILLS);
        return result;
    }

    switch (_currentDialogue) {
      case DIALOGUE_MAIN:
        if (learnableAdditionalSkillDialogue[guildType] != DIALOGUE_NULL) {
            return {DIALOGUE_GUILD_BUY_BOOKS, learnableMagicSkillDialogue[guildType], learnableAdditionalSkillDialogue[guildType]};
        } else {
            return {DIALOGUE_GUILD_BUY_BOOKS, learnableMagicSkillDialogue[guildType]};
        }
      default:
        return {};
    }
}

void GUIWindow_MagicGuild::updateDialogueOnEscape() {
    if (engine->gameTitle() == GameTitle::MM8 && IsSkillLearningDialogue(_currentDialogue)) {
        _currentDialogue = DIALOGUE_LEARN_SKILLS;
        return;
    }
    GUIWindow_House::updateDialogueOnEscape();
}

void GUIWindow_MagicGuild::houseScreenClick() {
    if (engine->gameTitle() == GameTitle::MM8) {
        if (isGuildBuyBooksDialogue(_currentDialogue))
            mm8BuyBook();
        return;
    }

    if (!checkIfPlayerCanInteract()) {
        pAudioPlayer->playUISound(SOUND_error);
        return;
    }

    Pointi pt = EngineIocContainer::ResolveMouse()->position();

    int testx = (pt.x - 32) / 70;
    if (testx >= 0 && testx < 6) {
        if (pt.y >= 250) {
            testx += 6;
        }

        Item &boughtItem = pParty->spellBooksInGuilds[houseId()][testx];
        if (boughtItem.itemId != ITEM_NULL) {
            int testpos;
            if (pt.y >= 250) {
                testpos = 32 + 70 * testx - 420;
            } else {
                testpos = 32 + 70 * testx;
            }

            if (pt.x >= testpos && pt.x <= testpos + (shop_ui_items_in_store[testx]->width())) {
                if ((pt.y >= 90 && pt.y <= (90 + (shop_ui_items_in_store[testx]->height()))) ||
                    (pt.y >= 250 && pt.y <= (250 + (shop_ui_items_in_store[testx]->height())))) {
                    float fPriceMultiplier = houseTable[houseId()].fPriceMultiplier;
                    int uPriceItemService = PriceCalculator::itemBuyingPriceForPlayer(&pParty->activeCharacter(), boughtItem.GetValue(), fPriceMultiplier);

                    if (pParty->GetGold() < uPriceItemService) {
                        playHouseSound(houseId(), HOUSE_SOUND_GENERAL_NOT_ENOUGH_GOLD);
                        engine->_statusBar->setEvent(LSTR_YOU_DONT_HAVE_ENOUGH_GOLD);
                        return;
                    }

                    std::optional<Pointi> pos = pParty->activeCharacter().inventory.findSpace(boughtItem);
                    if (pos) {
                        boughtItem.SetIdentified();
                        pParty->activeCharacter().inventory.add(*pos, boughtItem);
                        _transactionPerformed = true;
                        pParty->TakeGold(uPriceItemService);
                        boughtItem.Reset();
                        pParty->activeCharacter().playReaction(SPEECH_ITEM_BUY);
                        return;
                    }

                    pParty->activeCharacter().playReaction(SPEECH_NO_ROOM);
                    engine->_statusBar->setEvent(LSTR_PACK_IS_FULL);
                }
            }
        }
    }
}

void GUIWindow_MagicGuild::generateSpellBooksForGuild() {
    assert(engine->gameTitle() != GameTitle::MM6);

    HouseType guildType = buildingType();

    // Combined guilds exist only in MM6/MM8 and need to be processed separately
    assert(guildType >= HOUSE_TYPE_FIRE_GUILD && guildType <= HOUSE_TYPE_DARK_GUILD);

    MagicSchool schoolType = guildSpellsSchool[guildType];
    Mastery maxMastery = guildSpellsMastery[houseId()];
    Segment<ItemId> spellbooksForGuild = spellbooksForSchool(schoolType, maxMastery);

    for (int i = 0; i < itemAmountInShop[guildType]; ++i) {
        ItemId pItemNum = grng->randomSample(spellbooksForGuild);

        if (pItemNum == ITEM_SPELLBOOK_DIVINE_INTERVENTION) {
            if (!pParty->_questBits[QBIT_DIVINE_INTERVENTION_RETRIEVED]) {
                pItemNum = ITEM_SPELLBOOK_SUNRAY;
            }
        }

        Item *itemSpellbook = &pParty->spellBooksInGuilds[houseId()][i];
        itemSpellbook->Reset();
        itemSpellbook->itemId = pItemNum;
        itemSpellbook->SetIdentified();

        shop_ui_items_in_store[i] = assets->getIcon(pItemTable->items[pItemNum].iconName);
    }
}

void GUIWindow_MagicGuild::generateMM8SpellBooks() {
    pParty->generateMM8GuildStock(houseId());
}
