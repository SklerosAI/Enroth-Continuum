#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <map>
#include <numbers>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8EnvironmentTestHelpers.h"
#include "MM8ProfileTestHelpers.h"
#include "MM8ItemEffectTestHelpers.h"
#include "OffscreenCaptureForTest.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8Portraits.h"
#include "Engine/MM8/MM8RosterRules.h"
#include "Engine/MM8/MM8Skills.h"
#include "Library/Platform/Application/PlatformApplication.h"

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

namespace family_equipment {

constexpr std::array<ItemType, 13> types = {
    ITEM_TYPE_SINGLE_HANDED, ITEM_TYPE_TWO_HANDED, ITEM_TYPE_BOW,
    ITEM_TYPE_ARMOUR, ITEM_TYPE_SHIELD, ITEM_TYPE_HELMET, ITEM_TYPE_BELT, ITEM_TYPE_CLOAK,
    ITEM_TYPE_GAUNTLETS, ITEM_TYPE_BOOTS, ITEM_TYPE_RING, ITEM_TYPE_AMULET, ITEM_TYPE_WAND
};
constexpr std::array<int, 8> artifacts = {504, 508, 514, 515, 516, 521, 529, 532};
constexpr std::array<unsigned, 8> classMasks = {0x0300, 0x3000, 0x0C00, 0x0030, 0x000C, 0x0002, 0x0003, 0x0C00};

ItemId ordinary(ItemType type) {
    for (int id = 1; id <= 176; ++id)
        if (pItemTable->items[static_cast<ItemId>(id)].type == type)
            return static_cast<ItemId>(id);
    throw Exception("No native ordinary equipment fixture for type {}", std::to_underlying(type));
}

bool appearanceAllows(int face, ItemType type) {
    if (face == 20 || face == 21)
        return type != ITEM_TYPE_HELMET && type != ITEM_TYPE_BOOTS;
    if (face == 24 || face == 25)
        return type > ITEM_TYPE_BOOTS && type != ITEM_TYPE_WAND;
    return true;
}

size_t nativeSubject(int face) {
    for (size_t roster = 0; roster < 50; ++roster)
        if (pParty->pCharacters.rosterAt(roster).uCurrentFace == face)
            return roster;
    throw Exception("No selected original retained owner has native face {}", face);
}

void select(EngineController &game, size_t roster) {
    game.goToGame();
    pParty->pCharacters.setActiveRosterIds(std::array{roster});
    pParty->setActiveCharacterIndex(0);
    GameUI_ReloadPlayerPortraits(0, pParty->pCharacters[0].uCurrentFace);
}

void prepare(EngineController &game, size_t roster, ItemId id) {
    game.goToGame();
    if (pParty->pPickedItem.itemId != ITEM_NULL) {
        const Item previous = pParty->takeHoldingItem();
        ASSERT_NE(previous.itemId, ITEM_NULL);
    }
    ASSERT_NO_FATAL_FAILURE(select(game, roster));
    auto &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    hero.conditions.resetAll();
    hero.pCharacterBuffs.fill(SpellBuff{});
    hero.mm8CharacterBuffs.fill(SpellBuff{});
    hero.timeToRecovery = 0_ticks;
    Item item = effect_test::nativeItem(id);
    hero.setSkillValue(item.skill(), CombinedSkillValue::novice(1)); // Learned-state fixture isolates body/class gates.
    ASSERT_TRUE(hero.inventory.tryAdd(item));
    game.goToInventory(0);
}

std::vector<std::string> physical() {
    std::vector<std::string> result;
    for (size_t roster = 0; roster < 50; ++roster)
        for (auto entry : pParty->pCharacters.rosterAt(roster).inventory.entries())
            result.push_back(equipment_selection::raw(*entry, true));
    if (pParty->pPickedItem.itemId != ITEM_NULL)
        result.push_back(equipment_selection::raw(pParty->pPickedItem, true));
    std::ranges::sort(result);
    return result;
}

struct Probe {
    int row = 0;
    size_t subject = 0;
    ItemId item = ITEM_NULL;
    ItemSlot slot = ITEM_SLOT_INVALID;
    using State = std::tuple<int, int, int, int, size_t, std::string, Class, int, uint64_t, int, int, int, int, int, int, int>;
    std::vector<State> expectedStates;
    std::vector<std::vector<std::string>> expectedPhysical;
    std::vector<std::map<size_t, std::vector<std::string>>> expectedOthers;

    State state() const {
        const auto &hero = pParty->pCharacters.rosterAt(subject);
        const auto equipped = hero.inventory.entry(slot);
        const auto source = hero.inventory.find(item);
        const int role = !source ? 0 : source.zone() == INVENTORY_ZONE_GRID ? 1 : source.zone() == INVENTORY_ZONE_EQUIPMENT ? 2 : -1;
        return {row, std::to_underlying(pParty->pPickedItem.itemId), equipped ? std::to_underlying(equipped->itemId) : 0,
            role, pParty->pCharacters.rosterIdAt(0), pParty->pCharacters.mm8BindingForRoster(subject).instanceId,
            hero.classType, hero.uCurrentFace, hero.experience, hero.uLevel, hero.uSkillPoints, hero.health, hero.mana,
            pParty->GetGold(), pParty->GetFood(), pParty->activeCharacterIndex()};
    }

    std::map<size_t, std::vector<std::string>> others() const {
        auto result = equipment_selection::allOwned();
        result.erase(subject);
        return result;
    }

    template<class T> static void append(std::vector<T> &values, const T &value) {
        if (values.empty() || values.back() != value)
            values.push_back(value);
    }

    void expect(bool allow) {
        State before = state();
        append(expectedStates, before);
        State held = before;
        std::get<1>(held) = std::to_underlying(item);
        std::get<3>(held) = 0;
        append(expectedStates, held);
        if (allow) {
            State equipped = before;
            std::get<2>(equipped) = std::to_underlying(item);
            std::get<3>(equipped) = 2;
            append(expectedStates, equipped);
        }
        append(expectedPhysical, physical());
        append(expectedOthers, others());
    }
};
} // namespace family_equipment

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



GAME_TEST(MM8EquipmentSelection, EveryNativeBodyGateKeepsActualCursorAndRetainedOwnership) {
    // Native Minotaur and Dragon restrictions follow appearance independently of learned skills and class.
    namespace fe = family_equipment;
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ::testing::Test::RecordProperty("initialized_games", 1);
    auto &hero = pParty->pCharacters[0];
    const Class savedClass = hero.classType;
    const int savedFace = hero.uCurrentFace;
    int queries = 0;
    for (int cls = 0; cls < 16; ++cls) {
        hero.classType = *mm8::engineClass(cls);
        for (int family = 0; family < 8; ++family)
            EXPECT_EQ(hero.matchesAttackPreference(static_cast<MonsterAttackPreference>(1u << family)), cls / 2 == family);
        for (int face = 0; face < mm8::kClassFaceCount; ++face) {
            hero.uCurrentFace = face;
            for (ItemType type : fe::types) {
                EXPECT_EQ(hero.CanEquip_RaceAndAlignmentCheck(fe::ordinary(type)), fe::appearanceAllows(face, type));
                ++queries;
            }
            for (size_t artifact = 0; artifact < fe::artifacts.size(); ++artifact) {
                const ItemId id = static_cast<ItemId>(fe::artifacts[artifact]);
                const bool allow = (fe::classMasks[artifact] & (1u << cls)) && fe::appearanceAllows(face, pItemTable->items[id].type);
                EXPECT_EQ(hero.CanEquip_RaceAndAlignmentCheck(id), allow);
                ++queries;
            }
        }
    }
    hero.classType = savedClass;
    hero.uCurrentFace = savedFace;
    fe::Probe probe;
    auto state = tapes.custom([&] { return probe.state(); });
    auto physical = tapes.custom(fe::physical);
    auto others = tapes.custom([&] { return probe.others(); });
    for (int face : {savedFace, 20, 21, 24, 25}) {
        const size_t roster = fe::nativeSubject(face);
        for (ItemType type : fe::types) {
            SCOPED_TRACE(fmt::format("face={} type={}", face, std::to_underlying(type)));
            probe.subject = roster;
            probe.item = fe::ordinary(type);
            probe.slot = *mm8::equipSlot(type);
            ++probe.row;
            ASSERT_NO_FATAL_FAILURE(fe::prepare(game, roster, probe.item));
            const bool allow = fe::appearanceAllows(face, type);
            ASSERT_EQ(pParty->pCharacters[0].CanEquip_RaceAndAlignmentCheck(probe.item), allow);
            probe.expect(allow);
            test.startTaping();
            game.tick();
            ASSERT_NO_FATAL_FAILURE(equipment_selection::pick(game, probe.item));
            ASSERT_NO_FATAL_FAILURE(equipment_selection::body(game, false));
            test.stopTaping();
        }
    }
    EXPECT_EQ(std::vector(state.begin(), state.end()), probe.expectedStates);
    EXPECT_EQ(std::vector(physical.begin(), physical.end()), probe.expectedPhysical);
    EXPECT_EQ(std::vector(others.begin(), others.end()), probe.expectedOthers);
    EXPECT_EQ(probe.row, 65);
    EXPECT_EQ(queries, 16 * 28 * 21);
    ::testing::Test::RecordProperty("native_body_input_cases", probe.row);
    ::testing::Test::RecordProperty("native_equipment_query_cases", queries);
    ::testing::Test::RecordProperty("native_family_target_query_cases", 16 * 8);
}

GAME_TEST(MM8EquipmentSelection, EveryNativeClassRestrictedArtifactUsesActualEquipOrRefusalWithoutLosingItsOwner) {
    // Eight native artifact restrictions follow the native class, separately from the appearance gate.
    namespace fe = family_equipment;
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    ::testing::Test::RecordProperty("initialized_games", 1);
    auto &hero = pParty->pCharacters[0];
    hero.uCurrentFace = 0;
    hero.mm8ClassForm.reset();
    hero.mm8Appearance.reset();
    fe::Probe probe;
    auto state = tapes.custom([&] { return probe.state(); });
    auto physical = tapes.custom(fe::physical);
    auto others = tapes.custom([&] { return probe.others(); });
    for (int cls = 0; cls < 16; ++cls) {
        for (size_t artifact = 0; artifact < fe::artifacts.size(); ++artifact) {
            SCOPED_TRACE(fmt::format("native={} artifact={}", cls, artifact));
            hero.classType = *mm8::engineClass(cls);
            probe.item = static_cast<ItemId>(fe::artifacts[artifact]);
            probe.slot = *mm8::equipSlot(pItemTable->items[probe.item].type);
            ++probe.row;
            ASSERT_NO_FATAL_FAILURE(fe::prepare(game, 0, probe.item));
            const bool allow = fe::classMasks[artifact] & (1u << cls);
            ASSERT_EQ(hero.CanEquip_RaceAndAlignmentCheck(probe.item), allow);
            probe.expect(allow);
            test.startTaping();
            game.tick();
            ASSERT_NO_FATAL_FAILURE(equipment_selection::pick(game, probe.item));
            ASSERT_NO_FATAL_FAILURE(equipment_selection::body(game, false));
            test.stopTaping();
        }
    }
    EXPECT_EQ(std::vector(state.begin(), state.end()), probe.expectedStates);
    EXPECT_EQ(std::vector(physical.begin(), physical.end()), probe.expectedPhysical);
    EXPECT_EQ(std::vector(others.begin(), others.end()), probe.expectedOthers);
    EXPECT_EQ(probe.row, 128);
    ::testing::Test::RecordProperty("native_artifact_input_cases", probe.row);
}

GAME_TEST(MM8EquipmentSelection, DISABLED_CaptureNativeMinotaurBodyRestriction) {
    const char *path = std::getenv("MM8_SYSTEMS_CAPTURE_PATH");
    ASSERT_NE(path, nullptr);
    ASSERT_TRUE(isOffscreenCapturePath(path));
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    ASSERT_FALSE(application->window()->isVisible());
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    const size_t roster = family_equipment::nativeSubject(20);
    const ItemId armour = family_equipment::ordinary(ITEM_TYPE_ARMOUR);
    ASSERT_NO_FATAL_FAILURE(family_equipment::prepare(game, roster, armour));
    ASSERT_NO_FATAL_FAILURE(equipment_selection::pick(game, armour));
    ASSERT_NO_FATAL_FAILURE(equipment_selection::body(game, false));
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    ASSERT_EQ(pParty->pCharacters[0].inventory.entry(ITEM_SLOT_ARMOUR)->itemId, armour);
    const ItemId helmet = family_equipment::ordinary(ITEM_TYPE_HELMET);
    ASSERT_TRUE(pParty->pCharacters[0].inventory.tryAdd(effect_test::nativeItem(helmet)));
    ASSERT_NO_FATAL_FAILURE(equipment_selection::pick(game, helmet));
    ASSERT_NO_FATAL_FAILURE(equipment_selection::body(game, false));
    ASSERT_EQ(pParty->pPickedItem.itemId, helmet);
    ASSERT_FALSE(pParty->pCharacters[0].inventory.entry(ITEM_SLOT_HELMET));
    writeOffscreenCapture(path, drawOffscreenGameFrame(game, true));
}
