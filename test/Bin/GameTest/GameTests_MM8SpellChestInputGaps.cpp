#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8ChestBulkTestHelpers.h"
#include "MM8ClassPackTestHelpers.h"
#include "MM8ReadyPortalTestHelpers.h"

#include "Engine/MM8/MM8Executable.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Spells/MM8SpellData.h"
#include "GUI/MM8HudLayout.h"
#include "Utility/ScopeGuard.h"

// Source-only GF-S22 and GF-S11 actual-input gap cases. GF-S8 has no new case here: the record-0 learned and
// scroll item-target positives already exist in GameTests_MM8CampaignSpellCatalogue.cpp and in
// MM8SharedSpells1.RechargeFullWand.
//
// S22 source meaning used below. "Inactive" is a recovering occupied member who can still act (timeToRecovery > 0 and
// CanAct()), per GameConfig fix_mm8_inactive_players_acting and docs/mm8-data-and-rules.md S22 paragraph. It is not
// an Inn-retained body outside the active slots and not an incapacitated member. That tracked paragraph says the
// hook lets an explicitly selected member interact, keeps the native no-selected-member chest refusal and defines
// no implicit fallback body. The chest-screen portrait switch refusal (UIGame.cpp SCREEN_CHEST branch) and
// all-recovering explicit selection followed by chest use are left unasserted for parent native verification.

namespace rt = ready_portal_test;

static constexpr std::array<size_t, 3> kChestOrder = {0, 7, 11}; // Declared occupied retained records, not recruitment.
static constexpr int kIslandChest = 0; // The chest opened by chest_bulk::openIsland on out01 face 3391.

static void clickPortrait(EngineController &game, size_t roster) {
    const auto slot = pParty->pCharacters.activeIndexForRoster(roster);
    ASSERT_TRUE(slot);
    game.pressAndReleaseButton(BUTTON_LEFT, mm8HudPortraitPosition(static_cast<int>(*slot)) + Pointi(31, 40));
    game.tick();
}

static void selectReadyOwnerZero(EngineController &game) {
    // Ordinary configured portrait key for occupied slot zero. Pressing it on the already selected member would open
    // the character screen instead, so only press when another selection is current.
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_EQ(pParty->pCharacters.rosterAt(0).timeToRecovery, 0_ticks);
    if (!pParty->hasActiveCharacter() || pParty->activeCharacterIndex() != 0) {
        game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
        game.tick(2);
    }
    ASSERT_NO_FATAL_FAILURE(rt::selected(0));
}

static void recoveryFixture(bool allRecovering) {
    // Recovering but CanAct=true, as in MM8ReadyActions. Explicit readiness fixture, no incapacitated-selection claim.
    for (size_t roster : kChestOrder) {
        auto &body = pParty->pCharacters.rosterAt(roster);
        body.timeToRecovery = roster == 0 && !allRecovering ? 0_ticks : 5000_ticks;
        ASSERT_TRUE(body.CanAct());
    }
}

static void stockIslandChest(uint8_t tag) {
    // Declared chest content: one native-backed amber, as in MM8ChestBulk's full-pack fixture. Its padding byte is a
    // unique per-row ownership/retention witness, not rolled loot and not a gameplay flag.
    Item amber;
    mm8::setItemIdIntoNull(&amber, static_cast<ItemId>(180));
    ASSERT_TRUE(amber.mm8RawRecord);
    amber.mm8RawRecord->setRawByte(MM8ItemByte::PADDING, tag);
    const auto position = vChests[kIslandChest].inventory.findSpace(amber);
    ASSERT_TRUE(position);
    vChests[kIslandChest].inventory.add(*position, amber);
}

static int taggedOwner(uint8_t tag) {
    // Returns the single occupied roster record holding the tagged witness, -1 for none, -2 for more than one.
    int owner = -1;
    for (size_t roster : kChestOrder) {
        for (auto entry : pParty->pCharacters.rosterAt(roster).inventory.entries()) {
            if (entry->mm8RawRecord && entry->itemId == static_cast<ItemId>(180) &&
                entry->mm8RawRecord->rawByte(MM8ItemByte::PADDING) == tag)
                owner = owner == -1 ? static_cast<int>(roster) : -2;
        }
    }
    return owner;
}

static void openAndTakeAs(EngineController &game, size_t expectedRoster, bool expectRecovering, uint8_t tag, bool control = false) {
    ASSERT_NO_FATAL_FAILURE(stockIslandChest(tag));
    ASSERT_EQ(taggedOwner(tag), -1);
    // The healthy control opens the shipped chest exactly as MM8ChestBulk does. Every later row declares the chest
    // untrapped, so no recipient's Disarm score decides whether the chest opens.
    if (!control)
        ASSERT_FALSE(vChests[kIslandChest].Trapped());
    ASSERT_NO_FATAL_FAILURE(chest_bulk::openIsland(game)); // Actual viewport click on the native chest face.
    ASSERT_EQ(current_screen_type, SCREEN_CHEST);
    ASSERT_NO_FATAL_FAILURE(rt::selected(expectedRoster)); // The chest is opened with the explicit selection retained.
    if (expectRecovering) {
        EXPECT_GT(pParty->pCharacters.rosterAt(expectedRoster).timeToRecovery, 0_ticks);
    } else {
        EXPECT_EQ(pParty->pCharacters.rosterAt(expectedRoster).timeToRecovery, 0_ticks);
    }
    // Existing Ctrl+Space convenience (not claimed native) routes into the selected member's bag. The helper preflights
    // capacity, conserves every other occupied pack and checks the exact native chest receipt.
    ASSERT_NO_FATAL_FAILURE(chest_bulk::takeAllIntoPack(game, kIslandChest));
    EXPECT_EQ(taggedOwner(tag), static_cast<int>(expectedRoster));
    for (size_t slot = 0; slot < kChestOrder.size(); ++slot)
        EXPECT_EQ(pParty->pCharacters.rosterIdAt(slot), kChestOrder[slot]); // No membership or order change.
    ASSERT_NO_FATAL_FAILURE(chest_bulk::close(game));
}

GAME_TEST(MM8InactiveChestInput, RecoveringSelectedMemberOpensChestsOnlyThroughExplicitSelectionFromOneGame) {
    ASSERT_NO_FATAL_FAILURE(rt::create(game)); // Ordinary Knight creation; actors removed for an isolated input scene.
    const bool oldSelection = engine->config->gameplay.FixMM8InactivePlayersActing.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8InactivePlayersActing.setValue(oldSelection));
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
    pack_test::setOrder(kChestOrder, 0);
    for (size_t roster : kChestOrder) {
        auto &body = pParty->pCharacters.rosterAt(roster);
        body.conditions.resetAll();
        body.health = body.GetMaxHealth();
        body.inventory.clear(); // Explicit capacity fixture for every possible recipient, as in MM8ChestBulk.
    }
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    int rows = 0;

    // Row 1, healthy control: the ready selected owner opens the native chest and receives its records.
    engine->config->gameplay.FixMM8InactivePlayersActing.setValue(true);
    ASSERT_NO_FATAL_FAILURE(recoveryFixture(false));
    ASSERT_NO_FATAL_FAILURE(selectReadyOwnerZero(game));
    ASSERT_NO_FATAL_FAILURE(openAndTakeAs(game, 0, false, 0xC1, true));
    ++rows;

    // Row 2, native comparator with the correction disabled: the recovering portrait is refused, so the ready owner
    // remains the chest user and the recovering owner's bag is untouched.
    engine->config->gameplay.FixMM8InactivePlayersActing.setValue(false);
    ASSERT_NO_FATAL_FAILURE(recoveryFixture(false));
    ASSERT_NO_FATAL_FAILURE(selectReadyOwnerZero(game));
    ASSERT_NO_FATAL_FAILURE(clickPortrait(game, 7));
    ASSERT_NO_FATAL_FAILURE(rt::selected(0)); // Exact recovering-portrait refusal, as MM8ReadyActions' off comparator.
    ASSERT_NO_FATAL_FAILURE(openAndTakeAs(game, 0, false, 0xC2));
    ++rows;

    // Rows 3 and 4, correction enabled: an explicitly selected recovering member in either nonzero slot opens the
    // chest and owns the transfer. The ready member stays available but is not substituted.
    engine->config->gameplay.FixMM8InactivePlayersActing.setValue(true);
    for (const auto &[roster, tag] : {std::pair<size_t, uint8_t>{7, 0xC3}, std::pair<size_t, uint8_t>{11, 0xC4}}) {
        SCOPED_TRACE(fmt::format("recovering roster{}", roster));
        ASSERT_NO_FATAL_FAILURE(recoveryFixture(false));
        ASSERT_NO_FATAL_FAILURE(selectReadyOwnerZero(game));
        ASSERT_NO_FATAL_FAILURE(clickPortrait(game, roster));
        ASSERT_NO_FATAL_FAILURE(rt::selected(roster));
        ASSERT_GT(pParty->pCharacters.rosterAt(roster).timeToRecovery, 0_ticks);
        ASSERT_EQ(pParty->pCharacters.rosterAt(0).timeToRecovery, 0_ticks);
        ASSERT_NO_FATAL_FAILURE(openAndTakeAs(game, roster, true, tag));
        ++rows;
    }

    // Row 5, correction enabled with no selected member: the production selector leaves nobody selected when nobody is
    // ready, and the actual chest click refuses without an implicit fallback body or any owner mutation.
    ASSERT_NO_FATAL_FAILURE(recoveryFixture(true));
    pParty->switchToNextActiveCharacter(); // Production readiness boundary, not a direct chest-handler call.
    ASSERT_FALSE(pParty->hasActiveCharacter());
    ASSERT_NO_FATAL_FAILURE(stockIslandChest(0xC5));
    const auto chestBefore = chest_bulk::bytes(chest_bulk::wire(kIslandChest));
    const auto ownedBefore = ore_test::ownedItems(*pParty);
    const auto goldBefore = pParty->GetGold();
    game.teleportTo(engine->_currentLoadedMapId, {-19512 + 300, 4872, 640}, 180); // chest_bulk::openIsland's placement.
    game.pointMouseAtFace(3391);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    EXPECT_EQ(chestWindow(), -1);
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_FALSE(pParty->hasActiveCharacter());
    EXPECT_EQ(chest_bulk::bytes(chest_bulk::wire(kIslandChest)), chestBefore);
    EXPECT_EQ(ore_test::ownedItems(*pParty), ownedBefore);
    EXPECT_EQ(pParty->GetGold(), goldBefore);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_EQ(taggedOwner(0xC5), -1);
    ++rows;

    EXPECT_EQ(rows, 5);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_inactive_chest_input_rows", rows);
}

// S11. The configured quick key's admission (KeyboardInputHandler INPUT_ACTION_QUICK_CAST) must charge the quick
// spell's own school mastery. A counterexample is meaningful only when that spell's native fee differs between two
// legal masteries. Native fees come from the independent original executable row addresses already used by
// MM8SpellMasteryConsumers (0x4F6860 + 20 * native, four signed 16-bit rank fields), never from decodeSpellRules
// or a number written into this test. If no candidate has a rank-dependent fee, the case skips as finite absence.

struct QuickCandidate {
    SpellId spell;
    PartyBuff buff;
};

// No-target party buffs from the Fire/Air/Water/Earth schools: no Light/Dark free hour, no target window, and an
// observable committed effect. Spell/buff pairs follow the existing 111-spell catalogue rows.
static constexpr std::array<QuickCandidate, 10> kQuickCandidates = {{
    {SPELL_FIRE_TORCH_LIGHT, PARTY_BUFF_TORCHLIGHT},
    {SPELL_FIRE_PROTECTION_FROM_FIRE, PARTY_BUFF_RESIST_FIRE},
    {SPELL_AIR_WIZARD_EYE, PARTY_BUFF_WIZARD_EYE},
    {SPELL_AIR_FEATHER_FALL, PARTY_BUFF_FEATHER_FALL},
    {SPELL_AIR_PROTECTION_FROM_AIR, PARTY_BUFF_RESIST_AIR},
    {SPELL_AIR_SHIELD, PARTY_BUFF_SHIELD},
    {SPELL_WATER_PROTECTION_FROM_WATER, PARTY_BUFF_RESIST_WATER},
    {SPELL_WATER_WATER_WALK, PARTY_BUFF_WATER_WALK},
    {SPELL_EARTH_PROTECTION_FROM_EARTH, PARTY_BUFF_RESIST_EARTH},
    {SPELL_EARTH_STONESKIN, PARTY_BUFF_STONE_SKIN},
}};

// Schools whose Grandmaster the native Lich form is asserted to reach in MM8SpellMasteryConsumers. Each is checked
// again here through maxSkillMastery before it is used.
static constexpr std::array<MagicSchool, 5> kLichSchools = {
    MAGIC_SCHOOL_FIRE, MAGIC_SCHOOL_AIR, MAGIC_SCHOOL_WATER, MAGIC_SCHOOL_EARTH, MAGIC_SCHOOL_DARK};

static int nativeFee(SpellId spell, Mastery mastery) {
    const auto native = mm8::nativeSpellNumber(spell);
    if (!native)
        throw Exception("Quick candidate {} has no MM8 spell number", std::to_underlying(spell));
    const int rank = std::to_underlying(mastery);
    const uint32_t address = 0x4F6860 + 20 * static_cast<uint32_t>(*native) + 2 * static_cast<uint32_t>(rank - 1);
    return mm8::executable().i16(address);
}

GAME_TEST(MM8QuickSpellMasteryInput, ConfiguredQuickKeyChargesTheQuickSpellsOwnSchoolAgainstContrastingSchoolsFromOneGame) {
    ASSERT_NO_FATAL_FAILURE(rt::caster(game)); // Ordinary Necromancer creation plus the existing declared legal Lich form.
    auto &hero = pParty->pCharacters[0];
    ASSERT_FALSE(engine->config->debug.AllMagic.value());
    ASSERT_EQ(hero.uQuickSpell, SPELL_NONE);

    struct Choice {
        QuickCandidate candidate;
        Mastery expensive;
        Mastery cheap;
        int expensiveFee;
        int cheapFee;
    };
    std::optional<Choice> choice;
    int examined = 0, flat = 0;
    for (const auto &candidate : kQuickCandidates) {
        const Skill own = skillForSpell(candidate.spell);
        const Mastery top = hero.maxSkillMastery(own);
        if (top < MASTERY_NOVICE)
            continue;
        ++examined;
        std::optional<Mastery> expensive, cheap;
        for (int rank = std::to_underlying(MASTERY_NOVICE); rank <= std::to_underlying(top); ++rank) {
            const auto mastery = static_cast<Mastery>(rank);
            const int fee = nativeFee(candidate.spell, mastery);
            EXPECT_EQ(pSpellDatas[candidate.spell].mana_per_skill[mastery], fee); // Production decode agrees with the oracle.
            if (!expensive || fee > nativeFee(candidate.spell, *expensive))
                expensive = mastery;
            if (!cheap || fee < nativeFee(candidate.spell, *cheap))
                cheap = mastery;
        }
        const int high = nativeFee(candidate.spell, *expensive);
        const int low = nativeFee(candidate.spell, *cheap);
        if (high == low) {
            ++flat;
            continue;
        }
        choice = Choice{candidate, *expensive, *cheap, high, low};
        break;
    }
    testing::Test::RecordProperty("quick_candidates_examined", examined);
    testing::Test::RecordProperty("quick_candidates_flat_native_fee", flat);
    if (!choice)
        GTEST_SKIP() << "Finite absence: no legal no-target Fire/Air/Water/Earth party-buff quick candidate has a "
                        "rank-dependent native fee, so a wrong-school mastery counterexample is not meaningful here.";

    const SpellId spell = choice->candidate.spell;
    const PartyBuff buff = choice->candidate.buff;
    const Skill ownSkill = skillForSpell(spell);
    const int native = *mm8::nativeSpellNumber(spell);
    const int ownPage = (native - 1) / 11;
    testing::Test::RecordProperty("quick_native_spell", native);
    testing::Test::RecordProperty("quick_expensive_mastery", std::to_underlying(choice->expensive));
    testing::Test::RecordProperty("quick_cheap_mastery", std::to_underlying(choice->cheap));
    testing::Test::RecordProperty("quick_expensive_fee", choice->expensiveFee);
    testing::Test::RecordProperty("quick_cheap_fee", choice->cheapFee);
    ASSERT_GT(choice->expensiveFee, choice->cheapFee);
    ASSERT_GE(choice->cheapFee, 0);
    ASSERT_GE(hero.GetMaxMana(), choice->expensiveFee);

    // Every other Lich school that legally reaches both masteries carries the contrasting mastery.
    const Mastery needed = std::max(choice->expensive, choice->cheap);
    std::vector<MagicSchool> contrasts;
    for (MagicSchool school : kLichSchools)
        if (skillForMagicSchool(school) != ownSkill && hero.maxSkillMastery(skillForMagicSchool(school)) >= needed)
            contrasts.push_back(school);
    ASSERT_FALSE(contrasts.empty());
    testing::Test::RecordProperty("quick_contrasting_schools", static_cast<int>(contrasts.size()));
    const int contrastPage = std::to_underlying(contrasts.front()); // Remembered book page also points at a contrast.
    ASSERT_NE(contrastPage, ownPage);

    const auto configure = [&](Mastery own, Mastery contrast) {
        // Declared class-legal rank fixtures. Real learning and teacher acquisition have separate catalogue witnesses.
        hero.setSkillValue(ownSkill, CombinedSkillValue(10, own));
        for (MagicSchool school : contrasts)
            hero.setSkillValue(skillForMagicSchool(school), CombinedSkillValue(10, contrast));
        ASSERT_EQ(hero.getActualSkillValue(ownSkill).mastery(), own);
        for (MagicSchool school : contrasts)
            ASSERT_EQ(hero.getActualSkillValue(skillForMagicSchool(school)).mastery(), contrast);
    };

    // Install through ordinary book input, then leave the book on a contrasting school's page.
    ASSERT_NO_FATAL_FAILURE(configure(choice->expensive, choice->cheap));
    hero.setSpellKnown(spell); // Declared known-spell prerequisite; the 111-spell catalogue owns actual learning.
    ASSERT_NO_FATAL_FAILURE(rt::wait(game));
    ASSERT_NO_FATAL_FAILURE(rt::selected(0));
    const int manaBeforeInstall = hero.mana;
    game.pressGuiButton("Game_CastSpell");
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_SPELL_BOOK);
    game.pressGuiButton(fmt::format("SpellBook_School{}", ownPage));
    game.tick();
    ASSERT_EQ(hero.mm8SpellbookPage, ownPage);
    game.pressGuiButton(fmt::format("SpellBook_Spell{}", (native - 1) % 11)); // One click selects; it does not cast.
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_SPELL_BOOK);
    game.pressGuiButton("SpellBook_SetQuickSpell");
    game.tick();
    ASSERT_EQ(hero.uQuickSpell, spell);
    game.pressGuiButton(fmt::format("SpellBook_School{}", contrastPage));
    game.tick();
    ASSERT_EQ(hero.mm8SpellbookPage, contrastPage);
    ASSERT_EQ(hero.uQuickSpell, spell);
    game.pressGuiButton("SpellBook_Exit");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_EQ(hero.mana, manaBeforeInstall);

    int rows = 0, discriminating = 0;
    auto messages = tapes.uiMessages(); // Register once; compare only messages appended by the current input row.
    const auto press = [&](int mana, int ownFee, bool admit, bool counterexample) {
        SCOPED_TRACE(fmt::format("mana{} ownFee{} admit{}", mana, ownFee, admit));
        ASSERT_NO_FATAL_FAILURE(rt::wait(game)); // Natural recovery expiry after the previous cast or fallback attack.
        ASSERT_NO_FATAL_FAILURE(rt::selected(0));
        ASSERT_EQ(current_screen_type, SCREEN_GAME);
        pParty->pPartyBuffs[buff] = SpellBuff{}; // Declared absent effect so commitment is observable.
        hero.mana = mana; // Declared SP endpoint fixture.
        gameTimer->setPaused(false); // Paused input deliberately ignores the gameplay quick key.
        auto mp = charTapes.mp(0);
        auto quick = charTapes.quickSpell(0);
        auto effect = tapes.custom([buff] { return pParty->pPartyBuffs[buff].Active(); });
        test.startTaping();
        game.tick(); // Drain an empty baseline frame before taking the per-row message offset.
        const size_t messageOffset = messages.flatten().size();
        game.pressAndReleaseKey(PlatformKey::KEY_S); // Actual configured quick-cast key, never the spell helper.
        game.tick(2); // Admission queues the cast for the next frame.
        test.stopTaping();
        auto rowMessages = messages.flatten();
        rowMessages.erase(rowMessages.begin(), rowMessages.begin() + messageOffset);
        if (admit) {
            EXPECT_CONTAINS(rowMessages, UIMSG_CastQuickSpell);
            EXPECT_MISSES(rowMessages, UIMSG_Attack);
            EXPECT_EQ(hero.mana, mana - ownFee); // Own-school fee is the only debit.
            EXPECT_TRUE(effect.back());
        } else {
            EXPECT_CONTAINS(rowMessages, UIMSG_Attack); // Native insufficient-SP fallback.
            EXPECT_MISSES(rowMessages, UIMSG_CastQuickSpell);
            EXPECT_EQ(mp, tape(mana));
            EXPECT_EQ(effect, tape(false));
        }
        EXPECT_EQ(quick, tape(spell));
        EXPECT_EQ(hero.mm8SpellbookPage, contrastPage);
        EXPECT_TRUE(hero.knowsSpell(spell));
        ++rows;
        if (counterexample)
            ++discriminating;
    };

    // Expensive own school, cheaper contrasting schools: own fee minus one must fall back, since a contrasting fee
    // would admit it. Own exact fee is the paired admission control.
    ASSERT_NO_FATAL_FAILURE(configure(choice->expensive, choice->cheap));
    ASSERT_NO_FATAL_FAILURE(press(choice->expensiveFee - 1, choice->expensiveFee, false, true));
    ASSERT_NO_FATAL_FAILURE(press(choice->expensiveFee, choice->expensiveFee, true, false));

    // Cheap own school, more expensive contrasting schools: own exact fee must admit, since a contrasting fee would
    // refuse it. Own fee minus one is the paired refusal control when that endpoint exists.
    ASSERT_NO_FATAL_FAILURE(configure(choice->cheap, choice->expensive));
    if (choice->cheapFee > 0)
        ASSERT_NO_FATAL_FAILURE(press(choice->cheapFee - 1, choice->cheapFee, false, false));
    ASSERT_NO_FATAL_FAILURE(press(choice->cheapFee, choice->cheapFee, true, true));

    EXPECT_EQ(discriminating, 2);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_quick_key_admission_rows", rows);
    testing::Test::RecordProperty("wrong_school_counterexample_rows", discriminating);
}

// Separate local source-only followup: a modified provider makes the mastery association discriminating even if
// every selected native quick-buff fee is flat. The earlier native-fee candidate above is preserved unchanged.
GAME_TEST(MM8QuickSpellMasteryInput, ModifiedNumericRulesOwnerQuickKeyUsesOwnSchoolAtBothManaEndpointsFromOneGame) {
    ASSERT_NO_FATAL_FAILURE(rt::caster(game)); // Ordinary Necromancer creation plus the existing declared legal Lich form.
    auto &hero = pParty->pCharacters[0];
    ASSERT_FALSE(engine->config->debug.AllMagic.value());
    ASSERT_EQ(hero.uQuickSpell, SPELL_NONE);

    struct Choice {
        QuickCandidate candidate;
        Mastery expensive;
        Mastery cheap;
        int expensiveFee;
        int cheapFee;
    };
    // Declared modified numeric-provider prerequisite, not a naturally varying native fee claim. Feed the whole
    // valid source-backed rule owner through the production loader, changing only Torch Light's four mana fields.
    // Keep every cost nonnegative and int16-representable. Restore the complete runtime owner, including every
    // other spell, rather than merely restoring the selected row or reloading assumed original defaults.
    const auto previousSpellDataOwner = pSpellDatas;
    MM_AT_SCOPE_EXIT(pSpellDatas = previousSpellDataOwner);
    auto numericProvider = mm8::decodeSpellRules(mm8::executable());
    const auto modifiedNative = mm8::nativeSpellNumber(SPELL_FIRE_TORCH_LIGHT);
    ASSERT_TRUE(modifiedNative);
    numericProvider[*modifiedNative].mana = {13, 7, 5, 3};
    for (const auto &rule : numericProvider) {
        for (int mana : rule.mana) {
            ASSERT_GE(mana, 0);
            ASSERT_LE(mana, 32767);
        }
        for (int recovery : rule.recovery)
            ASSERT_GE(recovery, 0);
    }
    mm8::loadSpellRules(numericProvider);
    ASSERT_EQ(pSpellDatas[SPELL_FIRE_TORCH_LIGHT].mana_per_skill[MASTERY_NOVICE], 13);
    ASSERT_EQ(pSpellDatas[SPELL_FIRE_TORCH_LIGHT].mana_per_skill[MASTERY_GRANDMASTER], 3);
    testing::Test::RecordProperty("fee_provider_prerequisite", "modified-valid-numeric-owner-through-production-loader");
    const std::optional<Choice> choice = Choice{kQuickCandidates[0], MASTERY_NOVICE, MASTERY_GRANDMASTER, 13, 3};

    const SpellId spell = choice->candidate.spell;
    const PartyBuff buff = choice->candidate.buff;
    const Skill ownSkill = skillForSpell(spell);
    const int native = *mm8::nativeSpellNumber(spell);
    const int ownPage = (native - 1) / 11;
    testing::Test::RecordProperty("modified_provider_quick_native_spell", native);
    testing::Test::RecordProperty("quick_expensive_mastery", std::to_underlying(choice->expensive));
    testing::Test::RecordProperty("quick_cheap_mastery", std::to_underlying(choice->cheap));
    testing::Test::RecordProperty("quick_expensive_fee", choice->expensiveFee);
    testing::Test::RecordProperty("quick_cheap_fee", choice->cheapFee);
    ASSERT_GT(choice->expensiveFee, choice->cheapFee);
    ASSERT_GE(choice->cheapFee, 0);
    ASSERT_GE(hero.GetMaxMana(), choice->expensiveFee);

    // Every other Lich school that legally reaches both masteries carries the contrasting mastery.
    const Mastery needed = std::max(choice->expensive, choice->cheap);
    std::vector<MagicSchool> contrasts;
    for (MagicSchool school : kLichSchools)
        if (skillForMagicSchool(school) != ownSkill && hero.maxSkillMastery(skillForMagicSchool(school)) >= needed)
            contrasts.push_back(school);
    ASSERT_FALSE(contrasts.empty());
    testing::Test::RecordProperty("quick_contrasting_schools", static_cast<int>(contrasts.size()));
    const int contrastPage = std::to_underlying(contrasts.front()); // Remembered book page also points at a contrast.
    ASSERT_NE(contrastPage, ownPage);

    const auto configure = [&](Mastery own, Mastery contrast) {
        // Declared class-legal rank fixtures. Real learning and teacher acquisition have separate catalogue witnesses.
        hero.setSkillValue(ownSkill, CombinedSkillValue(10, own));
        for (MagicSchool school : contrasts)
            hero.setSkillValue(skillForMagicSchool(school), CombinedSkillValue(10, contrast));
        ASSERT_EQ(hero.getActualSkillValue(ownSkill).mastery(), own);
        for (MagicSchool school : contrasts)
            ASSERT_EQ(hero.getActualSkillValue(skillForMagicSchool(school)).mastery(), contrast);
    };

    // Install through ordinary book input, then leave the book on a contrasting school's page.
    ASSERT_NO_FATAL_FAILURE(configure(choice->expensive, choice->cheap));
    hero.setSpellKnown(spell); // Declared known-spell prerequisite; the 111-spell catalogue owns actual learning.
    ASSERT_NO_FATAL_FAILURE(rt::wait(game));
    ASSERT_NO_FATAL_FAILURE(rt::selected(0));
    const int manaBeforeInstall = hero.mana;
    game.pressGuiButton("Game_CastSpell");
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_SPELL_BOOK);
    game.pressGuiButton(fmt::format("SpellBook_School{}", ownPage));
    game.tick();
    ASSERT_EQ(hero.mm8SpellbookPage, ownPage);
    game.pressGuiButton(fmt::format("SpellBook_Spell{}", (native - 1) % 11)); // One click selects; it does not cast.
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_SPELL_BOOK);
    game.pressGuiButton("SpellBook_SetQuickSpell");
    game.tick();
    ASSERT_EQ(hero.uQuickSpell, spell);
    game.pressGuiButton(fmt::format("SpellBook_School{}", contrastPage));
    game.tick();
    ASSERT_EQ(hero.mm8SpellbookPage, contrastPage);
    ASSERT_EQ(hero.uQuickSpell, spell);
    game.pressGuiButton("SpellBook_Exit");
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_EQ(hero.mana, manaBeforeInstall);

    int rows = 0, discriminating = 0;
    auto messages = tapes.uiMessages(); // Register once; compare only messages appended by the current input row.
    const auto press = [&](int mana, int ownFee, bool admit, bool counterexample) {
        SCOPED_TRACE(fmt::format("mana{} ownFee{} admit{}", mana, ownFee, admit));
        ASSERT_NO_FATAL_FAILURE(rt::wait(game)); // Natural recovery expiry after the previous cast or fallback attack.
        ASSERT_NO_FATAL_FAILURE(rt::selected(0));
        ASSERT_EQ(current_screen_type, SCREEN_GAME);
        pParty->pPartyBuffs[buff] = SpellBuff{}; // Declared absent effect so commitment is observable.
        hero.mana = mana; // Declared SP endpoint fixture.
        gameTimer->setPaused(false); // Paused input deliberately ignores the gameplay quick key.
        auto mp = charTapes.mp(0);
        auto quick = charTapes.quickSpell(0);
        auto effect = tapes.custom([buff] { return pParty->pPartyBuffs[buff].Active(); });
        test.startTaping();
        game.tick(); // Drain an empty baseline frame before taking the per-row message offset.
        const size_t messageOffset = messages.flatten().size();
        game.pressAndReleaseKey(PlatformKey::KEY_S); // Actual configured quick-cast key, never the spell helper.
        game.tick(2); // Admission queues the cast for the next frame.
        test.stopTaping();
        auto rowMessages = messages.flatten();
        rowMessages.erase(rowMessages.begin(), rowMessages.begin() + messageOffset);
        if (admit) {
            EXPECT_CONTAINS(rowMessages, UIMSG_CastQuickSpell);
            EXPECT_MISSES(rowMessages, UIMSG_Attack);
            EXPECT_EQ(hero.mana, mana - ownFee); // Own-school fee is the only debit.
            EXPECT_TRUE(effect.back());
        } else {
            EXPECT_CONTAINS(rowMessages, UIMSG_Attack); // Native insufficient-SP fallback.
            EXPECT_MISSES(rowMessages, UIMSG_CastQuickSpell);
            EXPECT_EQ(mp, tape(mana));
            EXPECT_EQ(effect, tape(false));
        }
        EXPECT_EQ(quick, tape(spell));
        EXPECT_EQ(hero.mm8SpellbookPage, contrastPage);
        EXPECT_TRUE(hero.knowsSpell(spell));
        ++rows;
        if (counterexample)
            ++discriminating;
    };

    // Expensive own school, cheaper contrasting schools: own fee minus one must fall back, since a contrasting fee
    // would admit it. Own exact fee is the paired admission control.
    ASSERT_NO_FATAL_FAILURE(configure(choice->expensive, choice->cheap));
    ASSERT_NO_FATAL_FAILURE(press(choice->expensiveFee - 1, choice->expensiveFee, false, true));
    ASSERT_NO_FATAL_FAILURE(press(choice->expensiveFee, choice->expensiveFee, true, false));

    // Cheap own school, more expensive contrasting schools: own exact fee must admit, since a contrasting fee would
    // refuse it. Own fee minus one is the paired refusal control when that endpoint exists.
    ASSERT_NO_FATAL_FAILURE(configure(choice->cheap, choice->expensive));
    if (choice->cheapFee > 0)
        ASSERT_NO_FATAL_FAILURE(press(choice->cheapFee - 1, choice->cheapFee, false, false));
    ASSERT_NO_FATAL_FAILURE(press(choice->cheapFee, choice->cheapFee, true, true));

    EXPECT_EQ(discriminating, 2);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_quick_key_admission_rows", rows);
    testing::Test::RecordProperty("wrong_school_counterexample_rows", discriminating);
}
