#include <algorithm>
#include <cstdint>
#include <map>
#include <optional>
#include <regex>
#include <string>
#include <utility>
#include <vector>

#include "Testing/Game/GameTest.h"

#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Localization.h"
#include "Engine/MM6/MM6ChestTitleState.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Objects/CombinedSkillValue.h"
#include "Engine/Party.h"
#include "Engine/Tables/ChestTable.h"
#include "Engine/Tables/MapTable.h"

#include "GUI/GUIWindow.h"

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

static void takeFromHiveChest4(EngineController &game, ItemId item, int characterIndex) {
    // The party opens the hive's chest 4 and puts the item into a character's backpack.
    game.teleportTo(pMapTable->GetMapInfo("hive.blv"), Vec3f(-3000, 4182, -1777), 0, -20); // West of chest 4, looking down at it.
    game.pointMouseAtFace(2960);
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    InventoryEntry entry = vChests[4].inventory.find(item);
    ASSERT_TRUE(entry);
    game.pressAndReleaseButton(BUTTON_LEFT, chestTable[vChests[4].chestTypeId].inventoryOffset + entry.geometry().topLeft() * 32 + Pointi(16, 16));
    game.tick();
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    game.pressGuiButton(fmt::format("Game_Character{}", characterIndex + 1));
    game.tick();
}

static void wearFromBackpack(EngineController &game, int characterIndex, ItemId item) {
    // The character picks the item up in the backpack and drops it on the paperdoll.
    game.goToInventory(characterIndex);
    InventoryEntry entry = pParty->pCharacters[characterIndex].inventory.find(item);
    ASSERT_TRUE(entry);
    game.pressAndReleaseButton(BUTTON_LEFT, Pointi(14, 17) + entry.geometry().topLeft() * 32 + Pointi(16, 16));
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, {520, 150}); // The paperdoll.
    game.tick();
}

static void showStats(EngineController &game, int characterIndex) {
    // Opens the character screen of the character on its stats tab.
    game.goToInventory(characterIndex);
    game.pressGuiButton("CharacterWindow_Stats");
    game.tick();
}

using ShownStats = std::map<std::string, std::pair<int, int>>;

static ShownStats shownStats(const std::vector<std::string> &frame) {
    // The rows of the stats tab drawn in a frame, each with its current and its base or maximum value.
    static const std::regex colors("\f[0-9]{5}");
    static const std::regex row("^([A-Za-z ]+)[\r\t][0-9]{3}(-?[0-9]+) /(?:\t[0-9]{3}| )(-?[0-9]+)\n?$");
    ShownStats result;
    for (const std::string &line : frame) {
        const std::string plain = std::regex_replace(line, colors, "");
        std::smatch match;
        if (std::regex_match(plain, match, row))
            result[match[1]] = {std::stoi(match[2]), std::stoi(match[3])};
    }
    if (!result.contains(localization->str(LSTR_MIGHT)))
        return {};
    return result;
}

static void takeOutb3Chest6Artifact(EngineController &game, ItemId item, int characterIndex) {
    // The party holds an artifact that outb3's chest 6 places and puts it into a character's backpack.
    pParty->setHoldingItem(Item(item)); // Declared fixture: the item as the party takes it from the chest.
    game.pressGuiButton(fmt::format("Game_Character{}", characterIndex + 1));
    game.tick();
}

struct ArtifactCase {
    std::optional<std::uint32_t> luck; // Luck that rolls the item into the hive's chest 4, none for an outb3 chest 6 item.
    int item;
    int character;
    Skill skill; // Skill the wearer needs and lacks, or SKILL_INVALID.
    std::vector<std::pair<LstrId, int>> changes; // How much each stats tab row moves, both of its values.
    std::vector<LstrId> derived; // Rows that also move through a changed stat or the item's armor class.
};

static void checkArtifactCases(EngineController &game, TestController &test, CommonTapeRecorder &tapes, const std::vector<ArtifactCase> &cases) {
    // For each chest luck, a new party takes its items from the chest, and each wearer looks at the stats tab before
    // and after putting the item on.
    for (size_t first = 0; first < cases.size();) {
        size_t last = first;
        while (last < cases.size() && cases[last].luck == cases[first].luck)
            last++;
        test.prepareForNextTest();
        auto textTape = tapes.allGUIWindowsText();
        startNewGameThroughInput(game);
        test.startTaping();

        if (cases[first].luck)
            mm6::chestTitleState().lcgState = *cases[first].luck;
        for (size_t i = first; i < last; i++) {
            if (cases[i].skill != SKILL_INVALID)
                pParty->pCharacters[cases[i].character].setSkillValue(cases[i].skill, CombinedSkillValue::novice());
            if (cases[i].luck)
                takeFromHiveChest4(game, static_cast<ItemId>(cases[i].item), cases[i].character);
            else
                takeOutb3Chest6Artifact(game, static_cast<ItemId>(cases[i].item), cases[i].character);
        }
        for (size_t i = first; i < last; i++) {
            showStats(game, cases[i].character);
            wearFromBackpack(game, cases[i].character, static_cast<ItemId>(cases[i].item));
            game.pressGuiButton("CharacterWindow_Stats");
            game.tick();
            game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
            game.tick();
        }

        auto shown = textTape.map(shownStats).filter([](const ShownStats &stats) { return !stats.empty(); });
        ASSERT_EQ(shown.size(), 2 * (last - first));
        for (size_t i = first; i < last; i++) {
            const ArtifactCase &c = cases[i];
            SCOPED_TRACE(fmt::format("item {}", c.item));
            const ShownStats &before = shown[2 * (i - first)];
            ShownStats expected = before;
            for (auto [row, delta] : c.changes) {
                auto &[current, base] = expected[localization->str(row)];
                if (row != LSTR_HIT_POINTS && row != LSTR_SPELL_POINTS)
                    current += delta; // The current hit and spell points stay as they are.
                base += delta;
            }
            ShownStats after = shown[2 * (i - first) + 1];
            for (LstrId row : c.derived)
                after[localization->str(row)] = expected[localization->str(row)];
            EXPECT_EQ(after, expected);
        }
        first = last;
    }
}

static int spawnAhead(EngineController &game, MonsterId monster, int distance, SpawnFlags flags) {
    const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
    return game.spawnMonster(pParty->pos + ahead * distance, monster, flags)->id;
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

static void wieldFromBackpack(EngineController &game, Skill skill, int item) {
    // The knight learns the skill the item needs, if any, finds it in the backpack and puts it on.
    if (skill != SKILL_INVALID)
        pParty->pCharacters[0].setSkillValue(skill, CombinedSkillValue::novice());
    pParty->pCharacters[0].inventory.add(Item(static_cast<ItemId>(item)));
    wearFromBackpack(game, 0, static_cast<ItemId>(item));
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
}

static void paralyzeAllButTheKnight() {
    // Monsters don't attack paralyzed characters, so the knight takes every hit.
    for (int i = 1; i < 4; i++)
        pParty->pCharacters[i].conditions.set(CONDITION_PARALYZED, pParty->GetPlayingTime());
}

GAME_TEST(MM6ArtifactBonus, ArtifactsRaiseStats) {
    // Artifacts gave none of their stat, hit point, spell point or resistance bonuses. A character who puts one on
    // sees it on the stats tab.
    const std::vector<ArtifactCase> cases = {
        {687, 401, 1, SKILL_INVALID, {{LSTR_MIGHT, 20}}, {}}, // Thor.
        {353, 402, 0, SKILL_INVALID, {{LSTR_MIGHT, 20}}, {}}, // Conan.
        {257, 403, 0, SKILL_INVALID, {{LSTR_MIGHT, 30}}, {}}, // Excalibur.
        {808, 404, 2, SKILL_INVALID, {{LSTR_SPELL_POINTS, 40}}, {}}, // Merlin.
        {485, 406, 0, SKILL_CHAIN, {{LSTR_HIT_POINTS, 25}, {LSTR_FIRE, 10}, {LSTR_ELECTRICITY, 10}, {LSTR_COLD, 10}, {LSTR_POISON, 10}},
         {LSTR_ARMOR_CLASS}}, // Galahad.
        {907, 407, 0, SKILL_PLATE, {{LSTR_ENDURANCE, 30}}, {LSTR_HIT_POINTS, LSTR_ARMOR_CLASS}}, // Pellinore.
        {36, 408, 1, SKILL_INVALID, {{LSTR_ACCURACY, 30}}, {LSTR_ARMOR_CLASS}}, // Valeria.
        {552, 409, 1, SKILL_INVALID, {{LSTR_MIGHT, 10}, {LSTR_INTELLECT, 10}, {LSTR_PERSONALITY, 10}, {LSTR_ENDURANCE, 10},
                                      {LSTR_ACCURACY, 10}, {LSTR_SPEED, 10}, {LSTR_LUCK, 10}},
         {LSTR_HIT_POINTS, LSTR_SPELL_POINTS, LSTR_ARMOR_CLASS}}, // Arthur.
        {117, 410, 0, SKILL_INVALID, {{LSTR_LUCK, 30}}, {LSTR_ARMOR_CLASS}}, // Pendragon.
        {22, 411, 0, SKILL_INVALID, {{LSTR_SPEED, 30}}, {LSTR_ARMOR_CLASS}}, // Lucius.
        {{}, 412, 2, SKILL_INVALID, {{LSTR_SPELL_POINTS, 30}}, {LSTR_ARMOR_CLASS}}, // Guinevere.
        {{}, 413, 1, SKILL_INVALID, {{LSTR_SPELL_POINTS, 25}}, {LSTR_ARMOR_CLASS}}, // Igraine.
        {{}, 414, 3, SKILL_INVALID, {{LSTR_SPELL_POINTS, 20}}, {LSTR_ARMOR_CLASS}}, // Morgan.
    };
    checkArtifactCases(game, test, tapes, cases);
}

GAME_TEST(MM6ArtifactBonus, RelicsRaiseStatsAndTakeTheirToll) {
    // Relics gave neither their bonuses nor their drawbacks. A character who puts one on sees both on the stats tab.
    const std::vector<ArtifactCase> cases = {
        {4, 415, 0, SKILL_INVALID, {{LSTR_LUCK, 20}}, {}}, // Hades.
        {353, 416, 1, SKILL_INVALID, {{LSTR_FIRE, 25}}, {}}, // Ares.
        {10, 417, 0, SKILL_SPEAR, {{LSTR_MIGHT, 20}, {LSTR_ENDURANCE, 20}, {LSTR_ACCURACY, 20}, {LSTR_SPEED, -10}},
         {LSTR_HIT_POINTS, LSTR_ARMOR_CLASS}}, // Poseidon.
        {27, 418, 0, SKILL_INVALID, {{LSTR_HIT_POINTS, 100}, {LSTR_LUCK, -50}}, {}}, // Cronos.
        {157, 419, 0, SKILL_INVALID, {{LSTR_MIGHT, 50}, {LSTR_ENDURANCE, 20}, {LSTR_INTELLECT, -30}}, {LSTR_HIT_POINTS}}, // Hercules.
        {9, 420, 0, SKILL_BOW, {{LSTR_FIRE, -10}, {LSTR_ELECTRICITY, -10}, {LSTR_COLD, -10}, {LSTR_POISON, -10}}, {}}, // Artemis.
        {808, 421, 0, SKILL_CHAIN, {{LSTR_ENDURANCE, -30}, {LSTR_LUCK, 20}, {LSTR_FIRE, 20}, {LSTR_ELECTRICITY, 20}, {LSTR_COLD, 20},
                                    {LSTR_POISON, 20}},
         {LSTR_HIT_POINTS, LSTR_ARMOR_CLASS}}, // Apollo.
        {907, 422, 1, SKILL_PLATE, {{LSTR_HIT_POINTS, 50}, {LSTR_SPELL_POINTS, 50}, {LSTR_LUCK, 50}, {LSTR_INTELLECT, -50}}, {LSTR_ARMOR_CLASS}}, // Zeus.
        {84, 423, 1, SKILL_INVALID, {{LSTR_LUCK, 20}, {LSTR_SPEED, -20}}, {LSTR_ARMOR_CLASS}}, // Aegis.
        {265, 424, 0, SKILL_INVALID, {{LSTR_SPEED, -40}, {LSTR_FIRE, 50}, {LSTR_ELECTRICITY, 50}, {LSTR_COLD, 50}, {LSTR_POISON, 50}},
         {LSTR_ARMOR_CLASS}}, // Odin.
        {875, 425, 0, SKILL_INVALID, {{LSTR_MIGHT, 100}, {LSTR_SPEED, -40}}, {LSTR_ARMOR_CLASS}}, // Atlas.
        {875, 426, 1, SKILL_INVALID, {{LSTR_SPEED, 100}, {LSTR_ACCURACY, -40}}, {LSTR_ARMOR_CLASS}}, // Hermes.
        {875, 427, 2, SKILL_INVALID, {{LSTR_PERSONALITY, 100}, {LSTR_LUCK, -40}}, {LSTR_ARMOR_CLASS}}, // Aphrodite.
        {1038, 428, 2, SKILL_INVALID, {{LSTR_INTELLECT, 100}, {LSTR_MIGHT, -40}}, {LSTR_SPELL_POINTS, LSTR_ARMOR_CLASS}}, // Athena.
        {1020, 429, 3, SKILL_INVALID, {{LSTR_HIT_POINTS, 50}, {LSTR_LUCK, 50}, {LSTR_PERSONALITY, -50}}, {LSTR_SPELL_POINTS, LSTR_ARMOR_CLASS}}, // Hera.
    };
    checkArtifactCases(game, test, tapes, cases);
}

GAME_TEST(MM6ArtifactBonus, SwiftArtifactsShortenRecovery) {
    // Merlin and Percival recovered as slowly as a plain staff and a plain bow. They shorten the recovery as much as
    // the Swift enchantment does.
    struct Case {
        int weapon;
        ItemSlot slot;
        Skill skill;
        int distance; // How far ahead the goblin stands, in reach of the staff or out of it for the bow.
        int recovery;
    };
    const Case cases[] = {
        {61, ITEM_SLOT_MAIN_HAND, SKILL_STAFF, 150, 200}, // Staff.
        {404, ITEM_SLOT_MAIN_HAND, SKILL_STAFF, 150, 157}, // Merlin.
        {42, ITEM_SLOT_BOW, SKILL_BOW, 1000, 200}, // Longbow.
        {405, ITEM_SLOT_BOW, SKILL_BOW, 1000, 157}, // Percival.
    };
    for (const Case &c : cases) {
        SCOPED_TRACE(fmt::format("weapon={}", c.weapon));
        test.prepareForNextTest();
        startNewGameThroughInput(game);
        Character &knight = pParty->pCharacters[0];
        knight.inventory.equip(c.slot, Item(static_cast<ItemId>(c.weapon)));
        knight.setSkillValue(c.skill, CombinedSkillValue::novice());
        const Vec3f ahead(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
        const int goblin = game.spawnMonster(pParty->pos + ahead * c.distance, static_cast<MonsterId>(76), SPAWN_DUMMY)->id;
        auto recoveryTape = charTapes.custom(0, [](const Character &character) { return character.timeToRecovery.ticks(); });
        test.startTaping();

        game.pointMouseAtActor(goblin);
        game.pressAndReleaseKey(PlatformKey::KEY_A);
        game.tick();

        EXPECT_EQ(recoveryTape.max(), c.recovery);
    }
}

GAME_TEST(MM6ArtifactEffects, MordredHealsTheWielder) {
    // Mordred didn't heal its wielder. A hit heals a fifth of its damage while the monster still stands, and nothing
    // when it kills.
    for (bool kills : {false, true}) {
        SCOPED_TRACE(fmt::format("kills={}", kills));
        test.prepareForNextTest();
        startNewGameThroughInput(game);
        wieldFromBackpack(game, SKILL_DAGGER, 400);
        pParty->pCharacters[0].health = 1;
        const int dwarf = spawnAhead(game, static_cast<MonsterId>(46), 150, SPAWN_DUMMY | SPAWN_FRIENDLY);
        if (kills)
            pActors[dwarf].hp = 1;
        auto monsterHpTape = actorTapes.hp(dwarf);
        auto hpTape = charTapes.hp(0);
        test.startTaping();

        attackUntilHit(game, dwarf);

        ASSERT_EQ(monsterHpTape.size(), 2);
        const int damage = monsterHpTape.front() - monsterHpTape.back();
        EXPECT_EQ(hpTape, kills ? tape(1) : tape(1, 1 + damage / 5));
    }
}

GAME_TEST(MM6ArtifactEffects, RelicsAddElementalDamage) {
    // Hades, Ares and Artemis dealt only their weapon damage. Each hit takes 20 Poison, 30 Fire or 20 Electricity hit
    // points more, through the monster's resistance unless fix_bonus_damage_resistance is off. The spider is immune to
    // poison.
    struct Case {
        int relic;
        Skill skill;
        MonsterId monster;
        SpawnFlags flags;
        bool fix;
        int expectedExtra;
    };
    const MonsterId veteran = static_cast<MonsterId>(63);
    const MonsterId spider = static_cast<MonsterId>(162);
    const Case cases[] = {
        {415, SKILL_SWORD, veteran, SPAWN_DUMMY, true, 20}, // Hades.
        {415, SKILL_SWORD, spider, SPAWN_STATIONARY, true, 0},
        {415, SKILL_SWORD, spider, SPAWN_STATIONARY, false, 20},
        {416, SKILL_MACE, veteran, SPAWN_DUMMY, true, 30}, // Ares.
        {420, SKILL_BOW, veteran, SPAWN_DUMMY, true, 20}, // Artemis.
    };
    for (const Case &c : cases) {
        SCOPED_TRACE(fmt::format("relic={} monster={} fix={}", c.relic, std::to_underlying(c.monster), c.fix));
        test.prepareForNextTest();
        engine->config->gameplay.FixBonusDamageResistance.setValue(c.fix);
        startNewGameThroughInput(game);
        wieldFromBackpack(game, c.skill, c.relic);
        Character &knight = pParty->pCharacters[0];
        const bool bow = c.skill == SKILL_BOW;
        const int minDamage = bow ? knight.GetRangedDamageMin() : knight.GetMeleeDamageMinimal();
        const int maxDamage = bow ? knight.GetRangedDamageMax() : knight.GetMeleeDamageMaximal();
        const int monster = spawnAhead(game, c.monster, bow ? 1000 : 150, c.flags);
        auto monsterHpTape = actorTapes.hp(monster);
        test.startTaping();

        attackUntilHit(game, monster);

        ASSERT_EQ(monsterHpTape.size(), 2);
        const int damage = monsterHpTape.front() - monsterHpTape.back();
        EXPECT_GE(damage, minDamage + c.expectedExtra);
        EXPECT_LE(damage, maxDamage + c.expectedExtra);
    }
}

GAME_TEST(MM6ArtifactEffects, ConanSlaysDevilsAndDragons) {
    // Conan dealt the same damage to every monster. Its 3d7+10 roll doubles against devils and dragons, so a devil
    // loses an even 26 to 62 on top of the knight's own bonus, and a veteran no more than the stats tab shows.
    for (MonsterId monster : {static_cast<MonsterId>(63), static_cast<MonsterId>(29)}) {
        SCOPED_TRACE(fmt::format("monster={}", std::to_underlying(monster)));
        test.prepareForNextTest();
        startNewGameThroughInput(game);
        wieldFromBackpack(game, SKILL_AXE, 402);
        const int minDamage = pParty->pCharacters[0].GetMeleeDamageMinimal();
        const int maxDamage = pParty->pCharacters[0].GetMeleeDamageMaximal();
        const int target = spawnAhead(game, monster, 150, SPAWN_DUMMY | SPAWN_FRIENDLY);
        auto monsterHpTape = actorTapes.hp(target);
        test.startTaping();

        for (int hit = 0; hit < 2; hit++)
            attackUntilHit(game, target);

        ASSERT_EQ(monsterHpTape.size(), 3);
        for (size_t i = 1; i < monsterHpTape.size(); i++) {
            const int damage = monsterHpTape[i - 1] - monsterHpTape[i];
            if (monster == static_cast<MonsterId>(63)) {
                EXPECT_LE(damage, maxDamage);
            } else {
                const int roll = damage - (minDamage - 13); // The rest of the shown minimum is the knight's bonus.
                EXPECT_EQ(roll % 2, 0);
                EXPECT_GE(roll, 26);
                EXPECT_LE(roll, 62);
            }
        }
    }
}

GAME_TEST(MM6ArtifactEffects, PellinoreRegeneratesHitPoints) {
    // Pellinore didn't regenerate hit points. Its wearer gains one every five minutes.
    for (bool pellinore : {false, true}) {
        SCOPED_TRACE(fmt::format("pellinore={}", pellinore));
        test.prepareForNextTest();
        startNewGameThroughInput(game);
        if (pellinore)
            wieldFromBackpack(game, SKILL_PLATE, 407);
        pParty->pCharacters[0].health = 1;
        auto hpTape = charTapes.hp(0);
        test.startTaping();

        game.tick(100); // Five game minutes, one regeneration step.

        EXPECT_EQ(hpTape, pellinore ? tape(1, 2) : tape(1));
    }
}

GAME_TEST(MM6ArtifactEffects, HadesDrainsItsWielder) {
    // Hades didn't drain its wielder. It takes a hit point every five minutes, and the wielder stays conscious at 0 and
    // falls unconscious below it.
    startNewGameThroughInput(game);
    wieldFromBackpack(game, SKILL_SWORD, 415);
    pParty->pCharacters[0].health = 1;
    auto hpTape = charTapes.hp(0);
    auto conditionTape = charTapes.condition(0);
    test.startTaping();

    game.tick(200); // Ten game minutes, two regeneration steps.

    EXPECT_EQ(hpTape, tape(1, 0, -1));
    EXPECT_EQ(conditionTape, tape(CONDITION_GOOD, CONDITION_UNCONSCIOUS));
}

GAME_TEST(MM6ArtifactEffects, AegisHalvesArrows) {
    // Aegis halves the arrows that hit its wielder, an archer's 2 to 7 damage becomes 1 to 3.
    for (bool aegis : {false, true}) {
        SCOPED_TRACE(fmt::format("aegis={}", aegis));
        test.prepareForNextTest();
        startNewGameThroughInput(game);
        if (aegis)
            wieldFromBackpack(game, SKILL_SHIELD, 423);
        paralyzeAllButTheKnight();
        auto hpTape = charTapes.hp(0);
        test.startTaping();

        spawnAhead(game, static_cast<MonsterId>(1), 1500, SPAWN_STATIONARY);
        for (int frame = 0; frame < 1000 && hpTape.size() < 4; frame++)
            game.tick(); // The archer shoots until three arrows land.

        ASSERT_EQ(hpTape.size(), 4);
        std::vector<int> hits;
        for (size_t i = 1; i < hpTape.size(); i++)
            hits.push_back(hpTape[i - 1] - hpTape[i]);
        if (aegis) {
            EXPECT_LE(*std::ranges::max_element(hits), 3);
        } else {
            EXPECT_GT(*std::ranges::max_element(hits), 3);
        }
    }
}

GAME_TEST(MM6ArtifactEffects, ValeriaHalvesArrows) {
    // Valeria never halved an arrow, MM6.exe looked for it in the armor slot. With fix_valeria_shield an unbroken Valeria
    // in hand halves an archer's 2 to 7 damage to 1 to 3, a broken one doesn't.
    struct Case {
        bool fix;
        bool broken;
        bool halves;
    };
    for (const Case &c : {Case{true, false, true}, Case{false, false, false}, Case{true, true, false}}) {
        SCOPED_TRACE(fmt::format("fix={} broken={}", c.fix, c.broken));
        test.prepareForNextTest();
        engine->config->gameplay.FixValeriaShield.setValue(c.fix);
        startNewGameThroughInput(game);
        wieldFromBackpack(game, SKILL_SHIELD, 408);
        if (c.broken)
            pParty->pCharacters[0].inventory.entry(ITEM_SLOT_OFF_HAND)->SetBroken();
        paralyzeAllButTheKnight();
        auto hpTape = charTapes.hp(0);
        test.startTaping();

        spawnAhead(game, static_cast<MonsterId>(1), 1500, SPAWN_STATIONARY);
        for (int frame = 0; frame < 1000 && hpTape.size() < 4; frame++)
            game.tick(); // The archer shoots until three arrows land.

        ASSERT_EQ(hpTape.size(), 4);
        std::vector<int> hits;
        for (size_t i = 1; i < hpTape.size(); i++)
            hits.push_back(hpTape[i - 1] - hpTape[i]);
        if (c.halves) {
            EXPECT_LE(*std::ranges::max_element(hits), 3);
        } else {
            EXPECT_GT(*std::ranges::max_element(hits), 3);
        }
    }
}

GAME_TEST(MM6ArtifactEffects, PendragonWardsOffPoison) {
    // Pendragon keeps a spider's bite from poisoning its wearer. A broken Pendragon doesn't, where MM6.exe lets it.
    enum class Cloak { CLOAK_NONE, CLOAK_PENDRAGON, CLOAK_BROKEN_PENDRAGON };
    for (Cloak cloak : {Cloak::CLOAK_NONE, Cloak::CLOAK_PENDRAGON, Cloak::CLOAK_BROKEN_PENDRAGON}) {
        SCOPED_TRACE(fmt::format("cloak={}", std::to_underlying(cloak)));
        test.prepareForNextTest();
        startNewGameThroughInput(game);
        if (cloak != Cloak::CLOAK_NONE)
            wieldFromBackpack(game, SKILL_INVALID, 410);
        if (cloak == Cloak::CLOAK_BROKEN_PENDRAGON)
            pParty->pCharacters[0].inventory.entry(ITEM_SLOT_CLOAK)->SetBroken();
        paralyzeAllButTheKnight();
        auto hpTape = charTapes.hp(0);
        auto conditionTape = charTapes.condition(0);
        test.startTaping();

        Actor &spider = pActors[spawnAhead(game, static_cast<MonsterId>(160), 150, SPAWN_STATIONARY)];
        spider.monsterInfo.specialAttackLevel = 20; // Every bite tries to poison, the spider is level 5.
        for (int frame = 0; frame < 1000 && hpTape.size() < 4; frame++)
            game.tick(); // The spider bites three times, the wearer's luck could shake off a single bite.

        ASSERT_EQ(hpTape.size(), 4);
        EXPECT_EQ(conditionTape, cloak == Cloak::CLOAK_PENDRAGON ? tape(CONDITION_GOOD) : tape(CONDITION_GOOD, CONDITION_POISON_WEAK));
    }
}

GAME_TEST(MM6ArtifactEffects, AegisWardsOffStone) {
    // Aegis keeps the Abomination's gaze from turning its wielder to stone.
    for (bool aegis : {false, true}) {
        SCOPED_TRACE(fmt::format("aegis={}", aegis));
        test.prepareForNextTest();
        startNewGameThroughInput(game);
        if (aegis)
            wieldFromBackpack(game, SKILL_SHIELD, 423);
        paralyzeAllButTheKnight();
        auto hpTape = charTapes.hp(0);
        auto conditionTape = charTapes.condition(0);
        test.startTaping();

        Actor &abomination = pActors[spawnAhead(game, static_cast<MonsterId>(24), 150, SPAWN_STATIONARY)];
        abomination.monsterInfo.specialAttackLevel = 6; // Every blow tries to petrify, the Abomination is level 17.
        abomination.monsterInfo.spell1UseChance = 0;
        for (int frame = 0; frame < 300 && hpTape.size() < 2; frame++)
            game.tick(); // The Abomination strikes.

        ASSERT_EQ(hpTape.size(), 2);
        EXPECT_EQ(conditionTape, aegis ? tape(CONDITION_GOOD) : tape(CONDITION_GOOD, CONDITION_PETRIFIED));
    }
}

GAME_TEST(MM6ArtifactEffects, PoseidonLowersArmorClass) {
    // Poseidon takes 10 off its wielder's armor class, besides what its -10 Speed costs. The knight wears plate armor
    // first, a new party has no armor class to lower.
    auto textTape = tapes.allGUIWindowsText();
    startNewGameThroughInput(game);
    wieldFromBackpack(game, SKILL_PLATE, 76);
    pParty->pCharacters[0].setSkillValue(SKILL_SPEAR, CombinedSkillValue::novice());
    pParty->pCharacters[0].inventory.add(Item(static_cast<ItemId>(417)));
    test.startTaping();

    showStats(game, 0);
    wearFromBackpack(game, 0, static_cast<ItemId>(417));
    game.pressGuiButton("CharacterWindow_Stats");
    game.tick();

    auto shown = textTape.map(shownStats).filter([](const ShownStats &stats) { return !stats.empty(); });
    ASSERT_EQ(shown.size(), 2);
    const std::string speed = localization->str(LSTR_SPEED);
    const std::string armorClass = localization->str(LSTR_ARMOR_CLASS);
    const Character &knight = pParty->pCharacters[0];
    const ShownStats &before = shown[0];
    const ShownStats &after = shown[1];
    const int speedBonusChange = knight.GetParameterBonus(after.at(speed).first) - knight.GetParameterBonus(before.at(speed).first);
    EXPECT_EQ(after.at(speed).first, before.at(speed).first - 10);
    EXPECT_EQ(after.at(armorClass).first, before.at(armorClass).first - 10 + speedBonusChange);
}

GAME_TEST(MM6ArtifactChests, Outb3RockChestHoldsGuinevereIgraineAndMorgan) {
    // Once the party has the fourteen quest bits the rock in outb3 checks, Space at the rock sets off chest 6's trap
    // and pays the party, the next Space opens the chest, and Guinevere, Igraine and Morgan come out of it.
    startNewGameThroughInput(game);
    const MapId outb3 = pMapTable->GetMapInfo("outb3.odm");
    game.teleportTo(outb3, Vec3f(5150, 20528, 776), 180, -43); // East of the rock that runs event 108, looking down at it.
    game.runGameRoutine([] {
        for (int bit = 361; bit <= 374; bit++)
            pParty->_questBits.set(static_cast<QuestBit>(bit));
    });
    test.startTaping();
    auto goldTape = tapes.gold();
    auto screenTape = tapes.screen();
    auto hpsTape = charTapes.hps();
    auto chestTape = tapes.custom([] {
        std::vector<int> items;
        for (InventoryConstEntry entry : vChests[6].inventory.entries())
            items.push_back(std::to_underlying(entry->itemId));
        std::ranges::sort(items);
        return items;
    });
    auto ownerTape = tapes.custom([] { // Character holding each of Guinevere, Igraine and Morgan in the backpack.
        std::vector<int> owners;
        for (int item : {412, 413, 414}) {
            auto owner = std::ranges::find_if(pParty->pCharacters, [item](const Character &character) {
                return static_cast<bool>(character.inventory.find(static_cast<ItemId>(item)));
            });
            owners.push_back(owner == pParty->pCharacters.end() ? -1 : owner - pParty->pCharacters.begin());
        }
        return owners;
    });

    game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
    game.tick();
    for (auto [item, characterIndex] : {std::pair(412, 2), std::pair(413, 1), std::pair(414, 3)}) {
        game.pressAndReleaseKey(PlatformKey::KEY_SPACE);
        game.tick();
        ASSERT_EQ(current_screen_type, SCREEN_CHEST);
        InventoryEntry entry = vChests[6].inventory.find(static_cast<ItemId>(item));
        ASSERT_TRUE(entry);
        game.pressAndReleaseButton(BUTTON_LEFT, chestTable[vChests[6].chestTypeId].inventoryOffset + entry.geometry().topLeft() * 32 + Pointi(16, 16));
        game.tick();
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
        game.pressGuiButton(fmt::format("Game_Character{}", characterIndex + 1));
        game.tick();
    }

    EXPECT_EQ(screenTape, tape(SCREEN_GAME, SCREEN_CHEST, SCREEN_GAME, SCREEN_CHEST, SCREEN_GAME, SCREEN_CHEST, SCREEN_GAME));
    EXPECT_LT(hpsTape.delta().min(), 0); // The trap went off.
    EXPECT_EQ(goldTape, tape(200, 250200));
    EXPECT_EQ(chestTape, tape(std::vector{387, 398, 412, 413, 414}, std::vector{387, 398, 413, 414},
                              std::vector{387, 398, 414}, std::vector{387, 398}));
    EXPECT_EQ(ownerTape, tape(std::vector{-1, -1, -1}, std::vector{2, -1, -1}, std::vector{2, 1, -1},
                              std::vector{2, 1, 3}));
}
