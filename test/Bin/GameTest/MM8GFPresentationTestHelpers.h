#pragma once

#include <utility>

#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "MM8FortuneTestHelpers.h"
#include "Engine/EngineCallObserver.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8CharacterClass.h"
#include "Engine/MM8/MM8StatCondition.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Tables/ItemTable.h"
#include "GUI/UI/UICharacter.h"
#include "GUI/UI/ItemGrid.h"
#include "Utility/Math/TrigLut.h"

namespace gf_mm8_test {
inline void create(EngineController &game, Class cls = CLASS_MM8_KNIGHT) {
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game, cls));
    engine->config->gameplay.MM8MonsterLootRerollInGame.setValue(false);
    engine->config->gameplay.MM8OtherLootRerollInGame.setValue(false);
    for (Actor &actor : pActors)
        actor.aiState = Removed; // Explicit isolated component scene, not natural encounter acquisition.
}
inline void wait(EngineController &game) {
    game.goToGame();
    for (int frame = 0; frame < 1200 && pParty->pCharacters[0].timeToRecovery > 0_ticks; ++frame)
        game.tick();
    ASSERT_EQ(pParty->pCharacters[0].timeToRecovery, 0_ticks);
}
inline int dummy(EngineController &game, int distance) {
    const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    const int actor = game.spawnMonster(pParty->pos + ahead * distance, static_cast<MonsterId>(4), SPAWN_DUMMY)->id;
    pActors[actor].hp = 10000;
    pActors[actor].monsterInfo.hp = 10000;
    pActors[actor].monsterInfo.ac = 0;
    game.tick();
    return actor;
}
inline int weapon(ItemEnchantment enchantment) {
    MM8ItemRecord record;
    record.setRawDword(MM8ItemDword::NUMBER, 1); // Explicit native longsword source, not acquisition.
    record.setRawDword(MM8ItemDword::SPECIAL_ENCHANTMENT, std::to_underlying(enchantment));
    record.setRawDword(MM8ItemDword::FLAGS, 0x80000001);
    record.setRawByte(MM8ItemByte::PADDING, 0xE1);
    record.setRawByte(MM8ItemByte::OWNER, 13);
    Item item;
    applyMM8WorldItem(record, mm8::liveInventoryContext(), &item);
    const auto result = pParty->pCharacters[0].inventory.tryAdd(item);
    if (!result)
        throw Exception("Composite-enchantment native source fixture has no room");
    return result.index();
}
inline void equip(EngineController &game, int index) {
    auto &hero = pParty->pCharacters[0];
    game.goToInventory(0);
    const auto entry = hero.inventory.entry(index);
    ASSERT_TRUE(entry);
    const Pointi cell = characterInventoryGridOrigin(GameTitle::MM8) + entry.geometry().topLeft() * 32 + Pointi(16, 16);
    game.pressAndReleaseButton(BUTTON_LEFT, cell);
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, static_cast<ItemId>(1));
    game.pressAndReleaseButton(BUTTON_LEFT, {540, 180});
    game.tick();
    if (pParty->pPickedItem.itemId != ITEM_NULL) {
        game.pressAndReleaseButton(BUTTON_LEFT, cell);
        game.tick();
    }
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    ASSERT_EQ(hero.inventory.entry(index).slot(), ITEM_SLOT_MAIN_HAND);
    game.goToGame();
}
inline void stats(EngineController &game) {
    auto &hero = pParty->pCharacters[0];
    hero._stats[ATTRIBUTE_MIGHT] = 100;
    hero._statBonuses[ATTRIBUTE_MIGHT] = 0;
    hero.sAgeModifier = 0;
    ASSERT_LT(hero.GetBaseAge(), 50); // Normal-age fixture isolates native condition selection, not ageing arithmetic.
    hero.conditions.resetAll();
    for (Condition condition : {CONDITION_WEAK, CONDITION_POISON_SEVERE, CONDITION_DISEASE_SEVERE})
        hero.conditions.set(condition, pParty->GetPlayingTime()); // Declared concurrent conditions, not sickness acquisition.
    ASSERT_EQ(mm8::characterStatCondition(hero), CONDITION_DISEASE_SEVERE);
    ASSERT_EQ(mm8::characterConditionStatPercent(hero, ATTRIBUTE_MIGHT), 10);
    ASSERT_EQ(hero.GetActualMight(), 10); // Severe Disease10% wins once over severe Poison25%, never multiplying to2%.
    game.goToInventory(0);
    game.pressGuiButton("CharacterWindow_Stats");
    game.tick();
}
inline std::string conditionRow(const std::vector<DrawnText> &lines) {
    const auto found = std::ranges::find_if(lines, [](const DrawnText &line) {
        return line.text.starts_with(localization->str(LSTR_CONDITION) + ":");
    });
    return found == lines.end() ? std::string() : found->text;
}
inline void expectStats(const std::vector<DrawnText> &lines) {
    const auto condition = conditionRow(lines);
    ASSERT_FALSE(condition.empty());
    EXPECT_NE(condition.find(localization->characterConditionName(CONDITION_DISEASE_SEVERE)), std::string::npos);
    EXPECT_EQ(condition.find(localization->characterConditionName(CONDITION_WEAK)), std::string::npos);
    EXPECT_TRUE(std::ranges::any_of(lines, [](const DrawnText &line) {
        return line.position == Pointi(16, 68) && line.text.starts_with(localization->str(LSTR_MIGHT)) &&
            line.text.find("\r42810") != std::string::npos;
    }));
}
inline int identificationScene(EngineController &game) {
    auto &hero = pParty->pCharacters[0];
    if (hero.mm8ClassForm)
        throw Exception("Identify Monster native fixture cannot replace a registered form");
    const auto &forms = *engine->_mm8SessionResources->view().classForms;
    bool eligible = false;
    for (const auto &form : forms.nativeForms())
        if (form.rules.masteryCaps[*mm8::nativeSkill(SKILL_MONSTER_ID)] == std::to_underlying(MASTERY_GRANDMASTER)) {
            hero.classType = *mm8::engineClass(form.identity.nativeShadow);
            eligible = true;
            break;
        }
    if (!eligible)
        throw Exception("Selected native MM8 class catalogue has no Grandmaster Identify Monster recipient");
    // Declared legal class/mastery prerequisite, not promotion or teaching acquisition.
    if (hero.maxSkillMastery(SKILL_MONSTER_ID) != MASTERY_GRANDMASTER)
        throw Exception("Identify Monster fixture did not retain its legal native mastery cap");
    engine->config->debug.FullMonsterID.setValue(false);
    const int actor = dummy(game, 300);
    pActors[actor].monsterInfo.resFire = 37;
    pActors[actor].monsterInfo.resWater = 0;
    pActors[actor].monsterInfo.resMind = 200; // Existing normalized native 65000 immunity, not a numerical resistance 200.
    return actor;
}
inline void inspect(EngineController &game, int actor, Mastery mastery, bool extended) {
    game.releaseButton(BUTTON_RIGHT);
    game.tick();
    pParty->pCharacters[0].setSkillValue(SKILL_MONSTER_ID, CombinedSkillValue(1, mastery));
    engine->config->settings.ExtendedMonsterInfo.setValue(extended);
    game.pointMouseAtActor(actor);
    game.pressButton(BUTTON_RIGHT); // Actual held world RMB path, never a direct MonsterPopup_Draw call.
    game.tick(2);
}
inline std::optional<DrawnText> resistanceRow(const std::vector<DrawnText> &lines, MagicSchool school) {
    const auto label = std::ranges::find_if(lines, [&](const DrawnText &line) {
        return line.text == localization->spellSchoolName(school);
    });
    if (label == lines.end())
        return std::nullopt;
    const Pointi value(label->position.x + 71, label->position.y); // Actual resistance label/data columns.
    const auto found = std::ranges::find(lines, value, &DrawnText::position);
    return found == lines.end() ? std::nullopt : std::optional(*found);
}
inline void expectResistance(const std::vector<DrawnText> &lines, MagicSchool school, std::string_view expected) {
    const auto row = resistanceRow(lines, school);
    ASSERT_TRUE(row);
    EXPECT_EQ(row->text, expected);
}
} // namespace gf_mm8_test
