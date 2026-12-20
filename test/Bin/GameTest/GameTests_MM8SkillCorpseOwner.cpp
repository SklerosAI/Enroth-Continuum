#include <algorithm>
#include <array>
#include <optional>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "MM8ChestBulkTestHelpers.h"
#include "MM8PassiveEffectsTestHelpers.h"

#include "Engine/MM8/MM8CharacterClass.h"
#include "Engine/MM8/MM8RosterRules.h"
#include "Engine/MM8/MM8SkillItemBonuses.h"
#include "Engine/MM8/MM8WorldSource.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Tables/ItemTable.h"
#include "GUI/UI/UICharacter.h"

namespace {
Vec3f ahead(float forward, float side = 0) {
    const Vec3f facing(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    return pParty->pos + facing * forward + Vec3f(-facing.y, facing.x, 0) * side;
}

void create(EngineController &game, Class clazz) {
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game, clazz));
    engine->config->gameplay.MM8MonsterLootRerollInGame.setValue(false);
    engine->config->gameplay.MM8OtherLootRerollInGame.setValue(false);
    pParty->pCharacters[0].inventory.clear();
}

void site(EngineController &game) {
    engine->config->debug.NoActors.setValue(true);
    game.teleportTo(pMapTable->GetMapInfo("pbp.odm"), {13858, -19595, 1}, 90);
    engine->config->debug.NoActors.setValue(false);
}

void promote(int nativeTarget) {
    const size_t roster = pParty->pCharacters.rosterIdAt(0);
    const std::array request = {mm8::CharacterClassTransitionRequest{
        pParty->pCharacters.mm8BindingForRoster(roster).instanceId,
        mm8::characterClassIdentity(pParty->pCharacters[0]), {nativeTarget, std::nullopt}}};
    auto promotion = mm8::prepareCharacterClassPromotions(request);
    ASSERT_TRUE(promotion.commit()); // Declared native promotion prerequisite, not quest completion evidence.
}

ItemId normalItem(ItemType type, std::optional<Attribute> attribute = std::nullopt) {
    if (attribute)
        ASSERT_GT(pItemTable->standardEnchantments[*attribute].chanceByItemType[type], 0);
    for (int native = 1; native <= 151; ++native) {
        const auto id = static_cast<ItemId>(native);
        if (pItemTable->items[id].type == type)
            return id;
    }
    throw Exception("No original ordinary item of type {}", std::to_underlying(type));
}

Item ordinaryBonus(ItemType type, Attribute attribute, int strength) {
    Item item = effect_test::nativeItem(normalItem(type, attribute));
    item.standardEnchantment = attribute;
    item.standardEnchantmentStrength = strength; // Declared legal native enchantment acquisition fixture.
    return item;
}

void equip(EngineController &game, int slot, Item item) {
    Character &body = pParty->pCharacters[slot];
    ASSERT_TRUE(body.CanEquip_RaceAndAlignmentCheck(item.itemId));
    if (isWeapon(item.type()) || item.type() == ITEM_TYPE_ARMOUR || item.isShield()) {
        ASSERT_GE(body.maxSkillMastery(item.skill()), MASTERY_NOVICE);
        if (!body.getSkillValue(item.skill()))
            body.setSkillValue(item.skill(), CombinedSkillValue(1, MASTERY_NOVICE));
    }
    const auto bag = body.inventory.tryAdd(item);
    ASSERT_TRUE(bag);
    game.goToInventory(slot);
    game.pressAndReleaseButton(BUTTON_LEFT, effect_test::point(bag));
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, item.itemId);
    game.pressAndReleaseButton(BUTTON_LEFT, {540, 180});
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    ASSERT_EQ(body.inventory.find(item.itemId).zone(), INVENTORY_ZONE_EQUIPMENT);
    game.goToGame();
}

void waitRecovery(EngineController &game, int slot) {
    for (int frame = 0; frame < 1000 && pParty->pCharacters[slot].timeToRecovery > 0_ticks; ++frame)
        game.tick();
    ASSERT_EQ(pParty->pCharacters[slot].timeToRecovery, 0_ticks);
}

void attack(EngineController &game, int target) {
    const int before = pActors[target].hp;
    for (int attempt = 0; attempt < 12 && pActors[target].hp == before; ++attempt) {
        waitRecovery(game, 0);
        game.pointMouseAtActor(target);
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick(80); // Ordinary misses may occur; bound the first successful real strike independently.
    }
    ASSERT_LT(pActors[target].hp, before);
}
} // namespace

GAME_TEST(MM8SkillItems, Native517DisarmReachesOriginalTrappedChestWithoutGrantingLearnedSkill) {
    for (bool correction : {false, true}) {
        for (int state : {0, 1, 2}) { // Functional equipment, broken equipment, backpack.
            SCOPED_TRACE(fmt::format("correction={} state={}", correction, state));
            test.prepareForNextTest();
            engine->config->gameplay.FixMM8ArtifactSkillStacking.setValue(correction);
            create(game, CLASS_MM8_DARK_ELF);
            Character &hero = pParty->pCharacters[0];
            ASSERT_GE(hero.maxSkillMastery(SKILL_TRAP_DISARM), MASTERY_NOVICE);
            hero.setSkillValue(SKILL_TRAP_DISARM, CombinedSkillValue(1, MASTERY_NOVICE));
            hero.setSkillValue(SKILL_PERCEPTION, CombinedSkillValue::none());
            hero.health = 1000; // Trap survival prerequisite; actual trap/window result remains observable.
            Item glove = effect_test::nativeItem(static_cast<ItemId>(517));
            if (state == 2)
                ASSERT_TRUE(hero.inventory.tryAdd(glove));
            else
                equip(game, 0, glove);
            if (state == 1)
                hero.inventory.find(glove.itemId)->SetBroken(); // Declared negative equipment condition.
            EXPECT_EQ(hero.GetItemsBonus(ATTRIBUTE_SKILL_TRAP_DISARM), state == 0 ? 8 : 0);
            EXPECT_EQ(hero.GetDisarmTrap(), state == 0 ? 9 : 1);
            travelToNativeMap(game, 501, pMapTable->GetMapInfo("d05.blv"));
            ASSERT_EQ(pMapTable->pInfos[engine->_currentLoadedMapId].disarmDifficulty, 1);
            standAtEventFace(game, 85); // Original trapped chest4: threshold2.
            ASSERT_TRUE(vChests[kTempleChest].Trapped());
            const auto inventory = chest_bulk::pack(*pParty);
            const auto gold = pParty->GetGold();
            auto traps = tapes.custom([] { return trapSprites(); });
            auto speech = tapes.speeches();
            test.startTaping();
            game.tick();
            pressSpace(game);
            game.tick(2);
            EXPECT_FALSE(vChests[kTempleChest].Trapped());
            if (state == 0) {
                EXPECT_EQ(chestWindow(), kTempleChest);
                EXPECT_EQ(traps, tape(0));
                EXPECT_CONTAINS(speech.flatten(), SPEECH_TRAP_DISARMED);
            } else {
                EXPECT_EQ(chestWindow(), -1);
                EXPECT_GT(traps.max(), 0);
            }
            EXPECT_EQ(hero.getSkillValue(SKILL_TRAP_DISARM), CombinedSkillValue(1, MASTERY_NOVICE));
            EXPECT_EQ(chest_bulk::pack(*pParty), inventory);
            EXPECT_EQ(pParty->GetGold(), gold);
            EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        }
    }
}

GAME_TEST(MM8SkillItems, StandardSkillSourcesUseMaximumWhileNative517ArmsmasterDeltaHasItsOwnPolicy) {
    for (bool correction : {false, true}) {
        SCOPED_TRACE(correction);
        test.prepareForNextTest();
        engine->config->gameplay.FixMM8ArtifactSkillStacking.setValue(correction);
        create(game, CLASS_MM8_KNIGHT);
        promote(5);
        site(game);
        Character &hero = pParty->pCharacters[0];
        ASSERT_EQ(hero.maxSkillMastery(SKILL_ARMSMASTER), MASTERY_GRANDMASTER);
        hero.setSkillValue(SKILL_ARMSMASTER, CombinedSkillValue(10, MASTERY_GRANDMASTER));
        hero._stats[ATTRIBUTE_MIGHT] = 13;
        hero._stats[ATTRIBUTE_ACCURACY] = 200; // Legal native stat fixture for actual melee hit admission.
        equip(game, 0, effect_test::nativeItem(normalItem(ITEM_TYPE_SINGLE_HANDED)));
        const Item boots = ordinaryBonus(ITEM_TYPE_BOOTS, ATTRIBUTE_SKILL_ARMSMASTER, 10);
        equip(game, 0, boots);
        const int ordinaryMin = hero.GetMeleeDamageMinimal();
        const int ordinaryMax = hero.GetMeleeDamageMaximal();
        EXPECT_EQ(hero.GetItemsBonus(ATTRIBUTE_SKILL_ARMSMASTER), 10);
        const int victim = game.spawnMonster(ahead(250), static_cast<MonsterId>(4), SPAWN_DUMMY)->id;
        pActors[victim].hp = pActors[victim].monsterInfo.hp = 10000; // Survive the two real attacks.
        auto hp = actorTapes.hp(victim);
        test.startTaping();
        game.tick();
        const int first = pActors[victim].hp;
        attack(game, victim);
        EXPECT_GE(first - pActors[victim].hp, ordinaryMin);
        EXPECT_LE(first - pActors[victim].hp, ordinaryMax);
        equip(game, 0, effect_test::nativeItem(static_cast<ItemId>(517)));
        // Gauntlets8 precede boots9: native folds+8 then max10; GF preserves+8 independently of that max10.
        const int bonus = correction ? 18 : 10;
        EXPECT_EQ(hero.GetItemsBonus(ATTRIBUTE_SKILL_ARMSMASTER), bonus);
        EXPECT_EQ(hero.getActualSkillValue(SKILL_ARMSMASTER), CombinedSkillValue(10 + bonus, MASTERY_GRANDMASTER));
        EXPECT_EQ(hero.GetMeleeDamageMinimal(), ordinaryMin + (correction ? 16 : 0));
        EXPECT_EQ(hero.GetMeleeDamageMaximal(), ordinaryMax + (correction ? 16 : 0));
        const int second = pActors[victim].hp;
        attack(game, victim);
        EXPECT_GE(second - pActors[victim].hp, ordinaryMin + (correction ? 16 : 0));
        EXPECT_LE(second - pActors[victim].hp, ordinaryMax + (correction ? 16 : 0));
        EXPECT_LT(hp.delta(), 0);
        EXPECT_EQ(hero.getSkillValue(SKILL_ARMSMASTER), CombinedSkillValue(10, MASTERY_GRANDMASTER));
    }
}

GAME_TEST(MM8SkillItems, TwoLegalOrdinarySkillBonusesDoNotAddOrGrantAnUnlearnedSkill) {
    create(game, CLASS_MM8_KNIGHT);
    promote(5);
    Character &hero = pParty->pCharacters[0];
    hero.setSkillValue(SKILL_ARMSMASTER, CombinedSkillValue(10, MASTERY_GRANDMASTER));
    equip(game, 0, ordinaryBonus(ITEM_TYPE_HELMET, ATTRIBUTE_SKILL_ARMSMASTER, 6));
    equip(game, 0, ordinaryBonus(ITEM_TYPE_BOOTS, ATTRIBUTE_SKILL_ARMSMASTER, 10));
    for (bool correction : {false, true}) {
        engine->config->gameplay.FixMM8ArtifactSkillStacking.setValue(correction);
        EXPECT_EQ(hero.GetItemsBonus(ATTRIBUTE_SKILL_ARMSMASTER), 10);
        EXPECT_EQ(hero.getActualSkillValue(SKILL_ARMSMASTER), CombinedSkillValue(20, MASTERY_GRANDMASTER));
    }
    hero.setSkillValue(SKILL_ARMSMASTER, CombinedSkillValue::none()); // Explicit unlearned negative prerequisite.
    EXPECT_EQ(hero.GetItemsBonus(ATTRIBUTE_SKILL_ARMSMASTER), 0);
    EXPECT_FALSE(hero.getActualSkillValue(SKILL_ARMSMASTER));
}

GAME_TEST(MM8MonsterCadence, EarnedActorKillDefersTheNextDecisionByExactlyTheGrayFaceBoundary) {
    for (bool correction : {false, true}) {
        SCOPED_TRACE(correction);
        test.prepareForNextTest();
        engine->config->gameplay.FixMM8MonsterCorpseAttack.setValue(correction);
        create(game, CLASS_MM8_CLERIC);
        promote(3);
        site(game);
        Character &hero = pParty->pCharacters[0];
        ASSERT_GE(hero.maxSkillMastery(SKILL_MIND), MASTERY_GRANDMASTER);
        hero.setSkillValue(SKILL_MIND, CombinedSkillValue(10, MASTERY_GRANDMASTER));
        hero.setSpellKnown(SPELL_MIND_BERSERK);
        hero.mana = 200;
        const int attacker = game.spawnMonster(ahead(1000), static_cast<MonsterId>(91), SPAWN_NO_RESISTANCES | SPAWN_STATIONARY)->id;
        const int victim = game.spawnMonster(ahead(1000, 120), static_cast<MonsterId>(91), SPAWN_DUMMY)->id;
        const int survivor = game.spawnMonster(ahead(1000, -160), static_cast<MonsterId>(91), SPAWN_DUMMY)->id;
        for (int id : {victim, survivor}) {
            pActors[id].monsterInfo.aiType = MONSTER_AI_WIMP;
            pActors[id].monsterInfo.movementType = MONSTER_MOVEMENT_TYPE_STATIONARY;
        }
        pActors[victim].hp = 1; // Declared vulnerable victim. Only genuine AI damage/Die may kill it.
        pActors[survivor].hp = pActors[survivor].monsterInfo.hp = 10000;
        auto states = actorTapes.aiState(attacker);
        auto target = tapes.custom([attacker] { return ai_near_actors_targets_pid[attacker]; });
        auto partyHp = charTapes.hp(0);
        auto liveHp = actorTapes.hp(survivor);
        test.startTaping();
        game.tick();
        const int mana = hero.mana;
        game.castSpell(0, SPELL_MIND_BERSERK);
        game.tick(); // Book confirmation queues the targeted window for the next ordinary frame.
        ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
        game.pointMouseAtActor(attacker);
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick(2);
        ASSERT_TRUE(pActors[attacker].buffs[ACTOR_BUFF_BERSERK].Active());
        EXPECT_EQ(hero.mana, mana - pSpellDatas[SPELL_MIND_BERSERK].mana_per_skill[MASTERY_GRANDMASTER]);
        bool killed = false;
        for (int frame = 0; frame < 1600; ++frame) {
            if (pActors[victim].IsNotAlive()) {
                killed = true;
                break;
            }
            game.tick();
        }
        ASSERT_TRUE(killed);
        EXPECT_CONTAINS(states, AttackingMelee);
        EXPECT_CONTAINS(target, Pid::actor(victim));
        EXPECT_EQ(pActors[attacker].aiState == Tethered, correction);
        if (correction)
            EXPECT_EQ(pActors[attacker].currentActionTime, std::max(0_ticks, pActors[attacker].currentActionLength - 1_ticks));
        const int corpseHp = pActors[victim].hp;
        for (int frame = 0; frame < 1600 && liveHp.delta() == 0; ++frame)
            game.tick();
        EXPECT_CONTAINS(target, Pid::actor(survivor));
        EXPECT_LT(liveHp.delta(), 0); // The frame boundary must not stall future legitimate actor blows.
        EXPECT_EQ(pActors[victim].hp, corpseHp);
        EXPECT_EQ(partyHp, tape(partyHp.front()));
        EXPECT_TRUE(hero.knowsSpell(SPELL_MIND_BERSERK));
        EXPECT_EQ(hero.getSkillValue(SKILL_MIND), CombinedSkillValue(10, MASTERY_GRANDMASTER));
    }
}

GAME_TEST(MM8MonsterCadence, PartyTargetMeleeDoesNotAcquireTheActorOnlyPause) {
    for (bool correction : {false, true}) {
        SCOPED_TRACE(correction);
        test.prepareForNextTest();
        engine->config->gameplay.FixMM8MonsterCorpseAttack.setValue(correction);
        create(game, CLASS_MM8_KNIGHT);
        site(game);
        engine->config->debug.NoDamage.setValue(false);
        Character &hero = pParty->pCharacters[0];
        hero.health = 10000;
        hero._stats[ATTRIBUTE_ENDURANCE] = 13;
        hero._stats[ATTRIBUTE_LUCK] = 13;
        const int actor = game.spawnMonster(ahead(250), static_cast<MonsterId>(4), SPAWN_DUMMY)->id;
        auto states = actorTapes.aiState(actor);
        auto hp = charTapes.hp(0);
        test.startTaping();
        game.tick();
        for (int frame = 0; frame < 1000 && hero.health == 10000; ++frame)
            game.tick();
        EXPECT_CONTAINS(states, AttackingMelee);
        EXPECT_LT(hp.delta(), 0);
        EXPECT_EQ(ai_near_actors_targets_pid[actor], Pid::character(0));
        EXPECT_NE(pActors[actor].aiState, Tethered);
    }
}

GAME_TEST(MM8ProjectileOwner, NativeLastBodyKeepsImpactEquipmentThroughRealAirborneDismissalAndCompaction) {
    create(game, CLASS_MM8_DARK_ELF);
    site(game);
    engine->config->gameplay.FixMM8InactivePlayersActing.setValue(true); // Existing recovering-portrait input prerequisite.
    // Retained49 is the last native record, originally a Dragon whose body cannot wear a bow. This tests stable
    // projectile ownership, not that authored career: class, legal native archer appearance and skills are fixtures.
    const auto originalInstance = pParty->pCharacters.mm8BindingForRoster(49).instanceId;
    EXPECT_EQ(pParty->pCharacters.rosterAt(49).classType, CLASS_MM8_DRAGON);
    EXPECT_FALSE(mm8::canWearByAppearance(pParty->pCharacters.rosterAt(49).uCurrentFace, ITEM_TYPE_BOW));
    const int face = pParty->pCharacters.rosterAt(0).uCurrentFace;
    const int voice = pParty->pCharacters.rosterAt(0).uVoiceID;
    const Sex sex = pParty->pCharacters.rosterAt(0).uSex;
    ASSERT_TRUE(mm8::canWearByAppearance(face, ITEM_TYPE_BOW));
    const std::array<size_t, 3> order = {0, 49, 7};
    for (size_t roster : order) {
        Character &body = pParty->pCharacters.rosterAt(roster);
        body.classType = CLASS_MM8_DARK_ELF;
        body.mm8ClassForm.reset();
        body.uCurrentFace = body.uPrevFace = face;
        body.uVoiceID = body.uPrevVoiceID = voice;
        body.uSex = sex;
        body.mm8Appearance.reset();
        body.mm8PreviousAppearance.reset();
        body.inventory.clear();
        body.conditions.resetAll();
        body.pCharacterBuffs.fill(SpellBuff{});
        body.mm8CharacterBuffs.fill(SpellBuff{});
        body.setSkillValue(SKILL_REGENERATION, CombinedSkillValue::none());
        body.health = 1000;
        body.mana = 17;
        body._stats[ATTRIBUTE_ACCURACY] = 2000;
        body.setSkillValue(SKILL_BOW, CombinedSkillValue(1, MASTERY_NOVICE));
        body.timeToRecovery = 0_ticks;
    }
    EXPECT_EQ(pParty->pCharacters.mm8BindingForRoster(49).instanceId, originalInstance);
    EXPECT_EQ(pParty->pCharacters.mm8BindingForRoster(49).rosterIndex, 49u);
    pParty->pCharacters.setActiveRosterIds(order);
    pParty->setActiveCharacterIndex(0);
    for (size_t slot = 0; slot < order.size(); ++slot)
        GameUI_ReloadPlayerPortraits(slot, pParty->pCharacters[slot].uCurrentFace);
    std::optional<ItemId> weak;
    std::optional<ItemId> strong;
    for (int native = 1; native <= 151; ++native) {
        const auto id = static_cast<ItemId>(native);
        if (pItemTable->items[id].type != ITEM_TYPE_BOW)
            continue;
        if (!weak || Item(id).GetDamageMod() + Item(id).GetDamageDice() < Item(*weak).GetDamageMod() + Item(*weak).GetDamageDice())
            weak = id;
    }
    ASSERT_TRUE(weak);
    const int launchMax = Item(*weak).GetDamageMod() + Item(*weak).GetDamageDice() * Item(*weak).GetDamageRoll();
    for (int native = 1; native <= 151; ++native) {
        const auto id = static_cast<ItemId>(native);
        if (pItemTable->items[id].type == ITEM_TYPE_BOW && Item(id).GetDamageMod() + Item(id).GetDamageDice() > launchMax) {
            strong = id;
            break;
        }
    }
    ASSERT_TRUE(strong); // Independently disjoint original template damage intervals, not modified weapon definitions.
    equip(game, 1, effect_test::nativeItem(*weak));
    Character &departing = pParty->pCharacters.rosterAt(49);
    departing._ranged_atk_bonus = 127; // Valid native signed-byte hit reserve; not extra damage.
    const auto strongerBag = departing.inventory.tryAdd(effect_test::nativeItem(*strong));
    ASSERT_TRUE(strongerBag);
    const Pointi cell = effect_test::point(strongerBag);
    const int target = game.spawnMonster(ahead(4000), static_cast<MonsterId>(4), SPAWN_DUMMY)->id;
    pActors[target].hp = pActors[target].monsterInfo.hp = 10000;
    pActors[target].aiState = Standing;
    pActors[target].currentActionTime = 0_ticks;
    pActors[target].currentActionLength = Duration::fromMinutes(5); // Declared stationary collision target; no AI RNG while airborne.
    const Pid source = mm8::worldCharacterSource(pParty->pCharacters, 1);
    // MM8 world provenance encodes the retained record, beyond the legacy occupied-character helper range.
    ASSERT_EQ(source, Pid(OBJECT_Character, 49));
    auto hp = actorTapes.hp(target);
    auto flights = tapes.custom([source] {
        AccessibleVector<ItemId> result;
        for (const auto &sprite : pSpriteObjects)
            if (sprite.uObjectDescID && sprite.uSpellID == SPELL_BOW_ARROW && sprite.spell_caster_pid == source)
                result.push_back(sprite.containing_item.itemId);
        return result;
    });
    test.startTaping();
    game.tick();
    game.goToGame();
    if (!pParty->hasActiveCharacter() || pParty->activeCharacterIndex() != 1) {
        game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_2);
        game.tick();
    }
    ASSERT_TRUE(pParty->hasActiveCharacter());
    ASSERT_EQ(pParty->activeCharacterIndex(), 1);
    game.pointMouseAtActor(target);
    game.pressAndReleaseKey(PlatformKey::KEY_A);
    game.tick(2);
    ASSERT_TRUE(flights.flatten().contains(*weak));
    ASSERT_EQ(pActors[target].hp, 10000);
    // Actual inventory input changes the native impact-time bow while the original weak-bow copy remains airborne.
    auto displacedRaw = chest_bulk::raw(*departing.inventory.entry(ITEM_SLOT_BOW));
    displacedRaw.setRawByte(MM8ItemByte::BODY_SLOT, 0); // Native paperdoll take clears only its equipment anchor.
    game.goToInventory(1);
    game.pressAndReleaseButton(BUTTON_LEFT, cell);
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, *strong);
    game.pressAndReleaseButton(BUTTON_LEFT, {540, 180});
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, *weak);
    ASSERT_EQ(chest_bulk::raw(pParty->pPickedItem), displacedRaw);
    ASSERT_EQ(departing.inventory.entry(ITEM_SLOT_BOW)->itemId, *strong);
    // Paperdoll swapping resets the cursor grab offset. A pickup center can snap to the adjacent placement cell;
    // top-left+1 stays inside the freed cell for every native icon offset in[-9,9].
    game.pressAndReleaseButton(BUTTON_LEFT, cell - Pointi(15, 15));
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    ASSERT_EQ(departing.inventory.entry(ITEM_SLOT_BOW)->itemId, *strong);
    ASSERT_EQ(chest_bulk::raw(*departing.inventory.find(*weak)), displacedRaw);
    ASSERT_EQ(pActors[target].hp, 10000); // No impact before the membership boundary.
    const auto bowBeforeDismissal = chest_bulk::raw(*departing.inventory.entry(ITEM_SLOT_BOW));
    const auto weakBeforeDismissal = chest_bulk::raw(*departing.inventory.find(*weak));
    const auto sourceBinding = pParty->pCharacters.mm8BindingForRoster(49);
    game.pressGuiButton("CharacterWindow_Dismiss");
    game.tick();
    ASSERT_EQ(pParty->pCharacters.size(), 3u);
    game.pressGuiButton("CharacterWindow_Dismiss");
    game.tick();
    ASSERT_EQ(pParty->pCharacters.size(), 2u);
    EXPECT_EQ(pParty->pCharacters.rosterIdAt(1), 7u);
    EXPECT_FALSE(pParty->pCharacters.activeIndexForRoster(49));
    const auto &retainedBinding = pParty->pCharacters.mm8BindingForRoster(49);
    EXPECT_EQ(retainedBinding.instanceId, sourceBinding.instanceId);
    EXPECT_EQ(retainedBinding.definitionId, sourceBinding.definitionId);
    EXPECT_EQ(retainedBinding.definitionVersion, sourceBinding.definitionVersion);
    EXPECT_EQ(retainedBinding.rosterIndex, sourceBinding.rosterIndex);
    EXPECT_EQ(chest_bulk::raw(*departing.inventory.entry(ITEM_SLOT_BOW)), bowBeforeDismissal);
    EXPECT_EQ(chest_bulk::raw(*departing.inventory.find(*weak)), weakBeforeDismissal);
    EXPECT_EQ(&mm8::resolveWorldCharacterSource(pParty->pCharacters, source), &departing);
    EXPECT_FALSE(mm8::activeSlotForWorldCharacterSource(pParty->pCharacters, source));
    // Isolate the already-genuine projectile contact from a random to-hit miss. This controls the draw, never the
    // launch, source, target, flight, collision or damage publication. The target's declared action window stays idle.
    auto *random = application->component<EngineRandomComponent>();
    const auto previousRandom = random->captureGameplayState();
    MM_AT_SCOPE_EXIT(random->setType(previousRandom.type); random->restoreGameplayState(previousRandom));
    const int hitBound = pActors[target].monsterInfo.ac + 2 * departing.GetRangedAttack() + 30;
    ASSERT_GT(hitBound / 2, 2 * pActors[target].monsterInfo.ac + 50);
    random->setType(RANDOM_ENGINE_SEQUENTIAL);
    random->restoreGameplayState({RANDOM_ENGINE_SEQUENTIAL, {}, static_cast<unsigned>(hitBound / 2)});
    game.goToGame();
    game.tick(180);
    const int lost = 10000 - pActors[target].hp;
    const Item impact(*strong);
    EXPECT_GE(lost, impact.GetDamageMod() + impact.GetDamageDice());
    EXPECT_LE(lost, impact.GetDamageMod() + impact.GetDamageDice() * impact.GetDamageRoll());
    EXPECT_GT(lost, launchMax); // Launch-time weak bow and compacted successor7 (no bow) cannot satisfy this.
    EXPECT_LT(hp.delta(), 0);
    EXPECT_CONTAINS(flights.flatten(), *weak);
    EXPECT_EQ(departing.inventory.entry(ITEM_SLOT_BOW)->itemId, *strong);
    EXPECT_EQ(chest_bulk::raw(*departing.inventory.entry(ITEM_SLOT_BOW)), bowBeforeDismissal);
    EXPECT_EQ(chest_bulk::raw(*departing.inventory.find(*weak)), weakBeforeDismissal);
    EXPECT_EQ(departing.mana, 17);
    EXPECT_EQ(pParty->pCharacters.rosterAt(7).mana, 17);
    EXPECT_FALSE(pParty->pCharacters.rosterAt(7).inventory.entry(ITEM_SLOT_BOW));
}


GAME_TEST(MM8SkillItems, Native502IndependentArmsmasterComposesWith517AndOrdinaryMaximumInBothPolicies) {
    create(game, CLASS_MM8_KNIGHT);
    promote(5);
    auto &hero = pParty->pCharacters[0];
    ASSERT_GE(hero.maxSkillMastery(SKILL_ARMSMASTER), MASTERY_GRANDMASTER);
    hero.setSkillValue(SKILL_ARMSMASTER, CombinedSkillValue(10, MASTERY_GRANDMASTER));
    ASSERT_NO_FATAL_FAILURE(equip(game, 0, effect_test::nativeItem(static_cast<ItemId>(502))));
    ASSERT_NO_FATAL_FAILURE(equip(game, 0, effect_test::nativeItem(static_cast<ItemId>(517))));
    ASSERT_NO_FATAL_FAILURE(equip(game, 0, ordinaryBonus(ITEM_TYPE_BOOTS, ATTRIBUTE_SKILL_ARMSMASTER, 10)));
    const auto source = chest_bulk::pack(*pParty);
    for (bool correction : {false, true}) {
        engine->config->gameplay.FixMM8ArtifactSkillStacking.setValue(correction);
        // Native502+7 stays independent, while517+8 precedes the ordinary boots maximum10.
        EXPECT_EQ(hero.GetItemsBonus(ATTRIBUTE_SKILL_ARMSMASTER), correction ? 25 : 17);
        EXPECT_EQ(hero.getActualSkillValue(SKILL_ARMSMASTER), CombinedSkillValue(correction ? 35 : 27, MASTERY_GRANDMASTER));
        hero.inventory.find(static_cast<ItemId>(502))->SetBroken();
        EXPECT_EQ(hero.GetItemsBonus(ATTRIBUTE_SKILL_ARMSMASTER), correction ? 18 : 10);
        hero.inventory.find(static_cast<ItemId>(502))->flags &= ~ITEM_BROKEN;
        EXPECT_EQ(chest_bulk::pack(*pParty), source);
    }
    hero.setSkillValue(SKILL_ARMSMASTER, CombinedSkillValue::none());
    EXPECT_EQ(hero.GetItemsBonus(ATTRIBUTE_SKILL_ARMSMASTER), 0);
    EXPECT_FALSE(hero.getActualSkillValue(SKILL_ARMSMASTER));
    testing::Test::RecordProperty("initialized_games", 1);
}


GAME_TEST(MM8SkillItems, LegalNativeAndSpecialWaterSourcesReplaceOneRawHalfRankPoolWithoutGrantingOrTruncatingStoredSkill) {
    create(game, CLASS_MM8_NECROMANCER);
    auto &hero = pParty->pCharacters[0];
    ASSERT_GE(hero.maxSkillMastery(SKILL_WATER), MASTERY_NOVICE);
    ASSERT_NO_FATAL_FAILURE(equip(game, 0, effect_test::nativeItem(static_cast<ItemId>(530))));
    ASSERT_NO_FATAL_FAILURE(equip(game, 0, effect_test::nativeItem(static_cast<ItemId>(535))));
    Item ring = effect_test::nativeItem(normalItem(ITEM_TYPE_RING));
    ring.specialEnchantment = ITEM_ENCHANTMENT_OF_WATER_MAGIC; // Declared legal native special-enchantment acquisition.
    ASSERT_NO_FATAL_FAILURE(equip(game, 0, ring));
    const auto sources = std::array{static_cast<ItemId>(530), static_cast<ItemId>(535), ring.itemId};
    const auto original = chest_bulk::pack(*pParty);
    int rows = 0;
    for (int rank : {0, 1, 2, 59, 60, 61, 62, 63}) {
        const auto stored = rank ? CombinedSkillValue(rank, MASTERY_NOVICE) : CombinedSkillValue();
        hero.setSkillValue(SKILL_WATER, stored);
        for (int mask = 0; mask < 8; ++mask) {
            SCOPED_TRACE(fmt::format("rank{} brokenMask{}", rank, mask));
            for (size_t index = 0; index < sources.size(); ++index) {
                auto item = hero.inventory.find(sources[index]);
                item->flags &= ~ITEM_BROKEN;
                if (mask & (1 << index))
                    item->SetBroken();
            }
            const int half = mask == 7 ? 0 : rank / 2;
            EXPECT_EQ(hero.GetItemsBonus(ATTRIBUTE_SKILL_WATER), half);
            EXPECT_EQ(hero.getActualSkillValue(SKILL_WATER), rank ?
                CombinedSkillValue(std::min(60, rank + half), MASTERY_NOVICE) : CombinedSkillValue());
            EXPECT_EQ(hero.getSkillValue(SKILL_WATER), stored);
            ++rows;
        }
    }
    for (ItemId id : sources)
        hero.inventory.find(id)->flags &= ~ITEM_BROKEN;
    EXPECT_EQ(chest_bulk::pack(*pParty), original);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("native_special_half_pool_states", rows);
}
