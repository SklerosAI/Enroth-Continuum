#include <algorithm>
#include <array>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "Application/GameConfig.h"

#include "Engine/Localization.h"

#include "Engine/MM8/MM8MasteryTraining.h"

#include "Engine/Objects/Actor.h"

#include "GUI/GUIButton.h"

#include "GUI/UI/NPCTopics.h"

#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UIDialogue.h"

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Sprites.h"
#include "Engine/MM8/MM8CharacterClass.h"
#include "Engine/MM8/MM8ClassForms.h"
#include "Engine/MM8/MM8Classes.h"
#include "Engine/MM8/MM8RosterRules.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/Item.h"
#include "Engine/Objects/Monsters.h"
#include "Engine/Party.h"
#include "Engine/PriceCalculator.h"
#include "Engine/Graphics/LocationFunctions.h"
#include "Engine/MM8/MM8PersonalBuffs.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Snapshots/MM8FreshSessionCapture.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Snapshots/MM8SessionBacking.h"
#include "Engine/Spells/CastSpellInfo.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Spells/MM8DragonSpells.h"
#include "Engine/Tables/HostilityTable.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"
#include "Engine/Tables/ObjectTable.h"
#include "Engine/Tables/OverlayTable.h"
#include "Engine/Tables/PortraitFrameTable.h"

#include "GUI/GUIWindow.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/ItemGrid.h"
#include "GUI/UI/UISpellbook.h"

#include "Io/KeyboardActionMapping.h"

#include "Utility/Exception.h"
#include "Utility/Memory/Blob.h"
#include "Utility/ScopeGuard.h"

static constexpr int registeredVersion = 9;
static constexpr const char *registeredId = "test.forms:knight-counterexample";
static constexpr ItemId kOgreEar = static_cast<ItemId>(653); // MM8's items.txt number.

static void eatOgreEarFromThePack(EngineController &game) {
    game.pressAndReleaseKey(keyboardActionMapping->keyFor(INPUT_ACTION_OPEN_INVENTORY));
    game.tick(2); // The key queues the Inventory for the next frame.
    ASSERT_EQ(current_character_screen_window, WINDOW_CHARACTER_INVENTORY);
    const InventoryEntry ear = pParty->activeCharacter().inventory.find(kOgreEar);
    ASSERT_TRUE(ear);
    const Pointi cell = ear.geometry().topLeft();
    game.pressAndReleaseButton(BUTTON_LEFT, characterInventoryGridOrigin(GameTitle::MM8) + Pointi(cell.x * 32 + 16, cell.y * 32 + 16));
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, kOgreEar);
    game.pressAndReleaseButton(BUTTON_RIGHT, mm8HudPortraitPosition(0) + Pointi(31, 40));
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

static std::unique_ptr<MM8SessionResourceBundle> registeredClassProvider(bool withCatalog = true, bool zeroRankCaps = false, int merchantCap = -1) {
    const auto &native = engine->_mm8SessionResources->view();
    if (!native.classForms)
        throw Exception("Class rule fixture requires the selected native MM8 catalog");
    mm8::ClassFormNativeContext copied;
    copied.combat = native.classForms->combatRules();
    copied.effectiveRankCaps = native.classForms->resolve(0).rules.effectiveRankCaps;
    for (int cls = 0; cls < mm8::kClassCount; ++cls) {
        const auto &rules = native.classForms->resolve(cls).rules;
        copied.classes.hpBase[cls] = rules.hpBase;
        copied.classes.hpPerLevel[cls] = rules.hpPerLevel;
        copied.classes.spBase[cls] = rules.spBase;
        copied.classes.spPerLevel[cls] = rules.spPerLevel;
        copied.classes.manaAttribute[cls] = rules.manaAttribute;
        copied.classes.startingStats[cls] = rules.startingStats;
        copied.classes.masteryCaps[cls] = rules.masteryCaps;
        if (cls % 2 == 0)
            copied.classes.startingSkills[cls / 2] = rules.startingSkills;
        copied.names[cls] = rules.name;
        copied.descriptions[cls] = rules.description;
    }
    mm8::ClassFormDefinition custom;
    custom.identity = {4, mm8::ClassFormRef{registeredId, registeredVersion}};
    custom.rules = native.classForms->resolve(4).rules;
    custom.rules.name = "Synthetic registered knight";
    custom.rules.description = "A copied-provider counterexample, not a production class manifest.";
    custom.rules.trainingFactor = 7;
    custom.rules.hpBase = 123;
    custom.rules.hpPerLevel = 7;
    custom.rules.spBase = 31;
    custom.rules.spPerLevel = 4;
    custom.rules.manaAttribute = mm8::ManaAttribute::Intellect;
    custom.rules.masteryCaps[*mm8::nativeSkill(SKILL_FIRE)] = 4;
    custom.rules.masteryCaps[*mm8::nativeSkill(SKILL_SWORD)] = 0;
    custom.rules.effectiveRankCaps[*mm8::nativeSkill(SKILL_FIRE)] = 2;
    custom.rules.effectiveRankCaps[*mm8::nativeSkill(SKILL_DRAGON_ABILITY)] = 7;
    if (merchantCap >= 0)
        custom.rules.effectiveRankCaps[*mm8::nativeSkill(SKILL_MERCHANT)] = merchantCap;
    custom.rules.resistanceAdditions[0] = 37;
    custom.rules.resistance65000Mask = 1u << 5; // Getter sentinel is independent of damage-negation policy.
    custom.rules.highResistance = mm8::ClassHighResistancePolicy::CLASS_HIGH_RESISTANCE_ORDINARY_ROLLS;
    custom.rules.allowedRestrictedArtifacts.fill(false);
    custom.rules.allowedRestrictedArtifacts[0] = true; // Allow native Minotaur artifact504 despite Knight shadow.
    custom.rules.primaryAttack = mm8::ClassPrimaryAttackPolicy::CLASS_PRIMARY_ATTACK_NATIVE_DRAGON_RANGED;
    if (zeroRankCaps)
        for (Skill skill : {SKILL_FIRE, SKILL_BODYBUILDING, SKILL_MEDITATION, SKILL_DRAGON_ABILITY})
            custom.rules.effectiveRankCaps[*mm8::nativeSkill(skill)] = 0;
    mm8::ClassFormDefinition grounded;
    grounded.identity = {14, mm8::ClassFormRef{"test.forms:grounded-dragon", registeredVersion}};
    grounded.rules = native.classForms->resolve(14).rules;
    grounded.rules.primaryAttack = mm8::ClassPrimaryAttackPolicy::CLASS_PRIMARY_ATTACK_EQUIPPED_WEAPON;
    auto promoted = custom;
    promoted.identity = {5, mm8::ClassFormRef{"test.forms:explicit-promotion", registeredVersion}};
    promoted.rules.name = "Synthetic explicit promotion";
    promoted.rules.allowedRestrictedArtifacts.fill(false);
    promoted.rules.masteryCaps[*mm8::nativeSkill(SKILL_LIGHT)] = 4;
    promoted.rules.masteryCaps[*mm8::nativeSkill(SKILL_FIRE)] = 0;
    promoted.rules.effectiveRankCaps[*mm8::nativeSkill(SKILL_FIRE)] = 0;
    promoted.rules.hpBase = 1;
    promoted.rules.hpPerLevel = 1;
    promoted.rules.spBase = 0;
    promoted.rules.spPerLevel = 0;
    promoted.rules.manaAttribute = mm8::ManaAttribute::None;
    promoted.promotions.push_back({{3, std::nullopt}}); // Exact deliberate native conversion, not the base form's edge.
    custom.promotions.push_back({promoted.identity});
    const std::array definitions = {custom, grounded, promoted};
    const mm8::ClassFormCatalog catalog(GameTitle::MM8, copied, definitions);
    const Blob games = dfs->read("data/games.lod");
    MM8SessionResourceInputs inputs{games, native.portraits, *pItemTable, *pMapTable, *pPortraitFrameTable, *pNPCStats,
        *pOverlayTable, *pMonsterStats, *pMonsterList, *pObjectTable, *pSpriteFrameTable, *pSpellStats, *pHostilityTable};
    inputs.additionalNpcDomains = native.additionalNpcDomains;
    inputs.forkContext = native.forkContext;
    inputs.customRecruits = native.customRecruits;
    inputs.classForms = withCatalog ? &catalog : nullptr;
    return std::make_unique<MM8SessionResourceBundle>(GameTitle::MM8, inputs);
}

static void createRegisteredClassKnight(EngineController &game) {
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (int face = 0; face < 30 && pParty->pCharacters[0].classType != CLASS_MM8_KNIGHT; ++face) {
        game.pressGuiButton("PartyCreation_FaceNext");
        game.tick();
    }
    ASSERT_EQ(pParty->pCharacters[0].classType, CLASS_MM8_KNIGHT);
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
    game.tick(11); // Let the starting guard's authored arrival finish before later teacher input.
    game.goToGame();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_EQ(pParty->pCharacters[0].classType, CLASS_MM8_KNIGHT);
}

static void normalizeClassMathFixture(Character *hero) {
    // Synthetic arithmetic fixture after ordinary creation: no item, buff, condition, age or temporary-stat terms.
    hero->inventory.clear();
    hero->pCharacterBuffs.fill(SpellBuff{});
    hero->mm8CharacterBuffs.fill(SpellBuff{});
    pParty->pPartyBuffs.fill(SpellBuff{});
    hero->conditions.resetAll();
    hero->_stats.fill(13); // Native neutral stat bonus;10 gives -2.
    hero->_statBonuses.fill(0);
    hero->uLevel = 10;
    hero->sLevelModifier = 0;
    hero->sAgeModifier = 0;
    hero->uBirthYear = pParty->uCurrentYear - 20;
    hero->setSkillValue(SKILL_BODYBUILDING, CombinedSkillValue(3, MASTERY_EXPERT));
    hero->setSkillValue(SKILL_MEDITATION, CombinedSkillValue(2, MASTERY_EXPERT));
    hero->setSkillValue(SKILL_FIRE, CombinedSkillValue(63, MASTERY_GRANDMASTER));
    hero->setSkillValue(SKILL_DRAGON_ABILITY, CombinedSkillValue(63, MASTERY_GRANDMASTER));
    hero->sResFireBase = 11;
    hero->sResFireBonus = 0;
    hero->sResMindBase = 0;
    hero->sResMindBonus = 0;
}

GAME_TEST(MM8RegisteredClassRules, ActualGettersUseRegisteredRulesRatherThanTheKnightWireShadow) {
    game.goToMainMenu();
    auto replacement = registeredClassProvider();
    auto previous = std::move(engine->_mm8SessionResources);
    engine->_mm8SessionResources = std::move(replacement);
    ScopeGuard restore([&] { game.goToMainMenu(); engine->_mm8SessionResources = std::move(previous); });
    createRegisteredClassKnight(game);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    game.runGameRoutine([&] {
        auto &hero = pParty->pCharacters[0];
        normalizeClassMathFixture(&hero);
        const auto &native = engine->_mm8SessionResources->view().classForms->resolve(4).rules;
        const int nativeHealth = hero.GetMaxHealth();
        const int nativeMana = hero.GetMaxMana();
        const auto nativeFire = hero.getActualSkillValue(SKILL_FIRE);
        const auto nativeDragon = hero.getActualSkillValue(SKILL_DRAGON_ABILITY);
        const auto nativeSwordCap = hero.maxSkillMastery(SKILL_SWORD);
        EXPECT_EQ(nativeHealth, native.hpBase + native.hpPerLevel * 16); //10 levels + Expert Bodybuilding3×2.
        EXPECT_EQ(nativeMana, 0);
        EXPECT_EQ(hero.maxSkillMastery(SKILL_FIRE), MASTERY_NONE);
        EXPECT_GT(nativeSwordCap, MASTERY_NONE);
        EXPECT_EQ(nativeFire.level(), native.effectiveRankCaps[*mm8::nativeSkill(SKILL_FIRE)]);
        EXPECT_EQ(nativeDragon.level(), native.effectiveRankCaps[*mm8::nativeSkill(SKILL_DRAGON_ABILITY)]);
        // Explicit class attachment fixture only. Production class-file admission and durable owner remain closed.
        hero.mm8ClassForm = mm8::ClassFormRef{registeredId, registeredVersion};
        ScopeGuard clearForm([&] { hero.mm8ClassForm.reset(); });
        EXPECT_EQ(hero.GetMaxHealth(), 235); //123+7×(10+3×2), with native stat13 bonus0.
        EXPECT_EQ(hero.GetMaxMana(), 87); //31+4×(10+2×2), now Intellect-based despite the Knight shadow.
        EXPECT_NE(hero.GetMaxHealth(), nativeHealth);
        EXPECT_NE(hero.GetMaxMana(), nativeMana);
        EXPECT_EQ(hero.maxSkillMastery(SKILL_FIRE), MASTERY_GRANDMASTER);
        EXPECT_EQ(hero.maxSkillMastery(SKILL_SWORD), MASTERY_NONE);
        EXPECT_EQ(localization->className(hero), "Synthetic registered knight");
        EXPECT_EQ(localization->classDescription(hero), "A copied-provider counterexample, not a production class manifest.");
        EXPECT_EQ(NameAndTitle(hero), NameAndTitle(hero.name, "Synthetic registered knight"));
        EXPECT_EQ(GetSkillColor(hero, SKILL_FIRE, MASTERY_GRANDMASTER), ui_character_skillinfo_can_learn);
        EXPECT_EQ(GetSkillColor(hero, SKILL_LIGHT, MASTERY_GRANDMASTER), ui_character_skillinfo_can_learn_gm);
        EXPECT_EQ(GetSkillColor(hero, SKILL_SWORD, MASTERY_MASTER), ui_character_skillinfo_cant_learn);
        EXPECT_EQ(hero.getActualSkillValue(SKILL_FIRE), CombinedSkillValue(2, MASTERY_GRANDMASTER));
        EXPECT_EQ(hero.getActualSkillValue(SKILL_DRAGON_ABILITY), CombinedSkillValue(7, MASTERY_GRANDMASTER));
        EXPECT_EQ(hero.getSkillValue(SKILL_FIRE), CombinedSkillValue(63, MASTERY_GRANDMASTER));
        EXPECT_EQ(hero.getSkillValue(SKILL_DRAGON_ABILITY), CombinedSkillValue(63, MASTERY_GRANDMASTER));
        EXPECT_EQ(hero.GetBaseResistance(ATTRIBUTE_RESIST_FIRE), 48);
        EXPECT_EQ(hero.GetActualResistance(ATTRIBUTE_RESIST_FIRE), 48);
        EXPECT_EQ(hero.GetBaseResistance(ATTRIBUTE_RESIST_MIND), 65000);
        hero.mm8ClassForm.reset();
        EXPECT_EQ(hero.GetMaxHealth(), nativeHealth);
        EXPECT_EQ(hero.GetMaxMana(), nativeMana);
        EXPECT_EQ(hero.maxSkillMastery(SKILL_SWORD), nativeSwordCap);
        EXPECT_EQ(hero.maxSkillMastery(SKILL_FIRE), MASTERY_NONE);
        EXPECT_EQ(hero.getActualSkillValue(SKILL_FIRE), nativeFire);
        EXPECT_EQ(hero.getActualSkillValue(SKILL_DRAGON_ABILITY), nativeDragon);
        EXPECT_EQ(hero.GetBaseResistance(ATTRIBUTE_RESIST_FIRE), 11);
        EXPECT_EQ(hero.GetBaseResistance(ATTRIBUTE_RESIST_MIND), 0);
    });
}

GAME_TEST(MM8RegisteredClassRules, InvalidIdentityOrMissingProviderRefusesWithoutChangingTheCharacter) {
    game.goToMainMenu();
    auto replacement = registeredClassProvider();
    auto withoutCatalog = registeredClassProvider(false);
    auto previous = std::move(engine->_mm8SessionResources);
    engine->_mm8SessionResources = std::move(replacement);
    ScopeGuard restore([&] { game.goToMainMenu(); engine->_mm8SessionResources = std::move(previous); });
    createRegisteredClassKnight(game);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    game.runGameRoutine([&] {
        auto &hero = pParty->pCharacters[0];
        normalizeClassMathFixture(&hero);
        ScopeGuard validBeforeDrawing([&] { hero.classType = CLASS_MM8_KNIGHT; hero.mm8ClassForm.reset(); });
        const auto refuses = [&] {
            const Character before = hero;
            EXPECT_THROW(localization->className(hero), Exception);
            EXPECT_THROW(localization->classDescription(hero), Exception);
            EXPECT_THROW(hero.GetMaxHealth(), Exception);
            EXPECT_THROW(hero.GetMaxMana(), Exception);
            EXPECT_THROW(hero.maxSkillMastery(SKILL_FIRE), Exception);
            EXPECT_THROW(hero.getActualSkillValue(SKILL_FIRE), Exception);
            EXPECT_THROW(hero.getActualSkillValue(SKILL_DRAGON_ABILITY), Exception);
            EXPECT_THROW(hero.GetBaseResistance(ATTRIBUTE_RESIST_FIRE), Exception);
            EXPECT_THROW(hero.CanEquip_RaceAndAlignmentCheck(static_cast<ItemId>(515)), Exception);
            EXPECT_THROW(mm8::attacksAsDragon(hero), Exception);
            EXPECT_EQ(hero.classType, before.classType);
            EXPECT_EQ(hero.mm8ClassForm, before.mm8ClassForm);
            EXPECT_EQ(hero.name, before.name);
            EXPECT_EQ(hero.health, before.health);
            EXPECT_EQ(hero.mana, before.mana);
            EXPECT_EQ(hero.experience, before.experience);
            EXPECT_EQ(hero._stats, before._stats);
            EXPECT_EQ(hero.inventory.size(), before.inventory.size());
            EXPECT_EQ(hero.getSkillValue(SKILL_FIRE), before.getSkillValue(SKILL_FIRE));
            EXPECT_EQ(hero.getSkillValue(SKILL_DRAGON_ABILITY), before.getSkillValue(SKILL_DRAGON_ABILITY));
        };
        for (int bad = 0; bad < 3; ++bad) {
            hero.classType = CLASS_MM8_KNIGHT;
            hero.mm8ClassForm = mm8::ClassFormRef{registeredId, registeredVersion};
            if (bad == 0) hero.mm8ClassForm->id = "test.forms:missing";
            if (bad == 1) ++hero.mm8ClassForm->version;
            if (bad == 2) hero.classType = CLASS_MM8_CLERIC;
            refuses();
        }
        hero.classType = CLASS_MM8_KNIGHT;
        hero.mm8ClassForm = mm8::ClassFormRef{registeredId, registeredVersion};
        {
            std::swap(engine->_mm8SessionResources, withoutCatalog);
            ScopeGuard restoreProvider([&] { std::swap(engine->_mm8SessionResources, withoutCatalog); });
            refuses();
        }
        EXPECT_EQ(hero.mm8ClassForm, (mm8::ClassFormRef{registeredId, registeredVersion}));
    });
}

GAME_TEST(MM8RegisteredClassRules, ZeroRankCapsPreserveLearnedStateAndPermitTemporaryRingOverrides) {
    game.goToMainMenu();
    auto replacement = registeredClassProvider(true, true);
    auto previous = std::move(engine->_mm8SessionResources);
    engine->_mm8SessionResources = std::move(replacement);
    ScopeGuard restore([&] { game.goToMainMenu(); engine->_mm8SessionResources = std::move(previous); });
    createRegisteredClassKnight(game);
    game.runGameRoutine([&] {
        auto &hero = pParty->pCharacters[0];
        normalizeClassMathFixture(&hero);
        hero.mm8ClassForm = mm8::ClassFormRef{registeredId, registeredVersion};
        ScopeGuard clearForm([&] { hero.mm8ClassForm.reset(); });
        const std::array skills = {SKILL_FIRE, SKILL_BODYBUILDING, SKILL_MEDITATION, SKILL_DRAGON_ABILITY};
        std::array<CombinedSkillValue, skills.size()> learned;
        for (size_t i = 0; i < skills.size(); ++i) {
            learned[i] = hero.getSkillValue(skills[i]);
            EXPECT_NE(learned[i], CombinedSkillValue::none());
            EXPECT_EQ(hero.getActualSkillValue(skills[i]), CombinedSkillValue::none());
        }
        EXPECT_EQ(hero.GetMaxHealth(), 193); //123+7×10, no effective Bodybuilding.
        EXPECT_EQ(hero.GetMaxMana(), 71); //31+4×10, no effective Meditation.
        Item magister(static_cast<ItemId>(797));
        magister.SetIdentified();
        ASSERT_TRUE(hero.inventory.equip(ITEM_SLOT_RING1, magister));
        EXPECT_EQ(hero.getActualSkillValue(SKILL_FIRE), CombinedSkillValue(5, MASTERY_GRANDMASTER));
        EXPECT_EQ(hero.getActualSkillValue(SKILL_MEDITATION), CombinedSkillValue(10, MASTERY_MASTER));
        hero.inventory.clear();
        for (size_t i = 0; i < skills.size(); ++i) {
            EXPECT_EQ(hero.getSkillValue(skills[i]), learned[i]);
            EXPECT_EQ(hero.getActualSkillValue(skills[i]), CombinedSkillValue::none());
        }
    });
}

GAME_TEST(MM8RegisteredClassRules, ZeroEffectiveFireRefusesBookAndQuickInputUntilTheNativeRingOverridesIt) {
    game.goToMainMenu();
    auto replacement = registeredClassProvider(true, true);
    auto previous = std::move(engine->_mm8SessionResources);
    engine->_mm8SessionResources = std::move(replacement);
    ScopeGuard restore([&] { game.goToMainMenu(); engine->_mm8SessionResources = std::move(previous); });
    createRegisteredClassKnight(game);
    auto &hero = pParty->pCharacters[0];
    normalizeClassMathFixture(&hero);
    hero.mm8ClassForm = mm8::ClassFormRef{registeredId, registeredVersion};
    ScopeGuard clearForm([&] { hero.mm8ClassForm.reset(); });
    // Declared registered-rule counterexample, not native Knight class or campaign acceptance.
    hero.setSpellKnown(SPELL_FIRE_TORCH_LIGHT);
    hero.mana = 71;
    ASSERT_EQ(hero.GetMaxMana(), 71);
    hero.timeToRecovery = 0_ticks;
    ASSERT_FALSE(engine->config->debug.AllMagic.value());
    ASSERT_EQ(hero.getSkillValue(SKILL_FIRE), CombinedSkillValue(63, MASTERY_GRANDMASTER));
    ASSERT_EQ(hero.maxSkillMastery(SKILL_FIRE), MASTERY_GRANDMASTER);
    ASSERT_EQ(hero.getActualSkillValue(SKILL_FIRE), CombinedSkillValue::none());
    ASSERT_EQ(hero.uQuickSpell, SPELL_NONE);
    ASSERT_FALSE(pParty->pPartyBuffs[PARTY_BUFF_TORCHLIGHT].Active());
    auto status = tapes.statusBar();
    auto titles = tapes.titleLines();
    test.startTaping();

    game.pressGuiButton("Game_CastSpell");
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_SPELL_BOOK);
    game.pressGuiButton("SpellBook_School0");
    game.tick();
    const auto torch = std::ranges::find(pGUIWindow_CurrentMenu->vButtons, "SpellBook_Spell0", &GUIButton::id);
    ASSERT_NE(torch, pGUIWindow_CurrentMenu->vButtons.end());
    const auto torchPosition = (*torch)->rect.center();
    game.pressButton(BUTTON_RIGHT, torchPosition);
    game.tick();
    EXPECT_TRUE(std::ranges::any_of(titles.back(), [](const DrawnLine &line) { return line.text == "N/A"; }));
    EXPECT_EQ(hero.mana, 71);
    EXPECT_EQ(hero.getActualSkillValue(SKILL_FIRE), CombinedSkillValue::none());
    game.releaseButton(BUTTON_RIGHT, torchPosition);
    game.tick();
    game.pressGuiButton("SpellBook_Spell0");
    game.tick();
    ASSERT_EQ(spellbookSelectedSpell, SPELL_FIRE_TORCH_LIGHT);
    game.pressGuiButton("SpellBook_Spell0"); // Ordinary double-click admission, with retained learned Fire.
    game.tick(2);
    EXPECT_CONTAINS(status, "Spell failed");
    EXPECT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
    EXPECT_FALSE(CastSpellInfoHelpers::hasPendingSpellCastForSave());
    EXPECT_EQ(hero.mana, 71);
    EXPECT_EQ(hero.timeToRecovery, 0_ticks);
    EXPECT_FALSE(pParty->pPartyBuffs[PARTY_BUFF_TORCHLIGHT].Active());

    game.pressGuiButton("Game_CastSpell");
    game.tick();
    game.pressGuiButton("SpellBook_School0");
    game.tick();
    game.pressGuiButton("SpellBook_Spell0"); // First click selects only, since no quick spell is installed yet.
    game.tick();
    ASSERT_EQ(spellbookSelectedSpell, SPELL_FIRE_TORCH_LIGHT);
    game.pressGuiButton("SpellBook_SetQuickSpell");
    game.tick();
    ASSERT_EQ(hero.uQuickSpell, SPELL_FIRE_TORCH_LIGHT);
    game.pressGuiButton("SpellBook_Exit");
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    game.pressAndReleaseKey(PlatformKey::KEY_S); // The configured quick key must fall back without spending spell mana.
    game.tick(2);
    EXPECT_EQ(hero.mana, 71);
    EXPECT_FALSE(pParty->pPartyBuffs[PARTY_BUFF_TORCHLIGHT].Active());
    EXPECT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
    EXPECT_FALSE(CastSpellInfoHelpers::hasPendingSpellCastForSave());
    EXPECT_TRUE(hero.knowsSpell(SPELL_FIRE_TORCH_LIGHT));
    EXPECT_EQ(hero.uQuickSpell, SPELL_FIRE_TORCH_LIGHT);
    EXPECT_EQ(hero.getSkillValue(SKILL_FIRE), CombinedSkillValue(63, MASTERY_GRANDMASTER));
    EXPECT_EQ(hero.getActualSkillValue(SKILL_FIRE), CombinedSkillValue::none());

    // A normal Attack fallback may incur recovery. Wait for it instead of resetting it for the positive control.
    for (int tick = 0; tick < 600 && hero.timeToRecovery > 0_ticks; ++tick)
        game.tick();
    ASSERT_EQ(hero.timeToRecovery, 0_ticks);
    Item magister(static_cast<ItemId>(797)); // Native ring's effective Fire5 GM override.
    magister.SetIdentified();
    ASSERT_TRUE(hero.inventory.equip(ITEM_SLOT_RING1, magister));
    ASSERT_EQ(hero.getActualSkillValue(SKILL_FIRE), CombinedSkillValue(5, MASTERY_GRANDMASTER));
    game.pressAndReleaseKey(PlatformKey::KEY_S);
    game.tick(2);
    EXPECT_EQ(hero.mana, 70); // MM8 Torchlight's native cost is1 at each mastery.
    EXPECT_TRUE(pParty->pPartyBuffs[PARTY_BUFF_TORCHLIGHT].Active());
    EXPECT_EQ(pParty->pPartyBuffs[PARTY_BUFF_TORCHLIGHT].power, 4);
    EXPECT_GT(hero.timeToRecovery, 0_ticks);
    EXPECT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
    EXPECT_FALSE(CastSpellInfoHelpers::hasPendingSpellCastForSave());
    EXPECT_TRUE(hero.knowsSpell(SPELL_FIRE_TORCH_LIGHT));
    EXPECT_EQ(hero.uQuickSpell, SPELL_FIRE_TORCH_LIGHT);
    EXPECT_EQ(hero.getSkillValue(SKILL_FIRE), CombinedSkillValue(63, MASTERY_GRANDMASTER));
    EXPECT_EQ(hero.mm8ClassForm, (mm8::ClassFormRef{registeredId, registeredVersion}));
}

GAME_TEST(MM8RegisteredClassRules, EquipmentAndPrimaryAttacksSeparateClassRulesFromFaceAndWireShadow) {
    game.goToMainMenu();
    auto replacement = registeredClassProvider();
    auto previous = std::move(engine->_mm8SessionResources);
    engine->_mm8SessionResources = std::move(replacement);
    ScopeGuard restore([&] { game.goToMainMenu(); engine->_mm8SessionResources = std::move(previous); });
    createRegisteredClassKnight(game);
    game.runGameRoutine([&] {
        auto &hero = pParty->pCharacters[0];
        const int originalFace = hero.uCurrentFace;
        ScopeGuard restoreCharacter([&] { hero.mm8ClassForm.reset(); hero.classType = CLASS_MM8_KNIGHT; hero.uCurrentFace = originalFace; });
        for (int cls = 0; cls < mm8::kClassCount; ++cls) {
            hero.classType = *mm8::engineClass(cls);
            EXPECT_EQ(mm8::attacksAsDragon(hero), cls >= 14);
            for (int face = 0; face < 30; ++face) {
                hero.uCurrentFace = face;
                for (int id : mm8::kClassRestrictedArtifacts) {
                    const auto item = static_cast<ItemId>(id);
                    const ItemData &definition = pItemTable->items[item];
                    const bool trollPlate = engine->config->gameplay.FixMM8TrollPlateArmor.value() &&
                        mm8::isPlateArmorOnTrollBody(face, definition.type, definition.skill);
                    EXPECT_EQ(hero.CanEquip_RaceAndAlignmentCheck(item), !trollPlate && mm8::canWear(face, hero.classType, definition.type, id));
                }
            }
        }
        hero.classType = CLASS_MM8_KNIGHT;
        hero.uCurrentFace = 0;
        EXPECT_TRUE(hero.CanEquip_RaceAndAlignmentCheck(static_cast<ItemId>(515)));
        EXPECT_FALSE(hero.CanEquip_RaceAndAlignmentCheck(static_cast<ItemId>(504)));
        hero.mm8ClassForm = mm8::ClassFormRef{registeredId, registeredVersion};
        EXPECT_FALSE(hero.CanEquip_RaceAndAlignmentCheck(static_cast<ItemId>(515)));
        EXPECT_TRUE(hero.CanEquip_RaceAndAlignmentCheck(static_cast<ItemId>(504)));
        EXPECT_TRUE(mm8::attacksAsDragon(hero)); // Human face and Knight storage shadow, explicit Dragon attack.
        hero.uCurrentFace = 24;
        EXPECT_FALSE(hero.CanEquip_RaceAndAlignmentCheck(static_cast<ItemId>(1))); // Face still forbids swords.
        hero.classType = CLASS_MM8_DRAGON;
        hero.mm8ClassForm = mm8::ClassFormRef{"test.forms:grounded-dragon", registeredVersion};
        EXPECT_FALSE(mm8::attacksAsDragon(hero)); // Dragon face/shadow does not override an equipped-weapon policy.
        EXPECT_FALSE(hero.CanEquip_RaceAndAlignmentCheck(static_cast<ItemId>(1)));
        hero.uCurrentFace = 0;
        EXPECT_TRUE(hero.CanEquip_RaceAndAlignmentCheck(static_cast<ItemId>(1)));
    });
}

GAME_TEST(MM8RegisteredClassRules, TrainingHallChargesTheRegisteredFactorRatherThanTheWireShadowTier) {
    game.goToMainMenu();
    auto replacement = registeredClassProvider();
    auto previous = std::move(engine->_mm8SessionResources);
    engine->_mm8SessionResources = std::move(replacement);
    ScopeGuard restore([&] { game.goToMainMenu(); engine->_mm8SessionResources = std::move(previous); });
    createRegisteredClassKnight(game);
    auto &hero = pParty->pCharacters[0];
    hero.mm8ClassForm = mm8::ClassFormRef{registeredId, registeredVersion};
    hero.setSkillValue(SKILL_MERCHANT, CombinedSkillValue());
    hero.experience = 1000;
    pParty->SetGold(10000, true);
    game.teleportTo(pMapTable->GetMapInfo("out01.odm"), Vec3f(12872, 4680, 736), 90);
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    game.pressGuiButton("HouseDialogue_Option0");
    game.tick();
    EXPECT_EQ(hero.uLevel, 2);
    EXPECT_EQ(pParty->uNumGold, 9930); // Native Knight shadow factor1 would charge10. Registered factor7 charges70.
    EXPECT_EQ(hero.mm8ClassForm, (mm8::ClassFormRef{registeredId, registeredVersion}));
}

static std::array<unsigned int, 6> registeredTeacherEvents(const NPCData &npc) {
    return {npc.dialogue_1_evt_id, npc.dialogue_2_evt_id, npc.dialogue_3_evt_id,
        npc.dialogue_4_evt_id, npc.dialogue_5_evt_id, npc.dialogue_6_evt_id};
}

static void pressRegisteredTeacherTopic(EngineController &game, DialogueId topic) {
    ASSERT_NE(pDialogueWindow, nullptr);
    std::string id;
    for (const GUIButton *button : pDialogueWindow->vButtons)
        if ((button->msg == UIMSG_SelectNPCDialogueOption || button->msg == UIMSG_SelectHouseNPCDialogueOption) &&
            button->msg_param == std::to_underlying(topic))
            id = button->id;
    ASSERT_FALSE(id.empty()) << "Missing topic " << std::to_underlying(topic);
    game.pressGuiButton(id);
    game.tick();
}

static void openRegisteredFireTeacher(EngineController &game) {
    int npcId = -1;
    for (size_t i = 1; i < pNPCStats->pNPCData.size(); ++i)
        if (std::ranges::contains(registeredTeacherEvents(pNPCStats->pNPCData[i]), 336)) {
            npcId = i;
            break;
        }
    ASSERT_GE(npcId, 0);
    // Surface fixture: actual teacher definition/topic, attached to an existing friendly actor for bounded input.
    auto actor = std::ranges::find_if(pActors, [](const Actor &candidate) {
        return candidate.monsterInfo.hostilityType == HOSTILITY_FRIENDLY && candidate.aiState == Standing;
    });
    ASSERT_NE(actor, pActors.end());
    actor->npcId = npcId;
    game.teleportTo(engine->_currentLoadedMapId, actor->pos - Vec3f(180, 0, 0), 0);
    game.pointMouseAtActor(actor->id);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    ASSERT_EQ(current_screen_type, SCREEN_NPC_DIALOGUE);
    ASSERT_EQ(speakingNpcId, npcId);
    const auto fields = registeredTeacherEvents(pNPCStats->pNPCData[npcId]);
    const auto found = std::ranges::find(fields, 336);
    ASSERT_NE(found, fields.end());
    pressRegisteredTeacherTopic(game, static_cast<DialogueId>(std::to_underlying(DIALOGUE_SCRIPTED_LINE_1) + (found - fields.begin())));
    ASSERT_EQ(static_cast<GUIWindow_Dialogue *>(pDialogueWindow.get())->displayedDialogueType(), DIALOGUE_MASTERY_TEACHER_OFFER);
}

static void replaceRegisteredProviderAtSameAddress() {
    // Keep a complete independent provider alive while reconstructing the selected bundle at its old address.
    // This isolates the generation fence from the older raw-pointer comparison in a queued teacher offer.
    auto copied = registeredClassProvider();
    const auto &view = copied->view();
    const Blob games = dfs->read("data/games.lod");
    MM8SessionResourceInputs inputs{games, view.portraits, *pItemTable, *pMapTable, *pPortraitFrameTable, *pNPCStats,
        *pOverlayTable, *pMonsterStats, *pMonsterList, *pObjectTable, *pSpriteFrameTable, *pSpellStats, *pHostilityTable};
    inputs.additionalNpcDomains = view.additionalNpcDomains;
    inputs.forkContext = view.forkContext;
    inputs.customRecruits = view.customRecruits;
    inputs.classForms = view.classForms;
    auto *address = engine->_mm8SessionResources.release();
    std::destroy_at(address);
    try {
        engine->_mm8SessionResources.reset(std::construct_at(address, GameTitle::MM8, inputs));
    } catch (...) {
        ::operator delete(address);
        throw;
    }
    EXPECT_EQ(engine->_mm8SessionResources.get(), address);
}

GAME_TEST(MM8RegisteredClassRules, TeacherUsesRegisteredCapsAndRefusesAChangedIdentityOrResourceGeneration) {
    game.goToMainMenu();
    auto replacement = registeredClassProvider();
    auto previous = std::move(engine->_mm8SessionResources);
    engine->_mm8SessionResources = std::move(replacement);
    ScopeGuard restore([&] { game.goToMainMenu(); engine->_mm8SessionResources = std::move(previous); });
    createRegisteredClassKnight(game);
    for (int scenario = 0; scenario < 3; ++scenario) {
        SCOPED_TRACE(scenario);
        auto &hero = pParty->pCharacters[0];
        hero.mm8ClassForm = mm8::ClassFormRef{registeredId, registeredVersion};
        hero.setSkillValue(SKILL_FIRE, CombinedSkillValue::novice(4));
        pParty->SetGold(10000, true);
        openRegisteredFireTeacher(game);
        if (scenario == 1) {
            hero.mm8ClassForm.reset(); // Same roster, class byte, learned skill and gold, but different rules identity.
        } else if (scenario == 2) {
            const auto oldGeneration = engine->_mm8SessionResources->generation();
            replaceRegisteredProviderAtSameAddress();
            EXPECT_GT(engine->_mm8SessionResources->generation(), oldGeneration);
        }
        pressRegisteredTeacherTopic(game, DIALOGUE_MASTERY_TEACHER_LEARN);
        if (scenario == 0) {
            EXPECT_EQ(hero.getSkillValue(SKILL_FIRE), CombinedSkillValue(4, MASTERY_EXPERT));
            EXPECT_EQ(pParty->uNumGold, 10000 - mm8::masteryTrainingRules().fees[12][0]);
        } else {
            EXPECT_EQ(hero.getSkillValue(SKILL_FIRE), CombinedSkillValue::novice(4));
            EXPECT_EQ(pParty->uNumGold, 10000);
        }
        game.goToGame();
    }
}

static mm8::ClassFormIdentity registeredBaseIdentity() {
    return {4, mm8::ClassFormRef{registeredId, registeredVersion}};
}

static mm8::ClassFormIdentity registeredPromotedIdentity() {
    return {5, mm8::ClassFormRef{"test.forms:explicit-promotion", registeredVersion}};
}

GAME_TEST(MM8RegisteredClassRules, ExactPromotionPreparationRefusesNonedgesAndNativeShadowInference) {
    game.goToMainMenu();
    auto provider = registeredClassProvider();
    const auto &catalog = *provider->view().classForms;
    const auto source = registeredBaseIdentity();
    const auto target = registeredPromotedIdentity();
    const auto plan = mm8::prepareClassFormPromotion(catalog, source, target);
    EXPECT_EQ(plan.source, source);
    EXPECT_EQ(plan.target, target);
    EXPECT_EQ(plan.vitals, mm8::ClassPromotionVitalsPolicy::CLASS_PROMOTION_VITALS_PRESERVE_CURRENT);
    const mm8::ClassFormIdentity nativeTarget{3, std::nullopt};
    EXPECT_EQ(mm8::prepareClassFormPromotion(catalog, target, nativeTarget).target, nativeTarget);
    EXPECT_THROW(mm8::prepareClassFormPromotion(catalog, source, nativeTarget), Exception); // Indirect only.
    EXPECT_THROW(mm8::prepareClassFormPromotion(catalog, source, {5, std::nullopt}), Exception); // Same shadow is not an edge.
    EXPECT_THROW(mm8::prepareClassFormPromotion(catalog, source, source), Exception);
    auto invalid = target;
    ++invalid.form->version;
    EXPECT_THROW(mm8::prepareClassFormPromotion(catalog, source, invalid), Exception);
    invalid = target;
    invalid.form->id = "test.forms:missing";
    EXPECT_THROW(mm8::prepareClassFormPromotion(catalog, source, invalid), Exception);
    invalid = target;
    invalid.nativeShadow = 4;
    EXPECT_THROW(mm8::prepareClassFormPromotion(catalog, source, invalid), Exception);
    invalid = source;
    ++invalid.form->version;
    EXPECT_THROW(mm8::prepareClassFormPromotion(catalog, invalid, target), Exception);
    invalid = source;
    invalid.form->id = "test.forms:missing-source";
    EXPECT_THROW(mm8::prepareClassFormPromotion(catalog, invalid, target), Exception);
    EXPECT_THROW(mm8::prepareNativeClassAssignment(catalog, source, {5, std::nullopt}), Exception);
    EXPECT_THROW(mm8::prepareNativeClassAssignment(catalog, {4, std::nullopt}, target), Exception);
    for (int nativeSource = 0; nativeSource < 16; ++nativeSource)
        for (int nativeDestination = 0; nativeDestination < 16; ++nativeDestination) {
            const auto assignment = mm8::prepareNativeClassAssignment(catalog, {nativeSource, std::nullopt}, {nativeDestination, std::nullopt});
            EXPECT_EQ(assignment.source, (mm8::ClassFormIdentity{nativeSource, std::nullopt}));
            EXPECT_EQ(assignment.target, (mm8::ClassFormIdentity{nativeDestination, std::nullopt}));
        }
    EXPECT_THROW(mm8::prepareNativeClassAssignment(catalog, {-1, std::nullopt}, {4, std::nullopt}), Exception);
    EXPECT_THROW(mm8::prepareNativeClassAssignment(catalog, {4, std::nullopt}, {16, std::nullopt}), Exception);
}

GAME_TEST(MM8RegisteredClassRules, PromotionPublishesOnlyIdentityAndPreservesLiveLearnedStateAndVitals) {
    game.goToMainMenu();
    auto replacement = registeredClassProvider();
    auto previous = std::move(engine->_mm8SessionResources);
    engine->_mm8SessionResources = std::move(replacement);
    ScopeGuard restore([&] { game.goToMainMenu(); engine->_mm8SessionResources = std::move(previous); });
    createRegisteredClassKnight(game);
    game.runGameRoutine([&] {
        auto &hero = pParty->pCharacters[0];
        normalizeClassMathFixture(&hero);
        hero.mm8ClassForm = registeredBaseIdentity().form;
        ScopeGuard restoreIdentity([&] { hero.classType = CLASS_MM8_KNIGHT; hero.mm8ClassForm.reset(); });
        hero.health = 1234;
        hero.mana = 567;
        hero.uSkillPoints = 19;
        Item retainedArtifact(static_cast<ItemId>(504));
        retainedArtifact.SetIdentified();
        ASSERT_TRUE(hero.inventory.equip(ITEM_SLOT_MAIN_HAND, retainedArtifact));
        hero.setSpellKnown(SPELL_FIRE_FIRE_BOLT, true);
        const std::string instance = pParty->pCharacters.mm8BindingForRoster(0).instanceId;
        const std::array requests = {mm8::CharacterClassTransitionRequest{instance, registeredBaseIdentity(), registeredPromotedIdentity()}};
        auto queued = mm8::prepareCharacterClassPromotions(requests);
        auto promotion = std::move(queued);
        // NOLINTNEXTLINE(bugprone-use-after-move)
        EXPECT_FALSE(queued.commit());
        EXPECT_TRUE(promotion.stillCurrent());
        // Edits while a confirmation is queued must survive, rather than being overwritten by a staged body copy.
        hero.health = 1233;
        hero.mana = 566;
        hero.experience += 71;
        hero.uBirthYear -= 2;
        const Character before = hero;
        const auto time = pParty->GetPlayingTime();
        const auto gold = pParty->uNumGold;
        EXPECT_TRUE(promotion.commit());
        EXPECT_FALSE(promotion.commit());
        EXPECT_FALSE(promotion.stillCurrent());
        EXPECT_EQ(mm8::characterClassIdentity(hero), registeredPromotedIdentity());
        EXPECT_EQ(hero.health, before.health);
        EXPECT_EQ(hero.mana, before.mana);
        EXPECT_GT(hero.health, hero.GetMaxHealth());
        EXPECT_GT(hero.mana, hero.GetMaxMana());
        EXPECT_EQ(hero.getSkillValue(SKILL_FIRE), CombinedSkillValue(63, MASTERY_GRANDMASTER));
        EXPECT_EQ(hero.getActualSkillValue(SKILL_FIRE), CombinedSkillValue());
        EXPECT_EQ(hero.maxSkillMastery(SKILL_FIRE), MASTERY_NONE);
        EXPECT_EQ(hero.bHaveSpell, before.bHaveSpell);
        EXPECT_EQ(hero.mm8KnownSpells, before.mm8KnownSpells);
        EXPECT_EQ(hero.pActiveSkills, before.pActiveSkills);
        EXPECT_EQ(hero.mm8ActiveSkills, before.mm8ActiveSkills);
        EXPECT_EQ(hero.inventory.size(), before.inventory.size());
        ASSERT_TRUE(hero.inventory.entry(ITEM_SLOT_MAIN_HAND));
        EXPECT_EQ(hero.inventory.entry(ITEM_SLOT_MAIN_HAND)->itemId, static_cast<ItemId>(504));
        EXPECT_TRUE(hero.inventory.entry(ITEM_SLOT_MAIN_HAND)->IsIdentified());
        EXPECT_FALSE(mm8::classFormAllowsArtifact(mm8::characterClassForm(hero), 504));
        EXPECT_EQ(hero._stats, before._stats);
        EXPECT_EQ(hero._statBonuses, before._statBonuses);
        EXPECT_EQ(hero.uBirthYear, before.uBirthYear);
        EXPECT_EQ(hero.uCurrentFace, before.uCurrentFace);
        EXPECT_EQ(hero.uVoiceID, before.uVoiceID);
        EXPECT_EQ(hero.uSkillPoints, before.uSkillPoints);
        EXPECT_EQ(hero.uLevel, before.uLevel);
        EXPECT_EQ(hero.experience, before.experience);
        EXPECT_EQ(pParty->GetPlayingTime(), time);
        EXPECT_EQ(pParty->uNumGold, gold);
        const std::array conversion = {mm8::CharacterClassTransitionRequest{instance, registeredPromotedIdentity(), {3, std::nullopt}}};
        auto native = mm8::prepareCharacterClassPromotions(conversion);
        hero.health = 1; // A wounded current value also survives queued promotion, without a refill.
        EXPECT_TRUE(native.commit());
        EXPECT_EQ(mm8::characterClassIdentity(hero), (mm8::ClassFormIdentity{3, std::nullopt}));
        EXPECT_EQ(hero.health, 1);
        EXPECT_EQ(hero.mana, before.mana);
        const std::array assignment = {mm8::CharacterClassTransitionRequest{instance, {3, std::nullopt}, {14, std::nullopt}}};
        auto nativeAssignment = mm8::prepareNativeCharacterClassAssignments(assignment);
        EXPECT_TRUE(nativeAssignment.commit()); // Native cross-family assignment is not constrained to a promotion graph.
        EXPECT_EQ(mm8::characterClassIdentity(hero), (mm8::ClassFormIdentity{14, std::nullopt}));
        const std::array downgrade = {mm8::CharacterClassTransitionRequest{instance, {14, std::nullopt}, {0, std::nullopt}}};
        auto nativeDowngrade = mm8::prepareNativeCharacterClassAssignments(downgrade);
        EXPECT_TRUE(nativeDowngrade.commit());
        EXPECT_EQ(mm8::characterClassIdentity(hero), (mm8::ClassFormIdentity{0, std::nullopt}));
        EXPECT_EQ(hero.health, 1);
        EXPECT_EQ(hero.mana, before.mana);
    });
}

GAME_TEST(MM8RegisteredClassRules, PromotionBatchRefusesBeforeTheFirstIdentityWriteIfTheLastTargetIsInvalidOrStale) {
    game.goToMainMenu();
    auto replacement = registeredClassProvider();
    auto previous = std::move(engine->_mm8SessionResources);
    engine->_mm8SessionResources = std::move(replacement);
    ScopeGuard restore([&] { game.goToMainMenu(); engine->_mm8SessionResources = std::move(previous); });
    createRegisteredClassKnight(game);
    game.runGameRoutine([&] {
        const auto original = pParty->pCharacters;
        ScopeGuard restoreBank([&] { pParty->pCharacters = original; pParty->setActiveCharacterIndex(0); });
        const std::array<size_t, 5> members = {0, 1, 2, 3, 49};
        std::vector<mm8::CharacterClassTransitionRequest> requests;
        for (size_t roster : members) {
            auto &character = pParty->pCharacters.rosterAt(roster);
            character.classType = CLASS_MM8_KNIGHT;
            character.mm8ClassForm = registeredBaseIdentity().form;
            requests.push_back({pParty->pCharacters.mm8BindingForRoster(roster).instanceId, registeredBaseIdentity(), registeredPromotedIdentity()});
        }
        pParty->pCharacters.setActiveRosterIds(members);
        auto invalid = requests;
        invalid.back().exactTarget = {3, std::nullopt}; // Only reachable indirectly from the base form.
        EXPECT_THROW(mm8::prepareCharacterClassPromotions(invalid), Exception);
        auto duplicate = requests;
        duplicate.back() = duplicate.front();
        EXPECT_THROW(mm8::prepareCharacterClassPromotions(duplicate), Exception);
        auto wrongSource = requests;
        ++wrongSource.back().expectedSource.form->version;
        EXPECT_THROW(mm8::prepareCharacterClassPromotions(wrongSource), Exception);
        for (size_t roster : members)
            EXPECT_EQ(mm8::characterClassIdentity(pParty->pCharacters.rosterAt(roster)), registeredBaseIdentity());
        auto transaction = mm8::prepareCharacterClassPromotions(requests);
        pParty->pCharacters.rosterAt(49).mm8ClassForm.reset();
        EXPECT_FALSE(transaction.commit());
        for (size_t slot = 0; slot < 4; ++slot)
            EXPECT_EQ(mm8::characterClassIdentity(pParty->pCharacters[slot]), registeredBaseIdentity());
        EXPECT_EQ(mm8::characterClassIdentity(pParty->pCharacters.rosterAt(49)), (mm8::ClassFormIdentity{4, std::nullopt}));
        pParty->pCharacters.rosterAt(49).mm8ClassForm = registeredBaseIdentity().form;
        EXPECT_FALSE(transaction.commit()); // A refused queued publication is consumed too.
        auto inactive = mm8::prepareCharacterClassPromotions(std::span(requests).last(1));
        pParty->pCharacters.setActiveRosterIds(std::array<size_t, 1>{0});
        EXPECT_FALSE(inactive.commit()); // Changed occupancy/order invalidates the earlier selection.
        auto inactiveAgain = mm8::prepareCharacterClassPromotions(std::span(requests).last(1));
        EXPECT_TRUE(inactiveAgain.commit()); // Explicit retained instances also work while inactive.
        EXPECT_EQ(mm8::characterClassIdentity(pParty->pCharacters.rosterAt(49)), registeredPromotedIdentity());
    });
}

GAME_TEST(MM8RegisteredClassRules, PromotionQueueRefusesResourceSessionBindingAndOccupiedOrderReplacements) {
    game.goToMainMenu();
    auto replacement = registeredClassProvider();
    auto previous = std::move(engine->_mm8SessionResources);
    engine->_mm8SessionResources = std::move(replacement);
    ScopeGuard restore([&] { game.goToMainMenu(); engine->_mm8SessionResources = std::move(previous); });
    createRegisteredClassKnight(game);
    game.runGameRoutine([&] {
        const auto original = pParty->pCharacters;
        ScopeGuard restoreBank([&] { pParty->pCharacters = original; pParty->setActiveCharacterIndex(0); });
        for (int stale = 0; stale < 6; ++stale) {
            pParty->pCharacters = original;
            pParty->setActiveCharacterIndex(0);
            auto &hero = pParty->pCharacters[0];
            hero.mm8ClassForm = registeredBaseIdentity().form;
            if (stale == 3) {
                const std::array bodies = {hero};
                const std::array bindings = {MM8ForkCharacterBinding{"test.forms:queued-extra", "test.forms:queued-body", 1, 50}};
                const std::array<uint8_t, 1> paid = {0};
                pParty->pCharacters = pParty->pCharacters.withMM8AdditionalCharacters(bodies, bindings, paid);
            }
            const std::array request = {mm8::CharacterClassTransitionRequest{
                pParty->pCharacters.mm8BindingForRoster(0).instanceId, registeredBaseIdentity(), registeredPromotedIdentity()}};
            auto queued = mm8::prepareCharacterClassPromotions(request);
            if (stale == 0) {
                replaceRegisteredProviderAtSameAddress();
            } else if (stale == 1) {
                clearMM8SessionBacking();
            } else if (stale == 2) {
                pParty->pCharacters.setActiveRosterIds(std::array<size_t, 1>{1});
            } else if (stale == 3) {
                // Same body count, selected identity, occupancy and class values. Only a retained binding changes.
                const std::array bodies = {pParty->pCharacters.rosterAt(50)};
                const std::array bindings = {MM8ForkCharacterBinding{"test.forms:queued-extra", "test.forms:queued-body", 2, 50}};
                const std::array<uint8_t, 1> paid = {0};
                pParty->pCharacters = pParty->pCharacters.nativeMM8View().withMM8AdditionalCharacters(bodies, bindings, paid);
            } else if (stale == 4) {
                const std::array bodies = {pParty->pCharacters.rosterAt(0)};
                const std::array bindings = {MM8ForkCharacterBinding{"test.forms:queued-extra", "test.forms:queued-body", 1, 50}};
                const std::array<uint8_t, 1> paid = {0};
                pParty->pCharacters = pParty->pCharacters.withMM8AdditionalCharacters(bodies, bindings, paid);
            } else {
                pParty->setActiveCharacterIndex(-1);
            }
            EXPECT_FALSE(queued.stillCurrent());
            EXPECT_FALSE(queued.commit());
            EXPECT_EQ(mm8::characterClassIdentity(pParty->pCharacters.rosterAt(0)), registeredBaseIdentity());
        }
    });
}

GAME_TEST(MM8RegisteredClassRules, ExplicitNativeCreationResetClearsTheStagedFormAndRetainsNativeChoiceSemantics) {
    game.goToMainMenu();
    auto replacement = registeredClassProvider();
    auto previous = std::move(engine->_mm8SessionResources);
    engine->_mm8SessionResources = std::move(replacement);
    ScopeGuard restore([&] { game.goToMainMenu(); engine->_mm8SessionResources = std::move(previous); });
    createRegisteredClassKnight(game);
    game.runGameRoutine([&] {
        auto &hero = pParty->pCharacters[0];
        const Character original = hero;
        ScopeGuard restoreCharacter([&] { hero = original; });
        const auto time = pParty->GetPlayingTime();
        const auto gold = pParty->uNumGold;
        for (bool registeredSource : {false, true}) {
            for (int native = 0; native <= 12; native += 2) {
                SCOPED_TRACE(fmt::format("sourceRegistered={} targetNative={}", registeredSource, native));
                hero = original;
                if (registeredSource)
                    hero.mm8ClassForm = registeredBaseIdentity().form;
                hero.uLevel = 7;
                hero.experience = 4567;
                hero.uSkillPoints = 23;
                hero.uBirthYear = 1101;
                hero.health = 1;
                hero.mana = 2;
                hero._stats.fill(37);
                hero.setSkillValue(SKILL_FIRE, CombinedSkillValue(19, MASTERY_GRANDMASTER));
                hero.setSkillValue(SKILL_DRAGON_ABILITY, CombinedSkillValue(11, MASTERY_MASTER));
                hero.setSpellKnown(SPELL_FIRE_FIRE_BOLT, true);
                const Character before = hero;
                const Class target = *mm8::engineClass(native);
                EXPECT_NO_THROW(hero.ChangeClass(target));
                EXPECT_EQ(hero.classType, target);
                EXPECT_FALSE(hero.mm8ClassForm);
                EXPECT_EQ(hero.uBirthYear, 1152);
                const auto &rules = mm8::classRules();
                for (Attribute stat : allStatAttributes())
                    EXPECT_EQ(hero._stats[stat], rules.startingStats[native][std::to_underlying(stat)].base);
                for (int source = 0; source < mm8::kSkillCount; ++source) {
                    const auto expected = rules.startingSkills[native / 2][source] == 2 ? CombinedSkillValue::novice() : CombinedSkillValue::none();
                    EXPECT_EQ(hero.getSkillValue(*mm8::engineSkill(source)), expected);
                }
                EXPECT_EQ(hero.health, hero.GetMaxHealth());
                EXPECT_EQ(hero.mana, hero.GetMaxMana());
                EXPECT_EQ(hero.uLevel, before.uLevel);
                EXPECT_EQ(hero.experience, before.experience);
                EXPECT_EQ(hero.uSkillPoints, before.uSkillPoints);
                EXPECT_EQ(hero.uCurrentFace, before.uCurrentFace);
                EXPECT_EQ(hero.uVoiceID, before.uVoiceID);
                EXPECT_EQ(hero.bHaveSpell, before.bHaveSpell);
                EXPECT_EQ(hero.mm8KnownSpells, before.mm8KnownSpells);
                EXPECT_EQ(hero.inventory.size(), before.inventory.size());
                EXPECT_EQ(hero._statBonuses, before._statBonuses);
                EXPECT_EQ(pParty->GetPlayingTime(), time);
                EXPECT_EQ(pParty->uNumGold, gold);
            }
        }
    });
}

static void expectCreationResetUnchanged(const Character &actual, const Character &before) {
    EXPECT_EQ(actual.classType, before.classType);
    EXPECT_EQ(actual.mm8ClassForm, before.mm8ClassForm);
    EXPECT_EQ(actual.uBirthYear, before.uBirthYear);
    EXPECT_EQ(actual._stats, before._stats);
    EXPECT_EQ(actual._statBonuses, before._statBonuses);
    EXPECT_EQ(actual.pActiveSkills, before.pActiveSkills);
    EXPECT_EQ(actual.mm8ActiveSkills, before.mm8ActiveSkills);
    EXPECT_EQ(actual.health, before.health);
    EXPECT_EQ(actual.mana, before.mana);
    EXPECT_EQ(actual.uLevel, before.uLevel);
    EXPECT_EQ(actual.experience, before.experience);
    EXPECT_EQ(actual.uSkillPoints, before.uSkillPoints);
    EXPECT_EQ(actual.name, before.name);
    EXPECT_EQ(actual.mm8Biography, before.mm8Biography);
    EXPECT_EQ(actual.mm8RosterReceiptBit, before.mm8RosterReceiptBit);
    EXPECT_EQ(actual.uCurrentFace, before.uCurrentFace);
    EXPECT_EQ(actual.uVoiceID, before.uVoiceID);
    EXPECT_EQ(actual.uSex, before.uSex);
    EXPECT_EQ(actual.bHaveSpell, before.bHaveSpell);
    EXPECT_EQ(actual.mm8KnownSpells, before.mm8KnownSpells);
    EXPECT_EQ(actual.inventory.size(), before.inventory.size());
    EXPECT_EQ(actual.timeToRecovery, before.timeToRecovery);
    for (int condition = std::to_underlying(CONDITION_FIRST); condition <= std::to_underlying(CONDITION_LAST); ++condition)
        EXPECT_EQ(actual.conditions.get(static_cast<Condition>(condition)), before.conditions.get(static_cast<Condition>(condition)));
    for (auto entry : before.inventory.entries()) {
        const auto retained = actual.inventory.entry(entry.index());
        ASSERT_TRUE(retained);
        EXPECT_EQ(retained->itemId, entry->itemId);
        EXPECT_EQ(retained.zone(), entry.zone());
        EXPECT_EQ(retained.slot(), entry.slot());
        EXPECT_EQ(retained.geometry(), entry.geometry());
    }
}

GAME_TEST(MM8RegisteredClassRules, InvalidNativeCreationResetOrMissingProviderLeavesTheRegisteredSourceUntouched) {
    game.goToMainMenu();
    auto replacement = registeredClassProvider();
    auto withoutCatalog = registeredClassProvider(false);
    auto previous = std::move(engine->_mm8SessionResources);
    engine->_mm8SessionResources = std::move(replacement);
    ScopeGuard restore([&] { game.goToMainMenu(); engine->_mm8SessionResources = std::move(previous); });
    createRegisteredClassKnight(game);
    game.runGameRoutine([&] {
        auto &hero = pParty->pCharacters[0];
        const Character original = hero;
        ScopeGuard restoreCharacter([&] { hero = original; });
        hero.mm8ClassForm = registeredBaseIdentity().form;
        hero.uBirthYear = 1101;
        hero.health = 17;
        hero.mana = 8;
        hero._stats.fill(37);
        hero.setSkillValue(SKILL_FIRE, CombinedSkillValue(19, MASTERY_GRANDMASTER));
        const Character before = hero;
        for (Class target : {CLASS_KNIGHT, CLASS_MM8_LICH, CLASS_MM8_CHAMPION, CLASS_MM8_DRAGON, CLASS_MM8_GREAT_WYRM}) {
            SCOPED_TRACE(std::to_underlying(target));
            EXPECT_THROW(hero.ChangeClass(target), std::runtime_error);
            expectCreationResetUnchanged(hero, before);
        }
        {
            std::swap(engine->_mm8SessionResources, withoutCatalog);
            ScopeGuard restoreProvider([&] { std::swap(engine->_mm8SessionResources, withoutCatalog); });
            EXPECT_THROW(hero.ChangeClass(CLASS_MM8_NECROMANCER), Exception);
            expectCreationResetUnchanged(hero, before);
        }
        {
            auto selected = std::move(engine->_mm8SessionResources);
            ScopeGuard restoreProvider([&] { engine->_mm8SessionResources = std::move(selected); });
            EXPECT_THROW(hero.ChangeClass(CLASS_MM8_NECROMANCER), Exception);
            expectCreationResetUnchanged(hero, before);
        }
    });
}

GAME_TEST(MM8RegisteredClassRules, MerchantPriceHonorsEffectiveRankCapsAndRetainsLearnedSkillUnderGlamour) {
    for (int cap : {0, 5}) {
        SCOPED_TRACE(cap);
        game.goToMainMenu();
        auto replacement = registeredClassProvider(true, false, cap);
        auto previous = std::move(engine->_mm8SessionResources);
        engine->_mm8SessionResources = std::move(replacement);
        ScopeGuard restore([&] { game.goToMainMenu(); engine->_mm8SessionResources = std::move(previous); });
        createRegisteredClassKnight(game);
        auto &hero = pParty->pCharacters[0];
        hero.mm8ClassForm = mm8::ClassFormRef{registeredId, registeredVersion};
        const CombinedSkillValue learned(8, MASTERY_EXPERT);
        hero.setSkillValue(SKILL_MERCHANT, learned);
        currentLocationInfo().reputation = 0;
        ASSERT_TRUE(mm8::applyPersonalBuff(&hero.mm8CharacterBuffs[CHARACTER_BUFF_MM8_GLAMOUR],
            pParty->GetPlayingTime() + Duration::fromDays(20), MASTERY_EXPERT, 6));
        EXPECT_EQ(hero.getActualSkillValue(SKILL_MERCHANT).level(), cap);
        EXPECT_EQ(PriceCalculator::playerMerchant(&hero), cap == 0 ? 0 : 17);
        EXPECT_EQ(hero.getSkillValue(SKILL_MERCHANT), learned);
    }
}

GAME_TEST(MM8RegisteredClassRules, OgreEarReactsAsTheNativeWireShadow) {
    // A registered class form reacts to MM8's Ogre Ear as its native wire shadow, not as its rules or its face. The
    // provider, the forms, the Dragon shadow and the ears are fixtures.
    game.goToMainMenu();
    auto replacement = registeredClassProvider();
    auto previous = std::move(engine->_mm8SessionResources);
    engine->_mm8SessionResources = std::move(replacement);
    ScopeGuard restore([&] { game.goToMainMenu(); engine->_mm8SessionResources = std::move(previous); });
    createRegisteredClassKnight(game);
    Character &hero = pParty->pCharacters[0];
    ScopeGuard restoreCharacter([&] { hero.mm8ClassForm.reset(); hero.classType = CLASS_MM8_KNIGHT; });
    for (int i = 0; i < 2; ++i) {
        Item ear;
        mm8::setItemIdIntoNull(&ear, kOgreEar, std::to_underlying(ITEM_IDENTIFIED));
        ASSERT_TRUE(hero.inventory.tryAdd(ear));
    }
    auto count = tapes.totalItemCount(kOgreEar);
    auto speeches = tapes.speeches();
    test.startTaping();
    game.tick();
    hero.mm8ClassForm = mm8::ClassFormRef{registeredId, registeredVersion};
    ASSERT_TRUE(mm8::attacksAsDragon(hero)); // Dragon attack rules on a Knight shadow.
    eatOgreEarFromThePack(game);
    hero.classType = CLASS_MM8_DRAGON;
    hero.mm8ClassForm = mm8::ClassFormRef{"test.forms:grounded-dragon", registeredVersion};
    ASSERT_FALSE(mm8::attacksAsDragon(hero)); // Weapon rules on a Dragon shadow, with the Knight's human face.
    eatOgreEarFromThePack(game);
    EXPECT_EQ(count, tape(2, 1, 0));
    EXPECT_EQ(speeches.flatten(), tape(SPEECH_SP_DRAINED, SPEECH_SKILL_INCREASE));
}
