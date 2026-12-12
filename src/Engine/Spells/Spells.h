#pragma once

#include <cstdint>
#include <array>
#include <optional>
#include <string>

#include "Engine/Objects/ItemEnums.h"
#include "Engine/Data/SoundEnums.h"
#include "Engine/GameTitle.h"
#include "Engine/MM6/MM6SpellDamageTag.h"
#include "Engine/Objects/CharacterEnums.h"
#include "Engine/Objects/SpriteEnums.h"

#include "Core/Time/Duration.h"

#include "Library/Geometry/Vec.h"

#include "Utility/IndexedArray.h"

#include "SpellEnums.h"

class Blob;

struct SpellInfo {
    std::string name;
    std::string pShortName;
    std::string pDescription;
    std::string pBasicSkillDesc;
    std::string pExpertSkillDesc;
    std::string pMasterSkillDesc;
    std::string pGrandmasterSkillDesc;
    DamageType damageType = DAMAGE_FIRE;
    std::optional<mm6::SpellDamageTag> mm6DamageTag;
    int field_20 = 0;
};

struct SpellStats {
    /**
     * @offset 0x45384A
     */
    void Initialize(const Blob &spells, GameTitle gameTitle = GameTitle::MM7, bool fixMM8AcidBurst = false);

    IndexedArray<SpellInfo, SPELL_FIRST_REGULAR, SPELL_LAST_MM8> pInfos; // MM8's own spells are past the regular ones.
};

class SpellData {
 public:
    SpellData():SpellData(0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, MASTERY_NONE) {}
    SpellData(int16_t inNormalMana, int16_t inExpertLevelMana,
              int16_t inMasterLevelMana, int16_t inMagisterLevelMana,
              int16_t inNormalLevelRecovery, int16_t inExpertLevelRecovery,
              int16_t inMasterLevelRecovery, int16_t inMagisterLevelRecovery,
              int8_t inBaseDamage, int8_t inBonusSkillDamage, SpellFlags inStats,
              Mastery inSkillMastery);
    IndexedArray<uint16_t, MASTERY_FIRST, MASTERY_LAST> mana_per_skill;
    IndexedArray<Duration, MASTERY_FIRST, MASTERY_LAST> recovery_per_skill;
    int8_t baseDamage = 0;
    int8_t bonusSkillDamage = 0;
    SpellFlags flags;
    Mastery skillMastery = MASTERY_NONE;
    // char field_12;
    // char field_13;
    // int16_t field_14;
};

struct SpellBookIconPos {
    int32_t Xpos = 0;
    int32_t Ypos = 0;
};

extern SpellStats *pSpellStats;

extern IndexedArray<std::array<struct SpellBookIconPos, 12>, MAGIC_SCHOOL_FIRST, MAGIC_SCHOOL_LAST> pIconPos;

extern const IndexedArray<SpriteId, SPELL_FIRST_WITH_SPRITE, SPELL_LAST_WITH_SPRITE> SpellSpriteMapping;  // 4E3ACC
extern IndexedArray<SpellData, SPELL_FIRST_REGULAR, SPELL_LAST_MM8> pSpellDatas;
extern const IndexedArray<uint16_t, SPELL_FIRST_WITH_SPRITE, SPELL_LAST_WITH_SPRITE> SpellSoundIds;

/**
 * @param spell                         Spell, or the bow, blaster or unused 101 projectile.
 * @return                              Sprite object of the spell's projectile or effect in the running title.
 */
SpriteId spriteForSpell(SpellId spell);

/**
 * @param spell                         Spell, or the bow, blaster or unused 101 projectile.
 * @return                              Cast sound of the spell in the running title. Its impact sound is the next id.
 */
SoundId soundForSpell(SpellId spell);

/**
 * @return                              The `spellfail0201` sound a refused spell plays, MM8 numbers it differently.
 */
SoundId spellFailSound();

/**
 * @offset 0x43AFE3
 */
int CalcSpellDamage(SpellId uSpellID, int spellLevel, Mastery skillMastery, int currentHp);

/**
 * @offset 0x427769
 */
bool IsSpellQuickCastableOnShiftClick(SpellId uSpellID);

/**
 * Function for processing spells cast from game scripts.
 */
void eventCastSpell(SpellId uSpellID, Mastery skillMastery, int skillLevel, Vec3f from, Vec3f to);  // sub_448DF8

void armageddonProgress();
