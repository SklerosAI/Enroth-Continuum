#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineCallObserver.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/MM6/MM6ChestMapLoadRoute.h"
#include "Engine/MM6/MM6CombatRules.h"
#include "Engine/MM6/MM6PlayerSpell.h"
#include "Engine/MM6/MM6ScopedNewGameSave.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/Monsters.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Party.h"
#include "Engine/SaveLoad.h"
#include "Engine/Spells/CastSpellInfo.h"
#include "Engine/Spells/MM6SpellRules.h"
#include "Engine/Spells/SpellEnumFunctions.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/mm7_data.h"

#include "Utility/Math/TrigLut.h"
#include "Utility/String/Format.h"

#include "GUI/GUIWindow.h"
#include "GUI/UI/UISpell.h"

#include "ScopedRollForTest.h"

static void completeEditableMM6Party() {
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

static void enterFirstMapFromNewGame(EngineController &game) {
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

static constexpr int KNIGHT = 0;
static constexpr int CLERIC = 1;
static constexpr int SORCERER = 2;
static constexpr int DRUID = 3;

static PlatformKey characterKey(int characterIndex) {
    return static_cast<PlatformKey>(std::to_underlying(PlatformKey::KEY_DIGIT_1) + characterIndex);
}

static void teachSpell(int characterIndex, SpellId spell, CombinedSkillValue value) {
    Character &character = pParty->pCharacters[characterIndex];
    character.pActiveSkills[skillForSpell(spell)] = value;
    character.bHaveSpell[spell] = true;
    character.mana = 100;
}

static void teachSorcerer(SpellId spell, CombinedSkillValue value) {
    teachSpell(SORCERER, spell, value);
}

static void selectInSpellbook(EngineController &game, SpellId spell, int caster = SORCERER) {
    game.pressAndReleaseKey(characterKey(caster));
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_C);
    game.tick();
    game.pressGuiButton(fmt::format("SpellBook_School{}", std::to_underlying(magicSchoolForSpell(spell))));
    game.tick();
    game.pressGuiButton(fmt::format("SpellBook_Spell{}", spellIndexInMagicSchool(spell)));
    game.tick();
}

static void castFromSpellbook(EngineController &game, SpellId spell, int caster = SORCERER) {
    selectInSpellbook(game, spell, caster);
    game.pressGuiButton(fmt::format("SpellBook_Spell{}", spellIndexInMagicSchool(spell))); // A second click casts it.
    game.tick(2); // The book closes, the spell takes effect or opens the target picker on the next frame.
}

static MonsterId sturdyMonster() {
    for (MonsterId id = static_cast<MonsterId>(1); std::to_underlying(id) < pMonsterStats->infos.size(); id = static_cast<MonsterId>(std::to_underlying(id) + 1))
        if (pMonsterStats->infos[id].hp >= 100 && pMonsterStats->infos[id].ac <= 20)
            return id;
    throw std::runtime_error("MM6 has no monster with 100 hit points and armor class 20 or less");
}

// A spell takes effect before its frame advances the game clock, so the tape counts a buff's time from the previous
// frame.
static TestTape<Duration> buffDurationTape(CommonTapeRecorder &tapes, std::function<const SpellBuff &()> buff) {
    return tapes.custom([buff = std::move(buff), frameStart = Time()]() mutable {
        const Duration result = buff().Active() ? buff().expireTime - frameStart : Duration();
        frameStart = pParty->GetPlayingTime();
        return result;
    });
}

static Vec3f aheadOfParty(float distance, float sideways = 0) {
    const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    const Vec3f left(-ahead.y, ahead.x, 0);
    return pParty->pos + ahead * distance + left * sideways;
}

static int spawnDummyAhead(EngineController &game, float distance, float sideways = 0) {
    return game.spawnMonster(aheadOfParty(distance, sideways), sturdyMonster(), SPAWN_DUMMY)->id;
}

static TestTape<int> objectCountTape(CommonTapeRecorder &tapes, int objectId) {
    return tapes.custom([objectId] {
        int result = 0;
        for (const SpriteObject &sprite : pSpriteObjects)
            if (sprite.uObjectDescID != 0 && std::to_underlying(sprite.spriteId) == objectId)
                result++;
        return result;
    });
}

static int fireballSprites() {
    // Fireballs flying or bursting on the map.
    return std::ranges::count_if(pSpriteObjects, [](const SpriteObject &object) {
        return object.uObjectDescID != 0 && (std::to_underlying(object.spriteId) == 1050 || std::to_underlying(object.spriteId) == 1051);
    });
}

static AccessibleVector<int> fireballBurstHeights() {
    // How high the bursting Fireballs on the map are, rounded.
    AccessibleVector<int> result;
    for (const SpriteObject &object : pSpriteObjects)
        if (object.uObjectDescID != 0 && std::to_underlying(object.spriteId) == 1051)
            result.push_back(std::lround(object.vPosition.z));
    return result;
}

static void enterGoblinwatch(EngineController &game) {
    game.teleportTo(pMapTable->GetMapInfo("oute3.odm"), Vec3f(-21456, -286, 193), 90); // In front of the dungeon door, facing it.
    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(516, 327)); // Yes.
    game.tick();
    game.skipLoadingScreen();
    game.tick();
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("d02.blv"));
}

GAME_TEST(MM6ElementalSpells, Bolts) {
    // Incinerate, Implosion, Cold Beam, Acid Burst, Deadly Swarm, Blades and Mass Distortion were turned down as not
    // available.
    struct Bolt {
        SpellId spell;
        int objectId;
        int minDamage;
        int maxDamage;
    };
    const std::vector<Bolt> bolts = {
        {mm6::SPELL_INCINERATE, 1100, 25, 165},
        {mm6::SPELL_IMPLOSION, 2080, 20, 110},
        {mm6::SPELL_COLD_BEAM, 3010, 2, 6},
        {mm6::SPELL_ACID_BURST, 3070, 9, 89},
        {mm6::SPELL_DEADLY_SWARM, 4030, 15, 35},
        {mm6::SPELL_BLADES, 4050, 10, 50},
        {mm6::SPELL_MASS_DISTORTION, 4100, 0, 0}, // 45 percent of the monster's hit points, checked below.
    };
    for (const Bolt &bolt : bolts) {
        SCOPED_TRACE(fmt::format("spell={}", std::to_underlying(bolt.spell)));
        test.prepareForNextTest();
        enterFirstMapFromNewGame(game);
        teachSorcerer(bolt.spell, CombinedSkillValue(10, MASTERY_NOVICE));
        const int monster = spawnDummyAhead(game, 1000);
        auto hpTape = actorTapes.hp(monster);
        auto mpTape = charTapes.mp(SORCERER);
        auto spritesTape = tapes.sprites();
        auto screenTape = tapes.screen();
        test.startTaping();

        castFromSpellbook(game, bolt.spell);
        for (int frame = 0; frame < 20 && hpTape.size() == 1; frame++)
            game.tick(); // The spell flies to the monster.

        EXPECT_EQ(screenTape, tape(SCREEN_GAME, SCREEN_SPELL_BOOK, SCREEN_GAME));
        EXPECT_LT(mpTape.back(), mpTape.front());
        EXPECT_CONTAINS(spritesTape.flatten(), static_cast<SpriteId>(bolt.objectId));
        ASSERT_EQ(hpTape.size(), 2);
        if (bolt.spell == mm6::SPELL_MASS_DISTORTION) {
            EXPECT_EQ(hpTape.front() - hpTape.back(), hpTape.front() * 45 / 100);
        } else {
            EXPECT_GE(hpTape.front() - hpTape.back(), bolt.minDamage);
            EXPECT_LE(hpTape.front() - hpTape.back(), bolt.maxDamage);
        }
    }
}

GAME_TEST(MM6ElementalSpells, Fireball) {
    // Fireball was turned down as not available. It explodes on its target and burns the monster next to it too, and
    // the party when it stands in the blast.
    for (bool pointBlank : {false, true}) {
        SCOPED_TRACE(fmt::format("pointBlank={}", pointBlank));
        test.prepareForNextTest();
        enterFirstMapFromNewGame(game);
        teachSorcerer(mm6::SPELL_FIREBALL, CombinedSkillValue(10, MASTERY_NOVICE));
        const float distance = pointBlank ? 300 : 1500;
        const int target = spawnDummyAhead(game, distance);
        const int bystander = spawnDummyAhead(game, distance + 150, 250);
        const int farAway = spawnDummyAhead(game, distance + 1500);
        auto targetHpTape = actorTapes.hp(target);
        auto bystanderHpTape = actorTapes.hp(bystander);
        auto farAwayHpTape = actorTapes.hp(farAway);
        auto partyHpTape = tapes.totalHp();
        auto spritesTape = tapes.sprites();
        test.startTaping();

        castFromSpellbook(game, mm6::SPELL_FIREBALL);
        for (int frame = 0; frame < 30 && targetHpTape.size() == 1; frame++)
            game.tick(); // The fireball flies to the monster.

        EXPECT_CONTAINS(spritesTape.flatten(), static_cast<SpriteId>(1051));
        for (const TestTape<int> *hpTape : {&targetHpTape, &bystanderHpTape}) {
            ASSERT_EQ(hpTape->size(), 2);
            EXPECT_GE(hpTape->front() - hpTape->back(), 10);
            EXPECT_LE(hpTape->front() - hpTape->back(), 60);
        }
        EXPECT_EQ(farAwayHpTape.size(), 1);
        EXPECT_EQ(partyHpTape.size() == 2, pointBlank);
    }
}

GAME_TEST(MM6ElementalSpells, FireballBurstingOnTheFloorHurtsThePartyAndAMonsterBehindIt) {
    // A Fireball that burst on the floor hurt nobody, the floor hid the burst. The party looks down in a Goblinwatch
    // room and casts one onto the floor in front of it, with a monster standing behind it.
    enterFirstMapFromNewGame(game);
    teachSorcerer(mm6::SPELL_FIREBALL, CombinedSkillValue(10, MASTERY_NOVICE));
    enterGoblinwatch(game);
    for (Actor &actor : pActors)
        actor.aiState = Disabled; // The goblins stay out of it.
    for (Character &character : pParty->pCharacters)
        character.health = 200; // Health fixture, the party lives through its own Fireball.
    game.teleportTo(engine->_currentLoadedMapId, Vec3f(16700, -18900, 753), 180); // In the room past the stairs, facing west across it.
    const int monster = game.spawnMonster(Vec3f(16880, -18900, 753), sturdyMonster(), SPAWN_DUMMY)->id; // Out of sight, so not the target.

    auto burstTape = tapes.custom([] { return fireballBurstHeights(); });
    auto partyHpTape = tapes.totalHp();
    auto monsterHpTape = actorTapes.hp(monster);
    test.startTaping();
    game.pressKey(PlatformKey::KEY_DELETE); // Look down.
    game.tick(10);
    game.releaseKey(PlatformKey::KEY_DELETE);
    castFromSpellbook(game, mm6::SPELL_FIREBALL);
    for (int frame = 0; frame < 30 && fireballSprites() > 0; ++frame)
        game.tick(); // The Fireball flies down to the floor and bursts.
    test.stopTaping();

    EXPECT_CONTAINS(burstTape, tape(752)); // On the floor.
    EXPECT_LT(partyHpTape.back(), partyHpTape.front());
    EXPECT_LT(monsterHpTape.back(), monsterHpTape.front());
}

GAME_TEST(MM6ElementalSpells, FireBlastAndPoisonSpray) {
    // Fire Blast and Poison Spray were turned down as not available. Fire Blast shoots 3, 5 or 7 streaks by mastery and
    // Poison Spray 1, 3 or 5.
    for (SpellId spell : {mm6::SPELL_FIRE_BLAST, mm6::SPELL_POISON_SPRAY}) {
        for (Mastery mastery : {MASTERY_NOVICE, MASTERY_EXPERT, MASTERY_MASTER}) {
            SCOPED_TRACE(fmt::format("spell={} mastery={}", std::to_underlying(spell), std::to_underlying(mastery)));
            test.prepareForNextTest();
            enterFirstMapFromNewGame(game);
            teachSorcerer(spell, CombinedSkillValue(10, mastery));
            const int monster = spawnDummyAhead(game, 1500);
            auto hpTape = actorTapes.hp(monster);
            auto shotsTape = objectCountTape(tapes, spell == mm6::SPELL_FIRE_BLAST ? 1070 : 3030);
            auto mpTape = charTapes.mp(SORCERER);
            test.startTaping();

            castFromSpellbook(game, spell);
            for (int frame = 0; frame < 20 && hpTape.size() == 1; frame++)
                game.tick(); // The middle shot flies to the monster.

            const int rank = std::to_underlying(mastery);
            EXPECT_EQ(shotsTape.max(), spell == mm6::SPELL_FIRE_BLAST ? 2 * rank + 1 : 2 * rank - 1);
            EXPECT_LT(mpTape.back(), mpTape.front());
            ASSERT_EQ(hpTape.size(), 2);
            EXPECT_GE(hpTape.front() - hpTape.back(), spell == mm6::SPELL_FIRE_BLAST ? 14 : 12);
            EXPECT_LE(hpTape.front() - hpTape.back(), spell == mm6::SPELL_FIRE_BLAST ? 34 : 22);
        }
    }
}

GAME_TEST(MM6ElementalSpells, RingOfFire) {
    // Ring of Fire was turned down as not available. It burns every monster within 512 units for 6 plus the skill, and
    // within 1024 from Expert on.
    for (Mastery mastery : {MASTERY_NOVICE, MASTERY_EXPERT}) {
        SCOPED_TRACE(fmt::format("mastery={}", std::to_underlying(mastery)));
        test.prepareForNextTest();
        enterFirstMapFromNewGame(game);
        teachSorcerer(mm6::SPELL_RING_OF_FIRE, CombinedSkillValue(10, mastery));
        const int nearMonster = spawnDummyAhead(game, 400);
        const int behindMonster = spawnDummyAhead(game, -400);
        const int farMonster = spawnDummyAhead(game, 800);
        const int outsideMonster = spawnDummyAhead(game, 1300);
        auto hpTape = actorTapes.hps({nearMonster, behindMonster, farMonster, outsideMonster});
        auto partyHpTape = tapes.totalHp();
        auto mpTape = charTapes.mp(SORCERER);
        test.startTaping();

        castFromSpellbook(game, mm6::SPELL_RING_OF_FIRE);

        const int farDamage = mastery == MASTERY_NOVICE ? 0 : 16;
        ASSERT_EQ(hpTape.size(), 2);
        EXPECT_EQ(hpTape.front()[0] - hpTape.back()[0], 16);
        EXPECT_EQ(hpTape.front()[1] - hpTape.back()[1], 16);
        EXPECT_EQ(hpTape.front()[2] - hpTape.back()[2], farDamage);
        EXPECT_EQ(hpTape.front()[3] - hpTape.back()[3], 0);
        EXPECT_EQ(partyHpTape.size(), 1);
        EXPECT_EQ(mpTape.delta(), -10);
    }
}

GAME_TEST(MM6ElementalSpells, MeteorShowerAndStarburst) {
    // Meteor Shower and Starburst were turned down as not available. They drop 8, 12 or 16 rocks or stars around the
    // monster the party faces, each explosion deals 8 or 20 plus the skill.
    for (SpellId spell : {mm6::SPELL_METEOR_SHOWER, mm6::SPELL_STARBURST}) {
        for (Mastery mastery : {MASTERY_NOVICE, MASTERY_MASTER}) {
            SCOPED_TRACE(fmt::format("spell={} mastery={}", std::to_underlying(spell), std::to_underlying(mastery)));
            test.prepareForNextTest();
            enterFirstMapFromNewGame(game);
            teachSorcerer(spell, CombinedSkillValue(10, mastery));
            const int monster = spawnDummyAhead(game, 2500);
            pActors[monster].hp = 1000; // Enough to stand through every rock.
            auto hpTape = actorTapes.hp(monster);
            auto fallingTape = objectCountTape(tapes, spell == mm6::SPELL_METEOR_SHOWER ? 1080 : 2100);
            auto explosionsTape = objectCountTape(tapes, spell == mm6::SPELL_METEOR_SHOWER ? 1081 : 2101);
            auto mpTape = charTapes.mp(SORCERER);
            test.startTaping();

            castFromSpellbook(game, spell);
            for (int frame = 0; frame < 100 && (fallingTape.back() > 0 || explosionsTape.back() > 0); frame++)
                game.tick(); // The rocks fall and burn out.

            const int hitDamage = (spell == mm6::SPELL_METEOR_SHOWER ? 8 : 20) + 10;
            EXPECT_EQ(fallingTape.max(), mastery == MASTERY_NOVICE ? 8 : 16);
            EXPECT_GT(explosionsTape.max(), 0);
            EXPECT_LT(mpTape.back(), mpTape.front());
            EXPECT_LT(hpTape.back(), hpTape.front());
            EXPECT_EQ((hpTape.front() - hpTape.back()) % hitDamage, 0);
        }
    }
}

GAME_TEST(MM6ElementalSpells, StarburstRangeLimit) {
    // With fix_starburst Starburst falls 2048 units ahead of the party when its monster is farther than 5120 units, as
    // the GrayFace patch has it. MM6 drops the stars on the monster at any distance.
    for (bool fix : {true, false}) {
        SCOPED_TRACE(fmt::format("fix={}", fix));
        test.prepareForNextTest();
        engine->config->gameplay.FixStarburst.setValue(fix);
        enterFirstMapFromNewGame(game);
        teachSorcerer(mm6::SPELL_STARBURST, CombinedSkillValue(10, MASTERY_NOVICE));
        game.teleportTo(engine->_currentLoadedMapId, pParty->pos, 281); // Nothing stands between the party and the monster.
        const int monster = spawnDummyAhead(game, 4800, 1900);
        pActors[monster].hp = 1000; // Enough to stand through every star.
        const Vec3f ahead = aheadOfParty(2048);
        ASSERT_GT((pActors[monster].pos - pParty->pos).length(), 5120);
        auto hpTape = actorTapes.hp(monster);
        auto starsTape = tapes.custom([monster, ahead] {
            std::vector<std::pair<bool, bool>> result; // Whether each falling star is over the monster, or 2048 units ahead.
            for (const SpriteObject &sprite : pSpriteObjects) {
                if (sprite.uObjectDescID == 0 || std::to_underlying(sprite.spriteId) != 2100)
                    continue;
                result.emplace_back((sprite.vPosition.xy() - pActors[monster].pos.xy()).length() < 1600, (sprite.vPosition.xy() - ahead.xy()).length() < 1600);
            }
            return result;
        });
        auto explosionsTape = objectCountTape(tapes, 2101);
        auto mpTape = charTapes.mp(SORCERER);
        game.tick(); // The monster shows up on screen.
        test.startTaping();

        selectInSpellbook(game, mm6::SPELL_STARBURST);
        game.pressGuiButton("SpellBook_SetQuickSpell");
        game.tick();
        game.pointMouseAtActor(monster);
        game.pressAndReleaseKey(PlatformKey::KEY_S);
        for (int frame = 0; frame < 10 && starsTape.back().empty(); frame++)
            game.tick(); // The sorcerer casts.
        for (int frame = 0; frame < 100 && (!starsTape.back().empty() || explosionsTape.back() > 0); frame++)
            game.tick(); // The stars fall and burn out.

        const auto stars = starsTape.flatten();
        ASSERT_FALSE(stars.empty());
        EXPECT_TRUE(std::ranges::all_of(stars, [fix](const std::pair<bool, bool> &star) { return star == std::pair(!fix, fix); }));
        EXPECT_LT(mpTape.back(), mpTape.front());
        if (fix)
            EXPECT_EQ(hpTape.size(), 1);
        else
            EXPECT_LT(hpTape.back(), hpTape.front());
    }
}

GAME_TEST(MM6ElementalSpells, IceBlast) {
    // Ice Blast was turned down as not available. The ball bursts into seven shards where it lands, and a shard deals
    // 12 plus 1 or 2 per skill point. Three of the seven hit the monster the ball landed on at once.
    enterFirstMapFromNewGame(game);
    teachSorcerer(mm6::SPELL_ICE_BLAST, CombinedSkillValue(10, MASTERY_NOVICE));
    const int monster = spawnDummyAhead(game, 800);
    auto hpTape = actorTapes.hp(monster);
    auto ballTape = objectCountTape(tapes, 3090);
    auto shardsTape = objectCountTape(tapes, 3092);
    auto mpTape = charTapes.mp(SORCERER);
    test.startTaping();

    castFromSpellbook(game, mm6::SPELL_ICE_BLAST);
    for (int frame = 0; frame < 30 && shardsTape.max() == 0; frame++)
        game.tick(); // The ball flies to the monster.
    game.tick(10); // The shards scatter.

    EXPECT_EQ(ballTape.max(), 1);
    EXPECT_EQ(shardsTape.max(), 4);
    EXPECT_EQ(mpTape.delta(), -25);
    ASSERT_EQ(hpTape.size(), 2);
    EXPECT_LE(hpTape.delta(), -3 * 22);
    EXPECT_GE(hpTape.delta(), -3 * 32);
}

GAME_TEST(MM6ElementalSpells, RockBlastAndDeathBlossom) {
    // Rock Blast and Death Blossom were turned down as not available. The rock explodes on the first creature it rolls
    // into for 1 to 8 per skill point, the blossom where it lands for 20 plus the skill.
    for (SpellId spell : {mm6::SPELL_ROCK_BLAST, mm6::SPELL_DEATH_BLOSSOM}) {
        SCOPED_TRACE(fmt::format("spell={}", std::to_underlying(spell)));
        test.prepareForNextTest();
        enterFirstMapFromNewGame(game);
        teachSorcerer(spell, CombinedSkillValue(10, MASTERY_NOVICE));
        const int monster = spawnDummyAhead(game, spell == mm6::SPELL_ROCK_BLAST ? 600 : 3500); // The blossom comes down 3500 units ahead.
        const int objectId = spell == mm6::SPELL_ROCK_BLAST ? 4070 : 4090;
        auto hpTape = actorTapes.hp(monster);
        auto flyingTape = objectCountTape(tapes, objectId);
        auto explosionTape = objectCountTape(tapes, objectId + 1);
        auto mpTape = charTapes.mp(SORCERER);
        test.startTaping();

        castFromSpellbook(game, spell);
        for (int frame = 0; frame < 200 && hpTape.size() == 1; frame++)
            game.tick(); // The stone flies and explodes.

        EXPECT_EQ(flyingTape.max(), 1);
        EXPECT_EQ(explosionTape.max(), 1);
        EXPECT_LT(mpTape.back(), mpTape.front());
        ASSERT_EQ(hpTape.size(), 2);
        if (spell == mm6::SPELL_ROCK_BLAST) {
            EXPECT_LE(hpTape.delta(), -10);
            EXPECT_GE(hpTape.delta(), -80);
        } else {
            EXPECT_EQ(hpTape.delta(), -30);
        }
    }
}

GAME_TEST(MM6ElementalSpells, RockBlastLeavesFromTheCastersPortrait) {
    // Rock Blast rolled off from the portrait left of its caster's, and from the middle of the party for the first
    // character.
    auto rocksTape = tapes.custom([] {
        // Who threw each flying rock, and how far left of the party it flies.
        std::vector<std::pair<int, int>> result;
        const Vec3f left(-TrigLUT.sin(pParty->_viewYaw), TrigLUT.cos(pParty->_viewYaw), 0);
        for (const SpriteObject &sprite : pSpriteObjects)
            if (sprite.uObjectDescID != 0 && std::to_underlying(sprite.spriteId) == 4070)
                result.emplace_back(sprite.spell_caster_pid.id(), std::lround(dot(sprite.vPosition - pParty->pos, left)));
        return result;
    });
    enterFirstMapFromNewGame(game);
    for (int caster : {KNIGHT, CLERIC, SORCERER, DRUID})
        teachSpell(caster, mm6::SPELL_ROCK_BLAST, CombinedSkillValue(1, MASTERY_NOVICE));
    test.startTaping();

    for (int caster : {KNIGHT, CLERIC, SORCERER, DRUID})
        castFromSpellbook(game, mm6::SPELL_ROCK_BLAST, caster);

    // The portraits sit 24 and 8 units to either side of the party's middle, the rock keeps its offset as it rolls ahead.
    const auto rocks = rocksTape.flatten();
    for (auto [caster, left] : {std::pair(KNIGHT, 24), std::pair(CLERIC, 8), std::pair(SORCERER, -8), std::pair(DRUID, -24)}) {
        SCOPED_TRACE(fmt::format("caster={}", caster));
        const auto thrown = rocks.filter([caster](const std::pair<int, int> &rock) { return rock.first == caster; });
        ASSERT_GT(thrown.size(), 0);
        EXPECT_EQ(thrown.front().second, left);
    }
}

GAME_TEST(MM6ElementalSpells, StunAndTurnToStone) {
    // Stun and Turn to Stone were turned down as not available. Stun adds to a monster's recovery without hurting it. Turn to Stone petrifies it for 5 minutes per skill point.
    for (SpellId spell : {mm6::SPELL_STUN, mm6::SPELL_TURN_TO_STONE}) {
        SCOPED_TRACE(fmt::format("spell={}", std::to_underlying(spell)));
        test.prepareForNextTest();
        enterFirstMapFromNewGame(game);
        teachSorcerer(spell, CombinedSkillValue(10, MASTERY_NOVICE));
        const int monster = spawnDummyAhead(game, 1000);
        auto hpTape = actorTapes.hp(monster);
        auto stonedTape = actorTapes.hasBuff(monster, ACTOR_BUFF_STONED);
        auto stoneLeftTape = buffDurationTape(tapes, [monster]() -> const SpellBuff & { return pActors[monster].buffs[ACTOR_BUFF_STONED]; });
        auto recoveryTape = actorTapes.custom(monster, [](const Actor &actor) { return actor.monsterInfo.recoveryTime.ticks(); });
        auto impactTape = objectCountTape(tapes, spell == mm6::SPELL_STUN ? 4001 : 4081);
        auto mpTape = charTapes.mp(SORCERER);
        test.startTaping();

        castFromSpellbook(game, spell);
        for (int frame = 0; frame < 20 && impactTape.max() == 0; frame++)
            game.tick(); // The spell flies to the monster.

        EXPECT_EQ(impactTape.max(), 1);
        EXPECT_EQ(hpTape.size(), 1);
        EXPECT_LT(mpTape.back(), mpTape.front());
        if (spell == mm6::SPELL_STUN) {
            EXPECT_GT(recoveryTape.adjacentDeltas().max(), 0);
            EXPECT_EQ(stonedTape, tape(false));
        } else {
            EXPECT_EQ(stonedTape, tape(false, true));
            EXPECT_GE(stoneLeftTape.max(), Duration::fromMinutes(50)); // The object lands partway through its frame.
            EXPECT_LT(stoneLeftTape.max(), Duration::fromMinutes(51));
        }
    }
}

GAME_TEST(MM6ElementalSpells, StunThrowsMonsterBack) {
    // A monster that fails its save against Stun is thrown back along the spell's path and slides to a stop. A walking
    // monster's stride sets its speed every frame in MM6 too, so the test's monster holds its ground.
    enterFirstMapFromNewGame(game);
    teachSorcerer(mm6::SPELL_STUN, CombinedSkillValue(10, MASTERY_NOVICE));
    Actor *guard = game.spawnMonster(aheadOfParty(1000), sturdyMonster(), SPAWN_NO_RESISTANCES | SPAWN_LEVEL_1);
    guard->monsterInfo.movementType = MONSTER_MOVEMENT_TYPE_STATIONARY;
    const int monster = guard->id;
    auto distanceTape = actorTapes.custom(monster, [](const Actor &actor) { return std::lround((actor.pos.xy() - pParty->pos.xy()).length()); });
    auto recoveryTape = actorTapes.custom(monster, [](const Actor &actor) { return actor.monsterInfo.recoveryTime.ticks(); });
    auto impactTape = objectCountTape(tapes, 4001);
    test.startTaping();

    castFromSpellbook(game, mm6::SPELL_STUN);
    for (int frame = 0; frame < 20 && impactTape.max() == 0; frame++)
        game.tick(); // The spell flies to the monster.
    game.tick(20); // The monster slides back.

    ASSERT_GT(recoveryTape.adjacentDeltas().max(), 0); // It failed its save.
    EXPECT_GT(distanceTape.back(), distanceTape.front() + 100);
    EXPECT_EQ(distanceTape.max(), distanceTape.back());
}

GAME_TEST(MM6ElementalSpells, CharacterBuffs) {
    // Haste, Shield and Stone Skin were turned down as not available. Below Expert each lands on the character the
    // player picks, from Expert on it covers the party. Haste skips a weak character.
    struct BuffSpell {
        SpellId spell;
        CharacterBuff buff;
        int power;
        Duration duration; // At skill 4.
    };
    const std::vector<BuffSpell> spells = {
        {mm6::SPELL_HASTE, CHARACTER_BUFF_HASTE, 0, Duration::fromMinutes(68)},
        {mm6::SPELL_SHIELD, CHARACTER_BUFF_SHIELD, 0, Duration::fromMinutes(84)},
        {mm6::SPELL_STONE_SKIN, CHARACTER_BUFF_STONESKIN, 9, Duration::fromMinutes(84)},
    };
    for (const BuffSpell &buffSpell : spells) {
        for (Mastery mastery : {MASTERY_NOVICE, MASTERY_EXPERT}) {
            SCOPED_TRACE(fmt::format("spell={} mastery={}", std::to_underlying(buffSpell.spell), std::to_underlying(mastery)));
            test.prepareForNextTest();
            const CharacterBuff buff = buffSpell.buff;
            auto buffsTape = charTapes.custom([buff](const Character &character) { return character.pCharacterBuffs[buff].Active(); });
            auto timeLeftTape = buffDurationTape(tapes, [buff]() -> const SpellBuff & { return pParty->pCharacters[KNIGHT].pCharacterBuffs[buff]; });
            auto powerTape = charTapes.custom(KNIGHT, [buff](const Character &character) { return character.pCharacterBuffs[buff].power; });
            auto acTape = charTapes.ac(KNIGHT);
            auto mpTape = charTapes.mp(SORCERER);
            enterFirstMapFromNewGame(game);
            teachSorcerer(buffSpell.spell, CombinedSkillValue(4, mastery));
            pParty->pCharacters[DRUID].conditions.set(CONDITION_WEAK, pParty->GetPlayingTime());
            test.startTaping();

            castFromSpellbook(game, buffSpell.spell);
            if (mastery == MASTERY_NOVICE) {
                game.pressAndReleaseKey(characterKey(KNIGHT));
                game.tick();
            }

            const bool druid = mastery == MASTERY_EXPERT && buff != CHARACTER_BUFF_HASTE;
            EXPECT_EQ(buffsTape.back(), (AccessibleVector<bool>{true, mastery == MASTERY_EXPERT, mastery == MASTERY_EXPERT, druid}));
            EXPECT_EQ(timeLeftTape.max(), buffSpell.duration);
            EXPECT_EQ(powerTape.back(), buffSpell.power);
            EXPECT_EQ(acTape.delta(), buffSpell.power);
            EXPECT_LT(mpTape.back(), mpTape.front());
        }
    }
}

GAME_TEST(MM6ElementalSpells, AwakenWindow) {
    // Awaken was turned down as not available. At Expert it wakes a character who has slept for less than an hour per
    // skill point, as its description says. MM6.exe allows 3 hours, which fix_condition_spells turns off.
    for (bool fix : {true, false}) {
        SCOPED_TRACE(fmt::format("fix={}", fix));
        test.prepareForNextTest();
        engine->config->gameplay.FixConditionSpells.setValue(fix);
        auto knightTape = charTapes.condition(KNIGHT);
        auto clericTape = charTapes.condition(CLERIC);
        auto mpTape = charTapes.mp(SORCERER);
        enterFirstMapFromNewGame(game);
        teachSorcerer(mm6::SPELL_AWAKEN, CombinedSkillValue(1, MASTERY_EXPERT));
        pParty->pCharacters[KNIGHT].conditions.set(CONDITION_SLEEP, pParty->GetPlayingTime() - Duration::fromHours(2));
        pParty->pCharacters[CLERIC].conditions.set(CONDITION_SLEEP, pParty->GetPlayingTime() - Duration::fromMinutes(30));
        test.startTaping();

        castFromSpellbook(game, mm6::SPELL_AWAKEN);

        EXPECT_EQ(mpTape.delta(), -1);
        EXPECT_EQ(knightTape, fix ? tape(CONDITION_SLEEP) : tape(CONDITION_SLEEP, CONDITION_GOOD));
        EXPECT_EQ(clericTape, tape(CONDITION_SLEEP, CONDITION_GOOD));
    }
}

GAME_TEST(MM6ElementalSpells, StoneToFlesh) {
    // Stone to Flesh was turned down as not available. At Normal it frees a character who was turned to stone less
    // than 3 minutes per skill point ago.
    for (int minutesAgo : {2, 4}) {
        SCOPED_TRACE(fmt::format("minutesAgo={}", minutesAgo));
        test.prepareForNextTest();
        auto conditionTape = charTapes.condition(KNIGHT);
        auto mpTape = charTapes.mp(SORCERER);
        enterFirstMapFromNewGame(game);
        teachSorcerer(mm6::SPELL_STONE_TO_FLESH, CombinedSkillValue(1, MASTERY_NOVICE));
        pParty->pCharacters[KNIGHT].conditions.set(CONDITION_PETRIFIED, pParty->GetPlayingTime() - Duration::fromMinutes(minutesAgo));
        test.startTaping();

        castFromSpellbook(game, mm6::SPELL_STONE_TO_FLESH);
        game.pressAndReleaseKey(characterKey(KNIGHT));
        game.tick();

        EXPECT_EQ(mpTape.delta(), -10);
        EXPECT_EQ(conditionTape, minutesAgo == 2 ? tape(CONDITION_PETRIFIED, CONDITION_GOOD) : tape(CONDITION_PETRIFIED));
    }
}

GAME_TEST(MM6ElementalSpells, IndoorAndOutdoorSpells) {
    // Inferno was turned down as not available. It burns every monster in sight for 12 plus the skill, indoors only.
    // Meteor Shower, Starburst and Death Blossom work outdoors only. A cast in the wrong place says why and costs
    // nothing.
    enterFirstMapFromNewGame(game);
    for (SpellId spell : {mm6::SPELL_INFERNO, mm6::SPELL_METEOR_SHOWER, mm6::SPELL_STARBURST, mm6::SPELL_DEATH_BLOSSOM})
        teachSorcerer(spell, CombinedSkillValue(10, MASTERY_NOVICE));
    auto statusTape = tapes.statusBar();
    auto mpTape = charTapes.mp(SORCERER);
    auto recoveringTape = charTapes.isRecovering(SORCERER);
    auto spritesTape = tapes.sprites();
    test.startTaping();

    castFromSpellbook(game, mm6::SPELL_INFERNO);
    EXPECT_EQ(statusTape.back(), "Can't cast Inferno outdoors!");
    EXPECT_EQ(mpTape, tape(100));
    EXPECT_EQ(recoveringTape, tape(false));

    enterGoblinwatch(game);
    const std::vector<std::pair<SpellId, std::string>> refusals = {
        {mm6::SPELL_METEOR_SHOWER, "Can't cast Meteor Shower indoors!"},
        {mm6::SPELL_STARBURST, "Can't cast Starburst indoors!"},
        {mm6::SPELL_DEATH_BLOSSOM, "Spell failed"},
    };
    for (const auto &[spell, status] : refusals) {
        castFromSpellbook(game, spell);
        EXPECT_EQ(statusTape.back(), status);
    }
    EXPECT_EQ(mpTape, tape(100));
    EXPECT_EQ(recoveringTape, tape(false));
    EXPECT_MISSES(spritesTape.flatten(), static_cast<SpriteId>(1080));
    EXPECT_MISSES(spritesTape.flatten(), static_cast<SpriteId>(2100));
    EXPECT_MISSES(spritesTape.flatten(), static_cast<SpriteId>(4090));

    const int monster = spawnDummyAhead(game, 300);
    auto hpTape = actorTapes.hp(monster);
    game.tick(); // The monster shows up on screen.
    castFromSpellbook(game, mm6::SPELL_INFERNO);

    EXPECT_EQ(hpTape.delta(), -22);
    EXPECT_EQ(mpTape.back(), 75);
}

static ItemId plainItem(bool weapon, bool rich) {
    // A regular MM6 item worth at least 450 gold, or less than 250.
    for (int id = 1; id <= 134; id++) {
        const ItemData &data = pItemTable->items[static_cast<ItemId>(id)];
        if ((data.type <= ITEM_TYPE_BOW) == weapon && data.type <= ITEM_TYPE_AMULET && (rich ? data.baseValue >= 450 : data.baseValue < 250))
            return static_cast<ItemId>(id);
    }
    throw std::runtime_error("MM6 has no such plain item");
}

GAME_TEST(MM6ElementalSpells, EnchantItem) {
    // Enchant Item was turned down as not available. The player picks an item in the caster's backpack. A good item
    // gets a bonus, a poor one breaks, and a weapon is beyond anyone but a Master. Every outcome costs the spell points.
    struct Case {
        Mastery mastery;
        bool weapon;
        bool rich;
        bool enchanted;
        bool broken;
        std::string status;
    };
    const std::vector<Case> cases = {
        {MASTERY_NOVICE, false, true, true, false, ""},
        {MASTERY_MASTER, false, true, true, false, ""},
        {MASTERY_MASTER, true, true, true, false, ""},
        {MASTERY_MASTER, false, false, false, true, "Item is not of high enough quality"},
        {MASTERY_EXPERT, true, true, false, false, "Spell failed"},
    };
    for (const Case &c : cases) {
        SCOPED_TRACE(fmt::format("mastery={} weapon={} rich={}", std::to_underlying(c.mastery), c.weapon, c.rich));
        test.prepareForNextTest();
        enterFirstMapFromNewGame(game);
        teachSorcerer(mm6::SPELL_ENCHANT_ITEM, CombinedSkillValue(10, c.mastery));
        InventoryEntry entry = pParty->pCharacters[SORCERER].inventory.add(Item(plainItem(c.weapon, c.rich)));
        const Pointi cell = entry.geometry().topLeft();
        auto enchantedTape = tapes.custom([entry] { return entry->standardEnchantment || entry->specialEnchantment != ITEM_ENCHANTMENT_NULL; });
        auto brokenTape = tapes.custom([entry] { return entry->IsBroken(); });
        auto mpTape = charTapes.mp(SORCERER);
        auto screenTape = tapes.screen();
        auto statusTape = tapes.statusBar();
        auto recoveringTape = charTapes.isRecovering(SORCERER);
        test.startTaping();

        castFromSpellbook(game, mm6::SPELL_ENCHANT_ITEM);
        game.tick(); // The item screen opens.
        game.pressAndReleaseButton(BUTTON_LEFT, Pointi(14, 17) + cell * 32 + Pointi(16, 16));
        for (int frame = 0; frame < 100 && (frame == 0 || screenTape.back() != SCREEN_GAME); frame++)
            game.tick(); // The spell lands on the item, and the screen closes two seconds later.

        EXPECT_EQ(screenTape, tape(SCREEN_GAME, SCREEN_SPELL_BOOK, SCREEN_GAME, SCREEN_CASTING, SCREEN_GAME));
        EXPECT_EQ(enchantedTape.back(), c.enchanted);
        EXPECT_EQ(brokenTape.back(), c.broken);
        EXPECT_EQ(mpTape.delta(), -10);
        EXPECT_CONTAINS(recoveringTape, true);
        if (!c.status.empty())
            EXPECT_CONTAINS(statusTape, c.status);
    }
}

GAME_TEST(MM6ElementalSpells, EnchantItemGivesOnlyBonusesTheItemCanHave) {
    // Normal Enchant Item on a shield could give it Might, a bonus shields never get, when the bonus roll came up 0.
    // The lowest roll gives the first bonus a shield can have, Health.
    enterFirstMapFromNewGame(game);
    teachSorcerer(mm6::SPELL_ENCHANT_ITEM, CombinedSkillValue(10, MASTERY_NOVICE));
    InventoryEntry entry = pParty->pCharacters[SORCERER].inventory.add(Item(static_cast<ItemId>(82))); // A Celestial Shield, worth 500.
    const Pointi cell = entry.geometry().topLeft();
    auto bonusTape = tapes.custom([entry] { return entry->standardEnchantment; });
    auto specialTape = tapes.custom([entry] { return entry->specialEnchantment; });
    auto brokenTape = tapes.custom([entry] { return entry->IsBroken(); });
    auto screenTape = tapes.screen();
    test.startTaping();

    castFromSpellbook(game, mm6::SPELL_ENCHANT_ITEM);
    game.tick(); // The item screen opens.
    ScopedRollForTest lowestRoll([](int) { return 0; });
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(14, 17) + cell * 32 + Pointi(16, 16));
    for (int frame = 0; frame < 100 && (frame == 0 || screenTape.back() != SCREEN_GAME); frame++)
        game.tick(); // The spell lands on the item, and the screen closes two seconds later.

    EXPECT_TRUE(lowestRoll.answered());
    EXPECT_EQ(screenTape, tape(SCREEN_GAME, SCREEN_SPELL_BOOK, SCREEN_GAME, SCREEN_CASTING, SCREEN_GAME));
    EXPECT_EQ(bonusTape, tape(std::optional<Attribute>(), std::optional<Attribute>(ATTRIBUTE_HEALTH)));
    EXPECT_EQ(specialTape, tape(ITEM_ENCHANTMENT_NULL));
    EXPECT_EQ(brokenTape, tape(false));
}
