#include "MinotaurCleric.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/mm7_data.h"

#include "Library/Pe/PeImage.h"

#include "Utility/Memory/Blob.h"

namespace minotaur {

bool enabled(GameTitle title) {
    if (title != GameTitle::MM6 && title != GameTitle::MM7)
        return false;
    const char *flag = std::getenv(title == GameTitle::MM6 ? "ENROTH_MM6_MINOTAUR_CLERIC" : "ENROTH_MM7_MINOTAUR_CLERIC");
    return flag && std::string_view(flag) == "1";
}

const CreationAttribute &creationAttribute(Attribute stat) {
    // Owner-defined MM7 racial profile, independent of class. Minimum is base - 2, as in native MM7.
    static constexpr std::array<CreationAttribute, 7> attributes = {{{13, 31, 1, 2}, {7, 15, 2, 1},
        {11, 25, 1, 1}, {17, 30, 1, 2}, {9, 25, 1, 1}, {7, 15, 2, 1}, {9, 20, 1, 1}}};
    return attributes.at(static_cast<int>(stat));
}

const MartialRules &martialRules() {
    // This is a reference to the canonical installation, never a copied game-data tree.
    static const MartialRules rules = [] {
        const char *root = std::getenv("ENROTH_MINOTAUR_MM8_DATA");
        if (!root || !*root)
            throw std::runtime_error("Choose the MM8 installation in Atlas to enable Minotaur Cleric.");
        const PeImage exe(Blob::fromFile((std::filesystem::path(root) / "MM8-Rel.exe").string()));
        if (exe.timestamp() != 0x38A317B0 || exe.imageSize() != 0xC1D000)
            throw std::runtime_error("Minotaur Cleric needs the GOG 1.0 MM8-Rel.exe rule tables.");
        MartialRules result;
        for (int tier = 0; tier < 2; ++tier) {
            const int nativeClass = 8 + tier;
            result.hpBase[tier] = exe.u8(0x4FF9EC + nativeClass);
            result.hpGrowth[tier] = exe.u8(0x4FFA0C + nativeClass);
            for (int skill = 0; skill < 39; ++skill) {
                const int value = exe.u8(0x4FFD24 + nativeClass * 39 + skill);
                if (value > 4)
                    throw std::runtime_error("Invalid MM8 Minotaur mastery table.");
                result.caps[tier][skill] = static_cast<Mastery>(value);
            }
        }
        for (int stat = 0; stat < 7; ++stat) {
            const int address = 0x4FFA2C + (8 * 7 + stat) * 4;
            result.attributes[stat] = {exe.i8(address), exe.i8(address + 1), exe.i8(address + 2), exe.i8(address + 3)};
            const auto &value = result.attributes[stat];
            if (value.base < 2 || value.maximum < value.base || value.cost < 1 || value.gain < 1)
                throw std::runtime_error("Invalid MM8 Minotaur creation table.");
        }
        return result;
    }();
    return rules;
}

bool ready(GameTitle title) {
    if (!enabled(title))
        return false;
    try {
        if (title == GameTitle::MM7)
            martialRules();
        return true;
    } catch (const std::exception &) {
        return false;
    }
}

Class clericClass(GameTitle title, Class cls) {
    if (title == GameTitle::MM6 && isMM6Class(cls))
        return static_cast<Class>(static_cast<int>(cls) - 15);
    if (title == GameTitle::MM7 && isMM7Class(cls))
        return static_cast<Class>(static_cast<int>(CLASS_CLERIC) + static_cast<int>(cls) - 56);
    return cls;
}

Class promotionClass(GameTitle title, Class current, Class cleric) {
    if (title == GameTitle::MM6 && isMM6Class(current) && cleric >= static_cast<Class>(3) && cleric <= static_cast<Class>(5))
        return static_cast<Class>(static_cast<int>(cleric) + 15);
    if (title == GameTitle::MM7 && isMM7Class(current) && cleric >= CLASS_CLERIC && cleric <= CLASS_PRIEST_OF_MOON)
        return static_cast<Class>(static_cast<int>(cleric) - static_cast<int>(CLASS_CLERIC) + 56);
    return cleric;
}

const std::string &className(Class cls) {
    static const std::array<std::string, 4> names = {"Minotaur Cleric", "Minotaur Priest", "Minotaur Lord", "Dark Minotaur Lord"};
    return names.at(static_cast<int>(cls) - 56);
}

const std::string &classDescription(Class) {
    static const std::string description = "Minotaur Clerics combine MM8 Minotaur martial training with Cleric magic. "
        "They follow the Cleric promotion quests, mastering Self magic and Light or Dark on their chosen final path.";
    return description;
}

// MM8 inserts racial abilities after Dark, and Regeneration after Perception. MM7 lacks those abilities.
static int nativeSkill(Skill skill) {
    if (skill <= SKILL_DARK)
        return static_cast<int>(skill);
    switch (skill) {
    case SKILL_ITEM_ID: return 24;
    case SKILL_MERCHANT: return 25;
    case SKILL_REPAIR: return 26;
    case SKILL_BODYBUILDING: return 27;
    case SKILL_MEDITATION: return 28;
    case SKILL_PERCEPTION: return 29;
    case SKILL_TRAP_DISARM: return 31;
    case SKILL_DODGE: return 32;
    case SKILL_UNARMED: return 33;
    case SKILL_MONSTER_ID: return 34;
    case SKILL_ARMSMASTER: return 35;
    case SKILL_STEALING: return 36;
    case SKILL_ALCHEMY: return 37;
    case SKILL_LEARNING: return 38;
    default: return -1;
    }
}

Mastery masteryCap(Class cls, Skill skill) {
    if (!isMM7Class(cls))
        return skillMaxMasteryPerClass[cls][skill];
    if (skill == SKILL_MERCHANT || skill == SKILL_REPAIR)
        return MASTERY_MASTER;
    const int tier = static_cast<int>(cls) - 56;
    if (tier >= 2 && skill == SKILL_ARMSMASTER)
        return MASTERY_GRANDMASTER;
    if (tier >= 2 && skill == SKILL_LEARNING)
        return MASTERY_MASTER;
    // MM8 has two tiers. The first MM7 promotion retains base martial caps until Lord, while magic follows all
    // three native Cleric tiers and the selected Light/Dark final branch.
    if (skill >= SKILL_FIRE && skill <= SKILL_DARK || skill == SKILL_MEDITATION || skill == SKILL_BLASTER)
        return skillMaxMasteryPerClass[clericClass(GameTitle::MM7, cls)][skill];
    // MM8 has no Blasters. Their MM7 progression comes from the matching native Cleric tier above.
    const int native = nativeSkill(skill);
    return native < 0 ? MASTERY_NONE : martialRules().caps[tier >= 2][native];
}

SkillAffinity startingAffinity(Class cls, Skill skill) {
    if (!isMM7Class(cls))
        return pSkillAvailabilityPerClass[static_cast<int>(cls) / 4][skill];
    if (skill == SKILL_AXE || skill == SKILL_BODY)
        return SKILL_AFFINITY_PRIMARY;
    // Nine ordinary, trainable choices keep the native four-skill creation contract.
    switch (skill) {
    case SKILL_BOW: case SKILL_MACE: case SKILL_LEATHER: case SKILL_CHAIN: case SKILL_SPIRIT:
    case SKILL_MIND: case SKILL_BODYBUILDING: case SKILL_MEDITATION: case SKILL_LEARNING:
        return masteryCap(cls, skill) != MASTERY_NONE ? SKILL_AFFINITY_AVAILABLE : SKILL_AFFINITY_DENIED;
    default: return SKILL_AFFINITY_DENIED;
    }
}

int healthBase(Class cls) {
    return martialRules().hpBase[static_cast<int>(cls) >= 58];
}

int healthGrowth(Class cls) {
    return martialRules().hpGrowth[static_cast<int>(cls) >= 58];
}

} // namespace minotaur
