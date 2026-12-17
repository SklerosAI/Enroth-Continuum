#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ClassPackTestHelpers.h"
#include "MM8SystemsActionLedger.h"

#include "Engine/Graphics/LocationFunctions.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8ClassRules.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/PriceCalculator.h"
#include "Engine/Tables/ItemTable.h"
#include "GUI/GUIButton.h"
#include "GUI/UI/Houses/MM8AdventurersInn.h"

namespace systems_roster {
constexpr size_t subject = 7;
constexpr std::array<size_t, 5> initialOrder = {0, 49, subject, 12, 28};
constexpr std::array<size_t, 4> dismissedOrder = {0, 49, 12, 28};
constexpr std::array<size_t, 5> rehiredOrder = {0, 49, 12, 28, subject};
constexpr std::array<const char *, 15> contracts = {
    "Bodybuilding HP capacity",
    "Meditation SP capacity",
    "Learning experience percentage",
    "Armsmaster attack recovery",
    "Personal Stoneskin armor class",
    "Perception threshold",
    "Disarm threshold",
    "Physical item repair eligibility",
    "Physical item identify eligibility",
    "Glamour learned-versus-effective Merchant",
    "Personal Might source",
    "Personal fire resistance source",
    "Poison dominant-condition stat consumer",
    "Insanity mental-stat consumer",
    "Mistform physical damage suppression"
};
std::vector<size_t> active() {
    std::vector<size_t> result;
    for (size_t slot = 0; slot < pParty->pCharacters.size(); ++slot)
        result.push_back(pParty->pCharacters.rosterIdAt(slot));
    return result;
}
std::vector<std::vector<int64_t>> retained() {
    std::vector<std::vector<int64_t>> result;
    for (const auto &body : pParty->pCharacters.roster()) {
        auto &fields = result.emplace_back();
        fields = {std::to_underlying(body.classType), body.uLevel, body.uSkillPoints,
                  static_cast<int64_t>(body.experience), body.health, body.mana, body.timeToRecovery.ticks()};
        for (Condition condition : allConditions())
            fields.push_back(body.conditions.get(condition).ticks());
        for (int native = 0; native < mm8::kSkillCount; ++native) {
            const auto skill = body.getSkillValue(*mm8::engineSkill(native));
            fields.push_back(skill.level());
            fields.push_back(std::to_underlying(skill.mastery()));
        }
        const auto buff = [&](const SpellBuff &source) {
            fields.insert(fields.end(), {source.expireTime.ticks(), source.power, std::to_underlying(source.skillMastery),
                                         source.overlayId, source.caster, source.isGM});
        };
        for (const auto &source : body.pCharacterBuffs)
            buff(source);
        for (const auto &source : body.mm8CharacterBuffs)
            buff(source);
    }
    return result;
}
void expectOrder(auto order) {
    EXPECT_EQ(active(), std::vector<size_t>(order.begin(), order.end()));
}
void openInn(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(pack_test::enterOutdoorHouse(game, "out01.odm", static_cast<HouseId>(185)));
    ASSERT_NE(dynamic_cast<GUIWindow_MM8AdventurersInn *>(window_SpeakInHouse.get()), nullptr);
    game.pressGuiButton("Game_Character3");
    game.tick();
    ASSERT_EQ(pParty->activeCharacterIndex(), 2);
    ASSERT_EQ(pParty->pCharacters.rosterIdAt(2), subject);
}
void occupancy(EngineController &game) {
    game.goToGame();
    pack_test::setOrder(initialOrder, 2); // Explicit availability/occupancy fixture, not recruitment acquisition.
    for (auto &body : pParty->pCharacters) {
        body.conditions.resetAll();
        body.timeToRecovery = 0_ticks;
        body.health = body.GetMaxHealth();
        body.mana = body.GetMaxMana();
    }
    for (auto &source : pParty->pPartyBuffs)
        source.Reset();
    auto &body = pParty->pCharacters.rosterAt(subject);
    body.name = "Systems retained subject"; // Unique UI label prevents an offer from selecting another retained owner.
    body.classType = CLASS_MM8_CHAMPION;
    body.mm8ClassForm.reset();
    body.inventory.clear();
    body.conditions.resetAll();
    body.pCharacterBuffs.fill(SpellBuff{});
    body.mm8CharacterBuffs.fill(SpellBuff{});
    for (int native = 0; native < mm8::kSkillCount; ++native)
        body.setSkillValue(*mm8::engineSkill(native), CombinedSkillValue::none());
    for (Attribute stat : allStatAttributes()) {
        body._stats[stat] = 60;
        body._statBonuses[stat] = 0;
    }
    body.uBirthYear = pParty->uCurrentYear - 25;
    body.sAgeModifier = 0;
    body.uLevel = 20;
    body.health = body.GetMaxHealth();
    body.mana = body.GetMaxMana();
    ASSERT_NO_FATAL_FAILURE(openInn(game));
    currentLocationInfo().reputation = 0;
    ASSERT_EQ(pParty->GetPartyReputation(), 0);
}
Item thresholdItem() {
    // Original physical item metadata supplies a nonzero threshold, rather than rewriting the item table.
    for (ItemId id : pItemTable->items.indices()) {
        const auto difficulty = pItemTable->items[id].identifyAndRepairDifficulty;
        if (difficulty >= 4 && difficulty <= 12) {
            Item item(id);
            if (item.isWeapon()) {
                item.SetBroken();
                return item;
            }
        }
    }
    throw Exception("No native physical item supplies the candidate threshold");
}
int legalClass(Skill skill, Mastery mastery) {
    const int native = *mm8::nativeSkill(skill);
    for (int clazz = 0; clazz < mm8::kClassCount; ++clazz)
        if (mm8::classRules().masteryCaps[clazz][native] >= std::to_underlying(mastery))
            return clazz;
    throw Exception("No native class admits this retained-source prerequisite");
}
void prepareClass(Character &body, int index) {
    constexpr std::array<Skill, 10> skills = {SKILL_BODYBUILDING, SKILL_MEDITATION, SKILL_LEARNING, SKILL_ARMSMASTER,
        SKILL_SHIELD, SKILL_PERCEPTION, SKILL_TRAP_DISARM, SKILL_REPAIR, SKILL_ITEM_ID, SKILL_MERCHANT};
    if (index < 10) {
        const Mastery mastery = index == 3 ? MASTERY_GRANDMASTER : index == 9 ? MASTERY_EXPERT : MASTERY_MASTER;
        body.classType = *mm8::engineClass(legalClass(skills[index], mastery));
    }
    body.health = body.GetMaxHealth();
    body.mana = body.GetMaxMana();
}
void learned(Character &body, Skill skill, int rank, Mastery mastery) {
    const int native = *mm8::nativeSkill(skill);
    for (int clazz = 0; clazz < mm8::kClassCount; ++clazz) {
        if (mm8::classRules().masteryCaps[clazz][native] < std::to_underlying(mastery))
            continue;
        body.classType = *mm8::engineClass(clazz); // Declared legal native class and learned-source prerequisite.
        body.setSkillValue(skill, CombinedSkillValue(rank, mastery));
        return;
    }
    FAIL() << "No native class admits this retained-source prerequisite";
}
std::vector<int64_t> observe(Character &body, int index, const Item &probe) {
    switch (index) {
    case 0: return {body.GetMaxHealth()};
    case 1: return {body.GetMaxMana()};
    case 2: return {body.learningPercent()};
    case 3: return {body.GetAttackRecoveryTime(false).ticks()};
    case 4: return {body.GetActualAC()};
    case 5: return {body.GetPerception()};
    case 6: return {body.GetDisarmTrap()};
    case 7: return {body.CanRepair(probe)};
    case 8: return {body.CanIdentify(probe)};
    case 9: return {PriceCalculator::playerMerchant(&body)};
    case 10: return {body.GetActualMight()};
    case 11: return {body.GetActualResistance(ATTRIBUTE_RESIST_FIRE)};
    case 12: return {body.GetActualMight(), body.GetActualEndurance(), body.GetActualAccuracy(), body.GetActualSpeed()};
    case 13: return {body.GetActualIntelligence(), body.GetActualPersonality(), body.GetActualMight()};
    case 14: return {body.receiveDamage(31, DAMAGE_PHYSICAL)}; // Consumer probe, not an actual enemy combat claim.
    default: throw Exception("Unknown roster predicate");
    }
}
void effect(Character &body, int index) {
    const Time until = pParty->GetPlayingTime() + Duration::fromDays(5);
    switch (index) {
    case 0: learned(body, SKILL_BODYBUILDING, 7, MASTERY_MASTER); break;
    case 1: learned(body, SKILL_MEDITATION, 7, MASTERY_MASTER); break;
    case 2: learned(body, SKILL_LEARNING, 7, MASTERY_MASTER); break;
    case 3: learned(body, SKILL_ARMSMASTER, 10, MASTERY_GRANDMASTER); break;
    case 4: body.pCharacterBuffs[CHARACTER_BUFF_STONESKIN].Apply(until, MASTERY_MASTER, 21, 0, 0); break;
    case 5: learned(body, SKILL_PERCEPTION, 7, MASTERY_MASTER); break;
    case 6: learned(body, SKILL_TRAP_DISARM, 7, MASTERY_MASTER); break;
    case 7: learned(body, SKILL_REPAIR, 4, MASTERY_MASTER); break;
    case 8: learned(body, SKILL_ITEM_ID, 4, MASTERY_MASTER); break;
    case 9:
        learned(body, SKILL_MERCHANT, 8, MASTERY_EXPERT);
        body.mm8CharacterBuffs[CHARACTER_BUFF_MM8_GLAMOUR].Apply(until, MASTERY_EXPERT, 6, 0, 0);
        break;
    case 10: body.pCharacterBuffs[CHARACTER_BUFF_STRENGTH].Apply(until, MASTERY_MASTER, 17, 0, 0); break;
    case 11: body.pCharacterBuffs[CHARACTER_BUFF_RESIST_FIRE].Apply(until, MASTERY_MASTER, 19, 0, 0); break;
    case 12: body.conditions.set(CONDITION_POISON_SEVERE, pParty->GetPlayingTime()); break;
    case 13: body.conditions.set(CONDITION_INSANE, pParty->GetPlayingTime()); break;
    case 14: body.mm8CharacterBuffs[CHARACTER_BUFF_MM8_MISTFORM].Apply(until, MASTERY_MASTER, 4, 0, 0); break;
    }
    body.health = body.GetMaxHealth();
    body.mana = body.GetMaxMana();
}
void cycle(EngineController &game, int index) {
    SCOPED_TRACE(contracts[index]);
    ASSERT_NO_FATAL_FAILURE(occupancy(game));
    auto &body = pParty->pCharacters.rosterAt(subject);
    const Item probe = thresholdItem();
    prepareClass(body, index); // Keep the class identical across the neutral/effected consumer comparison.
    const auto without = observe(body, index, probe);
    ASSERT_NO_FATAL_FAILURE(effect(body, index));
    const auto expected = observe(body, index, probe);
    ASSERT_NE(expected, without) << "A neutral predicate cannot earn continuity credit";
    if (index == 0) EXPECT_EQ(expected[0], without[0] + 21 * mm8::classRules().hpPerLevel[*mm8::nativeClass(body.classType)]);
    if (index == 1) EXPECT_EQ(expected[0], without[0] + 21 * mm8::classRules().spPerLevel[*mm8::nativeClass(body.classType)]);
    if (index == 2) EXPECT_EQ(expected, (std::vector<int64_t>{30}));
    if (index == 4) EXPECT_EQ(expected[0], without[0] + 21);
    if (index == 5 || index == 6) EXPECT_EQ(expected, (std::vector<int64_t>{21}));
    if (index == 7 || index == 8) EXPECT_EQ(expected, (std::vector<int64_t>{1}));
    if (index == 9) EXPECT_EQ(expected, (std::vector<int64_t>{29}));
    if (index == 10) EXPECT_EQ(expected[0], without[0] + 17);
    if (index == 11) EXPECT_EQ(expected[0], without[0] + 19);
    if (index == 12) EXPECT_EQ(expected, (std::vector<int64_t>{15, 15, 15, 15})); // Native severe poison percentages at25-year age.
    if (index == 13) EXPECT_EQ(expected, (std::vector<int64_t>{6, 6, 120})); // Native insanity10% mental/200% Might.
    if (index == 14) EXPECT_EQ(expected, (std::vector<int64_t>{0}));
    const auto before = retained();
    const auto gold = pParty->GetGold();
    const auto clock = pParty->GetPlayingTime();
    Character *const address = &body;
    game.pressGuiButton("MM8Inn_Dismiss");
    game.tick();
    ASSERT_NO_FATAL_FAILURE(expectOrder(initialOrder)); // First click is a confirmation, not a transaction.
    game.pressGuiButton("MM8Inn_Dismiss");
    game.tick();
    ASSERT_NO_FATAL_FAILURE(expectOrder(dismissedOrder));
    ASSERT_FALSE(pParty->pCharacters.activeIndexForRoster(subject));
    EXPECT_EQ(&pParty->pCharacters.rosterAt(subject), address);
    EXPECT_EQ(retained(), before);
    EXPECT_EQ(observe(body, index, probe), expected); // Detached body still owns its personal sources and derived state.
    const auto offer = std::ranges::find_if(window_SpeakInHouse->vButtons, [&](const GUIButton *button) {
        return button->id.starts_with("MM8Inn_Offer") && button->label == body.name;
    });
    ASSERT_NE(offer, window_SpeakInHouse->vButtons.end());
    const std::string id = (*offer)->id;
    game.pressGuiButton(id);
    game.tick();
    game.pressGuiButton("MM8Inn_Hire");
    game.tick();
    ASSERT_NO_FATAL_FAILURE(expectOrder(rehiredOrder));
    ASSERT_EQ(pParty->pCharacters.activeIndexForRoster(subject), 4);
    EXPECT_EQ(&pParty->pCharacters[4], address);
    EXPECT_EQ(retained(), before); // All50 records retain class/vitals/conditions/recovery/skills/personal sources.
    EXPECT_EQ(observe(pParty->pCharacters[4], index, probe), expected);
    EXPECT_EQ(pParty->GetGold(), gold);
    EXPECT_EQ(pParty->GetPlayingTime(), clock);
    game.goToGame();
}
} // namespace systems_roster

GAME_TEST(MM8SystemsRoster, RealInnCyclesKeepDistinctDerivedConsumersOnTheRetainedBody) {
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game)); // One initialized session,15 independently nonneutral source predicates.
    engine->config->debug.NoDamage.setValue(true); // Map placement and the raw Mistform consumer probe are isolated fixtures.
    for (size_t index = 0; index < systems_roster::contracts.size(); ++index) {
        ASSERT_NO_FATAL_FAILURE(systems_roster::cycle(game, index));
        if (!::testing::Test::HasFailure())
            systemsAction(226 + index, systems_roster::contracts[index]);
    }
    systemsActionsComplete({226, 227, 228, 229, 230, 231, 232, 233, 234, 235, 236, 237, 238, 239, 240});
}
