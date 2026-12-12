#pragma once

#include <algorithm>
#include <array>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "MM8EnhancedMinotaurTestHelpers.h"
#include "MM8MagicGuildTestHelpers.h"
#include "MM8ClassPackTestHelpers.h"

#include "Application/GameConfig.h"
#include "Engine/Localization.h"
#include "Engine/PartyPlacement.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/Objects/Actor.h"
#include "Engine/MM8/MM8MasteryTraining.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/PriceCalculator.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Tables/HouseTable.h"
#include "Engine/Tables/NPCTable.h"
#include "GUI/MM8HudLayout.h"
#include "GUI/UI/ItemGrid.h"
#include "GUI/UI/UISpellbook.h"
#include "Io/KeyboardActionMapping.h"
#include "Utility/Math/TrigLut.h"

namespace minotaur_consumer_test {
using Path = mm8::EnhancedMinotaurPath;
inline constexpr std::array paths = {Path::MINOTAUR_PATH_LIGHT, Path::MINOTAUR_PATH_DARK};
inline constexpr std::array selfSkills = {SKILL_SPIRIT, SKILL_MIND, SKILL_BODY};

inline Skill pathSkill(Path path) { return path == Path::MINOTAUR_PATH_LIGHT ? SKILL_LIGHT : SKILL_DARK; }
inline int page(Skill skill) { return *mm8::nativeSkill(skill) - 12; }
inline DialogueId learnOption(Skill skill) {
    // Engine dialogue ids follow its school order; native skill numbers have Water before Earth.
    switch (skill) {
    case SKILL_SPIRIT: return DIALOGUE_LEARN_SPIRIT;
    case SKILL_MIND: return DIALOGUE_LEARN_MIND;
    case SKILL_BODY: return DIALOGUE_LEARN_BODY;
    case SKILL_LIGHT: return DIALOGUE_LEARN_LIGHT;
    case SKILL_DARK: return DIALOGUE_LEARN_DARK;
    default: throw Exception("Not a Minotaur magic skill");
    }
}
inline DialogueId shelfOption(Skill skill) {
    return static_cast<DialogueId>(std::to_underlying(DIALOGUE_GUILD_BUY_FIRE_BOOKS) + page(skill));
}
inline std::string_view guildMap(Skill skill) {
    return skill == SKILL_LIGHT ? "out07.odm" : skill == SKILL_DARK ? "out06.odm" : "out03.odm";
}
inline HouseId guildHouse(Skill skill) {
    return static_cast<HouseId>(skill == SKILL_LIGHT ? 142 : skill == SKILL_DARK ? 143 : 141);
}
inline bool hasOption(DialogueId option) {
    return pDialogueWindow && std::ranges::any_of(pDialogueWindow->vButtons, [option](const GUIButton *button) {
        return button->id.starts_with("HouseDialogue_Option") && button->msg_param == std::to_underlying(option) &&
            !button->label.empty() && button->rect.h > 0;
    });
}
inline void create(EngineController &game, Path path) {
    ASSERT_TRUE(mm8::mods::enhancedMinotaurEnabled(GameTitle::MM8));
    ASSERT_NO_FATAL_FAILURE(enhanced_minotaur_test::begin(game, path));
    auto &creation = pParty->pCharacters[0];
    const auto &starting = mm8::characterClassForm(creation).rules.startingSkills;
    int selected = 0;
    int currentPage = 0;
    for (int order = 0; order < mm8::kSkillCount && selected < 2; ++order) {
        const Skill choice = creation.GetSkillIdxByOrder(order + 4);
        if (choice == SKILL_INVALID)
            break;
        const int native = *mm8::nativeSkill(choice);
        if (native >= 12 && native <= 20)
            continue;
        ASSERT_EQ(starting[native], 1);
        const int page = order / 9;
        while (currentPage < page) {
            game.pressGuiButton("PartyCreation_SkillsNext");
            game.tick();
            ++currentPage;
        }
        game.pressGuiButton("PartyCreation_Skill" + std::to_string(order % 9));
        game.tick();
        ASSERT_EQ(creation.getSkillValue(choice), CombinedSkillValue::novice());
        ++selected;
    }
    ASSERT_EQ(selected, 2); // Keep legal optional creation choices outside the schools being purchased below.
    // The shared finish helper's first two row clicks cannot replace a full legal selection.
    ASSERT_NO_FATAL_FAILURE(enhanced_minotaur_test::finish(game));
    ASSERT_EQ(mm8::characterClassIdentity(pParty->pCharacters[0]), mm8::enhancedMinotaurClass(path, false));
    ASSERT_FALSE(engine->config->debug.AllMagic.value());
    engine->config->debug.NoDamage.setValue(true); // Door placement, not travel/combat acquisition.
}
inline void learnSkill(EngineController &game, Skill skill) {
    auto &hero = pParty->pCharacters[0];
    const auto prior = hero.getSkillValue(skill);
    ASSERT_EQ(hero.maxSkillMastery(skill), MASTERY_MASTER);
    const int before = pParty->GetGold();
    enterGuild(game, guildMap(skill), guildHouse(skill));
    pressGuildOption(game, DIALOGUE_LEARN_SKILLS);
    if (prior) {
        // Preserve a native mandatory school instead of erasing it to manufacture a purchase prerequisite.
        ASSERT_EQ(mm8::characterClassForm(hero).rules.startingSkills[*mm8::nativeSkill(skill)], 2) << int(skill);
        ASSERT_EQ(prior, CombinedSkillValue::novice());
        EXPECT_FALSE(hasOption(learnOption(skill)));
        EXPECT_EQ(hero.getSkillValue(skill), prior);
        EXPECT_EQ(pParty->GetGold(), before);
        game.goToGame();
        return;
    }
    ASSERT_TRUE(hasOption(learnOption(skill)));
    // Native house price interpretation already has an independent oracle in MM8MagicGuilds. This proves conservation
    // for the new provider, including refusal before the learned bit is published.
    const int fee = PriceCalculator::skillLearningCostForPlayer(&hero, houseTable[guildHouse(skill)]);
    ASSERT_GT(fee, 0);
    pParty->SetGold(fee - 1);
    pressGuildOption(game, learnOption(skill));
    EXPECT_EQ(pParty->GetGold(), fee - 1);
    EXPECT_EQ(hero.getSkillValue(skill), CombinedSkillValue::none());
    // Selecting a skill leaves that skill's dialogue active even on refusal. The guild queues its native Escape
    // during drawing; let that return rebuild the learning buttons before attempting the exact-price purchase.
    game.tick(2);
    ASSERT_TRUE(window_SpeakInHouse);
    ASSERT_EQ(window_SpeakInHouse->currentDialogue(), DIALOGUE_LEARN_SKILLS);
    ASSERT_TRUE(hasOption(learnOption(skill)));
    EXPECT_EQ(pParty->GetGold(), fee - 1);
    EXPECT_EQ(hero.getSkillValue(skill), CombinedSkillValue::none());
    pParty->SetGold(fee);
    pressGuildOption(game, learnOption(skill));
    EXPECT_EQ(pParty->GetGold(), 0);
    EXPECT_EQ(hero.getSkillValue(skill), CombinedSkillValue::novice());
    game.tick(2);
    ASSERT_TRUE(window_SpeakInHouse);
    ASSERT_EQ(window_SpeakInHouse->currentDialogue(), DIALOGUE_LEARN_SKILLS);
    EXPECT_FALSE(hasOption(learnOption(skill)));
    game.goToGame();
}
using InventoryRecords = std::vector<std::pair<int, MM8ItemRecord>>;
inline InventoryRecords inventoryRecords(const Character &hero) {
    InventoryRecords result;
    for (const auto entry : hero.inventory.entries())
        result.emplace_back(entry.index(), captureMM8WorldItem(*entry, mm8::liveInventoryContext()));
    return result;
}
inline void preserveInventory(const Character &hero, const InventoryRecords &before) {
    for (const auto &[index, raw] : before) {
        const auto entry = hero.inventory.entry(index);
        ASSERT_TRUE(entry) << index;
        EXPECT_EQ(captureMM8WorldItem(*entry, mm8::liveInventoryContext()), raw) << index;
    }
}
inline void readPurchasedBook(EngineController &game, int boughtIndex, SpellId spell, const InventoryRecords &before) {
    auto &hero = pParty->pCharacters[0];
    ASSERT_FALSE(hero.knowsSpell(spell));
    const InventoryEntry entry = hero.inventory.entry(boughtIndex);
    ASSERT_TRUE(entry);
    const ItemId id = entry->itemId;
    ASSERT_EQ(mm8::spellForSpellbook(id), spell);
    const auto purchased = captureMM8WorldItem(*entry, mm8::liveInventoryContext());
    const Pointi cell = entry.geometry().topLeft();
    game.pressAndReleaseKey(keyboardActionMapping->keyFor(INPUT_ACTION_OPEN_INVENTORY));
    game.tick(2);
    ASSERT_EQ(current_screen_type, SCREEN_CHARACTERS);
    game.pressAndReleaseButton(BUTTON_LEFT, characterInventoryGridOrigin(GameTitle::MM8) + Pointi(cell.x * 32 + 16, cell.y * 32 + 16));
    game.tick();
    ASSERT_EQ(pParty->pPickedItem.itemId, id);
    EXPECT_EQ(captureMM8WorldItem(pParty->pPickedItem, mm8::liveInventoryContext()), purchased);
    game.pressAndReleaseButton(BUTTON_RIGHT, mm8HudPortraitPosition(0) + Pointi(31, 40));
    game.tick();
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_FALSE(hero.inventory.entry(boughtIndex));
    EXPECT_EQ(hero.inventory.size(), before.size());
    ASSERT_NO_FATAL_FAILURE(preserveInventory(hero, before));
    EXPECT_TRUE(hero.knowsSpell(spell));
    game.goToGame();
}
inline void buyShelfBook(EngineController &game, Skill skill, int slot) {
    auto &hero = pParty->pCharacters[0];
    auto &stock = pParty->mm8SpellBooksInGuilds.at(std::to_underlying(guildHouse(skill)) - std::to_underlying(HOUSE_FIRST_MAGIC_GUILD)).at(page(skill));
    const Item book = stock.at(slot);
    ASSERT_NE(book.itemId, ITEM_NULL);
    const SpellId spell = mm8::spellForSpellbook(book.itemId);
    ASSERT_FALSE(hero.knowsSpell(spell));
    ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    const auto before = inventoryRecords(hero);
    const auto shelfBefore = stock;
    const auto deadline = pParty->mm8GuildNextRefreshTime[guildHouse(skill)];
    const int fee = PriceCalculator::itemBuyingPriceForPlayer(&hero, book.GetValue(), houseTable[guildHouse(skill)].fPriceMultiplier);
    ASSERT_GT(fee, 0);
    GraphicsImage *icon = assets->getIcon(book.GetIconName());
    const Pointi point(32 + 70 * (slot % 6) + icon->width() / 2, (slot < 6 ? 206 : 352) - icon->height() / 2);
    pParty->SetGold(fee - 1);
    game.pressAndReleaseButton(BUTTON_LEFT, point);
    game.tick();
    EXPECT_EQ(pParty->GetGold(), fee - 1);
    EXPECT_EQ(hero.inventory.size(), before.size());
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_EQ(pParty->mm8GuildNextRefreshTime[guildHouse(skill)], deadline);
    ASSERT_NO_FATAL_FAILURE(preserveInventory(hero, before));
    for (int i = 0; i < 12; ++i)
        EXPECT_EQ(captureMM8WorldItem(stock[i], mm8::liveInventoryContext()),
                  captureMM8WorldItem(shelfBefore[i], mm8::liveInventoryContext())) << i;
    EXPECT_FALSE(hero.knowsSpell(spell));
    pParty->SetGold(fee);
    game.pressAndReleaseButton(BUTTON_LEFT, point);
    game.tick();
    EXPECT_EQ(pParty->GetGold(), 0);
    EXPECT_EQ(stock[slot].itemId, ITEM_NULL);
    EXPECT_EQ(hero.inventory.size(), before.size() + 1);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    ASSERT_NO_FATAL_FAILURE(preserveInventory(hero, before));
    EXPECT_EQ(pParty->mm8GuildNextRefreshTime[guildHouse(skill)], deadline);
    for (int i = 0; i < 12; ++i)
        if (i != slot)
            EXPECT_EQ(captureMM8WorldItem(stock[i], mm8::liveInventoryContext()),
                      captureMM8WorldItem(shelfBefore[i], mm8::liveInventoryContext())) << i;
    auto entries = hero.inventory.entries(book.itemId);
    const auto bought = std::ranges::find_if(entries, [&](auto entry) {
        return std::ranges::none_of(before, [&](const auto &old) { return old.first == entry.index(); });
    });
    ASSERT_NE(bought, entries.end());
    const int boughtIndex = (*bought).index();
    EXPECT_EQ(captureMM8WorldItem(**bought, mm8::liveInventoryContext()),
              captureMM8WorldItem(book, mm8::liveInventoryContext()));
    EXPECT_FALSE(hero.knowsSpell(spell));
    game.goToGame();
    ASSERT_NO_FATAL_FAILURE(readPurchasedBook(game, boughtIndex, spell, before));
}
inline void buyAndLearn(EngineController &game, Skill skill, int nativeSpell) {
    auto &hero = pParty->pCharacters[0];
    const SpellId spell = *mm8::engineSpell(nativeSpell);
    ASSERT_EQ(skillForSpell(spell), skill);
    ASSERT_TRUE(hero.getSkillValue(skill));
    ASSERT_FALSE(hero.knowsSpell(spell));
    enterGuild(game, guildMap(skill), guildHouse(skill));
    pressGuildOption(game, shelfOption(skill)); // Native generation first establishes all stock and its deadline.
    auto &stock = pParty->mm8SpellBooksInGuilds.at(std::to_underlying(guildHouse(skill)) - std::to_underlying(HOUSE_FIRST_MAGIC_GUILD)).at(page(skill));
    // Declared one-slot stock fixture selects a castable novice book; it does not grant inventory, skill or spell.
    // Native random stock generation is covered separately. All sale, payment, reading and casting here is real input.
    const ItemId id = static_cast<ItemId>(399 + nativeSpell);
    stock[0].Reset();
    mm8::setItemIdIntoNull(&stock[0], id, std::to_underlying(ITEM_IDENTIFIED));
    game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
    game.tick();
    pressGuildOption(game, shelfOption(skill));
    ASSERT_NO_FATAL_FAILURE(buyShelfBook(game, skill, 0));
}
inline void buyGeneratedNovice(EngineController &game, Skill skill) {
    auto &hero = pParty->pCharacters[0];
    enterGuild(game, guildMap(skill), guildHouse(skill));
    pressGuildOption(game, shelfOption(skill));
    auto &stock = pParty->mm8SpellBooksInGuilds.at(std::to_underlying(guildHouse(skill)) - std::to_underlying(HOUSE_FIRST_MAGIC_GUILD)).at(page(skill));
    int slot = -1;
    for (int generation = 0; generation < 8 && slot == -1; ++generation) {
        for (int i = 0; i < 12; ++i)
            if (stock[i].itemId != ITEM_NULL && mm8::spellbookMastery(stock[i].itemId) == MASTERY_NOVICE &&
                !hero.knowsSpell(mm8::spellForSpellbook(stock[i].itemId))) {
                slot = i;
                break;
            }
        if (slot != -1)
            break;
        // A declared expired deadline requests another original stock roll; no slot contents are supplied here.
        pParty->mm8GuildNextRefreshTime[guildHouse(skill)] = Time();
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick();
        pressGuildOption(game, shelfOption(skill));
    }
    ASSERT_GE(slot, 0);
    ASSERT_NO_FATAL_FAILURE(buyShelfBook(game, skill, slot));
}
inline void acquire(EngineController &game, Path path) {
    for (Skill skill : selfSkills)
        learnSkill(game, skill);
    learnSkill(game, pathSkill(path));
    const Skill opposite = path == Path::MINOTAUR_PATH_LIGHT ? SKILL_DARK : SKILL_LIGHT;
    enterGuild(game, guildMap(opposite), guildHouse(opposite));
    pressGuildOption(game, DIALOGUE_LEARN_SKILLS);
    EXPECT_FALSE(hasOption(learnOption(opposite)));
    EXPECT_EQ(pParty->pCharacters[0].maxSkillMastery(opposite), MASTERY_NONE);
    EXPECT_EQ(pParty->pCharacters[0].getSkillValue(opposite), CombinedSkillValue::none());
    game.goToGame();
    for (Skill skill : selfSkills)
        buyGeneratedNovice(game, skill);
    buyGeneratedNovice(game, pathSkill(path));
    if (!pParty->pCharacters[0].knowsSpell(*mm8::engineSpell(45)))
        buyAndLearn(game, SKILL_SPIRIT, 45); // Detect Life.
    if (!pParty->pCharacters[0].knowsSpell(*mm8::engineSpell(58)))
        buyAndLearn(game, SKILL_MIND, 58); // Mind Resistance; no creature target required.
    if (!pParty->pCharacters[0].knowsSpell(*mm8::engineSpell(69)))
        buyAndLearn(game, SKILL_BODY, 69); // Body Resistance.
    if (!pParty->pCharacters[0].knowsSpell(*mm8::engineSpell(path == Path::MINOTAUR_PATH_LIGHT ? 78 : 90)))
        buyAndLearn(game, pathSkill(path), path == Path::MINOTAUR_PATH_LIGHT ? 78 : 90); // Light Bolt / Toxic Cloud.
}
inline void cast(EngineController &game, SpellId spell) {
    auto &hero = pParty->pCharacters[0];
    ASSERT_TRUE(hero.knowsSpell(spell));
    // Waiting for native recovery is a consumer fixture, not a reset to manufacture a successful cast.
    for (int frame = 0; frame < 1000 && hero.timeToRecovery > 0_ticks; ++frame)
        game.tick();
    ASSERT_EQ(hero.timeToRecovery, 0_ticks);
    int target = -1;
    if (spell == SPELL_LIGHT_LIGHT_BOLT || spell == SPELL_DARK_TOXIC_CLOUD) {
        // Declared target placement. Spell acquisition and the native actor-target prompt remain ordinary input.
        const auto island = pMapTable->GetMapInfo("out01.odm");
        if (engine->_currentLoadedMapId != island)
            game.teleportTo(island, Vec3f(0, 0, 10000), 0);
        const auto start = MapDestination(island, MAP_START_POINT_PARTY).resolvePlacement();
        ASSERT_TRUE(start);
        game.teleportTo(island, start->pos, start->yaw * 90 / 512, start->pitch * 90 / 512);
        for (Actor &actor : pActors)
            actor.aiState = Removed;
        const Vec3f forward(TrigLUT.cos(pParty->_viewYaw), TrigLUT.sin(pParty->_viewYaw), 0);
        Actor *dummy = game.spawnMonster(pParty->pos + forward * 300, static_cast<MonsterId>(4), SPAWN_DUMMY);
        ASSERT_NE(dummy, nullptr);
        target = dummy->id;
        game.tick();
        game.pointMouseAtActor(target);
        ASSERT_EQ(engine->PickMouseForTargeting().pid, Pid::actor(target));
    }
    const int before = hero.mana;
    game.castSpell(0, spell); // Actual book open, school tab, selection and confirm buttons.
    game.tick();
    if (target >= 0) {
        ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
        EXPECT_EQ(hero.mana, before);
        game.pointMouseAtActor(target);
        ASSERT_EQ(engine->PickMouseForTargeting().pid, Pid::actor(target));
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick(2);
        EXPECT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
    }
    EXPECT_EQ(current_screen_type, SCREEN_GAME);
    EXPECT_EQ(hero.mana, before - pSpellDatas[spell].mana_per_skill[hero.getSkillValue(skillForSpell(spell)).mastery()]);
    EXPECT_GT(hero.timeToRecovery, 0_ticks);
    if (spell == SPELL_SPIRIT_DETECT_LIFE)
        EXPECT_TRUE(pParty->pPartyBuffs[PARTY_BUFF_DETECT_LIFE].Active());
    if (spell == SPELL_MIND_PROTECTION_FROM_MIND)
        EXPECT_TRUE(pParty->pPartyBuffs[PARTY_BUFF_RESIST_MIND].Active());
    if (spell == SPELL_BODY_PROTECTION_FROM_BODY)
        EXPECT_TRUE(pParty->pPartyBuffs[PARTY_BUFF_RESIST_BODY].Active());
}
inline std::array<unsigned int, 6> topics(const NPCData &npc) {
    return {npc.dialogue_1_evt_id, npc.dialogue_2_evt_id, npc.dialogue_3_evt_id,
            npc.dialogue_4_evt_id, npc.dialogue_5_evt_id, npc.dialogue_6_evt_id};
}
inline int grandmasterTopic(Skill skill) {
    const auto &rules = mm8::masteryTrainingRules();
    for (int event = 300; event <= 416; ++event) {
        const auto topic = mm8::decodeMasteryTrainingTopic(rules, event);
        if (topic && topic->skill == skill && topic->mastery == MASTERY_GRANDMASTER)
            return event;
    }
    throw Exception("No original Grandmaster topic");
}
inline void askTeacher(EngineController &game, Skill skill) {
    const int topic = grandmasterTopic(skill);
    const auto teacher = std::ranges::find_if(pNPCStats->pNPCData, [topic](const NPCData &npc) {
        return std::ranges::contains(topics(npc), static_cast<unsigned int>(topic));
    });
    ASSERT_NE(teacher, pNPCStats->pNPCData.end());
    std::string map;
    for (MapId mapId : pMapTable->pInfos.indices()) {
        const auto &file = pMapTable->pInfos[mapId].fileName;
        if (!file.ends_with(".odm"))
            continue;
        auto events = EvtProgram::load(engine->resources()->eventsData(file.substr(0, file.size() - 4) + ".evt"), GameTitle::MM8);
        for (auto trigger : events.enumerateTriggers(EVENT_SpeakInHouse))
            if (events.instruction(trigger.eventId, trigger.eventStep).data.house_id == teacher->house)
                map = file;
    }
    ASSERT_FALSE(map.empty());
    pack_test::enterOutdoorHouse(game, map, teacher->house);
    const auto resident = std::ranges::find(houseNpcs, &*teacher, &HouseNpcDesc::npc);
    ASSERT_NE(resident, houseNpcs.end());
    if (currentHouseNpc != resident - houseNpcs.begin()) {
        game.pressGuiButton(fmt::format("House_Npc{}", resident - houseNpcs.begin()));
        game.tick();
    }
    const auto fields = topics(*teacher);
    const auto slot = std::ranges::find(fields, static_cast<unsigned int>(topic)) - fields.begin();
    pack_test::pressHouseDialogue(game, static_cast<DialogueId>(std::to_underlying(DIALOGUE_SCRIPTED_LINE_1) + slot));
}
inline std::string learnLabel() {
    if (pDialogueWindow)
        for (const GUIButton *button : pDialogueWindow->vButtons)
            if (button->msg_param == std::to_underlying(DIALOGUE_MASTERY_TEACHER_LEARN))
                return button->label;
    return {};
}
inline void promoteFixture(EngineController &game, Path path) {
    game.runGameRoutine([path] {
        const auto roster = pParty->pCharacters.rosterIdAt(0);
        const std::array requests = {mm8::CharacterClassTransitionRequest{
            pParty->pCharacters.mm8BindingForRoster(roster).instanceId,
            mm8::characterClassIdentity(pParty->pCharacters[0]), mm8::enhancedMinotaurClass(path, true)}};
        auto transition = mm8::prepareCharacterClassPromotions(requests);
        ASSERT_TRUE(transition.commit()); // Declared promotion fixture, not a quest claim.
    });
}
} // namespace minotaur_consumer_test
