#include <algorithm>
#include <array>
#include <string>

#include "Testing/Game/GameTest.h"

#include "Application/GameConfig.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/MM6/MM6CreationRules.h"
#include "Engine/MM6/MM6PlayerSpell.h"
#include "Engine/Mods/MinotaurCleric.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Party.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Spells/MM6SpellRules.h"
#include "Engine/Spells/SpellEnumFunctions.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"

#include "Utility/Math/TrigLut.h"
#include "Utility/ScopeGuard.h"

namespace {

constexpr std::array<int, 3> casters = {0, 1, 2};

PlatformKey characterKey(int index) {
    return static_cast<PlatformKey>(static_cast<int>(PlatformKey::KEY_DIGIT_1) + index);
}

void startSystemsParty(EngineController &game) {
    // Both borrowed bodies and the native Cleric control are created by the ordinary four-member creation UI.
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (Pointi arrow : {Pointi(102, 39), Pointi(102, 39), Pointi(261, 39), Pointi(261, 39)}) {
        game.pressAndReleaseButton(BUTTON_LEFT, arrow);
        game.tick();
    }
    for (int member = 0; member < 4; ++member) {
        game.pressAndReleaseKey(characterKey(member));
        game.tick();
        const int classId = member < 2 ? 18 : member == 2 ? 3 : 12;
        // Native MM6 class buttons are anonymous; select the visible control by its normal message payload.
        GUIButton *choice = nullptr;
        for (GUIButton *button : pGUIWindow_CurrentMenu->vButtons)
            if (button->msg == UIMSG_PlayerCreationSelectClass && button->msg_param == classId && button->rect.h > 0)
                choice = button;
        ASSERT_NE(choice, nullptr) << "Missing class choice " << classId;
        game.pressAndReleaseButton(BUTTON_LEFT, choice->rect.center());
        game.tick();
        ASSERT_EQ(static_cast<int>(pParty->pCharacters[member].classType), classId);
        for (int skill = 0; skill < 3; ++skill) {
            game.pressGuiButton(fmt::format("PartyCreation_Skill{}", skill));
            game.tick();
        }
        for (int attribute = 0; attribute < 7; ++attribute) {
            for (int point = 0; point < 3; ++point) {
                game.pressAndReleaseKey(PlatformKey::KEY_ADD);
                game.tick();
            }
            game.pressAndReleaseKey(PlatformKey::KEY_DOWN);
            game.tick();
        }
    }
    ASSERT_EQ(CharacterCreation_GetUnspentAttributePointCount(), 0);
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_EQ(pParty->pCharacters[0].uCurrentFace, 12);
    ASSERT_EQ(pParty->pCharacters[1].uCurrentFace, 13);
    ASSERT_EQ(pParty->pCharacters[0].classType, static_cast<Class>(18));
    ASSERT_EQ(pParty->pCharacters[1].classType, static_cast<Class>(18));
    ASSERT_EQ(pParty->pCharacters[2].classType, static_cast<Class>(3));
}

void useFromBackpack(EngineController &game, int member, ItemId item) {
    game.goToGame();
    game.goToInventory(member);
    InventoryEntry entry = pParty->pCharacters[member].inventory.find(item);
    ASSERT_TRUE(entry);
    ASSERT_EQ(entry.zone(), INVENTORY_ZONE_GRID);
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(14, 17) + entry.geometry().topLeft() * 32 + Pointi(16, 16));
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, item);
    game.pressAndReleaseButton(BUTTON_LEFT, {550, 200});
    game.tick();
    game.goToGame();
}

void learnFromBook(EngineController &game, int member, SpellId spell) {
    const ItemId book = static_cast<ItemId>(299 + static_cast<int>(spell));
    ASSERT_FALSE(pParty->pCharacters[member].bHaveSpell[spell]);
    ASSERT_TRUE(pParty->pCharacters[member].inventory.tryAdd(Item(book)));
    useFromBackpack(game, member, book);
    ASSERT_TRUE(pParty->pCharacters[member].bHaveSpell[spell]);
    EXPECT_FALSE(pParty->pCharacters[member].inventory.find(book));
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
}

void waitForRecovery(EngineController &game, int member) {
    for (int frame = 0; frame < 256 && pParty->pCharacters[member].timeToRecovery > 0_ticks; ++frame)
        game.tick();
    ASSERT_EQ(pParty->pCharacters[member].timeToRecovery, 0_ticks);
}

void castAtSelf(EngineController &game, int member, SpellId spell) {
    waitForRecovery(game, member);
    game.pressAndReleaseKey(characterKey(member));
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_C);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_SPELL_BOOK);
    game.pressGuiButton(fmt::format("SpellBook_School{}", static_cast<int>(magicSchoolForSpell(spell))));
    game.tick();
    const std::string button = fmt::format("SpellBook_Spell{}", spellIndexInMagicSchool(spell));
    game.pressGuiButton(button);
    game.tick();
    game.pressGuiButton(button);
    game.tick(2);
    // A character-target picker overlays SCREEN_GAME; SCREEN_CASTING is the inventory/enchantment screen.
    ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
    game.pressAndReleaseKey(characterKey(member));
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
}

void normalizeVitals(Character &character) {
    // Fixture: equal developed stats/level isolate class consumers, rather than re-testing racial creation costs.
    for (Attribute attribute : allStatAttributes())
        character._stats[attribute] = 50;
    character.uLevel = 10;
    character.setSkillValue(SKILL_BODYBUILDING, CombinedSkillValue::novice(4));
    character.setSkillValue(SKILL_MEDITATION, CombinedSkillValue::novice(4));
    character.uSkillPoints = 23;
}

ItemId firstOrdinaryWeapon(Skill skill, ItemType type) {
    for (ItemId id : pItemTable->items.indices())
        if (static_cast<int>(id) < 65 && pItemTable->items[id].skill == skill && pItemTable->items[id].type == type)
            return id;
    return ITEM_NULL;
}

void hitTarget(EngineController &game, int member, int target, bool ranged) {
    Character &attacker = pParty->pCharacters[member];
    const int before = pActors[target].hp;
    const int minimum = ranged ? attacker.GetRangedDamageMin() : attacker.GetMeleeDamageMinimal();
    const int maximum = ranged ? attacker.GetRangedDamageMax() : attacker.GetMeleeDamageMaximal();
    const int mana = attacker.mana;
    ASSERT_GE(minimum, 1);
    ASSERT_GE(maximum, minimum);
    bool recoveredFromSwing = false;
    for (int attempt = 0; attempt < 32 && pActors[target].hp == before; ++attempt) {
        waitForRecovery(game, member);
        // Clicking an already-active portrait opens its record screen. The controller selects only when needed.
        game.goToGame();
        if (!pParty->hasActiveCharacter() || pParty->activeCharacterIndex() != member) {
            game.pressAndReleaseKey(characterKey(member));
            game.tick();
        }
        ASSERT_EQ(current_screen_type, SCREEN_GAME);
        ASSERT_EQ(pParty->activeCharacterIndex(), member);
        game.pointMouseAtActor(target);
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
        recoveredFromSwing |= attacker.timeToRecovery > 0_ticks;
        for (int frame = 0; frame < 64 && pActors[target].hp == before && attacker.timeToRecovery > 0_ticks; ++frame)
            game.tick();
    }
    const int damage = before - pActors[target].hp;
    EXPECT_GE(damage, minimum);
    EXPECT_LE(damage, maximum);
    EXPECT_TRUE(recoveredFromSwing);
    EXPECT_EQ(attacker.mana, mana);
    waitForRecovery(game, member);
}

} // namespace

GAME_TEST(MM6SystemsAudit, MinotaurAndClericBooksCastsPotionsAndRestUseDevelopedVitals) {
    if (!minotaur::ready(GameTitle::MM6) || !engine->resources()->hasMinotaurArt())
        GTEST_SKIP() << "Requires enabled MM6 Minotaur Cleric and its configured native MM8 appearance archive";
    startSystemsParty(game);
    constexpr std::array spells = {mm6::SPELL_CURE_WOUNDS, mm6::SPELL_REMOVE_FEAR, mm6::SPELL_BLESS};
    for (int member : casters) {
        Character &caster = pParty->pCharacters[member];
        caster.inventory.clear();
        normalizeVitals(caster);
        for (Skill school : {SKILL_BODY, SKILL_MIND, SKILL_SPIRIT})
            caster.setSkillValue(school, CombinedSkillValue::novice(4));
        for (SpellId spell : spells)
            caster.bHaveSpell[spell] = false; // Remove starting knowledge before the actual book-learning operation.
        for (SpellId spell : spells)
            learnFromBook(game, member, spell);
        caster.health = 1;
        caster.mana = caster.GetMaxMana();
    }
    const int nativeHp = pParty->pCharacters[2].GetMaxHealth();
    const int nativeSp = pParty->pCharacters[2].GetMaxMana();
    ASSERT_GT(nativeSp, 20);
    for (int member : casters) {
        SCOPED_TRACE(member);
        Character &caster = pParty->pCharacters[member];
        EXPECT_EQ(caster.GetMaxHealth(), nativeHp);
        EXPECT_EQ(caster.GetMaxMana(), nativeSp);
        caster.conditions.set(CONDITION_FEAR, pParty->GetPlayingTime()); // Scenario's recent condition, not a cure outcome.
        int spent = 0;
        for (SpellId spell : spells) {
            SCOPED_TRACE(fmt::format("spell={}", static_cast<int>(spell)));
            const int mana = caster.mana;
            castAtSelf(game, member, spell);
            const int cost = mm6::spellManaRecovery(spell, MASTERY_NOVICE).mana;
            spent += cost;
            EXPECT_EQ(caster.mana, mana - cost);
            EXPECT_GT(caster.timeToRecovery, 0_ticks);
            if (spell == mm6::SPELL_CURE_WOUNDS)
                EXPECT_EQ(caster.health, 14); // 13 healing from native rank-4 Cure Wounds.
            if (spell == mm6::SPELL_REMOVE_FEAR)
                EXPECT_FALSE(caster.conditions.has(CONDITION_FEAR));
            if (spell == mm6::SPELL_BLESS)
                EXPECT_TRUE(caster.pCharacterBuffs[CHARACTER_BUFF_BLESS].Active());
        }
        EXPECT_EQ(caster.mana, nativeSp - spent);
        waitForRecovery(game, member);
        const int depleted = caster.mana;
        ASSERT_TRUE(caster.inventory.tryAdd(Item(static_cast<ItemId>(165))));
        useFromBackpack(game, member, static_cast<ItemId>(165)); // Native Magic Potion, via the actual paperdoll target.
        EXPECT_EQ(caster.mana, std::min(nativeSp, depleted + 10));
        EXPECT_FALSE(caster.inventory.find(static_cast<ItemId>(165)));
        EXPECT_EQ(caster.uSkillPoints, 23);
        for (Skill school : {SKILL_BODY, SKILL_MIND, SKILL_SPIRIT})
            EXPECT_EQ(caster.getSkillValue(school), CombinedSkillValue::novice(4));
    }
    const int food = pParty->GetFood();
    {
        // This case verifies an uninterrupted eight-hour rest. Random rest encounters have separate native controls.
        MapData &map = pMapTable->pInfos[engine->_currentLoadedMapId];
        const auto encounterChance = map.encounterChance;
        MM_AT_SCOPE_EXIT(map.encounterChance = encounterChance);
        map.encounterChance = 0;
        game.restAndHeal();
    }
    EXPECT_EQ(pParty->GetFood(), food - 1);
    for (int member : casters) {
        const Character &caster = pParty->pCharacters[member];
        EXPECT_EQ(caster.health, nativeHp);
        EXPECT_EQ(caster.mana, nativeSp);
        EXPECT_FALSE(caster.pCharacterBuffs[CHARACTER_BUFF_BLESS].Active());
        EXPECT_EQ(caster.uSkillPoints, 23);
        for (SpellId spell : spells)
            EXPECT_TRUE(caster.bHaveSpell[spell]);
    }
}

GAME_TEST(MM6SystemsAudit, MinotaurAxesBrokenWeaponsAndNativeArcherHitThroughTheRealAttackLoop) {
    if (!minotaur::ready(GameTitle::MM6) || !engine->resources()->hasMinotaurArt())
        GTEST_SKIP() << "Requires enabled MM6 Minotaur Cleric and its configured native MM8 appearance archive";
    startSystemsParty(game);
    const ItemId axe = firstOrdinaryWeapon(SKILL_AXE, ITEM_TYPE_SINGLE_HANDED);
    const ItemId mace = firstOrdinaryWeapon(SKILL_MACE, ITEM_TYPE_SINGLE_HANDED);
    const ItemId bow = firstOrdinaryWeapon(SKILL_BOW, ITEM_TYPE_BOW);
    ASSERT_NE(axe, ITEM_NULL);
    ASSERT_NE(mace, ITEM_NULL);
    ASSERT_NE(bow, ITEM_NULL);
    const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    Actor *dummy = game.spawnMonster(pParty->pos + ahead * 150, static_cast<MonsterId>(76), SPAWN_DUMMY | SPAWN_NO_RESISTANCES);
    const int target = dummy->id;
    dummy->hp = 10000; // A single non-attacking fixture survives every measured hit; no outcome is written after attacks.
    for (int tier = 0; tier < 3; ++tier) {
        for (int member : casters) {
            SCOPED_TRACE(fmt::format("tier={} member={}", tier, member));
            Character &attacker = pParty->pCharacters[member];
            attacker.classType = static_cast<Class>((member < 2 ? 18 : 3) + tier); // Promotion quests are covered separately.
            attacker.inventory.clear();
            normalizeVitals(attacker);
            const Skill skill = member < 2 ? SKILL_AXE : SKILL_MACE;
            ASSERT_TRUE(mm6::classLearnsSkill(attacker, skill));
            attacker.setSkillValue(skill, CombinedSkillValue(8, MASTERY_MASTER));
            ASSERT_TRUE(attacker.inventory.equip(ITEM_SLOT_MAIN_HAND, Item(member < 2 ? axe : mace)));
            dummy->pos = pParty->pos + ahead * 150;
            hitTarget(game, member, target, false);
            attacker.inventory.entry(ITEM_SLOT_MAIN_HAND)->SetBroken();
            EXPECT_TRUE(attacker.IsUnarmed());
            hitTarget(game, member, target, false);
            EXPECT_TRUE(attacker.inventory.entry(ITEM_SLOT_MAIN_HAND)->IsBroken());
        }
        Character &archer = pParty->pCharacters[3];
        archer.classType = static_cast<Class>(12 + tier);
        archer.inventory.clear();
        normalizeVitals(archer);
        ASSERT_TRUE(mm6::classLearnsSkill(archer, SKILL_BOW));
        archer.setSkillValue(SKILL_BOW, CombinedSkillValue::novice(8)); // One arrow per attack isolates its damage range.
        ASSERT_TRUE(archer.inventory.equip(ITEM_SLOT_BOW, Item(bow)));
        dummy->pos = pParty->pos + ahead * 1000;
        hitTarget(game, 3, target, true);
    }
}
