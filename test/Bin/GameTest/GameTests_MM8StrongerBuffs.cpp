#include <array>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8HourOfPowerTestHelpers.h"

#include "Engine/Snapshots/MM8LiveItems.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/ItemGrid.h"

namespace stronger_buff_test {

constexpr size_t source = 7;
constexpr size_t recipient = 49;
using Personal = std::vector<MM8CharacterBuffs>;

Personal personal() {
    Personal result;
    for (const auto &body : pParty->pCharacters.roster())
        result.push_back(captureMM8CharacterBuffs(body));
    return result;
}

void onlyBlessChanged(const Personal &before, const Personal &after) {
    auto expected = before;
    expected[recipient].buffs[hour_of_power_test::blessKey] = after[recipient].buffs[hour_of_power_test::blessKey];
    EXPECT_EQ(after, expected); // Includes every native buff of all50 retained bodies, inactive bodies included.
}

void drinkBless(EngineController &game) {
    auto &caster = pParty->pCharacters.rosterAt(source);
    ASSERT_EQ(pParty->pCharacters.rosterIdAt(0), source);
    ASSERT_EQ(pParty->pCharacters.rosterIdAt(2), recipient);
    // Declared native-backed potion acquisition/power fixture. Pickup and drinking are actual inventory/portrait input.
    Item potion;
    mm8::setItemIdIntoNull(&potion, ITEM_POTION_BLESS, std::to_underlying(ITEM_IDENTIFIED));
    potion.potionPower = 10;
    ASSERT_TRUE(caster.inventory.tryAdd(potion));
    game.goToInventory(0);
    const auto entry = caster.inventory.find(ITEM_POTION_BLESS);
    ASSERT_TRUE(entry);
    const Pointi point = characterInventoryGridOrigin(GameTitle::MM8) + entry.geometry().topLeft() * 32 + Pointi(16, 16);
    game.pressAndReleaseButton(BUTTON_LEFT, point);
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_POTION_BLESS);
    ASSERT_EQ(pParty->pPickedItem.potionPower, 10);
    const auto before = personal();
    const int mana = caster.mana;
    const Time earliest = pParty->GetPlayingTime();
    game.pressAndReleaseButton(BUTTON_RIGHT, mm8HudPortraitPosition(2) + Pointi(31, 40));
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_EQ(caster.mana, mana);
    EXPECT_GT(caster.timeToRecovery, 0_ticks); // Native inventory-use recovery belongs to the acting source.
    const auto after = personal();
    onlyBlessChanged(before, after);
    const auto &buff = after[recipient].buffs[hour_of_power_test::blessKey];
    EXPECT_EQ(buff.power, 5);
    EXPECT_EQ(buff.mastery, std::to_underlying(MASTERY_MASTER));
    EXPECT_EQ(buff.overlayId, 0);
    EXPECT_EQ(buff.caster, 0);
    EXPECT_EQ(buff.flags, 0);
    const Time applied = Time::fromTicks(buff.expireTimeTicks) - Duration::fromHours(5);
    EXPECT_GE(applied, earliest);
    EXPECT_LE(applied, pParty->GetPlayingTime());
    game.goToGame();
}

hour_of_power_test::CastWindow castBless(EngineController &game, int rank) {
    auto &caster = pParty->pCharacters.rosterAt(source);
    const auto slot = pParty->pCharacters.activeIndexForRoster(source);
    const auto target = pParty->pCharacters.activeIndexForRoster(recipient);
    ASSERT_TRUE(slot);
    ASSERT_TRUE(target);
    ASSERT_NE(*slot, *target);
    ASSERT_NE(*target, 0u);
    // Declared rank prerequisite. The learned native Bless spell is still selected and paid through its actual book.
    caster.setSkillValue(SKILL_SPIRIT, CombinedSkillValue(rank, MASTERY_NOVICE));
    caster.setSpellKnown(SPELL_SPIRIT_BLESS);
    for (int frame = 0; frame < 1000 && caster.timeToRecovery > 0_ticks; ++frame)
        game.tick();
    ASSERT_EQ(caster.timeToRecovery, 0_ticks);
    const int mana = caster.mana;
    const int fee = pSpellDatas[SPELL_SPIRIT_BLESS].mana_per_skill[MASTERY_NOVICE];
    const Time earliest = pParty->GetPlayingTime();
    game.castSpell(*slot, SPELL_SPIRIT_BLESS);
    game.tick(); // Book confirmation queues the portrait-target window for the next ordinary frame.
    ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
    EXPECT_EQ(caster.mana, mana); // Pending portrait selection has not spent the spell points.
    game.pressGuiButton(fmt::format("CastSpell_Character{}", *target + 1));
    game.tick(2); // Portrait input closes targeting before the queued cast applies payment and the buff.
    ASSERT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_EQ(caster.mana, mana - fee);
    EXPECT_GT(caster.timeToRecovery, 0_ticks);
    return {earliest, pParty->GetPlayingTime()};
}

void accepted(const MM8CharacterBuff &buff, int rank, const hour_of_power_test::CastWindow &window) {
    EXPECT_EQ(buff.power, rank + 5);
    EXPECT_EQ(buff.mastery, std::to_underlying(MASTERY_NOVICE));
    EXPECT_EQ(buff.overlayId, 0);
    EXPECT_EQ(buff.caster, 0);
    EXPECT_EQ(buff.flags, 0);
    const Time applied = Time::fromTicks(buff.expireTimeTicks) - Duration::fromMinutes(60 + 5 * rank);
    EXPECT_GE(applied, window.earliest);
    EXPECT_LE(applied, window.latest);
}

} // namespace stronger_buff_test

GAME_TEST(MM8StrongerBuffs, PotionThenShorterLearnedBlessUsesSwitchAndRetainedPortraitRecipient) {
    for (bool fix : {true, false}) {
        SCOPED_TRACE(fix);
        test.prepareForNextTest();
        hour_of_power_test::prepare(game);
        engine->config->gameplay.FixStrongerShorterBuff.setValue(fix);
        const auto partyBefore = hour_of_power_test::live(*pParty).party;
        stronger_buff_test::drinkBless(game);
        const auto potion = stronger_buff_test::personal();
        const auto potionBuff = potion[stronger_buff_test::recipient].buffs[hour_of_power_test::blessKey];
        hour_of_power_test::order({28, 49, 7}); // Recipient49 moves from occupied2 to1; source7 moves from0 to2.
        EXPECT_EQ(stronger_buff_test::personal(), potion);
        const auto cast = stronger_buff_test::castBless(game, 1); // Power6,65 minutes versus potion's power5,five hours.
        const auto after = stronger_buff_test::personal();
        stronger_buff_test::onlyBlessChanged(potion, after);
        if (fix) {
            const auto &accepted = after[stronger_buff_test::recipient].buffs[hour_of_power_test::blessKey];
            stronger_buff_test::accepted(accepted, 1, cast);
            EXPECT_LT(accepted.expireTimeTicks, potionBuff.expireTimeTicks);
        } else {
            EXPECT_EQ(after, potion); // Explicit original-native refusal, including all payload/metadata words.
        }
        EXPECT_EQ(hour_of_power_test::live(*pParty).party, partyBefore);
        // A longer actual rank60 Novice Bless establishes a stronger baseline in both settings, even after the
        // off-mode five-hour potion. Then an actual rank1 spell is strictly weaker AND shorter, and stays paid.
        const auto strongCast = stronger_buff_test::castBless(game, 60);
        const auto strong = stronger_buff_test::personal();
        stronger_buff_test::onlyBlessChanged(after, strong);
        stronger_buff_test::accepted(strong[stronger_buff_test::recipient].buffs[hour_of_power_test::blessKey], 60, strongCast);
        (void)stronger_buff_test::castBless(game, 1);
        EXPECT_EQ(stronger_buff_test::personal(), strong);
        EXPECT_EQ(hour_of_power_test::live(*pParty).party, partyBefore);
    }
}

GAME_TEST(MM8StrongerBuffs, ShorterCompositeReplacesOnlyStrongerPayloadAndKeepsRefusedSourceMetadata) {
    for (bool fix : {true, false}) {
        SCOPED_TRACE(fix);
        test.prepareForNextTest();
        hour_of_power_test::prepare(game);
        engine->config->gameplay.FixStrongerShorterBuff.setValue(fix);
        hour_of_power_test::cast(game, 1, 9, MASTERY_GRANDMASTER, false); // Power14,676 minutes; caster28/overlay29.
        const auto before = hour_of_power_test::live(*pParty);
        const auto window = hour_of_power_test::castInput(game, 2, 10, MASTERY_MASTER); // Power15,601 minutes; caster49.
        const auto after = hour_of_power_test::live(*pParty);
        auto expected = before;
        if (fix) {
            const auto duration = hour_of_power_test::otherDuration(MASTERY_MASTER, 10);
            const Time applied = Time::fromTicks(after.party[1].expireTimeTicks) - duration;
            EXPECT_GE(applied, window.earliest);
            EXPECT_LE(applied, window.latest);
            for (size_t index = 0; index < expected.party.size(); ++index) {
                if (index == 2)
                    continue; // Shield's power stays0: shorter alone must preserve its old source/overlay/expiry.
                const auto remaining = index == 0 ? hour_of_power_test::hasteDuration(MASTERY_MASTER, 10) : duration;
                expected.party[index] = {(applied + remaining).ticks(), 15, std::to_underlying(MASTERY_MASTER), 50, 0, 0};
            }
            for (size_t roster : hour_of_power_test::actors)
                expected.bless[roster] = {(applied + duration).ticks(), 15, std::to_underlying(MASTERY_MASTER), 0, 0, 0};
        }
        EXPECT_EQ(after, expected); // Exact expiry,power,mastery,overlay,caster,flags; inactive bodies stay unchanged.
        (void)hour_of_power_test::castInput(game, 0, 7, MASTERY_MASTER);
        EXPECT_EQ(hour_of_power_test::live(*pParty), after); // A weaker earlier cast stays paid without changing metadata.
    }
}
