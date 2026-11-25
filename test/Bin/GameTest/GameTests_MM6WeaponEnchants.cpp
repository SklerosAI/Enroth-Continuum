#include <utility>

#include "Testing/Game/GameTest.h"

#include "Application/GameConfig.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Overlays.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/CombinedSkillValue.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/Tables/OverlayTable.h"

#include "Utility/Math/TrigLut.h"

static void startNewGameThroughInput(EngineController &game) {
    // Each character takes its first three optional skills and up to three points in every attribute, then the party
    // enters the first map. The party is a Knight, a Cleric, a Sorcerer and a Druid with nothing equipped.
    constexpr PlatformKey characterKeys[] = {PlatformKey::KEY_DIGIT_1, PlatformKey::KEY_DIGIT_2, PlatformKey::KEY_DIGIT_3,
                                             PlatformKey::KEY_DIGIT_4};
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (PlatformKey key : characterKeys) {
        game.pressAndReleaseKey(key);
        game.tick();
        for (int skill = 0; skill < 3; skill++) {
            game.pressGuiButton(fmt::format("PartyCreation_Skill{}", skill));
            game.tick();
        }
        for (int attribute = 0; attribute < 7; attribute++) {
            for (int point = 0; point < 3; point++) {
                game.pressAndReleaseKey(PlatformKey::KEY_ADD);
                game.tick();
            }
            game.pressAndReleaseKey(PlatformKey::KEY_DOWN);
            game.tick();
        }
    }
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.tick();
}

static void wieldEnchanted(EngineController &game, Skill skill, CombinedSkillValue skillValue, int itemId, ItemEnchantment enchantment) {
    // The knight learns the weapon's skill, finds the enchanted weapon in the backpack and puts it on.
    Character &knight = pParty->pCharacters[0];
    knight.setSkillValue(skill, skillValue);
    Item item(static_cast<ItemId>(itemId));
    item.specialEnchantment = enchantment;
    InventoryEntry entry = knight.inventory.add(item);
    ASSERT_TRUE(entry);
    game.goToInventory(0);
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(14, 17) + entry.geometry().topLeft() * 32 + Pointi(16, 16));
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, {520, 150}); // The paperdoll.
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
}

static int spawnAhead(EngineController &game, int monster, int distance, SpawnFlags flags) {
    // The monster stands in front of the party, paralyzed, so it takes hits and never strikes back.
    const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    Actor *actor = game.spawnMonster(pParty->pos + ahead * distance, static_cast<MonsterId>(monster), flags);
    actor->buffs[ACTOR_BUFF_PARALYZED].Apply(pParty->GetPlayingTime() + Duration::fromHours(1), MASTERY_MASTER, 0, 0, -1);
    return actor->id;
}

static void attackUntilHit(EngineController &game, int actorId) {
    // The knight attacks the monster until a blow or an arrow lands, the others keep still.
    const int hp = pActors[actorId].hp;
    for (int attack = 0; attack < 20 && pActors[actorId].hp == hp; attack++) {
        for (int frame = 0; frame < 100 && pParty->pCharacters[0].timeToRecovery > 0_ticks; frame++)
            game.tick(); // The knight recovers from the last attack.
        if (!pParty->hasActiveCharacter() || pParty->activeCharacterIndex() != 0) {
            game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1); // On the active character the key opens the character screen.
            game.tick();
        }
        game.pointMouseAtActor(actorId);
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();
        for (int frame = 0; frame < 20 && pActors[actorId].hp == hp; frame++)
            game.tick(); // An arrow flies to the monster.
    }
}

static constexpr int longsword = 1; // 3d3.
static constexpr int longbow = 42; // 5d2.
static constexpr int mace = 50;
static constexpr int veteran = 63;

GAME_TEST(MM6WeaponEnchants, ElementalEnchantmentsAddDamage) {
    // The game ended when a weapon or a bow with an elemental enchantment hit a monster. The hit takes the
    // enchantment's extra hit points, through the monster's resistance unless fix_bonus_damage_resistance is off. The
    // spider is immune to poison.
    struct Case {
        int weapon;
        Skill skill;
        ItemEnchantment enchantment;
        int monster;
        SpawnFlags flags;
        bool fix;
        int minExtra;
        int maxExtra;
        int splash; // Overlay that flashes over the monster, 0 for none.
    };
    const int spider = 162;
    const int fireSplash = 900, coldSplash = 901, sparkSplash = 902, poisonSplash = 903;
    const Case cases[] = {
        {longsword, SKILL_SWORD, ITEM_ENCHANTMENT_OF_ACID, veteran, SPAWN_DUMMY, true, 12, 12, poisonSplash},
        {longsword, SKILL_SWORD, ITEM_ENCHANTMENT_OF_ACID, spider, SPAWN_STATIONARY, true, 0, 0, 0},
        {longsword, SKILL_SWORD, ITEM_ENCHANTMENT_OF_ACID, spider, SPAWN_STATIONARY, false, 12, 12, poisonSplash},
        {longsword, SKILL_SWORD, ITEM_ENCHANTMENT_OF_ICE, veteran, SPAWN_DUMMY, true, 9, 12, coldSplash},
        {longsword, SKILL_SWORD, ITEM_ENCHANTMENT_OF_THUNDERBOLTS, veteran, SPAWN_DUMMY, true, 6, 15, sparkSplash},
        {longsword, SKILL_SWORD, ITEM_ENCHANTMENT_OF_INFERNOS, veteran, SPAWN_DUMMY, true, 16, 18, fireSplash},
        {longbow, SKILL_BOW, ITEM_ENCHANTMENT_OF_VENOM, veteran, SPAWN_DUMMY, true, 8, 8, poisonSplash},
    };
    for (const Case &c : cases) {
        SCOPED_TRACE(fmt::format("enchantment={} monster={} fix={}", std::to_underlying(c.enchantment), c.monster, c.fix));
        test.prepareForNextTest();
        engine->config->gameplay.FixBonusDamageResistance.setValue(c.fix);
        startNewGameThroughInput(game);
        wieldEnchanted(game, c.skill, CombinedSkillValue::novice(), c.weapon, c.enchantment);
        Character &knight = pParty->pCharacters[0];
        const bool bow = c.skill == SKILL_BOW;
        const int minDamage = bow ? knight.GetRangedDamageMin() : knight.GetMeleeDamageMinimal();
        const int maxDamage = bow ? knight.GetRangedDamageMax() : knight.GetMeleeDamageMaximal();
        const int monster = spawnAhead(game, c.monster, bow ? 1000 : 150, c.flags);
        auto monsterHpTape = actorTapes.hp(monster);
        auto splashTape = tapes.custom([] {
            // The elemental overlay on screen, 0 for none.
            for (const ActiveOverlay &overlay : pActiveOverlayList->pOverlays) {
                if (overlay.animLength <= 0 || overlay.indexToOverlayTable >= pOverlayTable->overlays.size())
                    continue;
                const int id = pOverlayTable->overlays[overlay.indexToOverlayTable].uOverlayID;
                if (id >= 900 && id <= 903)
                    return id;
            }
            return 0;
        });
        test.startTaping();

        attackUntilHit(game, monster);

        ASSERT_EQ(monsterHpTape.size(), 2);
        const int damage = monsterHpTape.front() - monsterHpTape.back();
        EXPECT_GE(damage, minDamage + c.minExtra);
        EXPECT_LE(damage, maxDamage + c.maxExtra);
        EXPECT_EQ(splashTape, c.splash ? tape(0, c.splash) : tape(0));
    }
}

GAME_TEST(MM6WeaponEnchants, LifeDrainingEnchantmentsHealTheWielder) {
    // The game ended when a Vampiric or "of Darkness" weapon hit a monster. The hit heals the wielder by a fifth of its
    // damage while the monster still stands, and by nothing when it kills.
    for (ItemEnchantment enchantment : {ITEM_ENCHANTMENT_VAMPIRIC, ITEM_ENCHANTMENT_OF_DARKNESS}) {
        for (bool kills : {false, true}) {
            SCOPED_TRACE(fmt::format("enchantment={} kills={}", std::to_underlying(enchantment), kills));
            test.prepareForNextTest();
            startNewGameThroughInput(game);
            wieldEnchanted(game, SKILL_SWORD, CombinedSkillValue::novice(), longsword, enchantment);
            pParty->pCharacters[0].health = 1;
            const int dwarf = spawnAhead(game, 46, 150, SPAWN_DUMMY);
            if (kills)
                pActors[dwarf].hp = 1;
            auto monsterHpTape = actorTapes.hp(dwarf);
            auto hpTape = charTapes.hp(0);
            test.startTaping();

            attackUntilHit(game, dwarf);

            ASSERT_EQ(monsterHpTape.size(), 2);
            const int damage = monsterHpTape.front() - monsterHpTape.back();
            if (kills) {
                EXPECT_EQ(hpTape, tape(1));
            } else {
                ASSERT_GE(damage, 5);
                EXPECT_EQ(hpTape, tape(1, 1 + damage / 5));
            }
        }
    }
}

GAME_TEST(MM6WeaponEnchants, SlayingWeaponsDoubleTheirRoll) {
    // The game ended when a Demon Slaying or Dragon Slaying weapon hit a monster, and a slaying bow went by MM7's
    // monster kinds. The weapon's own roll doubles against MM6's devils or dragons, and against nobody else.
    struct Case {
        int weapon;
        Skill skill;
        ItemEnchantment enchantment;
        int monster;
        int minRoll; // Lowest roll of the weapon's dice.
        int maxRoll;
        bool slays;
    };
    const int devilWorker = 29;
    const int redDragon = 40;
    const Case cases[] = {
        {longsword, SKILL_SWORD, ITEM_ENCHANTMENT_DEMON_SLAYING, devilWorker, 3, 9, true},
        {longsword, SKILL_SWORD, ITEM_ENCHANTMENT_DEMON_SLAYING, redDragon, 3, 9, false},
        {longbow, SKILL_BOW, ITEM_ENCHANTMENT_DRAGON_SLAYING, redDragon, 5, 10, true},
        {longbow, SKILL_BOW, ITEM_ENCHANTMENT_DRAGON_SLAYING, devilWorker, 5, 10, false},
        {longbow, SKILL_BOW, ITEM_ENCHANTMENT_DEMON_SLAYING, devilWorker, 5, 10, true},
    };
    for (const Case &c : cases) {
        SCOPED_TRACE(fmt::format("enchantment={} weapon={} monster={}", std::to_underlying(c.enchantment), c.weapon, c.monster));
        test.prepareForNextTest();
        startNewGameThroughInput(game);
        wieldEnchanted(game, c.skill, CombinedSkillValue::novice(), c.weapon, c.enchantment);
        Character &knight = pParty->pCharacters[0];
        const bool bow = c.skill == SKILL_BOW;
        const int bonus = (bow ? knight.GetRangedDamageMin() : knight.GetMeleeDamageMinimal()) - c.minRoll;
        const int target = spawnAhead(game, c.monster, bow ? 1000 : 150, SPAWN_DUMMY);
        auto monsterHpTape = actorTapes.hp(target);
        test.startTaping();

        for (int hit = 0; hit < 3; hit++)
            attackUntilHit(game, target);

        ASSERT_EQ(monsterHpTape.size(), 4);
        bool aboveSingleRoll = false;
        for (size_t i = 1; i < monsterHpTape.size(); i++) {
            const int roll = monsterHpTape[i - 1] - monsterHpTape[i] - bonus;
            if (c.slays) {
                EXPECT_EQ(roll % 2, 0);
                EXPECT_GE(roll, 2 * c.minRoll);
                EXPECT_LE(roll, 2 * c.maxRoll);
                aboveSingleRoll |= roll > c.maxRoll;
            } else {
                EXPECT_GE(roll, c.minRoll);
                EXPECT_LE(roll, c.maxRoll);
            }
        }
        EXPECT_EQ(aboveSingleRoll, c.slays);
    }
}

GAME_TEST(MM6WeaponEnchants, CarnageArrowExplodesAndSparesParty) {
    // The game ended when an arrow from an "of Carnage" bow hit a monster. The arrow bursts like a fireball, the monster
    // takes the bow's own damage from the burst, and the party next to it takes none.
    startNewGameThroughInput(game);
    wieldEnchanted(game, SKILL_BOW, CombinedSkillValue::novice(), longbow, ITEM_ENCHANTMENT_OF_CARNAGE);
    Character &knight = pParty->pCharacters[0];
    const int minDamage = knight.GetRangedDamageMin();
    const int maxDamage = knight.GetRangedDamageMax();
    const int monster = spawnAhead(game, veteran, 480, SPAWN_DUMMY); // Out of melee reach, within the burst's.
    auto monsterHpTape = actorTapes.hp(monster);
    auto partyHpTape = tapes.totalHp();
    auto spritesTape = tapes.sprites();
    test.startTaping();

    attackUntilHit(game, monster);

    EXPECT_CONTAINS(spritesTape.flatten(), SPRITE_SPELL_FIRE_FIREBALL_IMPACT);
    ASSERT_EQ(monsterHpTape.size(), 2);
    const int damage = monsterHpTape.front() - monsterHpTape.back();
    EXPECT_GE(damage, minDamage);
    EXPECT_LE(damage, maxDamage);
    EXPECT_EQ(partyHpTape.delta(), 0);
}

GAME_TEST(MM6WeaponEnchants, OnlyForceStunsAndMagicResistsIt) {
    // The game ended on a hit by a character with Master Staff or Master Mace, or with an "of Force" item on. In MM6
    // only "of Force" stuns, it holds the monster up for a while, and a monster immune to Magic shrugs it off.
    struct Case {
        ItemEnchantment enchantment;
        int monster;
        SpawnFlags flags;
        bool stuns;
    };
    const int medusa = 100;
    const Case cases[] = {
        {ITEM_ENCHANTMENT_OF_FORCE, veteran, SPAWN_DUMMY, true},
        {ITEM_ENCHANTMENT_OF_FORCE, medusa, SPAWN_STATIONARY, false},
        {ITEM_ENCHANTMENT_NULL, veteran, SPAWN_DUMMY, false},
    };
    for (const Case &c : cases) {
        SCOPED_TRACE(fmt::format("enchantment={} monster={}", std::to_underlying(c.enchantment), c.monster));
        test.prepareForNextTest();
        startNewGameThroughInput(game);
        wieldEnchanted(game, SKILL_MACE, CombinedSkillValue(10, MASTERY_MASTER), mace, c.enchantment);
        const int monster = spawnAhead(game, c.monster, 150, c.flags);
        auto monsterHpTape = actorTapes.hp(monster);
        // A paralyzed monster's recovery stands still, so only a stun moves it.
        auto recoveryTape = actorTapes.custom(monster, [](const Actor &actor) { return actor.monsterInfo.recoveryTime.ticks(); });
        test.startTaping();

        attackUntilHit(game, monster);

        EXPECT_EQ(monsterHpTape.size(), 2);
        EXPECT_EQ(recoveryTape.delta(), c.stuns ? 42 : 0); // 20 ticks at the real-time recovery scale.
    }
}


GAME_TEST(MM6WeaponEnchants, BlowResistedToNothingIsAMiss) {
    // A blow that a monster's resistance took to nothing made the monster flinch when the weapon's enchantment hurt it.
    // MM6 calls the blow a miss, the enchantment's damage still lands and the monster doesn't flinch. An ooze is immune
    // to physical damage.
    const int ooze = 115;
    for (bool immune : {true, false}) {
        SCOPED_TRACE(immune);
        test.prepareForNextTest();
        startNewGameThroughInput(game);
        wieldEnchanted(game, SKILL_SWORD, CombinedSkillValue::novice(), longsword, ITEM_ENCHANTMENT_OF_INFERNOS);
        const int monster = spawnAhead(game, immune ? ooze : veteran, 300, immune ? SPAWN_STATIONARY : SPAWN_DUMMY);
        auto monsterHpTape = actorTapes.hp(monster);
        auto stateTape = actorTapes.aiState(monster);
        auto speechTape = tapes.speeches();
        test.startTaping();

        attackUntilHit(game, monster);

        ASSERT_EQ(monsterHpTape.size(), 2);
        if (immune) {
            EXPECT_GE(monsterHpTape.delta(), -18); // Infernos adds 16 to 18 fire, an ooze takes fire in full.
            EXPECT_LE(monsterHpTape.delta(), -16);
            EXPECT_MISSES(stateTape, InPain);
            EXPECT_CONTAINS(speechTape.back(), SPEECH_ATTACK_MISS);
        } else {
            EXPECT_CONTAINS(stateTape, InPain);
            EXPECT_MISSES(speechTape.back(), SPEECH_ATTACK_MISS);
        }
    }
}

GAME_TEST(MM6WeaponEnchants, NoviceBlasterRangeComesFromTheDistanceByte) {
    // A Novice blaster bolt always rolled to hit at short range. MM6 takes a Novice bolt's range from the low byte of
    // the distance to its target at launch, so from a distance that ends in 3 the bolt rolls at long range and can't
    // hit a veteran. An Expert's bolt rolls at short range from anywhere.
    const int blaster = 64;
    for (Mastery mastery : {MASTERY_NOVICE, MASTERY_EXPERT}) {
        SCOPED_TRACE(std::to_underlying(mastery));
        test.prepareForNextTest();
        startNewGameThroughInput(game);
        wieldEnchanted(game, SKILL_BLASTER, CombinedSkillValue(1, mastery), blaster, ITEM_ENCHANTMENT_NULL);
        const int veteran = spawnAhead(game, 63, 1000, SPAWN_STATIONARY);
        game.tick(); // The veteran lands.
        const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
        for (int step = 0; step < 256; step++) { // Step it back until the distance the cast measures ends in 3.
            AIDirection direction;
            Actor::GetDirectionInfo(Pid::character(1), Pid(OBJECT_Actor, veteran), &direction, 0); // The knight's aim.
            if ((std::lround(direction.uDistance) & 0xFF) == 3)
                break;
            pActors[veteran].pos += ahead;
            pActors[veteran].initialPosition = pActors[veteran].pos;
        }
        auto monsterHpTape = actorTapes.hp(veteran);
        test.startTaping();

        attackUntilHit(game, veteran);

        EXPECT_EQ(monsterHpTape.size(), mastery == MASTERY_NOVICE ? 1 : 2);
    }
}
