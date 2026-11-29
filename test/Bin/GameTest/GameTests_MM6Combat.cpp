#include <algorithm>
#include <functional>
#include <iterator>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/MM6MapByteState.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/MM6/MM6ChestMapLoadRoute.h"
#include "Engine/MM6/MM6ScopedNewGameSave.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Objects/SpriteEnumFunctions.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/SaveLoad.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/TurnEngine/TurnEngine.h"
#include "Engine/mm7_data.h"

#include "GUI/GUIWindow.h"

#include "Utility/String/Format.h"

#include "MM6MapEntranceForTest.h"

namespace {

void completeEditableMM6Party() {
    for (Character &character : pParty->pCharacters) {
        for (int order = 4; order <= 12 && character.GetSkillIdxByOrder(3) == SKILL_INVALID; ++order) {
            const Skill skill = character.GetSkillIdxByOrder(order);
            if (skill != SKILL_INVALID && !character.pActiveSkills[skill])
                character.pActiveSkills[skill] = CombinedSkillValue::novice();
        }
        if (character.GetSkillIdxByOrder(3) == SKILL_INVALID)
            throw std::runtime_error("MM6 creation party lacks four skills");
    }
    for (int pass = 0; pass < 100 && CharacterCreation_GetUnspentAttributePointCount() > 0; ++pass)
        for (Character &character : pParty->pCharacters)
            for (Attribute stat : allStatAttributes())
                character.IncreaseAttribute(stat);
    if (CharacterCreation_GetUnspentAttributePointCount() != 0)
        throw std::runtime_error("MM6 creation party could not spend attribute points");
}

void enterFirstMapFromNewGame(EngineController &game) {
    // Default party through the creation screen, then the first map in the real game loop. The test-only new-game
    // callback seeds the map cache from the loaded archives and writes no save.
    ASSERT_EQ(engine->gameTitle(), GameTitle::MM6);
    std::unique_ptr<mm6::ScopedChestMapLoadOptIn> chestOptIn;
    mm6::testing::setNewGameSaveOverride([] {
        auto firstMap = mm6::prepareNewGameMM6FromLoadedMaps();
        pMapDeltas.swap(firstMap.session.staged.worldAndVisuals.world.mapDeltas);
        mm6::chestTitleState() = firstMap.session.staged.worldAndVisuals.chestTitle;
    });
    game.runGameRoutine([&] { chestOptIn = std::make_unique<mm6::ScopedChestMapLoadOptIn>(); });
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    ASSERT_NE(pGUIWindow_CurrentMenu, nullptr);
    ASSERT_EQ(pGUIWindow_CurrentMenu->eWindowType, WINDOW_PARTY_CREATION);
    game.runGameRoutine(completeEditableMM6Party);
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.tick();
    game.runGameRoutine([&] { chestOptIn.reset(); });
    mm6::testing::setNewGameSaveOverride({});
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("oute3.odm"));
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

void enterMapAtShippedEntrance(EngineController &game, std::string_view fileName) {
    // Loads the map at the first shipped MoveToMap that names it, or at its party start without one, the way the map
    // sweep does.
    const MapId map = pMapTable->GetMapInfo(fileName);
    const std::optional<MM6ShippedEntrance> entrance = findShippedMM6Entrance(fileName);
    bool loaded = false;
    game.runGameRoutine([&] {
        for (Chest &chest : vChests)
            chest.position.reset(); // The first map's chest positions would make the target's chest load refuse.
        engine->_pendingTransition = entrance ? MapDestination(map, entrance->placement) : MapDestination(map, MAP_START_POINT_PARTY);
        mm6::ScopedChestMapLoadOptIn chestOptIn;
        PrepareWorld(0);
        loaded = true;
    });
    while (!loaded)
        game.tick(); // The loading screen draws frames.
    ASSERT_EQ(engine->_currentLoadedMapId, map);
}

} // namespace

GAME_TEST(MM6CombatHeadless, DISABLED_FirstMapMonsterSpellsHitParty) {
    // Every spell a first-map monster casts used to refuse and end the run.
    // Run alone in a fresh MM6 headless process.
    auto hpTape = tapes.totalHp();
    auto conditionTape = charTapes.conditions();
    auto spritesTape = tapes.sprites();
    enterFirstMapFromNewGame(game);
    test.startTaping();

    // Goblin Shaman, Journeyman Mage and Mage cast Fire Bolt, Cold Beam and Lightning Bolt. The Apprentice Mage's
    // Flame Arrow isn't here, the apprentice is a wimp and runs instead of casting.
    for (int monster : {77, 137, 138}) {
        Actor *caster = game.spawnMonster(pParty->pos + Vec3f(0, 1500, 0), static_cast<MonsterId>(monster), SPAWN_STATIONARY);
        caster->monsterInfo.spell1UseChance = 100;
    }
    game.tick(60); // The casters turn to the party and cast a few rounds.

    auto sprites = spritesTape.flatten();
    for (int object : {1030, 2060, 3010})
        EXPECT_CONTAINS(sprites, static_cast<SpriteId>(object));
    EXPECT_LT(hpTape.delta(), 0);
    EXPECT_EQ(conditionTape.frontBack(), tape({CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD},
                                              {CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD}));
}

GAME_TEST(MM6CombatHeadless, DISABLED_ArcherShootsParty) {
    // Every MM6 monster missile used to refuse to launch and end the run.
    // Run alone in a fresh MM6 headless process.
    auto hpTape = tapes.totalHp();
    auto conditionTape = charTapes.conditions();
    auto spritesTape = tapes.sprites();
    enterFirstMapFromNewGame(game);
    test.startTaping();

    game.spawnMonster(pParty->pos + Vec3f(0, 1500, 0), static_cast<MonsterId>(1), SPAWN_STATIONARY);
    game.tick(96); // The archer shoots three arrows, the first two miss.

    auto sprites = spritesTape.flatten();
    EXPECT_CONTAINS(sprites, static_cast<SpriteId>(500));
    EXPECT_FALSE(std::ranges::contains(sprites, static_cast<SpriteId>(501))); // Arrows vanish where they land.
    EXPECT_LT(hpTape.delta(), 0);
    EXPECT_EQ(conditionTape.frontBack(), tape({CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD},
                                              {CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD}));
}

GAME_TEST(MM6CombatHeadless, DISABLED_GoblinKingBreaksItem) {
    // The Goblin King's item-breaking hit used to refuse and end the run.
    // Run alone in a fresh MM6 headless process.
    auto hpTape = tapes.totalHp();
    auto brokenTape = tapes.custom([] {
        int broken = 0;
        for (const Character &character : pParty->pCharacters)
            for (InventoryConstEntry entry : character.inventory.entries())
                broken += entry->IsBroken();
        return broken;
    });
    enterFirstMapFromNewGame(game);
    test.startTaping();

    Actor *king = game.spawnMonster(pParty->pos + Vec3f(0, 150, 0), static_cast<MonsterId>(78), SPAWN_STATIONARY);
    king->monsterInfo.spell1UseChance = 0;
    king->monsterInfo.specialAttackLevel = 10; // Level 10 times 10 makes every hit try to break an item.
    game.tick(100); // The king walks up and strikes.

    EXPECT_LT(hpTape.delta(), 0);
    EXPECT_EQ(brokenTape.front(), 0);
    EXPECT_GT(brokenTape.back(), 0);
}

GAME_TEST(MM6CombatHeadless, DISABLED_SkeletonFrightensParty) {
    // Every MM6 monster special attack but breaking an item used to refuse and end the run.
    // Run alone in a fresh MM6 headless process.
    auto hpTape = charTapes.hps();
    auto conditionTape = charTapes.conditions();
    enterFirstMapFromNewGame(game);
    test.startTaping();

    Actor *skeleton = game.spawnMonster(pParty->pos + Vec3f(0, 150, 0), static_cast<MonsterId>(155), SPAWN_STATIONARY);
    skeleton->monsterInfo.specialAttackLevel = 10; // Level 10 times 10 makes every hit try to frighten.
    game.tick(23); // The skeleton walks up and strikes.

    auto hpDelta = hpTape.delta();
    EXPECT_EQ(hpDelta.count([](int delta) { return delta < 0; }), 1);
    ASSERT_EQ(conditionTape.size(), 2);
    EXPECT_EQ(conditionTape.front(), tape(CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD));
    for (int i = 0; i < 4; i++) // The new party fails the save.
        EXPECT_EQ(conditionTape.back()[i], hpDelta[i] < 0 ? CONDITION_FEAR : CONDITION_GOOD) << i;
}

GAME_TEST(MM6CombatHeadless, DISABLED_FireArcherFireballHitsWholeParty) {
    // A monster's Fireball used to refuse and end the run.
    // Run alone in a fresh MM6 headless process.
    auto hpTape = charTapes.hps();
    auto conditionTape = charTapes.conditions();
    auto spritesTape = tapes.sprites();
    enterFirstMapFromNewGame(game);
    test.startTaping();

    Actor *archer = game.spawnMonster(pParty->pos + Vec3f(0, 1500, 0), static_cast<MonsterId>(3), SPAWN_STATIONARY);
    archer->monsterInfo.spell1UseChance = 100;
    game.tick(21); // The archer casts, and the fireball explodes on the party.

    auto sprites = spritesTape.flatten();
    EXPECT_CONTAINS(sprites, static_cast<SpriteId>(1050));
    EXPECT_CONTAINS(sprites, static_cast<SpriteId>(1051));
    ASSERT_EQ(hpTape.size(), 2);
    EXPECT_EQ(hpTape.front(), tape(38, 22, 22, 20));
    for (int delta : hpTape.delta()) // Each character takes 1d2 plus the archer's bonus of 3.
        EXPECT_TRUE(delta == -4 || delta == -5) << delta;
    EXPECT_EQ(conditionTape.frontBack(), tape({CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD},
                                              {CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD}));
}

GAME_TEST(MM6CombatHeadless, DISABLED_HarpyMassCurseCursesParty) {
    // A monster's Mass Curse used to refuse and end the run.
    // Run alone in a fresh MM6 headless process.
    auto hpTape = tapes.totalHp();
    auto conditionTape = charTapes.conditions();
    enterFirstMapFromNewGame(game);
    test.startTaping();

    Actor *harpy = game.spawnMonster(pParty->pos + Vec3f(0, 1500, 0), static_cast<MonsterId>(84), SPAWN_STATIONARY);
    harpy->monsterInfo.spell1UseChance = 100;
    game.tick(15); // The harpy casts.

    EXPECT_EQ(hpTape, tape(102));
    EXPECT_EQ(conditionTape, tape({CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD},
                                  {CONDITION_CURSED, CONDITION_CURSED, CONDITION_CURSED, CONDITION_CURSED})); // The new party fails every save.
}

GAME_TEST(MM6CombatHeadless, DISABLED_HiveReactorShootsParty) {
    // The hive reactor kept its raw attack bytes from the map, and its missile refused to launch and ended the run.
    // Run alone in a fresh MM6 headless process.
    auto hpTape = tapes.totalHp();
    auto spritesTape = tapes.sprites();
    enterFirstMapFromNewGame(game);
    enterMapAtShippedEntrance(game, "hive.blv");
    game.teleportTo(engine->_currentLoadedMapId, Vec3f(5216, 22464, -2255), 180); // In sight of the reactor.
    for (Character &character : pParty->pCharacters)
        character.health = 200; // A reactor bolt kills a new character.
    test.startTaping();

    Actor &reactor = pActors[0];
    ASSERT_EQ(reactor.monsterInfo.id, static_cast<MonsterId>(173));
    reactor.attributes |= ACTOR_AGGRESSOR; // The map places the reactor peaceful.
    game.tick(26); // The reactor fires its Energy bolt, and it explodes on the party.

    auto sprites = spritesTape.flatten();
    EXPECT_CONTAINS(sprites, static_cast<SpriteId>(560));
    EXPECT_CONTAINS(sprites, static_cast<SpriteId>(561));
    EXPECT_EQ(hpTape, tape(800, 728)); // One character takes the bolt, Energy has no resistance.
}

GAME_TEST(MM6CombatHeadless, DISABLED_CureWeaknessFromSpellbook) {
    // A new Body caster knows Cure Weakness, casting it from the spellbook used to refuse and end the run.
    // Run alone in a fresh MM6 headless process.
    auto mpTape = charTapes.mps();
    auto conditionTape = charTapes.conditions();
    auto recoveringTape = charTapes.areRecovering();
    enterFirstMapFromNewGame(game);

    auto caster = std::ranges::find_if(pParty->pCharacters, [](const Character &character) {
        return character.bHaveSpell[static_cast<SpellId>(67)];
    });
    ASSERT_NE(caster, pParty->pCharacters.end());
    const int casterIndex = static_cast<int>(caster - pParty->pCharacters.begin());
    const int targetIndex = (casterIndex + 1) % 4;
    pParty->pCharacters[targetIndex].SetCondition(CONDITION_WEAK, false);
    test.startTaping();

    game.pressAndReleaseKey(static_cast<PlatformKey>(std::to_underlying(PlatformKey::KEY_DIGIT_1) + casterIndex));
    game.tick();
    game.pressGuiButton("Game_CastSpell");
    game.tick();
    game.pressGuiButton(fmt::format("SpellBook_School{}", std::to_underlying(MAGIC_SCHOOL_BODY)));
    game.tick();
    game.pressGuiButton("SpellBook_Spell0"); // Selects the spell.
    game.tick();
    game.pressGuiButton("SpellBook_Spell0"); // Casts it, the book closes and the target picker opens next frame.
    game.tick(2);
    game.pressGuiButton(fmt::format("CastSpell_Character{}", targetIndex + 1));
    game.tick();

    EXPECT_LT(mpTape.back()[casterIndex], mpTape.front()[casterIndex]);
    EXPECT_EQ(conditionTape.front()[targetIndex], CONDITION_WEAK);
    EXPECT_EQ(conditionTape.back()[targetIndex], CONDITION_GOOD);
    EXPECT_FALSE(recoveringTape.front()[casterIndex]);
    EXPECT_TRUE(recoveringTape.back()[casterIndex]);
}

GAME_TEST(MM6CombatHeadless, DISABLED_ElectricTrapIsResistedByElectricity) {
    // An MM6 trap that dealt damage other than physical or fire used to refuse and end the run.
    // Run alone in a fresh MM6 headless process.
    auto hpTape = charTapes.hps();
    auto conditionTape = charTapes.conditions();
    auto trapTape = tapes.questBit(static_cast<QuestBit>(316));
    enterFirstMapFromNewGame(game);
    enterMapAtShippedEntrance(game, "t6.blv");
    game.teleportTo(engine->_currentLoadedMapId, Vec3f(3712, 1100, 1792), 270); // In front of a box that shocks the party.

    for (Character &character : pParty->pCharacters)
        character.health = 200; // A new party dies to the trap.
    pParty->pCharacters[0].sResAirBase = 10000; // The shared runtime keeps MM6 Electricity, Cold and Poison in Air, Water and Body.
    pParty->pCharacters[1].sResWaterBase = 10000;
    pParty->pCharacters[2].sResBodyBase = 10000;
    pParty->pCharacters[3].sResMagicBase = 10000;
    test.startTaping();

    game.pointMouseAtFace(2239); // The box's near side.
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();

    EXPECT_EQ(trapTape, tape(false, true));
    EXPECT_EQ(hpTape, tape({200, 200, 200, 200}, {196, 125, 125, 125})); // Only Electricity resistance halves the 75.
    EXPECT_EQ(conditionTape.frontBack(), tape({CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD},
                                              {CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD}));
}

GAME_TEST(MM6CombatHeadless, DISABLED_PoisonAndMagicMonstersHitParty) {
    // A monster hit with a Poison or Magic attack used to refuse and end the run.
    // Run alone in a fresh MM6 headless process.
    auto hpTape = tapes.totalHp();
    auto attackTape = tapes.custom([] {
        std::vector<DamageType> types;
        for (const Actor &actor : pActors)
            if (actor.aiState == AttackingMelee)
                types.push_back(actor.monsterInfo.attack1Type);
        return types;
    });
    enterFirstMapFromNewGame(game);
    test.startTaping();

    for (int monster : {74, 115})
        game.spawnMonster(pParty->pos + Vec3f(0, 150, 0), static_cast<MonsterId>(monster), SPAWN_STATIONARY);
    game.tick(25); // The monsters walk up and strike.

    auto attacks = attackTape.flatten();
    EXPECT_CONTAINS(attacks, DAMAGE_MAGIC);
    EXPECT_CONTAINS(attacks, DAMAGE_EARTH); // MM6 Poison.
    EXPECT_LT(hpTape.delta(), 0);
}

GAME_TEST(MM6CombatHeadless, DISABLED_TrapDoorFiresOnlyWhenClicked) {
    // The t7 trapped door used to fire thousands of times a frame without being clicked and kill the party.
    // Run alone in a fresh MM6 headless process.
    auto hpTape = charTapes.hps();
    auto doorTape = tapes.doorState(1);
    enterFirstMapFromNewGame(game);
    enterMapAtShippedEntrance(game, "t7.blv");
    for (Character &character : pParty->pCharacters)
        character.health = 200; // A new party dies to the trap.
    test.startTaping();

    game.tick();
    game.teleportTo(engine->_currentLoadedMapId, Vec3f(-511, -774, 0), 270); // In front of the trapped door.
    game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_2); // The trap hits the current character.
    game.tick();
    game.pointMouseAtFace(814); // The door's near side.
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();

    EXPECT_EQ(hpTape, tape({200, 200, 200, 200}, {200, 150, 200, 200})); // One hit of the trap.
    EXPECT_EQ(doorTape, tape(DOOR_OPEN)); // The new party fails the disarm check, so the trap goes off and the door doesn't move.
}

GAME_TEST(MM6CombatHeadless, DISABLED_SciFiSparksTimerHitsParty) {
    // The sci-fi Sparks timer used to refuse its event spell and end the run.
    // Run alone in a fresh MM6 headless process.
    auto hpTape = charTapes.hps();
    auto totalHpTape = tapes.totalHp();
    auto conditionTape = charTapes.conditions();
    auto sparksTape = tapes.custom([] {
        return std::ranges::count(pSpriteObjects, SPRITE_SPELL_AIR_SPARKS, &SpriteObject::spriteId);
    });
    auto popsTape = tapes.custom([] {
        return std::ranges::count(pSpriteObjects, SPRITE_SPELL_AIR_SPARKS_POP, &SpriteObject::spriteId);
    });
    enterFirstMapFromNewGame(game);
    enterMapAtShippedEntrance(game, "sci-fi.blv");
    game.teleportTo(engine->_currentLoadedMapId, Vec3f(-5632, -4300, 394), 1536); // In the path of the timer's sparks.
    for (Character &character : pParty->pCharacters)
        character.health = 200; // A spark hits a new character harder than it can take.
    test.startTaping();

    game.tick(34); // The timer launches its sparks, and they fly into the party.

    EXPECT_EQ(sparksTape.max(), 7); // Master mastery spreads seven sparks.
    EXPECT_EQ(popsTape.max(), 3); // The middle three reach the party, the outer four fly past.
    EXPECT_EQ(totalHpTape, tape(800, 800 - 3 * 38)); // Level 100 hits as 36 plus 2.
    for (int hp : hpTape.back())
        EXPECT_EQ((200 - hp) % 38, 0) << hp; // Each spark hits one random character in full.
    EXPECT_EQ(conditionTape.frontBack(), tape({CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD},
                                              {CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD}));
}

GAME_TEST(MM6CombatHeadless, DISABLED_Cd1FireballTimerHitsWholeParty) {
    // The cd1 Fireball timer used to refuse its event spell and end the run.
    // Run alone in a fresh MM6 headless process.
    auto hpTape = charTapes.hps();
    auto conditionTape = charTapes.conditions();
    auto spritesTape = tapes.sprites();
    enterFirstMapFromNewGame(game);
    enterMapAtShippedEntrance(game, "cd1.blv");
    game.teleportTo(engine->_currentLoadedMapId, Vec3f(2400, 9373, -928), 0); // In the path of the timer's fireball.
    for (Character &character : pParty->pCharacters)
        character.health = 200; // A level 10 fireball can kill a new character.
    test.startTaping();

    game.tick(202); // The ten-minute timer launches its fireball, and it explodes on the party.

    auto sprites = spritesTape.flatten();
    EXPECT_CONTAINS(sprites, SPRITE_SPELL_FIRE_FIREBALL);
    EXPECT_CONTAINS(sprites, SPRITE_SPELL_FIRE_FIREBALL_IMPACT);
    ASSERT_EQ(hpTape.size(), 2);
    for (int i = 0; i < 4; i++) // The explosion hits every character.
        EXPECT_LT(hpTape.back()[i], 200) << i;
    EXPECT_EQ(conditionTape.frontBack(), tape({CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD},
                                              {CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD}));
}

GAME_TEST(MM6CombatHeadless, DISABLED_Cd2PoisonPlateHitsOneCharacter) {
    // A cd2 plate that casts Toxic Cloud at the party used to refuse its event spell and end the run.
    // Run alone in a fresh MM6 headless process.
    auto hpTape = charTapes.hps();
    auto conditionTape = charTapes.conditions();
    auto spritesTape = tapes.sprites();
    enterFirstMapFromNewGame(game);
    enterMapAtShippedEntrance(game, "cd2.blv");
    game.teleportTo(engine->_currentLoadedMapId, Vec3f(12700, -288, -230), 0); // Just before the plates.
    for (Character &character : pParty->pCharacters)
        character.health = 200; // A level 10 cloud can kill a new character.
    test.startTaping();

    game.pressKey(PlatformKey::KEY_UP);
    game.tick(2); // The party walks onto the plates.
    game.releaseKey(PlatformKey::KEY_UP);
    game.tick(13); // The cloud flies at the party from the wall.

    auto sprites = spritesTape.flatten();
    EXPECT_CONTAINS(sprites, SPRITE_SPELL_DARK_TOXIC_CLOUD);
    EXPECT_CONTAINS(sprites, impactSprite(SPRITE_SPELL_DARK_TOXIC_CLOUD));
    ASSERT_EQ(hpTape.size(), 2);
    EXPECT_EQ(std::ranges::count(hpTape.back(), 200), 3); // The cloud hits one character.
    EXPECT_EQ(conditionTape.frontBack(), tape({CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD},
                                              {CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD}));
}

GAME_TEST(MM6CombatHeadless, DISABLED_Cd2IceBoltPlateHitsParty) {
    // A cd2 plate that casts Ice Bolt at the party used to refuse its event spell and end the run.
    // Run alone in a fresh MM6 headless process.
    auto hpTape = tapes.totalHp();
    auto conditionTape = charTapes.conditions();
    auto boltsTape = tapes.custom([] {
        return std::ranges::count(pSpriteObjects, SPRITE_SPELL_WATER_RECHARGE_ITEM, &SpriteObject::spriteId);
    });
    auto spritesTape = tapes.sprites();
    enterFirstMapFromNewGame(game);
    enterMapAtShippedEntrance(game, "cd2.blv");
    game.teleportTo(engine->_currentLoadedMapId, Vec3f(11900, 312, 540), 0); // Just before a plate.
    test.startTaping();

    game.pressKey(PlatformKey::KEY_UP);
    game.tick(3); // The party walks onto the plate.
    game.releaseKey(PlatformKey::KEY_UP);
    game.tick(8); // Three bolts fly at the party from the far wall.

    EXPECT_EQ(boltsTape.max(), 3);
    EXPECT_CONTAINS(spritesTape.flatten(), impactSprite(SPRITE_SPELL_WATER_RECHARGE_ITEM));
    EXPECT_LT(hpTape.delta(), 0);
    EXPECT_EQ(conditionTape.frontBack(), tape({CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD},
                                              {CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD}));
}

GAME_TEST(MM6CombatHeadless, DISABLED_D18VentFireballsHurtNobody) {
    // The d18 timers summon fireballs without a caster, and their explosions used to crash the run.
    // Run alone in a fresh MM6 headless process.
    auto hpTape = tapes.totalHp();
    auto spritesTape = tapes.sprites();
    enterFirstMapFromNewGame(game);
    enterMapAtShippedEntrance(game, "d18.blv");
    game.teleportTo(engine->_currentLoadedMapId, Vec3f(512, -1152, -2044), 1536); // On a vent that a timer fires.
    Actor *dummy = game.spawnMonster(Vec3f(512, -1400, -2044), static_cast<MonsterId>(78), SPAWN_DUMMY | SPAWN_FRIENDLY); // A hostile one casts Fire Bolt at the party.
    auto dummyHpTape = actorTapes.hp(dummy->id);
    test.startTaping();

    game.tick(24); // The timers launch fireballs from the vents, and one explodes next to the monster.

    auto sprites = spritesTape.flatten();
    EXPECT_CONTAINS(sprites, SPRITE_SPELL_FIRE_FIREBALL);
    EXPECT_CONTAINS(sprites, SPRITE_SPELL_FIRE_FIREBALL_IMPACT);
    EXPECT_EQ(hpTape.size(), 1);
    EXPECT_EQ(dummyHpTape.size(), 1);
}

GAME_TEST(MM6CombatHeadless, DISABLED_D18VentFireballsKeepExploding) {
    // The trail particles of the d18 vents' fireballs used to run out after a few explosions and crash the run.
    // Run alone in a fresh MM6 headless process.
    auto explosionsTape = tapes.custom([] {
        return std::ranges::count(pSpriteObjects, SPRITE_SPELL_FIRE_FIREBALL_IMPACT, &SpriteObject::spriteId);
    });
    enterFirstMapFromNewGame(game);
    enterMapAtShippedEntrance(game, "d18.blv");
    test.startTaping();

    auto newExplosionCount = [&] {
        auto newExplosions = explosionsTape.adjacentDeltas().filter([](auto delta) { return delta > 0; });
        return std::ranges::fold_left(newExplosions, 0, std::plus());
    };
    game.tick(34);
    // Timer phase and impact travel time vary. Observe authored vents within a finite window rather than requiring
    // ten impacts in exactly 34 frames. At least 21 impacts generate at least 105 trail particles (5 to 10 per impact),
    // exercising the native 100-particle ring beyond its first wrap without modifying the particles or map timers.
    for (int frames = 34; frames < 128 && newExplosionCount() < 21; ++frames)
        game.tick(1);

    EXPECT_GE(newExplosionCount(), 10);
    EXPECT_GE(newExplosionCount(), 21);
}

GAME_TEST(MM6CombatHeadless, DISABLED_D08ArrowAndStaticChargePlateHitsParty) {
    // A d08 plate that casts Flame Arrow and Static Charge at the party used to refuse its event spells and end the run.
    // Run alone in a fresh MM6 headless process.
    auto hpTape = tapes.totalHp();
    auto conditionTape = charTapes.conditions();
    auto spritesTape = tapes.sprites();
    enterFirstMapFromNewGame(game);
    enterMapAtShippedEntrance(game, "d08.blv");
    game.teleportTo(engine->_currentLoadedMapId, Vec3f(-1450, 4416, 0), 180); // Just east of the plate.
    test.startTaping();

    game.pressKey(PlatformKey::KEY_UP);
    game.tick(3); // The party walks onto the plate.
    game.releaseKey(PlatformKey::KEY_UP);
    game.tick(5); // The beam and the charge fly in from two corridors.

    auto sprites = spritesTape.flatten();
    EXPECT_CONTAINS(sprites, SPRITE_SPELL_WATER_POISON_SPRAY); // Flame Arrow flies as Cold Beam.
    EXPECT_CONTAINS(sprites, impactSprite(SPRITE_SPELL_WATER_POISON_SPRAY));
    EXPECT_MISSES(sprites, SPRITE_SPELL_FIRE_FIRE_BOLT); // The MM6 Flame Arrow object.
    EXPECT_CONTAINS(sprites, SPRITE_SPELL_AIR_FEATHER_FALL); // The MM6 Static Charge object.
    EXPECT_CONTAINS(sprites, impactSprite(SPRITE_SPELL_AIR_FEATHER_FALL));
    EXPECT_LT(hpTape.delta(), 0);
    EXPECT_EQ(conditionTape.frontBack(), tape({CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD},
                                              {CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD}));
}

GAME_TEST(MM6CombatHeadless, DISABLED_D08MagicArrowPlateHitsParty) {
    // A d08 plate that casts Magic Arrow at the party used to refuse its event spell and end the run.
    // Run alone in a fresh MM6 headless process.
    auto hpTape = tapes.totalHp();
    auto conditionTape = charTapes.conditions();
    auto spritesTape = tapes.sprites();
    enterFirstMapFromNewGame(game);
    enterMapAtShippedEntrance(game, "d08.blv");
    game.teleportTo(engine->_currentLoadedMapId, Vec3f(768, -1150, 0), 270); // Just north of the plate.
    test.startTaping();

    game.pressKey(PlatformKey::KEY_UP);
    game.tick(3); // The party walks onto the plate.
    game.releaseKey(PlatformKey::KEY_UP);
    game.tick(); // The beam flies up from the far end of the plate.

    auto sprites = spritesTape.flatten();
    EXPECT_CONTAINS(sprites, SPRITE_SPELL_WATER_POISON_SPRAY); // Magic Arrow flies as Cold Beam.
    EXPECT_CONTAINS(sprites, impactSprite(SPRITE_SPELL_WATER_POISON_SPRAY));
    EXPECT_MISSES(sprites, SPRITE_SPELL_EARTH_SLOW); // The MM6 Magic Arrow object.
    EXPECT_LT(hpTape.delta(), 0);
    EXPECT_EQ(conditionTape.frontBack(), tape({CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD},
                                              {CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD}));
}

GAME_TEST(MM6CombatHeadless, DISABLED_D08MagicArrowTimerHitsParty) {
    // A d08 timer that casts Magic Arrow down a corridor used to refuse its event spell and end the run.
    // Run alone in a fresh MM6 headless process.
    auto hpTape = tapes.totalHp();
    auto conditionTape = charTapes.conditions();
    auto spritesTape = tapes.sprites();
    enterFirstMapFromNewGame(game);
    enterMapAtShippedEntrance(game, "d08.blv");
    game.teleportTo(engine->_currentLoadedMapId, Vec3f(-1024, 4096, 0), 0); // In the corridor the timer shoots down.
    test.startTaping();

    game.tick(63); // Three minutes in, the timer shoots a beam from each end of the corridor.

    auto sprites = spritesTape.flatten();
    EXPECT_CONTAINS(sprites, SPRITE_SPELL_WATER_POISON_SPRAY);
    EXPECT_CONTAINS(sprites, impactSprite(SPRITE_SPELL_WATER_POISON_SPRAY));
    EXPECT_LT(hpTape.delta(), 0);
    EXPECT_EQ(conditionTape.frontBack(), tape({CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD},
                                              {CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD}));
}

GAME_TEST(MM6CombatHeadless, DISABLED_D08RockBlastPlateHitsWholeParty) {
    // A d08 plate that casts Rock Blast at the party used to refuse its event spell and end the run.
    // Run alone in a fresh MM6 headless process.
    auto hpTape = charTapes.hps();
    auto conditionTape = charTapes.conditions();
    auto spritesTape = tapes.sprites();
    enterFirstMapFromNewGame(game);
    enterMapAtShippedEntrance(game, "d08.blv");
    game.teleportTo(engine->_currentLoadedMapId, Vec3f(1950, 1152, 0), 0); // Just west of the plate.
    for (Character &character : pParty->pCharacters)
        character.health = 200; // A level 8 Rock Blast can kill a new character.
    test.startTaping();

    game.pressKey(PlatformKey::KEY_UP);
    game.tick(3); // The party walks onto the plate.
    game.releaseKey(PlatformKey::KEY_UP);
    game.tick(); // The rock flies in from behind and explodes on the party.

    auto sprites = spritesTape.flatten();
    EXPECT_CONTAINS(sprites, SPRITE_SPELL_EARTH_ROCK_BLAST);
    EXPECT_CONTAINS(sprites, SPRITE_SPELL_EARTH_ROCK_BLAST_IMPACT);
    for (int i = 0; i < 4; i++) // The blast hits every character.
        EXPECT_LT(hpTape.back()[i], 200) << i;
    EXPECT_EQ(conditionTape.frontBack(), tape({CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD},
                                              {CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD}));
}

GAME_TEST(MM6CombatHeadless, DISABLED_D01DaisWizardEyeDoesNothing) {
    // The d01 dais that casts Wizard Eye used to refuse its event spell and end the run. The original cast does nothing.
    // Run alone in a fresh MM6 headless process.
    auto wizardEyeTape = tapes.custom([] { return pParty->pPartyBuffs[PARTY_BUFF_WIZARD_EYE].Active(); });
    auto eventDoneTape = tapes.custom([] { return MM6MapByteState(pIndoor->mm6DeltaBytes).compare(118, 1); }); // The event's run-once byte.
    auto hpTape = tapes.totalHp();
    enterFirstMapFromNewGame(game);
    enterMapAtShippedEntrance(game, "d01.blv");
    game.teleportTo(engine->_currentLoadedMapId, Vec3f(6450, 4832, 123), 0); // In front of the dais.
    test.startTaping();

    game.pointMouseAtFace(1281); // The pillar on top.
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();

    EXPECT_EQ(eventDoneTape, tape(false, true));
    EXPECT_EQ(wizardEyeTape, tape(false));
    EXPECT_EQ(hpTape.size(), 1);
}

GAME_TEST(MM6CombatHeadless, DISABLED_D04FaceCastsDayOfTheGods) {
    // A d04 face that casts Day of the Gods used to refuse its event spell and end the run.
    // Run alone in a fresh MM6 headless process.
    auto statusTape = tapes.statusBar();
    std::vector<TestMultiTape<int>> statTapes;
    for (Attribute stat : allStatAttributes())
        statTapes.push_back(charTapes.stats(stat));
    enterFirstMapFromNewGame(game);
    enterMapAtShippedEntrance(game, "d04.blv");
    game.teleportTo(engine->_currentLoadedMapId, Vec3f(0, 4672, -3490), 180); // In front of the face.
    test.startTaping();

    game.pointMouseAtFace(1456);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();

    EXPECT_CONTAINS(statusTape, "Magically Refreshing!");
    for (const TestMultiTape<int> &statTape : statTapes) {
        ASSERT_EQ(statTape.size(), 2);
        for (int i = 0; i < 4; i++)
            EXPECT_EQ(statTape.back()[i] - statTape.front()[i], 8) << i; // Normal at level 4 adds twice the level.
    }
}

GAME_TEST(MM6CombatHeadless, DISABLED_ZnwcDeskCastsDayOfTheGods) {
    // A znwc desk that casts Day of the Gods used to refuse its event spell and end the run.
    // Run alone in a fresh MM6 headless process.
    std::vector<TestMultiTape<int>> statTapes;
    for (Attribute stat : allStatAttributes())
        statTapes.push_back(charTapes.stats(stat));
    enterFirstMapFromNewGame(game);
    enterMapAtShippedEntrance(game, "znwc.blv");
    game.teleportTo(engine->_currentLoadedMapId, Vec3f(2850, -2704, 100), 180, -20); // Behind the desk.
    test.startTaping();

    game.pointMouseAtFace(1951);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();

    for (const TestMultiTape<int> &statTape : statTapes) {
        ASSERT_EQ(statTape.size(), 2);
        for (int i = 0; i < 4; i++)
            EXPECT_EQ(statTape.back()[i] - statTape.front()[i], 256) << i; // Master at level 64 adds four times the level.
    }
}

GAME_TEST(MM6CombatHeadless, DISABLED_Zddb08MuralBlessesParty) {
    // The zddb08 mural that casts Bless used to refuse its event spell and end the run.
    // Run alone in a fresh MM6 headless process.
    auto statusTape = tapes.statusBar();
    auto blessTape = charTapes.haveBuffs(CHARACTER_BUFF_BLESS);
    auto attackTape = charTapes.custom([](const Character &character) { return character.GetActualAttack(false); });
    enterFirstMapFromNewGame(game);
    enterMapAtShippedEntrance(game, "zddb08.blv");
    game.teleportTo(engine->_currentLoadedMapId, Vec3f(-1536, -3450, 0), 270); // In the mural room.
    test.startTaping();

    game.pointMouseAtFace(79);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();

    EXPECT_CONTAINS(statusTape, "You study the mural and get a good feeling inside.");
    EXPECT_EQ(blessTape, tape({false, false, false, false}, {true, true, true, true}));
    EXPECT_EQ(attackTape.size(), 1); // The original's event Bless has no power.
}

GAME_TEST(MM6CombatHeadless, DISABLED_D13MonolithCursesParty) {
    // The d13 monolith that casts Mass Curse used to refuse its event spell and end the run.
    // Run alone in a fresh MM6 headless process.
    auto statusTape = tapes.statusBar();
    auto conditionTape = charTapes.conditions();
    enterFirstMapFromNewGame(game);
    enterMapAtShippedEntrance(game, "d13.blv");
    game.teleportTo(engine->_currentLoadedMapId, Vec3f(-2496, -1250, 0), 90); // In front of the monolith.
    test.startTaping();

    game.pointMouseAtFace(506);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();

    EXPECT_CONTAINS(statusTape, "The monolith feels strange to the touch.");
    EXPECT_EQ(conditionTape, tape({CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD, CONDITION_GOOD},
                                  {CONDITION_CURSED, CONDITION_CURSED, CONDITION_CURSED, CONDITION_CURSED})); // The new party fails every save.
}


GAME_TEST(MM6TurnBased, NativeGreenGoblinFleesOnlyBelowFortyPercentUnlessAfraid) {
    // MM7's unconditional Wimp flee leaked into MM6 turn-based movement. This uses the shipped green Goblin's
    // unmodified monster row, enters turn-based mode through input, then checks its public movement decision seam.
    enterFirstMapFromNewGame(game);
    constexpr MonsterId greenGoblin = static_cast<MonsterId>(76);
    ASSERT_EQ(pMonsterStats->infos[greenGoblin].hp, 13);
    ASSERT_EQ(pMonsterStats->infos[greenGoblin].aiType, MONSTER_AI_WIMP);
    ASSERT_EQ(pMonsterStats->infos[greenGoblin].movementType, MONSTER_MOVEMENT_TYPE_MEDIUM);
    ASSERT_EQ(pMonsterStats->infos[greenGoblin].hostilityType, HOSTILITY_LONG);
    const Vec3f position = pParty->pos + Vec3f(1000, 0, 0);
    const int goblin = game.spawnMonster(position, greenGoblin)->id; // Native HP, AI, speed and movement; no dummy flags.
    ASSERT_EQ(pActors[goblin].hp, 13);
    ASSERT_GT(pActors[goblin].moveSpeed, 1);
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    ASSERT_TRUE(pParty->bTurnBasedModeOn);

    struct Case {
        int hp;
        bool alreadyFled;
        bool afraid;
        bool flees;
    };
    const Case cases[] = {
        {13, false, false, false},
        {6, false, false, false}, // 6 / 13 is above 40 percent.
        {5, false, false, true}, // 5 / 13 is below 40 percent.
        {5, true, false, false}, // A previous fleeing hit suppresses the ordinary morale escape.
        {13, false, true, true}, // Fear is independent of HP.
        {13, true, true, true}, // Fear precedes the ordinary ACTOR_FLEEING gate.
    };
    struct Result {
        bool moved;
        AIState state;
        TurnEngineAiAction action;
        Pid target;
        int hp;
    };
    std::vector<Result> results;
    game.runGameRoutine([&] {
        auto previousQueue = std::move(pTurnEngine->pQueue);
        for (const Case &c : cases) {
            Actor &actor = pActors[goblin];
            actor.pos = position;
            actor.hp = c.hp; // Explicit wounded boundary fixture; no attacks or stat bonuses are introduced.
            actor.aiState = Standing;
            actor.currentActionTime = 0_ticks;
            actor.currentActionLength = 0_ticks;
            actor.attributes &= ~ACTOR_FLEEING;
            if (c.alreadyFled)
                actor.attributes |= ACTOR_FLEEING;
            actor.buffs[ACTOR_BUFF_AFRAID].Reset();
            if (c.afraid)
                actor.buffs[ACTOR_BUFF_AFRAID].Apply(pParty->GetPlayingTime() + Duration::fromMinutes(1), MASTERY_NOVICE, 1, 0, 0);
            TurnBased_QueueElem entry;
            entry.uPackedID = Pid(OBJECT_Actor, goblin);
            pTurnEngine->pQueue = {entry};
            const bool moved = pTurnEngine->ActorMove(0);
            results.push_back({moved, actor.aiState, pTurnEngine->pQueue[0].AI_action_type,
                               ai_near_actors_targets_pid[goblin], actor.hp});
        }
        pActors[goblin].buffs[ACTOR_BUFF_AFRAID].Reset();
        pTurnEngine->pQueue = std::move(previousQueue);
    });
    ASSERT_EQ(results.size(), std::size(cases));
    for (std::size_t i = 0; i < std::size(cases); ++i) {
        const Case &c = cases[i];
        const Result &result = results[i];
        SCOPED_TRACE(fmt::format("hp={} alreadyFled={} afraid={}", c.hp, c.alreadyFled, c.afraid));
        EXPECT_TRUE(result.moved);
        EXPECT_EQ(result.target, Pid::character(0)); // The real target selector chose the party.
        EXPECT_EQ(result.hp, c.hp); // No damage, regeneration or healing occurred during the decision.
        EXPECT_EQ(result.state, c.flees ? Fleeing : Pursuing);
        EXPECT_EQ(result.action, c.flees ? TE_AI_FLEE : TE_AI_PURSUE);
    }
    for (int frame = 0; frame < 256 && !(pTurnEngine->turn_stage == TE_ATTACK && pTurnEngine->flags & TE_PLAYER_TURN); ++frame)
        game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    EXPECT_FALSE(pParty->bTurnBasedModeOn);
}

GAME_TEST(MM6TurnBased, NativeGreenGoblinAttacksBeforeTakingDamage) {
    enterFirstMapFromNewGame(game);
    const int goblin = game.spawnMonster(pParty->pos + Vec3f(0, 150, 0), static_cast<MonsterId>(76))->id;
    auto health = actorTapes.hp(goblin);
    auto state = actorTapes.aiState(goblin);
    test.startTaping();
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    ASSERT_TRUE(pParty->bTurnBasedModeOn);
    for (int frame = 0; frame < 512 && pActors[goblin].aiState != AttackingMelee; ++frame) {
        if (pTurnEngine->turn_stage == TE_ATTACK && pTurnEngine->flags & TE_PLAYER_TURN)
            game.pressAndReleaseKey(PlatformKey::KEY_B); // Pass every player action; never wound the goblin.
        game.tick();
    }
    EXPECT_CONTAINS(state, AttackingMelee);
    EXPECT_MISSES(state, Fleeing);
    EXPECT_EQ(health, tape(13));
    for (int frame = 0; frame < 256 && !(pTurnEngine->turn_stage == TE_ATTACK && pTurnEngine->flags & TE_PLAYER_TURN); ++frame)
        game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    EXPECT_FALSE(pParty->bTurnBasedModeOn);
}
