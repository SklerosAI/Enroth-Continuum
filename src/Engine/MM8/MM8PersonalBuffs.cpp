#include "MM8PersonalBuffs.h"

#include "Engine/Engine.h"
#include "Engine/Graphics/Overlays.h"
#include "Engine/Objects/Character.h"
#include "Engine/Spells/SpellBuff.h"

#include "Utility/Exception.h"

namespace mm8 {

bool applyPersonalBuff(SpellBuff *buff, Time expiry, Mastery mastery, uint16_t power, int overlayId) {
    if (!buff)
        throw Exception("MM8 personal Set requires a buff owner");
    const bool stronger = power > buff->power && engine && engine->gameTitle() == GameTitle::MM8 &&
        engine->config->gameplay.FixStrongerShorterBuff.value();
    if (buff->expireTime.ticks() != 0 && expiry < buff->expireTime && !stronger)
        return false;
    if (mastery < MASTERY_NONE || mastery > MASTERY_GRANDMASTER || overlayId < 0 || overlayId > UINT16_MAX)
        throw Exception("MM8 personal Set has unsupported mastery or overlay metadata");
    if (buff->overlayId && buff->overlayId != overlayId) {
        if (!pActiveOverlayList)
            throw Exception("MM8 personal replacement requires its live overlay owner");
        releaseBuffOverlay(pActiveOverlayList, buff->overlayId);
    }
    buff->expireTime = expiry;
    buff->skillMastery = mastery;
    buff->power = power;
    buff->overlayId = overlayId;
    buff->caster = 0;
    return true;
}

void resetRestedBuffs(Character *character) {
    for (CharacterBuff buff : character->pCharacterBuffs.indices())
        if (buff < CHARACTER_BUFF_PERSONALITY)
            character->pCharacterBuffs[buff].Reset();
}

} // namespace mm8
