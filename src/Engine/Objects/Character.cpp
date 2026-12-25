#include "Engine/Objects/Character.h"

#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <cstdlib>
#include <cstdint>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>
#include <vector>

#include "Engine/Mods/MinotaurCleric.h"
#include "Engine/Mods/ArcomageArtifacts.h"
#include "Engine/Mods/HorseshoeSkillPoints.h"
#include "Engine/Mods/MinotaurEquipment.h"
#include "Engine/Mods/PrivateMods.h"

#include "Engine/Engine.h"
#include "Engine/MM8/MM8EventFeedback.h"
#include "Engine/MM8/MM8ItemUse.h"
#include "Engine/MM8/MM8ArtifactEffects.h"
#include "Engine/MM8/MM8SkillItemBonuses.h"
#include "Engine/MM8/MM8EnhancedMinotaurAdoption.h"
#include "Engine/MM8/MM8Resistance.h"
#include "Engine/MM8/MM8WeaponSlaying.h"
#include "Engine/MM8/MM8ArmorReduction.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/EngineCallObserver.h"
#include "Engine/AssetsManager.h"
#include "Engine/Data/AwardEnums.h"
#include "Engine/Data/InterfaceSound.h"
#include "Engine/Spells/CastSpellInfo.h"
#include "Engine/Spells/MM8DragonSpells.h"
#include "Engine/Spells/MM8Cannon.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Spells/SpellEnumFunctions.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Localization.h"
#include "Engine/MM6/MM6ActualStatCondition.h"
#include "Engine/MM6/MM6ArtifactBonus.h"
#include "Engine/MM6/MM6Calendar.h"
#include "Engine/MM6/MM6CombatRules.h"
#include "Engine/MM6/MM6CreationRules.h"
#include "Engine/MM6/MM6ElementalSpells.h"
#include "Engine/MM6/MM6EventSpell.h"
#include "Engine/MM6/MM6Executable.h"
#include "Engine/MM6/MM6MonsterAttack.h"
#include "Engine/MM6/MM6MonsterDamage.h"
#include "Engine/MM6/MM6ScreenOverlays.h"
#include "Engine/MM6/MM6MonsterPreferences.h"
#include "Engine/MM6/MM6Portraits.h"
#include "Engine/MM6/MM6Potion.h"
#include "Engine/MM6/MM6SkillBonus.h"
#include "Engine/MM6/MM6SpellItems.h"
#include "Engine/MM6/MM6SpellLearning.h"
#include "Engine/MM6/MM6VoiceRules.h"
#include "Engine/MM6/MM6ConsumableRules.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8CharacterClass.h"
#include "Engine/MM8/MM8AppearanceScene.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/MM8/MM8CreationRules.h"
#include "Engine/MM8/MM8Portraits.h"
#include "Engine/MM8/MM8RosterRules.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/MM8/MM8WorldSource.h"
#include "Engine/MM8/MM8Currency.h"
#include "Engine/MM8/MM8PersonalBuffs.h"
#include "Engine/Random/Random.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/MM6ItemUse.h"
#include "Engine/Tables/ObjectTable.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Objects/NPC.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/MonsterEnumFunctions.h"
#include "Engine/Objects/SpriteEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/PriceCalculator.h"
#include "Engine/MM8/MM8ShopRules.h"
#include "Engine/MM8/MM8SpeechTakes.h"
#include "Engine/SpellFxRenderer.h"
#include "Engine/AttackList.h"
#include "Engine/Tables/AwardTable.h"
#include "Engine/Tables/HouseTable.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/PortraitFrameTable.h"
#include "Engine/Tables/AutonoteTable.h"
#include "Engine/TurnEngine/TurnEngine.h"
#include "Engine/Conditions.h"

#include "Io/Mouse.h"

#include "Media/Audio/AudioPlayer.h"

#include "GUI/GUIWindow.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/UIStatusBar.h"
#include "GUI/UI/UIMessageScroll.h"
#include "GUI/UI/UIMonsterLoot.h"
#include "GUI/UI/UISpell.h"
#include "GUI/UI/UIDialogue.h"
#include "GUI/UI/Books/AutonotesBook.h"
#include "GUI/UI/ItemGrid.h"

#include "Library/Logger/Logger.h"

#include "Utility/IndexedArray.h"
#include "Utility/Exception.h"

static SpellFxRenderer *spell_fx_renderer = EngineIocContainer::ResolveSpellFxRenderer();

namespace mm6 {

static std::optional<CreationRules> loadedCreationRules;

void loadCreationRules(const Executable &exe) {
    CreationRules rules;
    for (int family = 0; family < kNativeClassFamilyCount; family++) {
        rules.hpBase[family] = exe.u8(0x4C2630 + family);
        rules.spBase[family] = exe.u8(0x4C2638 + family);
        for (int stat = 0; stat < kAttributeCount; stat++)
            rules.startingStats[family][stat] = exe.u8(0x4C2668 + kAttributeCount * family + stat);
        for (int skill = 0; skill < kSkillCount; skill++)
            rules.startingSkills[family][skill] = exe.u8(0x4C2694 + kSkillCount * family + skill);
    }
    for (int classId = 0; classId < kNativeClassCount; classId++) {
        rules.hpFactor[classId] = exe.u8(0x4C2640 + classId);
        rules.spFactor[classId] = exe.u8(0x4C2654 + classId);
    }
    rules.hpBase[6] = rules.hpBase[1];
    rules.spBase[6] = rules.spBase[1];
    rules.startingStats[6] = rules.startingStats[1];
    rules.startingStats[6][static_cast<int>(ATTRIBUTE_ENDURANCE)] += 2;
    rules.startingSkills[6] = rules.startingSkills[1];
    rules.startingSkills[6][static_cast<int>(SKILL_MACE)] = 0;
    rules.startingSkills[6][static_cast<int>(SKILL_AXE)] = 1;
    rules.startingSkills[6][static_cast<int>(SKILL_SHIELD)] = 0;
    rules.startingSkills[6][static_cast<int>(SKILL_PLATE)] = 2;
    for (int tier = 0; tier < 3; ++tier) {
        rules.hpFactor[18 + tier] = rules.hpFactor[3 + tier];
        rules.spFactor[18 + tier] = rules.spFactor[3 + tier];
    }
    loadedCreationRules = rules;
}

const CreationRules &creationRules() {
    if (!loadedCreationRules)
        throw std::runtime_error("MM6 creation rules have not been loaded");
    return *loadedCreationRules;
}


bool classLearnsSkill(const Character &character, Skill skill) {
    const int classId = static_cast<int>(character.classType);
    if (!isValidClass(classId) || !((skill >= SKILL_STAFF && skill <= SKILL_TRAP_DISARM) || skill == SKILL_LEARNING))
        return false;
    // These weapons are learnable later without replacing the nine native creation choices.
    if (minotaur::isMM6Class(character.classType) && (skill == SKILL_MACE || skill == SKILL_SWORD || skill == SKILL_DAGGER))
        return true;
    const int native = skill == SKILL_LEARNING ? 30 : static_cast<int>(skill);
    return creationRules().startingSkills[classFamily(classId)][native] != 0;
}

}  // namespace mm6

// Race Stat Points Bonus/ Penalty
struct CharacterCreationAttributeProps {
    int uBaseValue;
    int uMaxValue;
    int uDroppedStep;
    int uBaseStep;
};

static constexpr IndexedArray<IndexedArray<CharacterCreationAttributeProps, ATTRIBUTE_FIRST_STAT, ATTRIBUTE_LAST_STAT>, RACE_FIRST, RACE_LAST> StatTable = {
    {RACE_HUMAN, {
        {ATTRIBUTE_MIGHT,         {11, 25, 1, 1}},
        {ATTRIBUTE_INTELLIGENCE,  {11, 25, 1, 1}},
        {ATTRIBUTE_PERSONALITY,   {11, 25, 1, 1}},
        {ATTRIBUTE_ENDURANCE,     {9, 25, 1, 1}},
        {ATTRIBUTE_ACCURACY,      {11, 25, 1, 1}},
        {ATTRIBUTE_SPEED,         {11, 25, 1, 1}},
        {ATTRIBUTE_LUCK,          {9, 25, 1, 1}},
    }},
    {RACE_ELF, {
        {ATTRIBUTE_MIGHT,         {7, 15, 2, 1}},
        {ATTRIBUTE_INTELLIGENCE,  {14, 30, 1, 2}},
        {ATTRIBUTE_PERSONALITY,   {11, 25, 1, 1}},
        {ATTRIBUTE_ENDURANCE,     {7, 15, 2, 1}},
        {ATTRIBUTE_ACCURACY,      {14, 30, 1, 2}},
        {ATTRIBUTE_SPEED,         {11, 25, 1, 1}},
        {ATTRIBUTE_LUCK,          {9, 20, 1, 1}},
    }},
    {RACE_GOBLIN, {
        {ATTRIBUTE_MIGHT,         {14, 30, 1, 2}},
        {ATTRIBUTE_INTELLIGENCE,  {7, 15, 2, 1}},
        {ATTRIBUTE_PERSONALITY,   {7, 15, 2, 1}},
        {ATTRIBUTE_ENDURANCE,     {11, 25, 1, 1}},
        {ATTRIBUTE_ACCURACY,      {11, 25, 1, 1}},
        {ATTRIBUTE_SPEED,         {14, 30, 1, 2}},
        {ATTRIBUTE_LUCK,          {9, 20, 1, 1}},
    }},
    {RACE_DWARF, {
        {ATTRIBUTE_MIGHT,         {14, 30, 1, 2}},
        {ATTRIBUTE_INTELLIGENCE,  {11, 25, 1, 1}},
        {ATTRIBUTE_PERSONALITY,   {11, 25, 1, 1}},
        {ATTRIBUTE_ENDURANCE,     {14, 30, 1, 2}},
        {ATTRIBUTE_ACCURACY,      {7, 15, 2, 1}},
        {ATTRIBUTE_SPEED,         {7, 15, 2, 1}},
        {ATTRIBUTE_LUCK,          {9, 20, 1, 1}}
    }}
};

static constexpr IndexedArray<int, MASTERY_FIRST, MASTERY_LAST> StealingMasteryBonuses = {
    // {CHARACTER_SKILL_MASTERY_NONE, 0},
    {MASTERY_NOVICE, 100},
    {MASTERY_EXPERT, 200},
    {MASTERY_MASTER, 300},
    {MASTERY_GRANDMASTER, 500}
};  // dword_4EDEA0        //the zeroth element isn't accessed, it just
           // helps avoid -1 indexing, originally 4 element array off by one
static constexpr std::array<int, 5> StealingRandomBonuses = { -200, -100, 0, 100, 200 };  // dword_4EDEB4

/**
 * The amount of gold that a character can steal in one go is determined as `[skill_level]d[mastery_die]`, where
 * `skill_level` is the level of stealing skill, and `mastery_die` is picked from the table below.
 */
static constexpr IndexedArray<int, MASTERY_FIRST, MASTERY_LAST> goldStealingDieSidesByMastery = {
    {MASTERY_NOVICE, 2},
    {MASTERY_EXPERT, 4},
    {MASTERY_MASTER, 6},
    {MASTERY_GRANDMASTER, 10}
};

static CharacterCreationAttributeProps creationAttribute(const Character &character, Attribute stat) {
    if (character.GetRace() == RACE_MINOTAUR) {
        const auto &value = minotaur::creationAttribute(stat);
        return {value.base, value.maximum, value.cost, value.gain};
    }
    return StatTable[character.GetRace()][stat];
}

static constexpr IndexedArray<int, CLASS_FIRST, CLASS_LAST> pBaseHealthByClass = {
    {CLASS_KNIGHT,            40},
    {CLASS_CAVALIER,          40},
    {CLASS_CHAMPION,          40},
    {CLASS_BLACK_KNIGHT,      40},
    {CLASS_THIEF,             35},
    {CLASS_ROGUE,             35},
    {CLASS_SPY,               35},
    {CLASS_ASSASSIN,          35},
    {CLASS_MONK,              35},
    {CLASS_INITIATE,          35},
    {CLASS_MASTER,            35},
    {CLASS_NINJA,             35},
    {CLASS_PALADIN,           30},
    {CLASS_CRUSADER,          30},
    {CLASS_HERO,              30},
    {CLASS_VILLIAN,           30},
    {CLASS_ARCHER,            30},
    {CLASS_WARRIOR_MAGE,      30},
    {CLASS_MASTER_ARCHER,     30},
    {CLASS_SNIPER,            30},
    {CLASS_RANGER,            30},
    {CLASS_HUNTER,            30},
    {CLASS_RANGER_LORD,       30},
    {CLASS_BOUNTY_HUNTER,     30},
    {CLASS_CLERIC,            25},
    {CLASS_PRIEST,            25},
    {CLASS_PRIEST_OF_SUN,     25},
    {CLASS_PRIEST_OF_MOON,    25},
    {CLASS_DRUID,             20},
    {CLASS_GREAT_DRUID,       20},
    {CLASS_ARCH_DRUID,        20},
    {CLASS_WARLOCK,           20},
    {CLASS_SORCERER,          20},
    {CLASS_WIZARD,            20},
    {CLASS_ARCHAMGE,          20},
    {CLASS_LICH,              20},
    {CLASS_DRAGOON,           40},
    {CLASS_LANCER,            40},
    {CLASS_DRAGON_KNIGHT,     40},
    {CLASS_DREAD_LANCER,      40}
};
static constexpr IndexedArray<int, CLASS_FIRST, CLASS_LAST> pBaseManaByClass = {
    {CLASS_KNIGHT,            0},
    {CLASS_CAVALIER,          0},
    {CLASS_CHAMPION,          0},
    {CLASS_BLACK_KNIGHT,      0},
    {CLASS_THIEF,             0},
    {CLASS_ROGUE,             0},
    {CLASS_SPY,               0},
    {CLASS_ASSASSIN,          0},
    {CLASS_MONK,              0},
    {CLASS_INITIATE,          0},
    {CLASS_MASTER,            0},
    {CLASS_NINJA,             0},
    {CLASS_PALADIN,           5},
    {CLASS_CRUSADER,          5},
    {CLASS_HERO,              5},
    {CLASS_VILLIAN,           5},
    {CLASS_ARCHER,            5},
    {CLASS_WARRIOR_MAGE,      5},
    {CLASS_MASTER_ARCHER,     5},
    {CLASS_SNIPER,            5},
    {CLASS_RANGER,            0},
    {CLASS_HUNTER,            0},
    {CLASS_RANGER_LORD,       0},
    {CLASS_BOUNTY_HUNTER,     0},
    {CLASS_CLERIC,            10},
    {CLASS_PRIEST,            10},
    {CLASS_PRIEST_OF_SUN,     10},
    {CLASS_PRIEST_OF_MOON,    10},
    {CLASS_DRUID,             10},
    {CLASS_GREAT_DRUID,       10},
    {CLASS_ARCH_DRUID,        10},
    {CLASS_WARLOCK,           10},
    {CLASS_SORCERER,          15},
    {CLASS_WIZARD,            15},
    {CLASS_ARCHAMGE,          15},
    {CLASS_LICH,              15},
    {CLASS_DRAGOON,            5},
    {CLASS_LANCER,             5},
    {CLASS_DRAGON_KNIGHT,      5},
    {CLASS_DREAD_LANCER,       5}
};

static constexpr IndexedArray<int, CLASS_FIRST, CLASS_LAST> pBaseHealthPerLevelByClass = {
    {CLASS_KNIGHT,            5},
    {CLASS_CAVALIER,          7},
    {CLASS_CHAMPION,          9},
    {CLASS_BLACK_KNIGHT,      9},
    {CLASS_THIEF,             4},
    {CLASS_ROGUE,             6},
    {CLASS_SPY,               8},
    {CLASS_ASSASSIN,          8},
    {CLASS_MONK,              5},
    {CLASS_INITIATE,          6},
    {CLASS_MASTER,            8},
    {CLASS_NINJA,             8},
    {CLASS_PALADIN,           4},
    {CLASS_CRUSADER,          5},
    {CLASS_HERO,              6},
    {CLASS_VILLIAN,           6},
    {CLASS_ARCHER,            3},
    {CLASS_WARRIOR_MAGE,      4},
    {CLASS_MASTER_ARCHER,     6},
    {CLASS_SNIPER,            6},
    {CLASS_RANGER,            4},
    {CLASS_HUNTER,            5},
    {CLASS_RANGER_LORD,       6},
    {CLASS_BOUNTY_HUNTER,     6},
    {CLASS_CLERIC,            2},
    {CLASS_PRIEST,            3},
    {CLASS_PRIEST_OF_SUN,     4},
    {CLASS_PRIEST_OF_MOON,    4},
    {CLASS_DRUID,             2},
    {CLASS_GREAT_DRUID,       3},
    {CLASS_ARCH_DRUID,        4},
    {CLASS_WARLOCK,           4},
    {CLASS_SORCERER,          2},
    {CLASS_WIZARD,            3},
    {CLASS_ARCHAMGE,          3},
    {CLASS_LICH,              3},
    {CLASS_DRAGOON,           4},
    {CLASS_LANCER,            6},
    {CLASS_DRAGON_KNIGHT,     8},
    {CLASS_DREAD_LANCER,      8}
};
static constexpr IndexedArray<int, CLASS_FIRST, CLASS_LAST> pBaseManaPerLevelByClass = {
    {CLASS_KNIGHT,            0},
    {CLASS_CAVALIER,          0},
    {CLASS_CHAMPION,          0},
    {CLASS_BLACK_KNIGHT,      0},
    {CLASS_THIEF,             0},
    {CLASS_ROGUE,             1},
    {CLASS_SPY,               1},
    {CLASS_ASSASSIN,          1},
    {CLASS_MONK,              0},
    {CLASS_INITIATE,          1},
    {CLASS_MASTER,            1},
    {CLASS_NINJA,             1},
    {CLASS_PALADIN,           1},
    {CLASS_CRUSADER,          2},
    {CLASS_HERO,              3},
    {CLASS_VILLIAN,           3},
    {CLASS_ARCHER,            1},
    {CLASS_WARRIOR_MAGE,      2},
    {CLASS_MASTER_ARCHER,     3},
    {CLASS_SNIPER,            3},
    {CLASS_RANGER,            0},
    {CLASS_HUNTER,            2},
    {CLASS_RANGER_LORD,       3},
    {CLASS_BOUNTY_HUNTER,     3},
    {CLASS_CLERIC,            3},
    {CLASS_PRIEST,            4},
    {CLASS_PRIEST_OF_SUN,     5},
    {CLASS_PRIEST_OF_MOON,    5},
    {CLASS_DRUID,             3},
    {CLASS_GREAT_DRUID,       4},
    {CLASS_ARCH_DRUID,        5},
    {CLASS_WARLOCK,           5},
    {CLASS_SORCERER,          3},
    {CLASS_WIZARD,            4},
    {CLASS_ARCHAMGE,          6},
    {CLASS_LICH,              6},
    {CLASS_DRAGOON,           2},
    {CLASS_LANCER,            3},
    {CLASS_DRAGON_KNIGHT,     5},
    {CLASS_DREAD_LANCER,      5}
};

static constexpr IndexedArray<std::array<int, 19>, ATTRIBUTE_FIRST_STAT, ATTRIBUTE_LAST_STAT> pConditionAttributeModifier = {
    {ATTRIBUTE_MIGHT,         {100, 100, 100, 120, 50, 200, 75, 60, 50, 30, 25, 10, 100, 100, 100, 100, 100, 100, 100}},
    {ATTRIBUTE_INTELLIGENCE,  {100, 100, 100, 50, 25, 10, 100, 100, 75, 60, 50, 30, 100, 100, 100, 100, 100, 1, 100}},
    {ATTRIBUTE_PERSONALITY,   {100, 100, 100, 50, 25, 10, 100, 100, 75, 60, 50, 30, 100, 100, 100, 100, 100, 1, 100}},
    {ATTRIBUTE_ENDURANCE,     {100, 100, 100, 100, 50, 150, 75, 60, 50, 30, 25, 10, 100, 100, 100, 100, 100, 100, 100}},
    {ATTRIBUTE_ACCURACY,      {100, 100, 100, 50, 10, 100, 75, 60, 50, 30, 25, 10, 100, 100, 100, 100, 100, 50, 100}},
    {ATTRIBUTE_SPEED,         {100, 100, 100, 120, 20, 120, 75, 60, 50, 30, 25, 10, 100, 100, 100, 100, 100, 50, 100}},
    {ATTRIBUTE_LUCK,          {100, 100, 100, 100, 200, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100}}
};

static constexpr IndexedArray<std::array<int, 4>, ATTRIBUTE_FIRST_STAT, ATTRIBUTE_LAST_STAT> pAgingAttributeModifier = {
    {ATTRIBUTE_MIGHT,         {100, 75, 40, 10}},
    {ATTRIBUTE_INTELLIGENCE,  {100, 150, 100, 10}},
    {ATTRIBUTE_PERSONALITY,   {100, 150, 100, 10}},
    {ATTRIBUTE_ENDURANCE,     {100, 75, 40, 10}},
    {ATTRIBUTE_ACCURACY,      {100, 100, 40, 10}},
    {ATTRIBUTE_SPEED,         {100, 100, 40, 10}},
    {ATTRIBUTE_LUCK,          {100, 100, 100, 100}}
};

static constexpr int pAgeingTable[4] = {50, 100, 150, 0xFFFF};

static constexpr int param_to_bonus_table[29] = {
    500, 400, 350, 300, 275, 250, 225, 200, 175, 150, 125, 100, 75, 50, 40,
    35,  30,  25,  21,  19,  17,  15,  13,  11,  9,   7,   5,   3,  0};
static constexpr int parameter_to_bonus_value[29] = {
    30, 25, 20, 19, 18, 17, 16, 15, 14, 13, 12, 11, 10, 9, 8,
    7,  6,  5,  4,  3,  2,  1,  0,  -1, -2, -3, -4, -5, -6};

static int requireMM8Class(Class classType) {
    const auto native = mm8::nativeClass(classType);
    if (!native)
        throw std::runtime_error("Non-MM8 class in MM8 character rules");
    return *native;
}

std::optional<int> customCreationPointBudget() {
    if (!engine->config->gameplay.FixCreationPointBudget.value())
        return std::nullopt;
    const char *flag = std::getenv("ENROTH_CREATION_POINT_POOL");
    if (!flag)
        return std::nullopt;
    const std::string_view value(flag);
    const char *end = value.data() + value.size();
    int points = 0;
    const auto [parsedEnd, error] = std::from_chars(value.data(), end, points);
    const int createdCharacters = engine->gameTitle() == GameTitle::MM8 ? 1 : static_cast<int>(pParty->pCharacters.size());
    if (error != std::errc() || parsedEnd != end || points < 10 * createdCharacters || points > 200 * createdCharacters)
        return std::nullopt;
    return points;
}

bool canFinishCreationPointAllocation() {
    const int remaining = CharacterCreation_GetUnspentAttributePointCount();
    if (remaining == 0)
        return true;
    if (remaining < 0 || !customCreationPointBudget())
        return false;

    for (const Character &character : pParty->pCharacters)
        for (Attribute stat : allStatAttributes())
            if (character.increasedCreationAttribute(stat, remaining) != character._stats[stat])
                return false;
    return true;
}

//----- (00490913) --------------------------------------------------------
int CharacterCreation_GetUnspentAttributePointCount() {
    const auto customBudget = customCreationPointBudget();
    if (engine->gameTitle() == GameTitle::MM8) {
        const Character &hero = pParty->pCharacters.rosterAt(0);
        std::array<int, mm8::kStatCount> stats;
        for (Attribute stat : allStatAttributes())
            stats[std::to_underlying(stat)] = hero._stats[stat];
        return mm8::creationPointsRemaining(mm8::characterClassForm(hero).rules.startingStats, stats, customBudget.value_or(mm8::kCreationPointBudget));
    }
    if (engine->gameTitle() == GameTitle::MM6) {
        int remaining = customBudget.value_or(50); // MM6.exe 0x4848D8.
        const mm6::CreationRules &rules = mm6::creationRules();
        for (const Character &character : pParty->pCharacters) {
            const int classId = std::to_underlying(character.classType);
            if (!mm6::isValidClass(classId))
                throw std::runtime_error("Invalid MM6 class ID in creation party");
            const auto &base = rules.startingStats[mm6::classFamily(classId)];
            for (Attribute stat : allStatAttributes())
                remaining += base[std::to_underlying(stat)] - character._stats[stat];
        }
        return remaining;
    }

    int CurrentStatValue;
    int RemainingStatPoints = customBudget.value_or(50); // MM7-Rel.exe 0x490912.
    int StatBaseValue;
    int PenaltyMult;
    int BonusMult;

    for (Character &character : pParty->pCharacters) {
        for (Attribute statNum : allStatAttributes()) {
            CurrentStatValue = character._stats[statNum];
            StatBaseValue = creationAttribute(character, statNum).uBaseValue;

            if (CurrentStatValue >= StatBaseValue) {  // bonus or penalty increase
                PenaltyMult = creationAttribute(character, statNum).uDroppedStep;
                BonusMult = creationAttribute(character, statNum).uBaseStep;
            } else {  // less than base
                PenaltyMult = creationAttribute(character, statNum).uBaseStep;
                BonusMult = creationAttribute(character, statNum).uDroppedStep;
            }

            RemainingStatPoints +=
                PenaltyMult * (StatBaseValue - CurrentStatValue) / BonusMult;
        }
    }

    return RemainingStatPoints;
}

//----- (00427730) --------------------------------------------------------
bool Character::CanCastSpell(int uRequiredMana) {
    if (engine->config->debug.AllMagic.value()) {
        return true;
    }
    if (mana >= uRequiredMana) {  // enough mana
        return true;
    }

    // not enough mana
    return false;
}

void Character::SpendMana(int uRequiredMana) {
    if (engine->config->debug.AllMagic.value()) {
        return;
    }
    assert(mana >= uRequiredMana);
    mana -= uRequiredMana; // remove mana required for spell
}

//----- (004BE2DD) --------------------------------------------------------
void Character::SalesProcess(InventoryEntry entry, HouseId houseId) {
    float shop_mult = houseTable[houseId].fPriceMultiplier;
    int sell_price = PriceCalculator::itemSellingPriceForPlayer(this, *entry, shop_mult);

    if (engine->gameTitle() == GameTitle::MM8)
        mm8::recordArtifactSale(&pParty->mm8ArtifactRecovery, entry->itemId);

    // remove item and add gold
    inventory.take(entry);
    pParty->AddGold(sell_price);
}

//----- (0043EEF3) --------------------------------------------------------
bool Character::NothingOrJustBlastersEquipped() const {
    for (InventoryConstEntry entry : inventory.equipment())
        if (!isAncientWeapon(entry->itemId))
            return false;
    return true; // nothing or just blaster equipped
}

//----- (004B8040) --------------------------------------------------------
int Character::GetConditionDaysPassed(Condition condition) const {
    // PS - CHECK ?? is this the intedned behavior - RETURN
    // NUMBER OF DAYS CONDITION HAS BEEN ACTIVE FOR

    if (!this->conditions.has(condition))
        return 0;

    Time playtime = pParty->GetPlayingTime();
    Time condtime = this->conditions.get(condition);
    Duration diff = playtime - condtime;

    return diff.days() + 1;
}

//----- (004160CA) --------------------------------------------------------
void Character::ItemsPotionDmgBreak(int count) {
    if (engine && engine->gameTitle() == GameTitle::MM8) {
        std::vector<InventoryEntry> candidates;
        for (InventoryEntry item : inventory.entries())
            if (std::to_underlying(item->itemId) >= 1 && std::to_underlying(item->itemId) <= 151)
                candidates.push_back(item); // Native 0x415BCF scans all physical records, equipped and packed.
        if (candidates.empty())
            return;
        if (!count) {
            for (InventoryEntry item : candidates)
                if (!(item->flags & ITEM_HARDENED)) // Native break-all already preserves hardened items.
                    item->flags |= ITEM_BROKEN;
        } else {
            const bool fixed = engine->config->gameplay.FixMM8AlchemyHardenedItems.value();
            for (int i = 0; i < count; ++i) {
                if (!fixed) {
                    // Native guards sequential candidates, then chooses a random target. Its zero-filled
                    // index array names physical record0 after the candidate frontier, even if vacant.
                    InventoryEntry guard = inventory.entry(i < static_cast<int>(candidates.size()) ? candidates[i].index() : 0);
                    const ItemFlags flags = guard ? guard->flags : inventory.vacantItem(0).flags;
                    if (flags & ITEM_HARDENED)
                        continue;
                }
                InventoryEntry target = candidates[grng->random(candidates.size())];
                if (!fixed || !(target->flags & ITEM_HARDENED))
                    target->flags |= ITEM_BROKEN;
            }
        }
        return;
    }
    std::vector<InventoryEntry> entries;
    for (InventoryEntry entry : inventory.entries())
        if (isRegular(entry->itemId))
            entries.push_back(entry);

    if (entries.empty())
        return;

    if (count) {
        for (int i = 0; i < count; ++i) {
            InventoryEntry indexbreak = entries[grng->random(entries.size())];

            if (!(indexbreak->flags & ITEM_HARDENED))
                indexbreak->flags |= ITEM_BROKEN;
        }
    } else {
        for (InventoryEntry entry : entries) // break everything on eradication, item hardening doesn't help in this case.
            entry->flags |= ITEM_BROKEN;
    }
}

//----- (00492C0B) --------------------------------------------------------
bool Character::CanAct() const {
    if (this->IsAsleep() || this->IsParalyzed() || this->IsUnconcious() ||
        this->IsDead() || this->IsPetrified() || this->IsEradicated())

        return false;
    else
        return true;
}

//----- (00492C40) --------------------------------------------------------
bool Character::CanSteal() const {
    return getActualSkillValue(SKILL_STEALING).level() != 0;
}

//----- (00492C4E) --------------------------------------------------------
std::optional<mm8::AppearanceSelection> Character::mm8DisplayedAppearance() const {
    if (mm8Appearance)
        return mm8Appearance;
    if (mm8RecruitAppearance && mm8RecruitAppearance->nativeShadow == uCurrentFace)
        return mm8RecruitAppearance->selection;
    return std::nullopt;
}

bool Character::CanEquip_RaceAndAlignmentCheck(ItemId uItemID) const {
    if (engine->gameTitle() == GameTitle::MM8) {
        if (!pItemTable->items.indices().contains(uItemID) || !mm8::nativeClass(classType))
            return false;
        const auto &form = mm8::characterClassForm(*this);
        if (!mm8::classFormAllowsArtifact(form, std::to_underlying(uItemID)))
            return false;
        const ItemData &definition = pItemTable->items[uItemID];
        const ItemType type = definition.type;
        if (engine->config->gameplay.FixMM8TrollPlateArmor.value() && mm8::isPlateArmorOnTrollBody(uCurrentFace, type, definition.skill))
            return false;
        if (!mm8::enhancedMinotaurAllowsItemType(form.identity, type))
            return false;
        const auto appearance = mm8DisplayedAppearance();
        if (!appearance)
            return mm8::canWearByAppearance(uCurrentFace, type);
        const auto slot = mm8::equipSlot(type);
        if (!slot)
            return true; // Consumables still reach their ordinary item-use path.
        if (!engine->_mm8SessionResources || !engine->_mm8SessionResources->view().appearances)
            return false;
        try {
            const std::array equipment = {mm8::AppearanceEquippedItem{*slot, std::to_underlying(uItemID), 0, type}};
            (void)mm8::makeAppearanceScene(*engine->_mm8SessionResources->view().appearances,
                {uCurrentFace, appearance->appearance}, appearance->model, equipment, true);
            return true;
        } catch (const Exception &) {
            return false;
        }
    }
    if (pItemTable->items.indices().contains(uItemID) &&
        !minotaur::equipmentAllowed(engine->gameTitle(), classType, uCurrentFace, pItemTable->items[uItemID].type, uPrevFace))
        return false;
    if (engine->gameTitle() == GameTitle::MM6)
        return true; // MM7's named artifact race/alignment rules do not apply to MM6 item IDs.
    switch (uItemID) {
        case ITEM_RELIC_ETHRICS_STAFF:
        case ITEM_RELIC_OLD_NICK:
        case ITEM_RELIC_TWILIGHT:
            return pParty->isPartyEvil();
            break;

        case ITEM_RELIC_TALEDONS_HELM:
        case ITEM_RELIC_JUSTICE:
            return pParty->isPartyGood();
            break;

        case ITEM_ARTIFACT_ELFBANE:
            return IsRaceGoblin() || GetRace() == RACE_MINOTAUR;
            break;

        case ITEM_ARTIFACT_MINDS_EYE:
            return IsRaceHuman();
            break;

        case ITEM_ARTIFACT_ELVEN_CHAINMAIL:
            return IsRaceElf();
            break;

        case ITEM_ARTIFACT_FORGE_GAUNTLETS:
            return IsRaceDwarf() || GetRace() == RACE_MINOTAUR;
            break;

        case ITEM_ARTIFACT_HEROS_BELT:
            return IsMale();
            break;

        case ITEM_ARTIFACT_LADYS_ESCORT:
            return IsFemale();
            break;

        case ITEM_QUEST_WETSUIT:
            return NothingOrJustBlastersEquipped();
            break;

        default:
            return 1;
            break;
    }
}

//----- (00492D65) --------------------------------------------------------
void Character::SetCondition(Condition condition, int blockable) {
    if (conditions.has(condition))  // cant get the same condition twice
        return;

    if (blockable && blockCondition(this, condition))
        return;

    switch (condition) {  // conditions noises
        case CONDITION_CURSED:
            playReaction(SPEECH_CURSED);
            break;
        case CONDITION_WEAK:
            playReaction(SPEECH_WEAK);
            break;
        case CONDITION_SLEEP:
            break;  // nosound
        case CONDITION_FEAR:
            playReaction(SPEECH_FEAR);
            break;
        case CONDITION_DRUNK:
            playReaction(SPEECH_DRUNK);
            break;
        case CONDITION_INSANE:
            playReaction(SPEECH_INSANE);
            break;

        case CONDITION_POISON_WEAK:
        case CONDITION_POISON_MEDIUM:
        case CONDITION_POISON_SEVERE:
            playReaction(SPEECH_POISONED);
            break;

        case CONDITION_DISEASE_WEAK:
        case CONDITION_DISEASE_MEDIUM:
        case CONDITION_DISEASE_SEVERE:
            playReaction(SPEECH_DISEASED);
            break;

        case CONDITION_PARALYZED:
            break;  // nosound

        case CONDITION_UNCONSCIOUS:
            playReaction(SPEECH_UNCONSCIOUS);
            if (health > 0) {
                health = 0;
            }
            break;

        case CONDITION_DEAD:
            playReaction(SPEECH_DEAD);
            if (health > 0) {
                health = 0;
            }
            if (mana > 0) {
                mana = 0;
            }
            break;

        case CONDITION_PETRIFIED:
            playReaction(SPEECH_PETRIFIED);
            break;

        case CONDITION_ERADICATED:
            playReaction(SPEECH_ERADICATED);
            if (health > 0) {
                health = 0;
            }
            if (mana > 0) {
                mana = 0;
            }
            break;

        case CONDITION_ZOMBIE:
            assert(classType != CLASS_LICH);

            if (engine->gameTitle() == GameTitle::MM7) { // MM8 has no zombie face. Its faces 23 and 24 are class faces.
                uPrevFace = uCurrentFace;
                uPrevVoiceID = uVoiceID;

                if (IsMale()) {
                    uCurrentFace = 23;
                    uVoiceID = 23;
                } else {
                    uCurrentFace = 24;
                    uVoiceID = 24;
                }
                GameUI_ReloadPlayerPortraits(characterIndex(), uCurrentFace);
            }
            // MM6's zombie portrait/voice source is not reconciled yet; keep
            // its verified vanilla face instead of selecting an MM7-only ID.

            playReaction(SPEECH_CHEATED_DEATH);
            break;

        default:
            break;
    }

    int playersBefore = 0;
    for (Character &character : pParty->pCharacters) {  // count active players before activating condition
        playersBefore += character.CanAct() ? 1 : 0;
    }

    conditions.set(condition, pParty->GetPlayingTime());  // set condition

    int playersAfter = 0;
    Character *remainingPlayer = nullptr;
    for (Character &character : pParty->pCharacters) {
        if (character.CanAct()) {
            remainingPlayer = &character;
            playersAfter++;
        }
    }

    if ((playersBefore == 2) && (playersAfter == 1)) { // if was 2 and now down to 1 - "its just you and me now"
        remainingPlayer->playReaction(SPEECH_LAST_MAN_STANDING);
    }

    return;
}

void Character::ResetCondition(Condition condition) {
    if (!conditions.has(condition)) {
        return;
    }

    conditions.reset(condition);

    switch (condition) {
        case CONDITION_ZOMBIE:
            if (engine->gameTitle() == GameTitle::MM7) {
                uCurrentFace = uPrevFace;
                uVoiceID = uPrevVoiceID;
                GameUI_ReloadPlayerPortraits(characterIndex(), uCurrentFace);
            }
            break;

        default:
            break;
    }
}

void Character::ResetAllConditions() {
    if (engine->gameTitle() == GameTitle::MM7)
        ResetCondition(CONDITION_ZOMBIE);
    conditions.resetAll();
}

//----- (00492700) --------------------------------------------------------
bool Character::HasSkill(Skill skill) const {
    if (getSkillValue(skill)) {
        return true;
    } else {
        // TODO(captainurist): this doesn't belong to a getter!!!
        engine->_statusBar->setEvent(LSTR_S_DOES_NOT_HAVE_THE_SKILL, this->name);
        return false;
    }
}

//----- (0049107D) --------------------------------------------------------
int Character::GetBodybuilding() const {
    int multiplier =
        GetMultiplierForSkillLevel(SKILL_BODYBUILDING, 1, 2, 3, 5);

    return multiplier * getActualSkillValue(SKILL_BODYBUILDING).level();
}

//----- (004910A8) --------------------------------------------------------
int Character::GetMeditation() const {
    int multiplier =
        GetMultiplierForSkillLevel(SKILL_MEDITATION, 1, 2, 3, 5);

    return multiplier * getActualSkillValue(SKILL_MEDITATION).level();
}

//----- (004910D3) --------------------------------------------------------
bool Character::CanIdentify(const Item &item) const {
    CombinedSkillValue val = getActualSkillValue(SKILL_ITEM_ID);
    int multiplier =
        GetMultiplierForSkillLevel(SKILL_ITEM_ID, 1, 2, 3, 5);

    if (CheckHiredNPCSpeciality(NPC_PROFESSION_SCHOLAR) || val.mastery() == MASTERY_GRANDMASTER)  // always identify
        return true;

    // check item level against skill
    bool result = (multiplier * val.level()) >=
                  pItemTable->items[item.itemId].identifyAndRepairDifficulty;

    return result;
}

//----- (00491151) --------------------------------------------------------
bool Character::CanRepair(const Item &item) const {
    CombinedSkillValue val = getActualSkillValue(SKILL_REPAIR);
    int multiplier = GetMultiplierForSkillLevel(SKILL_REPAIR, 1, 2, 3, 5);

    // TODO(Nik-RE-dev): is check for boots correct?
    if (CheckHiredNPCSpeciality(NPC_PROFESSION_SMITH) && item.isWeapon() ||
        CheckHiredNPCSpeciality(NPC_PROFESSION_ARMORER) && item.isArmor() ||
        CheckHiredNPCSpeciality(NPC_PROFESSION_ALCHEMIST) && item.type() >= ITEM_TYPE_BOOTS)
        return true;  // check against hired help

    if (val.mastery() == MASTERY_GRANDMASTER)  // gm repair
        return true;

    // check item level against skill
    bool result = (multiplier * val.level()) >=
                  pItemTable->items[item.itemId].identifyAndRepairDifficulty;

    return result;
}

//----- (0049125A) --------------------------------------------------------
int Character::GetPerception() const {
    CombinedSkillValue val = getActualSkillValue(SKILL_PERCEPTION);
    int multiplier =
        GetMultiplierForSkillLevel(SKILL_PERCEPTION, 1, 2, 3, 5);

    if (val.mastery() == MASTERY_GRANDMASTER)  // gm percept
        return 10000;

    return multiplier * val.level();
}

//----- (004912B0) --------------------------------------------------------
int Character::GetDisarmTrap() const {
    if (engine->gameTitle() == GameTitle::MM8) { // MM8-Rel.exe 0x491FED.
        const CombinedSkillValue actual = getActualSkillValue(SKILL_TRAP_DISARM);
        if (actual.mastery() == MASTERY_GRANDMASTER) // 0x456F57 reads the mastery of the actual skill.
            return 10000;
        const CombinedSkillValue learned = getSkillValue(SKILL_TRAP_DISARM);
        static constexpr std::array<int, 5> multipliers = {1, 1, 2, 3, 5}; // 0x491E52, by the learned skill's mastery.
        const int level = wearsEnchantedItem(ITEM_ENCHANTMENT_OF_THIEVERY) ? 2 * actual.level() : actual.level(); // 0x48EB4B(35).
        return level + (multipliers[std::to_underlying(learned.mastery())] - 1) * learned.level();
    }
    CombinedSkillValue val = getActualSkillValue(SKILL_TRAP_DISARM);
    int multiplier =
        GetMultiplierForSkillLevel(SKILL_TRAP_DISARM, 1, 2, 3, 5);

    if (val.mastery() == MASTERY_GRANDMASTER)  // gm disarm
        return 10000;

    if (wearsEnchantedItem(ITEM_ENCHANTMENT_OF_THIEVERY))  // item has increased disarm
        multiplier++;

    return multiplier * val.level();
}

int Character::learningPercent() const {
    int hirelingBonus = 0;
    if (CheckHiredNPCSpeciality(NPC_PROFESSION_TEACHER)) hirelingBonus = 10;
    if (CheckHiredNPCSpeciality(NPC_PROFESSION_INSTRUCTOR)) hirelingBonus += 15;
    if (CheckHiredNPCSpeciality(NPC_PROFESSION_SCHOLAR)) hirelingBonus += 5;

    int skill = getActualSkillValue(SKILL_LEARNING).level();

    if (skill) {
        int multiplier = GetMultiplierForSkillLevel(SKILL_LEARNING, 1, 2, 3, 5);

        return hirelingBonus + multiplier * skill + 9;
    } else {
        return hirelingBonus;
    }
}

//----- (0048C855) --------------------------------------------------------
int Character::GetBaseMight() const {
    return GetBaseStat(ATTRIBUTE_MIGHT);
}

//----- (0048C86C) --------------------------------------------------------
int Character::GetBaseIntelligence() const {
    return GetBaseStat(ATTRIBUTE_INTELLIGENCE);
}

//----- (0048C883) --------------------------------------------------------
int Character::GetBasePersonality() const {
    return GetBaseStat(ATTRIBUTE_PERSONALITY);
}

//----- (0048C89A) --------------------------------------------------------
int Character::GetBaseEndurance() const {
    return GetBaseStat(ATTRIBUTE_ENDURANCE);
}

//----- (0048C8B1) --------------------------------------------------------
int Character::GetBaseAccuracy() const {
    return GetBaseStat(ATTRIBUTE_ACCURACY);
}

//----- (0048C8C8) --------------------------------------------------------
int Character::GetBaseSpeed() const {
    return GetBaseStat(ATTRIBUTE_SPEED);
}

//----- (0048C8DF) --------------------------------------------------------
int Character::GetBaseLuck() const {
    return GetBaseStat(ATTRIBUTE_LUCK);
}

int Character::GetBaseStat(Attribute stat) const {
    return this->_stats[stat] + GetItemsBonus(stat);
}

//----- (0048C8F6) --------------------------------------------------------
int Character::GetBaseLevel() const {
    return this->uLevel + GetItemsBonus(ATTRIBUTE_LEVEL);
}

//----- (0048C90D) --------------------------------------------------------
int Character::GetActualLevel() const {
    return uLevel + sLevelModifier +
           GetMagicalBonus(ATTRIBUTE_LEVEL) +
           GetItemsBonus(ATTRIBUTE_LEVEL);
}

//----- (0048C93C) --------------------------------------------------------
int Character::GetActualMight() const {
    return GetActualStat(ATTRIBUTE_MIGHT);
}

//----- (0048C9C2) --------------------------------------------------------
int Character::GetActualIntelligence() const {
    return GetActualStat(ATTRIBUTE_INTELLIGENCE);
}

//----- (0048CA3F) --------------------------------------------------------
int Character::GetActualPersonality() const {
    return GetActualStat(ATTRIBUTE_PERSONALITY);
}

//----- (0048CABC) --------------------------------------------------------
int Character::GetActualEndurance() const {
    return GetActualStat(ATTRIBUTE_ENDURANCE);
}

//----- (0048CB39) --------------------------------------------------------
int Character::GetActualAccuracy() const {
    return GetActualStat(ATTRIBUTE_ACCURACY);
}

//----- (0048CBB6) --------------------------------------------------------
int Character::GetActualSpeed() const {
    return GetActualStat(ATTRIBUTE_SPEED);
}

//----- (0048CC33) --------------------------------------------------------
int Character::GetActualLuck() const {
    return GetActualStat(ATTRIBUTE_LUCK);
}

//----- (new function) --------------------------------------------------------
int Character::GetActualStat(Attribute stat) const {
    int attrValue = _stats[stat];
    int attrBonus = _statBonuses[stat];

    int uActualAge = this->sAgeModifier + GetBaseAge();
    int uAgeingMultiplier = 100;

    for (int i = 0; i < 4; ++i) {
        if (uActualAge >=
            pAgeingTable[i])  // is the character old enough to need attrib adjust
            uAgeingMultiplier = pAgingAttributeModifier[stat][i];
        else
            break;
    }

    float uConditionMult = 100.0f;
    if (engine->gameTitle() == GameTitle::MM6) {
        const Condition condition = mm6::actualStatCondition(GameTitle::MM6,
            [this](Condition candidate) { return conditions.has(candidate); });
        if (condition != CONDITION_GOOD)
            uConditionMult = pConditionAttributeModifier[stat][std::to_underlying(condition)];
    } else if (engine->gameTitle() != GameTitle::MM8 && this->conditions.hasNone({ CONDITION_DEAD, CONDITION_ERADICATED, CONDITION_PETRIFIED })) {
        for (Condition cond : allConditions())  // accumulate all condition effects
            if (this->conditions.has(cond))
                uConditionMult *= 0.01f * pConditionAttributeModifier[stat][std::to_underlying(cond)];  // weak from disease or poison ect
    }

    int magicBonus = GetMagicalBonus(stat);
    int itemBonus = GetItemsBonus(stat);

    int npcBonus = 0;
    if (stat == ATTRIBUTE_LUCK) {
        if (CheckHiredNPCSpeciality(NPC_PROFESSION_FOOL))
            npcBonus += 5;
        if (CheckHiredNPCSpeciality(NPC_PROFESSION_CHIMNEY_SWEEP))
            npcBonus += 20;
        if (CheckHiredNPCSpeciality(NPC_PROFESSION_PSYCHIC))
            npcBonus += 10;
    }

    if (engine->gameTitle() == GameTitle::MM8)
        return mm8::characterStatAfterAgeAndCondition(*this, stat) + magicBonus + itemBonus + attrBonus + npcBonus;
    return uConditionMult * uAgeingMultiplier * attrValue / 100 / 100 +
           magicBonus + itemBonus + attrBonus + npcBonus;
}

//----- (0048CCF5) --------------------------------------------------------
int Character::GetActualAttack(bool onlyMainHandDmg) const {
    int parbonus = GetParameterBonus(
        GetActualAccuracy());  // bonus points for steps of accuracy level
    int atkskillbonus = GetSkillBonus(
        ATTRIBUTE_ATTACK);  // bonus for skill with weapon
    int weapbonus = GetItemsBonus(ATTRIBUTE_ATTACK,
                                  onlyMainHandDmg);  // how good is weapon

    return parbonus + atkskillbonus + weapbonus +
           GetMagicalBonus(ATTRIBUTE_ATTACK) +
           this->_some_attack_bonus;
}

//----- (0048CD45) --------------------------------------------------------
int Character::GetMeleeDamageMinimal() const {
    int parbonus = GetParameterBonus(GetActualMight());
    int weapbonus = GetItemsBonus(ATTRIBUTE_MELEE_DMG_MIN) + parbonus;
    int atkskillbonus =
        GetSkillBonus(ATTRIBUTE_MELEE_DMG_BONUS) + weapbonus;

    int result = _melee_dmg_bonus +
                 GetMagicalBonus(ATTRIBUTE_MELEE_DMG_BONUS) +
                 atkskillbonus;

    if (result < 1) result = 1;

    return result;
}

//----- (0048CD90) --------------------------------------------------------
int Character::GetMeleeDamageMaximal() const {
    int parbonus = GetParameterBonus(GetActualMight());
    int weapbonus = GetItemsBonus(ATTRIBUTE_MELEE_DMG_MAX) + parbonus;
    int atkskillbonus =
        GetSkillBonus(ATTRIBUTE_MELEE_DMG_BONUS) + weapbonus;

    int result = this->_melee_dmg_bonus +
                 GetMagicalBonus(ATTRIBUTE_MELEE_DMG_BONUS) +
                 atkskillbonus;

    if (result < 1) result = 1;

    return result;
}

//----- (0048CDDB) --------------------------------------------------------
int Character::CalculateMeleeDamageTo(bool ignoreSkillBonus, bool ignoreOffhand,
                                      MonsterId uTargetActorID) {
    int mainWpnDmg = 0;
    int offHndWpnDmg = 0;

    if (IsUnarmed()) {  // no weapons
        mainWpnDmg = grng->random(3) + 1;
    } else {
        if (InventoryEntry mainHandItem = inventory.functionalEntry(ITEM_SLOT_MAIN_HAND)) {
            bool addOneDice = false;
            if (mainHandItem->skill() == SKILL_SPEAR &&
                !this->inventory.entry(ITEM_SLOT_OFF_HAND))  // using spear in two hands adds a dice roll
                addOneDice = true;

            mainWpnDmg = CalculateMeleeDmgToEnemyWithWeapon(
                mainHandItem.get(), uTargetActorID, addOneDice);
        }

        if (!ignoreOffhand) {
            if (InventoryEntry offHandItem = inventory.functionalEntry(ITEM_SLOT_OFF_HAND)) {  // has second hand got a weapon that not a shield
                if (!offHandItem->isShield()) {
                    offHndWpnDmg = CalculateMeleeDmgToEnemyWithWeapon(
                        offHandItem.get(), uTargetActorID, false);
                }
            }
        }
    }

    int dmgSum = mainWpnDmg + offHndWpnDmg;

    if (!ignoreSkillBonus) {
        int mightBonus = GetParameterBonus(GetActualMight());
        int mightAndSkillbonus =
            GetSkillBonus(ATTRIBUTE_MELEE_DMG_BONUS) + mightBonus;
        dmgSum += this->_melee_dmg_bonus +
                  GetMagicalBonus(ATTRIBUTE_MELEE_DMG_BONUS) +
                  mightAndSkillbonus;
    }

    if (dmgSum < 1) dmgSum = 1;

    return dmgSum;
}

int Character::CalculateMeleeDmgToEnemyWithWeapon(Item *weapon,
                                                  MonsterId uTargetActorID,
                                                  bool addOneDice) {
    ItemId itemId = weapon->itemId;
    int diceCount = pItemTable->items[itemId].damageDice;

    if (addOneDice) diceCount++;

    int diceSides = pItemTable->items[itemId].damageRoll;
    int diceResult = 0;

    for (int i = 0; i < diceCount; i++) {  // roll dice
        diceResult += grng->random(diceSides) + 1;
    }

    int totalDmg =
            pItemTable->items[itemId].damageMod + diceResult;  // add modifer

    if (engine->gameTitle() == GameTitle::MM6) {
        if (uTargetActorID > MONSTER_INVALID && mm6::weaponSlays(itemId, weapon->specialEnchantment, std::to_underlying(uTargetActorID)))
            totalDmg *= 2;
    } else if (engine->gameTitle() == GameTitle::MM8) {
        if (mm8::weaponSlays(mm8::weaponSlayingRules(), std::to_underlying(itemId),
                std::to_underlying(weapon->specialEnchantment), std::to_underlying(uTargetActorID),
                weapon == inventory.functionalEntry(ITEM_SLOT_MAIN_HAND).get()))
            totalDmg *= 2;
    } else if (uTargetActorID > MONSTER_INVALID) {  // if an actor has been provided
        ItemEnchantment enchType =
            weapon->specialEnchantment;  // check against enchantments

        if (supertypeForMonsterId(uTargetActorID) == MONSTER_SUPERTYPE_UNDEAD &&
            (enchType == ITEM_ENCHANTMENT_UNDEAD_SLAYING || itemId == ITEM_ARTIFACT_GHOULSBANE ||
             itemId == ITEM_ARTIFACT_GIBBET || itemId == ITEM_RELIC_JUSTICE)) {
            totalDmg *= 2;  // double damage vs undead
        } else if (supertypeForMonsterId(uTargetActorID) == MONSTER_SUPERTYPE_KREEGAN &&
                   (enchType == ITEM_ENCHANTMENT_DEMON_SLAYING || itemId == ITEM_ARTIFACT_GIBBET)) {
            totalDmg *= 2;  // double damage vs devils
        } else if (supertypeForMonsterId(uTargetActorID) == MONSTER_SUPERTYPE_DRAGON &&
                   (enchType == ITEM_ENCHANTMENT_DRAGON_SLAYING || itemId == ITEM_ARTIFACT_GIBBET)) {
            totalDmg *= 2;  // double damage vs dragons
        } else if (supertypeForMonsterId(uTargetActorID) == MONSTER_SUPERTYPE_ELF &&
                   (enchType == ITEM_ENCHANTMENT_ELF_SLAYING || itemId == ITEM_RELIC_OLD_NICK ||
                    (engine->gameTitle() == GameTitle::MM7 && itemId == ITEM_ARTIFACT_ELFBANE))) {
            totalDmg *= 2;  // double damage vs elf
        } else if (supertypeForMonsterId(uTargetActorID) == MONSTER_SUPERTYPE_TITAN &&
                   (enchType == ITEM_ENCHANTMENT_TITAN_SLAYING)) {
            totalDmg *= 2;  // double damage vs titan
        }
    }

    // master dagger triple damage backstab
    // Vanilla bug: chance was fixed at 10%. Per GrayFace's documentation it
    // should scale at 1% per skill point (see issue #1721).
    CombinedSkillValue daggerSkill = getActualSkillValue(SKILL_DAGGER);
    if (daggerSkill.mastery() >= MASTERY_MASTER &&
        weapon->skill() == SKILL_DAGGER && grng->random(100) < daggerSkill.level())
        totalDmg *= 3;

    return totalDmg;
}

//----- (0048D0B9) --------------------------------------------------------
int Character::GetRangedAttack() {
    InventoryConstEntry mainHandItem = inventory.entry(ITEM_SLOT_MAIN_HAND);

    // blasters and charged wands
    if (mainHandItem && (isAncientWeapon(mainHandItem->itemId) || (mainHandItem->isWand() && mainHandItem->numCharges > 0))) {
        return GetActualAttack(true);
    } else { // bows
        int weapbonus = GetItemsBonus(ATTRIBUTE_RANGED_ATTACK) + GetParameterBonus(GetActualAccuracy());
        int skillbonus = GetSkillBonus(ATTRIBUTE_RANGED_ATTACK) + weapbonus;
        return this->_ranged_atk_bonus + GetMagicalBonus(ATTRIBUTE_RANGED_ATTACK) + skillbonus;
    }
}

//----- (0048D124) --------------------------------------------------------
int Character::GetRangedDamageMin() {
    int weapbonus = GetItemsBonus(ATTRIBUTE_RANGED_DMG_MIN);
    int skillbonus =
        GetSkillBonus(ATTRIBUTE_RANGED_DMG_BONUS) + weapbonus;
    int result = this->_ranged_dmg_bonus +
                 GetMagicalBonus(ATTRIBUTE_RANGED_DMG_BONUS) +
                 skillbonus;

    if (result < 0)  // cant be less than 0
        result = 0;

    return result;
}

//----- (0048D191) --------------------------------------------------------
int Character::GetRangedDamageMax() {
    int weapbonus = GetItemsBonus(ATTRIBUTE_RANGED_DMG_MAX);
    int skillbonus =
        GetSkillBonus(ATTRIBUTE_RANGED_DMG_BONUS) + weapbonus;
    int result = this->_ranged_dmg_bonus +
                 GetMagicalBonus(ATTRIBUTE_RANGED_DMG_BONUS) +
                 skillbonus;

    if (result < 0) result = 0;

    return result;
}

//----- (0048D1FE) --------------------------------------------------------
int Character::CalculateRangedDamageTo(MonsterId uMonsterInfoID) {
    InventoryEntry bow = inventory.functionalEntry(ITEM_SLOT_BOW);
    if (!bow)
        return 0;

    ItemEnchantment itemenchant = bow->specialEnchantment;

    signed int dmgperroll = pItemTable->items[bow->itemId].damageRoll;
    int damagefromroll = 0;
    int damage = 0;

    damagefromroll = grng->randomDice(pItemTable->items[bow->itemId].damageDice, dmgperroll);

    damage = pItemTable->items[bow->itemId].damageMod +
             damagefromroll;  // total damage

    if (engine->gameTitle() == GameTitle::MM6) {
        if (uMonsterInfoID != MONSTER_INVALID && mm6::weaponSlays(bow->itemId, itemenchant, std::to_underlying(uMonsterInfoID)))
            damage *= 2;
    } else if (engine->gameTitle() == GameTitle::MM8) {
        if (mm8::weaponSlays(mm8::weaponSlayingRules(), std::to_underlying(bow->itemId),
                std::to_underlying(itemenchant), std::to_underlying(uMonsterInfoID), false))
            damage *= 2;
    } else if (uMonsterInfoID != MONSTER_INVALID) {  // check against bow enchantments
        if (itemenchant == ITEM_ENCHANTMENT_UNDEAD_SLAYING &&
            supertypeForMonsterId(uMonsterInfoID) == MONSTER_SUPERTYPE_UNDEAD) {  // double damage vs undead
            damage *= 2;
        } else if (itemenchant == ITEM_ENCHANTMENT_DEMON_SLAYING &&
                   supertypeForMonsterId(uMonsterInfoID) == MONSTER_SUPERTYPE_KREEGAN) {  // double vs devils
            damage *= 2;
        } else if (itemenchant == ITEM_ENCHANTMENT_DRAGON_SLAYING &&
                   supertypeForMonsterId(uMonsterInfoID) == MONSTER_SUPERTYPE_DRAGON) {  // double vs dragons
            damage *= 2;
        } else if (itemenchant == ITEM_ENCHANTMENT_ELF_SLAYING &&
                   supertypeForMonsterId(uMonsterInfoID) == MONSTER_SUPERTYPE_ELF) {  // double vs elf
            damage *= 2;
        } else if (itemenchant == ITEM_ENCHANTMENT_TITAN_SLAYING &&
                   supertypeForMonsterId(uMonsterInfoID) == MONSTER_SUPERTYPE_TITAN) { // double vs titans
            damage *= 2;
        }
    }

    return damage + this->GetSkillBonus(ATTRIBUTE_RANGED_DMG_BONUS);
}

//----- (0048D2EA) --------------------------------------------------------
std::string Character::GetMeleeDamageString() {
    int min_damage;
    int max_damage;

    InventoryConstEntry mainHandItem = inventory.entry(ITEM_SLOT_MAIN_HAND);

    if (mainHandItem && mainHandItem->isWand() && mainHandItem->numCharges > 0) {
        return std::string(localization->str(LSTR_WAND));
    } else if (mainHandItem && isAncientWeapon(mainHandItem->itemId)) {
        min_damage = GetItemsBonus(ATTRIBUTE_MELEE_DMG_MIN);  // blasters
        max_damage = GetItemsBonus(ATTRIBUTE_MELEE_DMG_MAX);
    } else {
        min_damage = GetMeleeDamageMinimal();  // weapons
        max_damage = GetMeleeDamageMaximal();
    }

    if (min_damage == max_damage) {
        return fmt::format("{}", min_damage);
    } else {
        return fmt::format("{} - {}", min_damage, max_damage);
    }
}

//----- (0048D396) --------------------------------------------------------
std::string Character::GetRangedDamageString() {
    int min_damage;
    int max_damage;

    InventoryConstEntry mainHandItem = inventory.entry(ITEM_SLOT_MAIN_HAND);

    if (mainHandItem && mainHandItem->isWand() && mainHandItem->numCharges > 0) {
        return std::string(localization->str(LSTR_WAND));
    } else if (mainHandItem && isAncientWeapon(mainHandItem->itemId)) {
        min_damage = GetItemsBonus(ATTRIBUTE_MELEE_DMG_MIN, true);  // blasters
        max_damage = GetItemsBonus(ATTRIBUTE_MELEE_DMG_MAX, true);
    } else {
        min_damage = GetRangedDamageMin();  // weaposn
        max_damage = GetRangedDamageMax();
    }

    if (max_damage > 0) {
        if (min_damage == max_damage) {
            return fmt::format("{}", min_damage);
        } else {
            return fmt::format("{} - {}", min_damage, max_damage);
        }
    } else {
        return std::string("N/A");  // no bow equipped
    }
}

//----- (0048D45A) --------------------------------------------------------
bool Character::CanTrainToNextLevel() {
    int lvl = this->uLevel + 1;
    int neededExp = ((lvl * (lvl - 1)) / 2 * 1000);
    return this->experience >= neededExp;
}

//----- (0048D498) --------------------------------------------------------
Color Character::GetExperienceDisplayColor() {
    if (CanTrainToNextLevel())
        return ui_character_bonus_text_color;
    else
        return ui_character_default_text_color;
}

//----- (0048D4B3) --------------------------------------------------------
int Character::CalculateIncommingDamage(DamageType dmg_type, int dmg) {
    if (engine->gameTitle() == GameTitle::MM6)
        return mm6::characterIncomingDamage(*this, dmg_type, dmg, *grng);
    if (engine->gameTitle() == GameTitle::MM7 && classType == CLASS_LICH &&
        (dmg_type == DAMAGE_MIND || dmg_type == DAMAGE_BODY))
        return 0;

    int resist_value = 0;
    switch (dmg_type) {  // get resistance
        case DAMAGE_FIRE:
            resist_value = GetActualResistance(ATTRIBUTE_RESIST_FIRE);
            break;
        case DAMAGE_AIR:
            resist_value = GetActualResistance(ATTRIBUTE_RESIST_AIR);
            break;
        case DAMAGE_WATER:
            resist_value = GetActualResistance(ATTRIBUTE_RESIST_WATER);
            break;
        case DAMAGE_EARTH:
            resist_value = GetActualResistance(ATTRIBUTE_RESIST_EARTH);
            break;
        case DAMAGE_SPIRIT:
            resist_value = GetActualResistance(ATTRIBUTE_RESIST_SPIRIT);
            break;
        case DAMAGE_MIND:
            resist_value = GetActualResistance(ATTRIBUTE_RESIST_MIND);
            break;
        case DAMAGE_BODY:
            resist_value = GetActualResistance(ATTRIBUTE_RESIST_BODY);
            break;
        default:
            break;
    }

    // Native48E9B7..48E9CB belongs to the native Lich policy, separately from getter sentinel masks.
    if (engine->gameTitle() == GameTitle::MM8 && resist_value >= 65000 &&
        mm8::characterClassForm(*this).rules.highResistance == mm8::ClassHighResistancePolicy::CLASS_HIGH_RESISTANCE_NEGATE_AT_65000)
        return 0;

    // E4 fixes the native Vampire family's racial Mind sentinel. It does not turn an imported large elemental
    // resistance or a registered form's separate high-resistance policy into a new damage immunity.
    if (engine->gameTitle() == GameTitle::MM8 && engine->config->gameplay.FixMM8VampireMindImmunity.value() &&
        dmg_type == DAMAGE_MIND && resist_value >= 65000 && !mm8ClassForm &&
        (classType == CLASS_MM8_VAMPIRE || classType == CLASS_MM8_NOSFERATU))
        return 0;

    const int resistanceAndLuck = GetParameterBonus(GetActualLuck()) + resist_value;
    const bool nativeMM8 = engine->gameTitle() == GameTitle::MM8;
    const int res_rand_divider = nativeMM8 ? std::max(1, resistanceAndLuck + 30) : resistanceAndLuck + 30;

    // Native48E9D0 bypasses luck and RNG when resistance is zero.
    if (nativeMM8 ? resist_value != 0 : resistanceAndLuck > 0) {
        for (int i = 0; i < 4; i++) {
            if (grng->random(res_rand_divider) >= 30)
                dmg /= 2;  // damage reduction on successful check
            else
                break;
        }
    }

    InventoryConstEntry armor = inventory.functionalEntry(ITEM_SLOT_ARMOUR);
    if (dmg_type == DAMAGE_PHYSICAL && armor) { // physical damage and wearing armour
        Skill armor_skill = armor->skill();

        // master and above half incoming damage
        if (armor_skill == SKILL_PLATE) {
            if (getActualSkillValue(SKILL_PLATE).mastery() >= MASTERY_MASTER)
                return engine->gameTitle() == GameTitle::MM8 ? mm8::applyArmorDamageReduction(dmg, mm8::armorReductionRules().plate) : dmg / 2;
        }

        // grandmaster and chain damage reduce
        if (armor_skill == SKILL_CHAIN) {
            if (getActualSkillValue(SKILL_CHAIN).mastery() == MASTERY_GRANDMASTER)
                return engine->gameTitle() == GameTitle::MM8 ? mm8::applyArmorDamageReduction(dmg, mm8::armorReductionRules().chain) : dmg * 2 / 3;
        }
    }

    return dmg;
}

//----- (0048D676) --------------------------------------------------------
bool Character::IsUnarmed() const {
    InventoryConstEntry mainHandItem = inventory.functionalEntry(ITEM_SLOT_MAIN_HAND);
    InventoryConstEntry offHandItem = inventory.functionalEntry(ITEM_SLOT_OFF_HAND);
    return !mainHandItem && (!offHandItem || offHandItem->isShield());
}

//----- (0048D6D0) --------------------------------------------------------
bool Character::wearsEnchantedItem(ItemEnchantment enchantment) const {
    assert(enchantment != ITEM_ENCHANTMENT_NULL);
    for (InventoryConstEntry entry : inventory.functionalEquipment())
        if (entry->specialEnchantment == enchantment)
            return true;
    return false;
}

bool Character::hasPersonalFeatherFall() const {
    return wearsEnchantedItem(ITEM_ENCHANTMENT_OF_FEATHER_FALLING) ||
        wearsItem(engine && engine->gameTitle() == GameTitle::MM8 ? static_cast<ItemId>(522) : ITEM_ARTIFACT_HERMES_SANDALS);
}

//----- (0048D709) --------------------------------------------------------
bool Character::wearsItem(ItemId itemId) const {
    assert(itemId != ITEM_NULL);
    for (ItemSlot slot : itemSlotsForItemType(pItemTable->items[itemId].type))
        if (InventoryConstEntry entry = inventory.functionalEntry(slot); entry && entry->itemId == itemId)
            return true;
    return false;
}

//----- (0048D76C) --------------------------------------------------------
int Character::StealFromShop(
    Item *itemToSteal, int extraStealDifficulty, int reputation,
    int extraStealFine,
    int *fineIfFailed) {  // returns an int, but is the return value is compared
                          // to zero, so might change to bool

    // fineiffailed is changed!

    if (!itemToSteal || !CanAct()) {
        return 0;  // no item or cant act - no stealing
    } else {
        CombinedSkillValue val = this->getActualSkillValue(SKILL_STEALING);
        int itemValue = itemToSteal->GetValue();

        if (itemToSteal->isWeapon())
            itemValue *= 3;

        int currMaxItemValue = StealingRandomBonuses[grng->random(5)] + val.level() * StealingMasteryBonuses[val.mastery()];
        *fineIfFailed = 100 * (reputation + extraStealDifficulty) + itemValue;

        if (extraStealFine) {
            *fineIfFailed += 500;
        }

        if (grng->random(100) >= 5) {
            if (*fineIfFailed > currMaxItemValue) {
                if (*fineIfFailed - currMaxItemValue < 500) {
                    return 1;  // fail with item
                } else {
                    return 0;  // failed no item
                }
            } else {
                return 2;  // perfect crime
            }
        } else {
            return 0;  // failed no item
        }
    }
}

//----- (0048D88B) --------------------------------------------------------
StealResult Character::StealFromActor(int uActorID, int _steal_perm, int reputation) {
    // TODO(captainurist): returns not used - should luck attribute affect?

    Actor *actroPtr;
    actroPtr = &pActors[uActorID];

    if (!actroPtr || !CanAct()) {  // no actor to steal from or character cant act
        return STEAL_BUSTED;
    }

    if (!actroPtr->ActorHasItem())  // if actor does not have an item
        actroPtr->SetRandomGoldIfTheresNoItem();  // add some gold

    CombinedSkillValue stealingSkill = this->getActualSkillValue(SKILL_STEALING);
    int currMaxItemValue = StealingRandomBonuses[grng->random(5)] + stealingSkill.level() * StealingMasteryBonuses[stealingSkill.mastery()];
    int fineIfFailed = actroPtr->monsterInfo.level + 100 * (_steal_perm + reputation);

    if (grng->random(100) < 5 || fineIfFailed > currMaxItemValue ||
        actroPtr->ActorEnemy()) {  // busted
        Actor::AggroSurroundingPeasants(uActorID, 1);
        engine->_statusBar->setEvent(LSTR_S_WAS_CAUGHT_STEALING, this->name);
        return STEAL_BUSTED;
    } else {
        int random = grng->random(100);

        if (random >= 70) {  // stealing gold
            if (!actroPtr->items[3].isGold()) {
                // no gold to steal - fail
                engine->_statusBar->setEvent(LSTR_S_FAILED_TO_STEAL_ANYTHING, this->name);
                return STEAL_NOTHING;
            }

            int stolenGold = grng->randomDice(stealingSkill.level(), goldStealingDieSidesByMastery[stealingSkill.mastery()]);

            int *goldPtr = &actroPtr->items[3].goldAmount;  // actor has this amount of gold

            const bool nativeGold = engine->gameTitle() == GameTitle::MM8;
            const int64_t availableGold = nativeGold ? mm8::currencyBalance(*goldPtr) : *goldPtr;
            if (stolenGold >= availableGold) {  // steal all the gold
                stolenGold = static_cast<int>(availableGold);
                if (engine->gameTitle() == GameTitle::MM8) {
                    Item &gold = actroPtr->items[3];
                    MM8ItemRecord record = captureMM8ItemFields(gold, mm8::liveItemDefinition(gold.itemId));
                    record.setRawDword(MM8ItemDword::NUMBER, 0);
                    record.setRawDword(MM8ItemDword::SPECIAL_ENCHANTMENT, 0);
                    applyMM8WorldItem(record, MM8InventoryContext({}), &gold);
                } else {
                    actroPtr->items[3].itemId = ITEM_NULL;
                    *goldPtr = 0;
                }
            } else {
                if (nativeGold)
                    *goldPtr = mm8::currencyStorage(mm8::currencyBits(*goldPtr) - mm8::currencyWord(stolenGold));
                else
                    *goldPtr -= stolenGold;  // steal some of the gold
            }

            if (stolenGold) {
                pParty->partyFindsGold(stolenGold, GOLD_RECEIVE_NOSHARE_SILENT);
                engine->_statusBar->setEvent(LSTR_S_STOLE_D_GOLD, this->name, stolenGold);
            } else {
                engine->_statusBar->setEvent(LSTR_S_FAILED_TO_STEAL_ANYTHING, this->name);
            }

            return STEAL_SUCCESS;
        } else if (random >= 40) {  // stealing an item
            Item tempItem;
            tempItem.Reset();

            int randslot = grng->random(4);
            ItemId carriedItemId = actroPtr->carriedItemId;

            // check if we have an item to steal
            if (carriedItemId != ITEM_NULL || actroPtr->items[randslot].itemId != ITEM_NULL && !actroPtr->items[randslot].isGold()) {
                if (carriedItemId != ITEM_NULL) {  // load item into tempitem
                    actroPtr->carriedItemId = ITEM_NULL;
                    if (engine->gameTitle() == GameTitle::MM8)
                        mm8::setItemIdIntoNull(&tempItem, carriedItemId);
                    else
                        tempItem.itemId = carriedItemId;
                    tempItem.postGenerate(ITEM_SOURCE_MONSTER);
                } else {
                    Item *itemToSteal = &actroPtr->items[randslot];
                    tempItem = *itemToSteal;
                    itemToSteal->Reset();
                    carriedItemId = tempItem.itemId;
                }

                if (carriedItemId != ITEM_NULL) {
                    engine->_statusBar->setEvent(LSTR_FMT_S_STOLE_D_ITEM, this->name, pItemTable->items[carriedItemId].unidentifiedName);
                    pParty->setHoldingItem(tempItem);
                    return STEAL_SUCCESS;
                }
            }
        }

        engine->_statusBar->setEvent(LSTR_S_FAILED_TO_STEAL_ANYTHING, this->name);
        return STEAL_NOTHING;
    }
}

//----- (0048DBB9) --------------------------------------------------------
void Character::Heal(int amount) {
    if (!IsEradicated() && !IsDead()) {  // cant heal
        int max_health = GetMaxHealth();

        // Native MM8 0x48EBF7 caps healing at the full maximum, including the stored Zombie condition.
        if (IsZombie() && engine->gameTitle() != GameTitle::MM8)
            max_health /= 2;

        health += amount;         // add health
        if (health > max_health)  // limits check
            health = max_health;

        if (IsUnconcious()) {
            if (health > 0) {  // wake up if health rises above 0
                conditions.reset(CONDITION_UNCONSCIOUS);
            }
        }
    }
}

int Character::receiveDamage(signed int amount, DamageType dmg_type) {
    mm6::requireVerifiedCharacterDamage(engine->gameTitle(), dmg_type);
    conditions.reset(CONDITION_SLEEP);  // wake up if asleep
    if (dmg_type == DAMAGE_PHYSICAL && mm8CharacterBuffs[CHARACTER_BUFF_MM8_MISTFORM].Active())
        return 0; // MM8-Rel.exe 0x48EC58.
    signed int recieved_dmg = CalculateIncommingDamage(dmg_type, amount);  // get damage
    // for no damage cheat - moved from elsewhere
    if (!engine->config->debug.NoDamage.value()) {
        health -= recieved_dmg;     // reduce health
    }

    if (health < 1) {  // character unconscious or if too hurt - dead
        if ((health + GetBaseEndurance() >= 1) ||
            pCharacterBuffs[CHARACTER_BUFF_PRESERVATION].Active()) {
            SetCondUnconsciousWithBlockCheck(false);
        } else {
            SetCondDeadWithBlockCheck(false);
        }

        // break armor if health has dropped below -10 (if it's not hardened).
        if (health <= -10) {
            if (InventoryEntry armor = inventory.entry(ITEM_SLOT_ARMOUR); armor && !(armor->flags & ITEM_HARDENED))
                armor->SetBroken();
        }
    }

    if (recieved_dmg && CanAct()) {
        playReaction(SPEECH_DAMAGED);  // oww
    }

    return recieved_dmg;
}

//----- (0048DCF6) --------------------------------------------------------
int Character::ReceiveSpecialAttackEffect(MonsterSpecialAttack attType, Actor *pActor) {  // long function - consider breaking into two??
    if (engine->callObserver) {
        engine->callObserver->notify(CALL_SPECIAL_ATTACK, attType);
    }
    if (engine->gameTitle() == GameTitle::MM6)
        return mm6::receiveSpecialAttack(*this, attType, *grng);

    int statcheck;
    int statcheckbonus;
    int luckstat = GetActualLuck();
    std::vector<InventoryEntry> itemstobreaklist;
    InventoryEntry itemtobreak;
    InventoryEntry itemtostealinvindex;

    switch (attType) {
        case SPECIAL_ATTACK_CURSE:
            statcheck = GetActualPersonality();
            statcheckbonus = GetParameterBonus(statcheck);
            break;

        case SPECIAL_ATTACK_WEAK:
        case SPECIAL_ATTACK_SLEEP:
        case SPECIAL_ATTACK_DRUNK:
        case SPECIAL_ATTACK_DISEASE_WEAK:
        case SPECIAL_ATTACK_DISEASE_MEDIUM:
        case SPECIAL_ATTACK_DISEASE_SEVERE:
        case SPECIAL_ATTACK_UNCONSCIOUS:
        case SPECIAL_ATTACK_AGING:
            statcheck = GetActualEndurance();
            statcheckbonus = GetParameterBonus(statcheck);
            break;

        case SPECIAL_ATTACK_INSANE:
        case SPECIAL_ATTACK_PARALYZED:
        case SPECIAL_ATTACK_FEAR:
            statcheckbonus =
                GetActualResistance(ATTRIBUTE_RESIST_MIND);
            break;

        case SPECIAL_ATTACK_PETRIFIED:
            statcheckbonus =
                GetActualResistance(ATTRIBUTE_RESIST_EARTH);
            break;

        case SPECIAL_ATTACK_POISON_WEAK:
        case SPECIAL_ATTACK_POISON_MEDIUM:
        case SPECIAL_ATTACK_POISON_SEVERE:
        case SPECIAL_ATTACK_DEAD:
        case SPECIAL_ATTACK_ERADICATED:
            statcheckbonus =
                GetActualResistance(ATTRIBUTE_RESIST_BODY);
            break;

        case SPECIAL_ATTACK_MANA_DRAIN:
            statcheckbonus = (GetParameterBonus(GetActualIntelligence()) +
                              GetParameterBonus(GetActualPersonality())) /
                             2;
            break;

        case SPECIAL_ATTACK_BREAK_ANY:
            // TODO(captainurist): can't break wands b/c they are not regular items. Makes little in-game sense IMO.
            for (InventoryEntry entry : inventory.entries())
                if (isRegular(entry->itemId) && !entry->IsBroken())
                    itemstobreaklist.push_back(entry);

            if (itemstobreaklist.empty()) return 0;

            itemtobreak = grng->randomSample(itemstobreaklist);

            statcheckbonus =
                3 * (std::to_underlying(pItemTable->items[itemtobreak->itemId].rarity) +
                     itemtobreak->GetDamageMod());
            break;

        case SPECIAL_ATTACK_BREAK_ARMOR:
            // TODO(captainurist): This can break a wetsuit, and this looks like vanilla behavior. But the code in
            //                     SPECIAL_ATTACK_BREAK_ANY can't break a wetsuit. Huh.
            for (InventoryEntry entry : inventory.equipment())
                if (!entry->IsBroken() && (entry->type() == ITEM_TYPE_ARMOUR || entry->type() == ITEM_TYPE_SHIELD))
                    itemstobreaklist.push_back(entry);

            if (itemstobreaklist.empty()) return 0;

            itemtobreak = grng->randomSample(itemstobreaklist);
            statcheckbonus =
                3 * (std::to_underlying(pItemTable->items[itemtobreak->itemId].rarity) +
                     itemtobreak->GetDamageMod());
            break;

        case SPECIAL_ATTACK_BREAK_WEAPON:
            // TODO(captainurist): why doesn't this affect wands?
            for (InventoryEntry entry : inventory.equipment())
                if (!entry->IsBroken() && (entry->type() == ITEM_TYPE_BOW || entry->type() == ITEM_TYPE_SINGLE_HANDED || entry->type() == ITEM_TYPE_TWO_HANDED))
                    itemstobreaklist.push_back(entry);

            if (engine->gameTitle() == GameTitle::MM7 || engine->gameTitle() == GameTitle::MM8) {
                if (itemstobreaklist.empty()) return 0;
            } else if (!itemstobreaklist.empty()) {
                return 0;
            }

            itemtobreak = grng->randomSample(itemstobreaklist);
            statcheckbonus =
                3 * (std::to_underlying(pItemTable->items[itemtobreak->itemId].rarity) +
                     itemtobreak->GetDamageMod());
            break;

        case SPECIAL_ATTACK_STEAL:
            for (InventoryEntry entry : inventory.entries())
                if (isRegular(entry->itemId))
                    itemstobreaklist.push_back(entry);

            if (itemstobreaklist.empty()) return 0;

            itemtostealinvindex = grng->randomSample(itemstobreaklist);
            statcheck = GetActualAccuracy();
            statcheckbonus = GetParameterBonus(statcheck);
            break;

        default:
            statcheckbonus = 0;
            break;
    }

    signed int savecheck = GetParameterBonus(luckstat) + statcheckbonus + 30;

    if (grng->random(savecheck) >= 30) {  // saving throw if attacke is avoided
        return 0;
    } else {
        int whichplayer = pParty->getCharacterIdInParty(this);
        const SoundId breakAndStealSound = engine->gameTitle() == GameTitle::MM8 && engine->config->gameplay.FixMM8BreakAndStealSound.value()
            ? SOUND_star2 : SOUND_metal_vs_metal03h;

        // pass this to new fucntion??
        // atttypecast - whichplayer - itemtobreak - itemtostealinvindex

        switch (attType) {
            case SPECIAL_ATTACK_CURSE:
                SetCondition(CONDITION_CURSED, 1);
                pAudioPlayer->playUISound(SOUND_star1);
                spell_fx_renderer->SetPlayerBuffAnim(SPELL_DISEASE, whichplayer);
                return 1;
                break;

            case SPECIAL_ATTACK_WEAK:
                SetCondition(CONDITION_WEAK, 1);
                pAudioPlayer->playUISound(SOUND_star1);
                spell_fx_renderer->SetPlayerBuffAnim(SPELL_DISEASE, whichplayer);
                return 1;
                break;

            case SPECIAL_ATTACK_SLEEP:
                SetCondition(CONDITION_SLEEP, 1);
                pAudioPlayer->playUISound(SOUND_star1);
                spell_fx_renderer->SetPlayerBuffAnim(SPELL_DISEASE, whichplayer);
                return 1;
                break;

            case SPECIAL_ATTACK_DRUNK:
                SetCondition(CONDITION_DRUNK, 1);
                pAudioPlayer->playUISound(SOUND_star1);
                spell_fx_renderer->SetPlayerBuffAnim(SPELL_DISEASE, whichplayer);
                return 1;
                break;

            case SPECIAL_ATTACK_INSANE:
                SetCondition(CONDITION_INSANE, 1);
                pAudioPlayer->playUISound(SOUND_star4);
                spell_fx_renderer->SetPlayerBuffAnim(SPELL_DISEASE, whichplayer);
                return 1;
                break;

            case SPECIAL_ATTACK_POISON_WEAK:
                SetCondition(CONDITION_POISON_WEAK, 1);
                pAudioPlayer->playUISound(SOUND_star2);
                spell_fx_renderer->SetPlayerBuffAnim(SPELL_DISEASE, whichplayer);
                return 1;
                break;

            case SPECIAL_ATTACK_POISON_MEDIUM:
                SetCondition(CONDITION_POISON_MEDIUM, 1);
                pAudioPlayer->playUISound(SOUND_star2);
                spell_fx_renderer->SetPlayerBuffAnim(SPELL_DISEASE, whichplayer);
                return 1;
                break;

            case SPECIAL_ATTACK_POISON_SEVERE:
                SetCondition(CONDITION_POISON_SEVERE, 1);
                pAudioPlayer->playUISound(SOUND_star2);
                spell_fx_renderer->SetPlayerBuffAnim(SPELL_DISEASE, whichplayer);
                return 1;
                break;

            case SPECIAL_ATTACK_DISEASE_WEAK:
                SetCondition(CONDITION_DISEASE_WEAK, 1);
                pAudioPlayer->playUISound(SOUND_star2);
                spell_fx_renderer->SetPlayerBuffAnim(SPELL_DISEASE, whichplayer);
                return 1;
                break;

            case SPECIAL_ATTACK_DISEASE_MEDIUM:
                SetCondition(CONDITION_DISEASE_MEDIUM, 1);
                pAudioPlayer->playUISound(SOUND_star2);
                spell_fx_renderer->SetPlayerBuffAnim(SPELL_DISEASE, whichplayer);
                return 1;
                break;

            case SPECIAL_ATTACK_DISEASE_SEVERE:
                SetCondition(CONDITION_DISEASE_SEVERE, 1);
                pAudioPlayer->playUISound(SOUND_star2);
                spell_fx_renderer->SetPlayerBuffAnim(SPELL_DISEASE, whichplayer);
                return 1;
                break;

            case SPECIAL_ATTACK_PARALYZED:
                SetCondition(CONDITION_PARALYZED, 1);
                pAudioPlayer->playUISound(SOUND_star4);
                spell_fx_renderer->SetPlayerBuffAnim(SPELL_DISEASE, whichplayer);
                return 1;
                break;

            case SPECIAL_ATTACK_UNCONSCIOUS:
                SetCondition(CONDITION_UNCONSCIOUS, 1);
                pAudioPlayer->playUISound(SOUND_star4);
                spell_fx_renderer->SetPlayerBuffAnim(SPELL_DISEASE, whichplayer);
                return 1;
                break;

            case SPECIAL_ATTACK_DEAD:
                SetCondition(CONDITION_DEAD, 1);
                pAudioPlayer->playUISound(SOUND_eradicate);
                spell_fx_renderer->SetPlayerBuffAnim(SPELL_DISEASE, whichplayer);
                return 1;
                break;

            case SPECIAL_ATTACK_PETRIFIED:
                SetCondition(CONDITION_PETRIFIED, 1);
                pAudioPlayer->playUISound(SOUND_eradicate);
                spell_fx_renderer->SetPlayerBuffAnim(SPELL_DISEASE, whichplayer);
                return 1;
                break;

            case SPECIAL_ATTACK_ERADICATED:
                SetCondition(CONDITION_ERADICATED, 1);
                pAudioPlayer->playUISound(SOUND_eradicate);
                spell_fx_renderer->SetPlayerBuffAnim(SPELL_DISEASE, whichplayer);
                return 1;
                break;

            case SPECIAL_ATTACK_BREAK_ANY:
            case SPECIAL_ATTACK_BREAK_ARMOR:
            case SPECIAL_ATTACK_BREAK_WEAPON:
                if (!(itemtobreak->flags & ITEM_HARDENED)) {
                    playReaction(SPEECH_ITEM_BROKEN);
                    itemtobreak->SetBroken();
                    pAudioPlayer->playUISound(breakAndStealSound);
                }
                spell_fx_renderer->SetPlayerBuffAnim(SPELL_DISEASE, whichplayer);
                return 1;
                break;

            case SPECIAL_ATTACK_STEAL: {
                // GF48EF93 acts after the native candidate/saving-throw draws. It changes no physical hit/recovery.
                if (engine->gameTitle() == GameTitle::MM8 && engine->config->gameplay.FixMM8StolenItemRecovery.value() &&
                    pActor->items[0].itemId != ITEM_NULL && pActor->items[1].itemId != ITEM_NULL)
                    return 0;
                playReaction(SPEECH_ITEM_BROKEN);
                Item *actoritems = &pActor->items[0];
                if (pActor->items[0].itemId != ITEM_NULL) {
                    actoritems = &pActor->items[1];
                    if (pActor->items[1].itemId != ITEM_NULL) {
                        spell_fx_renderer->SetPlayerBuffAnim(SPELL_DISEASE, whichplayer);
                        return 1;
                    }
                }

                *actoritems = inventory.take(itemtostealinvindex);
                pAudioPlayer->playUISound(breakAndStealSound);
                spell_fx_renderer->SetPlayerBuffAnim(SPELL_DISEASE, whichplayer);
                return 1;
                break;
            }

            case SPECIAL_ATTACK_AGING:
                playReaction(SPEECH_AGING);
                ++this->sAgeModifier;
                pAudioPlayer->playUISound(SOUND_eleccircle);
                spell_fx_renderer->SetPlayerBuffAnim(SPELL_DISEASE, whichplayer);
                return 1;
                break;

            case SPECIAL_ATTACK_MANA_DRAIN:
                playReaction(SPEECH_SP_DRAINED);
                this->mana = 0;
                pAudioPlayer->playUISound(SOUND_eleccircle);
                spell_fx_renderer->SetPlayerBuffAnim(SPELL_DISEASE, whichplayer);
                return 1;
                break;

            case SPECIAL_ATTACK_FEAR:
                SetCondition(CONDITION_FEAR, 1);
                pAudioPlayer->playUISound(SOUND_star1);
                spell_fx_renderer->SetPlayerBuffAnim(SPELL_DISEASE, whichplayer);
                return 1;
                break;

            default:
                return 0;
        }
    }
}

// 48DCF6: using guessed type char var_94[140];

static int hiredWeaponSkillBonus() {
    return engine->gameTitle() == GameTitle::MM6 ? mm6::weaponSkillHirelingBonus() : 0;
}

static int hiredWeaponSkillRecoveryBonus() {
    return engine->gameTitle() == GameTitle::MM6 && engine->config->gameplay.FixWeaponSkillHirelings.value() ? hiredWeaponSkillBonus() : 0;
}

//----- (0048E1B5) --------------------------------------------------------
Duration Character::GetAttackRecoveryTime(bool attackUsesBow) const {
    InventoryConstEntry weapon;
    Duration weapon_recovery = base_recovery_times_per_weapon_type[SKILL_STAFF];
    if (attackUsesBow) {
        weapon = inventory.functionalEntry(ITEM_SLOT_BOW);
        assert(weapon);
        weapon_recovery = base_recovery_times_per_weapon_type[weapon->skill()];
    } else if (IsUnarmed() && getActualSkillValue(SKILL_UNARMED).level() > 0) {
        weapon_recovery = base_recovery_times_per_weapon_type[SKILL_UNARMED];
    } else {
        weapon = inventory.functionalEntry(ITEM_SLOT_MAIN_HAND);
        if (weapon) {
            if (weapon->isWand() && engine->gameTitle() != GameTitle::MM6) {
                const SpellId wandSpell = engine->gameTitle() == GameTitle::MM8 ? mm8::spellForWand(weapon->itemId) : spellForWand(weapon->itemId);
                weapon_recovery = pSpellDatas[wandSpell].recovery_per_skill[MASTERY_NOVICE];
            } else {
                weapon_recovery = base_recovery_times_per_weapon_type[weapon->skill()]; // An MM6 wand is a Misc item, MM6.exe 0x481B45 reads no recovery for it.
            }
        }
    }

    // TODO(captainurist): I don't like this logic. We first take the weapon with larger recovery time, then apply
    //                     recovery bonuses. Should be the other way around.

    Duration shield_recovery;
    if (InventoryConstEntry offHandItem = inventory.functionalEntry(ITEM_SLOT_OFF_HAND)) {
        if (offHandItem->isShield()) {
            Skill skill_type = offHandItem->skill();
            Duration shield_base_recovery = base_recovery_times_per_weapon_type[skill_type];
            if (engine->gameTitle() == GameTitle::MM6) {
                shield_recovery = mm6::armorRecoveryPenalty(shield_base_recovery, getSkillValue(skill_type).mastery());
            } else {
                float multiplier = GetArmorRecoveryMultiplierFromSkillLevel(skill_type, 1.0f, 0, 0, 0);
                shield_recovery = shield_base_recovery * multiplier;
            }
        } else {
            if (base_recovery_times_per_weapon_type[offHandItem->skill()] > weapon_recovery) {
                weapon = offHandItem;
                weapon_recovery = base_recovery_times_per_weapon_type[weapon->skill()];
            }
        }
    }

    Duration armour_recovery;
    if (InventoryConstEntry armor = inventory.functionalEntry(ITEM_SLOT_ARMOUR)) {
        Skill armour_skill_type = armor->skill();
        Duration base_armour_recovery = base_recovery_times_per_weapon_type[armour_skill_type];

        if (engine->gameTitle() == GameTitle::MM6) {
            armour_recovery = mm6::armorRecoveryPenalty(base_armour_recovery, getSkillValue(armour_skill_type).mastery());
        } else {
            float multiplier;
            if (armour_skill_type == SKILL_LEATHER) {
                multiplier = GetArmorRecoveryMultiplierFromSkillLevel(armour_skill_type, 1.0f, 0, 0, 0);
            } else if (armour_skill_type == SKILL_CHAIN) {
                multiplier = GetArmorRecoveryMultiplierFromSkillLevel(armour_skill_type, 1.0f, 0.5f, 0, 0);
            } else if (armour_skill_type == SKILL_PLATE) {
                multiplier = GetArmorRecoveryMultiplierFromSkillLevel(armour_skill_type, 1.0f, 0.5f, 0.5f, 0);
            } else {
                assert(armour_skill_type == SKILL_MISC && armor->itemId == ITEM_QUEST_WETSUIT);
                multiplier = GetArmorRecoveryMultiplierFromSkillLevel(armour_skill_type, 1.0f, 1.0f, 1.0f, 1.0f);
            }
            armour_recovery = base_armour_recovery * multiplier;
        }
    }

    Duration player_speed_recovery_reduction = Duration::fromTicks(GetParameterBonus(GetActualSpeed()));

    Duration sword_axe_bow_recovery_reduction;
    if (weapon) {
        const CombinedSkillValue weaponSkill = engine->gameTitle() == GameTitle::MM8 &&
            !engine->config->gameplay.FixMM8WeaponSkillRecovery.value() ? getSkillValue(weapon->skill()) : getActualSkillValue(weapon->skill());
        if (weaponSkill.level() > 0 &&
            (weapon->skill() == SKILL_SWORD ||
             weapon->skill() == SKILL_AXE ||
             weapon->skill() == SKILL_BOW)) {
            // Expert Sword, Axe & Bow reduce recovery
            if (weaponSkill.mastery() >= MASTERY_EXPERT)
                sword_axe_bow_recovery_reduction = Duration::fromTicks(weaponSkill.level() + hiredWeaponSkillRecoveryBonus());
        }
    }

    bool shooting_laser = weapon && weapon->skill() == SKILL_BLASTER;
    assert(!shooting_laser || !attackUsesBow); // For blasters we expect attackUsesBow == false.

    Duration armsmaster_recovery_reduction;
    if (!attackUsesBow && !shooting_laser) {
        CombinedSkillValue armsmasterSkill = getActualSkillValue(SKILL_ARMSMASTER);
        if (armsmasterSkill.level() > 0) {
            armsmaster_recovery_reduction = Duration::fromTicks(armsmasterSkill.level());
            if (armsmasterSkill.mastery() >= MASTERY_GRANDMASTER)
                armsmaster_recovery_reduction *= 2;
        }
    }

    Duration hasteRecoveryReduction;
    if (pCharacterBuffs[CHARACTER_BUFF_HASTE].Active())
        hasteRecoveryReduction = 25_ticks;
    if (engine->gameTitle() != GameTitle::MM6 && pParty->pPartyBuffs[PARTY_BUFF_HASTE].Active())
        hasteRecoveryReduction = 25_ticks;

    Duration weapon_enchantment_recovery_reduction;
    if (weapon) {
        if (weapon->specialEnchantment == ITEM_ENCHANTMENT_SWIFT ||
            weapon->specialEnchantment == ITEM_ENCHANTMENT_OF_DARKNESS ||
            (engine->gameTitle() != GameTitle::MM8 && weapon->itemId == ITEM_ARTIFACT_PUCK) ||
            (engine->gameTitle() == GameTitle::MM8 && mm8::weaponHasNativeSwift(weapon->itemId)) ||
            (engine->gameTitle() == GameTitle::MM6 && mm6::isSwiftArtifact(weapon->itemId)))
            weapon_enchantment_recovery_reduction = 20_ticks;
    }

    if (engine->gameTitle() == GameTitle::MM8 && engine->config->gameplay.FixMM8HeraldBoots.value()) {
        const auto boots = inventory.functionalEntry(ITEM_SLOT_BOOTS);
        if (boots && boots->itemId == static_cast<ItemId>(518))
            weapon_enchantment_recovery_reduction = 20_ticks; // GF sets the same bucket; Swift never stacks with Herald.
    }

    // MM8-Rel.exe 0x48F58C adds a separate selected525 penalty, in addition to its generic Speed bonus.
    const Duration native_weapon_recovery_penalty = engine->gameTitle() == GameTitle::MM8 && weapon &&
        weapon->itemId == static_cast<ItemId>(525) ? 20_ticks : 0_ticks;
    Duration recovery = weapon_recovery + armour_recovery + shield_recovery + native_weapon_recovery_penalty -
                   armsmaster_recovery_reduction -
                   weapon_enchantment_recovery_reduction -
                   hasteRecoveryReduction - sword_axe_bow_recovery_reduction -
                   player_speed_recovery_reduction;

    Duration minRecovery;
    if (shooting_laser) {
        minRecovery = Duration::fromTicks(engine->config->gameplay.MinRecoveryBlasters.value());
    } else if (attackUsesBow) {
        minRecovery = Duration::fromTicks(engine->config->gameplay.MinRecoveryRanged.value());
    } else {
        minRecovery = Duration::fromTicks(engine->config->gameplay.MinRecoveryMelee.value());
    }

    if (recovery < minRecovery)
        recovery = minRecovery;

    return recovery;
}

//----- new --------------------------------------------------------
float Character::GetArmorRecoveryMultiplierFromSkillLevel(Skill armour_skill_type, float mult1, float mult2, float mult3, float mult4) const {
    Mastery skillMastery = getSkillValue(armour_skill_type).mastery();

    switch (skillMastery) {
        case MASTERY_NOVICE:
            return mult1;
        case MASTERY_EXPERT:
            return mult2;
        case MASTERY_MASTER:
            return mult3;
        case MASTERY_GRANDMASTER:
            return mult4;
        default:
            assert(false);
            return 0;
    }
}

//----- (0048E4F8) --------------------------------------------------------
int Character::GetMaxHealth() const {
    if (engine->gameTitle() == GameTitle::MM8) {
        const auto &rules = mm8::characterClassForm(*this).rules;
        // The native backend retains MM8-Rel.exe0x48F5B9, with a minimum of one HP.
        const int perLevel = rules.hpPerLevel * (GetActualLevel() + GetParameterBonus(GetActualEndurance()));
        return std::max(1, rules.hpBase + GetSkillBonus(ATTRIBUTE_HEALTH) + GetItemsBonus(ATTRIBUTE_HEALTH) + perLevel);
    }
    if (engine->gameTitle() == GameTitle::MM6) {
        // The source arrays are exact; this combination with bonuses remains
        // provisional until original HP and promotion behavior is checked.
        const auto &rules = mm6::creationRules();
        const int classId = std::to_underlying(classType);
        if (!mm6::isValidClass(classId))
            throw std::runtime_error("Invalid MM6 class ID for health");
        const int perLevel = rules.hpFactor[classId] * (GetActualLevel() + GetParameterBonus(GetActualEndurance()));
        return std::max(1, uFullHealthBonus + rules.hpBase[mm6::classFamily(classId)] +
            GetSkillBonus(ATTRIBUTE_HEALTH) + GetItemsBonus(ATTRIBUTE_HEALTH) + perLevel);
    }
    int endbonus = GetParameterBonus(GetActualEndurance());
    int healthbylevel =
        (minotaur::isMM7Class(classType) ? minotaur::healthGrowth(classType) : pBaseHealthPerLevelByClass[classType]) * (GetActualLevel() + endbonus);
    int itembonus = GetItemsBonus(ATTRIBUTE_HEALTH) + healthbylevel;
    int maxhealth = uFullHealthBonus + (minotaur::isMM7Class(classType) ? minotaur::healthBase(classType) : pBaseHealthByClass[classType]) +
                    GetSkillBonus(ATTRIBUTE_HEALTH) + itembonus;

    if (maxhealth < 0)  // min zero
        maxhealth = 0;

    return maxhealth;
}

//----- (0048E565) --------------------------------------------------------
int Character::GetMaxMana() const {
    if (engine->gameTitle() == GameTitle::MM8) {
        const auto &rules = mm8::characterClassForm(*this).rules;
        int statBonus = 0;
        switch (rules.manaAttribute) {
        case mm8::ManaAttribute::None: return 0;
        case mm8::ManaAttribute::Intellect: statBonus = GetParameterBonus(GetActualIntelligence()); break;
        case mm8::ManaAttribute::Personality: statBonus = GetParameterBonus(GetActualPersonality()); break;
        }
        const int perLevel = rules.spPerLevel * (GetActualLevel() + statBonus);
        return std::max(rules.minimumMana, rules.spBase + GetSkillBonus(ATTRIBUTE_MANA) + GetItemsBonus(ATTRIBUTE_MANA) + perLevel);
    }
    if (engine->gameTitle() == GameTitle::MM6) {
        // The mana attribute dispatch is executable-backed. The remaining
        // level/bonus formula still needs F5 character-sheet checks.
        const auto &rules = mm6::creationRules();
        const int classId = std::to_underlying(classType);
        if (!mm6::isValidClass(classId))
            throw std::runtime_error("Invalid MM6 class ID for mana");
        int statBonus = 0;
        switch (mm6::manaAttribute(classId)) {
            case mm6::ManaAttribute::None:
                return 0;
            case mm6::ManaAttribute::Personality:
                statBonus = GetParameterBonus(GetActualPersonality());
                break;
            case mm6::ManaAttribute::Intellect:
                statBonus = GetParameterBonus(GetActualIntelligence());
                break;
            case mm6::ManaAttribute::Both:
                statBonus = GetParameterBonus(GetActualPersonality()) +
                    GetParameterBonus(GetActualIntelligence());
                break;
        }
        const int perLevel = rules.spFactor[classId] * (GetActualLevel() + statBonus);
        return std::max(0, uFullManaBonus + rules.spBase[mm6::classFamily(classId)] +
            GetSkillBonus(ATTRIBUTE_MANA) + GetItemsBonus(ATTRIBUTE_MANA) + perLevel);
    }
    int mainmanastat;
    int statbonus;
    int addmanastat;

    switch (minotaur::clericClass(GameTitle::MM7, classType)) {
        case CLASS_ROGUE:
        case CLASS_SPY:
        case CLASS_ASSASSIN:
        case CLASS_ARCHER:
        case CLASS_WARRIOR_MAGE:
        case CLASS_MASTER_ARCHER:
        case CLASS_SNIPER:
        case CLASS_SORCERER:
        case CLASS_WIZARD:
        case CLASS_ARCHAMGE:
        case CLASS_LICH:
        case CLASS_DRAGOON:
        case CLASS_LANCER:
        case CLASS_DRAGON_KNIGHT:
        case CLASS_DREAD_LANCER:
            // intelligence based mana
            mainmanastat = GetActualIntelligence();
            statbonus = GetParameterBonus(mainmanastat);
            break;

        case CLASS_INITIATE:
        case CLASS_MASTER:
        case CLASS_NINJA:
        case CLASS_PALADIN:
        case CLASS_CRUSADER:
        case CLASS_HERO:
        case CLASS_VILLIAN:
        case CLASS_CLERIC:
        case CLASS_PRIEST:
        case CLASS_PRIEST_OF_SUN:
        case CLASS_PRIEST_OF_MOON:
            // personality based mana
            mainmanastat = GetActualPersonality();
            statbonus = GetParameterBonus(mainmanastat);
            break;

        case CLASS_HUNTER:
        case CLASS_RANGER_LORD:
        case CLASS_BOUNTY_HUNTER:
        case CLASS_DRUID:
        case CLASS_GREAT_DRUID:
        case CLASS_ARCH_DRUID:
        case CLASS_WARLOCK:
            // mixed base mana
            mainmanastat = GetActualPersonality();
            statbonus = GetParameterBonus(mainmanastat);
            addmanastat = GetActualIntelligence();
            statbonus += GetParameterBonus(addmanastat);
            break;

        default:  // no magic
            return 0;
            break;
    }

    int manabylevel =
        pBaseManaPerLevelByClass[minotaur::clericClass(GameTitle::MM7, classType)] * (GetActualLevel() + statbonus);
    int itembonus = GetItemsBonus(ATTRIBUTE_MANA) + manabylevel;
    int maxmana = uFullManaBonus + pBaseManaByClass[minotaur::clericClass(GameTitle::MM7, classType)] +
                  GetSkillBonus(ATTRIBUTE_MANA) + itembonus;

    // Keep a usable base pool for the magic-using Dragoon family even when
    // low Intelligence would otherwise erase its level-one spell points.
    maxmana = std::max(maxmana, getTier1Class(classType) == CLASS_DRAGOON ? 5 : 0);

    return maxmana;
}

//----- (0048E656) --------------------------------------------------------
int Character::GetBaseAC() const {
    int spd = GetActualSpeed();
    int spdbonus = GetParameterBonus(spd);
    int itembonus = GetItemsBonus(ATTRIBUTE_AC_BONUS) + spdbonus;
    int skillbonus = GetSkillBonus(ATTRIBUTE_AC_BONUS) + itembonus;

    if (skillbonus < 0)  // min zero
        skillbonus = 0;

    return skillbonus;
}

//----- (0048E68F) --------------------------------------------------------
int Character::GetActualAC() const {
    int spd = GetActualSpeed();
    int spdbonus = GetParameterBonus(spd);
    int itembonus = GetItemsBonus(ATTRIBUTE_AC_BONUS) + spdbonus;
    int skillbonus = GetSkillBonus(ATTRIBUTE_AC_BONUS) + itembonus;

    int result = this->sACModifier + GetMagicalBonus(ATTRIBUTE_AC_BONUS) + skillbonus;

    if (result < 0)  // min zero
        result = 0;

    return result;
}

//----- (0048E6DC) --------------------------------------------------------
int Character::GetBaseAge() const {
    return pParty->GetPlayingTime().toYears() - this->uBirthYear + gameStartingYear;
}

//----- (0048E72C) --------------------------------------------------------
int Character::GetActualAge() const {
    return this->sAgeModifier + GetBaseAge();
}

//----- (0048E73F) --------------------------------------------------------
int Character::GetBaseResistance(Attribute a2) const {
    if (engine->gameTitle() == GameTitle::MM8) {
        const auto binding = mm8::characterResistanceBinding(*this, a2);
        if (binding.immune)
            return 65000;
        return mm8::resistanceWord(this->*binding.base) + binding.classBonus + GetItemsBonus(a2);
    }

    int v7;  // esi@20
    int racialBonus = 0;
    const int16_t *resStat;
    int result;

    switch (a2) {
        case ATTRIBUTE_RESIST_FIRE:
            resStat = &sResFireBase;
            if (IsRaceGoblin()) racialBonus = 5;
            break;
        case ATTRIBUTE_RESIST_AIR:
            resStat = &sResAirBase;
            if (IsRaceGoblin()) racialBonus = 5;
            break;
        case ATTRIBUTE_RESIST_WATER:
            resStat = &sResWaterBase;
            if (IsRaceDwarf()) racialBonus = 5;
            break;
        case ATTRIBUTE_RESIST_EARTH:
            resStat = &sResEarthBase;
            if (IsRaceDwarf()) racialBonus = 5;
            break;
        case ATTRIBUTE_RESIST_MIND:
            resStat = &sResMindBase;
            if (IsRaceElf()) racialBonus = 10;
            break;
        case ATTRIBUTE_RESIST_BODY:
        case ATTRIBUTE_RESIST_SPIRIT:
            resStat = &sResBodyBase;
            if (IsRaceHuman()) racialBonus = 5;
            break;
        default:
            assert(false);
            return 0;
    }
    v7 = GetItemsBonus(a2) + racialBonus;
    result = v7 + *resStat;
    if (classType == CLASS_LICH) {
        if (result > 200) result = 200;
    }
    return result;
}

//----- (0048E7D0) --------------------------------------------------------
int Character::GetActualResistance(Attribute resistance) const {
    if (engine->gameTitle() == GameTitle::MM8) {
        const auto binding = mm8::characterResistanceBinding(*this, resistance);
        if (binding.immune)
            return 65000;
        int bonus = binding.classBonus;
        if (resistance == ATTRIBUTE_RESIST_FIRE || resistance == ATTRIBUTE_RESIST_AIR ||
            resistance == ATTRIBUTE_RESIST_WATER || resistance == ATTRIBUTE_RESIST_EARTH) {
            // Preserve the native stored level (including63) before composing the fork's equipped skill effects.
            const auto leather = arcomage::applySkillEffects(*this, SKILL_LEATHER, getSkillValue(SKILL_LEATHER));
            const auto armour = inventory.functionalEntry(ITEM_SLOT_ARMOUR);
            if (leather.mastery() == MASTERY_GRANDMASTER && armour && armour->skill() == SKILL_LEATHER)
                bonus += leather.level();
        }
        int temporaryBonus = 0;
        if (engine->config->gameplay.FixMM8TemporaryResistance.value()) {
            // GrayFace wraps native48FB6A and adds the unsigned BONUS word. Only the seven validated getters reach here.
            const auto storage = mm8::resistanceStorageBindings();
            const auto pair = std::ranges::find(storage, binding.base, &mm8::ResistanceStorageBinding::base);
            assert(pair != storage.end());
            temporaryBonus = mm8::resistanceWord(this->*pair->bonus);
        }
        const int magicBonus = resistance == ATTRIBUTE_RESIST_SPIRIT ? 0 : GetMagicalBonus(resistance);
        return mm8::resistanceWord(this->*binding.base) + bonus + GetItemsBonus(resistance) + magicBonus + temporaryBonus;
    }

    signed int v10 = 0;  // [sp+14h] [bp-4h]@1
    const int16_t *resStat;
    int result;
    int baseRes;

    CombinedSkillValue leatherSkill = getActualSkillValue(SKILL_LEATHER);

    if (CheckHiredNPCSpeciality(NPC_PROFESSION_ENCHANTER)) v10 = 20;
    if ((resistance == ATTRIBUTE_RESIST_FIRE ||
         resistance == ATTRIBUTE_RESIST_AIR ||
         resistance == ATTRIBUTE_RESIST_WATER ||
         resistance == ATTRIBUTE_RESIST_EARTH) &&
        leatherSkill.mastery() == MASTERY_GRANDMASTER &&
        inventory.functionalEntry(ITEM_SLOT_ARMOUR) &&
        inventory.functionalEntry(ITEM_SLOT_ARMOUR)->skill() == SKILL_LEATHER)
        v10 += leatherSkill.level();

    switch (resistance) {
        case ATTRIBUTE_RESIST_FIRE:
            resStat = &sResFireBonus;
            break;
        case ATTRIBUTE_RESIST_AIR:
            resStat = &sResAirBonus;
            break;
        case ATTRIBUTE_RESIST_WATER:
            resStat = &sResWaterBonus;
            break;
        case ATTRIBUTE_RESIST_EARTH:
            resStat = &sResEarthBonus;
            break;
        case ATTRIBUTE_RESIST_MIND:
            resStat = &sResMindBonus;
            break;
        case ATTRIBUTE_RESIST_BODY:
        case ATTRIBUTE_RESIST_SPIRIT:
            resStat = &sResBodyBonus;
            break;
        default:
            assert(false);
            return 0;
    }
    baseRes = GetBaseResistance(resistance);
    result = v10 + GetMagicalBonus(resistance) + baseRes + *(resStat);
    if (classType == CLASS_LICH) {
        if (result > 200) result = 200;
    }
    return result;
}

static bool recoveryEnchantShortensRecovery() {
    return engine->gameTitle() == GameTitle::MM6 && engine->config->gameplay.FixRecoveryEnchant.value();
}

//----- (0048E8F5) --------------------------------------------------------
bool Character::Recover(Duration dt) {
    const int rateBonus = recoveryEnchantShortensRecovery() ? 0 : GetSpecialItemBonus(ITEM_ENCHANTMENT_OF_RECOVERY);
    Duration timepassed = dt * (100 + rateBonus) / 100;

    if (timeToRecovery > timepassed) {  // need more time till recovery
        timeToRecovery -= timepassed;
        return true;
    } else {
        timeToRecovery = 0_ticks;  // recovered

        if (!pParty->hasActiveCharacter())  // set recoverd char as active
            pParty->switchToNextActiveCharacter();

        return false;
    }
}

//----- (0048E96A) --------------------------------------------------------
void Character::SetRecoveryTime(Duration rec) {
    // to avoid switching characters if endurance eliminates hit recovery
    if (rec <= 0_ticks) return;

    rec = recoveryAfterEnchant(rec);
    if (rec > timeToRecovery) timeToRecovery = rec;

    if (pParty->hasActiveCharacter() && &pParty->activeCharacter() == this &&
        enchantingActiveCharacter == -1)
        pParty->switchToNextActiveCharacter();
}

Duration Character::recoveryAfterEnchant(Duration recovery) const {
    if (!recoveryEnchantShortensRecovery())
        return recovery;
    return mm6::recoveryShortenedByEnchant(recovery, GetSpecialItemBonus(ITEM_ENCHANTMENT_OF_RECOVERY));
}

//----- (0048E9B7) --------------------------------------------------------
void Character::RandomizeName() {
    if (!portraitTimePassed)
        name = grng->randomSample(pNPCStats->pNPCNames[uSex]);
}

//----- (0048E9F4) --------------------------------------------------------
Condition Character::GetMajorConditionIdx() const {
    for (Condition condition : conditionImportancyTable()) {
        if (conditions.has(condition))
            return condition;  // return worst condition
    }
    return CONDITION_GOOD;  // condition good
}

//----- (0048EA1B) --------------------------------------------------------
int Character::GetParameterBonus(int player_parameter) const {
    int i;  // eax@1
    i = 0;
    while (param_to_bonus_table[i]) {
        if (player_parameter >= param_to_bonus_table[i]) break;
        ++i;
    }
    return parameter_to_bonus_value[i];
}

//----- (0048EA46) --------------------------------------------------------
int Character::GetSpecialItemBonus(ItemEnchantment enchantment) const {
    for (InventoryConstEntry entry : inventory.functionalEquipment()) {
        if (enchantment == ITEM_ENCHANTMENT_OF_RECOVERY) {
            // Native MM8 checks only Special17. Its relic533 is not MM7 Elven Chainmail.
            if (entry->specialEnchantment == ITEM_ENCHANTMENT_OF_RECOVERY ||
                (engine->gameTitle() != GameTitle::MM8 && entry->itemId == ITEM_ARTIFACT_ELVEN_CHAINMAIL))
                return recoveryEnchantShortensRecovery() ? 10 : 50; // GrayFace's IncreaseRecoveryRateStrength default.
        }

        if (enchantment == ITEM_ENCHANTMENT_OF_FORCE) {
            if (entry->specialEnchantment == ITEM_ENCHANTMENT_OF_FORCE)
                return 5;
        }
    }
    return 0;
}

//----- (0048EAAE) --------------------------------------------------------
int Character::GetItemsBonus(Attribute attr, bool getOnlyMainHandDmg /*= false*/) const {
    if (engine && engine->gameTitle() == GameTitle::MM8 && attr == ATTRIBUTE_SKILL_BOW) {
        if (!getSkillValue(SKILL_BOW))
            return 0;
        int bonus = 0;
        for (InventoryConstEntry entry : inventory.functionalEquipment()) {
            if (entry->rarity() == RARITY_ARTIFACT || entry->rarity() == RARITY_RELIC)
                bonus += mm8::artifactAttributeRule(entry->itemId, attr).flat;
        }
        return bonus;
    }

    if (engine && engine->gameTitle() == GameTitle::MM8) {
        if (const auto skill = mm8::standardSkillItemAttribute(attr)) {
            if (!getSkillValue(*skill))
                return 0;
            mm8::SkillItemBonusPool pool;
            int halfSkill = 0;
            for (InventoryConstEntry entry : inventory.functionalEquipment()) {
                if (entry->rarity() == RARITY_ARTIFACT || entry->rarity() == RARITY_RELIC) {
                    const auto rule = mm8::artifactAttributeRule(entry->itemId, attr);
                    pool.addArtifact(rule.flat, engine->config->gameplay.FixMM8ArtifactSkillStacking.value());
                    pool.artifact += rule.independent; // Native502 already uses a separate accumulator in vanilla.
                } else if (entry->standardEnchantment == attr) {
                    pool.addOrdinary(entry->standardEnchantmentStrength);
                } else {
                    entry->GetItemBonusSpecialEnchantment(this, attr, &pool.ordinary, &halfSkill);
                }
            }
            return pool.total() + halfSkill;
        }
    }

    int v5;                     // edi@1
    int v14;                    // ecx@58
    int v15;                    // eax@58
    int v25;                    // ecx@80
    int v26;                    // edi@80
    int v56;                    // eax@365
    Skill v58;             // [sp-4h] [bp-20h]@10
    int v61;                    // [sp+10h] [bp-Ch]@1
    int v62;                    // [sp+14h] [bp-8h]@1
    bool no_skills;

    v5 = 0;
    v62 = 0;
    v61 = 0;

    no_skills = false;
    switch (attr) {
        case ATTRIBUTE_SKILL_ALCHEMY:
            v58 = SKILL_ALCHEMY;
            break;
        case ATTRIBUTE_SKILL_STEALING:
            v58 = SKILL_STEALING;
            break;
        case ATTRIBUTE_SKILL_TRAP_DISARM:
            v58 = SKILL_TRAP_DISARM;
            break;
        case ATTRIBUTE_SKILL_ITEM_ID:
            v58 = SKILL_ITEM_ID;
            break;
        case ATTRIBUTE_SKILL_MONSTER_ID:
            v58 = SKILL_MONSTER_ID;
            break;
        case ATTRIBUTE_SKILL_ARMSMASTER:
            v58 = SKILL_ARMSMASTER;
            break;
        case ATTRIBUTE_SKILL_DODGE:
            v58 = SKILL_DODGE;
            break;
        case ATTRIBUTE_SKILL_UNARMED:
            v58 = SKILL_UNARMED;
            break;
        case ATTRIBUTE_SKILL_FIRE:
            v58 = SKILL_FIRE;
            break;
        case ATTRIBUTE_SKILL_AIR:
            v58 = SKILL_AIR;
            break;
        case ATTRIBUTE_SKILL_WATER:
            v58 = SKILL_WATER;
            break;
        case ATTRIBUTE_SKILL_EARTH:
            v58 = SKILL_EARTH;
            break;
        case ATTRIBUTE_SKILL_SPIRIT:
            v58 = SKILL_SPIRIT;
            break;
        case ATTRIBUTE_SKILL_MIND:
            v58 = SKILL_MIND;
            break;
        case ATTRIBUTE_SKILL_BODY:
            v58 = SKILL_BODY;
            break;
        case ATTRIBUTE_SKILL_LIGHT:
            v58 = SKILL_LIGHT;
            break;
        case ATTRIBUTE_SKILL_DARK:
            v58 = SKILL_DARK;
            break;
        case ATTRIBUTE_SKILL_MEDITATION:
            v58 = SKILL_MEDITATION;
            break;
        case ATTRIBUTE_SKILL_BOW:
            v58 = SKILL_BOW;
            break;
        case ATTRIBUTE_SKILL_SHIELD:
            v58 = SKILL_SHIELD;
            break;
        case ATTRIBUTE_SKILL_LEARNING:
            v58 = SKILL_LEARNING;
            break;
        default:
            no_skills = true;
    }
    if (!no_skills) {
        if (!this->pActiveSkills[v58]) return 0;
    }

    switch (attr) {  // TODO(_) would be nice to move these into separate functions
        case ATTRIBUTE_RANGED_DMG_BONUS:
        case ATTRIBUTE_RANGED_ATTACK:
            if (InventoryConstEntry bow = inventory.functionalEntry(ITEM_SLOT_BOW))
                v5 = bow->GetDamageMod();
            return v5;
            break;

        case ATTRIBUTE_RANGED_DMG_MIN:
            if (InventoryConstEntry bow = inventory.functionalEntry(ITEM_SLOT_BOW)) {
                v5 = bow->GetDamageMod();
                v56 = bow->GetDamageDice();
                return v5 + v56;
            } else {
                return 0;
            }
            break;

        case ATTRIBUTE_RANGED_DMG_MAX:
            if (InventoryConstEntry bow = inventory.functionalEntry(ITEM_SLOT_BOW)) {
                v5 = bow->GetDamageDice() * bow->GetDamageRoll();
                v56 = bow->GetDamageMod();
                return v5 + v56;
            } else {
                return 0;
            }

        case ATTRIBUTE_LEVEL:
            if (!Character::wearsEnchantedItem(ITEM_ENCHANTMENT_OF_POWER)) return 0;
            return 5;
            break;

        case ATTRIBUTE_MELEE_DMG_MAX:
            if (IsUnarmed()) {
                return 3;
            } else {
                if (InventoryConstEntry mainHandItem = inventory.functionalEntry(ITEM_SLOT_MAIN_HAND); mainHandItem && mainHandItem->isWeapon()) { // Not a wand.
                    v26 = mainHandItem->GetDamageRoll();
                    if (inventory.entry(ITEM_SLOT_OFF_HAND) ||
                        mainHandItem->skill() != SKILL_SPEAR) {
                        v25 = mainHandItem->GetDamageDice();
                    } else {
                        v25 = mainHandItem->GetDamageDice() + 1;
                    }
                    v5 = mainHandItem->GetDamageMod() + v25 * v26;
                }
                if (getOnlyMainHandDmg ||
                    !inventory.functionalEntry(ITEM_SLOT_OFF_HAND) ||
                    !inventory.functionalEntry(ITEM_SLOT_OFF_HAND)->isWeapon()) {
                    return v5;
                } else {
                    InventoryConstEntry offHandItem = inventory.entry(ITEM_SLOT_OFF_HAND);
                    v15 = offHandItem->GetDamageMod();
                    v14 = offHandItem->GetDamageDice() *
                          offHandItem->GetDamageRoll();
                    return v5 + v15 + v14;
                }
            }
            break;

        case ATTRIBUTE_MELEE_DMG_BONUS:
        case ATTRIBUTE_ATTACK: {
            if (IsUnarmed()) {
                return 0;
            }
            if (InventoryConstEntry mainHandItem = inventory.functionalEntry(ITEM_SLOT_MAIN_HAND); mainHandItem && mainHandItem->isWeapon()) { // Not a wand.
                v5 = mainHandItem->GetDamageMod();
            }
            InventoryConstEntry offHandItem = inventory.functionalEntry(ITEM_SLOT_OFF_HAND);
            if (getOnlyMainHandDmg || !offHandItem || !offHandItem->isWeapon()) {
                return v5;
            } else {
                v56 = offHandItem->GetDamageMod();
                return v5 + v56;
            }
            break;
        }

        case ATTRIBUTE_MELEE_DMG_MIN: {
            if (IsUnarmed()) {
                return 1;
            }
            if (InventoryConstEntry mainHandItem = inventory.functionalEntry(ITEM_SLOT_MAIN_HAND); mainHandItem && mainHandItem->isWeapon()) { // Not a wand.
                v5 = mainHandItem->GetDamageDice() +
                     mainHandItem->GetDamageMod();
                if (!inventory.entry(ITEM_SLOT_OFF_HAND) && mainHandItem->skill() == SKILL_SPEAR) {
                    ++v5;
                }
            }

            InventoryConstEntry offHandItem = inventory.functionalEntry(ITEM_SLOT_OFF_HAND);
            if (getOnlyMainHandDmg || !offHandItem || !offHandItem->isWeapon()) {
                return v5;
            } else {
                v14 = offHandItem->GetDamageMod();
                v15 = offHandItem->GetDamageDice();
                return v5 + v15 + v14;
            }
            break;
        }

        case ATTRIBUTE_MIGHT:
        case ATTRIBUTE_INTELLIGENCE:
        case ATTRIBUTE_PERSONALITY:
        case ATTRIBUTE_ENDURANCE:
        case ATTRIBUTE_ACCURACY:
        case ATTRIBUTE_SPEED:
        case ATTRIBUTE_LUCK:
        case ATTRIBUTE_HEALTH:
        case ATTRIBUTE_MANA:
        case ATTRIBUTE_AC_BONUS:

        case ATTRIBUTE_RESIST_FIRE:
        case ATTRIBUTE_RESIST_AIR:
        case ATTRIBUTE_RESIST_WATER:
        case ATTRIBUTE_RESIST_EARTH:
        case ATTRIBUTE_RESIST_MIND:
        case ATTRIBUTE_RESIST_BODY:
        case ATTRIBUTE_RESIST_SPIRIT:

        case ATTRIBUTE_SKILL_ALCHEMY:
        case ATTRIBUTE_SKILL_STEALING:
        case ATTRIBUTE_SKILL_TRAP_DISARM:
        case ATTRIBUTE_SKILL_ITEM_ID:
        case ATTRIBUTE_SKILL_MONSTER_ID:
        case ATTRIBUTE_SKILL_ARMSMASTER:
        case ATTRIBUTE_SKILL_DODGE:
        case ATTRIBUTE_SKILL_UNARMED:

        case ATTRIBUTE_SKILL_FIRE:
        case ATTRIBUTE_SKILL_AIR:
        case ATTRIBUTE_SKILL_WATER:
        case ATTRIBUTE_SKILL_EARTH:
        case ATTRIBUTE_SKILL_SPIRIT:
        case ATTRIBUTE_SKILL_MIND:
        case ATTRIBUTE_SKILL_BODY:
        case ATTRIBUTE_SKILL_LIGHT:
        case ATTRIBUTE_SKILL_DARK:
        case ATTRIBUTE_SKILL_MEDITATION:
        case ATTRIBUTE_SKILL_BOW:
        case ATTRIBUTE_SKILL_SHIELD:
        case ATTRIBUTE_SKILL_LEARNING:
            for (InventoryConstEntry entry : inventory.functionalEquipment()) {
                if (attr == ATTRIBUTE_AC_BONUS) {
                    if (isPassiveEquipment(entry->type())) {
                        v5 += entry->GetDamageDice() + entry->GetDamageMod();
                    }
                }

                if (entry->rarity() == RARITY_ARTIFACT || entry->rarity() == RARITY_RELIC) {
                    if (engine->gameTitle() == GameTitle::MM6) {
                        v62 += mm6::artifactAttributeBonus(entry->itemId, attr);
                    } else if (engine->gameTitle() == GameTitle::MM8) {
                        const auto rule = mm8::artifactAttributeRule(entry->itemId, attr);
                        v62 += rule.flat + rule.independent;
                        if (rule.halfSkill)
                            v61 = getSkillValue(*rule.halfSkill).level() / 2;
                    } else {
                        entry->GetItemBonusArtifact(this, attr, &v62);
                    }
                } else if (entry->standardEnchantment == attr) {
                    v5 += entry->standardEnchantmentStrength;
                } else {
                    entry->GetItemBonusSpecialEnchantment(this, attr, &v5, &v61);
                }
            }
            return v5 + v62 + v61;
            break;
        default:
            return 0;
    }
}

//----- (0048F73C) --------------------------------------------------------
int Character::GetMagicalBonus(Attribute a2) const {
    int v3 = 0;  // eax@4
    int v4 = 0;  // ecx@5

    switch (a2) {
        case ATTRIBUTE_RESIST_FIRE:
            v3 = this->pCharacterBuffs[CHARACTER_BUFF_RESIST_FIRE].power;
            v4 = pParty->pPartyBuffs[PARTY_BUFF_RESIST_FIRE].power;
            break;
        case ATTRIBUTE_RESIST_AIR:
            v3 = this->pCharacterBuffs[CHARACTER_BUFF_RESIST_AIR].power;
            v4 = pParty->pPartyBuffs[PARTY_BUFF_RESIST_AIR].power;
            break;
        case ATTRIBUTE_RESIST_BODY:
            v3 = this->pCharacterBuffs[CHARACTER_BUFF_RESIST_BODY].power;
            v4 = pParty->pPartyBuffs[PARTY_BUFF_RESIST_BODY].power;
            break;
        case ATTRIBUTE_RESIST_WATER:
            v3 = this->pCharacterBuffs[CHARACTER_BUFF_RESIST_WATER].power;
            v4 = pParty->pPartyBuffs[PARTY_BUFF_RESIST_WATER].power;
            break;
        case ATTRIBUTE_RESIST_EARTH:
            v3 = this->pCharacterBuffs[CHARACTER_BUFF_RESIST_EARTH].power;
            v4 = pParty->pPartyBuffs[PARTY_BUFF_RESIST_EARTH].power;
            break;
        case ATTRIBUTE_RESIST_MIND:
            v3 = this->pCharacterBuffs[CHARACTER_BUFF_RESIST_MIND].power;
            v4 = pParty->pPartyBuffs[PARTY_BUFF_RESIST_MIND].power;
            break;
        case ATTRIBUTE_ATTACK:
        case ATTRIBUTE_RANGED_ATTACK:
            v3 = this->pCharacterBuffs[CHARACTER_BUFF_BLESS]
                     .power;  // only character effect spell in both VI and VII
            break;
        case ATTRIBUTE_MELEE_DMG_BONUS:
            v3 = this->pCharacterBuffs[CHARACTER_BUFF_HEROISM].power;
            v4 = pParty->pPartyBuffs[PARTY_BUFF_HEROISM].power;
            break;
        case ATTRIBUTE_MIGHT:
            v3 = pCharacterBuffs[CHARACTER_BUFF_STRENGTH].power;
            v4 = pParty->pPartyBuffs[PARTY_BUFF_DAY_OF_GODS].power;
            break;
        case ATTRIBUTE_INTELLIGENCE:
            v3 = pCharacterBuffs[CHARACTER_BUFF_INTELLIGENCE].power;
            v4 = pParty->pPartyBuffs[PARTY_BUFF_DAY_OF_GODS].power;
            break;
        case ATTRIBUTE_PERSONALITY:
            v3 = pCharacterBuffs[CHARACTER_BUFF_PERSONALITY].power;
            v4 = pParty->pPartyBuffs[PARTY_BUFF_DAY_OF_GODS].power;
            break;
        case ATTRIBUTE_ENDURANCE:
            v3 = pCharacterBuffs[CHARACTER_BUFF_ENDURANCE].power;
            v4 = pParty->pPartyBuffs[PARTY_BUFF_DAY_OF_GODS].power;
            break;
        case ATTRIBUTE_ACCURACY:
            v3 = pCharacterBuffs[CHARACTER_BUFF_ACCURACY].power;
            v4 = pParty->pPartyBuffs[PARTY_BUFF_DAY_OF_GODS].power;
            break;
        case ATTRIBUTE_SPEED:
            v3 = pCharacterBuffs[CHARACTER_BUFF_SPEED].power;
            v4 = pParty->pPartyBuffs[PARTY_BUFF_DAY_OF_GODS].power;
            break;
        case ATTRIBUTE_LUCK:
            v3 = pCharacterBuffs[CHARACTER_BUFF_LUCK].power;
            v4 = pParty->pPartyBuffs[PARTY_BUFF_DAY_OF_GODS].power;
            break;
        case ATTRIBUTE_AC_BONUS:
            v3 = this->pCharacterBuffs[CHARACTER_BUFF_STONESKIN].power;
            v4 = pParty->pPartyBuffs[PARTY_BUFF_STONE_SKIN].power;
            break;
        default:
            break;
    }
    return v3 + v4;
}

//----- (0048F882) --------------------------------------------------------
static int hiredAlchemyBonus() {
    int bonus = CheckHiredNPCSpeciality(NPC_PROFESSION_HERBALIST) ? 4 : 0;
    if (CheckHiredNPCSpeciality(NPC_PROFESSION_APOTHECARY))
        bonus += 8;
    return bonus;
}

int Character::actualSkillLevel(Skill skill) const {
    if (skill >= SKILL_FIRST_MM8 && skill <= SKILL_LAST_MM8) {
        const int storedLevel = getSkillValue(skill).level();
        return engine->gameTitle() == GameTitle::MM8 ?
            std::min(storedLevel, mm8::characterSkillRankCap(*this, *mm8::nativeSkill(skill))) : storedLevel;
    }
    if (skill == SKILL_CLUB && engine->config->gameplay.TreatClubAsMace.value()) {
        // some items loaded in as clubs
        skill = SKILL_MACE;
    }

    // Vanilla returned 0 for CHARACTER_SKILL_MISC here, we return 1.
    int base = getSkillValue(skill).level();

    int bonus = 0;
    if (engine->gameTitle() == GameTitle::MM7 && CheckHiredNPCSpeciality(NPC_PROFESSION_SQUIRE)) {
        for (Skill squireSkill : allArmorSkills()) {
            if (skill == squireSkill) {
                bonus += 2;
                break;
            }
        }
        for (Skill squireSkill : allWeaponSkills()) {
            if (skill == squireSkill) {
                bonus += 2;
                break;
            }
        }
    }

    switch (skill) {
        case SKILL_MONSTER_ID: {
            if (CheckHiredNPCSpeciality(NPC_PROFESSION_HUNTER)) bonus = 6;
            if (engine->gameTitle() == GameTitle::MM7 && CheckHiredNPCSpeciality(NPC_PROFESSION_SAGE)) bonus += 6;
            bonus += GetItemsBonus(ATTRIBUTE_SKILL_MONSTER_ID);
        } break;

        case SKILL_ARMSMASTER: {
            if (engine->gameTitle() != GameTitle::MM6) { // MM6 has no Armsmaster, its masters add to the weapon skills.
                if (CheckHiredNPCSpeciality(NPC_PROFESSION_ARMS_MASTER)) bonus = 2;
                if (CheckHiredNPCSpeciality(NPC_PROFESSION_WEAPONS_MASTER)) bonus += 3;
            }
            bonus += GetItemsBonus(ATTRIBUTE_SKILL_ARMSMASTER);
        } break;

        case SKILL_STEALING: {
            if (CheckHiredNPCSpeciality(NPC_PROFESSION_BURGLAR)) bonus = 8;
            bonus += GetItemsBonus(ATTRIBUTE_SKILL_STEALING);
        } break;

        case SKILL_ALCHEMY: {
            bonus = hiredAlchemyBonus();
            bonus += GetItemsBonus(ATTRIBUTE_SKILL_ALCHEMY);
        } break;

        case SKILL_LEARNING: {
            bonus += GetItemsBonus(ATTRIBUTE_SKILL_LEARNING);
        } break;

        case SKILL_UNARMED: {
            if (CheckHiredNPCSpeciality(NPC_PROFESSION_MONK)) bonus = 2;
            bonus += GetItemsBonus(ATTRIBUTE_SKILL_UNARMED);
        } break;

        case SKILL_DODGE: {
            if (CheckHiredNPCSpeciality(NPC_PROFESSION_MONK)) bonus = 2;
            bonus += GetItemsBonus(ATTRIBUTE_SKILL_DODGE);
        } break;

        case SKILL_BOW:
            bonus += GetItemsBonus(ATTRIBUTE_SKILL_BOW);
            break;
        case SKILL_SHIELD:
            bonus += GetItemsBonus(ATTRIBUTE_SKILL_SHIELD);
            break;

        case SKILL_EARTH:
            if (CheckHiredNPCSpeciality(NPC_PROFESSION_APPRENTICE)) bonus = 2;
            if (CheckHiredNPCSpeciality(NPC_PROFESSION_MYSTIC)) bonus += 3;
            if (CheckHiredNPCSpeciality(NPC_PROFESSION_SPELL_MASTER)) bonus += 4;
            if (classType == CLASS_WARLOCK && PartyHasDragon())
                bonus += 3;
            bonus += GetItemsBonus(ATTRIBUTE_SKILL_EARTH);
            break;
        case SKILL_FIRE:
            if (CheckHiredNPCSpeciality(NPC_PROFESSION_APPRENTICE)) bonus = 2;
            if (CheckHiredNPCSpeciality(NPC_PROFESSION_MYSTIC)) bonus += 3;
            if (CheckHiredNPCSpeciality(NPC_PROFESSION_SPELL_MASTER)) bonus += 4;
            if (classType == CLASS_WARLOCK && PartyHasDragon())
                bonus += 3;
            bonus += GetItemsBonus(ATTRIBUTE_SKILL_FIRE);
            break;
        case SKILL_AIR:
            if (CheckHiredNPCSpeciality(NPC_PROFESSION_APPRENTICE)) bonus = 2;
            if (CheckHiredNPCSpeciality(NPC_PROFESSION_MYSTIC)) bonus += 3;
            if (CheckHiredNPCSpeciality(NPC_PROFESSION_SPELL_MASTER)) bonus += 4;
            if (classType == CLASS_WARLOCK && PartyHasDragon())
                bonus += 3;
            bonus += GetItemsBonus(ATTRIBUTE_SKILL_AIR);
            break;
        case SKILL_WATER:
            if (CheckHiredNPCSpeciality(NPC_PROFESSION_APPRENTICE)) bonus = 2;
            if (CheckHiredNPCSpeciality(NPC_PROFESSION_MYSTIC)) bonus += 3;
            if (CheckHiredNPCSpeciality(NPC_PROFESSION_SPELL_MASTER)) bonus += 4;
            if (classType == CLASS_WARLOCK && PartyHasDragon())
                bonus += 3;
            bonus += GetItemsBonus(ATTRIBUTE_SKILL_WATER);
            break;
        case SKILL_SPIRIT:
            if (CheckHiredNPCSpeciality(NPC_PROFESSION_ACOLYTE)) bonus = 2;
            if (CheckHiredNPCSpeciality(NPC_PROFESSION_INITIATE)) bonus += 3;
            if (CheckHiredNPCSpeciality(NPC_PROFESSION_PRELATE)) bonus += 4;
            if (classType == CLASS_WARLOCK && PartyHasDragon())
                bonus += 3;
            bonus += GetItemsBonus(ATTRIBUTE_SKILL_SPIRIT);
            break;
        case SKILL_MIND:
            if (CheckHiredNPCSpeciality(NPC_PROFESSION_ACOLYTE)) bonus = 2;
            if (CheckHiredNPCSpeciality(NPC_PROFESSION_INITIATE)) bonus += 3;
            if (CheckHiredNPCSpeciality(NPC_PROFESSION_PRELATE)) bonus += 4;
            if (classType == CLASS_WARLOCK && PartyHasDragon())
                bonus += 3;
            bonus += GetItemsBonus(ATTRIBUTE_SKILL_MIND);
            break;
        case SKILL_BODY:
            if (CheckHiredNPCSpeciality(NPC_PROFESSION_ACOLYTE)) bonus = 2;
            if (CheckHiredNPCSpeciality(NPC_PROFESSION_INITIATE)) bonus += 3;
            if (CheckHiredNPCSpeciality(NPC_PROFESSION_PRELATE)) bonus += 4;
            if (classType == CLASS_WARLOCK && PartyHasDragon())
                bonus += 3;
            bonus += GetItemsBonus(ATTRIBUTE_SKILL_BODY);
            break;
        case SKILL_LIGHT:
            bonus += GetItemsBonus(ATTRIBUTE_SKILL_LIGHT);
            break;
        case SKILL_DARK: {
            bonus += GetItemsBonus(ATTRIBUTE_SKILL_DARK);
        } break;

        case SKILL_MERCHANT: {
            if (CheckHiredNPCSpeciality(NPC_PROFESSION_TRADER)) bonus = 4;
            if (CheckHiredNPCSpeciality(NPC_PROFESSION_MERCHANT)) bonus += 6;
            if (CheckHiredNPCSpeciality(NPC_PROFESSION_GYPSY)) bonus += 3;
            if (CheckHiredNPCSpeciality(NPC_PROFESSION_DUPER)) bonus += 8;
            if (mm8CharacterBuffs[CHARACTER_BUFF_MM8_GLAMOUR].Active())
                bonus += mm8CharacterBuffs[CHARACTER_BUFF_MM8_GLAMOUR].power; // MM8-Rel.exe 0x490B94.
        } break;

        case SKILL_PERCEPTION: {
            if (CheckHiredNPCSpeciality(NPC_PROFESSION_SCOUT)) bonus = 6;
            if (CheckHiredNPCSpeciality(NPC_PROFESSION_PSYCHIC)) bonus += 5;
        } break;

        case SKILL_ITEM_ID:
            if (engine->gameTitle() == GameTitle::MM7 && CheckHiredNPCSpeciality(NPC_PROFESSION_SAGE)) bonus += 6;
            bonus += GetItemsBonus(ATTRIBUTE_SKILL_ITEM_ID);
            break;
        case SKILL_MEDITATION:
            bonus += GetItemsBonus(ATTRIBUTE_SKILL_MEDITATION);
            break;
        case SKILL_TRAP_DISARM: {
            if (CheckHiredNPCSpeciality(NPC_PROFESSION_TINKER)) bonus = 4;
            if (CheckHiredNPCSpeciality(NPC_PROFESSION_LOCKSMITH)) bonus += 6;
            if (CheckHiredNPCSpeciality(NPC_PROFESSION_BURGLAR)) bonus += 8;
            bonus += GetItemsBonus(ATTRIBUTE_SKILL_TRAP_DISARM);
        } break;
        default:
            break;
    }

    if (engine->gameTitle() == GameTitle::MM8)
        if (const auto native = mm8::nativeSkill(skill))
            return std::min(mm8::characterSkillRankCap(*this, *native), bonus + base);
    // Hidden internal skills retain their existing behavior outside the native skill vocabulary.
    return std::min(skills_max_level[skill], bonus + base);
}

Mastery Character::maxSkillMastery(Skill skill) const {
    if (engine->gameTitle() == GameTitle::MM6) {
        const bool supported = (skill >= SKILL_STAFF && skill <= SKILL_TRAP_DISARM) || skill == SKILL_LEARNING;
        return supported && (mm6::classLearnsSkill(*this, skill) || getSkillValue(skill)) ? MASTERY_MASTER : MASTERY_NONE;
    }
    if (engine->gameTitle() == GameTitle::MM8) {
        const auto native = mm8::nativeSkill(skill);
        return native ? static_cast<Mastery>(mm8::characterClassForm(*this).rules.masteryCaps[*native]) : MASTERY_NONE;
    }
    return minotaur::masteryCap(classType, skill);
}

CombinedSkillValue Character::getActualSkillValue(Skill skill) const {
    int level = actualSkillLevel(skill);
    Mastery mastery = getSkillValue(skill).mastery();

    if (level > 0)
        mastery = std::max(mastery, MASTERY_NOVICE);
    else if (engine->gameTitle() == GameTitle::MM8)
        mastery = MASTERY_NONE; // A form may cap a retained learned skill at zero without erasing it.

    return arcomage::applySkillEffects(*this, skill, CombinedSkillValue(level, mastery));
}

//----- (0048FC00) --------------------------------------------------------
int Character::GetSkillBonus(Attribute inSkill) const {
    if (engine->gameTitle() == GameTitle::MM6)
        return mm6::skillBonus(*this, inSkill);

                    // TODO(_): move the individual implementations to attribute
                    // classes once possible ?? check
    int armsMasterBonus = 0;
    int armmaster_skill = getActualSkillValue(SKILL_ARMSMASTER).level();
    if (armmaster_skill > 0) {
        int multiplier = 0;
        if (inSkill == ATTRIBUTE_MELEE_DMG_BONUS) {
            multiplier = GetMultiplierForSkillLevel(SKILL_ARMSMASTER, 0, 0, 1, 2);
        } else if (inSkill == ATTRIBUTE_ATTACK) {
            multiplier = GetMultiplierForSkillLevel(SKILL_ARMSMASTER, 0, 1, 1, 2);
        }
        armsMasterBonus = multiplier * armmaster_skill;
    }

    switch (inSkill) {
        case ATTRIBUTE_RANGED_DMG_BONUS:
            if (inventory.functionalEntry(ITEM_SLOT_BOW)) {
                int bowSkillLevel = getActualSkillValue(SKILL_BOW).level();
                int multiplier = GetMultiplierForSkillLevel(SKILL_BOW, 0, 0, 0, 1);
                return multiplier * bowSkillLevel;
            }
            return 0;

        case ATTRIBUTE_HEALTH: {
            int base_value = engine->gameTitle() == GameTitle::MM8 ?
                mm8::characterClassForm(*this).rules.hpPerLevel : (minotaur::isMM7Class(classType) ? minotaur::healthGrowth(classType) : pBaseHealthPerLevelByClass[classType]);
            int attrib_modif = GetBodybuilding();
            return base_value * attrib_modif;
        }

        case ATTRIBUTE_MANA: {
            int base_value = engine->gameTitle() == GameTitle::MM8 ?
                mm8::characterClassForm(*this).rules.spPerLevel : pBaseManaPerLevelByClass[minotaur::clericClass(GameTitle::MM7, classType)];
            int attrib_modif = GetMeditation();
            return base_value * attrib_modif;
        }

        case ATTRIBUTE_AC_BONUS: {
            bool wearingArmor = false;
            bool wearingLeather = false;
            int ACSum = 0;

            for (InventoryConstEntry item : inventory.functionalEquipment()) {
                Skill itemSkillType = item->skill();
                int currArmorSkillLevel = 0;
                int multiplier = 0;
                switch (itemSkillType) {
                    case SKILL_STAFF:
                        currArmorSkillLevel = getActualSkillValue(itemSkillType).level();
                        multiplier = GetMultiplierForSkillLevel(itemSkillType, 0, 1, 1, 1);
                        break;
                    case SKILL_SWORD:
                    case SKILL_SPEAR:
                        currArmorSkillLevel = getActualSkillValue(itemSkillType).level();
                        multiplier = GetMultiplierForSkillLevel(itemSkillType, 0, 0, 0, 1);
                        break;
                    case SKILL_SHIELD:
                        currArmorSkillLevel = getActualSkillValue(itemSkillType).level();
                        wearingArmor = true;
                        multiplier = GetMultiplierForSkillLevel(itemSkillType, 1, 1, 2, 2);
                        break;
                    case SKILL_LEATHER:
                        currArmorSkillLevel = getActualSkillValue(itemSkillType).level();
                        wearingLeather = true;
                        multiplier = GetMultiplierForSkillLevel(itemSkillType, 1, 1, 2, 2);
                        break;
                    case SKILL_CHAIN:
                        currArmorSkillLevel = getActualSkillValue(itemSkillType).level();
                        wearingArmor = true;
                        multiplier = GetMultiplierForSkillLevel(itemSkillType, 1, 1, 1, 1);
                        break;
                    case SKILL_PLATE:
                        currArmorSkillLevel = getActualSkillValue(itemSkillType).level();
                        wearingArmor = true;
                        multiplier = GetMultiplierForSkillLevel(itemSkillType, 1, 1, 1, 1);
                        break;
                    default:
                        break;
                }
                ACSum += multiplier * currArmorSkillLevel;
            }

            CombinedSkillValue dodgeValue = getActualSkillValue(SKILL_DODGE);
            int multiplier =
                GetMultiplierForSkillLevel(SKILL_DODGE, 1, 2, 3, 3);
            if (!wearingArmor && (!wearingLeather || dodgeValue.mastery() == MASTERY_GRANDMASTER)) {
                ACSum += multiplier * dodgeValue.level();
            }
            return ACSum;
        }

        case ATTRIBUTE_ATTACK:
            if (this->IsUnarmed()) {
                int unarmedSkill = this->getActualSkillValue(SKILL_UNARMED).level();
                if (!unarmedSkill) {
                    return 0;
                }
                int multiplier = GetMultiplierForSkillLevel(SKILL_UNARMED, 1, 1, 2, 2);
                return armsMasterBonus + multiplier * unarmedSkill;
            }
            for (InventoryConstEntry item : inventory.functionalEquipment()) {
                if (item->isMeleeWeapon()) {
                    Skill currItemSkillType = item->skill();
                    int currentItemSkillLevel = this->getActualSkillValue(currItemSkillType).level();
                    if (currItemSkillType == SKILL_BLASTER) {
                        int multiplier = GetMultiplierForSkillLevel(currItemSkillType, 1, 2, 3, 5);
                        return multiplier * currentItemSkillLevel;
                    } else if (currItemSkillType == SKILL_STAFF && this->getActualSkillValue(SKILL_STAFF).mastery() == MASTERY_GRANDMASTER) {
                        int unarmedSkillLevel = this->getActualSkillValue(SKILL_UNARMED).level();
                        int multiplier = GetMultiplierForSkillLevel(SKILL_UNARMED, 1, 1, 2, 2);
                        return multiplier * unarmedSkillLevel + armsMasterBonus + currentItemSkillLevel;
                    } else {
                        return armsMasterBonus + currentItemSkillLevel;
                    }
                }
            }
            return 0;

        case ATTRIBUTE_RANGED_ATTACK:
            for (InventoryConstEntry item : inventory.functionalEquipment()) {
                if (item->isWeapon()) {
                    Skill currentItemSkillType = item->skill();
                    int currentItemSkillLevel = this->getActualSkillValue(currentItemSkillType).level();
                    if (currentItemSkillType == SKILL_BOW) {
                        int multiplier = GetMultiplierForSkillLevel(SKILL_BOW, 1, 1, 1, 1);
                        return multiplier * currentItemSkillLevel;
                    } else if (currentItemSkillType == SKILL_BLASTER) {
                        int multiplier = GetMultiplierForSkillLevel(SKILL_BLASTER, 1, 2, 3, 5);
                        return multiplier * currentItemSkillLevel;
                    }
                }
            }
            return 0;

        case ATTRIBUTE_MELEE_DMG_BONUS:
            if (this->IsUnarmed()) {
                int unarmedSkillLevel = this->getActualSkillValue(SKILL_UNARMED).level();
                if (!unarmedSkillLevel) {
                    return 0;
                }
                int multiplier = GetMultiplierForSkillLevel(SKILL_UNARMED, 0, 1, 2, 2);
                return multiplier * unarmedSkillLevel;
            }
            for (InventoryConstEntry item : inventory.functionalEquipment()) {
                if (item->isMeleeWeapon()) {
                    Skill currItemSkillType = item->skill();
                    int currItemSkillLevel = this->getActualSkillValue(currItemSkillType).level();
                    int baseSkillBonus;
                    int multiplier;
                    switch (currItemSkillType) {
                    case SKILL_STAFF:
                        if (this->getActualSkillValue(SKILL_STAFF).mastery() >= MASTERY_GRANDMASTER &&
                            this->getActualSkillValue(SKILL_UNARMED).level() > 0) {
                            int unarmedSkillLevel = this->getActualSkillValue(SKILL_UNARMED).level();
                            int multiplier = GetMultiplierForSkillLevel(SKILL_UNARMED, 0, 1, 2, 2);
                            return multiplier * unarmedSkillLevel;
                        } else {
                            return armsMasterBonus;
                        }
                    case SKILL_DAGGER:
                        multiplier = GetMultiplierForSkillLevel(SKILL_DAGGER, 0, 0, 0, 1);
                        baseSkillBonus = multiplier * currItemSkillLevel;
                        return armsMasterBonus + baseSkillBonus;
                    case SKILL_SWORD:
                        multiplier = GetMultiplierForSkillLevel(SKILL_SWORD, 0, 0, 0, 0);
                        baseSkillBonus = multiplier * currItemSkillLevel;
                        return armsMasterBonus + baseSkillBonus;
                    case SKILL_MACE:
                    case SKILL_SPEAR:
                        multiplier = GetMultiplierForSkillLevel(currItemSkillType, 0, 1, 1, 1);
                        baseSkillBonus = multiplier * currItemSkillLevel;
                        return armsMasterBonus + baseSkillBonus;
                    case SKILL_AXE:
                        multiplier = GetMultiplierForSkillLevel(SKILL_AXE, 0, 0, 1, 1);
                        baseSkillBonus = multiplier * currItemSkillLevel;
                        return armsMasterBonus + baseSkillBonus;
                    default:
                        break;
                    }
                }
            }
            return 0;

        default:
            assert(false);
            return 0;
    }
}

int Character::GetMultiplierForSkillLevel(Skill uSkillType, int mult1, int mult2, int mult3, int mult4) const {
    // TODO(pskelton): ?? needs changing - check behavious
    Mastery masteryLvl = getActualSkillValue(uSkillType).mastery();
    switch (masteryLvl) {
        case MASTERY_NOVICE:
            return mult1;
        case MASTERY_EXPERT:
            return mult2;
        case MASTERY_MASTER:
            return mult3;
        case MASTERY_GRANDMASTER:
            return mult4;
        default:
            return 0;
    }
}

//----- (00490109) --------------------------------------------------------
// faces are:  0  1  2  3   human males
//             4  5  6  7   human females
//                   8  9   elf males
//                  10 11   elf females
//                  12 13   dwarf males
//                  14 15   dwarf females
//                  16 17   goblin males
//                  18 19   goblin females
//                     20   lich male
//                     21   lich female
//                     22   underwater suits (unused)
//                     23   zombie male
//                     24   zombie female
enum Race Character::GetRace() const {
    if (engine->gameTitle() == GameTitle::MM7 && (minotaur::isMM7Face(uCurrentFace) ||
        (uCurrentFace == 23 || uCurrentFace == 24) && minotaur::isMM7Face(uPrevFace)))
        return RACE_MINOTAUR;
    if (engine->gameTitle() == GameTitle::MM6)
        return RACE_HUMAN;
    if (uCurrentFace <= 7) {
        return RACE_HUMAN;
    } else if (uCurrentFace <= 11) {
        return RACE_ELF;
    } else if (uCurrentFace <= 15) {
        return RACE_DWARF;
    } else if (uCurrentFace <= 19) {
        return RACE_GOBLIN;
    } else {
        return RACE_HUMAN;
    }
}

std::string Character::GetRaceName() const {
    switch (GetRace()) {
        case RACE_MINOTAUR: return "Minotaur";
        case RACE_HUMAN: return localization->str(LSTR_RACE_HUMAN);
        case RACE_ELF: return localization->str(LSTR_RACE_ELF);
        case RACE_GOBLIN: return localization->str(LSTR_RACE_GOBLIN);
        case RACE_DWARF: return localization->str(LSTR_RACE_DWARF);
        default:
            assert(false);
            return std::string();  // Make the compiler happy.
    }
}

//----- (00490141) --------------------------------------------------------
Sex Character::GetSexByVoice() const {
    if (engine->gameTitle() == GameTitle::MM8)
        return mm8::portraitRules().sexes.at(uVoiceID);
    if (engine->gameTitle() == GameTitle::MM6) {
        if (uVoiceID >= mm6::kNativePortraitFaceCount) {
            MM_WARNING("Invalid MM6 voice index: {}", uVoiceID);
            return SEX_MALE;
        }
        return mm6::isFemininePortraitFace(uVoiceID) ? SEX_FEMALE : SEX_MALE;
    }
    switch (this->uVoiceID) {
        case 0u:
        case 1u:
        case 2u:
        case 3u:
        case 8u:
        case 9u:
        case 0xCu:
        case 0xDu:
        case 0x10u:
        case 0x11u:
        case 0x14u:
        case 0x17u:
            return SEX_MALE;

        case 4u:
        case 5u:
        case 6u:
        case 7u:
        case 0xAu:
        case 0xBu:
        case 0xEu:
        case 0xFu:
        case 0x12u:
        case 0x13u:
        case 0x15u:
        case 0x18u:
            return SEX_FEMALE;

        default:
            assert(false);
            return SEX_MALE;
    }
}

BodyType Character::bodyType() const {
    bool isMale = GetSexByVoice() == SEX_MALE;
    if (GetRace() == RACE_DWARF)
        return isMale ? BODY_TYPE_DWARF_MALE : BODY_TYPE_DWARF_FEMALE;
    return isMale ? BODY_TYPE_HUMAN_MALE : BODY_TYPE_HUMAN_FEMALE;
}

//----- (00490188) --------------------------------------------------------
void Character::SetInitialStats() {
    if (engine->gameTitle() == GameTitle::MM8) {
        const auto &rules = mm8::characterClassForm(*this).rules.startingStats;
        for (Attribute stat : allStatAttributes())
            _stats[stat] = rules[std::to_underlying(stat)].base;
        return;
    }
    if (engine->gameTitle() == GameTitle::MM6) {
        const int classId = std::to_underlying(classType);
        if (!mm6::isValidClass(classId))
            throw std::runtime_error("Invalid MM6 class ID for starting stats");
        const auto &base = mm6::creationRules().startingStats[mm6::classFamily(classId)];
        for (Attribute stat : allStatAttributes())
            _stats[stat] = base[std::to_underlying(stat)];
        return;
    }
    for (Attribute stat : allStatAttributes())
        _stats[stat] = creationAttribute(*this, stat).uBaseValue;
}

//----- (004901FC) --------------------------------------------------------
void Character::SetSexByVoice() {
    if (engine->gameTitle() == GameTitle::MM6 || engine->gameTitle() == GameTitle::MM8) {
        uSex = GetSexByVoice();
        return;
    }
    switch (this->uVoiceID) {
        case 0:
        case 1:
        case 2:
        case 3:
        case 8:
        case 9:
        case 0xC:
        case 0xD:
        case 0x10:
        case 0x11:
        case 0x14:
        case 0x17:
            this->uSex = SEX_MALE;
            break;
        case 4:
        case 5:
        case 6:
        case 7:
        case 0xA:
        case 0xB:
        case 0xE:
        case 0xF:
        case 0x12:
        case 0x13:
        case 0x15:
        case 0x18:
            this->uSex = SEX_FEMALE;
            break;
        default:
            assert(false);
            break;
    }
}

//----- (0049024A) --------------------------------------------------------
void Character::ChangeClass(Class cls) {
    if (engine->gameTitle() == GameTitle::MM8) {
        mm8::resetCharacterCreation(*this, {requireMM8Class(cls), std::nullopt});
        return;
    }
    if (engine->gameTitle() == GameTitle::MM6) {
        const int classId = std::to_underlying(cls);
        if (!mm6::isStartingClass(classId))
            throw std::runtime_error("Invalid MM6 starting class choice");
        classType = cls;
        if (minotaur::isMM6Class(cls) && !mm6::isMinotaurPortraitFace(uCurrentFace)) {
            uCurrentFace = 12;
            uVoiceID = 0;
            SetSexByVoice();
        }
        uLevel = 1;
        experience = 251ll + grng->random(100);
        uBirthYear = mm6::characterBirthYearBase - grng->random(6);
        for (Skill skill : allVisibleSkills())
            setSkillValue(skill, CombinedSkillValue());
        const auto &codes = mm6::creationRules().startingSkills[mm6::classFamily(classId)];
        for (int sourceSkill = 0; sourceSkill < mm6::kSkillCount; ++sourceSkill) {
            if (codes[sourceSkill] == 1) {
                const Skill skill = sourceSkill == 30 ? SKILL_LEARNING : static_cast<Skill>(sourceSkill);
                setSkillValue(skill, CombinedSkillValue::novice());
            }
        }
        SetInitialStats();
        health = GetMaxHealth();
        mana = GetMaxMana();
        return;
    }
    const bool changingRace = minotaur::isMM7Class(cls) && !minotaur::isMM7Face(uCurrentFace);
    classType = cls;
    if (changingRace) {
        uCurrentFace = 25;
        uVoiceID = 0;
        SetInitialStats();
        SetSexByVoice();
    }
    uLevel = 1;
    experience = 251ll + grng->random(100);
    uBirthYear = 1147 - grng->random(6);

    for (Skill i : allVisibleSkills()) {
        if (minotaur::startingAffinity(classType, i) != SKILL_AFFINITY_PRIMARY) {
            setSkillValue(i, CombinedSkillValue());
        } else {
            setSkillValue(i, CombinedSkillValue::novice());
        }
    }

    health = GetMaxHealth();
    mana = GetMaxMana();
}

//----- (004903C9) --------------------------------------------------------
Skill Character::GetSkillIdxByOrder(signed int order) {
    if (engine->gameTitle() == GameTitle::MM8) {
        if (order < 0 || order >= mm8::kSkillCount + 4)
            return SKILL_INVALID;
        const auto &codes = mm8::characterClassForm(*this).rules.startingSkills;
        const bool primary = order <= 1;
        const bool selected = order >= 2 && order <= 3;
        const int wanted = primary ? order : selected ? order - 2 : order - 4;
        int found = 0;
        for (int source = 0; source < mm8::kSkillCount; ++source) {
            const Skill skill = *mm8::engineSkill(source);
            if ((primary && codes[source] == 2) || (!primary && codes[source] == 1 && (!selected || getSkillValue(skill)))) {
                if (found == wanted)
                    return skill;
                ++found;
            }
        }
        return SKILL_INVALID;
    }
    if (engine->gameTitle() == GameTitle::MM6) {
        const int classId = std::to_underlying(classType);
        if (!mm6::isValidClass(classId) || order < 0 || order > 12)
            return SKILL_INVALID;
        const auto &codes = mm6::creationRules().startingSkills[mm6::classFamily(classId)];
        const bool primary = order <= 1;
        const bool selected = order >= 2 && order <= 3;
        const int wanted = primary ? order : selected ? order - 2 : order - 4;
        int found = 0;
        for (int sourceSkill = 0; sourceSkill < mm6::kSkillCount; ++sourceSkill) {
            const Skill skill = sourceSkill == 30 ? SKILL_LEARNING : static_cast<Skill>(sourceSkill);
            if ((primary && codes[sourceSkill] == 1) ||
                (!primary && codes[sourceSkill] == 2 && (!selected || pActiveSkills[skill]))) {
                if (found == wanted)
                    return skill;
                ++found;
            }
        }
        return SKILL_INVALID;
    }
    int counter;  // edx@5
    bool canBeInactive;
    SkillAffinity requiredValue;
    signed int offset;

    if (order <= 1) {
        canBeInactive = false;
        requiredValue = SKILL_AFFINITY_PRIMARY;  // 2 - primary skill
        offset = 0;
    } else if (order <= 3) {
        canBeInactive = false;
        requiredValue = SKILL_AFFINITY_AVAILABLE;  // 1 - available
        offset = 2;
    } else if (order <= 12) {
        canBeInactive = true;
        requiredValue = SKILL_AFFINITY_AVAILABLE;  // 1 - available
        offset = 4;
    } else {
        return SKILL_INVALID;
    }
    counter = 0;
    for (Skill i : allVisibleSkills()) {
        if ((this->pActiveSkills[i] || canBeInactive) &&
            minotaur::startingAffinity(classType, i) == requiredValue) {
            if (counter == order - offset) return i;
            ++counter;
        }
    }

    return SKILL_INVALID;
}

//----- (0049048D) --------------------------------------------------------
// uint16_t PartyCreation_BtnMinusClick(Character *_this, int eAttribute)
void Character::DecreaseAttribute(Attribute eAttribute) {
    if (engine->gameTitle() == GameTitle::MM8) {
        const auto &rule = mm8::characterClassForm(*this).rules.startingStats[std::to_underlying(eAttribute)];
        _stats[eAttribute] = mm8::decreasedCreationStat(rule, _stats[eAttribute]);
        return;
    }
    if (engine->gameTitle() == GameTitle::MM6) {
        const int classId = std::to_underlying(classType);
        if (!mm6::isValidClass(classId))
            throw std::runtime_error("Invalid MM6 class ID for attribute change");
        const int base = mm6::creationRules().startingStats[mm6::classFamily(classId)][std::to_underlying(eAttribute)];
        if (_stats[eAttribute] > base - 2)
            --_stats[eAttribute];
        return;
    }
    int pBaseValue;    // ecx@1
    int pDroppedStep;  // ebx@1
    int pStep;         // esi@1
    int uMinValue;     // [sp+Ch] [bp-4h]@1

    pBaseValue = creationAttribute(*this, eAttribute).uBaseValue;
    pDroppedStep = creationAttribute(*this, eAttribute).uDroppedStep;
    uMinValue = pBaseValue - 2;
    pStep = creationAttribute(*this, eAttribute).uBaseStep;
    int *AttrToChange = &this->_stats[eAttribute];
    if (*AttrToChange <= pBaseValue) pStep = pDroppedStep;
    if (*AttrToChange - pStep >= uMinValue) *AttrToChange -= pStep;
}

//----- (004905F5) --------------------------------------------------------
// signed int  PartyCreation_BtnPlusClick(Character *this, int eAttribute)
void Character::IncreaseAttribute(Attribute attribute) {
    _stats[attribute] = increasedCreationAttribute(attribute, CharacterCreation_GetUnspentAttributePointCount());
}

int Character::increasedCreationAttribute(Attribute attribute, int remaining) const {
    const int current = _stats[attribute];
    if (engine->gameTitle() == GameTitle::MM8) {
        const auto &rule = mm8::characterClassForm(*this).rules.startingStats[std::to_underlying(attribute)];
        return mm8::increasedCreationStat(rule, current, remaining);
    }
    if (engine->gameTitle() == GameTitle::MM6)
        return current < 25 && remaining > 0 ? current + 1 : current;

    const auto rule = creationAttribute(*this, attribute);
    const int gain = current < rule.uBaseValue ? rule.uDroppedStep : rule.uBaseStep;
    const int cost = current < rule.uBaseValue ? rule.uBaseStep : rule.uDroppedStep;
    return remaining >= cost && current + gain <= rule.uMaxValue ? current + gain : current;
}

//----- (0049070F) --------------------------------------------------------
void Character::resetTempBonuses() {
    // this is also used during party rest and heal so only buffs and bonuses are reset
    this->sLevelModifier = 0;
    this->sACModifier = 0;
    this->_statBonuses.fill(0);
    this->sResFireBonus = 0;
    this->sResAirBonus = 0;
    this->sResWaterBonus = 0;
    this->sResEarthBonus = 0;
    this->sResPhysicalBonus = 0;
    this->sResMagicBonus = 0;
    this->sResSpiritBonus = 0;
    this->sResMindBonus = 0;
    this->sResBodyBonus = 0;
    this->sResLightBonus = 0;
    this->sResDarkBonus = 0;

    this->_ranged_dmg_bonus = 0;
    this->_ranged_atk_bonus = 0;
    this->_melee_dmg_bonus = 0;
    this->_some_attack_bonus = 0;
    this->_mana_related = 0;
    this->uFullManaBonus = 0;
    this->_health_related = 0;
    this->uFullHealthBonus = 0;
}

//----- (004907E7) --------------------------------------------------------
Color Character::GetStatColor(Attribute uStat) const {
    int base_attribute_value;
    if (engine->gameTitle() == GameTitle::MM8) {
        base_attribute_value = mm8::characterClassForm(*this).rules.startingStats[std::to_underlying(uStat)].base;
    } else if (engine->gameTitle() == GameTitle::MM6) {
        const int classId = std::to_underlying(classType);
        if (!mm6::isValidClass(classId))
            throw std::runtime_error("Invalid MM6 class ID for creation stat color");
        base_attribute_value = mm6::creationRules().startingStats[mm6::classFamily(classId)][std::to_underlying(uStat)];
    } else {
        base_attribute_value = creationAttribute(*this, uStat).uBaseValue;
    }

    int attribute_value = _stats[uStat];
    if (attribute_value == base_attribute_value)
        return ui_character_stat_default_color;
    else if (attribute_value > base_attribute_value)
        return ui_character_stat_buffed_color;
    else
        return ui_character_stat_debuffed_color;
}

//----- (004908A8) --------------------------------------------------------
bool Character::DiscardConditionIfLastsLongerThan(Condition uCondition,
                                                  Time time) {
    if (conditions.has(uCondition) && time < conditions.get(uCondition)) {
        conditions.reset(uCondition);
        return true;
    } else {
        return false;
    }
}

/**
 * Uses the held Enchanted Amulet on a member, giving the month's reward and the day's curse.
 *
 * @param target                        Member the amulet is used on.
 * @param targetIndex                   Party slot of `target`.
 */
static void useMM8EnchantedAmulet(Character *target, int targetIndex) {
    const mm8::AmuletMonth month = mm8::amuletMonth(pParty->uCurrentMonth);
    const int amount = month.amountPerWeek * (pParty->uCurrentMonthWeek + 1);
    std::string status;
    switch (month.reward) {
    case mm8::AMULET_REWARD_ATTRIBUTE:
        target->_stats[month.attribute] += amount;
        status = fmt::format("+{} {} {}", amount, localization->attributeName(month.attribute), localization->str(LSTR_PERMANENT));
        break;
    case mm8::AMULET_REWARD_GOLD:
        pParty->partyFindsGold(amount, GOLD_RECEIVE_SHARE);
        status = fmt::format("+{} {}", amount, localization->str(LSTR_GOLD));
        break;
    case mm8::AMULET_REWARD_FOOD:
        pParty->GiveFood(amount);
        status = fmt::format("+{} {}", amount, localization->str(LSTR_FOOD));
        break;
    case mm8::AMULET_REWARD_SKILL_POINTS:
        target->uSkillPoints += amount;
        status = fmt::format("+{} {}", amount, localization->str(LSTR_SKILL_POINTS));
        break;
    case mm8::AMULET_REWARD_EXPERIENCE:
        target->experience += amount;
        status = fmt::format("+{} {}", amount, localization->str(LSTR_EXPERIENCE));
        break;
    case mm8::AMULET_REWARD_RESISTANCE: {
        const mm8::AmuletResistance resistance = grng->randomSample(mm8::amuletResistances());
        target->*resistance.base += amount;
        status = fmt::format("+{} {} {}", amount, localization->spellSchoolName(resistance.school), localization->str(LSTR_PERMANENT));
        break;
    }
    }
    engine->_statusBar->setEvent(status);
    pParty->takeHoldingItem();
    spell_fx_renderer->SetPlayerBuffAnim(SPELL_QUEST_COMPLETED, targetIndex);
    target->playReaction(SPEECH_QUEST_GOT);
    pAudioPlayer->playUISound(mm8::kAmuletSound);
    if (std::optional<Condition> curse = mm8::amuletCurse(pParty->uCurrentDayOfMonth)) {
        target->SetCondition(*curse, 0);
        pAudioPlayer->playUISound(mm8::kAmuletCurseSound);
    }
}

/**
 * Uses the held item on a member as MM8 does for an item that isn't a reagent, potion, scroll or book.
 *
 * @param target                        Member the item is used on.
 * @param targetIndex                   Party slot of `target`.
 */
static void useMM8MiscItem(Character *target, int targetIndex) {
    switch (mm8::miscItemUse(pParty->pPickedItem.itemId)) {
    case mm8::MISC_ITEM_USE_FLUTE:
        pAudioPlayer->playUISound(mm8::fluteSound(engine->config->gameplay.FixMM8FluteSound.value()));
        return;
    case mm8::MISC_ITEM_USE_OGRE_EAR:
        pParty->GiveFood(1);
        target->playReaction(mm8::ogreEarReaction(mm8::characterClassIdentity(*target)));
        pAudioPlayer->playUISound(INTERFACE_SOUND_EAT);
        pParty->takeHoldingItem();
        engine->_statusBar->setEvent(mm8::kOgreEarStatus);
        return;
    case mm8::MISC_ITEM_USE_GREEN_APPLE:
        pParty->GiveFood(1);
        target->playReaction(mm8::kGreenAppleReaction);
        pAudioPlayer->playUISound(INTERFACE_SOUND_EAT);
        pParty->takeHoldingItem();
        return;
    case mm8::MISC_ITEM_USE_HORSESHOE:
        if (mm8::mods::horseshoeSkillPointChoiceEnabled(engine->gameTitle())) {
            openMM8HorseshoeSkillPointsPopup(targetIndex);
            return;
        }
        spell_fx_renderer->SetPlayerBuffAnim(SPELL_QUEST_COMPLETED, targetIndex);
        pAudioPlayer->playUISound(INTERFACE_SOUND_QUEST);
        target->uSkillPoints += 2; // MM8 shows no status text for it.
        pParty->takeHoldingItem();
        return;
    case mm8::MISC_ITEM_USE_ENCHANTED_AMULET:
        useMM8EnchantedAmulet(target, targetIndex);
        return;
    case mm8::MISC_ITEM_USE_NONE:
        engine->_statusBar->setEvent(LSTR_S_CAN_NOT_BE_USED_THAT_WAY, pParty->pPickedItem.GetDisplayName());
        pAudioPlayer->playUISound(SOUND_error);
        return;
    }
}

/**
 * Feeds the held reagent to a member as MM8 does, or refuses it.
 *
 * @param target                        Member who eats the reagent.
 * @return                              Whether it was eaten. A refused reagent stays on the cursor.
 */
static bool useMM8Reagent(Character *target) {
    switch (mm8::reagentUse(pParty->pPickedItem.itemId)) {
    case mm8::REAGENT_USE_HEAL:
        target->Heal(2);
        target->playReaction(mm8::kReagentReaction);
        return true;
    case mm8::REAGENT_USE_MANA:
        target->mana = std::min(target->mana + 2, target->GetMaxMana());
        target->playReaction(mm8::kReagentReaction);
        return true;
    case mm8::REAGENT_USE_POISON:
        target->SetCondition(CONDITION_POISON_WEAK, 1);
        return true;
    case mm8::REAGENT_USE_NONE:
        break;
    }
    engine->_statusBar->setEvent(LSTR_S_CAN_NOT_BE_USED_THAT_WAY, pParty->pPickedItem.GetDisplayName());
    pAudioPlayer->playUISound(SOUND_error);
    return false;
}

void Character::useItem(int targetCharacter, bool isPortraitClick) {
    Character *playerAffected = &pParty->pCharacters[targetCharacter];
    if (pParty->bTurnBasedModeOn && (pTurnEngine->turn_stage == TE_WAIT || pTurnEngine->turn_stage == TE_MOVEMENT)) {
        return;
    }
    if (engine->gameTitle() == GameTitle::MM6 &&
        mm6::shouldBlockDirectUse(pParty->pPickedItem.itemId, pParty->pPickedItem.type())) {
        if (engine->config->gameplay.FixWastedBlackPotion.value() && mm6::isRepeatedEssence(*playerAffected, pParty->pPickedItem.itemId)) {
            pAudioPlayer->playUISound(SOUND_error);
            return;
        }
        if (!mm6::drinkPotion(*playerAffected, pParty->pPickedItem.itemId, pParty->GetPlayingTime())) {
            engine->_statusBar->setEvent(LSTR_S_CAN_NOT_BE_USED_THAT_WAY, pParty->pPickedItem.GetDisplayName());
            pAudioPlayer->playUISound(SOUND_error);
            return;
        }
        mm6::sparklePotionPortrait(pParty->pPickedItem.itemId, targetCharacter);
        pAudioPlayer->playUISound(pParty->pPickedItem.type() == ITEM_TYPE_REAGENT ? INTERFACE_SOUND_EAT : INTERFACE_SOUND_DRINK);
        if (pGUIWindow_CurrentMenu && pGUIWindow_CurrentMenu->eWindowType != WINDOW_NULL)
            engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 0, 0);
        if (pParty->bTurnBasedModeOn) {
            pParty->pTurnBasedCharacterRecoveryTimes[targetCharacter] = 100_ticks;
            SetRecoveryTime(100_ticks);
            pTurnEngine->ApplyPlayerAction();
        } else {
            SetRecoveryTime(debug_non_combat_recovery_mul * flt_debugrecmod3 * 100_ticks);
        }
        pParty->takeHoldingItem(); // No empty bottle comes back.
        return;
    }
    if (pParty->pPickedItem.isReagent()) {
        // TODO(Nik-RE-dev): this looks like some artifact from MM6 (where you can eat reagents)
        // In MM7 these item IDs are invalid (plus index 161 used twice which is wrong)
        if (engine->gameTitle() == GameTitle::MM8) {
            if (!useMM8Reagent(playerAffected))
                return;
        } else if (pParty->pPickedItem.itemId == ITEM_161) {
            playerAffected->SetCondition(CONDITION_POISON_WEAK, 1);
        } else if (pParty->pPickedItem.itemId == ITEM_161) {
            playerAffected->mana += 2;
            if (playerAffected->mana > playerAffected->GetMaxMana()) {
                playerAffected->mana = playerAffected->GetMaxMana();
            }
            playerAffected->playReaction(SPEECH_DRINK_POTION);
        } else if (pParty->pPickedItem.itemId == ITEM_162) {
            playerAffected->Heal(2);
            playerAffected->playReaction(SPEECH_DRINK_POTION);
        } else {
            engine->_statusBar->setEvent(LSTR_S_CAN_NOT_BE_USED_THAT_WAY, pParty->pPickedItem.GetDisplayName());
            pAudioPlayer->playUISound(SOUND_error);
            return;
        }
        pAudioPlayer->playUISound(INTERFACE_SOUND_EAT);

        if (pGUIWindow_CurrentMenu &&
            pGUIWindow_CurrentMenu->eWindowType != WINDOW_NULL) {
            engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 0, 0);
        }
        //if (v73) {
            if (pParty->bTurnBasedModeOn) {
                pParty->pTurnBasedCharacterRecoveryTimes[targetCharacter] = 100_ticks;
                this->SetRecoveryTime(100_ticks);
                pTurnEngine->ApplyPlayerAction();
            } else {
                this->SetRecoveryTime(debug_non_combat_recovery_mul * flt_debugrecmod3 * 100_ticks);
            }
        //}
        pParty->takeHoldingItem();
        return;
    }

    if (pParty->pPickedItem.isPotion()) {
        // Eradicated characters have no body left to drink with. Vanilla lets them, so this is behind a config option.
        if (engine->config->gameplay.NoPotionsForEradicated.value() && playerAffected->IsEradicated()) {
            engine->_statusBar->setEvent(LSTR_THAT_PLAYER_IS_S, localization->characterConditionName(playerAffected->GetMajorConditionIdx()));
            pAudioPlayer->playUISound(SOUND_error);
            return;
        }
        if (engine->gameTitle() == GameTitle::MM8) {
            // Prove that consumption can clear the native item before publishing effects or recovery.
            Item consumed = pParty->pPickedItem;
            consumed.Reset();
        }
        // TODO(Nik-RE-dev): no CanAct check?
        int potionStrength = pParty->pPickedItem.potionPower;
        Duration buffDuration = Duration::fromMinutes(30 * potionStrength); // all buffs have same duration based on potion strength
        auto applyPotionBuff = [&](CharacterBuff key, Mastery nativeMastery) {
            SpellBuff &buff = playerAffected->pCharacterBuffs[key];
            const Time expiry = pParty->GetPlayingTime() + buffDuration;
            if (engine->gameTitle() == GameTitle::MM8) {
                const uint16_t power = nativeMastery == MASTERY_NONE ? static_cast<uint16_t>(static_cast<uint32_t>(potionStrength) * 3u) : 5;
                mm8::applyPersonalBuff(&buff, expiry, nativeMastery, power);
            } else {
                buff.Apply(expiry, MASTERY_MASTER, nativeMastery == MASTERY_NONE ? potionStrength * 3 : 5, 0, -1);
            }
        };
        switch (pParty->pPickedItem.itemId) {
            case ITEM_POTION_CATALYST:
                playerAffected->SetCondition(CONDITION_POISON_WEAK, 1);
                break;

            case ITEM_POTION_CURE_WOUNDS:
                playerAffected->Heal(potionStrength + 10);
                break;

            case ITEM_POTION_MAGIC:
                playerAffected->mana += potionStrength + 10;
                if (playerAffected->mana > playerAffected->GetMaxMana()) {
                    playerAffected->mana = playerAffected->GetMaxMana();
                }
                break;

            case ITEM_POTION_CURE_WEAKNESS:
                playerAffected->conditions.reset(CONDITION_WEAK);
                break;

            case ITEM_POTION_CURE_DISEASE:
                playerAffected->conditions.reset(CONDITION_DISEASE_SEVERE);
                playerAffected->conditions.reset(CONDITION_DISEASE_MEDIUM);
                playerAffected->conditions.reset(CONDITION_DISEASE_WEAK);
                break;

            case ITEM_POTION_CURE_POISON:
                playerAffected->conditions.reset(CONDITION_POISON_SEVERE);
                playerAffected->conditions.reset(CONDITION_POISON_MEDIUM);
                playerAffected->conditions.reset(CONDITION_POISON_WEAK);
                break;

            case ITEM_POTION_AWAKEN:
                playerAffected->conditions.reset(CONDITION_SLEEP);
                break;

            case ITEM_POTION_HASTE:
                if (!playerAffected->conditions.has(CONDITION_WEAK)) {
                    applyPotionBuff(CHARACTER_BUFF_HASTE, MASTERY_MASTER);
                }
                break;

            case ITEM_POTION_HEROISM:
                applyPotionBuff(CHARACTER_BUFF_HEROISM, MASTERY_MASTER);
                break;

            case ITEM_POTION_BLESS:
                applyPotionBuff(CHARACTER_BUFF_BLESS, MASTERY_MASTER);
                break;

            case ITEM_POTION_PRESERVATION:
                applyPotionBuff(CHARACTER_BUFF_PRESERVATION, MASTERY_NONE);
                break;

            case ITEM_POTION_SHIELD:
                applyPotionBuff(CHARACTER_BUFF_SHIELD, MASTERY_NONE);
                break;

            case ITEM_POTION_STONESKIN:
                applyPotionBuff(CHARACTER_BUFF_STONESKIN, MASTERY_MASTER);
                break;

            case ITEM_POTION_WATER_BREATHING:
                applyPotionBuff(CHARACTER_BUFF_WATER_WALK, MASTERY_MASTER);
                // Drink potion reaction was missing
                break;

            case ITEM_POTION_REMOVE_FEAR:
                playerAffected->conditions.reset(CONDITION_FEAR);
                break;

            case ITEM_POTION_REMOVE_CURSE:
                playerAffected->conditions.reset(CONDITION_CURSED);
                break;

            case ITEM_POTION_CURE_INSANITY:
                playerAffected->conditions.reset(CONDITION_INSANE);
                break;

            case ITEM_POTION_MIGHT_BOOST:
                applyPotionBuff(CHARACTER_BUFF_STRENGTH, MASTERY_NONE);
                break;

            case ITEM_POTION_INTELLECT_BOOST:
                applyPotionBuff(CHARACTER_BUFF_INTELLIGENCE, MASTERY_NONE);
                break;

            case ITEM_POTION_PERSONALITY_BOOST:
                applyPotionBuff(CHARACTER_BUFF_PERSONALITY, MASTERY_NONE);
                break;

            case ITEM_POTION_ENDURANCE_BOOST:
                applyPotionBuff(CHARACTER_BUFF_ENDURANCE, MASTERY_NONE);
                break;

            case ITEM_POTION_SPEED_BOOST:
                applyPotionBuff(CHARACTER_BUFF_SPEED, MASTERY_NONE);
                break;

            case ITEM_POTION_ACCURACY_BOOST:
                applyPotionBuff(CHARACTER_BUFF_ACCURACY, MASTERY_NONE);
                break;

            case ITEM_POTION_CURE_PARALYSIS:
                playerAffected->conditions.reset(CONDITION_PARALYZED);
                break;

            case ITEM_POTION_DIVINE_RESTORATION:
            {
                Time deadTime = playerAffected->conditions.get(CONDITION_DEAD);
                Time petrifedTime = playerAffected->conditions.get(CONDITION_PETRIFIED);
                Time eradicatedTime = playerAffected->conditions.get(CONDITION_ERADICATED);
                playerAffected->ResetAllConditions();
                playerAffected->conditions.set(CONDITION_DEAD, deadTime);
                playerAffected->conditions.set(CONDITION_PETRIFIED, petrifedTime);
                playerAffected->conditions.set(CONDITION_ERADICATED, eradicatedTime);
                break;
            }

            case ITEM_POTION_DIVINE_CURE:
                playerAffected->Heal(5 * potionStrength);
                break;

            case ITEM_POTION_DIVINE_POWER:
                playerAffected->mana += 5 * potionStrength;
                if (playerAffected->mana > playerAffected->GetMaxMana())
                    playerAffected->mana = playerAffected->GetMaxMana();
                break;

            case ITEM_POTION_LUCK_BOOST:
                applyPotionBuff(CHARACTER_BUFF_LUCK, MASTERY_NONE);
                break;

            case ITEM_POTION_FIRE_RESISTANCE:
                applyPotionBuff(CHARACTER_BUFF_RESIST_FIRE, MASTERY_NONE);
                break;

            case ITEM_POTION_AIR_RESISTANCE:
                applyPotionBuff(CHARACTER_BUFF_RESIST_AIR, MASTERY_NONE);
                break;

            case ITEM_POTION_WATER_RESISTANCE:
                applyPotionBuff(CHARACTER_BUFF_RESIST_WATER, MASTERY_NONE);
                break;

            case ITEM_POTION_EARTH_RESISTANCE:
                applyPotionBuff(CHARACTER_BUFF_RESIST_EARTH, MASTERY_NONE);
                break;

            case ITEM_POTION_MIND_RESISTANCE:
                applyPotionBuff(CHARACTER_BUFF_RESIST_MIND, MASTERY_NONE);
                break;

            case ITEM_POTION_BODY_RESISTANCE:
                applyPotionBuff(CHARACTER_BUFF_RESIST_BODY, MASTERY_NONE);
                break;

            case ITEM_POTION_STONE_TO_FLESH:
                playerAffected->conditions.reset(CONDITION_PETRIFIED);
                break;

            case ITEM_POTION_PURE_LUCK:
            case ITEM_POTION_PURE_SPEED:
            case ITEM_POTION_PURE_INTELLECT:
            case ITEM_POTION_PURE_ENDURANCE:
            case ITEM_POTION_PURE_PERSONALITY:
            case ITEM_POTION_PURE_ACCURACY:
            case ITEM_POTION_PURE_MIGHT: {
                Attribute stat = statForPureStatPotion(pParty->pPickedItem.itemId);
                if (engine->gameTitle() == GameTitle::MM8 && engine->config->gameplay.FixWastedBlackPotion.value() &&
                    playerAffected->_pureStatPotionUsed[stat]) {
                    // MM8 GrayFace Hooks.pas3301..3307 returns through1.1's4671CA, before drink/recovery/consumption.
                    pAudioPlayer->playUISound(SOUND_error);
                    return;
                }
                if (!playerAffected->_pureStatPotionUsed[stat]) {
                    playerAffected->_stats[stat] += 50;
                    playerAffected->_pureStatPotionUsed[stat] = true;
                }
                break;
            }

            case ITEM_POTION_REJUVENATION:
                playerAffected->sAgeModifier = 0;
                break;

            default:
                engine->_statusBar->setEvent(LSTR_S_CAN_NOT_BE_USED_THAT_WAY, pParty->pPickedItem.GetDisplayName());
                pAudioPlayer->playUISound(SOUND_error);
                return;
        }
        if (pParty->pPickedItem.itemId != ITEM_POTION_CATALYST) {
            playerAffected->playReaction(SPEECH_DRINK_POTION);
        }
        pAudioPlayer->playUISound(INTERFACE_SOUND_DRINK);
        if (pGUIWindow_CurrentMenu && pGUIWindow_CurrentMenu->eWindowType != WINDOW_NULL) {
            engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 0, 0);
        }
        if (pParty->bTurnBasedModeOn) {
            pParty->pTurnBasedCharacterRecoveryTimes[targetCharacter] = 100_ticks;
            this->SetRecoveryTime(100_ticks);
            pTurnEngine->ApplyPlayerAction();
        } else {
            this->SetRecoveryTime(debug_non_combat_recovery_mul * flt_debugrecmod3 * 100_ticks);
        }
        pParty->takeHoldingItem();
        return;
    }

    if (pParty->pPickedItem.isSpellScroll()) {
        if (engine->gameTitle() == GameTitle::MM6) {
            mm6::useHeldScroll(targetCharacter, isPortraitClick);
            return;
        }
        if (current_screen_type == SCREEN_CASTING) {
            return;
        }
        if (!playerAffected->CanAct()) {
            engine->_statusBar->setEvent(LSTR_THAT_PLAYER_IS_S, localization->characterConditionName(playerAffected->GetMajorConditionIdx()));
            pAudioPlayer->playUISound(SOUND_error);
            return;
        }
        if (engine->underwaterBlocksCasting()) {
            engine->_statusBar->setEvent(LSTR_YOU_CAN_NOT_DO_THAT_WHILE_YOU_ARE);
            pAudioPlayer->playUISound(SOUND_error);
            return;
        }
        const bool mm8 = engine->gameTitle() == GameTitle::MM8;
        const bool refusesInactive = !mm8 || engine->config->gameplay.FixMM8InactiveScrollReaders.value();
        const bool waitsForTurn = mm8 && pParty->bTurnBasedModeOn &&
                                  (!pParty->hasActiveCharacter() || pParty->activeCharacterIndex() != targetCharacter);
        if (refusesInactive && (playerAffected->timeToRecovery || waitsForTurn)) {
            engine->_statusBar->setEvent(LSTR_PLAYER_IS_NOT_ACTIVE);
            pAudioPlayer->playUISound(SOUND_error);
            return;
        }

        const ItemId scrollId = pParty->pPickedItem.itemId;
        SpellId scrollSpellId = engine->gameTitle() == GameTitle::MM8 ? mm8::spellForScroll(scrollId) : spellForScroll(scrollId);
        if (isSpellTargetsItem(scrollSpellId)) {
            Item scroll = pParty->takeHoldingItem();
            pGUIWindow_CurrentMenu = nullptr;
            current_screen_type = SCREEN_GAME;
            pushScrollSpell(scrollSpellId, targetCharacter, scroll);
        } else {
            // Process spell on next frame after game exits inventory window.
            engine->_messageQueue->addMessageNextFrame(UIMSG_SpellScrollUse, std::to_underlying(pParty->pPickedItem.itemId), targetCharacter);
            if (current_screen_type != SCREEN_GAME && pGUIWindow_CurrentMenu && (pGUIWindow_CurrentMenu->eWindowType != WINDOW_NULL)) {
                engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 0, 0);
            }
        }
        return;
    }

    if (pParty->pPickedItem.isBook()) {
        if (engine->gameTitle() == GameTitle::MM6) {
            const SpellId spell = mm6::spellForSpellbook(pParty->pPickedItem.itemId);
            switch (mm6::readSpellbook(playerAffected->bHaveSpell[spell], playerAffected->CanAct(),
                                       playerAffected->getSkillValue(skillForSpell(spell)).level() > 0)) {
                case mm6::SPELLBOOK_READ_ALREADY_KNOWN:
                    engine->_statusBar->setEvent(LSTR_YOU_ALREADY_KNOW_THE_S_SPELL, pParty->pPickedItem.GetDisplayName());
                    pAudioPlayer->playUISound(SOUND_error);
                    break;
                case mm6::SPELLBOOK_READ_CANT_ACT:
                    engine->_statusBar->setEvent(LSTR_THAT_PLAYER_IS_S, localization->characterConditionName(playerAffected->GetMajorConditionIdx()));
                    pAudioPlayer->playUISound(SOUND_error);
                    break;
                case mm6::SPELLBOOK_READ_NO_SKILL:
                    engine->_statusBar->setEvent(LSTR_YOU_DONT_HAVE_THE_SKILL_TO_LEARN_S, pParty->pPickedItem.GetDisplayName());
                    playerAffected->playReaction(SPEECH_CANT_LEARN_SPELL);
                    break;
                case mm6::SPELLBOOK_READ_LEARNED:
                    playerAffected->bHaveSpell[spell] = true;
                    playerAffected->playReaction(SPEECH_LEARN_SPELL);
                    pParty->takeHoldingItem();
                    break;
            }
            return;
        }
        const ItemId bookId = pParty->pPickedItem.itemId;
        const bool isMM8 = engine->gameTitle() == GameTitle::MM8;
        SpellId bookSpellId = isMM8 ? mm8::spellForSpellbook(bookId) : spellForSpellbook(bookId);
        if (playerAffected->knowsSpell(bookSpellId)) {
            engine->_statusBar->setEvent(LSTR_YOU_ALREADY_KNOW_THE_S_SPELL, pParty->pPickedItem.GetDisplayName());
            pAudioPlayer->playUISound(SOUND_error);
            return;
        }
        if (!playerAffected->CanAct()) {
            engine->_statusBar->setEvent(LSTR_THAT_PLAYER_IS_S, localization->characterConditionName(playerAffected->GetMajorConditionIdx()));
            pAudioPlayer->playUISound(SOUND_error);
            return;
        }

        Mastery requiredMastery = isMM8 ? mm8::spellbookMastery(bookId) : pSpellDatas[bookSpellId].skillMastery;
        Skill skill = skillForSpell(bookSpellId);
        CombinedSkillValue val = playerAffected->getSkillValue(skill);

        if (requiredMastery > val.mastery() || val.level() == 0) {
            engine->_statusBar->setEvent(LSTR_YOU_DONT_HAVE_THE_SKILL_TO_LEARN_S, pParty->pPickedItem.GetDisplayName());
            playerAffected->playReaction(SPEECH_CANT_LEARN_SPELL);
            return;
        }
        playerAffected->setSpellKnown(bookSpellId);
        playerAffected->playReaction(SPEECH_LEARN_SPELL);

        // if (pGUIWindow_CurrentMenu && pGUIWindow_CurrentMenu->eWindowType != WINDOW_NULL) {
        //     if (!v73) { // v73 is always 0 at this point
        //         mouse->RemoveHoldingItem();
        //         return;
        //     }
        //     engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 0, 0);
        // }
        //       if ( v73 ) // v73 is always 0 at this point
        //       {
        //         if ( pParty->bTurnBasedModeOn )
        //         {
        //           pParty->pTurnBasedCharacterRecoveryTimes[player_num-1] = 100;
        //           thisb->SetRecoveryTime(100);
        //           pTurnEngine->ApplyPlayerAction();
        //         }
        //         else
        //         {
        //           thisb->SetRecoveryTime(flt_6BE3A4_debug_recmod1 * 213.3333333333333);
        //         }
        //       }
        pParty->takeHoldingItem();
        return;
    }

    if (pParty->pPickedItem.isMessageScroll()) {
        if (playerAffected->CanAct()) {
            CreateMsgScrollWindow(pParty->pPickedItem.itemId);
            playerAffected->playReaction(SPEECH_READ_SCROLL);
            return;
        }

        engine->_statusBar->setEvent(LSTR_THAT_PLAYER_IS_S, localization->characterConditionName(playerAffected->GetMajorConditionIdx()));
        pAudioPlayer->playUISound(SOUND_error);
        return;
    }

    // Everything else
    {
        if (engine->gameTitle() == GameTitle::MM8) {
            useMM8MiscItem(playerAffected, targetCharacter);
            return;
        }
        if (pParty->pPickedItem.itemId == ITEM_GENIE_LAMP) {
            int value = pParty->uCurrentMonthWeek + 1;

            std::string status;
            switch (pParty->uCurrentMonth) {
                case 0: // Jan
                    playerAffected->_stats[ATTRIBUTE_MIGHT] += value;
                    status = fmt::format("+{} {} {}", value, localization->attributeName(ATTRIBUTE_MIGHT), localization->str(LSTR_PERMANENT));
                    break;
                case 1: // Feb
                    playerAffected->_stats[ATTRIBUTE_INTELLIGENCE] += value;
                    status = fmt::format("+{} {} {}", value, localization->attributeName(ATTRIBUTE_INTELLIGENCE), localization->str(LSTR_PERMANENT));
                    break;
                case 2: // Mar
                    playerAffected->_stats[ATTRIBUTE_PERSONALITY] += value;
                    status = fmt::format("+{} {} {}", value, localization->attributeName(ATTRIBUTE_PERSONALITY), localization->str(LSTR_PERMANENT));
                    break;
                case 3: // Apr
                    playerAffected->_stats[ATTRIBUTE_ENDURANCE] += value;
                    status = fmt::format("+{} {} {}", value, localization->attributeName(ATTRIBUTE_ENDURANCE), localization->str(LSTR_PERMANENT));
                    break;
                case 4: // May
                    playerAffected->_stats[ATTRIBUTE_ACCURACY] += value;
                    status = fmt::format("+{} {} {}", value, localization->attributeName(ATTRIBUTE_ACCURACY), localization->str(LSTR_PERMANENT));
                    break;
                case 5: // Jun
                    playerAffected->_stats[ATTRIBUTE_SPEED] += value;
                    status = fmt::format("+{} {} {}", value, localization->attributeName(ATTRIBUTE_SPEED), localization->str(LSTR_PERMANENT));
                    break;
                case 6: // Jul
                    playerAffected->_stats[ATTRIBUTE_LUCK] += value;
                    status = fmt::format("+{} {} {}", value, localization->attributeName(ATTRIBUTE_LUCK), localization->str(LSTR_PERMANENT));
                    break;
                case 7: // Aug
                    pParty->partyFindsGold(1000 * value, GOLD_RECEIVE_SHARE);
                    status = fmt::format("+{} {}", 1000 * value, localization->str(LSTR_GOLD));
                    break;
                case 8: // Sep
                    pParty->GiveFood(5 * value);
                    status = fmt::format("+{} {}", 5 * value, localization->str(LSTR_FOOD));
                    break;
                case 9: // Oct
                    playerAffected->uSkillPoints += 2 * value;
                    status = fmt::format("+{} {}", 2 * value, localization->str(LSTR_SKILL_POINTS));
                    break;
                case 10: // Nov
                    playerAffected->experience += 2500ll * value;
                    status = fmt::format("+{} {}", 2500ll * value, localization->str(LSTR_EXPERIENCE));
                    break;
                case 11: { // Dec
                    static constexpr std::initializer_list<MagicSchool> possibleResistances = {
                        MAGIC_SCHOOL_FIRE,
                        MAGIC_SCHOOL_AIR,
                        MAGIC_SCHOOL_WATER,
                        MAGIC_SCHOOL_EARTH,
                        MAGIC_SCHOOL_MIND,
                        MAGIC_SCHOOL_BODY
                        // Note: no spirit resistance.
                    };
                    static_assert(possibleResistances.size() == 6);
                    MagicSchool res = grng->randomSample(possibleResistances);

                    std::string spell_school_name = localization->spellSchoolName(res);

                    switch (res) {
                        case MAGIC_SCHOOL_FIRE:
                            playerAffected->sResFireBase += value;
                            break;
                        case MAGIC_SCHOOL_AIR:
                            playerAffected->sResAirBase += value;
                            break;
                        case MAGIC_SCHOOL_WATER:
                            playerAffected->sResWaterBase += value;
                            break;
                        case MAGIC_SCHOOL_EARTH:
                            playerAffected->sResEarthBase += value;
                            break;
                        case MAGIC_SCHOOL_MIND:
                            playerAffected->sResMindBase += value;
                            break;
                        case MAGIC_SCHOOL_BODY:
                            playerAffected->sResBodyBase += value;
                            break;
                        default:
                            assert(false);
                            return;
                    }
                    status = fmt::format("+{} {} {}", value, spell_school_name, localization->str(LSTR_PERMANENT));
                    break;
                }
            }
            engine->_statusBar->setEvent(status);

            spell_fx_renderer->SetPlayerBuffAnim(SPELL_QUEST_COMPLETED, targetCharacter);
            playerAffected->playReaction(SPEECH_QUEST_GOT);
            pAudioPlayer->playUISound(SOUND_chimes);
            if (pParty->uCurrentDayOfMonth == 6 || pParty->uCurrentDayOfMonth == 20) {
                playerAffected->SetCondition(CONDITION_ERADICATED, 0);
                pAudioPlayer->playUISound(SOUND_gong);
            } else if (pParty->uCurrentDayOfMonth == 12 || pParty->uCurrentDayOfMonth == 26) {
                playerAffected->SetCondition(CONDITION_DEAD, 0);
                pAudioPlayer->playUISound(SOUND_gong);
            } else if (pParty->uCurrentDayOfMonth == 4 || pParty->uCurrentDayOfMonth == 25) {
                playerAffected->SetCondition(CONDITION_PETRIFIED, 0);
                pAudioPlayer->playUISound(SOUND_gong);
            }
        } else if (pParty->pPickedItem.itemId == ITEM_RED_APPLE) {
            pParty->GiveFood(1);
            pAudioPlayer->playUISound(INTERFACE_SOUND_EAT);
        } else if (pParty->pPickedItem.itemId == ITEM_QUEST_LUTE) {
            pAudioPlayer->playUISound(SOUND_luteguitar);
            return;
        } else if (pParty->pPickedItem.itemId == ITEM_QUEST_FAERIE_PIPES) {
            pAudioPlayer->playUISound(SOUND_panflute);
            return;
        } else if (pParty->pPickedItem.itemId == ITEM_QUEST_GRYPHONHEARTS_TRUMPET) {
            pAudioPlayer->playUISound(SOUND_trumpet);
            return;
        } else if (pParty->pPickedItem.itemId == horseshoe::itemForTitle(engine->gameTitle())) {
            if (horseshoe::skillPointChoiceEnabled(engine->gameTitle()))
                openHorseshoeSkillPointsPopup(targetCharacter);
            else
                playerAffected->useHorseshoe(2);
            return;
        } else if (pParty->pPickedItem.itemId == ITEM_TEMPLE_IN_A_BOTTLE) {
            TeleportToNWCDungeon();
            return;
        } else {
            engine->_statusBar->setEvent(LSTR_S_CAN_NOT_BE_USED_THAT_WAY, pParty->pPickedItem.GetDisplayName());
            pAudioPlayer->playUISound(SOUND_error);
            return;
        }

        pParty->takeHoldingItem();
        return;
    }
}

void Character::useHorseshoe(int skillPoints) {
    if (pParty->pPickedItem.itemId != horseshoe::itemForTitle(engine->gameTitle()) || skillPoints < 2 || skillPoints > 10)
        return;
    spell_fx_renderer->SetPlayerBuffAnim(SPELL_QUEST_COMPLETED, characterIndex());
    pAudioPlayer->playUISound(INTERFACE_SOUND_QUEST);
    engine->_statusBar->setEvent(fmt::format("+{} {}", skillPoints, localization->str(LSTR_SKILL_POINTS)));
    uSkillPoints += skillPoints;
    pParty->takeHoldingItem();
}

void Character::giveAward(AwardId award) {
    if (!_achievedAwardsBits[award] && !pAwards[award].pText.empty()) {
        PlayAwardSound_Anim();
        playReaction(SPEECH_AWARD_GOT);
    }
    _achievedAwardsBits.set(award);
}

void Character::giveAutonote(int autonote) {
    const bool added = !pParty->hasAutonote(autonote) && !pAutonoteTxt[autonote].pText.empty();
    if (added) {
        if (engine->gameTitle() != GameTitle::MM8 || std::ranges::any_of(pParty->pCharacters, [this](const Character &character) {
            return &character == this;
        }))
            spell_fx_renderer->SetPlayerBuffAnim(BECOME_MAGIC_GUILD_MEMBER, characterIndex());
        playReaction(SPEECH_AWARD_GOT);
        bFlashAutonotesBook = true;
        autonoteBookDisplayType = pAutonoteTxt[autonote].eType;
    }
    pParty->setAutonote(autonote);
    if (added || engine->gameTitle() != GameTitle::MM8)
        PlayAwardSound(); // MM8-Rel.exe 0x449597 sounds only a note it just added.
}

//----- (new function) --------------------------------------------------------
void Character::PlayAwardSound() {
    //int playerIndex = characterIndex();
    //int v25 = Pid(OBJECT_Character, playerIndex + 48);
    //pAudioPlayer->playSound(SOUND_quest, v25);
    pAudioPlayer->playUISound(engine->gameTitle() == GameTitle::MM8 ? mm8::kEventRewardSound : SOUND_quest);
}

//----- (new function) --------------------------------------------------------
void Character::PlayAwardSound_Anim() {
    // Native MM8 events can target retained roster0 while it is inactive and has no occupied portrait.
    if (engine->gameTitle() != GameTitle::MM8 || std::ranges::any_of(pParty->pCharacters, [this](const Character &character) {
            return &character == this;
        })) {
        int playerIndex = characterIndex();
        spell_fx_renderer->SetPlayerBuffAnim(BECOME_MAGIC_GUILD_MEMBER, playerIndex);
    }
    PlayAwardSound();
}

//----- (new function) --------------------------------------------------------
void Character::PlayAwardSound_Anim_Face(SpeechId speech) {
    this->playReaction(speech);
    PlayAwardSound_Anim();
}

//----- (new function) --------------------------------------------------------
void Character::SetSkillReaction() {
    if (engine->gameTitle() != GameTitle::MM8 || std::ranges::any_of(pParty->pCharacters, [this](const Character &character) {
            return &character == this;
        })) {
        int playerIndex = characterIndex();
        spell_fx_renderer->SetPlayerBuffAnim(BECOME_MAGIC_GUILD_MEMBER, playerIndex);
    }
    PlayAwardSound();
}

//----- (new function) --------------------------------------------------------
void Character::PlayAwardSound_Anim97() {
    if (engine->gameTitle() != GameTitle::MM8 || std::ranges::any_of(pParty->pCharacters, [this](const Character &character) {
            return &character == this;
        })) {
        int playerIndex = characterIndex();
        spell_fx_renderer->SetPlayerBuffAnim(SPELL_QUEST_COMPLETED, playerIndex);
    }
    PlayAwardSound();
}

//----- (new function) --------------------------------------------------------
void Character::PlayAwardSound_Anim97_Face(SpeechId speech) {
    this->playReaction(speech);
    PlayAwardSound_Anim97();
}

//----- (new function) --------------------------------------------------------
void Character::AddSkillByEvent(Skill skill, int level, Mastery mastery) {
    int newLevel = std::min(pActiveSkills[skill].level() + level, skills_max_level[skill]);
    Mastery newMastery = std::max(pActiveSkills[skill].mastery(), mastery);

    // TODO(captainurist): adding only a mastery to a skill at level 0 builds mastery without a level, and the
    //                     constructor asserts. No MM6, MM7 or MM8 script adds to a skill, so only mods get here.
    pActiveSkills[skill] = CombinedSkillValue(newLevel, newMastery);
}

//----- (new function) --------------------------------------------------------
void Character::PlayAwardSound_AnimSubtract() {
    if (engine->gameTitle() != GameTitle::MM8 || std::ranges::any_of(pParty->pCharacters, [this](const Character &character) {
            return &character == this;
        })) {
        int playerIndex = characterIndex();
        spell_fx_renderer->SetPlayerBuffAnim(SPELL_STAT_DECREASE, playerIndex);
    }
    PlayAwardSound();
}

//----- (new function) --------------------------------------------------------
void Character::PlayAwardSound_AnimSubtract_Face(SpeechId speech) {
    this->playReaction(speech);
    PlayAwardSound_AnimSubtract();
}

//----- (new function) --------------------------------------------------------
void Character::SubtractSkillByEvent(Skill skill, int level) {
    if (pActiveSkills[skill] == CombinedSkillValue::none())
        return; // Already at zero!

    int newLevel = std::max(1, pActiveSkills[skill].level() - level);
    pActiveSkills[skill] = CombinedSkillValue(newLevel, pActiveSkills[skill].mastery());
    // TODO(pskelton): check - should this be able to forget a skill '0' or min of '1'
    // TODO(pskelton): check - should this modify mastery as well
}

int cycleCharacter(bool backwards) {
    int currentId = pParty->activeCharacterIndex();

    for (int i = 0; i < pParty->pCharacters.size(); i++) {
        currentId += (backwards ? -1 : 1);

        if (currentId < 0) {
            currentId = pParty->pCharacters.size() - 1;
        } else if (currentId >= pParty->pCharacters.size()) {
            currentId = 0;
        }
        if (!pParty->pCharacters[currentId].timeToRecovery) {
            return currentId;
        }
    }

    return pParty->activeCharacterIndex();
}

bool Character::hasUnderwaterSuitEquipped() const {
    InventoryConstEntry armor = inventory.entry(ITEM_SLOT_ARMOUR);
    return armor && armor->itemId == ITEM_QUEST_WETSUIT;
}

//----- (0043EDB9) --------------------------------------------------------
bool isBodyTypeInParty(BodyType bodyType) {
    return std::ranges::contains(pParty->pCharacters, bodyType, &Character::bodyType);
}

//----- (0043ED6F) --------------------------------------------------------
bool IsDwarfPresentInParty(bool a1) {
    for (Character &character : pParty->pCharacters) {
        Race race = character.GetRace();

        if (race == RACE_DWARF && a1)
            return true;
        else if (race != RACE_DWARF && !a1)
            return true;
    }
    return false;
}

//----- (00439FCB) --------------------------------------------------------
void DamageCharacterFromMonster(Pid uObjID, ActorAbility dmgSource, signed int targetchar) {
    // target character? if any

    signed int recvdMagicDmg;     // eax@139
    int healthBeforeRecvdDamage;  // [sp+48h] [bp-Ch]@3

    ObjectType pidtype = uObjID.type();

    /*    OBJECT_None = 0x0,
    OBJECT_Door = 0x1,
    OBJECT_Sprite = 0x2,
    OBJECT_Actor = 0x3,
    OBJECT_Character = 0x4,
    OBJECT_Decoration = 0x5,
    OBJECT_Face = 0x6,*/

    if (pidtype != OBJECT_Sprite) {  // not an item
        // hit by monster
        if (pidtype != OBJECT_Actor) assert(false);

        if (targetchar == -1) assert(false);

        int uActorID = uObjID.id();

        Character *playerPtr = &pParty->pCharacters[targetchar];
        Actor *actorPtr = &pActors[uActorID];
        if (engine->gameTitle() == GameTitle::MM6)
            mm6::requireVerifiedMonsterHit(*actorPtr, dmgSource, pParty->pCharacters.roster());
        healthBeforeRecvdDamage = playerPtr->health;
        if (engine->gameTitle() == GameTitle::MM6 && actorPtr->buffs[static_cast<ActorBuff>(2)].Active() && grng->random(100) < 50)
            return; // MM6.exe 0x431C48 checks Curse before the melee hit roll.
        if (uObjID.type() != OBJECT_Actor || !actorPtr->ActorHitOrMiss(playerPtr))
            return;

        // MM8-Rel.exe 0x438678..0x438685 has no melee evasion branch. Its arrow branch retains Unarmed evasion.
        if (engine->gameTitle() != GameTitle::MM8 && playerPtr->getActualSkillValue(SKILL_UNARMED).mastery() >= MASTERY_GRANDMASTER &&
            grng->random(100) < playerPtr->getActualSkillValue(SKILL_UNARMED).level()) {
            engine->_statusBar->setEvent(LSTR_S_EVADES_DAMAGE, playerPtr->name);
            playerPtr->playReaction(SPEECH_AVOID_DAMAGE);
            return;
        }

        // play hit sound
        InventoryConstEntry armor = playerPtr->inventory.functionalEntry(ITEM_SLOT_ARMOUR);
        SoundId soundToPlay;
        if (!armor || (armor->skill() != SKILL_CHAIN && armor->skill() != SKILL_PLATE)) {
            soundToPlay = vrng->randomSample({SOUND_dull_armor_strike1, SOUND_dull_armor_strike2, SOUND_dull_armor_strike3, SOUND_dull_strike});
        } else {
            soundToPlay = vrng->randomSample({SOUND_metal_armor_strike1, SOUND_metal_armor_strike2, SOUND_metal_armor_strike3, SOUND_metal_vs_metal01h});
        }
        pAudioPlayer->playNonResetableSound(soundToPlay);

        // calc damage
        int dmgToReceive = actorPtr->_43B3E0_CalcDamage(dmgSource);
        if (actorPtr->buffs[ACTOR_BUFF_SHRINK].Active()) {
            int16_t spellPower = actorPtr->buffs[ACTOR_BUFF_SHRINK].power;
            if (spellPower > 0)
                dmgToReceive /= spellPower;
        }

        DamageType damageType = actorPtr->abilityDamageType(dmgSource);

        // calc damage
        dmgToReceive = playerPtr->receiveDamage(dmgToReceive, damageType);

        // pain reflection back on attacker
        if (playerPtr->pCharacterBuffs[CHARACTER_BUFF_PAIN_REFLECTION].Active()) {
            AIState actorState = actorPtr->aiState;
            if (actorState != Dying && actorState != Dead) {
                int reflectedDamage = actorPtr->CalcMagicalDamageToActor(damageType, dmgToReceive);
                actorPtr->hp -= reflectedDamage;
                if (reflectedDamage >= 0) {
                    if (actorPtr->hp >= 1) {
                        Actor::AI_Pain(uActorID, Pid(OBJECT_Character, targetchar), 0);  // todo extract this branch to a function
                                    // once Actor::functions are changed to
                                    // nonstatic actor functions
                        Actor::AggroSurroundingPeasants(uActorID, 1);
                    } else {
                        // actor has died from retaliation
                        Actor::Die(uActorID);
                        Actor::ApplyFineForKillingPeasant(uActorID);
                        Actor::AggroSurroundingPeasants(uActorID, 1);
                        if (actorPtr->monsterInfo.exp)
                            pParty->GivePartyExp(engine->gameTitle() == GameTitle::MM8 ? actorPtr->monsterInfo.exp :
                                pMonsterStats->infos[actorPtr->monsterInfo.id].exp);

                        // kill speech
                        SpeechId speechToPlay = SPEECH_ATTACK_HIT;
                        if (vrng->random(100) < 20) {
                            speechToPlay = actorPtr->monsterInfo.hp >= 100 ? SPEECH_KILL_STRONG_ENEMY : SPEECH_KILL_WEAK_ENEMY;
                        }
                        playerPtr->playReaction(speechToPlay);
                    }
                }
            }
        }

        // special attack trigger
        if (!engine->config->debug.NoDamage.value() && actorPtr->monsterInfo.specialAttackType != SPECIAL_ATTACK_NONE &&
            grng->random(100) < actorPtr->monsterInfo.level * actorPtr->monsterInfo.specialAttackLevel) {
            playerPtr->ReceiveSpecialAttackEffect(actorPtr->monsterInfo.specialAttackType, actorPtr);
        }

        // add recovery after being hit
        if (!pParty->bTurnBasedModeOn) {
            int actEndurance = playerPtr->GetActualEndurance();
            Duration recoveryTime = Duration::fromTicks((20 - playerPtr->GetParameterBonus(actEndurance)) *
                      debug_non_combat_recovery_mul * flt_debugrecmod3);
            playerPtr->SetRecoveryTime(recoveryTime);
        }

        // badly hurt speech
        int yellThreshold = playerPtr->GetMaxHealth() / 4;
        if (yellThreshold > playerPtr->health &&
            yellThreshold <= healthBeforeRecvdDamage &&
            playerPtr->health > 0) {
            playerPtr->playReaction(SPEECH_BADLY_HURT);
        }
        return;
    } else {  // is an item
        int spriteId = uObjID.id();
        SpriteObject *spritefrom = &pSpriteObjects[spriteId];
        if (spritefrom->uSpellID == SPELL_MM8_CANNONBALL)
            mm8::requireCannonPacket(*spritefrom); // Before target selection/RNG or any book/roster interpretation.
        ObjectType uActorType = spritefrom->spell_caster_pid.type();
        int uActorID = spritefrom->spell_caster_pid.id();
        if (engine->gameTitle() == GameTitle::MM7 && uActorType != OBJECT_Actor &&
            !isRegularSpell(spritefrom->uSpellID) &&
            !(uActorType == OBJECT_Character && spritefrom->uSpellID == SPELL_BOW_ARROW))
            return;

        if (uActorType == OBJECT_Sprite) {
            if (engine->gameTitle() == GameTitle::MM6) {
                mm6::damageCharacterFromEventSpell(*spritefrom, targetchar);
                return;
            }

            Character *playerPtr;  // eax@81

            // select char target or pick random
            if (targetchar != -1) {
                playerPtr = &pParty->pCharacters[targetchar];
            } else {
                int id = pParty->getRandomActiveCharacterId(grng);

                if (id != -1) {
                    playerPtr = &pParty->pCharacters[id];
                } else {
                    // Event projectiles can still hit after the last member becomes unable to act.
                    const int fallbackCount = engine->gameTitle() == GameTitle::MM8 ? static_cast<int>(pParty->pCharacters.size()) : 3;
                    if (!fallbackCount)
                        throw std::runtime_error("MM8 event projectile damage requires an occupied party member");
                    playerPtr = &pParty->pCharacters[grng->random(fallbackCount)];
                }
            }

            int damage;
            DamageType damagetype;
            if (uActorType != OBJECT_Character ||spritefrom->uSpellID != SPELL_BOW_ARROW) {
                int playerMaxHp = playerPtr->GetMaxHealth();
                damage = CalcSpellDamage(spritefrom->uSpellID,
                                         spritefrom->spell_level,
                                         spritefrom->spell_skill, playerMaxHp);
                damagetype = spritefrom->uSpellID == SPELL_MM8_CANNONBALL
                    ? mm8::cannonCompatibility(mm8::CannonCompatibilityPolicy::SelectedGog).damageType
                    : pSpellStats->pInfos[spritefrom->uSpellID].damageType;
            } else {
                damage = mm8::resolveWorldCharacterSource(pParty->pCharacters, spritefrom->spell_caster_pid).CalculateRangedDamageTo(MONSTER_INVALID);
                damagetype = DAMAGE_FIRE; // TODO(captainurist): doesn't look like a proper default.
            }
            playerPtr->receiveDamage(damage, damagetype);
            if (uActorType == OBJECT_Character) {
                if (auto slot = mm8::activeSlotForWorldCharacterSource(pParty->pCharacters, spritefrom->spell_caster_pid))
                    pParty->setDelayedReaction(SPEECH_DAMAGED_PARTY, static_cast<int>(*slot));
            }
            return;
        } else if (uActorType == OBJECT_Actor) {  // missile fired by actor
            if (engine->gameTitle() == GameTitle::MM6) {
                mm6::damageCharacterFromMonsterObject(*spritefrom, targetchar);
                return;
            }
            Actor *actorPtr = &pActors[uActorID];
            if (targetchar == -1) targetchar = stru_50C198.which_player_to_attack(actorPtr);
            Character *playerPtr = &pParty->pCharacters[targetchar];
            int dmgToReceive = actorPtr->_43B3E0_CalcDamage(dmgSource);
            SpriteId spriteType = spritefrom->spriteId;

            // TODO(captainurist): should this include other projectile attacks? Vanilla only checks arrows.
            // TODO(captainurist): should we check that the character is actually unarmed? Vanilla doesn't check, apparently.
            if (spriteType == SPRITE_PROJECTILE_ARROW) {  // arrows
                // GM unarmed 1% chance to evade attack per skill point
                if (playerPtr->getActualSkillValue(SKILL_UNARMED).mastery() >= MASTERY_GRANDMASTER &&
                    grng->random(100) < playerPtr->getActualSkillValue(SKILL_UNARMED).level()) {
                    engine->_statusBar->setEvent(LSTR_S_EVADES_DAMAGE, playerPtr->name);
                    playerPtr->playReaction(SPEECH_AVOID_DAMAGE);
                    return;
                }
            }

            if (isMonsterProjectileSprite(spriteType)) {
                if (!actorPtr->ActorHitOrMiss(playerPtr))
                    return;

                if (engine->gameTitle() == GameTitle::MM8) {
                    // MM8-Rel.exe 0x438B7E..0x438BEF applies these independently, truncating at each step. The Shield
                    // spell sets the party buff, which the native check at 0x438B7E never read.
                    const bool partyShield = engine->config->gameplay.FixMM8ShieldSpell.value() && pParty->pPartyBuffs[PARTY_BUFF_SHIELD].Active();
                    if (playerPtr->pCharacterBuffs[CHARACTER_BUFF_SHIELD].Active() || partyShield)
                        dmgToReceive >>= 1;
                    if (playerPtr->wearsEnchantedItem(ITEM_ENCHANTMENT_OF_SHIELDING))
                        dmgToReceive >>= 1;
                    if (playerPtr->wearsEnchantedItem(ITEM_ENCHANTMENT_OF_STORM))
                        dmgToReceive >>= 1;
                    if (playerPtr->pActiveSkills[SKILL_SHIELD].mastery() == MASTERY_GRANDMASTER) {
                        for (ItemSlot hand : {ITEM_SLOT_OFF_HAND, ITEM_SLOT_MAIN_HAND}) {
                            if (InventoryConstEntry shield = playerPtr->inventory.functionalEntry(hand); shield && shield->isShield())
                                dmgToReceive >>= 1;
                        }
                    }
                } else {
                    bool shielded = false;
                    if (playerPtr->pCharacterBuffs[CHARACTER_BUFF_SHIELD].Active())
                        shielded = true;
                    if (pParty->pPartyBuffs[PARTY_BUFF_SHIELD].Active())
                        shielded = true;
                    if (playerPtr->wearsEnchantedItem(ITEM_ENCHANTMENT_OF_SHIELDING))
                        shielded = true;
                    if (playerPtr->wearsEnchantedItem(ITEM_ENCHANTMENT_OF_STORM))
                        shielded = true;
                    if (playerPtr->wearsItem(ITEM_ARTIFACT_GOVERNORS_ARMOR))
                        shielded = true;
                    if (playerPtr->wearsItem(ITEM_RELIC_KELEBRIM))
                        shielded = true;
                    if (playerPtr->wearsItem(ITEM_ARTIFACT_ELFBANE))
                        shielded = true;
                    if (InventoryConstEntry offHandItem = playerPtr->inventory.functionalEntry(ITEM_SLOT_OFF_HAND);
                        offHandItem && offHandItem->isShield() && playerPtr->getActualSkillValue(SKILL_SHIELD).mastery() == MASTERY_GRANDMASTER)
                        shielded = true;
                    if (shielded)
                        dmgToReceive >>= 1;
                }
            }

            // Native438AAE..438C45 has no further Shrink division after the actor's calculator.
            if (engine->gameTitle() != GameTitle::MM8 && actorPtr->buffs[ACTOR_BUFF_SHRINK].Active()) {
                int spellPower = actorPtr->buffs[ACTOR_BUFF_SHRINK].power;
                if (spellPower > 0) dmgToReceive /= spellPower;
            }

            DamageType damageType = actorPtr->abilityDamageType(dmgSource);

            int reflectedDmg = playerPtr->receiveDamage(dmgToReceive, damageType);
            if (playerPtr->pCharacterBuffs[CHARACTER_BUFF_PAIN_REFLECTION].Active()) {
                AIState actorState = actorPtr->aiState;
                if (actorState != Dying && actorState != Dead) {
                    recvdMagicDmg = actorPtr->CalcMagicalDamageToActor(damageType, reflectedDmg);
                    actorPtr->hp -= recvdMagicDmg;

                    if (recvdMagicDmg >= 0) {
                        if (actorPtr->hp >= 1) {
                            Actor::AI_Pain(uActorID, Pid(OBJECT_Character, targetchar), 0);
                            Actor::AggroSurroundingPeasants(uActorID, 1);
                        } else {
                            // actor killed by retaliation
                            Actor::Die(uActorID);
                            Actor::ApplyFineForKillingPeasant(uActorID);
                            Actor::AggroSurroundingPeasants(uActorID, 1);
                            if (actorPtr->monsterInfo.exp)
                                pParty->GivePartyExp(engine->gameTitle() == GameTitle::MM8 ? actorPtr->monsterInfo.exp :
                                    pMonsterStats->infos[actorPtr->monsterInfo.id].exp);

                            SpeechId speechToPlay = SPEECH_ATTACK_HIT;
                            if (vrng->random(100) < 20) {
                                speechToPlay = actorPtr->monsterInfo.hp >= 100 ? SPEECH_KILL_STRONG_ENEMY : SPEECH_KILL_WEAK_ENEMY;
                            }
                            playerPtr->playReaction(speechToPlay);
                        }
                    }
                }
            }

            // special attack trigger
            if (dmgSource == ABILITY_ATTACK1 && !engine->config->debug.NoDamage.value() &&
                actorPtr->monsterInfo.specialAttackType != SPECIAL_ATTACK_NONE &&
                grng->random(100) < actorPtr->monsterInfo.level * actorPtr->monsterInfo.specialAttackLevel) {
                playerPtr->ReceiveSpecialAttackEffect(actorPtr->monsterInfo.specialAttackType, actorPtr);
            }

            // set recovery after hit
            if (!pParty->bTurnBasedModeOn) {
                int actEnd = playerPtr->GetActualEndurance();
                Duration recTime =
                    Duration::fromTicks((20 - playerPtr->GetParameterBonus(actEnd)) *
                          debug_non_combat_recovery_mul * flt_debugrecmod3);
                playerPtr->SetRecoveryTime(recTime);
            }
            return;
        } else {
            // party hits self
            if (engine->gameTitle() == GameTitle::MM6 && mm6::isPlayerDamageSpell(spritefrom->uSpellID)) {
                mm6::damageCharacterFromPartySpell(*spritefrom, targetchar);
                return;
            }
            Character *playerPtr = &pParty->pCharacters[targetchar];
            int damage;
            DamageType damagetype;
            if (uActorType != OBJECT_Character ||
                spritefrom->uSpellID != SPELL_BOW_ARROW) {
                int playerMaxHp = playerPtr->GetMaxHealth();
                damage = CalcSpellDamage(spritefrom->uSpellID,
                                         spritefrom->spell_level,
                                         spritefrom->spell_skill, playerMaxHp);
                damagetype = pSpellStats->pInfos[spritefrom->uSpellID].damageType;
            } else {
                if (engine->gameTitle() == GameTitle::MM6) {
                    damage = 0; // MM6.exe 0x432AD0 rolls no damage for an arrow, so its explosion spares the party.
                } else {
                    damage = mm8::resolveWorldCharacterSource(pParty->pCharacters, spritefrom->spell_caster_pid).CalculateRangedDamageTo(MONSTER_INVALID);
                }
                damagetype = DAMAGE_FIRE; // TODO(captainurist): another weird default.
            }

            playerPtr->receiveDamage(damage, damagetype);
            if (uActorType == OBJECT_Character) {
                if (auto slot = mm8::activeSlotForWorldCharacterSource(pParty->pCharacters, spritefrom->spell_caster_pid))
                    pParty->setDelayedReaction(SPEECH_DAMAGED_PARTY, static_cast<int>(*slot));
            }

            return;
        }
    }
}

void Character::OnInventoryLeftClick() {
    if (current_character_screen_window != WINDOW_CHARACTER_INVENTORY) {
        return;
    }

    Pointi mousePos = mouse->position();
    Pointi mouseOffset = mouse->pickedItemOffset;

    Pointi inventoryPos = mapToInventoryGrid(mousePos + mouseOffset, characterInventoryGridOrigin(engine->gameTitle()), &(pParty->pPickedItem));
    // A swap targets the cell under the pointer. The held icon's grab offset only controls empty-cell placement.
    const Pointi clickedPos = mapToInventoryGrid(mousePos, characterInventoryGridOrigin(engine->gameTitle()));
    const InventoryEntry clickedEntry = inventory.gridRect().contains(clickedPos) ? inventory.entry(clickedPos) : InventoryEntry();
    if (pParty->pPickedItem.itemId != ITEM_NULL && !clickedEntry &&
        !inventory.gridRect().contains(Recti(inventoryPos, pParty->pPickedItem.inventorySize()))) {
        pAudioPlayer->playUISound(SOUND_error);
        return;
    }

    if (clickedEntry || inventory.gridRect().contains(inventoryPos)) {
        if (IsEnchantingInProgress) {
            InventoryEntry enchantedItemPos = clickedEntry;

            if (enchantedItemPos) {
                CastSpellInfo* pSpellInfo;
                pSpellInfo = pGUIWindow_CastTargetedSpell->spellInfo();
                pSpellInfo->flags &= ~ON_CAST_TargetedEnchantment;
                pSpellInfo->targetCharacterIndex = pParty->activeCharacterIndex();
                pSpellInfo->targetInventoryIndex = enchantedItemPos.index();
                ptr_50C9A4_ItemToEnchant = enchantedItemPos.get();
                IsEnchantingInProgress = false;

                engine->_messageQueue->clear();

                mouse->SetCursorImage("MICON1");
                AfterEnchClickEventId = UIMSG_Escape;
                AfterEnchClickEventSecondParam = 0;
                AfterEnchClickEventTimeout = Duration::fromRealtimeSeconds(2);
            }

            return;
        }

        if (ptr_50C9A4_ItemToEnchant)
            return;

        InventoryEntry entry = clickedEntry;
        if (!entry && pParty->pPickedItem.itemId == ITEM_NULL) {
            return; // nothing to do
        }

        // calc offsets of where on the item was clicked
        // first need index of top left corner of the item
        Pointi corner = entry ? entry.geometry().topLeft() : Pointi();
        int itemXOffset = mousePos.x - characterInventoryGridOrigin(engine->gameTitle()).x - (corner.x * 32);
        int itemYOffset = mousePos.y - characterInventoryGridOrigin(engine->gameTitle()).y - (corner.y * 32);

        if (entry) {
            auto tex = assets->getIcon(entry->GetIconName());
            itemXOffset -= itemOffset(tex->width());
            itemYOffset -= itemOffset(tex->height());
        }

        if (pParty->pPickedItem.itemId == ITEM_NULL) {
            // pick up the item
            pParty->setHoldingItem(inventory.take(entry), {-itemXOffset, -itemYOffset});
            return;
        } else {
            if (entry) {
                // take out
                Pointi pos = entry.geometry().topLeft();
                Item tmp = inventory.take(entry);

                // try to add where we clicked
                if (!inventory.tryAdd(pos, pParty->pPickedItem)) {
                    // try to add anywhere
                    if (!inventory.tryAdd(pParty->pPickedItem)) {
                        // failed to add, put back the old item
                        pAudioPlayer->playUISound(SOUND_error);
                        inventory.add(pos, tmp);
                        return;
                    }
                }

                pParty->takeHoldingItem();
                pParty->setHoldingItem(tmp);
            } else {
                // place picked item
                if (inventory.tryAdd(inventoryPos, pParty->pPickedItem)) {
                    pParty->takeHoldingItem();
                } else {
                    pAudioPlayer->playUISound(SOUND_error); // Overlapping items or out of inventory space.
                }
            }
        }
    }
}

bool Character::IsWeak() const {
    return this->conditions.has(CONDITION_WEAK);
}

bool Character::IsDead() const {
    return this->conditions.has(CONDITION_DEAD);
}

bool Character::IsEradicated() const {
    return this->conditions.has(CONDITION_ERADICATED);
}

bool Character::IsZombie() const {
    return this->conditions.has(CONDITION_ZOMBIE);
}

bool Character::IsCursed() const {
    return this->conditions.has(CONDITION_CURSED);
}

bool Character::IsPetrified() const {
    return this->conditions.has(CONDITION_PETRIFIED);
}

bool Character::IsUnconcious() const {
    return this->conditions.has(CONDITION_UNCONSCIOUS);
}

bool Character::IsAsleep() const {
    return this->conditions.has(CONDITION_SLEEP);
}

bool Character::IsParalyzed() const {
    return this->conditions.has(CONDITION_PARALYZED);
}

bool Character::IsDrunk() const {
    return this->conditions.has(CONDITION_DRUNK);
}

void Character::SetCondWeakWithBlockCheck(int blockable) {
    SetCondition(CONDITION_WEAK, blockable);
}

void Character::SetCondInsaneWithBlockCheck(int blockable) {
    SetCondition(CONDITION_INSANE, blockable);
}

void Character::SetCondDeadWithBlockCheck(int blockable) {
    SetCondition(CONDITION_DEAD, blockable);
}

void Character::SetCondUnconsciousWithBlockCheck(int blockable) {
    SetCondition(CONDITION_UNCONSCIOUS, blockable);
}

int Character::characterIndex() {
    return pParty->getCharacterIdInParty(this);
}

//----- (004272F5) --------------------------------------------------------
bool Character::characterHitOrMiss(Actor *pActor, int distancemod, int skillmod) {  // PS - RETURN IF ATTACK WILL HIT
    int naturalArmor = pActor->monsterInfo.ac;  // actor usual armour
    int armorBuff = 0;

    if (engine->gameTitle() != GameTitle::MM6 && pActor->buffs[ACTOR_BUFF_HALVED_ARMOR].Active()) // MM6 keeps Feeblemind in this slot.
        naturalArmor /= 2;

    if (pActor->buffs[ACTOR_BUFF_HOUR_OF_POWER].Active())
        armorBuff = pActor->buffs[engine->gameTitle() == GameTitle::MM7 ? ACTOR_BUFF_HOUR_OF_POWER : ACTOR_BUFF_SHIELD].power;

    if (pActor->buffs[ACTOR_BUFF_STONESKIN].Active() &&
        pActor->buffs[ACTOR_BUFF_STONESKIN].power > armorBuff)
        armorBuff = pActor->buffs[ACTOR_BUFF_STONESKIN].power;

    int effectiveActorArmor = armorBuff + naturalArmor;

    int attBonus;  // character attack bonus
    if (distancemod)
        attBonus = this->GetRangedAttack();  // range
    else
        attBonus = this->GetActualAttack(false);  // melee

    if (engine->gameTitle() == GameTitle::MM7 &&
        pCharacterBuffs[CHARACTER_BUFF_FATE].Active()) {
        attBonus += pCharacterBuffs[CHARACTER_BUFF_FATE].power;
        pCharacterBuffs[CHARACTER_BUFF_FATE].Reset();
    }

    int attPositiveMod =
        skillmod + grng->random(effectiveActorArmor + 2 * attBonus + 30);  // positive effects to hit on attack

    int attNegativeMod;  // negative effects to hit on attack

    if (distancemod == 2) {  // medium range
        attNegativeMod =
            ((effectiveActorArmor + 15) / 2) + effectiveActorArmor + 15;
    } else if (distancemod == 3) {  // far range
        attNegativeMod = 2 * effectiveActorArmor + 30;
    } else {  // close range
        attNegativeMod = effectiveActorArmor + 15;
    }

    return engine->gameTitle() == GameTitle::MM8 ? attPositiveMod >= attNegativeMod : attPositiveMod > attNegativeMod;
}

//----- (0042ECB5) --------------------------------------------------------
void Character::_42ECB5_CharacterAttacksActor() {
    Character *character = &pParty->activeCharacter();
    if (!character->CanAct()) return;

    CastSpellInfoHelpers::cancelSpellCastInProgress();
    // v3 = 0;
    if (pParty->Invisible())
        pParty->pPartyBuffs[PARTY_BUFF_INVISIBILITY].Reset();

    if (engine->gameTitle() == GameTitle::MM8 && mm8::attacksAsDragon(*character)) {
        mm8::queueDragonRangedAttack();
        return;
    }

    // v31 = character->pEquipment[ITEM_SLOT_BOW];
    InventoryEntry bow = character->inventory.entry(ITEM_SLOT_BOW);
    if (bow && bow->IsBroken())
        bow = nullptr;

    ItemId wand_item_id = ITEM_NULL;
    ItemId laser_weapon_item_id = ITEM_NULL;

    InventoryEntry main_hand = character->inventory.entry(ITEM_SLOT_MAIN_HAND);
    if (main_hand) {
        if (!main_hand->IsBroken()) {
            if (main_hand->isWand()) {
                if (main_hand->numCharges <= 0) {
                    if (engine->config->gameplay.DestroyDischargedWands.value()) {
                        character->inventory.take(main_hand);
                    } else if (engine->gameTitle() == GameTitle::MM6 || engine->gameTitle() == GameTitle::MM8) {
                        main_hand->SetBroken(); // The GrayFace patch breaks an empty MM6 or MM8 wand on the next attack.
                    }
                } else {
                    wand_item_id = main_hand->itemId;
                }
            } else if (isAncientWeapon(main_hand->itemId)) {
                laser_weapon_item_id = main_hand->itemId;
            }
        }
    }

    Pid target_pid = engine->PickMouseForTargeting().pid;
    ObjectType target_type = target_pid.type();
    int target_id = target_pid.id();
    if (target_type != OBJECT_Actor || !pActors[target_id].CanBeDamaged()) {
        target_pid = stru_50C198.FindClosestActor(5120, 0, 0);
        target_type = target_pid.type();
        target_id = target_pid.id();
    }

    Actor *actor = nullptr;
    int actor_distance = 0;

    if (target_type == OBJECT_Actor) {
        actor = &pActors[target_id];

        int distance_x = actor->pos.x - pParty->pos.x,
            distance_y = actor->pos.y - pParty->pos.y,
            distance_z = actor->pos.z - pParty->pos.z;
        actor_distance = Vec3i(distance_x, distance_y, distance_z).length() - actor->radius;
        if (actor_distance < 0) actor_distance = 0;
    }

    bool shooting_bow = false, shotting_laser = false, shooting_wand = false,
         melee_attack = false;
    if (laser_weapon_item_id != ITEM_NULL) {
        shotting_laser = true;
        pushSpellOrRangedAttack(SPELL_BLASTER_PROJECTILE, pParty->activeCharacterIndex(), CombinedSkillValue::none(), 0);
    } else if (wand_item_id != ITEM_NULL) {
        shooting_wand = true;

        SpellId wandSpell;
        if (engine->gameTitle() == GameTitle::MM6) {
            wandSpell = mm6::wandSpell(wand_item_id);
        } else if (engine->gameTitle() == GameTitle::MM8) {
            wandSpell = mm8::spellForWand(wand_item_id);
        } else {
            wandSpell = spellForWand(wand_item_id);
        }
        const bool admitted = pushSpellOrRangedAttack(wandSpell, pParty->activeCharacterIndex(), WANDS_SKILL_VALUE, ON_CAST_CastViaWand);
        if (!admitted && (engine->gameTitle() == GameTitle::MM7 || engine->gameTitle() == GameTitle::MM8))
            return;

        // reduce wand charges
        if (!--main_hand->numCharges && engine->config->gameplay.DestroyDischargedWands.value()) {
            character->inventory.take(main_hand);
        }
    } else if (target_type == OBJECT_Actor && actor_distance <= 407.2) {
        melee_attack = true;

        Vec3f a3 = actor->pos - pParty->pos;
        a3.normalize();

        Actor::DamageMonsterFromParty(Pid(OBJECT_Character, pParty->activeCharacterIndex()),
                                      target_id, a3);
        if (character->wearsItem(ITEM_ARTIFACT_SPLITTER))
            _42FA66_do_explosive_impact(actor->pos + Vec3f(0, 0, actor->height / 2), 0, 512, pParty->activeCharacterIndex());
    } else if (bow) {
        shooting_bow = true;
        // TODO(captainurist): target_pid is ignored here - the arrow re-resolves its target in castSpell() with a
        //                     different fallback, so it can fly at a different actor than the one checked above.
        pushSpellOrRangedAttack(SPELL_BOW_ARROW, pParty->activeCharacterIndex(), CombinedSkillValue::none(), 0);
    } else {
        melee_attack = true;
        // actor out of range or no actor; no ranged weapon so melee attacking air
    }

    if (!pParty->bTurnBasedModeOn && melee_attack) {
        // wands, bows & lasers will add recovery while shooting spell effect
        Duration recovery = character->GetAttackRecoveryTime(false);
        character->SetRecoveryTime(debug_non_combat_recovery_mul * flt_debugrecmod3 * recovery);
    }

    Skill skill = SKILL_STAFF;
    if (shooting_wand) {
        return;
    } else if (shooting_bow) {
        skill = SKILL_BOW;
        character->playReaction(SPEECH_SHOOT);
    } else if (shotting_laser) {
        skill = SKILL_BLASTER;
    } else {
        if (character->inventory.functionalEntry(ITEM_SLOT_MAIN_HAND) && main_hand)
            skill = main_hand->skill();
        else if (engine->gameTitle() == GameTitle::MM6)
            skill = SKILL_CLUB; // MM6.exe swings an empty or broken hand with the club's sound (0x42A36A).

        pTurnEngine->ApplyPlayerAction();
    }

    switch (skill) {
        case SKILL_STAFF:
            pAudioPlayer->playUISound(SOUND_swing_with_blunt_weapon01);
            break;
        case SKILL_SWORD:
            pAudioPlayer->playUISound(SOUND_swing_with_sword01);
            break;
        case SKILL_DAGGER:
            pAudioPlayer->playUISound(SOUND_swing_with_sword02);
            break;
        case SKILL_AXE:
            pAudioPlayer->playUISound(SOUND_swing_with_axe01);
            break;
        case SKILL_SPEAR:
            pAudioPlayer->playUISound(SOUND_swing_with_axe03);
            break;
        case SKILL_BOW:
            pAudioPlayer->playUISound(SOUND_shoot_bow01);
            break;
        case SKILL_MACE:
            pAudioPlayer->playUISound(SOUND_swing_with_blunt_weapon03);
            break;
        case SKILL_CLUB:
            if (engine->gameTitle() == GameTitle::MM6 ||
                (engine->gameTitle() == GameTitle::MM8 && engine->config->gameplay.FixMM8ClubSound.value()))
                pAudioPlayer->playUISound(SOUND_swing_with_blunt_weapon03); // MM6 native; MM8 GrayFace maps club to mace for sound.
            break;
        case SKILL_BLASTER:
            pAudioPlayer->playUISound(SOUND_shoot_blaster01);
            break;
        default:
            break;
    }
}

//----- (0042FA66) --------------------------------------------------------
void Character::_42FA66_do_explosive_impact(Vec3f pos, int a4, int16_t a5, int actchar) {
    assert(actchar >= 0 && actchar < std::ssize(pParty->pCharacters));

        // EXPLOSIVE IMPACT OF ARTIFACT SPLITTER

    // a5 is range?

    SpriteObject a1a;
    a1a.spriteId = SPRITE_OBJECT_EXPLODE;
    a1a.containing_item.Reset();
    a1a.uSpellID = SPELL_FIRE_FIREBALL;
    a1a.spell_level = 8;
    a1a.spell_skill = MASTERY_MASTER;
    a1a.uObjectDescID = pObjectTable->ObjectIDByItemID(a1a.spriteId);
    a1a.vPosition = pos;
    a1a.uAttributes = 0;
    a1a.uSectorID = pIndoor->GetSector(pos);
    a1a.timeSinceCreated = 0_ticks;
    a1a.spell_target_pid = Pid();
    a1a.field_60_distance_related_prolly_lod = 0;
    a1a.uFacing = 0;
    a1a.spell_caster_pid = mm8::worldCharacterSource(pParty->pCharacters, actchar);

    int id = a1a.Create(0, 0, 0, 0);
    if (id != -1) {
        pushAoeAttack(Pid(OBJECT_Sprite, id), a5, a1a.vPosition, ABILITY_ATTACK1);
    }
}

CombinedSkillValue Character::getSkillValue(Skill skill) const {
    if (skill >= SKILL_FIRST_MM8 && skill <= SKILL_LAST_MM8)
        return mm8ActiveSkills[skill];
    return pActiveSkills[skill];
}

void Character::setSkillValue(Skill skill, const CombinedSkillValue &value) {
    if (skill >= SKILL_FIRST_MM8 && skill <= SKILL_LAST_MM8) {
        mm8ActiveSkills[skill] = value;
        return;
    }
    pActiveSkills[skill] = value;
}

bool Character::knowsSpell(SpellId spell) const {
    if (spell >= SPELL_FIRST_MM8 && spell <= SPELL_LAST_MM8)
        return mm8KnownSpells[spell];
    return bHaveSpell.at(spell);
}

void Character::setSpellKnown(SpellId spell, bool known) {
    if (spell >= SPELL_FIRST_MM8 && spell <= SPELL_LAST_MM8)
        mm8KnownSpells[spell] = known;
    else
        bHaveSpell.at(spell) = known;
}

void Character::setXP(int xp) {
    if (xp > 4000000000 || xp < 0) {
        xp = 0;
    }
    experience = xp;
}

void Character::tickRegeneration(int tick5, const RegenData &rData) {
    bool stacking = engine->config->gameplay.RegenStacking.value();
    bool keepOverflow = engine->config->gameplay.RegenKeepsOverflow.value();
    auto regen = [keepOverflow](int current, int limit, int amount) {
        int result = std::min(limit, current + amount);
        return keepOverflow ? std::max(current, result) : result;
    };

    if (engine->gameTitle() == GameTitle::MM8) {
        // Native items are boolean sources, while skill and Body spell are independent additions.
        // Retain the fork's optional multiple-item stacking, overflow and elapsed-tick aggregation policies.
        const int hp = rData.hpSkillRegen + rData.hpSpellRegen + (stacking ? rData.hpRegen : rData.hpRegen != 0);
        const int sp = stacking ? rData.spRegen : rData.spRegen != 0;
        const auto periodic = [keepOverflow, tick5](int current, int limit, int perTick) {
            const int clamped = static_cast<int>(std::min<int64_t>(limit, static_cast<int64_t>(current) + static_cast<int64_t>(tick5) * perTick));
            return keepOverflow ? std::max(current, clamped) : clamped;
        };
        if (hp)
            health = periodic(health, GetMaxHealth(), hp);
        if (sp)
            mana = periodic(mana, GetMaxMana(), sp);
        return;
    }

    if (stacking) {
        if (rData.hpSpellRegen || rData.hpRegen)
            health = regen(health, GetMaxHealth(), tick5 * (rData.hpRegen + rData.hpSpellRegen));

        if (rData.spRegen)
            mana = regen(mana, GetMaxMana(), tick5 * rData.spRegen);
    } else {
        if (rData.hpSpellRegen) {
            health = regen(health, GetMaxHealth(), tick5 * rData.hpSpellRegen);
        } else if (rData.hpRegen) {
            health = regen(health, GetMaxHealth(), tick5);
        }

        if (rData.spRegen)
            mana = regen(mana, GetMaxMana(), tick5);
    }
}

SoundId Character::playReaction(SpeechId speech, int a3) {
    if (engine->callObserver)
        engine->callObserver->notify(CALL_PLAY_SPEECH, speech);

    // A dismissed MM8 caster can still own a projectile, including reflected damage. It has no HUD/audio slot.
    if (pParty->pCharacters.gameTitle() == GameTitle::MM8 &&
        std::ranges::none_of(pParty->pCharacters, [this](const Character &member) { return &member == this; }))
        return SOUND_Invalid;

    int speechCount = 0;
    int portraitCount = 0;
    int pickedSoundID = 0;

    if (engine->config->settings.VoiceLevel.value() > 0 && engine->gameTitle() == GameTitle::MM6) {
        pickedSoundID = std::to_underlying(mm6::speechSound(mm6::voiceRules(), speech, uVoiceID, vrng));
        if (pickedSoundID)
            pAudioPlayer->playSound(static_cast<SoundId>(pickedSoundID), SOUND_MODE_PID, Pid(OBJECT_Character, characterIndex()));
    } else if (engine->config->settings.VoiceLevel.value() > 0) {
        for (int i = 0; i < speechVariants[speech].size(); i++) {
            if (speechVariants[speech][i]) {
                speechCount++;
            }
        }
        if (engine->gameTitle() == GameTitle::MM8 && speech == SPEECH_DAMAGED && vrng->random(100) > 10)
            speechCount = 0; // MM8-Rel.exe 0x494A21 voices about one hit in nine. The face still reacts to every hit.
        if (speechCount) {
            // TODO(captainurist): encapsulate the logic here.
            int pickedVariant = speechVariants[speech][vrng->random(speechCount)];
            const int numberOfSubvariants = engine->gameTitle() == GameTitle::MM8 ? mm8::speechTakes(pickedVariant, uVoiceID)
                                                                                   : byte_4ECF08[pickedVariant - 1][uVoiceID];
            if (numberOfSubvariants > 0) {
                pickedSoundID = vrng->random(numberOfSubvariants) + 2 * (pickedVariant + 50 * uVoiceID) + 4998;
                pAudioPlayer->playSound((SoundId)pickedSoundID, SOUND_MODE_PID, Pid(OBJECT_Character, characterIndex()));
            }
        }
    }

    const std::array<PortraitId, 5> portraits = engine->gameTitle() == GameTitle::MM6 ? mm6::speechPortraits(mm6::voiceRules(), speech) : portraitVariants[speech];
    for (PortraitId candidate : portraits)
        if (candidate != PORTRAIT_INVALID)
            portraitCount++;
    if (portraitCount) {
        PortraitId portrait = portraits[vrng->random(portraitCount)];
        Duration expressionDuration;
        if (portrait == PORTRAIT_TALK && pickedSoundID) {
            if (pickedSoundID >= 0) {
                expressionDuration = Duration::fromRealtimeMilliseconds(1000 * pAudioPlayer->getSoundLength(static_cast<SoundId>(pickedSoundID))); // Was (sLastTrackLengthMS << 7) / 1000;
            }
        }
        playEmotion(portrait, expressionDuration);
    }
    return static_cast<SoundId>(pickedSoundID);
}

void Character::playEmotion(PortraitId newPortrait, Duration duration) {
    // 38 - sparkles 1 character?

    if (portrait == PORTRAIT_DEAD ||
        portrait == PORTRAIT_ERADICATED) {
        return;  // no react
    } else if (portrait == PORTRAIT_PETRIFIED && newPortrait != PORTRAIT_WAKE_UP) {
        return;  // no react
    } else {
        if (!(portrait == PORTRAIT_SLEEP && newPortrait == PORTRAIT_WAKE_UP)) {
            if (portrait >= PORTRAIT_CURSED && portrait <= PORTRAIT_UNCONSCIOUS && portrait != PORTRAIT_POISONED &&
                !(newPortrait == PORTRAIT_DMGRECVD_MINOR ||
                  newPortrait == PORTRAIT_DMGRECVD_MODERATE ||
                  newPortrait == PORTRAIT_DMGRECVD_MAJOR)) {
                return;  // no react
            }
        }
    }

    this->portraitTimePassed = 0_ticks;

    if (!duration) {
        this->portraitTimeLength = pPortraitFrameTable->animationDuration(newPortrait);
        assert(this->portraitTimeLength); // GetDurationByExpression should have found the expression.
    } else {
        this->portraitTimeLength = duration;
    }

    if (newPortrait == PORTRAIT_TALK)
        talkAnimation.init();

    portrait = newPortrait;
}

bool Character::isClass(Class class_type, bool check_honorary) const {
    if (classType == class_type) {
        return true;
    }

    if (!check_honorary) {
        return false;
    }

    switch (class_type) {
    case CLASS_PRIEST_OF_SUN:
        return _achievedAwardsBits[AWARD_PROMOTION_PRIEST_OF_LIGHT_HONORARY];
    case CLASS_PRIEST_OF_MOON:
        return _achievedAwardsBits[AWARD_PROMOTION_PRIEST_OF_DARK_HONORARY];
    case CLASS_ARCHAMGE:
        return _achievedAwardsBits[AWARD_PROMOTION_ARCHMAGE_HONORARY];
    case CLASS_LICH:
        return _achievedAwardsBits[AWARD_PROMOTION_LICH_HONORARY];
    default:
        assert(false); // TODO(captainurist): just implement properly?
        return false;
    }
}

//----- (00490EEE) --------------------------------------------------------
MerchantPhrase Character::SelectPhrasesTransaction(Item *pItem, HouseType building_type, HouseId houseId, ShopScreen ShopMenuType) {
    // TODO(_): probably move this somewhere else, not really Character:: stuff
    ItemId idemId;   // edx@1
    ItemType equipType;  // esi@1
    float multiplier;      // ST04_4@26
    int price;             // edi@26
    int merchantLevel;     // [sp+10h] [bp-8h]@1
    int itemValue;

    merchantLevel = getActualSkillValue(SKILL_MERCHANT).level();
    idemId = pItem->itemId;
    equipType = pItem->type();
    itemValue = pItem->GetValue();

    if (engine->gameTitle() == GameTitle::MM8) {
        const mm8::ShopItemView item{std::to_underlying(idemId), equipType, pItemTable->items[idemId].skill,
            pItemTable->items[idemId].baseValue, pItem->IsStolen()};
        const auto refusal = mm8::shopItemRefusal(item, building_type, engine->config->gameplay.FixMM8ArtifactShopServices.value(),
            ShopMenuType == SHOP_SCREEN_SELL);
        if (refusal)
            return *refusal;
    } else {
        switch (building_type) {
            case HOUSE_TYPE_WEAPON_SHOP:
                if (idemId >= ITEM_ARTIFACT_HERMES_SANDALS)
                    return MERCHANT_PHRASE_INVALID_ACTION;
                if (!isWeapon(equipType))
                    return MERCHANT_PHRASE_INCOMPATIBLE_ITEM;
                break;
            case HOUSE_TYPE_ARMOR_SHOP:
                if (idemId >= ITEM_ARTIFACT_HERMES_SANDALS)
                    return MERCHANT_PHRASE_INVALID_ACTION;
                if (!isArmor(equipType))
                    return MERCHANT_PHRASE_INCOMPATIBLE_ITEM;
                break;
            case HOUSE_TYPE_MAGIC_SHOP:
                if (idemId >= ITEM_ARTIFACT_HERMES_SANDALS)
                    return MERCHANT_PHRASE_INVALID_ACTION;
                if (pItem->skill() != SKILL_MISC)
                    return MERCHANT_PHRASE_INCOMPATIBLE_ITEM;
                break;
            case HOUSE_TYPE_ALCHEMY_SHOP:
                if (idemId >= ITEM_ARTIFACT_HERMES_SANDALS && !isRecipe(idemId))
                    return MERCHANT_PHRASE_INVALID_ACTION;
                if (equipType != ITEM_TYPE_REAGENT && equipType != ITEM_TYPE_POTION && equipType != ITEM_TYPE_MESSAGE_SCROLL)
                    return MERCHANT_PHRASE_INCOMPATIBLE_ITEM;
                break;
            default:
                assert(false);
                break;
        }
        if (pItem->IsStolen())
            return MERCAHNT_PHRASE_STOLEN_ITEM;
    }

    multiplier = houseTable[houseId].fPriceMultiplier;
    switch (ShopMenuType) {
        case SHOP_SCREEN_BUY:
            price = PriceCalculator::itemBuyingPriceForPlayer(this, itemValue, multiplier);
            break;
        case SHOP_SCREEN_SELL:
            // if (pItem->IsBroken())
            // price = 1;
            // else
            price = PriceCalculator::itemSellingPriceForPlayer(this, *pItem, multiplier);
            break;
        case SHOP_SCREEN_IDENTIFY:
            price = PriceCalculator::itemIdentificationPriceForPlayer(this, multiplier);
            break;
        case SHOP_SCREEN_REPAIR:
            price = PriceCalculator::itemRepairPriceForPlayer(this, itemValue, multiplier);
            break;
        default:
            assert(false);
            break;
    }
    if (merchantLevel) {
        if (price == itemValue) {
            return MERCHANT_PHRASE_PRICE_HAGGLE_TO_ACTUAL_PRICE;
        } else {
            return MERCHANT_PHRASE_PRICE_HAGGLE;
        }
    } else {
        return MERCHANT_PHRASE_PRICE;
    }
}

//----- (0048C6AF) --------------------------------------------------------
Character::Character() {
    Zero();
}

void Character::Zero() {
    name = std::string();
    mm8Biography.clear();
    mm8RosterReceiptBit = 0;
    mm8ClassForm.reset();
    mm8Appearance.reset();
    mm8PreviousAppearance.reset();
    mm8RecruitAppearance.reset();
    uSex = SEX_MALE;
    classType = CLASS_KNIGHT;
    uCurrentFace = uPrevFace = 0;
    uVoiceID = uPrevVoiceID = 0;
    uSkillPoints = 0;
    // Stats
    _stats.fill(0);
    _statBonuses.fill(0);
    // HP MP AC
    health = uFullHealthBonus = _health_related = 0;
    mana = uFullManaBonus = _mana_related = 0;
    sACModifier = 0;

    conditions.resetAll();

    uBirthYear = sAgeModifier = 0;
    uLevel = sLevelModifier = 0;
    experience = 0;

    _some_attack_bonus = 0;
    _melee_dmg_bonus = 0;
    _ranged_atk_bonus = 0;
    _ranged_dmg_bonus = 0;
    timeToRecovery = 0_ticks;
    // Resistances
    sResFireBase = sResFireBonus = 0;
    sResAirBase = sResAirBonus = 0;
    sResWaterBase = sResWaterBonus = 0;
    sResEarthBase = sResEarthBonus = 0;
    sResPhysicalBase = sResPhysicalBonus = 0;
    sResMagicBase = sResMagicBonus = 0;
    sResSpiritBase = sResSpiritBonus = 0;
    sResMindBase = sResMindBonus = 0;
    sResBodyBase = sResBodyBonus = 0;
    sResLightBase = sResLightBonus = 0;
    sResDarkBase = sResDarkBonus = 0;
    // Skills
    pActiveSkills.fill(CombinedSkillValue());
    mm8ActiveSkills.fill(CombinedSkillValue());
    architectAlchemyTraining = false;
    pActiveSkills[SKILL_CLUB] = CombinedSkillValue::novice(); // Hidden skills, always known.
    pActiveSkills[SKILL_MISC] = CombinedSkillValue::novice();
    // Inventory
    inventory = CharacterInventory();
    // Buffs
    for (auto& buf : pCharacterBuffs) {
        buf.Reset();
    }
    for (SpellBuff &buff : mm8CharacterBuffs)
        buff.Reset();
    // Spells
    bHaveSpell.fill(false);
    mm8KnownSpells.fill(false);
    lastOpenedSpellbookPage = MAGIC_SCHOOL_FIRE;
    mm8SpellbookPage = 0;
    uQuickSpell = SPELL_NONE;
    uNumDivineInterventionCastsThisDay = 0;
    uNumArmageddonCasts = 0;
    uNumFireSpikeCasts = 0; // TODO(pskelton): firespike meant to remain permanantly??
    std::ranges::fill(vBeacons, std::nullopt);
    mm8BeaconBacking = {};
    // Character bits
    _characterEventBits.reset();
    _achievedAwardsBits.reset();
    // Expression
    portrait = PORTRAIT_INVALID;
    portraitTimePassed = 0_ticks;
    portraitTimeLength = 0_ticks;
    portraitImageIndex = 0;
    talkAnimation = TalkAnimation();
    // Black potions
    _pureStatPotionUsed.fill(false);
}

bool Character::matchesAttackPreference(MonsterAttackPreference preference) const {
    if (engine->gameTitle() == GameTitle::MM8) {
        // MM8.exe 0x425AC2: the low eight bits each name a class with its promotion, in class order.
        const unsigned bits = std::to_underlying(preference);
        if (bits == 0x100 || bits == 0x200) {
            // Native victim selection 0x425BF4 calls GetSex(false): current face, not cached sex or voice.
            const Sex sex = uCurrentFace < mm8::kClassFaceCount ? mm8::portraitRules().sexes[uCurrentFace] : SEX_MALE;
            return sex == (bits == 0x100 ? SEX_MALE : SEX_FEMALE);
        }
        if (classType < CLASS_FIRST_MM8 || classType > CLASS_LAST_MM8)
            return false;
        const int classIndex = std::to_underlying(classType) - std::to_underlying(CLASS_FIRST_MM8);
        return bits == 1u << (classIndex / 2);
    }
    if (engine->gameTitle() == GameTitle::MM6) {
        switch (preference) {
            case ATTACK_PREFERENCE_KNIGHT:
            case ATTACK_PREFERENCE_CLERIC:
            case ATTACK_PREFERENCE_SORCERER:
            case ATTACK_PREFERENCE_PALADIN:
            case ATTACK_PREFERENCE_ARCHER:
            case ATTACK_PREFERENCE_DRUID:
            case ATTACK_PREFERENCE_RANGER:
            case ATTACK_PREFERENCE_THIEF:
            case ATTACK_PREFERENCE_MONK:
                return mm6::matchesClassAttackPreference(std::to_underlying(classType), preference,
                    engine->config->gameplay.AttackPreferencesIncludePromotions.value());
            default:
                break;
        }
    }
    const Class targetingClass = minotaur::clericClass(GameTitle::MM7, classType);
    Class baseClass = engine->config->gameplay.AttackPreferencesIncludePromotions.value() ? getTier1Class(targetingClass) : targetingClass;
    switch (preference) {
    case ATTACK_PREFERENCE_KNIGHT:      return baseClass == CLASS_KNIGHT;
    case ATTACK_PREFERENCE_PALADIN:     return baseClass == CLASS_PALADIN;
    case ATTACK_PREFERENCE_ARCHER:      return baseClass == CLASS_ARCHER;
    case ATTACK_PREFERENCE_DRUID:       return baseClass == CLASS_DRUID;
    case ATTACK_PREFERENCE_CLERIC:      return baseClass == CLASS_CLERIC;
    case ATTACK_PREFERENCE_SORCERER:    return baseClass == CLASS_SORCERER;
    case ATTACK_PREFERENCE_RANGER:      return baseClass == CLASS_RANGER;
    case ATTACK_PREFERENCE_THIEF:       return baseClass == CLASS_THIEF;
    case ATTACK_PREFERENCE_MONK:        return baseClass == CLASS_MONK;
    case ATTACK_PREFERENCE_MALE:        return uSex == SEX_MALE;
    case ATTACK_PREFERENCE_FEMALE:      return uSex == SEX_FEMALE;
    case ATTACK_PREFERENCE_HUMAN:       return GetRace() == RACE_HUMAN;
    case ATTACK_PREFERENCE_ELF:         return GetRace() == RACE_ELF;
    case ATTACK_PREFERENCE_DWARF:       return GetRace() == RACE_DWARF;
    case ATTACK_PREFERENCE_GOBLIN:      return GetRace() == RACE_GOBLIN;
    default:
        assert(false);
        return false;
    }
}

void Character::cleanupBeacons() {
    if (engine && engine->gameTitle() == GameTitle::MM8) {
        cleanupMM8Beacons(pParty->GetPlayingTime());
        return;
    }
    for (int i = 0; i < 5; i++) {
        if (!vBeacons[i] || vBeacons[i]->uBeaconTime >= pParty->GetPlayingTime())
            continue;
        vBeacons[i].reset();
    }
}

void Character::cleanupMM8Beacons(Time now) {
    for (size_t i = 0; i < vBeacons.size(); ++i) {
        int64_t expiry;
        if (vBeacons[i]) {
            expiry = vBeacons[i]->uBeaconTime.ticks();
        } else {
            uint64_t bits = 0;
            for (size_t byte = 0; byte < 8; ++byte)
                bits |= std::to_integer<uint64_t>(mm8BeaconBacking[i][byte]) << (8 * byte);
            expiry = std::bit_cast<int64_t>(bits);
        }
        if (expiry < now.ticks()) {
            vBeacons[i].reset();
            mm8BeaconBacking[i].fill(std::byte{});
        }
    }
}

void Character::replaceMM8Beacon(int index, LloydBeacon beacon) {
    if (index < 0 || static_cast<size_t>(index) >= vBeacons.size())
        throw Exception("MM8 beacon slot is outside its five owned records");
    beacon.unknown = vBeacons[index] ? vBeacons[index]->unknown :
        static_cast<uint16_t>(std::to_integer<unsigned int>(mm8BeaconBacking[index][24]) |
                              (std::to_integer<unsigned int>(mm8BeaconBacking[index][25]) << 8));
    vBeacons[index] = std::move(beacon);
}

bool Character::setBeacon(int index, Duration duration) {
    if (index < 0 || static_cast<size_t>(index) >= vBeacons.size())
        return false;
    if (engine->_currentLoadedMapId == MAP_INVALID) {
        return false;
    }

    LloydBeacon beacon;

    beacon.image = GraphicsImage::Create(render->MakeViewportScreenshot(92, 68));
    beacon.uBeaconTime = pParty->GetPlayingTime() + duration;
    beacon._partyPos = pParty->pos;
    beacon._partyViewYaw = pParty->_viewYaw;
    beacon._partyViewPitch = pParty->_viewPitch;
    beacon.mapId = engine->_currentLoadedMapId;

    if (engine->gameTitle() == GameTitle::MM8)
        replaceMM8Beacon(index, std::move(beacon));
    else
        vBeacons[index] = std::move(beacon);

    return true;
}
