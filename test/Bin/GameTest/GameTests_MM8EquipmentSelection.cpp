#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <map>
#include <numbers>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8EnvironmentTestHelpers.h"
#include "MM8ProfileTestHelpers.h"
#include "MM8ItemEffectTestHelpers.h"
#include "MM8ArtifactAttributeTestReference.h"
#include "Application/GameConfig.h"
#include "Engine/MM8/MM8SkillItemBonuses.h"
#include "OffscreenCaptureForTest.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8ClassRules.h"
#include "Engine/MM8/MM8Executable.h"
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
#include "GUI/UI/UICharacter.h"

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

bool bodyAllows(int face, ItemId id) {
    const ItemData &item = pItemTable->items[id];
    if (engine->config->gameplay.FixMM8TrollPlateArmor.value() && mm8::isPlateArmorOnTrollBody(face, item.type, item.skill))
        return false;
    return appearanceAllows(face, item.type);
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
        engine->config->gameplay.FixDecorationInteractionObstruction.setValue(false); // That fix drops every ID-only decoration.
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
    // Native Minotaur and Dragon restrictions, and the Troll plate refusal, follow appearance independently of learned
    // skills and class.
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
                const bool allow = (fe::classMasks[artifact] & (1u << cls)) && fe::bodyAllows(face, id);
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


GAME_TEST(MM8EquipmentCatalog, EveryNativeEquipmentFamilyUsesActualEmptySlotInputAtItsLegalLearnedSkillEndpoints) {
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    auto &hero = pParty->pCharacters[0];
    hero.uCurrentFace = 0;
    hero.mm8ClassForm.reset();
    hero.mm8Appearance.reset();
    hero.inventory.clear();
    hero.conditions.resetAll();
    hero.pCharacterBuffs.fill(SpellBuff{});
    hero.mm8CharacterBuffs.fill(SpellBuff{});
    GameUI_ReloadPlayerPortraits(0, 0);
    game.goToInventory(0);
    const auto context = mm8::liveInventoryContext();
    auto others = equipment_selection::allOwned();
    others.erase(0);
    std::map<std::pair<ItemType, Skill>, ItemId> families;
    int templates = 0;
    for (ItemId id : pItemTable->items.indices()) {
        const auto &definition = pItemTable->items[id];
        if (!mm8::equipSlot(definition.type))
            continue;
        if (std::ranges::find(family_equipment::artifacts, std::to_underlying(id)) != family_equipment::artifacts.end())
            continue; // All eight exceptional IDs have their separate complete class-mask actual-input matrix.
        families.try_emplace(std::pair(definition.type, definition.skill), id);
        ++templates;
    }
    int rows = 0;
    int accepted = 0;
    int refused = 0;
    for (int cls = 0; cls < 16; ++cls) {
        hero.classType = *mm8::engineClass(cls);
        for (const auto &[family, id] : families) {
            const auto [type, skill] = family;
            const auto native = mm8::nativeSkill(skill);
            const int ceiling = native ? mm8::executable().u8(0x4FFD24 + cls * 39 + *native) : 1;
            std::vector<Mastery> endpoints;
            if (native) {
                endpoints.push_back(MASTERY_NONE);
                if (ceiling)
                    endpoints.push_back(MASTERY_NOVICE);
                if (ceiling > 1)
                    endpoints.push_back(static_cast<Mastery>(ceiling));
            } else {
                ASSERT_TRUE(skill == SKILL_CLUB || skill == SKILL_MISC);
                endpoints.push_back(MASTERY_NOVICE); // Native Misc/hidden Club are inherent, outside the39learnable skills.
            }
            for (Mastery mastery : endpoints) {
                SCOPED_TRACE(fmt::format("class{} type{} skill{} mastery{}", cls, std::to_underlying(type),
                    std::to_underlying(skill), std::to_underlying(mastery)));
                pParty->takeHoldingItem();
                hero.inventory.clear();
                for (int index = 0; index < 39; ++index)
                    hero.setSkillValue(*mm8::engineSkill(index), CombinedSkillValue());
                hero.setSkillValue(SKILL_CLUB, CombinedSkillValue::novice());
                hero.setSkillValue(SKILL_MISC, CombinedSkillValue::novice());
                if (native)
                    hero.setSkillValue(skill, mastery == MASTERY_NONE ? CombinedSkillValue() : CombinedSkillValue(10, mastery));
                hero.health = hero.GetMaxHealth();
                hero.mana = hero.GetMaxMana();
                Item item = effect_test::nativeItem(id);
                auto raw = captureMM8WorldItem(item, context);
                raw.setRawDword(MM8ItemDword::ENCHANTMENT, 1);
                raw.setRawDword(MM8ItemDword::ENCHANTMENT_STRENGTH, 19);
                raw.setRawDword(MM8ItemDword::SPECIAL_ENCHANTMENT, 5);
                raw.setRawDword(MM8ItemDword::CHARGES, 37);
                raw.setRawDword(MM8ItemDword::FLAGS, 0x80000001);
                raw.setRawByte(MM8ItemByte::MAX_CHARGES, 23);
                applyMM8WorldItem(raw, context, &item);
                pParty->setHoldingItem(item); // Declared acquisition and class/skill prerequisites, actual equip input below.
                equipment_selection::body(game, false);
                const ItemSlot slot = *mm8::equipSlot(type);
                const bool allow = mastery != MASTERY_NONE;
                if (allow) {
                    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
                    ASSERT_TRUE(hero.inventory.entry(slot));
                    auto expected = raw;
                    expected.setRawByte(MM8ItemByte::BODY_SLOT, std::to_underlying(slot));
                    EXPECT_EQ(captureMM8WorldItem(*hero.inventory.entry(slot), context), expected);
                    EXPECT_EQ(hero.inventory.size(), 1);
                    ++accepted;
                } else {
                    EXPECT_EQ(captureMM8WorldItem(pParty->pPickedItem, context), raw);
                    EXPECT_EQ(hero.inventory.size(), 0);
                    ++refused;
                }
                ++rows;
            }
        }
    }
    auto after = equipment_selection::allOwned();
    after.erase(0);
    EXPECT_EQ(after, others);
    EXPECT_GT(families.size(), 13u);
    EXPECT_GT(templates, static_cast<int>(families.size()));
    EXPECT_GT(accepted, 0);
    EXPECT_GT(refused, 0);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("ordinary_equipment_templates", templates);
    testing::Test::RecordProperty("equipment_branch_families", families.size());
    testing::Test::RecordProperty("native_class_skill_input_rows", rows);
    testing::Test::RecordProperty("accepted_native_equipment_rows", accepted);
    testing::Test::RecordProperty("refused_missing_skill_rows", refused);
}


namespace equipment_catalog {
ItemId ordinary(ItemType type, Skill skill) {
    for (ItemId id : pItemTable->items.indices())
        if (pItemTable->items[id].type == type && pItemTable->items[id].skill == skill &&
            pItemTable->items[id].rarity == RARITY_COMMON)
            return id;
    return ITEM_NULL;
}

Item marked(ItemId id, int tag) {
    Item item = effect_test::nativeItem(id);
    item.mm8RawRecord->setRawByte(MM8ItemByte::PADDING, tag);
    item.maxCharges = 23;
    item.numCharges = 37;
    return item;
}

struct HandOwners {
    int main = 0;
    int off = 0;
    int cursor = 3;
};

HandOwners expectedHands(ItemType heldType, Skill heldSkill, int mastery, bool right, bool fix,
                         ItemType mainType, Skill mainSkill, int spear, bool main, bool off) {
    HandOwners result{main ? 1 : 0, off ? 2 : 0, 3};
    if (!mastery)
        return result;
    const bool twohand = main && mainType == ITEM_TYPE_TWO_HANDED;
    const bool offChoice = heldType == ITEM_TYPE_SINGLE_HANDED && right && !twohand &&
        ((heldSkill == SKILL_SWORD && mastery >= 3) || (heldSkill == SKILL_DAGGER && mastery >= 2));
    if (heldSkill == SKILL_SPEAR && off && mastery < 3)
        return result;
    if (main && mainSkill == SKILL_SPEAR && spear < 3) {
        if (heldSkill == SKILL_SHIELD || ((heldSkill == SKILL_SWORD || heldSkill == SKILL_DAGGER) && (!fix || offChoice)))
            return result;
    }
    if (heldType == ITEM_TYPE_TWO_HANDED) {
        if (main && off)
            return result;
        return {3, 0, main ? 1 : off ? 2 : 0};
    }
    if (heldType == ITEM_TYPE_SHIELD)
        return {twohand ? 0 : main ? 1 : 0, 3, twohand ? 1 : off ? 2 : 0};
    if (offChoice)
        return {main ? 1 : 0, 3, off ? 2 : 0};
    return {3, off ? 2 : 0, main ? 1 : 0};
}
} // namespace equipment_catalog

GAME_TEST(MM8EquipmentCatalog, EveryNativeValidHandOccupancyAndMasteryEndpointKeepsItsExactEquipOrRefusalOwners) {
    namespace ec = equipment_catalog;
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    auto &hero = pParty->pCharacters[0];
    hero.uCurrentFace = 0;
    hero.mm8ClassForm.reset();
    hero.mm8Appearance.reset();
    hero.conditions.resetAll();
    hero.pCharacterBuffs.fill(SpellBuff{});
    hero.mm8CharacterBuffs.fill(SpellBuff{});
    hero.inventory.clear();
    GameUI_ReloadPlayerPortraits(0, 0);
    game.goToInventory(0);
    const bool originalFix = engine->config->gameplay.FixMM8SpearReplacement.value();
    MM_AT_SCOPE_EXIT(engine->config->gameplay.FixMM8SpearReplacement.setValue(originalFix));
    std::vector<ItemId> mains = {ITEM_NULL};
    std::vector<ItemId> held;
    for (const auto &[type, skill] : std::array{
            std::pair(ITEM_TYPE_SINGLE_HANDED, SKILL_SWORD), std::pair(ITEM_TYPE_SINGLE_HANDED, SKILL_DAGGER),
            std::pair(ITEM_TYPE_SINGLE_HANDED, SKILL_AXE), std::pair(ITEM_TYPE_SINGLE_HANDED, SKILL_MACE),
            std::pair(ITEM_TYPE_SINGLE_HANDED, SKILL_CLUB), std::pair(ITEM_TYPE_SINGLE_HANDED, SKILL_SPEAR),
            std::pair(ITEM_TYPE_TWO_HANDED, SKILL_STAFF), std::pair(ITEM_TYPE_TWO_HANDED, SKILL_SWORD),
            std::pair(ITEM_TYPE_TWO_HANDED, SKILL_AXE), std::pair(ITEM_TYPE_TWO_HANDED, SKILL_SPEAR),
            std::pair(ITEM_TYPE_WAND, SKILL_MISC)}) {
        const auto id = ec::ordinary(type, skill);
        if (id != ITEM_NULL) {
            held.push_back(id);
            mains.push_back(id);
        }
    }
    const ItemId shield = ec::ordinary(ITEM_TYPE_SHIELD, SKILL_SHIELD);
    ASSERT_NE(shield, ITEM_NULL);
    held.push_back(shield);
    const std::array offhands = {ITEM_NULL, shield, ec::ordinary(ITEM_TYPE_SINGLE_HANDED, SKILL_SWORD),
        ec::ordinary(ITEM_TYPE_SINGLE_HANDED, SKILL_DAGGER)};
    auto others = equipment_selection::allOwned();
    others.erase(0);
    int rows = 0;
    int noNativeClass = 0;
    int constrained = 0;
    for (bool fix : {false, true}) {
        engine->config->gameplay.FixMM8SpearReplacement.setValue(fix);
        for (ItemId main : mains) {
            const auto mainType = main == ITEM_NULL ? ITEM_TYPE_INVALID : pItemTable->items[main].type;
            const auto mainSkill = main == ITEM_NULL ? SKILL_INVALID : pItemTable->items[main].skill;
            for (ItemId off : offhands) {
                if (mainType == ITEM_TYPE_TWO_HANDED && off != ITEM_NULL)
                    continue;
                for (int spear = 1; spear <= (mainSkill == SKILL_SPEAR ? 4 : 1); ++spear) {
                    if (mainSkill == SKILL_SPEAR && off != ITEM_NULL && spear < 3)
                        continue;
                    for (ItemId candidate : held) {
                        const auto type = pItemTable->items[candidate].type;
                        const auto skill = pItemTable->items[candidate].skill;
                        for (int mastery = 0; mastery <= 4; ++mastery) {
                            if (!mm8::nativeSkill(skill) && mastery != 1)
                                continue;
                            std::map<Skill, int> required;
                            if (main != ITEM_NULL)
                                required[mainSkill] = mainSkill == SKILL_SPEAR ? spear : 1;
                            if (off != ITEM_NULL) {
                                const Skill offSkill = pItemTable->items[off].skill;
                                required[offSkill] = std::max(required[offSkill], offSkill == SKILL_SWORD ? 3 : offSkill == SKILL_DAGGER ? 2 : 1);
                            }
                            if (mastery < required[skill] || (mainSkill == SKILL_SPEAR && skill == SKILL_SPEAR && mastery != spear)) {
                                ++constrained;
                                continue;
                            }
                            required[skill] = mastery;
                            int cls = -1;
                            for (int nativeClass = 0; nativeClass < 16; ++nativeClass) {
                                bool legal = true;
                                for (const auto &[neededSkill, value] : required)
                                    if (const auto native = mm8::nativeSkill(neededSkill))
                                        legal &= mm8::executable().u8(0x4FFD24 + nativeClass * 39 + *native) >= value;
                                if (legal) {
                                    cls = nativeClass;
                                    break;
                                }
                            }
                            if (cls < 0) {
                                ++noNativeClass;
                                continue;
                            }
                            for (bool right : {false, true}) {
                                SCOPED_TRACE(fmt::format("fix{} main{} off{} held{} mastery{} spear{} right{} class{}", fix,
                                    std::to_underlying(main), std::to_underlying(off), std::to_underlying(candidate), mastery, spear, right, cls));
                                pParty->takeHoldingItem();
                                hero.inventory.clear();
                                hero.classType = *mm8::engineClass(cls);
                                for (int index = 0; index < 39; ++index)
                                    hero.setSkillValue(*mm8::engineSkill(index), CombinedSkillValue());
                                hero.setSkillValue(SKILL_CLUB, CombinedSkillValue::novice());
                                hero.setSkillValue(SKILL_MISC, CombinedSkillValue::novice());
                                for (const auto &[neededSkill, value] : required)
                                    if (mm8::nativeSkill(neededSkill))
                                        hero.setSkillValue(neededSkill, value ? CombinedSkillValue(10, static_cast<Mastery>(value)) : CombinedSkillValue());
                                hero.health = hero.GetMaxHealth();
                                hero.mana = hero.GetMaxMana();
                                std::array<Item, 4> sources;
                                if (main != ITEM_NULL) {
                                    sources[1] = ec::marked(main, 0xB1);
                                    ASSERT_TRUE(hero.inventory.tryEquip(ITEM_SLOT_MAIN_HAND, sources[1]));
                                }
                                if (off != ITEM_NULL) {
                                    sources[2] = ec::marked(off, 0xB2);
                                    ASSERT_TRUE(hero.inventory.tryEquip(ITEM_SLOT_OFF_HAND, sources[2]));
                                }
                                sources[3] = ec::marked(candidate, 0xB3);
                                pParty->setHoldingItem(sources[3]);
                                const auto before = equipment_selection::owned();
                                const auto expected = ec::expectedHands(type, skill, mastery, right, fix,
                                    mainType, mainSkill, spear, main != ITEM_NULL, off != ITEM_NULL);
                                equipment_selection::body(game, right);
                                for (const auto &[slot, owner] : std::array{
                                        std::pair(ITEM_SLOT_MAIN_HAND, expected.main), std::pair(ITEM_SLOT_OFF_HAND, expected.off)}) {
                                    const auto entry = hero.inventory.entry(slot);
                                    ASSERT_EQ(static_cast<bool>(entry), owner != 0);
                                    if (owner) {
                                        EXPECT_EQ(equipment_selection::raw(*entry, true), equipment_selection::raw(sources[owner], true));
                                        EXPECT_EQ(entry->mm8RawRecord->rawByte(MM8ItemByte::BODY_SLOT), std::to_underlying(slot));
                                    }
                                }
                                ASSERT_EQ(pParty->pPickedItem.itemId == ITEM_NULL, expected.cursor == 0);
                                if (expected.cursor)
                                    EXPECT_EQ(equipment_selection::raw(pParty->pPickedItem, true), equipment_selection::raw(sources[expected.cursor], true));
                                EXPECT_EQ(equipment_selection::owned(), before);
                                ++rows;
                            }
                        }
                    }
                }
            }
        }
    }
    auto after = equipment_selection::allOwned();
    after.erase(0);
    EXPECT_EQ(after, others);
    EXPECT_GT(rows, 1000);
    EXPECT_GT(noNativeClass, 0);
    EXPECT_GT(constrained, 0);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("native_legal_hand_input_rows", rows);
    testing::Test::RecordProperty("no_native_class_prerequisite_rows", noNativeClass);
    testing::Test::RecordProperty("same_skill_or_initial_owner_constrained_rows", constrained);
}


GAME_TEST(MM8EquipmentCatalog, SixNativeRingSlotsKeepTheirExactOwnersThroughAutomaticAndDetailReplacementOrCapacityRefusal) {
    namespace ec = equipment_catalog;
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    auto &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    hero.uCurrentFace = 0;
    hero.mm8Appearance.reset();
    hero.conditions.resetAll();
    GameUI_ReloadPlayerPortraits(0, 0);
    game.goToInventory(0);
    const ItemId ring = family_equipment::ordinary(ITEM_TYPE_RING);
    const auto context = mm8::liveInventoryContext();
    auto others = equipment_selection::allOwned();
    others.erase(0);
    std::array<Item, 6> expected;
    int rows = 0;
    const auto checkSlots = [&] {
        for (int index = 0; index < 6; ++index) {
            const auto slot = ringSlot(index);
            const auto entry = hero.inventory.entry(slot);
            ASSERT_TRUE(entry);
            EXPECT_EQ(equipment_selection::raw(*entry, true), equipment_selection::raw(expected[index], true));
            EXPECT_EQ(entry->mm8RawRecord->rawByte(MM8ItemByte::BODY_SLOT), std::to_underlying(slot));
        }
    };
    for (int index = 0; index < 6; ++index) {
        expected[index] = ec::marked(ring, 0xC0 + index);
        pParty->setHoldingItem(expected[index]);
        equipment_selection::body(game, false);
        ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        ASSERT_TRUE(hero.inventory.entry(ringSlot(index)));
        EXPECT_EQ(equipment_selection::raw(*hero.inventory.entry(ringSlot(index)), true), equipment_selection::raw(expected[index], true));
        EXPECT_EQ(hero.inventory.size(), index + 1);
        ++rows;
    }
    ASSERT_NO_FATAL_FAILURE(checkSlots());
    const Item departing = expected[5];
    expected[5] = ec::marked(ring, 0xD0);
    pParty->setHoldingItem(expected[5]);
    const auto fullOwners = equipment_selection::owned();
    equipment_selection::body(game, false);
    ASSERT_EQ(pParty->pPickedItem.itemId, ring);
    EXPECT_EQ(equipment_selection::raw(pParty->pPickedItem, true), equipment_selection::raw(departing, true));
    ASSERT_NO_FATAL_FAILURE(checkSlots());
    EXPECT_EQ(equipment_selection::owned(), fullOwners);
    ++rows;
    pParty->takeHoldingItem();
    hero.inventory.clear(); // Declared capacity fixture replaces the previous row's successful equipment setup.
    while (mm8::addItemById(&hero.inventory, ring)) {}
    ASSERT_EQ(hero.inventory.size(), 126);
    const auto inventory = equipment_selection::inventory();
    const Item noCapacity = ec::marked(ring, 0xD1);
    pParty->setHoldingItem(noCapacity);
    equipment_selection::body(game, false);
    EXPECT_EQ(equipment_selection::inventory(), inventory);
    EXPECT_EQ(captureMM8WorldItem(pParty->pPickedItem, context), captureMM8WorldItem(noCapacity, context));
    for (ItemSlot slot : allRingSlots())
        EXPECT_FALSE(hero.inventory.entry(slot));
    ++rows;
    pParty->takeHoldingItem();
    hero.inventory.clear();
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(610, 310));
    game.tick();
    ASSERT_TRUE(ringscreenactive());
    const std::array<Pointi, 6> points = {Pointi(506, 218), Pointi(554, 218), Pointi(600, 218),
        Pointi(506, 266), Pointi(554, 266), Pointi(600, 266)};
    for (int index = 0; index < 6; ++index) {
        expected[index] = ec::marked(ring, 0xE0 + index);
        pParty->setHoldingItem(expected[index]);
        game.pressAndReleaseButton(BUTTON_LEFT, points[index]);
        game.tick();
        ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        ASSERT_TRUE(hero.inventory.entry(ringSlot(index)));
        EXPECT_EQ(equipment_selection::raw(*hero.inventory.entry(ringSlot(index)), true), equipment_selection::raw(expected[index], true));
        ++rows;
    }
    ASSERT_NO_FATAL_FAILURE(checkSlots());
    for (int index = 0; index < 6; ++index) {
        const Item previous = expected[index];
        expected[index] = ec::marked(ring, 0xF0 + index);
        pParty->setHoldingItem(expected[index]);
        const auto before = equipment_selection::owned();
        game.pressAndReleaseButton(BUTTON_LEFT, points[index]);
        game.tick();
        ASSERT_EQ(pParty->pPickedItem.itemId, ring);
        EXPECT_EQ(equipment_selection::raw(pParty->pPickedItem, true), equipment_selection::raw(previous, true));
        ASSERT_NO_FATAL_FAILURE(checkSlots());
        EXPECT_EQ(equipment_selection::owned(), before);
        pParty->takeHoldingItem();
        ++rows;
    }
    const Item outside = ec::marked(ring, 0xA8);
    pParty->setHoldingItem(outside);
    const auto before = equipment_selection::inventory();
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(480, 180));
    game.tick();
    EXPECT_EQ(equipment_selection::inventory(), before);
    EXPECT_EQ(captureMM8WorldItem(pParty->pPickedItem, context), captureMM8WorldItem(outside, context));
    ++rows;
    auto after = equipment_selection::allOwned();
    after.erase(0);
    EXPECT_EQ(after, others);
    EXPECT_EQ(rows, 21);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("native_ring_slot_input_rows", rows);
}


GAME_TEST(MM8ItemStates, EveryOrdinaryEquipmentFamilyKeepsItsWholeRecordThroughIdentificationRepairAndFunctionalRecovery) {
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    pack_test::setOrder(std::array<size_t, 3>{0, 7, 11}, 0); // Explicit specialist occupancy, not natural recruitment.
    const auto eligibleClass = [](Skill skill) {
        const auto native = mm8::nativeSkill(skill);
        for (int cls = 0; cls < 16; ++cls)
            if (!native || mm8::executable().u8(0x4FFD24 + cls * 39 + *native))
                return cls;
        return -1;
    };
    const int identifierClass = eligibleClass(SKILL_ITEM_ID);
    const int repairerClass = eligibleClass(SKILL_REPAIR);
    ASSERT_GE(identifierClass, 0);
    ASSERT_GE(repairerClass, 0);
    for (size_t slot = 0; slot < 3; ++slot) {
        auto &body = pParty->pCharacters[slot];
        body.uCurrentFace = 0;
        body.mm8ClassForm.reset();
        body.mm8Appearance.reset();
        body.inventory.clear();
        body.conditions.resetAll();
        body.pCharacterBuffs.fill(SpellBuff{});
        body.mm8CharacterBuffs.fill(SpellBuff{});
        body._stats.fill(13);
        body._statBonuses.fill(0);
        body.uLevel = 10;
        body.sLevelModifier = 0;
        body.uBirthYear = pParty->uCurrentYear - 20;
        body.sAgeModifier = 0;
        for (int native = 0; native < 39; ++native)
            body.setSkillValue(*mm8::engineSkill(native), CombinedSkillValue());
        body.setSkillValue(SKILL_CLUB, CombinedSkillValue::novice());
        body.setSkillValue(SKILL_MISC, CombinedSkillValue::novice());
        if (slot) {
            body.classType = *mm8::engineClass(slot == 1 ? identifierClass : repairerClass);
            body.setSkillValue(slot == 1 ? SKILL_ITEM_ID : SKILL_REPAIR, CombinedSkillValue(60, MASTERY_NOVICE));
        }
        body.health = body.GetMaxHealth();
        body.mana = body.GetMaxMana();
        GameUI_ReloadPlayerPortraits(slot, 0);
    }
    pParty->pPartyBuffs.fill(SpellBuff{});
    game.goToInventory(0);
    auto &hero = pParty->pCharacters[0];
    const auto context = mm8::liveInventoryContext();
    auto others = equipment_selection::allOwned();
    others.erase(0);
    std::map<std::pair<ItemType, Skill>, ItemId> families;
    for (ItemId id : pItemTable->items.indices()) {
        const auto &data = pItemTable->items[id];
        if (!mm8::equipSlot(data.type) || data.rarity != RARITY_COMMON)
            continue;
        auto [found, inserted] = families.try_emplace(std::pair(data.type, data.skill), id);
        if (!inserted && data.identifyAndRepairDifficulty > pItemTable->items[found->second].identifyAndRepairDifficulty)
            found->second = id;
    }
    const auto transfer = [&](int target, ItemId id) {
        const auto entry = pParty->activeCharacter().inventory.entry(Pointi(0, 0));
        ASSERT_TRUE(entry);
        ASSERT_EQ(entry->itemId, id);
        game.pressAndReleaseButton(BUTTON_LEFT, effect_test::point(entry));
        game.tick();
        ASSERT_EQ(pParty->pPickedItem.itemId, id);
        game.pressGuiButton(fmt::format("Game_Character{}", target + 1));
        game.tick();
        ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        game.pressGuiButton(fmt::format("Game_Character{}", target + 1));
        game.tick();
        ASSERT_EQ(pParty->activeCharacterIndex(), target);
    };
    const auto inspect = [&] {
        const auto entry = pParty->activeCharacter().inventory.entry(Pointi(0, 0));
        ASSERT_TRUE(entry);
        const Pointi point = effect_test::point(entry);
        game.pressButton(BUTTON_RIGHT, point);
        game.tick(2);
        game.releaseButton(BUTTON_RIGHT, point);
        game.tick();
    };
    int rows = 0;
    int emptyWands = 0;
    int zeroDifficulty = 0;
    for (const auto &[family, id] : families) {
        const auto [type, skill] = family;
        const int cls = eligibleClass(skill);
        ASSERT_GE(cls, 0);
        const int difficulty = pItemTable->items[id].identifyAndRepairDifficulty;
        ASSERT_LE(difficulty, 60);
        for (bool identified : {false, true}) {
            for (bool broken : {false, true}) {
                for (int charges : type == ITEM_TYPE_WAND ? std::vector<int>{0, 1} : std::vector<int>{37}) {
                    SCOPED_TRACE(fmt::format("type{} skill{} identified{} broken{} charges{} class{}", std::to_underlying(type),
                        std::to_underlying(skill), identified, broken, charges, cls));
                    ASSERT_EQ(pParty->activeCharacterIndex(), 0);
                    pParty->takeHoldingItem();
                    hero.inventory.clear();
                    hero.classType = *mm8::engineClass(cls);
                    for (int native = 0; native < 39; ++native)
                        hero.setSkillValue(*mm8::engineSkill(native), CombinedSkillValue());
                    if (mm8::nativeSkill(skill))
                        hero.setSkillValue(skill, CombinedSkillValue(10, MASTERY_NOVICE));
                    const int baseline = hero.GetMaxHealth();
                    hero.health = baseline;
                    hero.mana = hero.GetMaxMana();
                    const int health = hero.health;
                    const int mana = hero.mana;
                    Item item = effect_test::nativeItem(id);
                    auto raw = captureMM8WorldItem(item, context);
                    raw.setRawDword(MM8ItemDword::ENCHANTMENT, std::to_underlying(ATTRIBUTE_ENDURANCE) + 1);
                    raw.setRawDword(MM8ItemDword::ENCHANTMENT_STRENGTH, 25);
                    raw.setRawDword(MM8ItemDword::CHARGES, charges);
                    raw.setRawDword(MM8ItemDword::FLAGS, 0x80000004u | (identified ? 1 : 0) | (broken ? 2 : 0));
                    raw.setRawByte(MM8ItemByte::MAX_CHARGES, 23);
                    raw.setExpirationBits(0x8000000000000000ULL);
                    applyMM8WorldItem(raw, context, &item);
                    const ItemSlot slot = *mm8::equipSlot(type);
                    // Declared worn source proves identification alone does not suppress the supplied functional bonus.
                    ASSERT_TRUE(hero.inventory.tryEquip(slot, item));
                    const bool functional = !broken && (type != ITEM_TYPE_WAND || charges > 0);
                    EXPECT_EQ(hero.inventory.entry(slot)->isFunctional(), functional);
                    if (functional)
                        EXPECT_GT(hero.GetMaxHealth(), baseline);
                    else
                        EXPECT_EQ(hero.GetMaxHealth(), baseline);
                    Item carried = hero.inventory.take(hero.inventory.entry(slot));
                    ASSERT_TRUE(hero.inventory.tryAdd(Pointi(0, 0), carried));
                    auto expected = captureMM8WorldItem(*hero.inventory.entry(Pointi(0, 0)), context);
                    ASSERT_NO_FATAL_FAILURE(transfer(1, id));
                    EXPECT_EQ(captureMM8WorldItem(*pParty->pCharacters[1].inventory.entry(Pointi(0, 0)), context), expected);
                    ASSERT_NO_FATAL_FAILURE(inspect());
                    expected.setRawDword(MM8ItemDword::FLAGS, expected.rawDword(MM8ItemDword::FLAGS) | 1);
                    if (!difficulty)
                        expected.setRawDword(MM8ItemDword::FLAGS, expected.rawDword(MM8ItemDword::FLAGS) & ~2u);
                    ASSERT_EQ(captureMM8WorldItem(*pParty->pCharacters[1].inventory.entry(Pointi(0, 0)), context), expected);
                    ASSERT_NO_FATAL_FAILURE(transfer(2, id));
                    EXPECT_EQ(captureMM8WorldItem(*pParty->pCharacters[2].inventory.entry(Pointi(0, 0)), context), expected);
                    ASSERT_NO_FATAL_FAILURE(inspect());
                    expected.setRawDword(MM8ItemDword::FLAGS, expected.rawDword(MM8ItemDword::FLAGS) & ~2u);
                    ASSERT_EQ(captureMM8WorldItem(*pParty->pCharacters[2].inventory.entry(Pointi(0, 0)), context), expected);
                    ASSERT_NO_FATAL_FAILURE(transfer(0, id));
                    ASSERT_NO_FATAL_FAILURE(equipment_selection::pick(game, id));
                    ASSERT_NO_FATAL_FAILURE(equipment_selection::body(game, false));
                    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
                    ASSERT_TRUE(hero.inventory.entry(slot));
                    expected.setRawByte(MM8ItemByte::BODY_SLOT, std::to_underlying(slot));
                    EXPECT_EQ(captureMM8WorldItem(*hero.inventory.entry(slot), context), expected);
                    const bool recovered = type != ITEM_TYPE_WAND || charges > 0;
                    EXPECT_EQ(hero.inventory.entry(slot)->isFunctional(), recovered);
                    if (recovered)
                        EXPECT_GT(hero.GetMaxHealth(), baseline);
                    else
                        EXPECT_EQ(hero.GetMaxHealth(), baseline); // Repair clears Broken without inventing wand charges.
                    EXPECT_EQ(hero.health, health);
                    EXPECT_EQ(hero.mana, mana);
                    EXPECT_EQ(pParty->pCharacters[1].inventory.size(), 0);
                    EXPECT_EQ(pParty->pCharacters[2].inventory.size(), 0);
                    emptyWands += type == ITEM_TYPE_WAND && !charges;
                    zeroDifficulty += !difficulty;
                    ++rows;
                }
            }
        }
    }
    auto after = equipment_selection::allOwned();
    after.erase(0);
    EXPECT_EQ(after, others);
    EXPECT_GT(rows, 80);
    EXPECT_EQ(emptyWands, 4);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("native_item_state_families", families.size());
    testing::Test::RecordProperty("actual_identify_repair_reequip_rows", rows);
    testing::Test::RecordProperty("actual_specialist_portrait_transfers", rows * 3);
    testing::Test::RecordProperty("repaired_empty_wand_rows", emptyWands);
    testing::Test::RecordProperty("zero_difficulty_family_rows", zeroDifficulty);
}


GAME_TEST(MM8ItemStates, ZeroDifficultyNativeFamiliesIdentifyAndRepairThroughActualInspectionWithoutLearnedSkills) {
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    auto &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    hero.conditions.resetAll();
    hero.pCharacterBuffs.fill(SpellBuff{});
    hero.mm8CharacterBuffs.fill(SpellBuff{});
    for (int native = 0; native < 39; ++native)
        hero.setSkillValue(*mm8::engineSkill(native), CombinedSkillValue());
    ASSERT_FALSE(hero.getSkillValue(SKILL_ITEM_ID));
    ASSERT_FALSE(hero.getSkillValue(SKILL_REPAIR));
    game.goToInventory(0);
    const auto context = mm8::liveInventoryContext();
    std::map<ItemType, ItemId> families;
    for (ItemId id : pItemTable->items.indices()) {
        const auto &data = pItemTable->items[id];
        if (data.rarity == RARITY_COMMON && !data.identifyAndRepairDifficulty && !data.iconName.empty())
            families.try_emplace(data.type, id);
    }
    auto others = equipment_selection::allOwned();
    others.erase(0);
    int rows = 0;
    for (const auto &[type, id] : families) {
        for (bool identified : {false, true}) {
            for (bool broken : {false, true}) {
                SCOPED_TRACE(fmt::format("type{} identified{} broken{}", std::to_underlying(type), identified, broken));
                hero.inventory.clear();
                Item item = effect_test::nativeItem(id);
                auto raw = captureMM8WorldItem(item, context);
                raw.setRawDword(MM8ItemDword::FLAGS, 0x80000004u | (identified ? 1 : 0) | (broken ? 2 : 0));
                raw.setRawDword(MM8ItemDword::CHARGES, 37);
                raw.setRawByte(MM8ItemByte::MAX_CHARGES, 23);
                raw.setExpirationBits(0x8000000000000000ULL);
                applyMM8WorldItem(raw, context, &item);
                ASSERT_TRUE(hero.inventory.tryAdd(Pointi(0, 0), item));
                const int gold = pParty->GetGold();
                ASSERT_NO_FATAL_FAILURE(effect_test::rightClick(game, Pointi(22, 48)));
                auto expected = raw;
                expected.setRawDword(MM8ItemDword::FLAGS, 0x80000005);
                ASSERT_TRUE(hero.inventory.entry(Pointi(0, 0)));
                EXPECT_EQ(captureMM8WorldItem(*hero.inventory.entry(Pointi(0, 0)), context), expected);
                EXPECT_EQ(hero.inventory.size(), 1);
                EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
                EXPECT_EQ(pParty->GetGold(), gold);
                EXPECT_FALSE(hero.getSkillValue(SKILL_ITEM_ID));
                EXPECT_FALSE(hero.getSkillValue(SKILL_REPAIR));
                ++rows;
            }
        }
    }
    auto after = equipment_selection::allOwned();
    after.erase(0);
    EXPECT_EQ(after, others);
    EXPECT_GT(families.size(), 0u);
    EXPECT_EQ(rows, 4 * static_cast<int>(families.size()));
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("zero_difficulty_item_types", families.size());
    testing::Test::RecordProperty("actual_untrained_identify_repair_rows", rows);
}


GAME_TEST(MM8NativeRelicState, OriginalAdverseStatEffectsReachActualEquipInEveryIdentificationAndBrokenState) {
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    auto &hero = pParty->pCharacters[0];
    const ItemId id = static_cast<ItemId>(523);
    ASSERT_EQ(pItemTable->items[id].rarity, RARITY_RELIC);
    ASSERT_EQ(pItemTable->items[id].type, ITEM_TYPE_SINGLE_HANDED);
    ASSERT_EQ(pItemTable->items[id].skill, SKILL_SWORD);
    hero.classType = CLASS_MM8_KNIGHT;
    hero.uCurrentFace = 0;
    hero.mm8ClassForm.reset();
    hero.mm8Appearance.reset();
    hero.inventory.clear();
    hero.conditions.resetAll();
    hero.pCharacterBuffs.fill(SpellBuff{});
    hero.mm8CharacterBuffs.fill(SpellBuff{});
    pParty->pPartyBuffs.fill(SpellBuff{});
    hero._stats.fill(100);
    hero._statBonuses.fill(0);
    hero.sResWaterBase = 100;
    hero.sResWaterBonus = 0;
    hero.uBirthYear = pParty->uCurrentYear - 20;
    hero.sAgeModifier = 0;
    for (int native = 0; native < 39; ++native)
        hero.setSkillValue(*mm8::engineSkill(native), CombinedSkillValue());
    hero.setSkillValue(SKILL_CLUB, CombinedSkillValue::novice());
    hero.setSkillValue(SKILL_MISC, CombinedSkillValue::novice());
    hero.setSkillValue(SKILL_SWORD, CombinedSkillValue(10, MASTERY_NOVICE));
    ASSERT_GE(hero.maxSkillMastery(SKILL_SWORD), MASTERY_NOVICE);
    hero.health = hero.GetMaxHealth();
    hero.mana = hero.GetMaxMana();
    GameUI_ReloadPlayerPortraits(0, 0);
    game.goToInventory(0);
    int rows = 0;
    for (bool identified : {false, true}) {
        for (bool broken : {false, true}) {
            SCOPED_TRACE(fmt::format("identified{} broken{}", identified, broken));
            pParty->takeHoldingItem();
            hero.inventory.clear();
            ASSERT_EQ(hero.GetActualPersonality(), 100);
            ASSERT_EQ(hero.GetActualResistance(ATTRIBUTE_RESIST_WATER), 100);
            Item item = effect_test::nativeItem(id);
            item.flags = ItemFlags((identified ? 1 : 0) | (broken ? 2 : 0));
            ASSERT_TRUE(hero.inventory.tryAdd(Pointi(0, 0), item));
            const auto before = equipment_selection::owned();
            ASSERT_NO_FATAL_FAILURE(equipment_selection::pick(game, id));
            ASSERT_NO_FATAL_FAILURE(equipment_selection::body(game, false));
            ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
            ASSERT_TRUE(hero.inventory.entry(ITEM_SLOT_MAIN_HAND));
            EXPECT_EQ(equipment_selection::owned(), before);
            // Original500-based dispatch523 ->49042A: Personality2 subtracts15, Water12 subtracts50.
            EXPECT_EQ(hero.GetItemsBonus(ATTRIBUTE_PERSONALITY), broken ? 0 : -15);
            EXPECT_EQ(hero.GetItemsBonus(ATTRIBUTE_RESIST_WATER), broken ? 0 : -50);
            EXPECT_EQ(hero.GetActualPersonality(), broken ? 100 : 85);
            EXPECT_EQ(hero.GetActualResistance(ATTRIBUTE_RESIST_WATER), broken ? 100 : 50);
            ++rows;
        }
    }
    EXPECT_EQ(rows, 4);
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("actual_native_relic_state_rows", rows);
}


GAME_TEST(MM8NativeArtifactAttributes, EveryNativeArtifactAndRelicDefinitionUsesActualLegalEquipmentInputAndIndependentAttributeLeaves) {
    namespace reference = artifact_attribute_test;
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    auto &hero = pParty->pCharacters[0];
    hero.mm8ClassForm.reset();
    hero.mm8Appearance.reset();
    pParty->pPartyBuffs.fill(SpellBuff{});
    int rows = 0;
    int getters = 0;
    std::set<std::pair<int, int>> nonzeroLeaves;
    int groups = 0;
    for (int native = 500; native <= 537; ++native) {
        const ItemId id = static_cast<ItemId>(native);
        const auto &definition = pItemTable->items[id];
        ASSERT_TRUE(definition.rarity == RARITY_ARTIFACT || definition.rarity == RARITY_RELIC);
        ASSERT_TRUE(mm8::equipSlot(definition.type));
        pParty->takeHoldingItem();
        hero.inventory.clear();
        std::vector<Skill> focuses = {SKILL_INVALID};
        for (const auto &effect : reference::effects) {
            if (effect.item != native)
                continue;
            auto skill = mm8::standardSkillItemAttribute(static_cast<Attribute>(effect.attribute));
            if (effect.halfSkill != SKILL_INVALID)
                skill = effect.halfSkill;
            if (effect.attribute == 44)
                skill = SKILL_BOW;
            if (skill && std::ranges::find(focuses, *skill) == focuses.end())
                focuses.push_back(*skill);
        }
        for (Skill focus : focuses) {
            ++groups;
            bool legal = false;
            // Each native class/body supports the selected skill domain. Acquisition/promotion remain fixtures.
            for (int cls = 0; cls < 16 && !legal; ++cls) {
                hero.classType = *mm8::engineClass(cls);
                for (int face = 0; face < mm8::kClassFaceCount; ++face) {
                    const int bodyClass = mm8::portraitRules().nativeClasses[face];
                    if (bodyClass != cls && bodyClass != (cls & ~1))
                        continue;
                    hero.uCurrentFace = face;
                    const bool needsSkill = isWeapon(definition.type) || definition.type == ITEM_TYPE_ARMOUR ||
                        definition.type == ITEM_TYPE_SHIELD;
                    if (!hero.CanEquip_RaceAndAlignmentCheck(id) || (needsSkill && hero.maxSkillMastery(definition.skill) == MASTERY_NONE))
                        continue;
                    if (focus != SKILL_INVALID && hero.maxSkillMastery(focus) == MASTERY_NONE)
                        continue;
                    legal = true;
                    break;
                }
            }
            ASSERT_TRUE(legal) << native << " focus" << std::to_underlying(focus);
            hero.conditions.resetAll();
            hero.pCharacterBuffs.fill(SpellBuff{});
            hero.mm8CharacterBuffs.fill(SpellBuff{});
            hero._stats.fill(100);
            hero._statBonuses.fill(0);
            hero.uBirthYear = pParty->uCurrentYear - 20;
            hero.sAgeModifier = 0;
            GameUI_ReloadPlayerPortraits(0, hero.uCurrentFace);
            game.goToInventory(0);
            for (int rank : {0, 1, 60, 63}) {
                for (int index = 0; index < 39; ++index) {
                    const Skill skill = *mm8::engineSkill(index);
                    hero.setSkillValue(skill, rank && hero.maxSkillMastery(skill) != MASTERY_NONE ?
                        CombinedSkillValue(rank, MASTERY_NOVICE) : CombinedSkillValue());
                }
                hero.setSkillValue(SKILL_CLUB, CombinedSkillValue::novice());
                hero.setSkillValue(SKILL_MISC, CombinedSkillValue::novice());
                if (mm8::nativeSkill(definition.skill) && !hero.getSkillValue(definition.skill))
                    hero.setSkillValue(definition.skill, CombinedSkillValue::novice()); // Equip prerequisite, target bonuses remain gated.
                for (bool identified : {false, true}) {
                    for (bool broken : {false, true}) {
                        SCOPED_TRACE(fmt::format("native{} rank{} identified{} broken{}", native, rank, identified, broken));
                        pParty->takeHoldingItem();
                        hero.inventory.clear();
                        std::array<int, 47> before{};
                        std::array<int, 7> stats{};
                        for (int a = 0; a < 47; ++a)
                            before[a] = hero.GetItemsBonus(static_cast<Attribute>(a));
                        for (int a = 0; a < 7; ++a)
                            stats[a] = hero.GetActualStat(static_cast<Attribute>(a));
                        hero.health = hero.GetMaxHealth();
                        hero.mana = hero.GetMaxMana();
                        Item item = effect_test::nativeItem(id);
                        item.flags = ItemFlags((identified ? 1 : 0) | (broken ? 2 : 0));
                        ASSERT_TRUE(hero.inventory.tryAdd(item));
                        const auto owned = equipment_selection::owned();
                        ASSERT_NO_FATAL_FAILURE(equipment_selection::pick(game, id));
                        ASSERT_NO_FATAL_FAILURE(equipment_selection::body(game, false));
                        ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
                        ASSERT_EQ(hero.inventory.find(id).zone(), INVENTORY_ZONE_EQUIPMENT);
                        EXPECT_EQ(equipment_selection::owned(), owned);
                        for (int a = 0; a < 47; ++a) {
                            // Native combat attributes24..32 have separate selected-weapon consumers.
                            if (a >= 24 && a <= 32)
                                continue;
                            const auto attr = static_cast<Attribute>(a);
                            const auto effect = reference::effect(native, a);
                            int delta = 0;
                            if (!broken && effect) {
                                delta = effect->flat + effect->independent;
                                if (effect->halfSkill != SKILL_INVALID)
                                    delta += hero.getSkillValue(effect->halfSkill).level() / 2;
                                auto skill = mm8::standardSkillItemAttribute(attr);
                                if (a == 44)
                                    skill = SKILL_BOW;
                                if (skill && !hero.getSkillValue(*skill))
                                    delta = 0;
                            }
                            if (!broken && a == 9 && isPassiveEquipment(definition.type))
                                delta += item.GetDamageDice() + item.GetDamageMod();
                            EXPECT_EQ(hero.GetItemsBonus(attr), before[a] + delta) << a;
                            if (a < 7)
                                EXPECT_EQ(hero.GetActualStat(attr), stats[a] + delta);
                            ++getters;
                            if (!broken && effect && rank == 63 && identified && delta != 0)
                                nonzeroLeaves.emplace(native, a);
                        }
                        ++rows;
                    }
                }
            }
        }
    }
    EXPECT_EQ(rows, groups * 4 * 4);
    EXPECT_EQ(nonzeroLeaves.size(), reference::effects.size());
    testing::Test::RecordProperty("initialized_games", 1);
    testing::Test::RecordProperty("native_artifact_equipment_state_rows", rows);
    testing::Test::RecordProperty("actual_attribute_getter_rows", getters);
    testing::Test::RecordProperty("independent_nonzero_attribute_leaves", nonzeroLeaves.size());
    testing::Test::RecordProperty("legal_native_class_skill_groups", groups);
}


GAME_TEST(MM8NativeRelicState, DISABLED_CaptureNativeAdverseAttributePanel) {
    const char *path = std::getenv("MM8_SYSTEMS_CAPTURE_PATH");
    ASSERT_NE(path, nullptr);
    ASSERT_NO_FATAL_FAILURE(createClassProfileHero(game));
    auto &hero = pParty->pCharacters[0];
    hero.classType = CLASS_MM8_KNIGHT;
    hero.uCurrentFace = 0;
    hero.mm8ClassForm.reset();
    hero.mm8Appearance.reset();
    hero.inventory.clear();
    hero.conditions.resetAll();
    hero.pCharacterBuffs.fill(SpellBuff{});
    hero.mm8CharacterBuffs.fill(SpellBuff{});
    pParty->pPartyBuffs.fill(SpellBuff{});
    hero._stats.fill(100);
    hero._statBonuses.fill(0);
    hero.uBirthYear = pParty->uCurrentYear - 20;
    hero.sAgeModifier = 0;
    hero.setSkillValue(SKILL_SWORD, CombinedSkillValue::novice(10));
    hero.health = hero.GetMaxHealth();
    hero.mana = hero.GetMaxMana();
    GameUI_ReloadPlayerPortraits(0, 0);
    game.goToInventory(0);
    const auto id = static_cast<ItemId>(523);
    ASSERT_TRUE(hero.inventory.tryAdd(effect_test::nativeItem(id)));
    ASSERT_NO_FATAL_FAILURE(equipment_selection::pick(game, id));
    ASSERT_NO_FATAL_FAILURE(equipment_selection::body(game, false));
    ASSERT_EQ(hero.GetActualPersonality(), 85);
    game.pressGuiButton("CharacterWindow_Stats");
    game.tick();
    writeOffscreenCapture(path, drawOffscreenGameFrame(game, true));
}
