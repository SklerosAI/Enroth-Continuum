#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <numbers>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8EnvironmentTestHelpers.h"
#include "MM8ProfileTestHelpers.h"

#include "Engine/Graphics/LocationFunctions.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/MM8/MM8CharacterClass.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Objects/ItemEnumFunctions.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Snapshots/MM8ItemSnapshot.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Tables/DecorationTable.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/ItemGrid.h"
#include "GUI/UI/UIGame.h"

namespace equipment_selection {

ItemId weapon(Skill skill) {
    for (ItemId id : pItemTable->items.indices())
        if (pItemTable->items[id].skill == skill && pItemTable->items[id].type == ITEM_TYPE_SINGLE_HANDED &&
            pItemTable->items[id].rarity == RARITY_COMMON)
            return id;
    throw Exception("Native equipment selection fixture has no ordinary one-handed weapon for {}", std::to_underlying(skill));
}

std::string raw(const Item &item, bool normalizeBody = false) {
    auto record = captureMM8WorldItem(item, mm8::liveInventoryContext());
    if (normalizeBody)
        record.setRawByte(MM8ItemByte::BODY_SLOT, 0); // Equipping/removal alone owns this one native role byte.
    return std::string(reinterpret_cast<const char *>(record.bytes().data()), record.bytes().size());
}

std::vector<std::string> owned() {
    std::vector<std::string> result;
    for (auto entry : pParty->pCharacters[0].inventory.entries())
        result.push_back(raw(*entry, true));
    if (pParty->pPickedItem.itemId != ITEM_NULL)
        result.push_back(raw(pParty->pPickedItem, true));
    std::ranges::sort(result);
    return result;
}

std::map<size_t, std::vector<std::string>> allOwned() {
    std::map<size_t, std::vector<std::string>> result;
    for (size_t roster = 0; roster < pParty->pCharacters.rosterSize(); ++roster) {
        auto &items = result[roster];
        for (auto entry : pParty->pCharacters.rosterAt(roster).inventory.entries())
            items.push_back(raw(*entry));
        std::ranges::sort(items);
    }
    return result;
}

std::map<int, std::string> inventory() {
    std::map<int, std::string> result;
    for (auto entry : pParty->pCharacters[0].inventory.entries()) {
        const auto rect = entry.geometry();
        result[entry.index()] = fmt::format("{}:{}:{}:{}:{}:{}:", std::to_underlying(entry.zone()),
            std::to_underlying(entry.slot()), rect.x, rect.y, rect.w, rect.h) + raw(*entry);
    }
    return result;
}

void grant(ItemId id) {
    Item item;
    mm8::setItemIdIntoNull(&item, id, std::to_underlying(ITEM_IDENTIFIED));
    item.mm8RawRecord->setRawByte(MM8ItemByte::PADDING, 0xB7);
    item.mm8RawRecord->setRawByte(MM8ItemByte::OWNER, 13);
    ASSERT_TRUE(pParty->pCharacters[0].inventory.tryAdd(item)); // Declared native gear/opaque-byte witness.
}

void pick(EngineController &game, ItemId id) {
    const auto entry = pParty->pCharacters[0].inventory.find(id);
    ASSERT_TRUE(entry);
    ASSERT_EQ(entry.zone(), INVENTORY_ZONE_GRID);
    game.pressAndReleaseButton(BUTTON_LEFT,
        characterInventoryGridOrigin(GameTitle::MM8) + entry.geometry().topLeft() * 32 + Pointi(16, 16));
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, id);
}

void body(EngineController &game, bool offhand) {
    game.pressAndReleaseButton(BUTTON_LEFT, {offhand ? 580 : 540, 180});
    game.tick();
}

void prepareSpear(EngineController &game, Skill candidate) {
    createClassProfileHero(game);
    game.runGameRoutine([] {
        const size_t roster = pParty->pCharacters.rosterIdAt(0);
        const auto source = mm8::characterClassIdentity(pParty->pCharacters[0]);
        ASSERT_EQ(source.nativeShadow, 4);
        const std::array request = {mm8::CharacterClassTransitionRequest{
            pParty->pCharacters.mm8BindingForRoster(roster).instanceId, source, {5, std::nullopt}}};
        auto promotion = mm8::prepareCharacterClassPromotions(request);
        ASSERT_TRUE(promotion.commit()); // Declared native Champion prerequisite, not an earned quest reward.
    });
    auto &hero = pParty->pCharacters[0];
    // Declared legal native mastery and gear prerequisites; neither promotion nor teacher acquisition is claimed.
    hero.inventory.clear();
    hero.setSkillValue(SKILL_SPEAR, CombinedSkillValue(4, MASTERY_NOVICE));
    const auto mastery = candidate == SKILL_SWORD ? MASTERY_MASTER : MASTERY_EXPERT;
    ASSERT_GE(hero.maxSkillMastery(candidate), mastery);
    ASSERT_GE(hero.maxSkillMastery(SKILL_SPEAR), MASTERY_MASTER);
    hero.setSkillValue(candidate, CombinedSkillValue(4, mastery));
    grant(weapon(SKILL_SPEAR));
    grant(weapon(candidate));
    game.goToInventory(0);
    pick(game, weapon(SKILL_SPEAR));
    body(game, false);
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    ASSERT_TRUE(hero.inventory.entry(ITEM_SLOT_MAIN_HAND));
    ASSERT_EQ(hero.inventory.entry(ITEM_SLOT_MAIN_HAND)->skill(), SKILL_SPEAR);
    ASSERT_FALSE(hero.inventory.entry(ITEM_SLOT_OFF_HAND));
    pick(game, weapon(candidate));
}

Pid keyboardPick() {
    return engine->PickKeyboard(engine->config->gameplay.KeyboardInteractionDepth.value(),
        &vis_decoration_noevent_filter, &vis_door_filter).pid;
}

bool aimDecoration(EngineController &game, int id) {
    const auto &decoration = pLevelDecorations[id];
    const auto &data = *pDecorationTable->decoration(decoration.uDecorationDescID);
    const Vec3f target = decoration.vPosition + Vec3f(0, 0, data.uDecorationHeight / 2);
    for (Vec2f side : {Vec2f(-1, 0), Vec2f(1, 0), Vec2f(0, -1), Vec2f(0, 1)}) {
        const Vec3f stand = decoration.vPosition + Vec3f(side.x * 220, side.y * 220, 0);
        const Vec3f delta = target - stand - Vec3f(0, 0, pParty->eyeLevel);
        const int yaw = std::lround(std::atan2(delta.y, delta.x) * 180 / std::numbers::pi);
        const int aim = std::clamp<int>(std::lround(std::atan2(delta.z, delta.xy().length()) * 180 / std::numbers::pi), -40, 40);
        for (int pitch : {aim, 0, -20, 20}) {
            game.teleportTo(engine->_currentLoadedMapId, stand, yaw, pitch); // Declared standing position, native geometry.
            game.tick();
            if (keyboardPick() == Pid(OBJECT_Decoration, id))
                return true;
        }
    }
    return false;
}

void emptyPlane(EngineController &game) {
    createClassProfileHero(game);
    engine->config->debug.NoActors.setValue(true);
    game.teleportTo(pMapTable->GetMapInfo("pbp.odm"), {13858, -19595, 1}, 90); // Existing native exit placement.
    engine->config->debug.NoActors.setValue(false);
    engine->config->debug.NoDamage.setValue(false);
}

} // namespace equipment_selection

GAME_TEST(MM8EquipmentSelection, LowSpearMainHandReplacementUsesFixWithoutLosingEitherNativeOwner) {
    for (bool fix : {true, false}) {
        for (Skill candidate : {SKILL_SWORD, SKILL_DAGGER}) {
            SCOPED_TRACE(fix);
            SCOPED_TRACE(std::to_underlying(candidate));
            test.prepareForNextTest();
            engine->config->gameplay.FixMM8SpearReplacement.setValue(fix);
            equipment_selection::prepareSpear(game, candidate);
            const auto before = equipment_selection::inventory();
            const auto owners = equipment_selection::owned();
            const auto cursor = equipment_selection::raw(pParty->pPickedItem);
            const auto gold = pParty->GetGold();
            equipment_selection::body(game, false);
            auto &hero = pParty->pCharacters[0];
            if (fix) {
                ASSERT_TRUE(hero.inventory.entry(ITEM_SLOT_MAIN_HAND));
                ASSERT_EQ(hero.inventory.entry(ITEM_SLOT_MAIN_HAND)->skill(), candidate);
                EXPECT_EQ(pParty->pPickedItem.itemId, equipment_selection::weapon(SKILL_SPEAR));
                EXPECT_EQ(pParty->pPickedItem.mm8RawRecord->rawByte(MM8ItemByte::BODY_SLOT), 0);
                game.pressAndReleaseButton(BUTTON_LEFT, characterInventoryGridOrigin(GameTitle::MM8) + Pointi(1, 1));
                game.tick(); // Paperdoll swaps reset the grab offset: anchor inside the original top-left cell.
                ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
                const auto returned = hero.inventory.find(equipment_selection::weapon(SKILL_SPEAR));
                ASSERT_TRUE(returned);
                EXPECT_EQ(returned.zone(), INVENTORY_ZONE_GRID);
                EXPECT_EQ(returned.geometry().topLeft(), Pointi(0, 0));
            } else {
                EXPECT_EQ(equipment_selection::inventory(), before);
                EXPECT_EQ(equipment_selection::raw(pParty->pPickedItem), cursor);
            }
            EXPECT_FALSE(hero.inventory.entry(ITEM_SLOT_OFF_HAND));
            EXPECT_EQ(equipment_selection::owned(), owners);
            EXPECT_EQ(pParty->GetGold(), gold);
        }
    }
}

GAME_TEST(MM8EquipmentSelection, ActualOffhandAdditionStillNeedsMasterSpearInBothSettings) {
    for (bool fix : {true, false}) {
        for (Skill candidate : {SKILL_SWORD, SKILL_DAGGER}) {
            SCOPED_TRACE(fix);
            SCOPED_TRACE(std::to_underlying(candidate));
            test.prepareForNextTest();
            engine->config->gameplay.FixMM8SpearReplacement.setValue(fix);
            equipment_selection::prepareSpear(game, candidate);
            const auto before = equipment_selection::inventory();
            const auto owners = equipment_selection::owned();
            const auto cursor = equipment_selection::raw(pParty->pPickedItem);
            equipment_selection::body(game, true);
            EXPECT_EQ(equipment_selection::inventory(), before);
            EXPECT_EQ(equipment_selection::raw(pParty->pPickedItem), cursor);
            auto &hero = pParty->pCharacters[0];
            hero.setSkillValue(SKILL_SPEAR, CombinedSkillValue(4, MASTERY_MASTER)); // Declared legal mastery prerequisite.
            equipment_selection::body(game, true);
            ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
            EXPECT_EQ(hero.inventory.entry(ITEM_SLOT_MAIN_HAND)->skill(), SKILL_SPEAR);
            ASSERT_TRUE(hero.inventory.entry(ITEM_SLOT_OFF_HAND));
            EXPECT_EQ(hero.inventory.entry(ITEM_SLOT_OFF_HAND)->skill(), candidate);
            EXPECT_EQ(equipment_selection::owned(), owners);
        }
    }
}

GAME_TEST(MM8EquipmentSelection, DecorationIdAloneDoesNotSelectButNativeEventsAndIntrinsicInteractionsStillWork) {
    for (bool fix : {true, false}) {
        SCOPED_TRACE(fix);
        test.prepareForNextTest();
        createClassProfileHero(game);
        engine->config->debug.NoDamage.setValue(true); // Isolate the declared standing fixture from unrelated hazards.
        engine->config->debug.NoActors.setValue(true); // This contract selects native decoration geometry, not combatants.
        int selected = -1;
        int attempted = 0;
        for (int id = 0; id < static_cast<int>(pLevelDecorations.size()) && attempted < 16; ++id) {
            auto &decoration = pLevelDecorations[id];
            const auto *data = pDecorationTable->decoration(decoration.uDecorationDescID);
            if (decoration.IsInteractive() || decoration.uEventID || (decoration.uFlags & LEVEL_DECORATION_INVISIBLE) ||
                data->dontDraw() || data->uDecorationHeight < 32 || data->uDecorationHeight > 600 || !data->uSpriteID)
                continue;
            ++attempted;
            const auto oldId = decoration.uCog;
            decoration.uCog = 77; // Declared native ID-only fixture on an original visible decoration; no program edits.
            engine->config->gameplay.FixMM8DecorationIdInteraction.setValue(false);
            if (equipment_selection::aimDecoration(game, id)) {
                engine->config->gameplay.FixMM8DecorationIdInteraction.setValue(true);
                if (!equipment_selection::keyboardPick()) {
                    selected = id; // Nothing else lies on this bounded native interaction ray.
                    break;
                }
            }
            decoration.uCog = oldId;
        }
        ASSERT_GE(selected, 0);
        const auto expected = Pid(OBJECT_Decoration, selected);
        auto &decoration = pLevelDecorations[selected];
        ASSERT_FALSE(decoration.IsInteractive());
        ASSERT_EQ(decoration.uEventID, 0);
        engine->config->gameplay.FixMM8DecorationIdInteraction.setValue(fix);
        EXPECT_EQ(equipment_selection::keyboardPick(), fix ? Pid() : expected);
        const auto mapBefore = engine->_persistentVariables.mapVars;
        const auto decorBefore = engine->_persistentVariables.decorVars;
        const auto items = equipment_selection::allOwned();
        const auto gold = pParty->GetGold();
        game.pressAndReleaseKey(PlatformKey::KEY_SPACE); // Actual onPressSpace uses this same selection filter.
        game.tick(2);
        EXPECT_EQ(current_screen_type, SCREEN_GAME);
        EXPECT_EQ(engine->_persistentVariables.mapVars, mapBefore);
        EXPECT_EQ(engine->_persistentVariables.decorVars, decorBefore);
        EXPECT_EQ(equipment_selection::allOwned(), items);
        EXPECT_EQ(pParty->GetGold(), gold);
        EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        // Positive event-field fixture uses the unchanged original island Luck-well event102. It must work even
        // on this intrinsically noninteractive decoration, with zero native ID. This is not a newly authored event.
        decoration.uCog = 0;
        decoration.uEventID = 102;
        ASSERT_FALSE(engine->_localEventMap.function(102).empty());
        pParty->pCharacters[0]._stats[ATTRIBUTE_LUCK] = 14;
        ASSERT_TRUE(equipment_selection::aimDecoration(game, selected));
        ASSERT_EQ(equipment_selection::keyboardPick(), expected);
        game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
        game.tick(2);
        EXPECT_EQ(pParty->pCharacters[0]._stats[ATTRIBUTE_LUCK], 16);
        EXPECT_EQ(pParty->pCharacters[0].GetBaseStat(ATTRIBUTE_LUCK), 16);
        // Separate intrinsic positive: the original temple-island barrel has no event field or native ID. Its
        // native global event and one-time emptiness remain reachable under either setting.
        const int barrel = decorationAt({3744, 14632, 544});
        auto &nativeBarrel = pLevelDecorations[barrel];
        ASSERT_TRUE(nativeBarrel.IsInteractive());
        nativeBarrel.uCog = 0;
        nativeBarrel.uEventID = 0;
        nativeBarrel.uFlags &= ~LEVEL_DECORATION_INVISIBLE;
        engine->_persistentVariables.decorVars[nativeBarrel.eventVarId] = decorationEventState(269); // Native Might barrel.
        const int might = pParty->pCharacters[0]._stats[ATTRIBUTE_MIGHT];
        ASSERT_TRUE(equipment_selection::aimDecoration(game, barrel));
        ASSERT_EQ(equipment_selection::keyboardPick(), Pid(OBJECT_Decoration, barrel));
        game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
        game.tick(2);
        EXPECT_EQ(pParty->pCharacters[0]._stats[ATTRIBUTE_MIGHT], might + 2);
        EXPECT_EQ(decorationEvent(barrel), 268);
        EXPECT_EQ(equipment_selection::allOwned(), items);
        EXPECT_EQ(pParty->GetGold(), gold);
    }
}

GAME_TEST(MM8EquipmentSelection, ActualNativeHitsWithZeroEnduranceRecoveryKeepSelectedRetainedNonfrontMember) {
    for (bool projectile : {false, true}) {
        for (int endurance : {500, 15}) {
            SCOPED_TRACE(projectile);
            SCOPED_TRACE(endurance);
            test.prepareForNextTest();
            equipment_selection::emptyPlane(game);
            // Ithilgore is native roster8. Its original Dragon class, appearance and retained instance survive;
            // occupancy, young age, durable health and Endurance are explicit native-valid combat prerequisites.
            pParty->pCharacters.setActiveRosterIds(std::array<size_t, 2>{0, 8});
            for (size_t slot = 0; slot < pParty->pCharacters.size(); ++slot)
                GameUI_ReloadPlayerPortraits(slot, pParty->pCharacters[slot].uCurrentFace);
            auto &target = pParty->pCharacters[1];
            ASSERT_EQ(target.classType, CLASS_MM8_DRAGON);
            target.conditions.resetAll();
            target.inventory.clear();
            target.pCharacterBuffs.fill(SpellBuff{});
            target.mm8CharacterBuffs.fill(SpellBuff{});
            target._stats[ATTRIBUTE_ENDURANCE] = endurance;
            target._statBonuses[ATTRIBUTE_ENDURANCE] = 0;
            target.uBirthYear = pParty->uCurrentYear - 20;
            target.sAgeModifier = 0;
            for (auto &body : pParty->pCharacters)
                body.health = 1000;
            for (int frame = 0; frame < 1000 && target.timeToRecovery > 0_ticks; ++frame)
                game.tick(); // Let any imported native recovery expire; never forge a zero-recovery state.
            ASSERT_EQ(target.timeToRecovery, 0_ticks);
            const int recoveryTicks = 20 - target.GetParameterBonus(target.GetActualEndurance());
            if (endurance == 500)
                ASSERT_LE(recoveryTicks, 0);
            else
                ASSERT_GT(recoveryTicks, 0);
            game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_2);
            game.tick(2);
            ASSERT_EQ(pParty->activeCharacterIndex(), 1);
            const auto instance = pParty->pCharacters.mm8BindingForRoster(8).instanceId;
            const Vec3f facing(0, 1, 0); // Native placement above faces north/yaw90.
            const int attacker = game.spawnMonster(pParty->pos + facing * (projectile ? 650 : 250),
                static_cast<MonsterId>(43), SPAWN_DUMMY)->id;
            auto &hunter = pActors[attacker];
            ASSERT_EQ(std::to_underlying(hunter.monsterInfo.attackPreferences), 0x80); // Native Dragon preference.
            ASSERT_TRUE(target.matchesAttackPreference(static_cast<MonsterAttackPreference>(0x80)));
            ASSERT_FALSE(pParty->pCharacters[0].matchesAttackPreference(static_cast<MonsterAttackPreference>(0x80)));
            // Explicit physical attack-source fixture, retaining the native Dragon Hunter and its target preference.
            hunter.monsterInfo.level = 100;
            hunter.monsterInfo.attack1Type = DAMAGE_PHYSICAL;
            hunter.monsterInfo.attack1DamageDiceRolls = 1;
            hunter.monsterInfo.attack1DamageDiceSides = 1;
            hunter.monsterInfo.attack1DamageBonus = 20;
            hunter.monsterInfo.attack1MissileType = projectile ? MONSTER_PROJECTILE_ARROW : MONSTER_PROJECTILE_NONE;
            hunter.monsterInfo.attack2Chance = 0;
            hunter.monsterInfo.spell1UseChance = 0;
            hunter.monsterInfo.spell2UseChance = 0;
            hunter.monsterInfo.specialAttackType = SPECIAL_ATTACK_NONE;
            const auto items = equipment_selection::allOwned();
            const auto mana = target.mana;
            auto hp = charTapes.hp(1);
            auto frontHp = charTapes.hp(0);
            auto recovery = charTapes.isRecovering(1);
            auto selection = tapes.custom([] {
                return pParty->hasActiveCharacter() ? static_cast<int>(pParty->pCharacters.rosterIdAt(pParty->activeCharacterIndex())) : -1;
            });
            auto state = actorTapes.aiState(attacker);
            auto flights = tapes.custom([attacker] {
                std::vector<Pid> result;
                for (const auto &sprite : pSpriteObjects)
                    if (sprite.uObjectDescID && sprite.spriteId != SPRITE_NULL && sprite.spell_caster_pid == Pid::actor(attacker))
                        result.push_back(sprite.spell_caster_pid);
                return result;
            });
            test.startTaping();
            game.tick();
            for (int frame = 0; frame < 1000 && hp.delta() == 0; ++frame)
                game.tick(); // Actual AI windup/projectile/hit, never SetRecoveryTime or a direct damage call.
            ASSERT_LT(hp.delta(), 0);
            EXPECT_EQ(frontHp, tape(1000));
            EXPECT_CONTAINS(state, projectile ? AttackingRanged1 : AttackingMelee);
            if (projectile)
                EXPECT_CONTAINS(flights.flatten(), Pid::actor(attacker));
            if (endurance == 500) {
                EXPECT_EQ(recovery, tape(false));
                EXPECT_EQ(target.timeToRecovery, 0_ticks);
                EXPECT_EQ(selection, tape(8));
                EXPECT_EQ(pParty->activeCharacterIndex(), 1);
            } else {
                EXPECT_CONTAINS(recovery, true); // Positive native hit-recovery control still switches selection.
                EXPECT_EQ(selection.back(), 0);
            }
            EXPECT_EQ(pParty->pCharacters.mm8BindingForRoster(8).instanceId, instance);
            EXPECT_EQ(equipment_selection::allOwned(), items);
            EXPECT_EQ(target.mana, mana);
            EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        }
    }
}
