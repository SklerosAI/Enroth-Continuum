#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "MM8DarkElfPromotionTestHelpers.h"
#include "MM8QuestRepairsTestHelpers.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/MM8/MM8Dragoon.h"
#include "Engine/MM8/MM8EnhancedMinotaur.h"
#include "Engine/MM8/MM8SessionPack.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/Tables/PortraitFrameTable.h"
#include "Engine/Spells/CastSpellInfo.h"
#include "GUI/UI/UIDialogue.h"
#include "Utility/Math/TrigLut.h"

namespace final_quest_test {
inline constexpr std::array<size_t, 5> order = {0, 7, 11, 28, 49};
inline constexpr std::array<size_t, 5> reordered = {0, 49, 11, 7, 28};
inline void policies(EngineController &game, bool cauri = true, bool dyson = true) {
    game.goToMainMenu();
    engine->config->debug.NoActors.setValue(false);
    engine->config->debug.NoDamage.setValue(true);
    engine->config->gameplay.FixMM8CauriRescue.setValue(cauri);
    engine->config->gameplay.FixMM8DysonRecruitment.setValue(dyson);
    engine->resources()->open(engine->config->graphics.Saturation.value(), engine->config->graphics.Lightness.value(),
                              GameTitle::MM8, true, true, true, true, true, true, cauri, dyson);
    engine->_globalEventMap = EvtProgram::load(engine->resources()->eventsData("global.evt"), GameTitle::MM8);
    // Explicit detached resource-initialization fixture before creation/load. Use the ordinary pack loader, exact
    // authored NPC definitions, selected program and builtin flags. This is not a running-session hot-reload API.
    const auto &previous = engine->_mm8SessionResources->view();
    const auto classes = copyProfileNativeClasses(*previous.classForms);
    const Blob games = dfs->read("data/games.lod");
    MM8SessionResourceInputs inputs{games, previous.portraits, *pItemTable, *pMapTable, *pPortraitFrameTable, *pNPCStats,
        *pOverlayTable, *pMonsterStats, *pMonsterList, *pObjectTable, *pSpriteFrameTable, *pSpellStats, *pHostilityTable};
    inputs.additionalNpcDomains = previous.additionalNpcDomains;
    engine->_mm8SessionResources = mm8::loadMM8SessionPack(GameTitle::MM8, inputs, *ufs, classes, engine->_globalEventMap, pNPCTopics);
}
inline void begin(EngineController &game, bool cauri = true, bool dyson = true) {
    ASSERT_NO_FATAL_FAILURE(policies(game, cauri, dyson));
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game, CLASS_MM8_DARK_ELF));
    quest_repairs_test::isolate();
}
inline void subjects() {
    // Declared legal retained formation/learned-spell prerequisites. No acquisition, recruitment or promotion claim.
    const Character created = pParty->pCharacters.rosterAt(0);
    for (size_t roster : order) {
        if (roster)
            pParty->pCharacters.rosterAt(roster) = created;
        auto &body = pParty->pCharacters.rosterAt(roster);
        body.uLevel = 30;
        body.setSkillValue(SKILL_FIRE, CombinedSkillValue(1, MASTERY_NOVICE));
        body.setSpellKnown(SPELL_FIRE_FIRE_BOLT, true);
        body.mana = body.GetMaxMana();
        body.health = body.GetMaxHealth();
    }
    pack_test::setOrder(order, 0);
}
inline void builtinHonorarySubjects() {
    const auto &forms = *engine->_mm8SessionResources->view().classForms;
    for (const auto &[roster, identity] : {std::pair{size_t(7), mm8::dragoonClass(false)},
         std::pair{size_t(11), mm8::enhancedMinotaurClass(mm8::EnhancedMinotaurPath::MINOTAUR_PATH_LIGHT, false)}}) {
        if (!std::ranges::any_of(forms.registeredForms(), [&](const auto &form) {
                return identity.form && form == *identity.form;
            }))
            continue;
        // Explicit consumer setup only. The registered source is checked against the actual immutable catalog.
        (void)forms.resolve(identity.nativeShadow, identity.form);
        auto &body = pParty->pCharacters.rosterAt(roster);
        body.classType = *mm8::engineClass(identity.nativeShadow);
        body.mm8ClassForm = identity.form;
    }
}
inline void pressTopic(EngineController &game, DialogueId dialogue) {
    ASSERT_NE(pDialogueWindow, nullptr);
    const auto found = std::ranges::find_if(pDialogueWindow->vButtons, [=](const GUIButton *button) {
        return (button->msg == UIMSG_SelectHouseNPCDialogueOption || button->msg == UIMSG_SelectNPCDialogueOption) &&
               button->msg_param == std::to_underlying(dialogue);
    });
    ASSERT_NE(found, pDialogueWindow->vButtons.end()) << std::to_underlying(dialogue);
    game.pressGuiButton((*found)->id);
    game.tick(2);
}
inline void selectHouseNpc(EngineController &game, int npc) {
    const auto found = std::ranges::find(houseNpcs, &pNPCStats->pNPCData[npc], &HouseNpcDesc::npc);
    ASSERT_NE(found, houseNpcs.end());
    const int index = found - houseNpcs.begin();
    if (index != currentHouseNpc) {
        game.pressGuiButton(fmt::format("House_Npc{}", index));
        game.tick();
    }
    ASSERT_EQ(houseNpcs.at(currentHouseNpc).npc, &pNPCStats->pNPCData[npc]);
}
inline void cauriHouse(EngineController &game, int npc) {
    ASSERT_NO_FATAL_FAILURE(pack_test::enterOutdoorHouse(game, "out03.odm", static_cast<HouseId>(304), 45));
    ASSERT_NO_FATAL_FAILURE(selectHouseNpc(game, npc));
}
inline void rescue(EngineController &game, bool fixed, bool supplied = true) {
    const auto gold = pParty->GetGold();
    const auto xp = quest_repairs_test::experience(*pParty);
    ASSERT_FALSE(pParty->_questBits[static_cast<QuestBit>(39)]); // No quest-request fixture: rescue happens first.
    ASSERT_NO_FATAL_FAILURE(dark_elf_test::rescue(game, supplied));
    EXPECT_EQ(pParty->GetGold(), gold);
    EXPECT_EQ(quest_repairs_test::experience(*pParty), xp);
    if (!supplied)
        return;
    EXPECT_EQ(pNPCStats->pNPCData[55].house, static_cast<HouseId>(fixed ? 304 : 0));
    EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(40)]);
    EXPECT_EQ(pParty->_questBits[static_cast<QuestBit>(430)], !fixed);
    EXPECT_EQ(pNPCStats->pNPCData[55].dialogue_2_evt_id, 25u);
}
inline void initialReward(EngineController &game, bool fixed, bool relocated = true) {
    if (fixed && relocated)
        ASSERT_NO_FATAL_FAILURE(cauriHouse(game, 55)); // Actual second route after closing the rescue conversation.
    const auto gold = pParty->GetGold();
    const auto items = ore_test::ownedItems(*pParty);
    const auto before = dark_elf_test::subjects();
    if (fixed && relocated)
        ASSERT_NO_FATAL_FAILURE(pressTopic(game, DIALOGUE_SCRIPTED_LINE_2));
    else
        ASSERT_NO_FATAL_FAILURE(dark_elf_test::choose(game, 25));
    EXPECT_EQ(current_npc_text, pNPCTopics[26].pText);
    for (size_t roster : order) {
        const auto identity = before[roster].identity;
        const bool promote = !identity.form && identity.nativeShadow == 10;
        EXPECT_EQ(pParty->pCharacters.rosterAt(roster).experience, before[roster].body.experience + (promote ? 35000 : 25000));
        EXPECT_EQ(mm8::characterClassIdentity(pParty->pCharacters.rosterAt(roster)),
                  promote ? mm8::ClassFormIdentity(11, std::nullopt) : identity);
    }
    EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(40)]);
    EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(430)]);
    EXPECT_FALSE(pParty->_questBits[static_cast<QuestBit>(39)]);
    EXPECT_EQ(pNPCStats->pNPCData[55].house, static_cast<HouseId>(0));
    EXPECT_EQ(pNPCStats->pNPCData[55].dialogue_2_evt_id, 38u);
    EXPECT_EQ(pParty->GetGold(), gold);
    EXPECT_EQ(ore_test::ownedItems(*pParty), items);
}
inline void repeatCauri(EngineController &game) {
    const auto xp = quest_repairs_test::experience(*pParty);
    const auto items = ore_test::ownedItems(*pParty);
    const int gold = pParty->GetGold();
    ASSERT_NO_FATAL_FAILURE(cauriHouse(game, 52));
    ASSERT_NO_FATAL_FAILURE(pressTopic(game, DIALOGUE_SCRIPTED_LINE_3));
    EXPECT_EQ(current_npc_text, pNPCTopics[919].pText);
    EXPECT_EQ(quest_repairs_test::experience(*pParty), xp); // Native later-member award route grants no extra XP.
    EXPECT_EQ(ore_test::ownedItems(*pParty), items);
    EXPECT_EQ(pParty->GetGold(), gold);
}
inline void aim(EngineController &game, size_t roster, int slot) {
    game.goToGame();
    const MapId map = pMapTable->GetMapInfo("out01.odm");
    // Named arrivals resolve against the currently loaded map's original decorations. Load that material first,
    // including fresh continuations from a different map. This transit coordinate does not define cast geometry.
    if (engine->_currentLoadedMapId != map)
        game.teleportTo(map, {0, 0, 1000}, 0);
    ASSERT_EQ(engine->_currentLoadedMapId, map);
    const auto placement = MapDestination(map, MAP_START_POINT_PARTY).resolvePlacement();
    ASSERT_TRUE(placement);
    game.teleportTo(map, placement->pos, 0);
    quest_repairs_test::isolate();
    // Resolve the retained caster and wait only after the destination map and its actor isolation are established.
    auto &body = pParty->pCharacters.rosterAt(roster);
    ASSERT_EQ(pParty->pCharacters.rosterIdAt(slot), roster);
    for (int i = 0; i < 1200 && body.timeToRecovery > 0_ticks; ++i)
        game.tick();
    ASSERT_EQ(body.timeToRecovery, 0_ticks);
    ASSERT_TRUE(body.knowsSpell(SPELL_FIRE_FIRE_BOLT));
    ASSERT_GE(body.mana, pSpellDatas[SPELL_FIRE_FIRE_BOLT].mana_per_skill[MASTERY_NOVICE]);
    for (auto &sprite : pSpriteObjects)
        if (sprite.uObjectDescID && sprite.uSpellID == SPELL_FIRE_FIRE_BOLT)
            SpriteObject::Remove(&sprite - pSpriteObjects.data()); // Only the preceding controlled test projectile.
    Actor *dummy = game.spawnMonster(pParty->pos + Vec3f(1200, 0, 0), static_cast<MonsterId>(4), SPAWN_DUMMY);
    ASSERT_NE(dummy, nullptr);
    const int target = dummy->id;
    dummy->hp = 10000; // Explicit target endurance, not a natural encounter claim.
    game.tick();
    constexpr std::array<int, 5> offsets = {0, 24, 8, -8, -24};
    const Vec3f source = pParty->pos + Vec3f(0, offsets.at(slot), pParty->height / 3);
    const Vec3f delta = dummy->pos + Vec3f(0, 0, dummy->height * 0.75f) - source;
    const int expectedYaw = TrigLUT.atan2(delta.x, delta.y);
    const int mana = body.mana;
    const int gold = pParty->GetGold();
    const auto items = ore_test::ownedItems(*pParty);
    game.castSpell(slot, SPELL_FIRE_FIRE_BOLT); // Real book school, spell selection and confirmation.
    game.tick();
    ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
    game.pointMouseAtActor(target);
    ASSERT_EQ(engine->PickMouseForTargeting().pid, Pid::actor(target));
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    const auto fired = std::ranges::find_if(pSpriteObjects, [=](const SpriteObject &sprite) {
        return sprite.uObjectDescID && sprite.uSpellID == SPELL_FIRE_FIRE_BOLT &&
            sprite.spell_caster_pid == Pid(OBJECT_Character, roster) && sprite.spell_target_pid == Pid::actor(target);
    });
    ASSERT_NE(fired, pSpriteObjects.end());
    EXPECT_EQ(fired->uFacing, expectedYaw);
    EXPECT_EQ(body.mana, mana - pSpellDatas[SPELL_FIRE_FIRE_BOLT].mana_per_skill[MASTERY_NOVICE]);
    EXPECT_GT(body.timeToRecovery, 0_ticks);
    EXPECT_EQ(pParty->GetGold(), gold);
    EXPECT_EQ(ore_test::ownedItems(*pParty), items);
}
inline void dysonDoor(EngineController &game, bool select = true) {
    game.goToGame();
    game.teleportTo(pMapTable->GetMapInfo("d19.blv"), {0, 0, 1000}, 0);
    quest_repairs_test::isolate();
    ASSERT_EQ(engine->_localEventMap.instruction(203, 15).data.house_id, static_cast<HouseId>(181));
    ASSERT_NO_FATAL_FAILURE(quest_repairs_test::clickIndoorEvent(game, 203));
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    ASSERT_NE(window_SpeakInHouse, nullptr);
    ASSERT_EQ(window_SpeakInHouse->houseId(), static_cast<HouseId>(181));
    if (select) {
        ASSERT_NO_FATAL_FAILURE(selectHouseNpc(game, 11));
    } else {
        EXPECT_EQ(std::ranges::find(houseNpcs, &pNPCStats->pNPCData[11], &HouseNpcDesc::npc), houseNpcs.end());
    }
}
inline void dysonPrerequisites(bool story, bool first = true, bool second = true, bool otherStory = false) {
    // Declared native story prerequisites only. The actual door program chooses whether to expose the offer.
    pParty->_questBits.set(static_cast<QuestBit>(26), story);
    pParty->_questBits.set(static_cast<QuestBit>(28), otherStory);
    pParty->_questBits.set(static_cast<QuestBit>(89), first);
    pParty->_questBits.set(static_cast<QuestBit>(90), second);
    pParty->_questBits.reset(static_cast<QuestBit>(434));
    pNPCStats->pNPCData[11].dialogue_4_evt_id = 0; // Declared original unoffered state; not a forged offer/receipt.
}
inline void dysonOffer(EngineController &game, bool expected) {
    ASSERT_NO_FATAL_FAILURE(dysonDoor(game));
    EXPECT_EQ(pNPCStats->pNPCData[11].dialogue_4_evt_id, expected ? 634u : 0u);
    const auto found = std::ranges::find_if(pDialogueWindow->vButtons, [](const GUIButton *button) {
        return button->msg == UIMSG_SelectHouseNPCDialogueOption &&
               button->msg_param == std::to_underlying(DIALOGUE_SCRIPTED_LINE_4);
    });
    EXPECT_EQ(found != pDialogueWindow->vButtons.end(), expected);
}
inline void joinDyson(EngineController &game) {
    const auto before = pParty->pCharacters.rosterAt(34);
    const int gold = pParty->GetGold();
    const auto source = ore_test::ownedItems(*pParty);
    ASSERT_NO_FATAL_FAILURE(pressTopic(game, DIALOGUE_SCRIPTED_LINE_4));
    EXPECT_EQ(current_npc_text, pNPCTopics[197 + 2 * 34].pText);
    ASSERT_NO_FATAL_FAILURE(pressTopic(game, DIALOGUE_MM8_RECRUIT_JOIN));
    ASSERT_TRUE(pParty->pCharacters.activeIndexForRoster(34));
    EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(434)]);
    EXPECT_TRUE(pNPCStats->pNPCData[11].Hired());
    EXPECT_EQ(pParty->pCharacters.rosterAt(34).health, before.health);
    EXPECT_EQ(pParty->pCharacters.rosterAt(34).mana, before.mana);
    EXPECT_TRUE(mm8::sameQuestInventorySource(pParty->pCharacters.rosterAt(34).inventory, before.inventory));
    EXPECT_EQ(pParty->GetGold(), gold);
    // The previously inactive Dyson brings his existing physical inventory; no party item is removed/replaced.
    EXPECT_EQ(ore_test::ownedItems(*pParty), source);
}
} // namespace final_quest_test
