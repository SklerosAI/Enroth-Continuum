#include "MM8EvtDialect.h"

#include <optional>
#include <utility>

#include "Engine/MM8/MM8Skills.h"

#include "Utility/Exception.h"

namespace {

constexpr int mm8FirstSkill = 0x44;
constexpr int mm8LastSkill = 0x6A;
constexpr int mm8MapVariable75 = 0x7D + 75;
constexpr int mm8LastMapVariable = 0x7D + 99;
constexpr int mm8Players = 0x13E;

} // namespace

EvtVariable mm8EvtVariable(int raw) {
    if (raw <= 0x43)
        return static_cast<EvtVariable>(raw);

    if (raw <= mm8LastSkill) {
        const int nativeSkill = raw - mm8FirstSkill;
        if (std::optional<Skill> skill = mm8::engineSkill(nativeSkill))
            return static_cast<EvtVariable>(std::to_underlying(VAR_FIRST_SKILL) + std::to_underlying(*skill));
        switch (nativeSkill) {
        case 21: return VAR_MM8_DarkElfAbilitySkill;
        case 22: return VAR_MM8_VampireAbilitySkill;
        case 23: return VAR_MM8_DragonAbilitySkill;
        default: return VAR_MM8_RegenerationSkill;
        }
    }

    if (raw >= mm8MapVariable75 && raw <= mm8LastMapVariable)
        throw Exception("MM8 map variable {} has no engine storage yet", raw - 0x7D);

    if (raw == mm8Players)
        return VAR_MM8_Players;

    if (raw > mm8Players)
        throw Exception("Unknown MM8 event variable 0x{:X}", raw);

    return static_cast<EvtVariable>(raw - 2);
}

EvtTargetCharacter mm8EvtTarget(int raw) {
    switch (raw) {
    case 0: return CHOOSE_PLAYER1;
    case 1: return CHOOSE_PLAYER2;
    case 2: return CHOOSE_PLAYER3;
    case 3: return CHOOSE_PLAYER4;
    case 4: return CHOOSE_PLAYER5;
    case 5: return CHOOSE_PARTY;
    case 6: return CHOOSE_RANDOM;
    case 7: return CHOOSE_ACTIVE;
    default: throw Exception("Unknown MM8 event character selector {}", raw);
    }
}
