#include "MM8SkillScreen.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <initializer_list>
#include <span>
#include <utility>

#include "Engine/Engine.h"
#include "Engine/MM8/MM8Executable.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/mm7_data.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UICharacter.h"

#include "Utility/Exception.h"

MM8SkillScreenRules decodeMM8SkillScreenRules(const mm8::Executable &exe) {
    MM8SkillScreenRules result;
    // Native draw loops 0x4193DF..0x41A147 and matching button loops 0x41A4BA..0x41A637.
    constexpr std::array<uint32_t, 4> addresses = {0x4F590C, 0x4F5960, 0x4F58F8, 0x4F5930};
    constexpr std::array<int, 4> counts = {9, 12, 5, 12};
    std::array<bool, 39> seen = {};
    for (size_t group = 0; group < addresses.size(); ++group) {
        for (int row = 0; row < counts[group]; ++row) {
            const uint32_t native = exe.u32(addresses[group] + row * 4);
            if (native >= seen.size() || seen[native])
                throw Exception("MM8 skill screen has an invalid or repeated native skill");
            seen[native] = true;
            result.groups[group].push_back(*mm8::engineSkill(native));
        }
    }
    for (size_t native = 0; native < seen.size(); ++native)
        if (seen[native] != (native != 36))
            throw Exception("MM8 skill screen must cover the native38 visible skills");
    // Native 0x432D95..0x432DC8 pays the next raw rank, stops at60, and increments without changing mastery.
    if (exe.u8(0x432DAF) != mm8::kSkillLevelCap)
        throw Exception("MM8 skill purchase cap disagrees with the selected native skill rules");
    result.purchaseRankLimit = mm8::kSkillLevelCap;
    return result;
}

const MM8SkillScreenRules &mm8SkillScreenRules() {
    static const MM8SkillScreenRules result = decodeMM8SkillScreenRules(mm8::executable());
    return result;
}

std::span<const Skill> characterSkillGroup(GameTitle title, CharacterSkillGroup group) {
    if (title == GameTitle::MM8)
        return mm8SkillScreenRules().groups.at(std::to_underlying(group));
    std::initializer_list<Skill> legacy;
    switch (group) {
    case CharacterSkillGroup::Weapons: legacy = allWeaponSkills(); break;
    case CharacterSkillGroup::Magic: legacy = allMagicSkills(); break;
    case CharacterSkillGroup::Armor: legacy = allArmorSkills(); break;
    case CharacterSkillGroup::Misc: legacy = allMiscSkills(); break;
    }
    return {legacy.begin(), legacy.size()}; // The legacy helpers return lists with static backing storage.
}

int mm8SkillPurchaseLimit(Skill skill) {
    for (const auto &group : mm8SkillScreenRules().groups)
        if (std::ranges::find(group, skill) != group.end())
            return mm8SkillScreenRules().purchaseRankLimit;
    return 0;
}

bool isCurrentMM8SkillScreenRow(unsigned int parameter) {
    if (!engine || engine->gameTitle() != GameTitle::MM8 || !pParty || !pParty->hasActiveCharacter() ||
        parameter > static_cast<unsigned int>(std::to_underlying(SKILL_LAST_MM8)) || current_screen_type != SCREEN_CHARACTERS ||
        current_character_screen_window != WINDOW_CHARACTER_SKILLS ||
        !dynamic_cast<GUIWindow_CharacterRecord *>(pGUIWindow_CurrentMenu.get()) ||
        dword_507CC0_activ_ch != static_cast<GUIWindow_CharacterRecord *>(pGUIWindow_CurrentMenu.get())->displayedCharacterId())
        return false;
    const Skill skill = static_cast<Skill>(parameter);
    if (!mm8SkillPurchaseLimit(skill))
        return false;
    return std::ranges::any_of(pGUIWindow_CurrentMenu->vButtons, [parameter](const GUIButton *button) {
        return button->uButtonType == BUTTON_TYPE_SKILLS && button->msg == UIMSG_SkillUp &&
            button->msg_param == parameter && (button->uData & 0x8000) != 0;
    });
}
