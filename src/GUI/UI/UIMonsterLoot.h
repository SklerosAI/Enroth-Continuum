#pragma once

#include <functional>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "Engine/Objects/Actor.h"
#include "Engine/MM8/MM8ItemRecord.h"
#include "Engine/MM8/MM8PartyServices.h"
#include "GUI/GUIWindow.h"

class GUIWindow_MonsterLoot : public GUIWindow {
 public:
    enum class Kind { Monster, Clicked, Ore, Bounty, Enchantment, Horseshoe };
    explicit GUIWindow_MonsterLoot(int actorId);
    explicit GUIWindow_MonsterLoot(std::string mm8Receipt);
    GUIWindow_MonsterLoot(ItemTreasureLevel level, RandomItemType type, Item firstItem);
    GUIWindow_MonsterLoot(ItemTreasureLevel level, RandomItemType type, Item firstItem, Kind kind);
    GUIWindow_MonsterLoot(std::vector<Item> shelfItems, Item firstItem, std::optional<int> recipient);
    explicit GUIWindow_MonsterLoot(HouseId bountyHall);
    GUIWindow_MonsterLoot(size_t mm8Board, bool npc);
    GUIWindow_MonsterLoot(int characterIndex, int inventoryIndex, Mastery mastery);
    GUIWindow_MonsterLoot(int characterIndex, Item horseshoe);
    void Update() override;
    void reroll();
    int actorId() const { return _actorId; }
    bool isClickedLoot() const { return _kind == Kind::Clicked; }
    Kind kind() const { return _kind; }
    const MonsterLootOffer &offer() const { return _offer; }
    const std::string &mm8ReceiptKey() const { return _mm8Receipt; }
    bool timerWasPaused() const { return _timerWasPaused; }
    ScreenType previousScreen() const { return _previousScreen; }
    std::optional<int> bookshelfRecipient() const { return _bookshelfRecipient; }
    std::optional<int> mm8HorseshoeRecipient() const;
    int characterIndex() const { return _characterIndex; }

 private:
    void initializeControls();
    void drawMM8();
    std::string _mm8Receipt;
    int _actorId;
    ItemTreasureLevel _treasureLevel = ITEM_TREASURE_LEVEL_INVALID;
    RandomItemType _treasureType = RANDOM_ITEM_ANY;
    MonsterLootOffer _offer;
    bool _timerWasPaused = false;
    ScreenType _previousScreen = SCREEN_GAME;
    Kind _kind = Kind::Monster;
    HouseId _bountyHall = HOUSE_INVALID;
    int _mm8BountyBoard = -1;
    bool _mm8BountyNpc = false;
    std::optional<MM8BountyBoard> _mm8BountyQuote;
    uint64_t _mm8BountySession = 0;
    int _characterIndex = -1;
    int _inventoryIndex = -1;
    Mastery _mastery = MASTERY_NONE;
    ItemId _enchantedItemId = ITEM_NULL;
    std::optional<MM8ItemRecord> _mm8EnchantedItem;
    uint64_t _mm8EnchantmentSession = 0;
    std::string _mm8EnchantmentInstance;
    std::vector<Item> _shelfItems;
    std::optional<int> _bookshelfRecipient;
    std::optional<MM8ItemRecord> _mm8HorseshoeItem;
    uint64_t _mm8HorseshoeSession = 0;
    std::string _mm8HorseshoeInstance;
    std::string _mm8HorseshoeName;
    std::string _mm8HorseshoeMap;
};

void openMM8HorseshoeSkillPointsPopup(int characterIndex);
void chooseMM8HorseshoeSkillPoints(int skillPoints);

void openMonsterLootPopup(int actorId);
void rerollMonsterLootPopup();
void takeMonsterLootPopup();
void closeMonsterLootPopup();
/**
 * Drops the open loot popup, the clicked rewards queued behind it and a pending enchantment reroll without giving the
 * party anything. The caller owns the screen type and the game timer.
 */
void discardMonsterLootPopup();
bool monsterLootPopupOpen();
void openHorseshoeSkillPointsPopup(int characterIndex);
void chooseHorseshoeSkillPoints(int skillPoints);

// Scope random script rewards to a direct click on a decoration or face.
void beginClickedLootCapture();
void finishClickedLootCapture();
bool clickedLootCaptureActive();
void queueMM8ClickedLoot(const std::string &key);
void openMM8FortuneReceipt(const std::string &key);
bool captureClickedRandomLoot(ItemTreasureLevel level, RandomItemType type);
/**
 * Capture an authored bookshelf choice, retaining duplicate and empty outcomes as separate random edges.
 *
 * @param choices                      Native item choices, including duplicate and empty edges.
 * @param selectRecipient              Optional synchronous selector, called after the first nonempty item draw.
 *                                     Its result is retained until Take. The callback itself is not retained.
 * @return                             Whether a clicked reward was staged.
 */
bool captureClickedBookshelfLoot(std::span<const ItemId> choices, std::function<int()> selectRecipient = {});

/**
 * @return                              Whether the running title's Fortune's Turn monster loot checkbox and launch
 *                                      flag are both on.
 */
bool fortunesTurnSwitchedOn();

bool otherLootRerollSwitchedOn();
void updateFortunesTurnToggles();

bool fortuneRerollActive();
void openOreRerollPopup(ItemTreasureLevel level, RandomItemType type);
void openBountyRerollPopup(HouseId hall);
void openMM8BountyRerollPopup(size_t board, bool npc);
void openWeaponEnchantRerollPopup(int characterIndex, int inventoryIndex, Mastery mastery);
void queueWeaponEnchantReroll(int characterIndex, int inventoryIndex, Mastery mastery);
void openPendingWeaponEnchantRerollPopup();
ItemEnchantment rollWeaponSpellEnchantment(ItemType itemType, Mastery mastery);
