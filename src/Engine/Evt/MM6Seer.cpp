#include "Engine/Evt/MM6Seer.h"

#include <array>
#include <string>
#include <utility>

#include "Engine/Evt/MM6GiveItemEvent.h"
#include "Engine/Evt/MM6ItemEventCompare.h"
#include "Engine/Localization.h"
#include "Engine/Party.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/NPCTable.h"

#include "Library/Color/ColorTable.h"

#include "Utility/String/Format.h"

namespace mm6 {

namespace {

constexpr int PILGRIMAGE_CLOCK = 6; // Day counter slot past the six that event variables 216 to 221 use.
constexpr QuestBit PILGRIMAGE_TAKEN = static_cast<QuestBit>(205);
constexpr QuestBit PILGRIMAGE_DONE = static_cast<QuestBit>(206);
constexpr QuestBit ARCHIBALD_FREED = static_cast<QuestBit>(177);
constexpr QuestBit HIVE_DESTROYED = static_cast<QuestBit>(237);
constexpr ItemId RITUAL_OF_THE_VOID = static_cast<ItemId>(544);

constexpr int PILGRIMAGE_TEXT = 54;
constexpr int PILGRIMAGE_DONE_TEXT = 55;
constexpr int NOTHING_LOST_TEXT = 175;
constexpr int ITEM_RETURNED_TEXT = 176;

/** Quest bit that says the party carries a quest item, and the item, in MM6.exe's order at 0x4C3CAC. */
constexpr std::array<std::pair<int, int>, 25> LOST_ITEMS = {{
    {181, 505}, {182, 499}, {183, 433}, {184, 506}, {185, 455}, {186, 457}, {187, 508}, {188, 434}, {189, 486},
    {190, 502}, {191, 550}, {192, 551}, {193, 552}, {194, 553}, {195, 456}, {196, 446}, {197, 461}, {198, 544},
    {199, 487}, {229, 538}, {230, 542}, {231, 537}, {232, 539}, {233, 541}, {234, 540}
}};

const std::string &npcText(int textId) {
    return pNPCTopics[textId - 1].pText;
}

std::string shrineName(int month) {
    switch (month) {
    case 0: return localization->attributeName(ATTRIBUTE_MIGHT);
    case 1: return localization->attributeName(ATTRIBUTE_INTELLIGENCE);
    case 2: return localization->attributeName(ATTRIBUTE_PERSONALITY);
    case 3: return localization->attributeName(ATTRIBUTE_ENDURANCE);
    case 4: return localization->attributeName(ATTRIBUTE_ACCURACY);
    case 5: return localization->attributeName(ATTRIBUTE_SPEED);
    case 6: return localization->attributeName(ATTRIBUTE_LUCK);
    case 7: return localization->str(LSTR_FIRE);
    case 8: return localization->str(LSTR_ELECTRICITY);
    case 9: return localization->str(LSTR_COLD);
    case 10: return localization->str(LSTR_POISON);
    default: return localization->str(LSTR_MAGIC);
    }
}

bool partyHasItem(const Party &party, ItemId itemId) {
    for (const Character &character : party.pCharacters)
        if (hasEventItem(character, party.pPickedItem, 17, std::to_underlying(itemId)))
            return true;
    return false;
}

std::string returnItem(ItemId itemId, int activeIndex) {
    addEventItem(std::to_underlying(itemId), activeIndex);
    const std::string name = fmt::format("{::}{}\f00000", colorTable.Sunflower.tag(), pItemTable->items[itemId].name);
    return fmt::sprintf(npcText(ITEM_RETURNED_TEXT), name); // NOLINT: this is not ::sprintf.
}

} // namespace

std::string seerPilgrimage(Party &party) {
    const Time now = party.GetPlayingTime();
    Time &nextMonth = party.PartyTimes.CounterEventValues[PILGRIMAGE_CLOCK];
    if (nextMonth < now) {
        nextMonth = Time::fromMonths(now.toMonths() + 1);
        party._questBits.reset(PILGRIMAGE_TAKEN);
        party._questBits.reset(PILGRIMAGE_DONE);
    }
    if (party._questBits[PILGRIMAGE_DONE])
        return npcText(PILGRIMAGE_DONE_TEXT);
    const int month = now.toMonths() % 12;
    const std::string shrine = shrineName(month);
    return fmt::sprintf(npcText(PILGRIMAGE_TEXT), localization->monthName(month), shrine, shrine); // NOLINT: this is not ::sprintf.
}

std::string seerReturnLostItem(Party &party, int activeIndex) {
    if (!party._questBits[HIVE_DESTROYED] && party._questBits[ARCHIBALD_FREED] && !partyHasItem(party, RITUAL_OF_THE_VOID))
        return returnItem(RITUAL_OF_THE_VOID, activeIndex);
    for (auto [bit, item] : LOST_ITEMS)
        if (party._questBits[static_cast<QuestBit>(bit)] && !partyHasItem(party, static_cast<ItemId>(item)))
            return returnItem(static_cast<ItemId>(item), activeIndex);
    return npcText(NOTHING_LOST_TEXT);
}

} // namespace mm6
