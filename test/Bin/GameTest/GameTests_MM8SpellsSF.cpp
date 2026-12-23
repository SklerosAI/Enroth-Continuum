#include <algorithm>
#include <array>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"
#include "MM8FirstMapGreetingTestHelpers.h"

#include "Application/GameConfig.h"
#include "Engine/Components/Random/EngineRandomComponent.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/Processor.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Localization.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Character.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/PartyPlacement.h"
#include "Engine/Random/Random.h"
#include "Engine/Spells/SpellEnums.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIEnums.h"
#include "GUI/GUIMessageQueue.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIGame.h"
#include "Library/Platform/Application/PlatformApplication.h"

#include "Utility/Math/TrigLut.h"
#include "Utility/ScopeGuard.h"
#include "Utility/ScopedRollback.h"

static constexpr MonsterId MM8_MONSTER_OGRE_WARRIOR = static_cast<MonsterId>(32);
static constexpr ItemId MM8_ITEM_LONGSWORD = static_cast<ItemId>(1);
static constexpr ItemId MM8_ITEM_REGNAN_CROSSBOW = static_cast<ItemId>(65); // MM7's blaster rifle number.

static void createHero(EngineController &game, Class clazz) {
    // Creates the MM8 hero of the given race through the creation screen, and enters the first map.
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (int face = 0; face < 28 && pParty->pCharacters[0].classType != clazz; face++) {
        game.pressGuiButton("PartyCreation_FaceNext");
        game.tick();
    }
    ASSERT_EQ(pParty->pCharacters[0].classType, clazz);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_H, PlatformKey::KEY_E, PlatformKey::KEY_R, PlatformKey::KEY_O}) {
        game.pressAndReleaseKey(key);
        game.tick();
    }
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
    ASSERT_EQ(pParty->pCharacters[0].classType, clazz);
}

static void teachAbility(SpellId spell, Skill skill, int level, Mastery mastery) {
    // A racial ability past the first comes from a mastery teacher, which MM8 can't reach yet.
    Character &hero = pParty->pCharacters[0];
    hero.setSkillValue(skill, CombinedSkillValue(level, mastery));
    hero.setSpellKnown(spell, true);
    hero.mana = 100;
}

static void castFromSpellbook(EngineController &game, SpellId spell) {
    // Declared learned-spell fixture for this message-level effect control.
    pParty->pCharacters[0].setSpellKnown(spell);
    engine->_messageQueue->addMessageCurrentFrame(UIMSG_CastSpellFromBook, std::to_underlying(spell), 0);
    game.tick();
}

static void giveSkill(Skill skill, int level, Mastery mastery) {
    Character &hero = pParty->pCharacters[0];
    hero.setSkillValue(skill, CombinedSkillValue(level, mastery));
    hero.mana = 200;
}

static Vec3f openWater() {
    // Finds the middle of a water cell with water all around it, so that the party there has no shore to stand on.
    for (int y = 1; y < 127; y++) {
        for (int x = 1; x < 127; x++) {
            bool open = true;
            for (int dy = -1; dy <= 1; dy++)
                for (int dx = -1; dx <= 1; dx++)
                    open = open && pOutdoor->pTerrain.isWaterByGrid(Pointi(x + dx, y + dy));
            if (open) {
                const Vec2i corner = gridToWorld(Pointi(x, y));
                const Vec3f pos(corner.x + 256, corner.y - 256, 0);
                return Vec3f(pos.x, pos.y, pOutdoor->pTerrain.heightByPos(pos));
            }
        }
    }
    return Vec3f();
}

static int spawnAhead(EngineController &game, MonsterId id, int distance, SpawnFlags flags) {
    const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    return game.spawnMonster(pParty->pos + ahead * distance, id, flags)->id;
}

static void loadMap(EngineController &game, std::string_view fileName) {
    const MapId map = pMapTable->GetMapInfo(fileName);
    game.runGameRoutine([map] {
        engine->_pendingTransition = MapDestination(map, MAP_START_POINT_PARTY);
        engineFlags |= ENGINE_SKIP_NEXT_WORLD_UPDATE;
        uGameState = GAME_STATE_CHANGE_LOCATION;
        onMapLeave();
    });
    game.tick();
    game.skipLoadingScreen();
    ASSERT_EQ(engine->_currentLoadedMapId, map);
}

GAME_TEST(MM8RacialSpells, MistformExpires) {
    // Mistform never expired. MM8 has no spellbook page yet, so the cast is the message the spellbook's second click
    // sends.
    createHero(game, CLASS_MM8_VAMPIRE);
    teachAbility(SPELL_VAMPIRE_MISTFORM, SKILL_VAMPIRE_ABILITY, 1, MASTERY_GRANDMASTER);
    auto mistformTape = charTapes.custom(0, [](const Character &c) { return c.mm8CharacterBuffs[CHARACTER_BUFF_MM8_MISTFORM].Active(); });
    test.startTaping();

    game.tick();
    castFromSpellbook(game, SPELL_VAMPIRE_MISTFORM);
    for (int i = 0; i < 300 && pParty->pCharacters[0].mm8CharacterBuffs[CHARACTER_BUFF_MM8_MISTFORM].Active(); i++) // Mistform at skill 1 lasts ten game minutes.
        game.tick();
    EXPECT_EQ(mistformTape, tape(false, true, false));
}

GAME_TEST(MM8RacialSpells, MistformEndsWithTheGame) {
    // Mistform carried over into the next new game. MM8 has no spellbook page yet, so the cast is the message the
    // spellbook's second click sends.
    createHero(game, CLASS_MM8_VAMPIRE);
    teachAbility(SPELL_VAMPIRE_MISTFORM, SKILL_VAMPIRE_ABILITY, 1, MASTERY_GRANDMASTER);
    castFromSpellbook(game, SPELL_VAMPIRE_MISTFORM);
    auto mistformTape = charTapes.custom(0, [](const Character &c) { return c.mm8CharacterBuffs[CHARACTER_BUFF_MM8_MISTFORM].Active(); });
    auto screenTape = tapes.screen();
    test.startTaping();

    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    game.pressGuiButton("GameMenu_Quit");
    game.tick();
    game.pressGuiButton("GameMenu_Quit");
    game.tick(2); // The game unloads and the main menu opens.
    createHero(game, CLASS_MM8_VAMPIRE);

    EXPECT_CONTAINS(screenTape, SCREEN_PARTY_CREATION);
    EXPECT_EQ(mistformTape, tape(true, false));
}

GAME_TEST(MM8RacialSpells, LevitateKeepsPartyFromDrowning) {
    // A levitating party in deep water drowned. MM8 takes no water damage while anyone in the party levitates. MM8 has
    // no spellbook page yet, so the cast is the message the spellbook's second click sends.
    for (bool levitate : {false, true}) {
        test.prepareForNextTest();
        createHero(game, CLASS_MM8_VAMPIRE);
        teachAbility(SPELL_VAMPIRE_LEVITATE, SKILL_VAMPIRE_ABILITY, 3, MASTERY_GRANDMASTER);
        if (levitate)
            castFromSpellbook(game, SPELL_VAMPIRE_LEVITATE);
        Vec3f water = openWater();
        ASSERT_NE(water, Vec3f());
        if (!levitate && engine->config->gameplay.FixMM8OutdoorLiquidFloor.value())
            water.z -= 60; // This fixture starts standing in the water rather than falling to its native floor.
        auto hpTape = charTapes.hp(0);
        auto statusTape = tapes.statusBar();
        test.startTaping();

        pParty->pos = water;
        game.tick(2); // The party lands in the water and the first drowning tick hits.

        const std::string drowning = localization->str(LSTR_YOU_ARE_DROWNING);
        if (levitate) {
            EXPECT_EQ(hpTape.size(), 1);
            EXPECT_MISSES(statusTape, drowning);
        } else {
            EXPECT_LT(hpTape.delta(), 0);
            EXPECT_CONTAINS(statusTape, drowning);
        }
    }
}

GAME_TEST(MM8WaterDamage, DefaultWaterAndVanillaFireUseEachOccupiedMembersOwnResistance) {
    for (bool fixed : {false, true}) {
        SCOPED_TRACE(fixed);
        test.prepareForNextTest();
        ASSERT_NO_FATAL_FAILURE(createHero(game, CLASS_MM8_KNIGHT));
        engine->config->gameplay.FixMM8WaterDamage.setValue(fixed);
        engine->config->debug.NoDamage.setValue(false);
        // Declared retained roster and resistance fixtures, not recruitment or resistance acquisition.
        constexpr std::array<size_t, 5> members = {0, 49, 7, 12, 28};
        const Character prototype = pParty->pCharacters[0];
        for (size_t roster : members)
            pParty->pCharacters.rosterAt(roster) = prototype;
        pParty->pCharacters.setActiveRosterIds(members);
        pParty->setActiveCharacterIndex(0);
        GameUI_LoadPlayerPortraitsAndVoices();
        std::array<int, 5> health;
        std::array<int, 5> damage;
        for (size_t slot = 0; slot < members.size(); ++slot) {
            Character &body = pParty->pCharacters[slot];
            body.inventory.clear();
            body._stats[ATTRIBUTE_LUCK] = 13;
            body.sResFireBase = slot % 2 ? 30000 : 0;
            body.sResWaterBase = slot % 2 ? 0 : 30000;
            body.health = body.GetMaxHealth();
            health[slot] = body.health;
            damage[slot] = body.GetMaxHealth() / 10;
            ASSERT_GT(damage[slot], 0);
            ASSERT_LT(damage[slot], 16);
            EXPECT_EQ(body.GetActualLuck(), 13);
        }
        for (Actor &actor : pActors)
            actor.aiState = Removed; // Isolate the environmental consumer from unrelated attacks.
        Vec3f water = openWater();
        ASSERT_NE(water, Vec3f());
        if (engine->config->gameplay.FixMM8OutdoorLiquidFloor.value())
            water.z -= 60; // This fixture starts standing in the water rather than falling to its native floor.
        auto *random = application->component<EngineRandomComponent>();
        const auto original = random->captureGameplayState();
        MM_AT_SCOPE_EXIT(random->setType(original.type); random->restoreGameplayState(original));
        random->setType(RANDOM_ENGINE_SEQUENTIAL);
        random->restoreGameplayState({RANDOM_ENGINE_SEQUENTIAL, {}, 29});
        auto status = tapes.statusBar();
        test.startTaping();
        // Native terrain and collision publish the actual drowning flag. Placement and zero fall velocity are
        // explicit fixtures, so fall damage is not confused with the resistance being tested.
        pParty->pos = water;
        pParty->uFallStartZ = water.z;
        pParty->velocity = Vec3f();
        pParty->_6FC_water_lava_timer = pParty->GetPlayingTime() - 1_ticks;
        game.tick(2);
        EXPECT_TRUE(pParty->uFlags & PARTY_FLAG_WATER_DAMAGE);
        EXPECT_CONTAINS(status, localization->str(LSTR_YOU_ARE_DROWNING));
        for (size_t slot = 0; slot < members.size(); ++slot) {
            const bool protectedMember = fixed ? slot % 2 == 0 : slot % 2 != 0;
            EXPECT_EQ(pParty->pCharacters[slot].health, health[slot] - (protectedMember ? 0 : damage[slot])) << slot;
        }
    }
}

GAME_TEST(MM8Combat, BreakWeaponNeedsAWeapon) {
    // A Break Weapon hit on a character without a weapon picked from an empty list and crashed. MM8 lets the hit pass
    // then, and breaks an equipped weapon otherwise.
    createHero(game, CLASS_MM8_KNIGHT);
    Character &hero = pParty->pCharacters[0];
    hero.health = 10000; // Outlasts the ogre.
    hero.inventory.clear();
    spawnAhead(game, MM8_MONSTER_OGRE_WARRIOR, 150, SPAWN_STATIONARY);
    auto specialAttacksTape = tapes.specialAttacks();
    auto hpTape = charTapes.hp(0);
    auto brokenTape = charTapes.custom(0, [](const Character &c) {
        InventoryConstEntry weapon = c.inventory.entry(ITEM_SLOT_MAIN_HAND);
        return weapon ? std::optional<bool>(weapon->IsBroken()) : std::nullopt;
    });
    test.startTaping();

    for (int i = 0; i < 1000 && specialAttacksTape.flatten().empty(); i++) // The ogre swings until it rolls Break Weapon.
        game.tick();
    ASSERT_EQ(specialAttacksTape.flatten(), tape(SPECIAL_ATTACK_BREAK_WEAPON));

    hero.inventory.equip(ITEM_SLOT_MAIN_HAND, Item(MM8_ITEM_LONGSWORD));
    for (int i = 0; i < 1000 && !hero.inventory.entry(ITEM_SLOT_MAIN_HAND)->IsBroken(); i++)
        game.tick();

    EXPECT_EQ(brokenTape, tape<std::optional<bool>>(std::nullopt, false, true));
    EXPECT_LT(hpTape.delta(), 0);
}

GAME_TEST(MM8SpellsSF, RegenerationHealsItsPower) {
    // Regeneration healed five times its power every five game minutes, MM8 heals the power itself. MM8 has no
    // spellbook page yet, so the cast is the message the spellbook's second click sends.
    createHero(game, CLASS_MM8_VAMPIRE);
    giveSkill(SKILL_BODY, 5, MASTERY_GRANDMASTER);
    pParty->pCharacters[0].health = 1;
    auto hpTape = charTapes.hp(0);
    test.startTaping();

    game.tick();
    castFromSpellbook(game, SPELL_BODY_REGENERATION);
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
    game.tick(200);

    EXPECT_EQ(hpTape, tape(1, 5, 9));
}

GAME_TEST(MM8SpellsSF, NovicePreservationActsAsExpert) {
    // Novice Preservation hit an assert. MM8 casts it as Expert, on one member for an hour and 5 minutes per skill
    // level. MM8 has no spellbook page yet, so the cast is the message the spellbook's second click sends.
    createHero(game, CLASS_MM8_VAMPIRE);
    giveSkill(SKILL_SPIRIT, 5, MASTERY_NOVICE);
    auto expiryTape = charTapes.custom(0, [](const Character &c) { return c.pCharacterBuffs[CHARACTER_BUFF_PRESERVATION].expireTime; });
    auto timeTape = tapes.time();
    test.startTaping();

    game.tick();
    castFromSpellbook(game, SPELL_SPIRIT_PRESERVATION);
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
    game.tick();

    EXPECT_EQ(expiryTape.back() - timeTape.front(), Duration::fromMinutes(60 + 5 * 5));
}

GAME_TEST(MM8SpellsSF, NovicePainReflectionActsAsExpert) {
    // Novice Pain Reflection hit an assert. MM8 casts it as Expert, on one member for an hour and 5 minutes per skill
    // level with power 5 plus the skill level. MM8 has no spellbook page yet, so the cast is the message the
    // spellbook's second click sends.
    createHero(game, CLASS_MM8_VAMPIRE);
    giveSkill(SKILL_DARK, 5, MASTERY_NOVICE);
    auto buffTape = charTapes.custom(0, [](const Character &c) {
        return std::pair(c.pCharacterBuffs[CHARACTER_BUFF_PAIN_REFLECTION].expireTime, c.pCharacterBuffs[CHARACTER_BUFF_PAIN_REFLECTION].power);
    });
    auto timeTape = tapes.time();
    test.startTaping();

    game.tick();
    castFromSpellbook(game, SPELL_DARK_PAIN_REFLECTION);
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
    game.tick();

    EXPECT_EQ(buffTape.back().first - timeTape.front(), Duration::fromMinutes(60 + 5 * 5));
    EXPECT_EQ(buffTape.back().second, 10);
}

GAME_TEST(MM8SpellsSF, NoviceDayOfTheGodsActsAsExpert) {
    // Novice Day of the Gods hit an assert. MM8 casts it as Expert, for 3 hours per skill level with power 10 plus 3
    // per skill level. MM8 has no spellbook page yet, so the cast is the message the spellbook's second click sends.
    createHero(game, CLASS_MM8_VAMPIRE);
    giveSkill(SKILL_LIGHT, 5, MASTERY_NOVICE);
    auto buffTape = tapes.custom([] { return std::pair(pParty->pPartyBuffs[PARTY_BUFF_DAY_OF_GODS].expireTime, pParty->pPartyBuffs[PARTY_BUFF_DAY_OF_GODS].power); });
    auto timeTape = tapes.time();
    test.startTaping();

    game.tick();
    castFromSpellbook(game, SPELL_LIGHT_DAY_OF_THE_GODS);

    EXPECT_EQ(buffTape.back().first - timeTape.front(), Duration::fromHours(3 * 5));
    EXPECT_EQ(buffTape.back().second, 25);
}

GAME_TEST(MM8SpellsSF, VampiricWeaponTakesRegnanCrossbow) {
    // Vampiric Weapon refused the Regnan Crossbow, whose item number is MM7's blaster rifle's. MM8 has no blasters, so
    // it enchants it. MM8 has no spellbook page yet, so the cast is the message the spellbook's second click sends.
    createHero(game, CLASS_MM8_VAMPIRE);
    giveSkill(SKILL_DARK, 5, MASTERY_EXPERT);
    Character &hero = pParty->pCharacters[0];
    hero.inventory.clear();
    const Item &crossbow = *hero.inventory.add(Pointi(0, 0), Item(MM8_ITEM_REGNAN_CROSSBOW));
    auto enchantmentTape = tapes.custom([&crossbow] { return crossbow.specialEnchantment; });
    auto statusTape = tapes.statusBar();
    test.startTaping();

    game.tick();
    castFromSpellbook(game, SPELL_DARK_VAMPIRIC_WEAPON);
    game.pressAndReleaseButton(BUTTON_LEFT, 22, 48);
    game.tick();

    EXPECT_EQ(enchantmentTape, tape(ITEM_ENCHANTMENT_NULL, ITEM_ENCHANTMENT_VAMPIRIC));
    EXPECT_MISSES(statusTape, std::string("Spell failed"));
}

GAME_TEST(MM8SpellsSF, FlightIndoorsWithoutSpellPoints) {
    // Flight indoors without the spell points for it only played the fail sound. MM8 refuses it for being indoors
    // first. MM8 has no spellbook page yet, so the cast is the message the spellbook's second click sends.
    createHero(game, CLASS_MM8_VAMPIRE);
    pParty->pCharacters[0].classType = CLASS_MM8_DRAGON; // MM8's creation screen doesn't offer the Dragon faces.
    teachAbility(SPELL_DRAGON_FLIGHT, SKILL_DRAGON_ABILITY, 2, MASTERY_MASTER);
    loadMap(game, "d05.blv");
    pParty->pCharacters[0].mana = 0;
    auto statusTape = tapes.statusBar();
    auto recoveringTape = charTapes.isRecovering(0);
    auto mpTape = charTapes.mp(0);
    test.startTaping();

    game.tick();
    castFromSpellbook(game, SPELL_DRAGON_FLIGHT);

    EXPECT_CONTAINS(statusTape, localization->str(LSTR_CAN_NOT_CAST_FLY_INDOORS));
    EXPECT_EQ(recoveringTape, tape(false, true));
    EXPECT_EQ(mpTape, tape(0));
}

class EventFallbackRandom : public RandomEngine {
 public:
    explicit EventFallbackRandom(int targetSlot) : targetSlot(targetSlot) {}
    std::vector<int> bounds;
    int targetSlot;
    float randomFloat() override { throw std::runtime_error("Unexpected event fallback float draw"); }
    int random(int hi) override {
        if (hi <= 0)
            throw std::runtime_error("Nonpositive event fallback bound");
        bounds.push_back(hi);
        return bounds.size() == 1 ? (targetSlot < 0 ? hi - 1 : targetSlot % hi) : 0;
    }
    int peek(int) const override { throw std::runtime_error("Unexpected event fallback peek"); }
    void seed(int) override { throw std::runtime_error("Unexpected event fallback seed"); }
};

static void eventProjectileFallbackFixture(EngineController &game, size_t count, int targetSlot) {
    game.runGameRoutine([&] {
        // Controlled simultaneous-impact state: no world frame runs with the temporary membership/conditions.
        // The producer is real eventCastSpell; the production collision entry is given the party collision PID.
        constexpr std::array<size_t, 5> retained = {49, 7, 20, 2, 0};
        const auto baseline = std::make_unique<Character>(pParty->activeCharacter());
        std::vector<Character> originals;
        for (size_t id : retained)
            originals.push_back(pParty->pCharacters.rosterAt(id));
        std::vector<size_t> originalMembers;
        for (size_t i = 0; i < pParty->pCharacters.size(); ++i)
            originalMembers.push_back(pParty->pCharacters.rosterIdAt(i));
        const int originalSelection = pParty->hasActiveCharacter() ? pParty->activeCharacterIndex() : -1;
        ScopeGuard restore([&] {
            for (size_t i = 0; i < retained.size(); ++i)
                pParty->pCharacters.rosterAt(retained[i]) = std::move(originals[i]);
            pParty->pCharacters.setActiveRosterIds(originalMembers);
            pParty->setActiveCharacterIndex(originalSelection);
        });
        ScopedRollback sprites(&pSpriteObjects, std::vector<SpriteObject>{});
        for (size_t id : retained) {
            Character &member = pParty->pCharacters.rosterAt(id);
            member = *baseline;
            member.inventory.clear();
            member.health = 1000;
            member._stats[ATTRIBUTE_LUCK] = 0;
            member._statBonuses[ATTRIBUTE_LUCK] = 0;
            member.sResFireBase = member.sResFireBonus = 0;
            member.conditions.resetAll();
            member.conditions.set(CONDITION_PARALYZED, pParty->GetPlayingTime());
            ASSERT_FALSE(member.CanAct());
            ASSERT_LE(member.GetParameterBonus(member.GetActualLuck()) + member.GetActualResistance(ATTRIBUTE_RESIST_FIRE), 0);
        }
        pParty->pCharacters.setActiveRosterIds(std::span(retained).first(count));
        pParty->setActiveCharacterIndex(-1);
        const int untouchedHealth = pParty->pCharacters.rosterAt(33).health;
        const Vec3f from = pParty->pos + Vec3f(200, 0, pParty->eyeLevel);
        eventCastSpell(SPELL_FIRE_FIRE_BOLT, MASTERY_NOVICE, 1, from, pParty->pos + Vec3f(0, 0, pParty->eyeLevel));
        ASSERT_EQ(pSpriteObjects.size(), 1u);
        ASSERT_NE(pSpriteObjects[0].uObjectDescID, 0);
        EXPECT_EQ(pSpriteObjects[0].uSpellID, SPELL_FIRE_FIRE_BOLT);
        EXPECT_EQ(pSpriteObjects[0].spell_caster_pid, Pid(OBJECT_Sprite, 1000));
        EventFallbackRandom random(targetSlot);
        ScopedRollback endpoint(&grng, static_cast<RandomEngine *>(&random));
        if (!count) {
            // Explicit invalid-shape refusal control; this does not admit empty live parties.
            EXPECT_THROW_MESSAGE(processSpellImpact(0, Pid::character(0)), "requires an occupied party member");
            EXPECT_TRUE(random.bounds.empty());
        } else {
            ASSERT_FALSE(processSpellImpact(0, Pid::character(0)));
            const int sides = pSpellDatas[SPELL_FIRE_FIRE_BOLT].bonusSkillDamage;
            ASSERT_GT(sides, 0);
            EXPECT_EQ(random.bounds, (std::vector<int>{static_cast<int>(count), sides}));
            const int selected = targetSlot < 0 ? static_cast<int>(count) - 1 : targetSlot;
            const int damage = pSpellDatas[SPELL_FIRE_FIRE_BOLT].baseDamage + 1;
            ASSERT_GT(damage, 0);
            for (size_t slot = 0; slot < retained.size(); ++slot)
                EXPECT_EQ(pParty->pCharacters.rosterAt(retained[slot]).health, 1000 - (slot == selected ? damage : 0));
        }
        EXPECT_EQ(pParty->pCharacters.rosterAt(33).health, untouchedHealth);
    });
}

GAME_TEST(MM8Combat, EventProjectilesUseOnlyOccupiedSlotsWhenNobodyCanAct) {
    createHero(game, CLASS_MM8_KNIGHT);
    for (size_t count : {1u, 2u, 5u}) {
        SCOPED_TRACE(count);
        eventProjectileFallbackFixture(game, count, -1); // Solo/two bounds and the fifth occupied nonadjacent body.
    }
    eventProjectileFallbackFixture(game, 5, 3); // The fourth occupied member is eligible too.
}

GAME_TEST(MM8Combat, EventProjectileRefusesEmptyMembershipBeforeAnySelectionDraw) {
    createHero(game, CLASS_MM8_KNIGHT);
    eventProjectileFallbackFixture(game, 0, -1);
}
