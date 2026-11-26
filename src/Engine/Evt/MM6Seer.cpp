#include "Engine/Evt/MM6Seer.h"

#include <string>

#include "Engine/Localization.h"
#include "Engine/Party.h"
#include "Engine/Tables/NPCTable.h"

#include "Utility/String/Format.h"

namespace mm6 {

namespace {

constexpr int PILGRIMAGE_CLOCK = 6; // Day counter slot past the six that event variables 216 to 221 use.
constexpr QuestBit PILGRIMAGE_TAKEN = static_cast<QuestBit>(205);
constexpr QuestBit PILGRIMAGE_DONE = static_cast<QuestBit>(206);

constexpr int PILGRIMAGE_TEXT = 54;
constexpr int PILGRIMAGE_DONE_TEXT = 55;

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

} // namespace mm6
