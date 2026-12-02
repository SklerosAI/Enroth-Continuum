#include "Engine/Spells/MM8SpellData.h"

#include <cstdint>
#include <limits>
#include <optional>
#include <utility>

#include "Engine/MM8/MM8Executable.h"
#include "Engine/MM8/MM8CannonRules.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Spells/Spells.h"

#include "Utility/Exception.h"

namespace mm8 {

static constexpr int kFirstProjectileObjectRow = 133; // Bow, then the unused 101, then blaster.
static constexpr int kDragonRangedAttackRow = 137;

static int nativeSpell(SpellId spell) {
    for (int native = 1; native < kSpellRowCount; native++)
        if (engineSpell(native) == spell)
            return native;
    throw Exception("MM8 has no spell number for engine spell {}", std::to_underlying(spell));
}

static int damageField(int value, int native) {
    if (value > std::numeric_limits<int8_t>::max())
        throw Exception("MM8 spell {} has damage value {} that doesn't fit the spell data", native, value);
    return value;
}

void loadSpellRules(const std::array<SpellRule, kSpellRowCount> &rules) {
    for (int native = 1; native < kSpellRowCount; native++) {
        const std::optional<SpellId> spell = engineSpell(native);
        if (!spell)
            continue;
        const SpellRule &rule = rules[native];
        SpellData &data = pSpellDatas[*spell];
        for (Mastery mastery : allSkillMasteries()) {
            const int index = std::to_underlying(mastery) - std::to_underlying(MASTERY_NOVICE);
            data.mana_per_skill[mastery] = rule.mana[index];
            data.recovery_per_skill[mastery] = Duration::fromTicks(rule.recovery[index]);
        }
        data.baseDamage = damageField(rule.damageAdd, native);
        data.bonusSkillDamage = damageField(rule.damageDiceSides, native);
    }
}

const SpellPresentation &spellPresentation() {
    static const SpellPresentation result = decodeSpellPresentation(executable());
    return result;
}

SpriteId spriteForSpell(const SpellPresentation &presentation, SpellId spell) {
    if (spell == SPELL_MM8_CANNONBALL)
        return static_cast<SpriteId>(presentation.objects[kCannonNativeSpell]);
    if (spell == SPELL_DRAGON_RANGED_ATTACK)
        return static_cast<SpriteId>(presentation.objects[kDragonRangedAttackRow]);
    if (spell >= SPELL_BOW_ARROW && spell <= SPELL_BLASTER_PROJECTILE)
        return static_cast<SpriteId>(presentation.objects[kFirstProjectileObjectRow + std::to_underlying(spell) - std::to_underlying(SPELL_BOW_ARROW)]);
    return static_cast<SpriteId>(presentation.objects[nativeSpell(spell)]);
}

SoundId soundForSpell(const SpellPresentation &presentation, SpellId spell) {
    if (spell == SPELL_MM8_CANNONBALL)
        return static_cast<SoundId>(cannonCompatibility(CannonCompatibilityPolicy::SelectedGog).castSound);
    if (spell == SPELL_DRAGON_RANGED_ATTACK)
        return static_cast<SoundId>(18080); // MM8-Rel.exe 0x42E5FC plays Dragon Breath's cast sound when a Dragon attacks.
    if (spell >= SPELL_BOW_ARROW && spell <= SPELL_BLASTER_PROJECTILE)
        return static_cast<SoundId>(SpellSoundIds[spell]); // MM8's sound rows end at its last spell.
    return static_cast<SoundId>(presentation.sounds[nativeSpell(spell)]);
}

} // namespace mm8
