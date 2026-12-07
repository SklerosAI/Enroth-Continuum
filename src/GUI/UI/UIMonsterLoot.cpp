#include "GUI/UI/UIMonsterLoot.h"

#include <cstdio>
#include <algorithm>
#include <array>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <climits>
#include <utility>
#include <vector>

#include "Engine/AssetsManager.h"
#include "Engine/Data/InterfaceSound.h"
#include "Engine/Engine.h"
#include "Engine/EngineIocContainer.h"
#include "Engine/SpellFxRenderer.h"
#include "Engine/MM8/MM8Currency.h"
#include "Engine/MM8/MM8Bounty.h"
#include "Engine/MM8/MM8BountyRules.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Spells/MM8SharedSpells1.h"
#include "Engine/Evt/MM6ItemEventWrite.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Localization.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/MonsterEnumFunctions.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/ItemEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Random/Random.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Timer.h"
#include "Engine/Mods/PrivateMods.h"
#include "Engine/Mods/HorseshoeSkillPoints.h"
#include "GUI/GUIFont.h"
#include "GUI/GUIButton.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/Houses/MM6House.h"
#include "GUI/UI/Houses/TownHall.h"
#include "GUI/UI/MM6FortunesTurn.h"
#include "GUI/UI/MM8FortunesTurn.h"
#include "GUI/UI/UIPopup.h"
#include "GUI/UI/UIStatusBar.h"
#include "Library/Random/MersenneTwisterRandomEngine.h"
#include "Media/Audio/AudioPlayer.h"
#include "Utility/String/Format.h"

namespace {
std::unique_ptr<GUIWindow_MonsterLoot> lootPopup;
bool capturingClickedLoot = false;
constexpr Recti mm8FortuneRerollRect(484, 245, 144, 30);
constexpr Recti mm8FortuneTakeRect(484, 280, 144, 30);
constexpr Recti mm8FortuneCloseRect(514, 325, 83, 30);

Recti mm8HorseshoeChoiceRect(int points) {
    const int index = points - 2;
    return {60 + index % 3 * 112, 140 + index / 3 * 42, 104, 32};
}
struct ClickedLootReward {
    ItemTreasureLevel level;
    RandomItemType type;
    Item item;
    std::vector<Item> shelfItems;
    std::optional<int> recipient;
    std::string mm8Receipt = {};
};
std::vector<ClickedLootReward> clickedRewards;
struct PendingEnchant {
    int characterIndex;
    int inventoryIndex;
    Mastery mastery;
    uint64_t mm8Session = 0;
    std::string mm8Instance = {};
    std::optional<MM8ItemRecord> mm8Item = {};
};
std::optional<PendingEnchant> pendingEnchant;

MM8ItemRecord mm8EnchantmentRecord(const Item &item) {
    auto record = captureMM8ItemFields(item, mm8::liveItemDefinition(item.itemId));
    record.setRawDword(MM8ItemDword::FLAGS,
        record.rawDword(MM8ItemDword::FLAGS) & ~std::to_underlying(ITEM_ENCHANT_ANIMATION_MASK));
    return record;
}

std::vector<std::string> itemStatLines(const Item &item) {
    std::vector<std::string> lines;
    switch (item.type()) {
        case ITEM_TYPE_SINGLE_HANDED:
        case ITEM_TYPE_TWO_HANDED:
        case ITEM_TYPE_BOW: {
            const std::string &attack = localization->str(item.type() == ITEM_TYPE_BOW ? LSTR_SHOOT : LSTR_ATTACK);
            std::string damage = fmt::format("{}: {}d{}", localization->str(LSTR_DAMAGE),
                                             item.GetDamageDice(), item.GetDamageRoll());
            if (item.GetDamageMod())
                damage += fmt::format("+{}", item.GetDamageMod());
            lines.push_back(fmt::format("{}: +{}   {}", attack, item.GetDamageMod(), damage));
            break;
        }
        case ITEM_TYPE_ARMOUR:
        case ITEM_TYPE_SHIELD:
        case ITEM_TYPE_HELMET:
        case ITEM_TYPE_BELT:
        case ITEM_TYPE_CLOAK:
        case ITEM_TYPE_GAUNTLETS:
        case ITEM_TYPE_BOOTS:
        case ITEM_TYPE_RING:
        case ITEM_TYPE_AMULET:
            if (item.GetDamageDice() || item.GetDamageMod())
                lines.push_back(fmt::format("{}: +{}", localization->str(LSTR_ARMOR),
                                            item.GetDamageDice() + item.GetDamageMod()));
            break;
        default:
            break;
    }
    if (item.isPotion() && item.potionPower)
        lines.push_back(fmt::format("{}: {}", localization->str(LSTR_POWER), item.potionPower));
    else if (item.isReagent())
        lines.push_back(fmt::format("{}: {}", localization->str(LSTR_POWER), item.GetReagentPower()));
    else if (item.standardEnchantment)
        lines.push_back(fmt::format("{}: {} +{}", localization->str(LSTR_SPECIAL),
                                    pItemTable->standardEnchantments[*item.standardEnchantment].attributeName,
                                    item.standardEnchantmentStrength));
    else if (item.specialEnchantment != ITEM_ENCHANTMENT_NULL)
        lines.push_back(fmt::format("{}: {}", localization->str(LSTR_SPECIAL),
                                    pItemTable->specialEnchantments[item.specialEnchantment].description));
    else if (item.isWand())
        lines.push_back(fmt::sprintf(localization->str(LSTR_FMT_S_U_OUT_OF_U),
                                      localization->str(LSTR_CHARGES), item.numCharges, item.maxCharges));
    lines.push_back(fmt::format("{}: {}", localization->str(LSTR_VALUE), item.GetValue()));
    return lines;
}

Item rollClickedItem(ItemTreasureLevel level, RandomItemType type) {
    if (engine->gameTitle() == GameTitle::MM6)
        return mm6::rollFortuneItem(level, type);
    MersenneTwisterRandomEngine seeded;
    seeded.seed(grng->random(INT_MAX) + 1);
    RandomEngine *previous = grng;
    auto generatedBefore = pParty->isArtifactGenerated;
    auto collectedBefore = pParty->isArtifactCollected;
    bool initializedBefore = pParty->artifactCollectionInitialized;
    uint8_t versionBefore = pParty->artifactCollectionVersion;
    Item item;
    grng = &seeded;
    try {
        pItemTable->generateItem(level, type, &item);
    } catch (...) {
        grng = previous;
        pParty->isArtifactGenerated = generatedBefore;
        pParty->isArtifactCollected = collectedBefore;
        pParty->artifactCollectionInitialized = initializedBefore;
        pParty->artifactCollectionVersion = versionBefore;
        throw;
    }
    grng = previous;
    pParty->isArtifactGenerated = generatedBefore;
    pParty->isArtifactCollected = collectedBefore;
    pParty->artifactCollectionInitialized = initializedBefore;
    pParty->artifactCollectionVersion = versionBefore;
    return item;
}

void openNextClickedReward();
}  // namespace

GUIWindow_MonsterLoot::GUIWindow_MonsterLoot(int actorId) :
    GUIWindow(WINDOW_MONSTER_LOOT, {0, 0}, render->GetRenderDimensions()), _actorId(actorId) {
    if (engine->gameTitle() == GameTitle::MM8) {
        _mm8Receipt = mm8::prepareCorpseFortune(actorId);
        _offer = mm8::fortuneOffer(_mm8Receipt);
    } else {
        _offer = pActors[_actorId].rollRerollLoot();
    }
    initializeControls();
}

GUIWindow_MonsterLoot::GUIWindow_MonsterLoot(std::string mm8Receipt) :
    GUIWindow(WINDOW_MONSTER_LOOT, {0, 0}, render->GetRenderDimensions()), _mm8Receipt(std::move(mm8Receipt)), _actorId(-1) {
    const auto &receipt = pParty->mm8Fortune.offers.at(_mm8Receipt);
    _kind = receipt.kind == mm8::FortuneSource::Corpse ? Kind::Monster :
            receipt.kind == mm8::FortuneSource::PaidService ? Kind::Ore : Kind::Clicked;
    if (_kind == Kind::Monster)
        _actorId = Pid::fromPacked(receipt.objectPid).id();
    _offer = mm8::fortuneOffer(_mm8Receipt);
    initializeControls();
}

GUIWindow_MonsterLoot::GUIWindow_MonsterLoot(ItemTreasureLevel level, RandomItemType type, Item firstItem) :
    GUIWindow_MonsterLoot(level, type, firstItem, Kind::Clicked) {}

GUIWindow_MonsterLoot::GUIWindow_MonsterLoot(ItemTreasureLevel level, RandomItemType type, Item firstItem,
                                            Kind kind) :
    GUIWindow(WINDOW_MONSTER_LOOT, {0, 0}, render->GetRenderDimensions()), _actorId(-1),
    _treasureLevel(level), _treasureType(type), _kind(kind) {
    _offer.item = firstItem;
    initializeControls();
}

GUIWindow_MonsterLoot::GUIWindow_MonsterLoot(std::vector<Item> shelfItems, Item firstItem, std::optional<int> recipient) :
    GUIWindow_MonsterLoot(ITEM_TREASURE_LEVEL_INVALID, RANDOM_ITEM_ANY, firstItem) {
    _shelfItems = std::move(shelfItems);
    _bookshelfRecipient = recipient;
}

GUIWindow_MonsterLoot::GUIWindow_MonsterLoot(HouseId bountyHall) :
    GUIWindow(WINDOW_MONSTER_LOOT, {0, 0}, render->GetRenderDimensions()), _actorId(-1),
    _kind(Kind::Bounty), _bountyHall(bountyHall) {
    initializeControls();
}

GUIWindow_MonsterLoot::GUIWindow_MonsterLoot(size_t mm8Board, bool npc) :
    GUIWindow(WINDOW_MONSTER_LOOT, {0, 0}, render->GetRenderDimensions()), _actorId(-1), _kind(Kind::Bounty),
    _mm8BountyBoard(mm8Board), _mm8BountyNpc(npc), _mm8BountyQuote(pParty->mm8BountyBoards.at(mm8Board)),
    _mm8BountySession(mm8SessionBackingGeneration()) {
    initializeControls();
}

GUIWindow_MonsterLoot::GUIWindow_MonsterLoot(int characterIndex, int inventoryIndex, Mastery mastery) :
    GUIWindow(WINDOW_MONSTER_LOOT, {0, 0}, render->GetRenderDimensions()), _actorId(-1),
    _kind(Kind::Enchantment), _characterIndex(characterIndex), _inventoryIndex(inventoryIndex), _mastery(mastery) {
    InventoryEntry entry = pParty->pCharacters[characterIndex].inventory.entry(inventoryIndex);
    _offer.item = *entry.get();
    _enchantedItemId = _offer.item.itemId;
    if (engine->gameTitle() == GameTitle::MM8) {
        _mm8EnchantmentSession = mm8SessionBackingGeneration();
        _mm8EnchantmentInstance = pParty->pCharacters.mm8BindingForRoster(pParty->pCharacters.rosterIdAt(characterIndex)).instanceId;
        _mm8EnchantedItem = mm8EnchantmentRecord(_offer.item);
    }
    initializeControls();
}

GUIWindow_MonsterLoot::GUIWindow_MonsterLoot(int characterIndex, Item horseshoe) :
    GUIWindow(WINDOW_MONSTER_LOOT, {0, 0}, render->GetRenderDimensions()), _actorId(-1),
    _kind(Kind::Horseshoe), _characterIndex(characterIndex) {
    _offer.item = horseshoe;
    if (engine->gameTitle() == GameTitle::MM8) {
        _mm8HorseshoeItem = captureMM8ItemFields(horseshoe, mm8::liveItemDefinition(horseshoe.itemId));
        _mm8HorseshoeSession = mm8SessionBackingGeneration();
        _mm8HorseshoeInstance = pParty->pCharacters.mm8BindingForRoster(pParty->pCharacters.rosterIdAt(characterIndex)).instanceId;
        _mm8HorseshoeName = pParty->pCharacters[characterIndex].name;
        _mm8HorseshoeMap = pMapTable->pInfos[engine->_currentLoadedMapId].fileName;
    }
    initializeControls();
}

void GUIWindow_MonsterLoot::initializeControls() {
    _timerWasPaused = gameTimer->isPaused();
    _previousScreen = current_screen_type;
    if (_kind == Kind::Horseshoe) {
        if (engine->gameTitle() == GameTitle::MM8) {
            for (int points = 2; points <= 10; ++points)
                createMM8DialogueButton(this, fmt::format("Horseshoe_Points{}", points), mm8HorseshoeChoiceRect(points),
                                        UIMSG_HORSESHOE_ChooseSkillPoints, points, INPUT_ACTION_INVALID,
                                        fmt::format("Gain {} skill points", points));
            createMM8DialogueButton(this, "Horseshoe_Cancel", mm8FortuneCloseRect, UIMSG_Escape, 0,
                                    INPUT_ACTION_INVALID, "Keep horseshoe");
        } else {
            for (int points = 2; points <= 10; ++points) {
                const int index = points - 2;
                CreateButton(fmt::format("Horseshoe_Points{}", points), {190 + index % 3 * 88, 176 + index / 3 * 40},
                             {82, 32}, BUTTON_TYPE_NORMAL, 0, UIMSG_HORSESHOE_ChooseSkillPoints, points,
                             INPUT_ACTION_INVALID, fmt::format("Gain {} skill points", points));
            }
            CreateButton("Horseshoe_Cancel", {275, 310}, {90, 28}, BUTTON_TYPE_NORMAL, 0,
                         UIMSG_Escape, 0, INPUT_ACTION_INVALID, "Keep horseshoe");
        }
        current_screen_type = SCREEN_MONSTER_LOOT;
        gameTimer->setPaused(true);
        return;
    }
    if (engine->gameTitle() == GameTitle::MM8) {
        createMM8DialogueButton(this, "MonsterLoot_Reroll", mm8FortuneRerollRect, UIMSG_MONSTER_LOOT_Reroll, 0,
                                INPUT_ACTION_INVALID, "Reroll fortune");
        createMM8DialogueButton(this, "MonsterLoot_Take", mm8FortuneTakeRect, UIMSG_MONSTER_LOOT_Take, 0,
                                INPUT_ACTION_INVALID, _kind == Kind::Bounty || _kind == Kind::Enchantment ? "Keep this result" : "Take this loot");
        createMM8DialogueButton(this, "MonsterLoot_Close", mm8FortuneCloseRect, UIMSG_Escape, 0,
                                INPUT_ACTION_INVALID, _kind == Kind::Monster || _kind == Kind::Clicked ? "Leave loot" : "Keep result and close");
    } else {
        CreateButton("MonsterLoot_Reroll", {180, 365}, {112, 30}, BUTTON_TYPE_NORMAL, 0,
                     UIMSG_MONSTER_LOOT_Reroll, 0, INPUT_ACTION_INVALID, "Reroll fortune");
        CreateButton("MonsterLoot_Take", {345, 365}, {112, 30}, BUTTON_TYPE_NORMAL, 0,
                     UIMSG_MONSTER_LOOT_Take, 0, INPUT_ACTION_INVALID,
                     _kind == Kind::Bounty || _kind == Kind::Enchantment ? "Keep this result" : "Take this loot");
        CreateButton("MonsterLoot_Close", {500, 46}, {28, 28}, BUTTON_TYPE_NORMAL, 0,
                     UIMSG_Escape, 0, INPUT_ACTION_INVALID,
                     _kind == Kind::Monster || _kind == Kind::Clicked ? "Leave loot" : "Keep result and close");
    }
    current_screen_type = SCREEN_MONSTER_LOOT;
    gameTimer->setPaused(true);
}

void GUIWindow_MonsterLoot::Update() {
    if (engine->gameTitle() == GameTitle::MM8) {
        drawMM8();
        return;
    }
    if (engine->gameTitle() != GameTitle::MM7)
        render->EndTextNew(); // MM6's status line and house text lie under the frame, and queued text draws after quads.
    if (_kind == Kind::Horseshoe) {
        DrawPopupWindow(172, 92, 296, 264);
        DrawTitleText(assets->pFontArrus.get(), 0, 110, colorTable.PaleCanary, "Horseshoe", 0, {172, 0, 296, 480});
        DrawTitleText(assets->pFontLucida.get(), 0, 140, colorTable.White,
                      pParty->pCharacters[_characterIndex].name, 0, {172, 0, 296, 480});
        for (int points = 2; points <= 10; ++points) {
            const int index = points - 2;
            const Pointi position(190 + index % 3 * 88, 176 + index / 3 * 40);
            render->FillRect({position, Sizei(82, 32)}, colorTable.Tacha);
            render->FillRect({position + Pointi(2, 2), Sizei(78, 28)}, colorTable.CarnabyTan);
            render->FillRect({position + Pointi(4, 4), Sizei(74, 24)}, colorTable.Cioccolato);
            const std::string label = fmt::format("+{}", points);
            DrawText(assets->pFontLucida.get(), position + Pointi(4 + assets->pFontLucida->AlignText_Center(74, label), 8),
                     colorTable.PaleCanary, label, frameRect);
        }
        DrawText(assets->pFontSmallnum.get(), {251, 294}, colorTable.White, "Choose skill points", frameRect);
        render->FillRect({275, 310, 90, 28}, colorTable.Tacha);
        render->FillRect({277, 312, 86, 24}, colorTable.Cioccolato);
        DrawText(assets->pFontLucida.get(), {279 + assets->pFontLucida->AlignText_Center(82, "Cancel"), 316},
                 colorTable.PaleCanary, "Cancel", frameRect);
        return;
    }
    DrawPopupWindow(95, 35, 450, 380);
    if (_kind == Kind::Bounty) {
        MonsterId monster = _mm8BountyBoard >= 0 ? pParty->mm8BountyBoards.at(_mm8BountyBoard).target : pParty->monster_id_for_hunting[_bountyHall];
        if (monster != MONSTER_INVALID) {
            DrawText(assets->pFontArrus.get(), {125, 58}, colorTable.PaleCanary, "Bounty hunt", frameRect);
            DrawText(assets->pFontArrus.get(), {125, 135}, colorTable.PaleCanary,
                     pMonsterStats->infos[monster].name, frameRect);
            DrawText(assets->pFontLucida.get(), {125, 181}, colorTable.PaleCanary,
                     fmt::format("Level: {}", pMonsterStats->infos[monster].level), frameRect);
            DrawText(assets->pFontLucida.get(), {125, 214}, colorTable.PaleCanary,
                     fmt::format("Reward: {} gold", (_mm8BountyBoard >= 0 ? mm8::bountyRules().rewardMultiplier : 100) * pMonsterStats->infos[monster].level), frameRect);
        }
    } else if (_offer.item.itemId != ITEM_NULL) {
        const Item &item = _offer.item;
        const ItemData &data = pItemTable->items[item.itemId];
        render->DrawQuad2D(assets->getIcon(item.GetIconName()), {440, 140});

        const Recti detailsRect(125, 178, 290, 166);
        int y = 0;
        for (const std::string &line : itemStatLines(item)) {
            DrawText(assets->pFontComic.get(), {1, y}, colorTable.PaleCanary,
                     assets->pFontComic->WrapText(line, detailsRect.w, 1), detailsRect, 344);
            y += assets->pFontComic->CalcTextHeight(line, detailsRect.w, 1) + 4;
        }
        if (!data.description.empty()) {
            y += 7;
            DrawText(assets->pFontSmallnum.get(), {1, y}, colorTable.White,
                     assets->pFontSmallnum->WrapText(data.description, detailsRect.w, 1), detailsRect, 344);
        }
        // Flush the bounded details before drawing the unbounded header and controls.
        render->DrawTwodVerts();
    }
    if (_kind != Kind::Bounty) {
        std::string title = _kind == Kind::Monster ? pActors[_actorId].GetDisplayName() :
                            _kind == Kind::Ore ? (engine->gameTitle() == GameTitle::MM6 ? "Circus prize trade" : "Ore smith result") :
                            _kind == Kind::Enchantment ? "Enchanted weapon" : "Found item";
        DrawText(assets->pFontArrus.get(), {125, 58}, colorTable.PaleCanary, title, frameRect);
        if (_kind == Kind::Monster)
            DrawText(assets->pFontLucida.get(), {125, 97}, colorTable.PaleCanary,
                     _offer.gold ? "Gold: " + std::to_string(engine->gameTitle() == GameTitle::MM8 ? mm8::currencyBalance(_offer.gold) : _offer.gold) : "No gold", frameRect);
        if (_offer.item.itemId == ITEM_NULL)
            DrawText(assets->pFontLucida.get(), {125, 135}, colorTable.PaleCanary, "No item", frameRect);
        else
            DrawText(assets->pFontArrus.get(), {125, 135}, colorTable.PaleCanary,
                     _offer.item.GetIdentifiedName(), frameRect);
    }
    render->FillRect({180, 365, 112, 30}, colorTable.Tacha);
    render->FillRect({182, 367, 108, 26}, colorTable.CarnabyTan);
    render->FillRect({184, 369, 104, 22}, colorTable.Cioccolato);
    DrawText(assets->pFontLucida.get(),
             {184 + assets->pFontLucida->AlignText_Center(104, "Reroll"), 371},
             colorTable.PaleCanary, "Reroll", frameRect);
    render->FillRect({345, 365, 112, 30}, colorTable.Tacha);
    render->FillRect({347, 367, 108, 26}, colorTable.CarnabyTan);
    render->FillRect({349, 369, 104, 22}, colorTable.Cioccolato);
    const std::string acceptLabel = _kind == Kind::Bounty || _kind == Kind::Enchantment ? "Keep" : "Take";
    DrawText(assets->pFontLucida.get(),
             {349 + assets->pFontLucida->AlignText_Center(104, acceptLabel), 371},
             colorTable.PaleCanary, acceptLabel, frameRect);
    DrawText(assets->pFontLucida.get(), {510, 55}, colorTable.PaleCanary, "X", frameRect);
}

void GUIWindow_MonsterLoot::drawMM8() {
    // Use MM8's normal upper inventory canvas and right panel; keep the five-person party bar visible.
    render->EndTextNew();
    render->DrawQuad2D(assets->getIcon("topbar2"), {0, 0});
    render->DrawQuad2D(assets->getIcon("ib-8pxbar"), {0, 23});
    render->DrawQuad2D(assets->getIcon("leather"), {8, 23});
    render->DrawQuad2D(assets->getIcon("ib-mb-A"), {469, 0});
    const Recti content(24, 35, 424, 308);
    if (_kind == Kind::Horseshoe) {
        DrawText(assets->pFontArrus.get(), {0, 0}, colorTable.PaleCanary, "Horseshoe", content);
        DrawText(assets->pFontLucida.get(), {0, 32}, colorTable.White, _mm8HorseshoeName, content);
        DrawText(assets->pFontLucida.get(), {0, 64}, colorTable.White, "Choose skill points", content);
        for (int points = 2; points <= 10; ++points)
            drawMM8DialogueButton(mm8HorseshoeChoiceRect(points), std::to_string(points));
        drawMM8DialogueButton(mm8FortuneCloseRect, localization->str(LSTR_EXIT_DIALOGUE));
        return;
    }
    render->SetUIClipRect(content);
    if (_kind == Kind::Bounty) {
        const MonsterId monster = _mm8BountyBoard >= 0 ? pParty->mm8BountyBoards.at(_mm8BountyBoard).target :
            pParty->monster_id_for_hunting[_bountyHall];
        DrawText(assets->pFontArrus.get(), {0, 0}, colorTable.PaleCanary, "Bounty hunt", content);
        if (monster != MONSTER_INVALID) {
            DrawText(assets->pFontArrus.get(), {0, 45}, colorTable.PaleCanary, pMonsterStats->infos[monster].name, content);
            DrawText(assets->pFontLucida.get(), {0, 85}, colorTable.White,
                     fmt::format("Level: {}", pMonsterStats->infos[monster].level), content);
            DrawText(assets->pFontLucida.get(), {0, 115}, colorTable.White,
                     fmt::format("Reward: {} gold", mm8::bountyRules().rewardMultiplier * pMonsterStats->infos[monster].level), content);
        }
    } else {
        const std::string title = _kind == Kind::Monster ? pActors[_actorId].GetDisplayName() :
            _kind == Kind::Ore ? "Trade result" : _kind == Kind::Enchantment ? "Enchanted weapon" : "Found item";
        DrawText(assets->pFontArrus.get(), {0, 0}, colorTable.PaleCanary, title, content);
        if (_kind == Kind::Monster)
            DrawText(assets->pFontLucida.get(), {0, 32}, colorTable.White,
                     _offer.gold ? fmt::format("Gold: {}", mm8::currencyBalance(_offer.gold)) : "No gold", content);
        const Item &item = _offer.item;
        DrawText(assets->pFontArrus.get(), {0, 64}, colorTable.PaleCanary,
                 item.itemId == ITEM_NULL ? "No item" : item.GetIdentifiedName(), content);
        if (item.itemId != ITEM_NULL) {
            const Recti details(24, 135, 424, 208);
            int y = 0;
            for (const std::string &line : itemStatLines(item)) {
                DrawText(assets->pFontComic.get(), {0, y}, colorTable.PaleCanary,
                         assets->pFontComic->WrapText(line, details.w, 0), details, 343);
                y += assets->pFontComic->CalcTextHeight(line, details.w, 0) + 4;
            }
            const std::string &description = pItemTable->items[item.itemId].description;
            if (!description.empty())
                DrawText(assets->pFontSmallnum.get(), {0, y + 7}, colorTable.White,
                         assets->pFontSmallnum->WrapText(description, details.w, 0), details, 343);
        }
    }
    render->EndTextNew();
    render->ResetUIClipRect();
    if (_kind != Kind::Bounty && _offer.item.itemId != ITEM_NULL) {
        const Recti preview(482, 38, 144, 190);
        GraphicsImage *icon = assets->getIcon(_offer.item.GetIconName());
        render->SetUIClipRect(preview);
        render->DrawQuad2D(icon, {preview.x + (preview.w - icon->width()) / 2, preview.y + (preview.h - icon->height()) / 2});
        render->DrawTwodVerts();
        render->ResetUIClipRect();
    }
    drawMM8DialogueButton(mm8FortuneRerollRect, "Reroll");
    drawMM8DialogueButton(mm8FortuneTakeRect, _kind == Kind::Bounty || _kind == Kind::Enchantment ? "Keep" : "Take");
    drawMM8DialogueButton(mm8FortuneCloseRect, localization->str(LSTR_EXIT_DIALOGUE));
}

void GUIWindow_MonsterLoot::reroll() {
    if (!_mm8Receipt.empty()) {
        if (mm8::rerollFortuneOffer(_mm8Receipt))
            _offer = mm8::fortuneOffer(_mm8Receipt);
        return;
    }
    switch (_kind) {
        case Kind::Horseshoe:
            return;
        case Kind::Clicked:
        case Kind::Ore:
            _offer.item = _shelfItems.empty() ? rollClickedItem(_treasureLevel, _treasureType) : grng->randomSample(_shelfItems);
            break;
        case Kind::Monster:
            _offer = pActors[_actorId].rollRerollLoot();
            break;
        case Kind::Bounty:
            if (_mm8BountyBoard >= 0) {
                const auto &board = pParty->mm8BountyBoards.at(_mm8BountyBoard);
                if (engine->gameTitle() != GameTitle::MM8 || !otherLootRerollSwitchedOn() ||
                    _mm8BountySession != mm8SessionBackingGeneration() || !_mm8BountyQuote || board != *_mm8BountyQuote)
                    break;
                auto reply = mm8::openBounty(pParty, _mm8BountyBoard, _mm8BountyNpc, true);
                if (reply.text.empty())
                    break;
                _mm8BountyQuote = pParty->mm8BountyBoards.at(_mm8BountyBoard);
                if (_mm8BountyNpc)
                    current_npc_text = std::move(reply.text);
                else if (auto *hall = dynamic_cast<GUIWindow_TownHall *>(window_SpeakInHouse.get()))
                    hall->refreshBountyPreview();
                break;
            }
            if (engine->gameTitle() == GameTitle::MM6) {
                if (GUIWindow_MM6House *house = mm6HouseWindow())
                    house->rerollBounty();
                break;
            }
            pParty->monster_id_for_hunting[_bountyHall] = GUIWindow_TownHall::randomMonsterForHunting(_bountyHall);
            if (auto *hall = dynamic_cast<GUIWindow_TownHall *>(window_SpeakInHouse.get()))
                hall->refreshBountyPreview();
            break;
        case Kind::Enchantment: {
            InventoryEntry entry;
            if (_mm8EnchantedItem) {
                if (engine->gameTitle() != GameTitle::MM8 || _mm8EnchantmentSession != mm8SessionBackingGeneration() ||
                    !otherLootRerollSwitchedOn())
                    break;
                const auto roster = pParty->pCharacters.mm8RosterForInstance(_mm8EnchantmentInstance);
                if (!roster || !pParty->pCharacters.activeIndexForRoster(*roster))
                    break;
                entry = pParty->pCharacters.rosterAt(*roster).inventory.entry(_inventoryIndex);
                if (!entry || entry->itemId != _enchantedItemId || mm8EnchantmentRecord(*entry.get()) != *_mm8EnchantedItem)
                    break;
            } else {
                entry = pParty->pCharacters[_characterIndex].inventory.entry(_inventoryIndex);
                if (!entry || entry->itemId != _enchantedItemId)
                    break;
            }
            ItemEnchantment enchantment = rollWeaponSpellEnchantment(entry->type(), _mastery);
            if (enchantment != ITEM_ENCHANTMENT_NULL) {
                if (_mm8EnchantedItem) {
                    Item next = *entry.get();
                    next.specialEnchantment = enchantment;
                    const auto nextRecord = mm8EnchantmentRecord(next);
                    entry->specialEnchantment = enchantment;
                    _offer.item = std::move(next);
                    _mm8EnchantedItem = nextRecord;
                } else {
                    entry->specialEnchantment = enchantment;
                    _offer.item = *entry.get();
                }
            }
            break;
        }
    }
}

ItemEnchantment rollWeaponSpellEnchantment(ItemType itemType, Mastery mastery) {
    if (!isWeapon(itemType) || (mastery != MASTERY_MASTER && mastery != MASTERY_GRANDMASTER))
        return ITEM_ENCHANTMENT_NULL;
    if (engine->gameTitle() == GameTitle::MM8)
        return mm8::rollWeaponEnchantment(itemType);
    int totalWeight = 0;
    for (ItemEnchantment enchantment : pItemTable->specialEnchantments.indices()) {
        const auto &data = pItemTable->specialEnchantments[enchantment];
        if (data.description.empty() || data.enchantmentLevel == 3 ||
            (mastery == MASTERY_MASTER && data.enchantmentLevel != 0))
            continue;
        totalWeight += data.chanceByItemType[itemType];
    }
    if (!totalWeight)
        return ITEM_ENCHANTMENT_NULL;
    int choice = grng->random(totalWeight);
    for (ItemEnchantment enchantment : pItemTable->specialEnchantments.indices()) {
        const auto &data = pItemTable->specialEnchantments[enchantment];
        if (data.description.empty() || data.enchantmentLevel == 3 ||
            (mastery == MASTERY_MASTER && data.enchantmentLevel != 0))
            continue;
        choice -= data.chanceByItemType[itemType];
        if (choice < 0)
            return enchantment;
    }
    return ITEM_ENCHANTMENT_NULL;
}

void openMonsterLootPopup(int actorId) {
    if (!lootPopup && actorId >= 0 && actorId < static_cast<int>(pActors.size()))
        lootPopup = std::make_unique<GUIWindow_MonsterLoot>(actorId);
}

void rerollMonsterLootPopup() {
    if (lootPopup && current_screen_type == SCREEN_MONSTER_LOOT)
        lootPopup->reroll();
}

void takeMonsterLootPopup() {
    if (!lootPopup || current_screen_type != SCREEN_MONSTER_LOOT)
        return;
    if (!lootPopup->mm8ReceiptKey().empty()) {
        if (!mm8::takeFortuneOffer(lootPopup->mm8ReceiptKey()))
            return;
        auto remaining = std::exchange(clickedRewards, {});
        closeMonsterLootPopup();
        clickedRewards = std::move(remaining);
        openNextClickedReward();
        return;
    }
    if (lootPopup->kind() == GUIWindow_MonsterLoot::Kind::Horseshoe)
        return;
    int actorId = lootPopup->actorId();
    GUIWindow_MonsterLoot::Kind kind = lootPopup->kind();
    MonsterLootOffer offer = lootPopup->offer();
    std::optional<int> recipient = lootPopup->bookshelfRecipient();
    auto remaining = kind == GUIWindow_MonsterLoot::Kind::Clicked ?
                     std::exchange(clickedRewards, {}) : std::vector<ClickedLootReward>();
    closeMonsterLootPopup();
    if (kind == GUIWindow_MonsterLoot::Kind::Ore || kind == GUIWindow_MonsterLoot::Kind::Bounty ||
        kind == GUIWindow_MonsterLoot::Kind::Enchantment)
        return;
    if (kind == GUIWindow_MonsterLoot::Kind::Clicked) {
        if (offer.item.itemId != ITEM_NULL && engine->gameTitle() == GameTitle::MM6) {
            if (recipient)
                mm6::takeFortuneItem(offer.item, *recipient);
            else
                mm6::takeFortuneItem(offer.item);
        } else if (offer.item.itemId != ITEM_NULL) {
            if (isSpawnableArtifact(offer.item.itemId))
                pParty->isArtifactGenerated[offer.item.itemId] = true;
            pParty->setHoldingItem(offer.item);
        }
        clickedRewards = std::move(remaining);
        openNextClickedReward();
        return;
    }
    if (actorId >= 0 && actorId < static_cast<int>(pActors.size()))
        pActors[actorId].takeRerollLoot(offer);
}

std::optional<int> GUIWindow_MonsterLoot::mm8HorseshoeRecipient() const {
    if (_kind != Kind::Horseshoe || engine->gameTitle() != GameTitle::MM8 ||
        !mm8::mods::horseshoeSkillPointChoiceEnabled(engine->gameTitle()) ||
        _mm8HorseshoeSession != mm8SessionBackingGeneration() ||
        _mm8HorseshoeMap != pMapTable->pInfos[engine->_currentLoadedMapId].fileName ||
        pParty->pPickedItem.itemId != static_cast<ItemId>(656) ||
        !_mm8HorseshoeItem ||
        captureMM8ItemFields(pParty->pPickedItem, mm8::liveItemDefinition(pParty->pPickedItem.itemId)) != *_mm8HorseshoeItem)
        return std::nullopt;
    for (size_t slot = 0; slot < pParty->pCharacters.size(); ++slot)
        if (_mm8HorseshoeInstance == pParty->pCharacters.mm8BindingForRoster(pParty->pCharacters.rosterIdAt(slot)).instanceId)
            return static_cast<int>(slot);
    return std::nullopt;
}

void openMM8HorseshoeSkillPointsPopup(int characterIndex) {
    if (!lootPopup && engine->gameTitle() == GameTitle::MM8 &&
        mm8::mods::horseshoeSkillPointChoiceEnabled(engine->gameTitle()) &&
        characterIndex >= 0 && characterIndex < static_cast<int>(pParty->pCharacters.size()) &&
        pParty->pPickedItem.itemId == static_cast<ItemId>(656))
        lootPopup = std::make_unique<GUIWindow_MonsterLoot>(characterIndex, pParty->pPickedItem);
}

void chooseMM8HorseshoeSkillPoints(int skillPoints) {
    if (!lootPopup || current_screen_type != SCREEN_MONSTER_LOOT ||
        lootPopup->kind() != GUIWindow_MonsterLoot::Kind::Horseshoe || skillPoints < 2 || skillPoints > 10)
        return;
    const std::optional<int> recipient = lootPopup->mm8HorseshoeRecipient();
    if (!recipient) {
        closeMonsterLootPopup();
        return;
    }
    Character &target = pParty->pCharacters[*recipient];
    if (target.uSkillPoints < 0 || target.uSkillPoints > INT_MAX - skillPoints)
        return;
    closeMonsterLootPopup();
    target.uSkillPoints += skillPoints;
    pParty->takeHoldingItem();
    EngineIocContainer::ResolveSpellFxRenderer()->SetPlayerBuffAnim(SPELL_QUEST_COMPLETED, *recipient);
    pAudioPlayer->playUISound(INTERFACE_SOUND_QUEST);
    engine->_statusBar->setEvent(fmt::format("+{} {}", skillPoints, localization->str(LSTR_SKILL_POINTS)));
}

void closeMonsterLootPopup() {
    const bool clicked = lootPopup && lootPopup->isClickedLoot();
    if (lootPopup && lootPopup->mm8ReceiptKey().empty() && lootPopup->kind() == GUIWindow_MonsterLoot::Kind::Ore && engine->gameTitle() == GameTitle::MM6) {
        mm6::takeFortuneItem(lootPopup->offer().item);
    } else if (lootPopup && lootPopup->mm8ReceiptKey().empty() && lootPopup->kind() == GUIWindow_MonsterLoot::Kind::Ore) {
        if (isSpawnableArtifact(lootPopup->offer().item.itemId))
            pParty->isArtifactGenerated[lootPopup->offer().item.itemId] = true;
        pParty->setHoldingItem(lootPopup->offer().item);
    }
    bool timerWasPaused = lootPopup && lootPopup->timerWasPaused();
    ScreenType previousScreen = lootPopup ? lootPopup->previousScreen() : SCREEN_GAME;
    lootPopup.reset();
    if (current_screen_type == SCREEN_MONSTER_LOOT) {
        current_screen_type = previousScreen;
        gameTimer->setPaused(timerWasPaused);
    }
    if (clicked)
        openNextClickedReward();
}

void discardMonsterLootPopup() {
    clickedRewards.clear();
    pendingEnchant.reset();
    lootPopup.reset();
}

bool monsterLootPopupOpen() {
    return lootPopup != nullptr;
}

void openHorseshoeSkillPointsPopup(int characterIndex) {
    if (!lootPopup && horseshoe::skillPointChoiceEnabled(engine->gameTitle()) &&
        characterIndex >= 0 && characterIndex < pParty->pCharacters.size() &&
        pParty->pPickedItem.itemId == horseshoe::itemForTitle(engine->gameTitle()))
        lootPopup = std::make_unique<GUIWindow_MonsterLoot>(characterIndex, pParty->pPickedItem);
}

void chooseHorseshoeSkillPoints(int skillPoints) {
    if (!lootPopup || current_screen_type != SCREEN_MONSTER_LOOT ||
        lootPopup->kind() != GUIWindow_MonsterLoot::Kind::Horseshoe || skillPoints < 2 || skillPoints > 10)
        return;
    const int characterIndex = lootPopup->characterIndex();
    const bool sameItem = pParty->pPickedItem.itemId == lootPopup->offer().item.itemId;
    closeMonsterLootPopup();
    if (sameItem && characterIndex >= 0 && characterIndex < pParty->pCharacters.size())
        pParty->pCharacters[characterIndex].useHorseshoe(skillPoints);
}

namespace {
void openNextClickedReward() {
    if (clickedRewards.empty())
        return;
    ClickedLootReward reward = clickedRewards.front();
    clickedRewards.erase(clickedRewards.begin());
    if (!reward.mm8Receipt.empty())
        lootPopup = std::make_unique<GUIWindow_MonsterLoot>(std::move(reward.mm8Receipt));
    else if (reward.shelfItems.empty())
        lootPopup = std::make_unique<GUIWindow_MonsterLoot>(reward.level, reward.type, reward.item);
    else
        lootPopup = std::make_unique<GUIWindow_MonsterLoot>(std::move(reward.shelfItems), reward.item, reward.recipient);
}
} // namespace

void beginClickedLootCapture() {
    capturingClickedLoot = otherLootRerollSwitchedOn() && current_screen_type == SCREEN_GAME && !lootPopup;
    clickedRewards.clear();
}

void finishClickedLootCapture() {
    capturingClickedLoot = false;
    openNextClickedReward();
}

bool clickedLootCaptureActive() {
    return capturingClickedLoot;
}

void queueMM8ClickedLoot(const std::string &key) {
    clickedRewards.push_back({ITEM_TREASURE_LEVEL_INVALID, RANDOM_ITEM_ANY, {}, {}, {}, key});
}

void openMM8FortuneReceipt(const std::string &key) {
    const auto found = pParty->mm8Fortune.offers.find(key);
    if (!lootPopup && found != pParty->mm8Fortune.offers.end() && !found->second.consumed)
        lootPopup = std::make_unique<GUIWindow_MonsterLoot>(key);
}

bool captureClickedRandomLoot(ItemTreasureLevel level, RandomItemType type) {
    if (!capturingClickedLoot || level == ITEM_TREASURE_LEVEL_INVALID)
        return false;
    clickedRewards.push_back({level, type, rollClickedItem(level, type), {}, {}});
    return true;
}

bool captureClickedBookshelfLoot(std::span<const ItemId> choices, std::function<int()> selectRecipient) {
    if (!capturingClickedLoot || choices.empty())
        return false;
    std::vector<Item> shelfItems;
    for (ItemId id : choices) {
        Item item;
        if (id != ITEM_NULL) {
            if (engine->gameTitle() == GameTitle::MM6) {
                item = mm6::makeEventItem(17, std::to_underlying(id));
            } else {
                item.itemId = id;
                item.SetIdentified();
                item.postGenerate(ITEM_SOURCE_SCRIPT);
            }
        }
        shelfItems.push_back(item);
    }
    Item first = grng->randomSample(shelfItems);
    std::optional<int> recipient;
    if (first.itemId != ITEM_NULL && selectRecipient)
        recipient = selectRecipient();
    clickedRewards.push_back({ITEM_TREASURE_LEVEL_INVALID, RANDOM_ITEM_ANY, first, std::move(shelfItems), recipient});
    return true;
}

bool fortunesTurnSwitchedOn() {
    if (engine && engine->gameTitle() == GameTitle::MM6)
        return mm6::fortunesTurnOn();
    if (engine && engine->gameTitle() == GameTitle::MM8)
        return mm8::mods::monsterLootRerollEnabled(engine->gameTitle()) && engine->config->gameplay.MM8MonsterLootRerollInGame.value();
    return engine && mm7::mods::monsterLootRerollEnabled(engine->gameTitle()) &&
           engine->config->gameplay.MonsterLootRerollInGame.value();
}

bool otherLootRerollSwitchedOn() {
    if (!engine)
        return false;
    if (engine->gameTitle() == GameTitle::MM6)
        return mm6::mods::monsterLootRerollEnabled(engine->gameTitle()) && engine->config->gameplay.MM6OtherLootRerollInGame.value();
    if (engine->gameTitle() == GameTitle::MM8)
        return mm8::mods::monsterLootRerollEnabled(engine->gameTitle()) && engine->config->gameplay.MM8OtherLootRerollInGame.value();
    return mm7::mods::monsterLootRerollEnabled(engine->gameTitle()) && engine->config->gameplay.OtherLootRerollInGame.value();
}

void updateFortunesTurnToggles() {
    const GameTitle title = engine->gameTitle();
    const bool monsters = title == GameTitle::MM6 ? mm6::mods::monsterLootRerollEnabled(title) :
        title == GameTitle::MM8 ? mm8::mods::monsterLootRerollEnabled(title) : mm7::mods::monsterLootRerollEnabled(title);
    const bool others = title == GameTitle::MM6 ? mm6::mods::chestRerollEnabled(title) :
        title == GameTitle::MM8 ? mm8::mods::chestRerollEnabled(title) : mm7::mods::chestRerollEnabled(title);
    const bool monsterState = title == GameTitle::MM6 ? engine->config->gameplay.MM6MonsterLootRerollInGame.value() :
        title == GameTitle::MM8 ? engine->config->gameplay.MM8MonsterLootRerollInGame.value() : engine->config->gameplay.MonsterLootRerollInGame.value();
    const bool otherState = title == GameTitle::MM6 ? engine->config->gameplay.MM6OtherLootRerollInGame.value() :
        title == GameTitle::MM8 ? engine->config->gameplay.MM8OtherLootRerollInGame.value() : engine->config->gameplay.OtherLootRerollInGame.value();
    struct Row {
        const char *id;
        const char *tooltip;
        bool shown;
        bool checked;
    };
    const char *otherTooltip = title == GameTitle::MM7 ?
        "Fortune's Turn: reroll chests, bookshelves, garbage, random rewards, bounties, ore trades and weapon enchantments. Monster loot unchanged." :
        title == GameTitle::MM8 ?
        "Fortune's Turn: reroll chests, native random rewards, bookshelves, bounties, ore and Topaz trades and successful weapon enchantments. Monster loot unchanged." :
        "Fortune's Turn: reroll chests, bookshelves, garbage, random rewards, bounties and Circus trades. Monster loot unchanged.";
    if (!monsters) // A legacy chest-only launch has no other reward popups.
        otherTooltip = "Fortune's Turn: reroll chests. Monster loot unchanged.";
    const std::array<Row, 2> rows = {{{"MonsterLoot_InGameToggle",
        "Fortune's Turn: reroll monster corpse loot. Does not change chest or other loot rerolls.", monsters, monsterState},
        {"OtherLoot_InGameToggle", otherTooltip, others, otherState}}};
    constexpr std::array<std::string_view, 8> skull = {
        "  ####  ", " ###### ", "#  ##  #", "#  ##  #", "###  ###", " ###### ", "  ####  ", "  #  #  "};
    constexpr std::array<std::string_view, 8> chest = {
        "########", "#wwwwww#", "###++###", "#ww++ww#", "#wwwwww#", "#wwwwww#", "#wwwwww#", "########"};
    for (int index = 0; index < static_cast<int>(rows.size()); ++index) {
        const Row &row = rows[index];
        const bool compact = title == GameTitle::MM8;
        const Recti rect = compact ? mm8HudFortuneSwitchRects[index] : Recti(2, 453 + index * 13, 25, 12);
        const auto button = std::ranges::find(pPrimaryWindow->vButtons, row.id, &GUIButton::id);
        if (row.shown && button == pPrimaryWindow->vButtons.end()) {
            pPrimaryWindow->CreateButton(row.id, rect.topLeft(), compact ? Sizei(rect.w - 1, rect.h - 1) : rect.size(), BUTTON_TYPE_NORMAL, 0,
                                        UIMSG_MONSTER_LOOT_Toggle, index, INPUT_ACTION_INVALID, row.tooltip);
            std::rotate(pPrimaryWindow->vButtons.begin(), pPrimaryWindow->vButtons.end() - 1, pPrimaryWindow->vButtons.end());
        } else if (!row.shown && button != pPrimaryWindow->vButtons.end()) {
            (*button)->Release();
        } else if (row.shown && button != pPrimaryWindow->vButtons.end()) {
            (*button)->rect = rect;
            (*button)->label = row.tooltip;
        }
        if (!row.shown || current_screen_type != SCREEN_GAME)
            continue;
        for (int column = 0; column < (compact ? 1 : 2); ++column) {
            const Recti cell(rect.x + column * 13, rect.y, 12, 12);
            render->FillRect(cell, compact && !row.checked ? colorTable.Gray : colorTable.Tacha);
            render->FillRect({cell.x + 1, cell.y + 1, 10, 10}, colorTable.Cioccolato);
        }
        const auto &icon = index == 0 ? skull : chest;
        for (int y = 0; y < 8; ++y) {
            for (int x = 0; x < 8; ++x) {
                const char pixel = icon[y][x];
                if (pixel == ' ')
                    continue;
                const Color ink = compact && !row.checked ? colorTable.Gray : index == 0 || pixel == '+' ? colorTable.PaleCanary :
                                  pixel == 'w' ? Color(156, 88, 36) : Color(215, 167, 73);
                render->FillRect({rect.x + 2 + x, rect.y + 2 + y, 1, 1}, ink);
            }
        }
        if (row.checked && !compact) {
            for (int i = 0; i < 8; ++i) {
                render->FillRect({rect.x + 15 + i, rect.y + 2 + i, 1, 1}, colorTable.PaleCanary);
                render->FillRect({rect.x + 22 - i, rect.y + 2 + i, 1, 1}, colorTable.PaleCanary);
            }
        }
    }
}

bool fortuneRerollActive() {
    return otherLootRerollSwitchedOn() && !lootPopup;
}

void openOreRerollPopup(ItemTreasureLevel level, RandomItemType type) {
    if (fortuneRerollActive() && (current_screen_type == SCREEN_HOUSE ||
                                 current_screen_type == SCREEN_NPC_DIALOGUE) &&
        level != ITEM_TREASURE_LEVEL_INVALID)
        lootPopup = std::make_unique<GUIWindow_MonsterLoot>(level, type, rollClickedItem(level, type),
                                                            GUIWindow_MonsterLoot::Kind::Ore);
}

void openBountyRerollPopup(HouseId hall) {
    if (fortuneRerollActive() && current_screen_type == SCREEN_HOUSE &&
        pParty->monster_id_for_hunting[hall] != MONSTER_INVALID &&
        !pParty->monster_for_hunting_killed[hall] &&
        pParty->PartyTimes.bountyHuntNextGenTime[hall] >= pParty->GetPlayingTime())
        lootPopup = std::make_unique<GUIWindow_MonsterLoot>(hall);
}

void openMM8BountyRerollPopup(size_t board, bool npc) {
    if (engine->gameTitle() != GameTitle::MM8 || !fortuneRerollActive() || board >= pParty->mm8BountyBoards.size() ||
        (current_screen_type != SCREEN_HOUSE && current_screen_type != SCREEN_NPC_DIALOGUE))
        return;
    const auto &offer = pParty->mm8BountyBoards[board];
    if (offer.target != MONSTER_INVALID && !offer.killed && (!npc || !offer.progress) && offer.nextGeneration >= pParty->GetPlayingTime())
        lootPopup = std::make_unique<GUIWindow_MonsterLoot>(board, npc);
}

void openWeaponEnchantRerollPopup(int characterIndex, int inventoryIndex, Mastery mastery) {
    if (fortuneRerollActive() && current_screen_type == SCREEN_GAME)
        lootPopup = std::make_unique<GUIWindow_MonsterLoot>(characterIndex, inventoryIndex, mastery);
}

void queueWeaponEnchantReroll(int characterIndex, int inventoryIndex, Mastery mastery) {
    if (!engine || (engine->gameTitle() != GameTitle::MM7 && engine->gameTitle() != GameTitle::MM8) || !otherLootRerollSwitchedOn())
        return;
    PendingEnchant pending{characterIndex, inventoryIndex, mastery};
    if (engine->gameTitle() == GameTitle::MM8) {
        const auto entry = pParty->pCharacters[characterIndex].inventory.entry(inventoryIndex);
        if (!entry)
            return;
        pending.mm8Session = mm8SessionBackingGeneration();
        pending.mm8Instance = pParty->pCharacters.mm8BindingForRoster(pParty->pCharacters.rosterIdAt(characterIndex)).instanceId;
        pending.mm8Item = mm8EnchantmentRecord(*entry.get());
    }
    pendingEnchant = std::move(pending);
    if (current_screen_type == SCREEN_GAME)
        openPendingWeaponEnchantRerollPopup();
}

void openPendingWeaponEnchantRerollPopup() {
    if (!pendingEnchant || current_screen_type != SCREEN_GAME)
        return;
    PendingEnchant pending = *std::exchange(pendingEnchant, std::nullopt);
    if (pending.characterIndex < 0 || pending.characterIndex >= static_cast<int>(pParty->pCharacters.size()))
        return;
    InventoryEntry entry = pParty->pCharacters[pending.characterIndex].inventory.entry(pending.inventoryIndex);
    if (pending.mm8Item) {
        if (engine->gameTitle() != GameTitle::MM8 || pending.mm8Session != mm8SessionBackingGeneration() || !entry ||
            pending.mm8Instance != pParty->pCharacters.mm8BindingForRoster(pParty->pCharacters.rosterIdAt(pending.characterIndex)).instanceId)
            return;
        if (mm8EnchantmentRecord(*entry.get()) != *pending.mm8Item)
            return;
    }
    if (entry && isWeapon(entry->type()) && entry->specialEnchantment != ITEM_ENCHANTMENT_NULL)
        openWeaponEnchantRerollPopup(pending.characterIndex, pending.inventoryIndex, pending.mastery);
}
