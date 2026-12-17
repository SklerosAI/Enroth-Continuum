#include <array>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ItemEffectTestHelpers.h"
#include "MM8SystemsActionLedger.h"
#include "Engine/MM8/MM8ClassRules.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8Skills.h"
#include "GUI/UI/MM8SkillScreen.h"
#include "GUI/UI/UICharacter.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "OffscreenCaptureForTest.h"

namespace systems_skills {
constexpr std::array<size_t, 5> order = {0, 49, 7, 12, 28};
struct Owner {
    Class clazz;
    int points;
    uint64_t xp;
    std::array<CombinedSkillValue, 39> skills;
    bool operator==(const Owner &) const = default;
};
std::vector<Owner> owners() {
    std::vector<Owner> result;
    for (size_t roster = 0; roster < pParty->pCharacters.rosterSize(); ++roster) {
        const auto &body = pParty->pCharacters.rosterAt(roster);
        Owner row{body.classType, body.uSkillPoints, body.experience, {}};
        for (int native = 0; native < 39; ++native)
            row.skills[native] = body.getSkillValue(*mm8::engineSkill(native));
        result.push_back(row);
    }
    return result;
}
void create(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(effect_test::create(game));
    const Character prototype = pParty->pCharacters[0];
    for (size_t roster : order)
        if (roster != 0)
            pParty->pCharacters.rosterAt(roster) = prototype;
    pParty->pCharacters.setActiveRosterIds(order);
    GameUI_LoadPlayerPortraitsAndVoices();
}
void prepare(Character &body, Skill skill, CombinedSkillValue value, int points) {
    for (int native = 0; native < 39; ++native)
        body.setSkillValue(*mm8::engineSkill(native), CombinedSkillValue::none());
    body.inventory.clear();
    body.classType = CLASS_MM8_KNIGHT;
    const int native = *mm8::nativeSkill(skill);
    for (int clazz = 0; clazz < mm8::kClassCount; ++clazz) {
        if (mm8::classRules().masteryCaps[clazz][native] < std::to_underlying(value.mastery()))
            continue;
        body.classType = *mm8::engineClass(clazz);
        break;
    }
    body.setSkillValue(skill, value);
    body.uSkillPoints = points;
}
void openSkill(EngineController &game, int slot, Skill skill) {
    game.goToGame();
    game.goToInventory(slot);
    game.pressGuiButton("CharacterWindow_Skills");
    game.tick();
    ASSERT_TRUE(isCurrentMM8SkillScreenRow(std::to_underlying(skill)));
    ASSERT_EQ(pParty->pCharacters.rosterIdAt(pParty->activeCharacterIndex()), order[slot]);
}
ItemId difficultyItem(int difficulty) {
    for (int native = 1; native <= 151; ++native) {
        const auto id = static_cast<ItemId>(native);
        if (pItemTable->items[id].identifyAndRepairDifficulty == difficulty)
            return id;
    }
    throw Exception("No original ordinary item of declared difficulty {}", difficulty);
}
}  // namespace systems_skills

GAME_TEST(MM8SystemsSkills, OrdinarySkillRowsSpendTheNativeSixtyPointBoundaryOnTheirSelectedRetainedOwner) {
    using systems_skills::create;
    using systems_skills::difficultyItem;
    using systems_skills::openSkill;
    using systems_skills::order;
    using systems_skills::owners;
    using systems_skills::prepare;
    ASSERT_NO_FATAL_FAILURE(create(game));
    ::testing::Test::RecordProperty("initialized_games", 1);
    int credited = 0;
    for (int native = 0; native < 39; ++native) {
        if (native == 21 || native == 22 || native == 23 || native == 30 || native == 36)
            continue;
        SCOPED_TRACE(native);
        const Skill skill = *mm8::engineSkill(native);
        const int slot = credited % 5;
        auto &body = pParty->pCharacters[slot];
        ASSERT_NO_FATAL_FAILURE(prepare(body, skill, CombinedSkillValue(59, MASTERY_NOVICE), 59));
        ASSERT_NO_FATAL_FAILURE(openSkill(game, slot, skill));
        const auto initial = owners();
        auto state = tapes.custom(owners);
        test.startTaping();
        game.tick();
        game.pressGuiButton(fmt::format("CharacterSkill_{}", native));
        game.tick();
        EXPECT_EQ(state, tape(initial));
        test.stopTaping();
        body.uSkillPoints = 60;
        auto funded = initial;
        funded[order[slot]].points = 60;
        auto expected = funded;
        expected[order[slot]].points = 0;
        expected[order[slot]].skills[native] = CombinedSkillValue(60, MASTERY_NOVICE);
        auto purchase = tapes.custom(owners);
        test.startTaping();
        game.tick();
        game.pressGuiButton(fmt::format("CharacterSkill_{}", native));
        game.tick();
        EXPECT_EQ(purchase, tape(funded, expected));
        test.stopTaping();
        body.uSkillPoints = 61;
        expected[order[slot]].points = 61;
        auto capped = tapes.custom(owners);
        test.startTaping();
        game.tick();
        game.pressGuiButton(fmt::format("CharacterSkill_{}", native));
        game.tick();
        EXPECT_EQ(capped, tape(expected));
        test.stopTaping();
        systemsAction(++credited, fmt::format("native skill {}: exact 60-point rank purchase and cap preserve all fifty owners", native));
    }
    EXPECT_EQ(credited, 34);
}

GAME_TEST(MM8SystemsSkills, PaidRankCrossingChangesActualIdentifyAndRepairPopupResultsAtThreeMasteries) {
    using systems_skills::create;
    using systems_skills::difficultyItem;
    using systems_skills::openSkill;
    using systems_skills::order;
    using systems_skills::owners;
    using systems_skills::prepare;
    ASSERT_NO_FATAL_FAILURE(create(game));
    ::testing::Test::RecordProperty("initialized_games", 1);
    int id = 35;
    for (Skill skill : {SKILL_ITEM_ID, SKILL_REPAIR}) {
        for (const auto &[mastery, difficulty] : std::array{
                std::pair{MASTERY_NOVICE, 4}, std::pair{MASTERY_EXPERT, 8}, std::pair{MASTERY_MASTER, 12}}) {
            SCOPED_TRACE(fmt::format("skill {} mastery {} difficulty {}", std::to_underlying(skill), std::to_underlying(mastery), difficulty));
            auto &body = pParty->pCharacters[4];
            ASSERT_NO_FATAL_FAILURE(prepare(body, skill, CombinedSkillValue(3, mastery), 4));
            Item item = effect_test::nativeItem(difficultyItem(difficulty));
            if (skill == SKILL_ITEM_ID)
                item.flags &= ~ITEM_IDENTIFIED;
            else
                item.SetBroken();
            const auto added = body.inventory.tryAdd(item);
            ASSERT_TRUE(added);
            const ItemId itemId = item.itemId;
            auto resolved = tapes.custom([skill, itemId] {
                const auto entry = pParty->pCharacters[4].inventory.find(itemId);
                return entry && (skill == SKILL_ITEM_ID ? entry->IsIdentified() : !entry->IsBroken());
            });
            game.goToGame();
            game.goToInventory(4);
            test.startTaping();
            game.tick();
            ASSERT_NO_FATAL_FAILURE(effect_test::rightClick(game, effect_test::point(body.inventory.find(itemId))));
            EXPECT_EQ(resolved, tape(false));
            test.stopTaping();
            ASSERT_NO_FATAL_FAILURE(openSkill(game, 4, skill));
            const auto initial = owners();
            auto expected = initial;
            expected[order[4]].points = 0;
            expected[order[4]].skills[*mm8::nativeSkill(skill)] = CombinedSkillValue(4, mastery);
            auto progression = tapes.custom(owners);
            test.startTaping();
            game.tick();
            game.pressGuiButton(fmt::format("CharacterSkill_{}", *mm8::nativeSkill(skill)));
            game.tick();
            EXPECT_EQ(progression, tape(initial, expected));
            game.pressGuiButton("CharacterWindow_Inventory");
            game.tick();
            ASSERT_NO_FATAL_FAILURE(effect_test::rightClick(game, effect_test::point(body.inventory.find(itemId))));
            EXPECT_EQ(resolved, tape(false, true));
            test.stopTaping();
            systemsAction(id++, fmt::format("paid {} rank3-to4 at mastery{} crosses difficulty{} through actual item popup", std::to_underlying(skill), std::to_underlying(mastery), difficulty));
            game.goToGame();
        }
    }
    EXPECT_EQ(id, 41);
}

GAME_TEST(MM8SystemsSkills, DISABLED_CaptureMaxRankPanel) {
    const char *path = std::getenv("MM8_SYSTEMS_CAPTURE_PATH");
    ASSERT_NE(path, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(path));
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    ASSERT_FALSE(application->window()->isVisible());
    ASSERT_NO_FATAL_FAILURE(systems_skills::create(game));
    auto &body = pParty->pCharacters[4];
    ASSERT_NO_FATAL_FAILURE(systems_skills::prepare(body, SKILL_ITEM_ID, CombinedSkillValue(59, MASTERY_MASTER), 60));
    ASSERT_NO_FATAL_FAILURE(systems_skills::openSkill(game, 4, SKILL_ITEM_ID));
    game.pressGuiButton("CharacterSkill_24");
    game.tick();
    ASSERT_EQ(body.getSkillValue(SKILL_ITEM_ID), CombinedSkillValue(60, MASTERY_MASTER));
    ASSERT_EQ(body.uSkillPoints, 0);
    writeOffscreenCapture(path, drawOffscreenGameFrame(game, true));
}
