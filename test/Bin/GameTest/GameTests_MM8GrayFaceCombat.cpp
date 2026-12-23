#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8FirstMapGreetingTestHelpers.h"
#include "MM8ProfileTestHelpers.h"
#include "SummonTestHelpers.h"

#include "Engine/Graphics/LocationFunctions.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8CharacterClass.h"
#include "Engine/MM8/MM8WorldSource.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/ItemEnumFunctions.h"
#include "Engine/Objects/MonsterEnumFunctions.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Random/Random.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/mm7_data.h"
#include "GUI/UI/UICharacter.h"
#include "GUI/UI/UIInventory.h"
#include "GUI/UI/ItemGrid.h"
#include "Library/Config/AnyConfigEntry.h"
#include "Utility/Math/TrigLut.h"
#include "Utility/ScopeGuard.h"
#include "Utility/ScopedRollback.h"

namespace gf_combat {

void create(EngineController &game, Class clazz) {
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (int face = 0; face < 30 && pParty->pCharacters[0].classType != clazz; ++face) {
        game.pressGuiButton("PartyCreation_FaceNext");
        game.tick();
    }
    ASSERT_EQ(pParty->pCharacters[0].classType, clazz);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_A);
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    game.pressGuiButton("PartyCreation_Skill0");
    game.tick();
    game.pressGuiButton("PartyCreation_Skill1");
    game.tick();
    while (CharacterCreation_GetUnspentAttributePointCount() > 0) {
        const int before = CharacterCreation_GetUnspentAttributePointCount();
        for (Attribute stat : allStatAttributes()) {
            game.pressGuiButton(fmt::format("PartyCreation_Plus{}", std::to_underlying(stat)));
            game.tick();
            if (CharacterCreation_GetUnspentAttributePointCount() < before)
                break;
        }
        ASSERT_LT(CharacterCreation_GetUnspentAttributePointCount(), before);
    }
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    ASSERT_NO_FATAL_FAILURE(completeMM8FirstMapGreeting(game));
    // Declared neutral combat placement, reused from the passing MM8ActorAI native exit fixture.
    engine->config->debug.NoActors.setValue(true);
    game.teleportTo(pMapTable->GetMapInfo("pbp.odm"), {13858, -19595, 1}, 90);
    engine->config->debug.NoActors.setValue(false);
    engine->config->debug.NoDamage.setValue(true);
}

Vec3f ahead(float forward, float side = 0) {
    const Vec3f facing(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    const Vec3f lateral(-facing.y, facing.x, 0);
    return pParty->pos + facing * forward + lateral * side;
}

void promoteFixture(int nativeTarget) {
    const size_t roster = pParty->pCharacters.rosterIdAt(0);
    const auto source = mm8::characterClassIdentity(pParty->pCharacters[0]);
    const std::array request = {mm8::CharacterClassTransitionRequest{
        pParty->pCharacters.mm8BindingForRoster(roster).instanceId, source, {nativeTarget, std::nullopt}}};
    auto change = mm8::prepareCharacterClassPromotions(request);
    ASSERT_TRUE(change.commit()); // Declared native promotion prerequisite, not quest/reward evidence.
}

void equipFromBag(EngineController &game, ItemId id) {
    auto &hero = pParty->pCharacters[0];
    const auto entry = hero.inventory.find(id);
    ASSERT_TRUE(entry);
    ASSERT_EQ(entry.zone(), INVENTORY_ZONE_GRID);
    game.goToInventory(0);
    const Pointi cell = characterInventoryGridOrigin(GameTitle::MM8) + entry.geometry().topLeft() * 32 + Pointi(16, 16);
    game.pressAndReleaseButton(BUTTON_LEFT, cell);
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, id);
    game.pressAndReleaseButton(BUTTON_LEFT, {540, 180});
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    ASSERT_EQ(hero.inventory.find(id).zone(), INVENTORY_ZONE_EQUIPMENT);
    game.goToGame();
}

void waitForRecovery(EngineController &game) {
    for (int frame = 0; frame < 1000 && pParty->pCharacters[0].timeToRecovery > 0_ticks; ++frame)
        game.tick();
    ASSERT_EQ(pParty->pCharacters[0].timeToRecovery, 0_ticks);
}

void castAt(EngineController &game, SpellId spell, int actor) {
    waitForRecovery(game);
    game.castSpell(0, spell); // Real learned book, school, icon and confirmation, then actor target input.
    game.tick(); // Book confirmation queues the targeted window for the next ordinary frame.
    ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
    game.pointMouseAtActor(actor);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick(2); // Target input closes the window before its queued cast resolves on the following frame.
    ASSERT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
}

void shoot(EngineController &game, int target) {
    waitForRecovery(game);
    game.pointMouseAtActor(target);
    game.pressAndReleaseKey(PlatformKey::KEY_A);
    game.tick();
    ASSERT_GT(pParty->pCharacters[0].timeToRecovery, 0_ticks);
    game.tick(100); // Let both native Master/GM arrows reach the stationary target before another action.
}

} // namespace gf_combat

GAME_TEST(MM8GrayFaceCombat, LargeMonsterInMeleeReachDoesNotDrawTheBow) {
    // A swing at the near edge of a large monster could fire a bow instead.
    gf_combat::create(game, CLASS_MM8_DARK_ELF);
    auto &hero = pParty->activeCharacter();
    hero.inventory.clear();
    hero.setSkillValue(SKILL_BOW, CombinedSkillValue(1, MASTERY_NOVICE));
    constexpr ItemId bow = static_cast<ItemId>(56);
    ASSERT_TRUE(mm8::addItemById(&hero.inventory, bow, std::to_underlying(ITEM_IDENTIFIED)));
    gf_combat::equipFromBag(game, bow);
    ASSERT_EQ(hero.inventory.entry(ITEM_SLOT_BOW)->itemId, bow);

    const int target = game.spawnMonster(gf_combat::ahead(510), static_cast<MonsterId>(157), SPAWN_DUMMY)->id;
    pActors[target].monsterInfo.ac = 0;
    auto distance = tapes.custom([target] {
        const Actor &actor = pActors[target];
        const int center = (actor.pos - pParty->pos).toInt().length();
        return std::pair(center, center - actor.radius);
    });
    auto hp = actorTapes.hp(target);
    auto sounds = tapes.sounds();
    auto arrow = tapes.custom([target] {
        return std::ranges::any_of(pSpriteObjects, [target](const SpriteObject &sprite) {
            return sprite.uObjectDescID && sprite.uSpellID == SPELL_BOW_ARROW && sprite.spell_target_pid == Pid::actor(target);
        });
    });
    test.startTaping();
    game.tick();
    game.pointMouseAtActor(target);
    ASSERT_GT(distance.back().first, 407);
    ASSERT_LE(distance.back().second, 407);
    for (int attempt = 0; attempt < 8 && hp.size() == 1 && !arrow.back(); ++attempt) {
        gf_combat::waitForRecovery(game);
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
    }
    ASSERT_EQ(arrow, tape(false));
    EXPECT_LT(hp.delta(), 0);
    EXPECT_CONTAINS(sounds.flatten(), SOUND_swing_with_blunt_weapon01);
    EXPECT_MISSES(sounds.flatten(), SOUND_shoot_bow01);

    const Vec3f farther = gf_combat::ahead(-240);
    game.teleportTo(engine->_currentLoadedMapId, farther, 90);
    gf_combat::waitForRecovery(game);
    game.pointMouseAtActor(target);
    ASSERT_GT(distance.back().second, 407);
    game.pressAndReleaseKey(PlatformKey::KEY_A);
    game.tick();
    test.stopTaping();
    EXPECT_EQ(arrow, tape(false, true));
    EXPECT_CONTAINS(sounds.flatten(), SOUND_shoot_bow01);
}

GAME_TEST(MM8GrayFaceCombat, NativeBowBonusSourcesExcludeBackpackBrokenAndForeignArtifactIdentity) {
    gf_combat::create(game, CLASS_MM8_DARK_ELF);
    gf_combat::promoteFixture(11); // Exact native DarkElf10 -> Patriarch11 prerequisite;13 is Nosferatu.
    auto &hero = pParty->pCharacters[0];
    ASSERT_EQ(hero.classType, CLASS_MM8_PATRIARCH);
    hero.setSkillValue(SKILL_BOW, CombinedSkillValue(50, MASTERY_GRANDMASTER));
    ASSERT_EQ(hero.maxSkillMastery(SKILL_BOW), MASTERY_GRANDMASTER);
    for (const auto &[id, bonus] : {std::pair{512, 4}, {517, 8}, {531, 5}, {526, 0}}) {
        SCOPED_TRACE(id);
        hero.inventory.clear(); // Explicit independent native artifact-source fixture, not acquired treasure.
        Item item;
        mm8::setItemIdIntoNull(&item, static_cast<ItemId>(id), std::to_underlying(ITEM_IDENTIFIED));
        const auto position = hero.inventory.findSpace(item);
        ASSERT_TRUE(position);
        hero.inventory.add(*position, item);
        EXPECT_EQ(hero.GetItemsBonus(ATTRIBUTE_SKILL_BOW), 0);
        const ItemSlot slot = *itemSlotsForItemType(item.type()).begin();
        hero.inventory.clear();
        const auto context = mm8::liveInventoryContext();
        auto equipped = hero.inventory.tryEquip(slot, item, {item.itemId, context.definition(item.itemId).footprint});
        ASSERT_TRUE(equipped);
        EXPECT_EQ(hero.GetItemsBonus(ATTRIBUTE_SKILL_BOW), bonus);
        EXPECT_EQ(hero.getActualSkillValue(SKILL_BOW), CombinedSkillValue(50 + bonus, MASTERY_GRANDMASTER));
        equipped->flags |= ITEM_BROKEN;
        EXPECT_EQ(hero.GetItemsBonus(ATTRIBUTE_SKILL_BOW), 0);
        equipped->flags &= ~ITEM_BROKEN;
        hero.setSkillValue(SKILL_BOW, CombinedSkillValue::none());
        EXPECT_EQ(hero.GetItemsBonus(ATTRIBUTE_SKILL_BOW), 0); // Equipment cannot manufacture an unlearned Bow skill.
        hero.setSkillValue(SKILL_BOW, CombinedSkillValue(50, MASTERY_GRANDMASTER));
    }
}

GAME_TEST(MM8GrayFaceCombat, GrandmasterBowItemBonusReachesDisplayedDamageAndRealArrowImpact) {
    gf_combat::create(game, CLASS_MM8_DARK_ELF);
    gf_combat::promoteFixture(11); // Exact native DarkElf10 -> Patriarch11 prerequisite;13 is Nosferatu.
    auto &hero = pParty->pCharacters[0];
    ASSERT_EQ(hero.classType, CLASS_MM8_PATRIARCH);
    hero.inventory.clear();
    hero.setSkillValue(SKILL_BOW, CombinedSkillValue(50, MASTERY_GRANDMASTER));
    ASSERT_EQ(hero.maxSkillMastery(SKILL_BOW), MASTERY_GRANDMASTER);
    ItemId bow = ITEM_NULL;
    for (ItemId id : pItemTable->items.indices()) {
        if (pItemTable->items[id].type == ITEM_TYPE_BOW && pItemTable->items[id].rarity == RARITY_COMMON) {
            bow = id;
            break;
        }
    }
    ASSERT_NE(bow, ITEM_NULL);
    ASSERT_TRUE(mm8::addItemById(&hero.inventory, bow, std::to_underlying(ITEM_IDENTIFIED)));
    gf_combat::equipFromBag(game, bow);
    const auto weapon = hero.inventory.entry(ITEM_SLOT_BOW);
    ASSERT_TRUE(weapon);
    const int nativeMinimum = weapon->GetDamageDice() + weapon->GetDamageMod();
    const int nativeMaximum = weapon->GetDamageDice() * weapon->GetDamageRoll() + weapon->GetDamageMod();
    ASSERT_LT(nativeMaximum - nativeMinimum, 8); // These disjoint hit intervals discriminate the missing native+8.
    const int target = game.spawnMonster(gf_combat::ahead(600), static_cast<MonsterId>(4), SPAWN_DUMMY)->id;
    pActors[target].hp = 10000; // Declared durable target; no death reward or artificial damage publication.
    pActors[target].monsterInfo.hp = 10000;
    pActors[target].monsterInfo.aiType = MONSTER_AI_WIMP;
    auto hp = actorTapes.hp(target);
    auto text = tapes.allGUIWindowsText();
    auto arrows = tapes.custom([] {
        std::vector<Pid> result;
        for (const auto &sprite : pSpriteObjects)
            if (sprite.uObjectDescID && sprite.spriteId != SPRITE_NULL && sprite.uSpellID == SPELL_BOW_ARROW)
                result.push_back(sprite.spell_caster_pid);
        return result;
    });
    test.startTaping();
    game.tick();
    for (int bonus : {0, 8}) {
        SCOPED_TRACE(bonus);
        if (bonus) {
            ASSERT_EQ(pItemTable->items[static_cast<ItemId>(517)].type, ITEM_TYPE_GAUNTLETS);
            ASSERT_TRUE(mm8::addItemById(&hero.inventory, static_cast<ItemId>(517), std::to_underlying(ITEM_IDENTIFIED)));
            gf_combat::equipFromBag(game, static_cast<ItemId>(517));
        }
        const int minimum = nativeMinimum + 50 + bonus;
        const int maximum = nativeMaximum + 50 + bonus;
        EXPECT_EQ(hero.GetItemsBonus(ATTRIBUTE_SKILL_BOW), bonus);
        EXPECT_EQ(hero.GetRangedDamageMin(), minimum);
        EXPECT_EQ(hero.GetRangedDamageMax(), maximum);
        const auto expectedText = minimum == maximum ? fmt::format("{}", minimum) : fmt::format("{} - {}", minimum, maximum);
        EXPECT_EQ(hero.GetRangedDamageString(), expectedText);
        game.goToInventory(0);
        game.pressGuiButton("CharacterWindow_Stats");
        game.tick(2);
        ASSERT_EQ(current_character_screen_window, WINDOW_CHARACTER_STATS);
        EXPECT_CONTAINS(text.back(), fmt::format("{}\t100 {}\n\n", localization->str(LSTR_DAMAGE), expectedText));
        game.goToGame();
        const size_t first = hp.size();
        for (int shot = 0; shot < 8 && hp.size() == first; ++shot)
            gf_combat::shoot(game, target); // Native hit checks remain active; a miss is not damage evidence.
        ASSERT_GT(hp.size(), first);
        for (size_t index = first; index < hp.size(); ++index) {
            const int damage = hp[index - 1] - hp[index];
            // Two GM arrows can land in the same sampled frame. Neither one-hit nor two-hit interval may lose+8.
            EXPECT_TRUE((damage >= minimum && damage <= maximum) || (damage >= 2 * minimum && damage <= 2 * maximum))
                << "actual arrow damage " << damage;
        }
    }
    EXPECT_CONTAINS(arrows.flatten(), mm8::worldCharacterSource(pParty->pCharacters, 0));
    EXPECT_EQ(hero.getSkillValue(SKILL_BOW), CombinedSkillValue(50, MASTERY_GRANDMASTER));
}

GAME_TEST(MM8GrayFaceCombat, MonsterSpellSlotsUseAttackerSchoolsAtOtherMonsterImpacts) {
    // Explicit native spell-choice/resistance fixtures isolate GF-M19. The real AI chooses, casts and launches;
    // no damage handler, sprite publication or hit resolver is called directly. These are not authored NPC spells.
    for (ActorAbility ability : {ABILITY_SPELL1, ABILITY_SPELL2}) {
        for (bool immuneToAttacker : {false, true}) {
            SCOPED_TRACE(std::to_underlying(ability));
            SCOPED_TRACE(immuneToAttacker);
            test.prepareForNextTest();
            gf_combat::create(game, CLASS_MM8_CLERIC);
            const int caster = game.spawnMonster(gf_combat::ahead(1400), static_cast<MonsterId>(91), SPAWN_DUMMY)->id;
            const int target = game.spawnMonster(gf_combat::ahead(1400, 300), static_cast<MonsterId>(4), SPAWN_DUMMY)->id;
            auto &source = pActors[caster];
            auto &victim = pActors[target];
            source.monsterInfo.level = 100; // Native hit/resistance rolls remain active against a level1 target.
            source.monsterInfo.spell1Id = SPELL_FIRE_FIRE_BOLT;
            source.monsterInfo.spell1SkillMastery = CombinedSkillValue(7, MASTERY_NOVICE);
            source.monsterInfo.spell1UseChance = ability == ABILITY_SPELL1 ? 100 : 0;
            source.monsterInfo.spell2Id = SPELL_AIR_LIGHTNING_BOLT;
            source.monsterInfo.spell2SkillMastery = CombinedSkillValue(11, MASTERY_EXPERT);
            source.monsterInfo.spell2UseChance = ability == ABILITY_SPELL2 ? 100 : 0;
            source.monsterInfo.attack1MissileType = MONSTER_PROJECTILE_NONE;
            source.monsterInfo.attack2MissileType = MONSTER_PROJECTILE_NONE;
            source.buffs[ACTOR_BUFF_BERSERK].Apply(pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_MASTER, 1, 0, 0);
            victim.hp = 10000;
            victim.monsterInfo.hp = 10000;
            victim.monsterInfo.aiType = MONSTER_AI_WIMP;
            // The native bug chose the DEFENDER's corresponding spell for its resistance school, while the
            // attacker still supplied the roll. Make both wrong schools the exact inverse of both correct ones.
            victim.monsterInfo.spell1Id = SPELL_WATER_ICE_BOLT;
            victim.monsterInfo.spell2Id = SPELL_EARTH_BLADES;
            victim.monsterInfo.spell1UseChance = 0;
            victim.monsterInfo.spell2UseChance = 0;
            victim.monsterInfo.resFire = immuneToAttacker ? 200 : 0;
            victim.monsterInfo.resAir = immuneToAttacker ? 200 : 0;
            victim.monsterInfo.resWater = immuneToAttacker ? 0 : 200;
            victim.monsterInfo.resEarth = immuneToAttacker ? 0 : 200;
            const SpellId expectedSpell = ability == ABILITY_SPELL1 ? SPELL_FIRE_FIRE_BOLT : SPELL_AIR_LIGHTNING_BOLT;
            auto hp = actorTapes.hp(target);
            auto pain = actorTapes.aiState(target);
            auto targets = tapes.custom([caster] { return ai_near_actors_targets_pid[caster]; });
            auto flights = tapes.custom([caster] {
                std::vector<std::pair<SpellId, ActorAbility>> result;
                for (const auto &sprite : pSpriteObjects)
                    if (sprite.uObjectDescID && sprite.spriteId != SPRITE_NULL && sprite.spell_caster_pid == Pid::actor(caster))
                        result.emplace_back(sprite.uSpellID, sprite.spellCasterAbility);
                return result;
            });
            test.startTaping();
            game.tick();
            for (int frame = 0; frame < 800 && !(immuneToAttacker ? pain.contains(InPain) : hp.delta() < 0); ++frame)
                game.tick();
            EXPECT_CONTAINS(targets, Pid::actor(target));
            EXPECT_EQ(targets.back(), Pid::actor(target));
            EXPECT_CONTAINS(flights.flatten(), std::pair(expectedSpell, ability));
            EXPECT_EQ(victim.lastCharacterIdToHit, Pid::actor(caster));
            if (immuneToAttacker) {
                EXPECT_CONTAINS(pain, InPain); // A real successful hit resolved to zero, rather than missing its target.
                EXPECT_EQ(hp, tape(10000));
            } else {
                EXPECT_LT(hp.delta(), 0); // Defender's wrong school is immune, so only attacker-school selection can hit.
                EXPECT_GT(victim.hp, 0);
            }
        }
    }
}

GAME_TEST(MM8GrayFaceCombat, DeadBerserkMeleeTargetCannotRedirectDamageToRemoteParty) {
    for (bool closeParty : {false, true}) {
        SCOPED_TRACE(closeParty);
        test.prepareForNextTest();
        gf_combat::create(game, CLASS_MM8_CLERIC);
        gf_combat::promoteFixture(3);
        auto &hero = pParty->pCharacters[0];
        hero.inventory.clear();
        hero.setSkillValue(SKILL_MIND, CombinedSkillValue(10, MASTERY_GRANDMASTER));
        hero.setSpellKnown(SPELL_MIND_BERSERK);
        hero.health = 1000; // Explicit durable health/SP prerequisite; no natural progression/acquisition claim.
        hero.mana = 200;
        engine->config->debug.NoDamage.setValue(false);
        const int attacker = game.spawnMonster(gf_combat::ahead(1000), static_cast<MonsterId>(91), SPAWN_DUMMY)->id;
        const int target = game.spawnMonster(gf_combat::ahead(1000, 120), static_cast<MonsterId>(91), SPAWN_DUMMY)->id;
        pActors[target].monsterInfo.aiType = MONSTER_AI_WIMP;
        pActors[target].hp = 10000;
        pActors[target].monsterInfo.hp = 10000;
        auto hp = charTapes.hp(0);
        auto states = actorTapes.aiState(attacker);
        auto targets = tapes.custom([attacker] { return ai_near_actors_targets_pid[attacker]; });
        test.startTaping();
        game.tick();
        const int manaBefore = hero.mana;
        gf_combat::castAt(game, SPELL_MIND_BERSERK, attacker);
        ASSERT_TRUE(pActors[attacker].buffs[ACTOR_BUFF_BERSERK].Active());
        ASSERT_LT(hero.mana, manaBefore);
        bool windingUpAgainstActor = false;
        for (int frame = 0; frame < 600; ++frame) {
            if (pActors[attacker].aiState == AttackingMelee && ai_near_actors_targets_pid[attacker] == Pid::actor(target)) {
                windingUpAgainstActor = true;
                break;
            }
            game.tick();
        }
        ASSERT_TRUE(windingUpAgainstActor);
        // Placement is a declared geometry fixture, before the target dies. Registered melee damage reaches
        // RangedAttackDepth+32, while outdoor full AI reaches octagonal distance 5632 minus actor radius.
        // Use their overlap: the remote party stays targetable (LONG hostility 10240) with live full AI and LoS,
        // but outside the actual damage sphere. The original 1000-unit casting position is not a remote control.
        // Close placement remains farther than the live 120-unit victim, preserving its selected windup.
        const float offset = closeParty ? 300 : 5500;
        const float damageRange = engine->config->gameplay.RangedAttackDepth.value() + 32;
        Vec3f placement;
        bool foundPlacement = false;
        for (const Vec3f delta : {Vec3f(offset, 0, 0), Vec3f(-offset, 0, 0),
                                 Vec3f(0, offset, 0), Vec3f(0, -offset, 0)}) {
            Vec3f point = pActors[attacker].pos + delta;
            bool water = false;
            int face = -1;
            point.z = ODM_GetFloorLevel(point, &water, &face) + 1;
            if (water || !std::isfinite(point.z))
                continue;
            const Vec3f separation = point - pActors[attacker].pos;
            if (separation.toInt().octagonalLength() - pActors[attacker].radius >= 5632 ||
                separation.chebyshevLength() >= 10240)
                continue;
            const float hitDistance = (point + Vec3f(0, 0, pParty->height / 2) -
                (pActors[attacker].pos + Vec3f(0, 0, pActors[attacker].height / 2))).length();
            if (closeParty ? hitDistance >= damageRange : hitDistance <= damageRange)
                continue;
            if (!Check_LineOfSight(point + Vec3f(0, 0, pParty->eyeLevel),
                pActors[attacker].pos + Vec3f(0, 0, pActors[attacker].height / 2)))
                continue;
            placement = point;
            foundPlacement = true;
            break;
        }
        ASSERT_TRUE(foundPlacement);
        game.teleportTo(engine->_currentLoadedMapId, placement, pParty->_viewYaw * 90 / 512);
        // Same-map teleport advances one normal frame. Prove it has not completed/replaced the original windup.
        ASSERT_EQ(pActors[attacker].aiState, AttackingMelee);
        ASSERT_EQ(ai_near_actors_targets_pid[attacker], Pid::actor(target));
        ASSERT_TRUE(pActors[attacker].attributes & ACTOR_FULL_AI_STATE);
        const Duration actionTime = pActors[attacker].currentActionTime;
        ASSERT_LT(actionTime, pActors[attacker].currentActionLength);
        ASSERT_TRUE(Check_LineOfSight(pParty->pos + Vec3f(0, 0, pParty->eyeLevel),
            pActors[attacker].pos + Vec3f(0, 0, pActors[attacker].height / 2)));
        // Only this tape starts at the new geometry; state/target/HP tapes retain the actual spell and first windup.
        auto distances = tapes.custom([attacker] {
            return (pParty->pos + Vec3f(0, 0, pParty->height / 2) -
                (pActors[attacker].pos + Vec3f(0, 0, pActors[attacker].height / 2))).length();
        });
        // Explicit target-death prerequisite at the observed original melee windup. This does not claim an earned
        // player kill: native Die handles the fixture death, then ordinary AI must finish/retarget/resolve its attack.
        const auto xp = hero.experience;
        pActors[target].hp = 0;
        Actor::Die(target);
        ASSERT_TRUE(pActors[target].IsNotAlive());
        const auto manaAfterCast = hero.mana;
        const int hpBefore = hero.health;
        const auto source = mm8::worldCharacterSource(pParty->pCharacters, 0);
        game.tick();
        bool completedWindup = false;
        Duration prior = actionTime;
        for (int frame = 0; frame < 800; ++frame) {
            const auto &actor = pActors[attacker];
            completedWindup |= actor.currentActionTime < prior || actor.aiState != AttackingMelee;
            prior = actor.currentActionTime;
            if (closeParty && hp.delta() < 0 && completedWindup)
                break;
            game.tick();
        }
        EXPECT_TRUE(completedWindup);
        EXPECT_CONTAINS(states, AttackingMelee);
        EXPECT_EQ(targets.back(), Pid::character(0)); // Observe the post-death fallback, not its pre-Berserk target.
        if (closeParty) {
            EXPECT_LT(hp.delta(), 0); // Positive LoS/range/hit control: actual melee can damage this same acting hero.
        } else {
            EXPECT_GT(distances.min(), engine->config->gameplay.RangedAttackDepth.value() + 32);
            EXPECT_EQ(hp, tape(hpBefore));
        }
        EXPECT_EQ(hero.mana, manaAfterCast);
        EXPECT_EQ(hero.experience, xp);
        EXPECT_EQ(mm8::worldCharacterSource(pParty->pCharacters, 0), source);
        EXPECT_TRUE(hero.knowsSpell(SPELL_MIND_BERSERK));
        EXPECT_EQ(hero.getSkillValue(SKILL_MIND), CombinedSkillValue(10, MASTERY_GRANDMASTER));
    }
}

GAME_TEST(MM8GrayFaceCombat, MonsterSummonedByAMonsterSidesWithItsSummoner) {
    // A monster summoned by another monster had the wrong monster as its ally.
    constexpr MonsterId summonerModel = static_cast<MonsterId>(12); // Native Regnan Brigadier, melee only.
    ASSERT_NO_FATAL_FAILURE(gf_combat::create(game, CLASS_MM8_KNIGHT));
    for (bool friendly : {false, true}) {
        SCOPED_TRACE(friendly);
        for (Actor &actor : pActors)
            actor.aiState = Removed;
        const int summoner = game.spawnMonster(gf_combat::ahead(400, -100), summonerModel, friendly ? SpawnFlags(SPAWN_FRIENDLY) : SpawnFlags())->id;
        // No row of MM8's monsters.txt summons, so a native model carries the special.
        pActors[summoner].monsterInfo.specialAbilityType = MONSTER_SPECIAL_ABILITY_SUMMON;
        pActors[summoner].monsterInfo.field_3C_some_special_attack = 4; // Native Lizardman Soldier.
        pActors[summoner].monsterInfo.specialAbilityDamageDiceRolls = 1; // Always the A variant.
        pActors[summoner].monsterInfo.specialAbilityDamageDiceBonus = 0;
        const int foe = friendly ? game.spawnMonster(gf_combat::ahead(400, 300), static_cast<MonsterId>(4), SPAWN_DUMMY)->id : -1;
        if (friendly)
            pActors[foe].hp = 10000;
        const auto minion = [summoner]() -> const Actor * {
            for (const Actor &actor : pActors)
                if (actor.summonerId == Pid::actor(summoner) && actor.aiState != Removed)
                    return &actor;
            return nullptr;
        };
        auto ally = tapes.custom([=] {
            const Actor *actor = minion();
            return actor ? std::tuple(true, actor->hostilityGroup, actor->ActorEnemy()) : std::tuple(false, MONSTER_TYPE_INVALID, false);
        });
        auto summonerHitBy = tapes.custom([summoner] { return pActors[summoner].lastCharacterIdToHit; });
        auto foeHitBy = tapes.custom([foe] { return foe >= 0 ? pActors[foe].lastCharacterIdToHit : Pid(); });
        auto summonerHp = actorTapes.hp(summoner);
        test.startTaping();
        for (int frame = 0; frame < 3000 && !minion(); ++frame)
            game.tick(); // The summoner fights, and one of its attack decisions in twenty summons.
        ASSERT_NE(minion(), nullptr);
        const Pid minionPid = Pid::actor(minion()->id);
        if (friendly) {
            for (int frame = 0; frame < 300 && pActors[foe].lastCharacterIdToHit != minionPid; ++frame)
                game.tick(); // The minion materializes, joins its summoner against the foe and strikes it.
        } else {
            bool swinging = false;
            for (int frame = 0; frame < 300; ++frame) {
                game.tick(); // The minion materializes, walks up and swings once.
                if (minion()->aiState == AttackingMelee)
                    swinging = true;
                else if (swinging)
                    break;
            }
            ASSERT_TRUE(swinging);
        }
        test.stopTaping();
        const auto summonerAlly = friendly ? MONSTER_TYPE_INVALID : monsterTypeForMonsterId(summonerModel);
        EXPECT_EQ(ally.back(), std::tuple(true, summonerAlly, !friendly));
        EXPECT_MISSES(summonerHitBy, minionPid);
        if (friendly)
            EXPECT_CONTAINS(foeHitBy, minionPid);
        else
            EXPECT_EQ(summonerHp, tape(summonerHp.front()));
    }
}

GAME_TEST(MM8GrayFaceCombat, MonsterSummoningOnAFullMapSummonsNothing) {
    // A monster summoning on a map that already holds as many monsters as it can summons nothing.
    constexpr MonsterId summonerModel = static_cast<MonsterId>(12); // Native Regnan Brigadier, melee only.
    ASSERT_NO_FATAL_FAILURE(gf_combat::create(game, CLASS_MM8_KNIGHT));
    const int limit = engine->config->gameplay.MaxActors.value();
    enum class Capacity { Append, Reuse, Full };
    std::optional<SummonAttemptCounter> summons; // Tapes from earlier iterations keep reading it.
    for (Capacity capacity : {Capacity::Append, Capacity::Reuse, Capacity::Full}) {
        SCOPED_TRACE(static_cast<int>(capacity));
        pActors.clear();
        const int summoner = game.spawnMonster(gf_combat::ahead(400), summonerModel)->id;
        const int initialSlots = capacity == Capacity::Append ? limit - 1 : limit;
        fillActorSlots(limit - initialSlots);
        if (capacity == Capacity::Reuse)
            pActors.back().aiState = Removed;

        summons.emplace(grng);
        auto attempts = tapes.custom([&] { return summons->attempts(); });
        auto slots = tapes.custom([] { return static_cast<int>(pActors.size()); });
        auto onField = actorTapes.totalCount();
        auto screen = tapes.screen();
        auto minions = tapes.custom([summoner] {
            return static_cast<int>(std::ranges::count_if(pActors, [summoner](const Actor &actor) {
                return actor.aiState != Removed && actor.summonerId == Pid::actor(summoner);
            }));
        });
        auto quota = tapes.custom([summoner] { return pActors[summoner].monsterInfo.specialAbilityDamageDiceBonus; });
        test.startTaping();
        game.tick();
        // No row of MM8's monsters.txt summons, so a native model carries the special.
        pActors[summoner].monsterInfo.specialAbilityType = MONSTER_SPECIAL_ABILITY_SUMMON;
        pActors[summoner].monsterInfo.field_3C_some_special_attack = 4; // Native Lizardman Soldier.
        pActors[summoner].monsterInfo.specialAbilityDamageDiceRolls = 1;
        ScopedRollback<RandomEngine *> summonsGuard(&grng, &*summons);
        for (int frame = 0; frame < 3000 && summons->attempts() == 0; ++frame)
            game.tick(); // The summoner walks up and fights, and one of its attack decisions in twenty summons.
        test.stopTaping();
        ASSERT_EQ(attempts, tape(0, 1));
        EXPECT_EQ(screen, tape(SCREEN_GAME));
        EXPECT_EQ(slots, capacity == Capacity::Append ? tape(limit - 1, limit) : tape(limit));
        if (capacity == Capacity::Full) {
            EXPECT_EQ(onField, tape(limit));
            EXPECT_EQ(minions, tape(0));
            EXPECT_EQ(quota, tape(0));
        } else {
            EXPECT_EQ(onField, tape(limit - 1, limit));
            EXPECT_EQ(minions, tape(0, 1));
            EXPECT_EQ(quota, tape(0, 1));
        }
    }
}

GAME_TEST(MM8GrayFaceCombat, MonsterShotFromBeyondTheActiveRadiusTurnsHostile) {
    // A hostile monster shot from beyond the active radius kept a green friendly dot on the minimap.
    AnyConfigEntry *option = engine->config->gameplay.entry("fix_mm8_far_monsters_appear_green");
    const std::string initial = option ? option->string() : "";
    MM_AT_SCOPE_EXIT(if (option) option->setString(initial));
    ASSERT_NO_FATAL_FAILURE(gf_combat::create(game, CLASS_MM8_DARK_ELF));
    auto &hero = pParty->pCharacters[0];
    ASSERT_NE(hero.maxSkillMastery(SKILL_BOW), MASTERY_NONE);
    hero.inventory.clear();
    hero.setSkillValue(SKILL_BOW, CombinedSkillValue(1, MASTERY_NOVICE));
    ItemId bow = ITEM_NULL;
    for (ItemId id : pItemTable->items.indices()) {
        if (pItemTable->items[id].type == ITEM_TYPE_BOW && pItemTable->items[id].rarity == RARITY_COMMON) {
            bow = id;
            break;
        }
    }
    ASSERT_NE(bow, ITEM_NULL);
    ASSERT_TRUE(mm8::addItemById(&hero.inventory, bow, std::to_underlying(ITEM_IDENTIFIED)));
    gf_combat::equipFromBag(game, bow);
    engine->config->debug.NoActors.setValue(true);
    game.teleportTo(pMapTable->GetMapInfo("out04.odm"), Vec3f(5888, 9984, 192), 180); // Level sand to the west, nothing in the way.
    engine->config->debug.NoActors.setValue(false);
    const auto arrowInFlight = [] {
        return std::ranges::any_of(pSpriteObjects, [](const SpriteObject &sprite) {
            return sprite.uObjectDescID && sprite.uSpellID == SPELL_BOW_ARROW;
        });
    };
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        if (option)
            option->setString(fixed ? "true" : "false");
        for (Actor &actor : pActors)
            actor.aiState = Removed;
        // A native Ironsand Desert troll, past the active radius and the ranged targeting depth, so the arrow flies unaimed.
        const int troll = game.spawnMonster(Vec3f(-1280, 9984, 192), static_cast<MonsterId>(58), SPAWN_DUMMY)->id;
        ASSERT_NO_FATAL_FAILURE(gf_combat::waitForRecovery(game));
        auto nearby = actorTapes.custom(troll, [](const Actor &actor) { return actor.ActorNearby(); });
        auto hostile = actorTapes.custom(troll, [](const Actor &actor) { return static_cast<bool>(actor.attributes & ACTOR_HOSTILE); });
        test.startTaping();
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
        ASSERT_TRUE(arrowInFlight());
        for (int frame = 0; frame < 100 && arrowInFlight(); ++frame)
            game.tick(); // The arrow flies across the sand.
        test.stopTaping();
        EXPECT_EQ(nearby, tape(false, true));
        EXPECT_EQ(hostile, fixed ? tape(false, true) : tape(false));
    }
}

GAME_TEST(MM8GrayFaceCombat, MonsterShotPassesThroughAnAllyIndoors) {
    // Indoors, a monster's shot stopped in mid-air at a monster of its own side instead of flying on to the party.
    constexpr float shooterDistance = 1000;
    constexpr float blockerDistance = 500;
    constexpr MonsterId shooterId = static_cast<MonsterId>(110); // Fires a single fire bolt.
    constexpr MonsterId blockerId = static_cast<MonsterId>(109); // Another monster of the shooter's family.
    const Vec3f hall(-3200, -2816, 944); // The Abandoned Temple's great hall, level and open for 1400 to the north.
    ASSERT_NO_FATAL_FAILURE(gf_combat::create(game, CLASS_MM8_DARK_ELF));
    engine->config->debug.NoDamage.setValue(false);
    pParty->pCharacters[0].health = 1000; // Outlasts the bolt.
    engine->config->debug.NoActors.setValue(true);
    game.teleportTo(pMapTable->GetMapInfo("d05.blv"), hall, 90);
    game.goToGame();
    engine->config->debug.NoActors.setValue(false);
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        engine->config->gameplay.FixMM8MonstersBlockingShots.setValue(fixed);
        for (Actor &actor : pActors)
            actor.aiState = Removed;
        for (SpriteObject &sprite : pSpriteObjects)
            sprite.uObjectDescID = 0;
        game.teleportTo(engine->_currentLoadedMapId, hall, 90);
        const int blocker = game.spawnMonster(gf_combat::ahead(blockerDistance), blockerId, SPAWN_DUMMY)->id;
        pActors[blocker].monsterInfo.attack1MissileType = MONSTER_PROJECTILE_NONE; // Only stands in the way.
        Actor *shooter = game.spawnMonster(gf_combat::ahead(shooterDistance), shooterId, SPAWN_STATIONARY);
        shooter->monsterInfo.spell1UseChance = shooter->monsterInfo.spell2UseChance = shooter->monsterInfo.attack2Chance = 0;
        const int shooterActor = shooter->id;
        ASSERT_EQ(pActors[shooterActor].monsterInfo.attack1MissileType, MONSTER_PROJECTILE_FIRE_BOLT);
        ASSERT_NE(pActors[blocker].monsterInfo.id, pActors[shooterActor].monsterInfo.id);
        ASSERT_EQ(monsterTypeForMonsterId(blockerId), monsterTypeForMonsterId(shooterId));
        ASSERT_EQ(pActors[blocker].GetActorsRelation(&pActors[shooterActor]), HOSTILITY_FRIENDLY);
        const Vec3f party = pParty->pos;
        const Vec3f forward = gf_combat::ahead(1) - party;
        auto boltTape = tapes.custom([shooterActor, party, forward] {
            std::string result = "none";
            for (const SpriteObject &sprite : pSpriteObjects)
                if (sprite.uObjectDescID && sprite.spell_caster_pid == Pid::actor(shooterActor))
                    result = dot(sprite.vPosition - party, forward) > blockerDistance ? "before blocker" : "past blocker";
            return result;
        });
        auto blockerHp = actorTapes.hp(blocker);
        auto partyHp = charTapes.hp(0);
        test.startTaping();
        game.tick();
        for (int frame = 0; frame < 300 && boltTape.back() == "none"; ++frame)
            game.tick(); // The shooter takes aim and fires.
        ASSERT_EQ(boltTape.back(), std::string("before blocker"));
        for (int frame = 0; frame < 30 && boltTape.back() != "none"; ++frame)
            game.tick(); // The bolt flies down the hall.
        test.stopTaping();
        EXPECT_EQ(blockerHp.size(), 1);
        if (fixed) {
            EXPECT_EQ(boltTape, tape(std::string("none"), std::string("before blocker"), std::string("past blocker"), std::string("none")));
            EXPECT_LT(partyHp.delta(), 0);
        } else {
            EXPECT_EQ(boltTape.front(), std::string("none"));
            EXPECT_MISSES(boltTape, std::string("past blocker"));
            EXPECT_EQ(partyHp.size(), 1);
        }
    }
}

GAME_TEST(MM8GrayFaceCombat, KnockedBackMonsterStaysOnItsLedge) {
    // A monster knocked back by blows fell off the Plane of Earth's platform onto the cave floor far below.
    constexpr MonsterId model = static_cast<MonsterId>(4); // Native Lizardman Soldier.
    const Vec3f start(1280, 10492, -1344); // 60 short of the platform's south edge, 640 above the floor below.
    AnyConfigEntry *option = engine->config->gameplay.entry("fix_mm8_monster_jump_down");
    const std::string initial = option ? option->string() : "";
    MM_AT_SCOPE_EXIT(if (option) option->setString(initial));
    ASSERT_NO_FATAL_FAILURE(gf_combat::create(game, CLASS_MM8_DARK_ELF));
    pParty->pCharacters[0].inventory.clear(); // Bare fists, so no weapon or wand effect joins the blow.
    engine->config->debug.NoActors.setValue(true);
    game.teleportTo(pMapTable->GetMapInfo("eleme.blv"), Vec3f(1280, 10760, -1344), 270); // On the platform, facing its south edge.
    game.goToGame();
    engine->config->debug.NoActors.setValue(false);
    for (bool fixed : {true, false}) {
        SCOPED_TRACE(fixed);
        if (option)
            option->setString(fixed ? "true" : "false");
        for (Actor &actor : pActors)
            actor.aiState = Removed;
        const int target = game.spawnMonster(start, model, SPAWN_DUMMY)->id;
        ASSERT_FALSE(pActors[target].monsterInfo.flying);
        pActors[target].monsterInfo.hp = 1; // Any hit knocks it back as far as a hit can.
        pActors[target].hp = 10000;
        ASSERT_NO_FATAL_FAILURE(gf_combat::waitForRecovery(game));
        auto hp = actorTapes.hp(target);
        auto knockedBack = actorTapes.custom(target, [=](const Actor &actor) { return actor.pos.y < start.y - 20; });
        auto onPlatform = actorTapes.custom(target, [=](const Actor &actor) { return actor.pos.z > start.z - 50; });
        test.startTaping();
        game.tick();
        for (int blow = 0; blow < 20 && hp.size() < 3; ++blow) { // Indoors a hit pushes for one frame, about 42 units.
            ASSERT_NO_FATAL_FAILURE(gf_combat::waitForRecovery(game));
            game.pointMouseAtActor(target);
            game.pressAndReleaseKey(PlatformKey::KEY_A); // A fist can miss.
            game.tick();
        }
        game.tick(10); // Off the platform it falls to the floor below.
        test.stopTaping();
        EXPECT_EQ(hp.size(), 3); // Two blows landed. The first leaves it short of the edge, the second takes it over.
        EXPECT_EQ(knockedBack, tape(false, true));
        EXPECT_EQ(onPlatform, fixed ? tape(true) : tape(true, false));
    }
}
