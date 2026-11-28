#include "MM6Arcomage.h"

#include <bit>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "Engine/Engine.h"
#include "Engine/MM6/MM6ArcomageSection.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Party.h"
#include "Engine/Tables/ChestTable.h"
#include "Engine/Tables/HouseTable.h"
#include "Engine/Timer.h"
#include "GUI/GUIButton.h"
#include "GUI/UI/UIChest.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UIStatusBar.h"
#include "GUI/UI/UIGame.h"
#include "Utility/String/Format.h"

namespace mm6 {
namespace {

std::optional<int> rewardChest;
constexpr ItemId magisterItem = static_cast<ItemId>(299);

class ChampionshipChest final : public GUIWindow_Chest {
 public:
    ChampionshipChest(int id, GUIButton *houseExit) : GUIWindow_Chest(id), _houseExit(houseExit) {}
    ~ChampionshipChest() override {
        if (rewardChest && *rewardChest + 1 == vChests.size())
            vChests.pop_back();
        rewardChest.reset();
        pBtn_ExitCancel = _houseExit;
    }

 private:
    GUIButton *_houseExit;
};

} // namespace

void recordArcomageGameResult(HouseId house, bool playerWon) {
    const int id = std::to_underlying(house);
    if (engine->gameTitle() != GameTitle::MM6 || !playerWon || !isArcomageTavern(id))
        return;
    pParty->mm6ArcomageWins |= 1u << (id - firstArcomageTavern);
    bFlashQuestBook = true;
    engine->_statusBar->setEvent(isArcomageChampion(pParty->mm6ArcomageWins) ?
        "Arcomage championship complete. Claim the locked chest at A Lonely Knight in New Sorpigal." :
        "Arcomage victory recorded for this tavern.");
}

std::string arcomageChampionshipText() {
    std::string text = fmt::format("Arcomage Championship: win at all 21 taverns ({} / 21). ", std::popcount(pParty->mm6ArcomageWins));
    if (pParty->magisterRingClaimed)
        return text + "The Magister's Ring has been claimed from A Lonely Knight in New Sorpigal.";
    if (isArcomageChampion(pParty->mm6ArcomageWins))
        return text + "The reward chest at A Lonely Knight in New Sorpigal is unlocked.";
    text += "The New Sorpigal reward chest stays locked until all taverns are defeated. Still to win: ";
    bool first = true;
    for (int id = firstArcomageTavern; id <= lastArcomageTavern; ++id) {
        if (pParty->mm6ArcomageWins & (1u << (id - firstArcomageTavern)))
            continue;
        if (!first)
            text += ", ";
        first = false;
        text += houseTable[static_cast<HouseId>(id)].name;
    }
    return text + ".";
}

bool isArcomageRewardChest(int chestId) {
    return engine && engine->gameTitle() == GameTitle::MM6 && rewardChest == chestId;
}

bool openArcomageRewardChest(HouseId house) {
    if (engine->gameTitle() != GameTitle::MM6 || std::to_underlying(house) != firstArcomageTavern || rewardChest)
        return false;
    if (!isArcomageChampion(pParty->mm6ArcomageWins)) {
        engine->_statusBar->setEvent("The championship chest is locked. Win at every tavern first.");
        return false;
    }
    if (pParty->pPickedItem.itemId != ITEM_NULL || !pParty->hasActiveCharacter())
        return false;
    Chest chest;
    chest.chestTypeId = 0;
    chest.SetInitialized(true);
    chest.inventory = ChestInventory(chestTable[chest.chestTypeId].size);
    if (!pParty->magisterRingClaimed) {
        Item ring(magisterItem);
        ring.SetIdentified();
        mm6::ItemRecord28 raw;
        raw.setWord(0, 299);
        raw.setWord(20, std::to_underlying(ring.flags));
        ring.mm6RawRecord = raw;
        chest.inventory.add({0, 0}, ring);
    }
    const int id = vChests.size();
    vChests.push_back(std::move(chest));
    GUIButton *houseExit = pBtn_ExitCancel;
    try {
        auto window = std::make_unique<ChampionshipChest>(id, houseExit);
        rewardChest = id;
        pGUIWindow_CurrentChest = std::move(window);
    } catch (...) {
        pBtn_ExitCancel = houseExit;
        vChests.pop_back();
        throw;
    }
    return true;
}

bool closeArcomageRewardChest() {
    if (!rewardChest)
        return false;
    pGUIWindow_CurrentChest = nullptr;
    current_screen_type = window_SpeakInHouse ? SCREEN_HOUSE : SCREEN_GAME;
    gameTimer->setPaused(bool(window_SpeakInHouse));
    return true;
}

void takeArcomageReward(bool grab, Pointi position) {
    if (!rewardChest || pParty->pPickedItem.itemId != ITEM_NULL || !pParty->hasActiveCharacter())
        return;
    Chest &chest = vChests[*rewardChest];
    const Pointi inGrid = position - chestTable[chest.chestTypeId].inventoryOffset;
    if (!grab && (inGrid.x < 0 || inGrid.y < 0))
        return;
    InventoryEntry entry = grab ? chest.inventory.find(magisterItem) : chest.inventory.entry(inGrid / 32);
    if (!entry)
        return;
    // This native chest is a reward display, not storage: deposits are deliberately disabled so closing it never loses items.
    Item ring = chest.inventory.take(entry);
    if (grab) {
        if (auto pos = pParty->activeCharacter().inventory.findSpace(ring)) {
            pParty->activeCharacter().inventory.add(*pos, ring);
            pParty->recordArtifactAcquisition(ring);
            return;
        }
    }
    pParty->setHoldingItem(ring);
}

} // namespace mm6
