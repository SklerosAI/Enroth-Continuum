#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <span>
#include <string_view>
#include <vector>

#include "Engine/Graphics/Vis.h"
#include "Engine/MM8/MM8WorldSource.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Snapshots/EntitySnapshots.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Tables/MapTable.h"
#include "GUI/GUIButton.h"
#include "GUI/UI/ItemGrid.h"
#include "GUI/UI/UISpell.h"
#include "MM8CampaignActionLedger.h"
#include "MM8FortuneTestHelpers.h"
#include "MM8ProfileTestHelpers.h"
#include "Testing/Game/GameTest.h"
#include "Utility/Math/TrigLut.h"

namespace world_control_test {
// Aim through the native ray picker. A corpse retains its standing height while its art is near the floor,
// beyond pointMouseAtActor's narrow center probe. No source/actor/target state is substituted.
void pointAtPhysicalActor(EngineController &game, int actor) {
    try {
        game.pointMouseAtActor(actor);
        return;
    } catch (const Exception &) {
        // Try visible physical pixels inside the actual viewport before refusing this declared scene fixture.
    }
    const auto viewport = std::ranges::find(pPrimaryWindow->vButtons, "Game_Viewport", &GUIButton::id);
    ASSERT_NE(viewport, pPrimaryWindow->vButtons.end());
    const Recti rect = (*viewport)->rect;
    for (int y = rect.y + rect.h - 3; y >= rect.y; y -= 4) {
        for (int x = rect.x + 2; x < rect.x + rect.w; x += 4) {
            const auto picked = engine->PickMouse(engine->config->gameplay.RangedAttackDepth.value(), x, y, &vis_anything_filter, &vis_face_filter);
            if (picked.pid != Pid::actor(actor))
                continue;
            game.moveMouse({x, y});
            game.tick();  // Publish the real queued mouse move before confirming its native ray.
            if (engine->PickMouseForTargeting().pid == Pid::actor(actor))
                return;
        }
    }
    throw Exception("Native physical viewport has no pickable pixel for actor {} in state {} at ({},{},{})", actor, std::to_underlying(pActors[actor].aiState), pActors[actor].pos.x,
                    pActors[actor].pos.y, pActors[actor].pos.z);
}

struct Scenario {
    std::string_view name;
    Class clazz;
    Skill school;
    SpellId spell;
    ActorBuff buff;
};
constexpr std::array scenarios = {
    Scenario{"slow", CLASS_MM8_LICH, SKILL_EARTH, SPELL_EARTH_SLOW, ACTOR_BUFF_SLOWED},
    Scenario{"charm", CLASS_MM8_PRIEST_OF_LIGHT, SKILL_MIND, SPELL_MIND_CHARM, ACTOR_BUFF_CHARM},
    Scenario{"berserk", CLASS_MM8_PRIEST_OF_LIGHT, SKILL_MIND, SPELL_MIND_BERSERK, ACTOR_BUFF_BERSERK},
    Scenario{"enslave", CLASS_MM8_PRIEST_OF_LIGHT, SKILL_MIND, SPELL_MIND_ENSLAVE, ACTOR_BUFF_ENSLAVED},
    Scenario{"paralyze", CLASS_MM8_PRIEST_OF_LIGHT, SKILL_LIGHT, SPELL_LIGHT_PARALYZE, ACTOR_BUFF_PARALYZED},
};
constexpr size_t casterRoster = 28;
constexpr uint32_t targetGroup = 250701;
constexpr uint32_t secondGroup = 250702;
constexpr int targetHealth = 500;

ItemId sword(int ordinal) {
    for (int native = 1; native <= 151; ++native) {
        Item item(static_cast<ItemId>(native));
        if (item.type() == ITEM_TYPE_SINGLE_HANDED && item.skill() == SKILL_SWORD && --ordinal == 0)
            return item.itemId;
    }
    throw Exception("No native sword for encounter fixture");
}
constexpr std::array<size_t, 5> initialOrder = {0, 7, 11, 49, casterRoster};
constexpr std::array<size_t, 4> compactedOrder = {0, 11, 49, casterRoster};

const Scenario &scenario() {
    const char *selected = std::getenv("MM8_WORLD_CONTROL_SCENARIO");
    if (!selected)
        throw Exception("An exact private MM8_WORLD_CONTROL_SCENARIO is required");
    const auto found = std::ranges::find(scenarios, std::string_view(selected), &Scenario::name);
    if (found == scenarios.end())
        throw Exception("Unknown world-control scenario");
    return *found;
}

void credit(int offset, std::string_view detail) {
    const int index = int(&scenario() - scenarios.data());
    if (!::testing::Test::HasFailure())
        campaign250::record(181 + 5 * index + offset, detail);
}

int target() {
    const auto found = std::ranges::find(pActors, targetGroup, &Actor::group);
    if (found == pActors.end())
        throw Exception("Retained world-control encounter is missing");
    return found->id;
}

void expectOrder(std::span<const size_t> expected) {
    ASSERT_EQ(pParty->pCharacters.size(), expected.size());
    for (size_t slot = 0; slot < expected.size(); ++slot)
        EXPECT_EQ(pParty->pCharacters.rosterIdAt(slot), expected[slot]);
}

void recover(EngineController &game) {
    for (int frame = 0; frame < 1000 && pParty->pCharacters.rosterAt(casterRoster).timeToRecovery > 0_ticks; ++frame)
        game.tick();
    ASSERT_EQ(pParty->pCharacters.rosterAt(casterRoster).timeToRecovery, 0_ticks);
}

void createFixture(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    engine->config->debug.NoActors.setValue(true);
    game.teleportTo(pMapTable->GetMapInfo("pbp.odm"), {13858, -19595, 1}, 90);
    engine->config->debug.NoActors.setValue(false);
    engine->config->debug.NoDamage.setValue(false);
    engine->config->gameplay.FixMM8InactivePlayersActing.setValue(true);
    // Declared encounter and occupancy prerequisites, never counted as recruitment, progression or travel.
    // A dummy is level1/no-resistance. Real native spellbook targeting/commit and later world state are under test.
    for (Character &body : pParty->pCharacters.roster())
        body.inventory.clear();  // Declared unique-loot encounter fixture, including inactive original bodies.
    for (size_t roster : initialOrder) {
        auto &body = pParty->pCharacters.rosterAt(roster);
        body.inventory.clear();
        body.conditions.resetAll();
        body.pCharacterBuffs.fill(SpellBuff{});
        body.mm8CharacterBuffs.fill(SpellBuff{});
        body.setSkillValue(SKILL_REGENERATION, CombinedSkillValue::none());
        body.setSkillValue(SKILL_LEARNING, CombinedSkillValue::none());
        body.health = 10000;
        body.mana = roster == casterRoster ? 1000 : 17;
        body.timeToRecovery = 0_ticks;
    }
    auto &fighter = pParty->pCharacters.rosterAt(0);
    fighter._stats[ATTRIBUTE_MIGHT] = 200;
    fighter._stats[ATTRIBUTE_ACCURACY] = 200;
    fighter.setSkillValue(SKILL_SWORD, CombinedSkillValue(1, MASTERY_NOVICE));
    Item weapon;
    mm8::setItemIdIntoNull(&weapon, sword(1), std::to_underlying(ITEM_IDENTIFIED));
    ASSERT_TRUE(fighter.inventory.tryEquip(ITEM_SLOT_MAIN_HAND, weapon, {weapon.itemId, mm8::liveInventoryContext().definition(weapon.itemId).footprint}));
    auto &recipient = pParty->pCharacters.rosterAt(49);
    recipient.classType = CLASS_MM8_KNIGHT;
    recipient.mm8ClassForm.reset();
    recipient.uCurrentFace = recipient.uPrevFace = fighter.uCurrentFace;
    recipient.uVoiceID = recipient.uPrevVoiceID = fighter.uVoiceID;
    recipient.uSex = fighter.uSex;
    recipient.mm8Appearance.reset();
    recipient.mm8PreviousAppearance.reset();
    recipient._stats[ATTRIBUTE_MIGHT] = 200;
    recipient._stats[ATTRIBUTE_ACCURACY] = 200;
    recipient.setSkillValue(SKILL_SWORD, CombinedSkillValue(1, MASTERY_NOVICE));
    auto &damageCaster = pParty->pCharacters.rosterAt(11);
    damageCaster.classType = CLASS_MM8_LICH;
    damageCaster.mm8ClassForm.reset();
    damageCaster.setSkillValue(SKILL_FIRE, CombinedSkillValue(10, MASTERY_GRANDMASTER));
    damageCaster.setSpellKnown(SPELL_FIRE_FIRE_BOLT);
    damageCaster.mana = 1000;
    auto &caster = pParty->pCharacters.rosterAt(casterRoster);
    caster.classType = scenario().clazz;
    caster.mm8ClassForm.reset();
    ASSERT_GE(caster.maxSkillMastery(scenario().school), MASTERY_GRANDMASTER);
    caster.setSkillValue(scenario().school, CombinedSkillValue(10, MASTERY_GRANDMASTER));
    caster.setSpellKnown(scenario().spell);
    pParty->pCharacters.setActiveRosterIds(initialOrder);
    pParty->setActiveCharacterIndex(0);
    GameUI_LoadPlayerPortraitsAndVoices();
    const Vec3f facing(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    auto *actor = game.spawnMonster(pParty->pos + facing * 600, static_cast<MonsterId>(4), SPAWN_DUMMY);
    actor->group = targetGroup;  // Persistent identity witness; not an actor index substituted after reload.
    actor->hp = actor->monsterInfo.hp = targetHealth;
    actor->carriedItemId = sword(2);
    actor->monsterInfo.goldDiceRolls = actor->monsterInfo.goldDiceSides = 0;
    actor->monsterInfo.treasureDropChance = 0;
    for (Item &item : actor->items)
        item.Reset();
    actor->monsterInfo.aiType = MONSTER_AI_WIMP;
    game.tick();
    ASSERT_FALSE(engine->config->debug.AllMagic.value());
    ASSERT_FALSE(engine->config->debug.NoActors.value());
    ASSERT_FALSE(engine->config->debug.NoDamage.value());
}

void cast(EngineController &game) {
    ASSERT_NO_FATAL_FAILURE(recover(game));
    const auto slot = pParty->pCharacters.activeIndexForRoster(casterRoster);
    ASSERT_TRUE(slot);
    game.castSpell(*slot, scenario().spell);
    game.tick();  // The normal confirmation queues the targeted window before actor picking is admitted.
    ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
    game.pointMouseAtActor(target());
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick(2);  // Target closure queues the ordinary spell effect for the following frame.
    ASSERT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
}

void expectFrozenActor(const MM8StagedSession &saved) {
    ASSERT_NE(saved.outdoorDelta(), nullptr);
    const auto &actors = saved.outdoorDelta()->actors;
    const auto found = std::ranges::find(actors, targetGroup, &Actor_MM7::group);
    ASSERT_NE(found, actors.end());
    const auto &buff = found->buffs[std::to_underlying(scenario().buff) - 1];
    const auto &live = pActors[target()].buffs[scenario().buff];
    EXPECT_EQ(live.expireTime.ticks(), int64_t(buff.expireTime));
    EXPECT_EQ(live.power, buff.power);
    EXPECT_EQ(std::to_underlying(live.skillMastery), buff.skillMastery);
    EXPECT_EQ(pActors[target()].hp, found->hp);
    EXPECT_TRUE(live.Active());
}
}  // namespace world_control_test

GAME_TEST(MM8WorldControlProfile, DISABLED_WriteProfile) {
    namespace wc = world_control_test;
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_NO_FATAL_FAILURE(wc::createFixture(game));
    const auto s = wc::scenario();
    auto mana = tapes.custom([] { return pParty->pCharacters.rosterAt(wc::casterRoster).mana; });
    auto activeEffect = tapes.custom([&] { return pActors[wc::target()].buffs[s.buff].Active(); });
    auto inactiveMana = tapes.custom([] { return pParty->pCharacters.rosterAt(1).mana; });
    auto health = actorTapes.hp(wc::target());
    test.startTaping();
    game.tick();
    // W1: cancel the fifth caster's actual learned target picker without paying or publishing an effect.
    game.castSpell(4, s.spell);
    game.tick();
    ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
    EXPECT_EQ(mana, tape(1000));
    EXPECT_EQ(activeEffect, tape(false));
    wc::credit(0, "fifth retained learned actor-target cast cancelled before debit/effect");
    // W2: commit the same real target picker, charging exactly the retained fifth body.
    ASSERT_NO_FATAL_FAILURE(wc::cast(game));
    const int cost = pSpellDatas[s.spell].mana_per_skill[MASTERY_GRANDMASTER];
    EXPECT_EQ(mana, tape(1000, 1000 - cost));
    EXPECT_EQ(activeEffect, tape(false, true));
    EXPECT_EQ(health, tape(wc::targetHealth));
    EXPECT_EQ(inactiveMana, tape(inactiveMana.front()));
    test.stopTaping();
    wc::credit(1, "fifth retained learned book cast committed with exact owner debit and actor control");
    // W3: dismiss a preceding body through the record UI. The learned owner shifts fifth->fourth.
    game.goToInventory(1);
    game.pressGuiButton("CharacterWindow_Dismiss");
    game.tick();
    ASSERT_EQ(pParty->pCharacters.size(), 5u);
    game.pressGuiButton("CharacterWindow_Dismiss");
    game.tick();
    ASSERT_NO_FATAL_FAILURE(wc::expectOrder(wc::compactedOrder));
    EXPECT_FALSE(pParty->pCharacters.activeIndexForRoster(7));
    EXPECT_EQ(pParty->pCharacters.rosterAt(wc::casterRoster).mana, 1000 - cost);
    game.goToGame();
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, true));
    const auto saved = fortune_test::saved("save000.mm8");
    ASSERT_NO_FATAL_FAILURE(wc::expectFrozenActor(*saved));
    wc::credit(2, "record-UI dismissal compacts control-spell owner fifth to fourth and manual save preserves result");
}

GAME_TEST(MM8WorldControlProfile, DISABLED_ContinueProfile) {
    namespace wc = world_control_test;
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto saved = fortune_test::saved("save000.mm8");
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "save000.mm8", *saved));
    ASSERT_NO_FATAL_FAILURE(wc::expectOrder(wc::compactedOrder));
    ASSERT_NO_FATAL_FAILURE(wc::expectFrozenActor(*saved));
    // W4: independently cancel the compacted fourth body's target picker after an ordinary fresh-process load.
    // This avoids assuming a native clear/preserve policy for GM Charm across map departure.
    ASSERT_NO_FATAL_FAILURE(wc::recover(game));
    auto cancelledMana = tapes.custom([] { return pParty->pCharacters.rosterAt(wc::casterRoster).mana; });
    auto cancelledEffect = tapes.custom([] { return pActors[wc::target()].buffs[wc::scenario().buff].expireTime; });
    auto cancelledHP = actorTapes.hp(wc::target());
    test.startTaping();
    game.tick();
    game.castSpell(*pParty->pCharacters.activeIndexForRoster(wc::casterRoster), wc::scenario().spell);
    game.tick();
    ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
    EXPECT_EQ(cancelledMana, tape(saved->party().pCharacters.rosterAt(wc::casterRoster).mana));
    EXPECT_EQ(cancelledEffect, tape(cancelledEffect.front()));
    EXPECT_EQ(cancelledHP, tape(wc::targetHealth));
    wc::credit(3, "fresh-loaded compacted fourth retained owner cancels target picker without debit or existing-effect mutation");
    test.stopTaping();
    // W5: a fresh-process compacted fourth body recasts through its book; no successor/inactive debit.
    const auto s = wc::scenario();
    const int before = pParty->pCharacters.rosterAt(wc::casterRoster).mana;
    const auto expiry = pActors[wc::target()].buffs[s.buff].expireTime;
    auto mana = tapes.custom([] { return pParty->pCharacters.rosterAt(wc::casterRoster).mana; });
    auto dormant = tapes.custom([] { return pParty->pCharacters.rosterAt(7).mana; });
    auto expiration = tapes.custom([&] { return pActors[wc::target()].buffs[s.buff].expireTime; });
    test.startTaping();
    game.tick();
    ASSERT_NO_FATAL_FAILURE(wc::cast(game));
    EXPECT_EQ(mana, tape(before, before - pSpellDatas[s.spell].mana_per_skill[MASTERY_GRANDMASTER]));
    EXPECT_EQ(dormant, tape(dormant.front()));
    EXPECT_GT(expiration.back(), expiry);
    test.stopTaping();
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, false));
    const auto next = fortune_test::saved("save000.mm8");
    ASSERT_NO_FATAL_FAILURE(wc::expectFrozenActor(*next));
    wc::credit(4, "fresh-process compacted owner recasts and resaves actor control with exact retained debit");
}

GAME_TEST(MM8WorldControlProfile, DISABLED_VerifyRetainedProfile) {
    namespace wc = world_control_test;
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto saved = fortune_test::saved("save000.mm8");
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "save000.mm8", *saved));
    ASSERT_NO_FATAL_FAILURE(wc::expectOrder(wc::compactedOrder));
    ASSERT_NO_FATAL_FAILURE(wc::expectFrozenActor(*saved));
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
}

namespace world_control_test {
void followCredit(int offset, std::string_view detail) {
    const int index = int(&scenario() - scenarios.data());
    if (!::testing::Test::HasFailure())
        campaign250::record(206 + 9 * index + offset, detail);
}

std::vector<uint64_t> xp() {
    std::vector<uint64_t> result;
    for (const Character &body : pParty->pCharacters.roster())
        result.push_back(body.experience);
    return result;
}

int trophyCount() {
    int result = pParty->pPickedItem.itemId == sword(2);
    for (const Character &body : pParty->pCharacters.roster())
        for (const auto entry : body.inventory.entries())
            result += entry->itemId == sword(2);
    return result;
}

void select(EngineController &game, size_t roster) {
    game.goToGame();
    const auto slot = pParty->pCharacters.activeIndexForRoster(roster);
    ASSERT_TRUE(slot);
    if (!pParty->hasActiveCharacter() || pParty->activeCharacterIndex() != *slot) {
        game.pressAndReleaseKey(static_cast<PlatformKey>(std::to_underlying(PlatformKey::KEY_DIGIT_1) + *slot));
        game.tick();
    }
    ASSERT_TRUE(pParty->hasActiveCharacter());
    ASSERT_EQ(pParty->pCharacters.rosterIdAt(pParty->activeCharacterIndex()), roster);
}

void ready(EngineController &game, size_t roster) {
    for (int frame = 0; frame < 1000 && pParty->pCharacters.rosterAt(roster).timeToRecovery > 0_ticks; ++frame)
        game.tick();
    ASSERT_EQ(pParty->pCharacters.rosterAt(roster).timeToRecovery, 0_ticks);
}

void approach(EngineController &game, int actor) {
    // Native-ground geometry prerequisite only. Neither combatant HP, effects nor ownership are edited.
    game.goToGame();
    game.teleportTo(engine->_currentLoadedMapId, pActors[actor].pos - Vec3f(240, 0, 0), 0);
    ASSERT_NO_FATAL_FAILURE(pointAtPhysicalActor(game, actor));
    ASSERT_EQ(engine->PickMouseForTargeting().pid, Pid::actor(actor));
}

void hit(EngineController &game, size_t roster, int actor) {
    ASSERT_NO_FATAL_FAILURE(ready(game, roster));
    ASSERT_NO_FATAL_FAILURE(select(game, roster));
    ASSERT_NO_FATAL_FAILURE(approach(game, actor));
    game.pressAndReleaseKey(PlatformKey::KEY_A);
    game.tick();
}

int second() {
    const auto found = std::ranges::find(pActors, secondGroup, &Actor::group);
    if (found == pActors.end())
        throw Exception("Second retained encounter missing");
    return found->id;
}

void expectTrophyOwner() {
    ASSERT_EQ(trophyCount(), 1);
    const auto weapon = pParty->pCharacters.rosterAt(49).inventory.entry(ITEM_SLOT_MAIN_HAND);
    ASSERT_TRUE(weapon);
    EXPECT_EQ(weapon->itemId, sword(2));
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
}
}  // namespace world_control_test

GAME_TEST(MM8WorldControlProfile, DISABLED_CombatAndLootProfile) {
    namespace wc = world_control_test;
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto saved = fortune_test::saved("save000.mm8");
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "save000.mm8", *saved));
    ASSERT_NO_FATAL_FAILURE(wc::expectFrozenActor(*saved));
    ASSERT_NO_FATAL_FAILURE(wc::expectOrder(wc::compactedOrder));
    ASSERT_EQ(wc::trophyCount(), 0);
    const auto initialXP = wc::xp();
    auto hp = actorTapes.hp(wc::target());
    auto attackerRecovery = tapes.custom([] { return pParty->pCharacters.rosterAt(0).timeToRecovery; });
    auto effect = actorTapes.hasBuff(wc::target(), wc::scenario().buff);
    auto xp = tapes.custom(wc::xp);
    auto dormantMana = tapes.custom([] { return pParty->pCharacters.rosterAt(7).mana; });
    auto gold = tapes.goldWord();
    test.startTaping();
    game.tick();
    // F0: actual melee damages a living controlled target. Charm specifically ends on AI_Pain.
    for (int attempt = 0; attempt < 20 && hp.delta() == 0; ++attempt)
        ASSERT_NO_FATAL_FAILURE(wc::hit(game, 0, wc::target()));
    ASSERT_LT(hp.delta(), 0);
    ASSERT_GT(pActors[wc::target()].hp, 0);
    EXPECT_GT(attackerRecovery.max(), 0_ticks);
    if (wc::scenario().buff == ACTOR_BUFF_CHARM)
        EXPECT_EQ(effect, tape(true, false));
    else
        EXPECT_EQ(effect, tape(true));
    EXPECT_EQ(xp, tape(initialXP));
    EXPECT_EQ(dormantMana, tape(dormantMana.front()));
    wc::followCredit(0, "real melee hit on persisted actor control uses active owner and native pain/control policy");
    test.stopTaping();

    // F1: different retained owner11 produces actual Fire Bolt impact against that already-damaged actor.
    ASSERT_NO_FATAL_FAILURE(wc::ready(game, 11));
    const int fireBefore = pParty->pCharacters.rosterAt(11).mana;
    const int controlBefore = pParty->pCharacters.rosterAt(wc::casterRoster).mana;
    auto fireHP = actorTapes.hp(wc::target());
    auto fireMana = tapes.custom([] { return pParty->pCharacters.rosterAt(11).mana; });
    auto originalMana = tapes.custom([] { return pParty->pCharacters.rosterAt(wc::casterRoster).mana; });
    test.startTaping();
    game.tick();
    game.castSpell(*pParty->pCharacters.activeIndexForRoster(11), SPELL_FIRE_FIRE_BOLT);
    game.tick();
    ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
    game.pointMouseAtActor(wc::target());
    game.pressAndReleaseButton(BUTTON_LEFT);
    for (int frame = 0; frame < 200 && fireHP.delta() == 0; ++frame)
        game.tick();
    ASSERT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
    ASSERT_LT(fireHP.delta(), 0);
    ASSERT_GT(pActors[wc::target()].hp, 0);
    EXPECT_EQ(fireMana, tape(fireBefore, fireBefore - pSpellDatas[SPELL_FIRE_FIRE_BOLT].mana_per_skill[MASTERY_GRANDMASTER]));
    EXPECT_EQ(originalMana, tape(controlBefore));
    EXPECT_GT(pParty->pCharacters.rosterAt(11).timeToRecovery, 0_ticks);
    wc::followCredit(1, "different retained learned caster impacts controlled already-damaged target with exact isolated SP debit");
    test.stopTaping();

    // F2: only real attacks finish the encounter; native death clears every control buff and settles XP once.
    auto dead = actorTapes.aiState(wc::target());
    auto earned = tapes.custom(wc::xp);
    test.startTaping();
    game.tick();
    for (int attempt = 0; attempt < 150 && !pActors[wc::target()].IsNotAlive(); ++attempt)
        ASSERT_NO_FATAL_FAILURE(wc::hit(game, 0, wc::target()));
    for (int frame = 0; frame < 100 && pActors[wc::target()].aiState == Dying; ++frame)
        game.tick();
    ASSERT_EQ(pActors[wc::target()].aiState, Dead);
    EXPECT_CONTAINS(dead, Dying);
    EXPECT_EQ(pActors[wc::target()].hp, 0);
    for (const auto &buff : pActors[wc::target()].buffs)
        EXPECT_FALSE(buff.Active());
    auto expectedXP = initialXP;
    const int share = pMonsterStats->infos[pActors[wc::target()].monsterInfo.id].exp / int(wc::compactedOrder.size());
    ASSERT_GT(share, 0);
    for (size_t roster : wc::compactedOrder)
        expectedXP[roster] += share;  // Every active fixture has no Learning and no incapacitating condition.
    EXPECT_EQ(earned, tape(initialXP, expectedXP));
    wc::followCredit(2, "actual native death clears control and awards one exact occupied-party XP settlement without inactive awards");
    test.stopTaping();

    // F3: held RMB inspects this earned corpse without acquiring its item or replaying its XP.
    ASSERT_NO_FATAL_FAILURE(wc::approach(game, wc::target()));
    const auto corpseName = pActors[wc::target()].GetDisplayName();
    auto text = tapes.allGUIWindowsText();
    auto inspectedCount = tapes.custom(wc::trophyCount);
    auto inspectedXP = tapes.custom(wc::xp);
    auto inspectedGold = tapes.goldWord();
    test.startTaping();
    game.tick();
    game.pressButton(BUTTON_RIGHT);
    game.tick();
    EXPECT_CONTAINS(text.flatten(), corpseName);
    game.releaseButton(BUTTON_RIGHT);
    game.tick();
    EXPECT_EQ(inspectedCount, tape(0));
    EXPECT_EQ(inspectedXP, tape(expectedXP));
    EXPECT_EQ(inspectedGold, tape(inspectedGold.front()));
    wc::followCredit(3, "held earned-corpse inspection shows exact native actor identity without acquiring carried loot or rewards");
    test.stopTaping();

    // F4: carried-ID loot always removes this native source. A real click awards exactly one native sword.
    ASSERT_NO_FATAL_FAILURE(wc::select(game, 0));
    ASSERT_NO_FATAL_FAILURE(wc::approach(game, wc::target()));
    ASSERT_LT(engine->PickMouseForTargeting().depth, engine->config->gameplay.MouseInteractionDepth.value());
    auto acquiredCount = tapes.custom(wc::trophyCount);
    auto acquiredState = actorTapes.aiState(wc::target());
    auto acquisitionGold = tapes.goldWord();
    auto acquisitionXP = tapes.custom(wc::xp);
    test.startTaping();
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick(2);  // The normal picked corpse message owns the loot transfer and source removal.
    EXPECT_EQ(acquiredCount, tape(0, 1));
    EXPECT_EQ(acquiredState, tape(Dead, Removed));
    EXPECT_EQ(acquisitionGold, tape(acquisitionGold.front()));
    EXPECT_EQ(acquisitionXP, tape(expectedXP));
    ASSERT_TRUE(pParty->pCharacters.rosterAt(0).inventory.find(wc::sword(2)));
    EXPECT_EQ(pActors[wc::target()].carriedItemId, ITEM_NULL);
    wc::followCredit(4, "real corpse click transfers one declared native carried sword and removes source without duplicate XP or gold");
    test.stopTaping();

    // F5: grid pickup, actual fourth portrait selection, paperdoll drop transfer sword0->retained49.
    game.goToInventory(0);
    const auto entry = pParty->pCharacters.rosterAt(0).inventory.find(wc::sword(2));
    ASSERT_TRUE(entry);
    const auto rawGrid = ore_test::nativeItem(*entry);
    const Pointi cell = characterInventoryGridOrigin(GameTitle::MM8) + entry.geometry().topLeft() * 32 + Pointi(16, 16);
    game.pressAndReleaseButton(BUTTON_LEFT, cell);
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, wc::sword(2));
    EXPECT_EQ(ore_test::nativeItem(pParty->pPickedItem), rawGrid);
    const auto recipientSlot = pParty->pCharacters.activeIndexForRoster(49);
    ASSERT_TRUE(recipientSlot);
    game.pressAndReleaseKey(static_cast<PlatformKey>(std::to_underlying(PlatformKey::KEY_DIGIT_1) + *recipientSlot));
    game.tick();  // Native portrait input transfers the held item to this body's bag before changing selection.
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    const auto transferred = pParty->pCharacters.rosterAt(49).inventory.find(wc::sword(2));
    ASSERT_TRUE(transferred);
    EXPECT_EQ(ore_test::nativeItem(*transferred), rawGrid);
    game.goToInventory(*recipientSlot);
    const Pointi transferredCell = characterInventoryGridOrigin(GameTitle::MM8) + transferred.geometry().topLeft() * 32 + Pointi(16, 16);
    game.pressAndReleaseButton(BUTTON_LEFT, transferredCell);
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, wc::sword(2));
    game.pressAndReleaseButton(BUTTON_LEFT, {540, 180});
    game.tick();
    ASSERT_NO_FATAL_FAILURE(wc::expectTrophyOwner());
    EXPECT_FALSE(pParty->pCharacters.rosterAt(0).inventory.find(wc::sword(2)));
    wc::followCredit(5, "actual bag/portrait/paperdoll input transfers and equips earned native sword to retained49");

    // F6: real attack with the newly looted weapon against a separate declared durable native actor.
    game.goToGame();
    const Vec3f secondPosition = pParty->pos + Vec3f(240, 600, 0);
    auto *second = game.spawnMonster(secondPosition, static_cast<MonsterId>(4), SPAWN_DUMMY);
    second->group = wc::secondGroup;
    second->hp = second->monsterInfo.hp = 1000;
    second->monsterInfo.aiType = MONSTER_AI_WIMP;
    auto secondHP = actorTapes.hp(wc::second());
    auto secondRecovery = tapes.custom([] { return pParty->pCharacters.rosterAt(49).timeToRecovery; });
    auto held = tapes.custom([] { return pParty->pPickedItem.itemId; });
    test.startTaping();
    game.tick();
    for (int attempt = 0; attempt < 20 && secondHP.delta() == 0; ++attempt)
        ASSERT_NO_FATAL_FAILURE(wc::hit(game, 49, wc::second()));
    ASSERT_LT(secondHP.delta(), 0);
    ASSERT_GT(pActors[wc::second()].hp, 0);
    EXPECT_GT(secondRecovery.max(), 0_ticks);
    EXPECT_EQ(held, tape(ITEM_NULL));
    ASSERT_NO_FATAL_FAILURE(wc::expectTrophyOwner());
    wc::followCredit(6, "actual retained49 melee uses newly acquired equipped weapon against independent live target");
    test.stopTaping();

    // F7: the explicit placement fixture uses the production MM8 autosave/parking boundary before each warp.
    // The controller's bare cross-map teleport omits that boundary; native door-trigger coverage is separate.
    // Clicking the retained source's former empty ground must not replay loot.
    // InitializeActors preserves Removed and buffs but restores living actor HP; this oracle does not promise HP retention.
    const auto sourceMap = engine->_currentLoadedMapId;
    const Vec3f corpsePosition = pActors[wc::target()].pos;
    game.runGameRoutine([] { autoSave(); });
    game.teleportTo(pMapTable->GetMapInfo("out01.odm"), {0, 0, 1000}, 0);
    game.runGameRoutine([] { autoSave(); });
    game.teleportTo(sourceMap, corpsePosition - Vec3f(240, 0, 0), 0, -30);
    ::testing::Test::RecordProperty("park_return_state", std::to_underlying(pActors[wc::target()].aiState));
    ::testing::Test::RecordProperty("park_return_carried", std::to_underlying(pActors[wc::target()].carriedItemId));
    ::testing::Test::RecordProperty("park_return_hp", pActors[wc::target()].hp);
    ASSERT_EQ(pActors[wc::target()].aiState, Removed);
    ASSERT_EQ(pActors[wc::target()].carriedItemId, ITEM_NULL);
    game.moveMouse({320, 220});
    ASSERT_NE(engine->PickMouseForTargeting().pid, Pid::actor(wc::target()));
    auto repeatCount = tapes.custom(wc::trophyCount);
    auto repeatGold = tapes.goldWord();
    auto repeatXP = tapes.custom(wc::xp);
    test.startTaping();
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    EXPECT_EQ(repeatCount, tape(1));
    EXPECT_EQ(repeatGold, tape(repeatGold.front()));
    EXPECT_EQ(repeatXP, tape(expectedXP));
    wc::followCredit(7, "native-autosave-parked consumed corpse stays Removed and actual former-ground click cannot replay item or reward");
    test.stopTaping();
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, false));
}

GAME_TEST(MM8WorldControlProfile, DISABLED_VerifyCombatProfile) {
    namespace wc = world_control_test;
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto saved = fortune_test::saved("save000.mm8");
    const auto primary = Blob::copy(ufs->read("saves/save000.mm8"));
    ASSERT_NO_FATAL_FAILURE(fortune_test::load(game, "save000.mm8", *saved));
    ASSERT_NO_FATAL_FAILURE(wc::expectTrophyOwner());
    const auto &expectedOwner = saved->party().pCharacters.rosterAt(49);
    ASSERT_TRUE(expectedOwner.inventory.entry(ITEM_SLOT_MAIN_HAND));
    EXPECT_EQ(ore_test::nativeItem(*pParty->pCharacters.rosterAt(49).inventory.entry(ITEM_SLOT_MAIN_HAND)), ore_test::nativeItem(*expectedOwner.inventory.entry(ITEM_SLOT_MAIN_HAND)));
    ASSERT_EQ(pActors[wc::target()].aiState, Removed);
    const auto expectedSecond = std::ranges::find(saved->outdoorDelta()->actors, wc::secondGroup, &Actor_MM7::group);
    ASSERT_NE(expectedSecond, saved->outdoorDelta()->actors.end());
    EXPECT_EQ(pActors[wc::second()].hp, expectedSecond->hp);
    const int controlSP = pParty->pCharacters.rosterAt(wc::casterRoster).mana;
    auto hp = actorTapes.hp(wc::second());
    auto recovery = tapes.custom([] { return pParty->pCharacters.rosterAt(49).timeToRecovery; });
    auto controlMana = tapes.custom([] { return pParty->pCharacters.rosterAt(wc::casterRoster).mana; });
    test.startTaping();
    game.tick();
    game.goToInventory(*pParty->pCharacters.activeIndexForRoster(49));
    game.tick();
    ASSERT_EQ(current_character_screen_window, WINDOW_CHARACTER_INVENTORY);
    game.goToGame();
    for (int attempt = 0; attempt < 20 && hp.delta() == 0; ++attempt)
        ASSERT_NO_FATAL_FAILURE(wc::hit(game, 49, wc::second()));
    ASSERT_LT(hp.delta(), 0);
    EXPECT_GT(recovery.max(), 0_ticks);
    EXPECT_EQ(controlMana, tape(controlSP));
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primary.str());
    wc::followCredit(8, "fresh ordinary load retains native equipped trophy bytes, Removed corpse and actual continued-owner attack");
}
