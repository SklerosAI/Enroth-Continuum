#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "MM8FortuneTestHelpers.h"
#include "MM8EnvironmentTestHelpers.h"
#include "Application/GameConfig.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/LocationFunctions.h"
#include "Engine/MM8/MM8CharacterClass.h"
#include "Engine/MM8/MM8TravelRules.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Resources/ResourceManager.h"
#include "Engine/mm7_data.h"
#include "Engine/Tables/ItemTable.h"
#include "Engine/Tables/MapTable.h"
#include "Engine/Tables/NPCTable.h"
#include "GUI/GUIButton.h"
#include "GUI/GUIDialogues.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/Books/TownPortalBook.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UIGame.h"
#include "GUI/UI/UITransition.h"
#include "Utility/Exception.h"
#include "Utility/ScopeGuard.h"

namespace quest_repairs_test {
struct Heart {
    std::string_view dungeon;
    std::string_view outside;
    int item;
    int claimed;
    int complete;
    Vec3f position;
    int floor;
};
inline const std::array<Heart, 2> hearts = {{
    {"d27.blv", "elema.odm", 608, 243, 207, {1657, 182, 776}, 696},
    {"d29.blv", "elemf.odm", 606, 242, 205, {544, 4384, 2152}, 2048},
}};
inline void policies(bool heart, bool guard, bool topic) {
    // Before creation/fresh load: native autosaves must initialize complete original actor material.
    engine->config->debug.NoActors.setValue(false);
    engine->config->debug.NoDecorations.setValue(false);
    engine->config->debug.NoDamage.setValue(true); // Actor records stay present; unrelated combat cannot alter a transaction.
    auto &config = engine->config->gameplay;
    config.FixMM8HeartDepartureRewards.setValue(heart);
    config.FixMM8GuardHostilityReload.setValue(guard);
    config.FixMM8DragonHuntingTopic.setValue(topic);
    // Explicit resource-initialization comparison fixture, not a replacement program/provider or hot-reload claim.
    engine->resources()->open(engine->config->graphics.Saturation.value(), engine->config->graphics.Lightness.value(),
                              GameTitle::MM8, true, true, true, heart, guard, topic);
}
inline void isolate() {
    for (Actor &actor : pActors)
        actor.aiState = Removed;
}
inline void begin(EngineController &game, bool heart = true, bool guard = true, bool topic = true) {
    policies(heart, guard, topic);
    ASSERT_NO_FATAL_FAILURE(fortune_test::createHero(game, CLASS_MM8_NECROMANCER));
    engine->config->gameplay.MM8MonsterLootRerollInGame.setValue(false);
    engine->config->gameplay.MM8OtherLootRerollInGame.setValue(false);
    isolate();
    // Declared caster prerequisite/class transaction, not quest promotion, training, spell acquisition or level-up proof.
    const auto source = mm8::characterClassIdentity(pParty->pCharacters.rosterAt(0));
    const std::array request = {mm8::CharacterClassTransitionRequest{
        pParty->pCharacters.mm8BindingForRoster(0).instanceId, source, {1, std::nullopt}}};
    auto promotion = mm8::prepareCharacterClassPromotions(request);
    ASSERT_TRUE(promotion.commit());
    auto &hero = pParty->pCharacters.rosterAt(0);
    hero.uLevel = 50;
    hero.health = hero.GetMaxHealth();
    hero.setSkillValue(SKILL_WATER, CombinedSkillValue(10, MASTERY_GRANDMASTER));
    hero.setSpellKnown(SPELL_WATER_TOWN_PORTAL);
    hero.mana = hero.GetMaxMana();
    ASSERT_GE(hero.mana, 200);
    pParty->_questBits.set(static_cast<QuestBit>(180)); // Declared Raven fountain permission, no fountain acquisition claim.
}
inline constexpr std::array<size_t, 5> recipients = {0, 7, 11, 28, 49};
inline void recipientFixture() {
    // Declared legal retained occupancy/condition fixture, not recruitment or cure acquisition.
    pack_test::setOrder(recipients, 0);
    for (auto &body : pParty->pCharacters) {
        body.conditions.resetAll();
        body.health = body.GetMaxHealth();
    }
    auto &down = pParty->pCharacters.rosterAt(49);
    down.conditions.set(CONDITION_UNCONSCIOUS, pParty->GetPlayingTime());
    down.health = 0;
    for (size_t slot = 0; slot < pParty->pCharacters.size(); ++slot)
        GameUI_ReloadPlayerPortraits(slot, pParty->pCharacters[slot].uCurrentFace);
}
inline std::array<uint64_t, 5> experience(const Party &party) {
    std::array<uint64_t, 5> result;
    for (size_t i = 0; i < recipients.size(); ++i)
        result[i] = party.pCharacters.rosterAt(recipients[i]).experience;
    return result;
}
inline void expectExperience(const std::array<uint64_t, 5> &before, uint64_t reward) {
    for (size_t i = 0; i < recipients.size(); ++i)
        EXPECT_EQ(pParty->pCharacters.rosterAt(recipients[i]).experience, before[i] + reward);
}
inline void waitReady(EngineController &game) {
    for (int frame = 0; frame < 1200 && pParty->pCharacters.rosterAt(0).timeToRecovery > 0_ticks; ++frame)
        game.tick();
    ASSERT_EQ(pParty->pCharacters.rosterAt(0).timeToRecovery, 0_ticks);
}
inline void selectReadyHero(EngineController &game) {
    game.goToGame();
    ASSERT_NO_FATAL_FAILURE(waitReady(game));
    if (!pParty->hasActiveCharacter() || pParty->activeCharacterIndex() != 0) {
        game.pressAndReleaseKey(PlatformKey::KEY_DIGIT_1);
        game.tick(2);
    }
    ASSERT_TRUE(pParty->hasActiveCharacter());
    ASSERT_EQ(pParty->activeCharacterIndex(), 0);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}
inline void portalOut(EngineController &game) {
    game.goToGame();
    ASSERT_NO_FATAL_FAILURE(waitReady(game));
    const auto owned = ore_test::ownedItems(*pParty);
    const auto cursor = ore_test::nativeItem(pParty->pPickedItem);
    const int mana = pParty->pCharacters.rosterAt(0).mana;
    const int gold = pParty->GetGold();
    ASSERT_GE(mana, 20);
    game.castSpell(0, SPELL_WATER_TOWN_PORTAL);
    game.tick(2);
    ASSERT_NE(dynamic_cast<GUIWindow_TownPortalBook *>(pGUIWindow_CurrentMenu.get()), nullptr);
    const auto &town = mm8::travelRules().townPortal[1];
    ASSERT_EQ(town.map, 2);
    const Pointi click = town.iconPos + Pointi(10, 10);
    game.moveMouse(click);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, click);
    game.tick();
    game.skipLoadingScreen();
    game.goToGame();
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out02.odm"));
    isolate();
    EXPECT_EQ(pParty->pCharacters.rosterAt(0).mana, mana - 20);
    EXPECT_EQ(pParty->GetGold(), gold);
    EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
    EXPECT_EQ(ore_test::nativeItem(pParty->pPickedItem), cursor);
}
inline void heartMap(EngineController &game, const Heart &heart) {
    const Vec3f stand(heart.position.x - 220, heart.position.y, heart.floor + 1);
    game.teleportTo(pMapTable->GetMapInfo(heart.dungeon), stand, 0, -15);
    isolate();
    ASSERT_EQ(uCurrentlyLoadedLevelType, LEVEL_INDOOR);
}
inline void takeHeart(EngineController &game, const Heart &heart) {
    ASSERT_NO_FATAL_FAILURE(heartMap(game, heart));
    // World pickup first tries the active body. Travel recovery may have selected a different companion.
    ASSERT_NO_FATAL_FAILURE(selectReadyHero(game));
    ASSERT_FALSE(pSpriteObjects.empty());
    ASSERT_EQ(pSpriteObjects[0].containing_item.itemId, static_cast<ItemId>(heart.item));
    auto source = ore_test::nativeItem(pSpriteObjects[0].containing_item);
    // Ordinary party pickup identifies zero-difficulty native items before storing the same physical record.
    ASSERT_EQ(pItemTable->items[static_cast<ItemId>(heart.item)].identifyAndRepairDifficulty, 0);
    source.setRawDword(MM8ItemDword::FLAGS, source.rawDword(MM8ItemDword::FLAGS) | std::to_underlying(ITEM_IDENTIFIED));
    const int gold = pParty->GetGold();
    const auto xp = pParty->pCharacters.rosterAt(0).experience;
    ASSERT_EQ(ore_test::countItem(*pParty, static_cast<ItemId>(heart.item)), 0);
    game.pointMouseAtSprite(0); // Genuine native world item, actual opaque picker and ordinary viewport mouse dispatch.
    game.pressAndReleaseButton(BUTTON_LEFT);
    game.tick();
    ASSERT_EQ(ore_test::countItem(*pParty, static_cast<ItemId>(heart.item)), 1);
    for (const auto &object : pSpriteObjects)
        EXPECT_FALSE(object.uObjectDescID && object.containing_item.itemId == static_cast<ItemId>(heart.item));
    if (pParty->pPickedItem.itemId != ITEM_NULL)
        ASSERT_NO_FATAL_FAILURE(ore_test::stashHeld(game));
    const auto item = pParty->pCharacters.rosterAt(0).inventory.find(static_cast<ItemId>(heart.item));
    ASSERT_TRUE(item);
    EXPECT_EQ(ore_test::nativeItem(*item), source);
    EXPECT_EQ(pParty->GetGold(), gold);
    EXPECT_EQ(pParty->pCharacters.rosterAt(0).experience, xp);
}
inline void clickIndoorEvent(EngineController &game, int event) {
    // MM8 refuses face events without a ready active body; the preceding Town Portal starts recovery.
    ASSERT_NO_FATAL_FAILURE(selectReadyHero(game));
    ASSERT_EQ(uCurrentlyLoadedLevelType, LEVEL_INDOOR);
    for (size_t i = 0; i < pIndoor->faces.size(); ++i) {
        const auto face = pIndoor->faces[i];
        if (face.eventId != event || !face.Clickable() || (face.attributes & FACE_EVENT_IS_HINT) ||
            face.facePlane.normal.xy().length() < 0.5f)
            continue;
        const Vec3f center = face.boundingBox.center();
        const Vec2f normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
        for (int side : {1, -1}) {
            const Vec3f stand(center.x + side * normal.x * 180, center.y + side * normal.y * 180, face.boundingBox.z1 + 6);
            if (!pIndoor->GetSector(stand))
                continue;
            const auto delta = center.xy() - stand.xy();
            const int yaw = std::lround(std::atan2(delta.y, delta.x) * 180 / std::numbers::pi);
            const int pitch = std::clamp<int>(std::lround(std::atan2(center.z - stand.z - pParty->eyeLevel, delta.length()) *
                180 / std::numbers::pi), -40, 40);
            game.teleportTo(engine->_currentLoadedMapId, stand, yaw, pitch);
            pParty->velocity = {};
            try {
                game.pointMouseAtFace(i);
            } catch (const Exception &) {
                continue;
            }
            if (engine->PickMouseForInteraction().pid != Pid::face(i))
                continue; // Visibility alone does not prove that the original face is within interaction reach.
            game.pressAndReleaseButton(BUTTON_LEFT);
            game.tick();
            if (current_screen_type != SCREEN_GAME)
                return;
        }
    }
    throw Exception("No native indoor event{} face opened its player surface", event);
}
inline void ordinaryHeartExit(EngineController &game, const Heart &heart) {
    ASSERT_NO_FATAL_FAILURE(clickIndoorEvent(game, 501));
    ASSERT_EQ(current_screen_type, SCREEN_INPUT_BLV);
    game.pressGuiButton("Transition_Yes");
    game.tick();
    game.skipLoadingScreen();
    game.goToGame();
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo(heart.outside));
    isolate();
}
inline void expectHeart(const Heart &heart, bool claimed) {
    EXPECT_EQ(pParty->_questBits[static_cast<QuestBit>(heart.claimed)], claimed);
    EXPECT_EQ(pParty->_questBits[static_cast<QuestBit>(heart.complete)], claimed);
    EXPECT_EQ(ore_test::countItem(*pParty, static_cast<ItemId>(heart.item)), 1);
}
inline void topicDeparture(EngineController &game, bool fixed, bool prerequisite = true) {
    if (prerequisite)
        pParty->_questBits.set(static_cast<QuestBit>(21));
    else
        pParty->_questBits.reset(static_cast<QuestBit>(21));
    const auto nativeHouse = pNPCStats->pNPCData[65].house;
    const auto nativeTopic = pNPCStats->pNPCData[65].dialogue_1_evt_id;
    game.teleportTo(pMapTable->GetMapInfo("d16.blv"), {0, 0, 1000}, 0);
    isolate();
    ASSERT_NO_FATAL_FAILURE(portalOut(game)); // Native D16 leave10, never a direct callback or NPC mutation.
    EXPECT_EQ(pNPCStats->pNPCData[65].house, prerequisite ? static_cast<HouseId>(175) : nativeHouse);
    EXPECT_EQ(pNPCStats->pNPCData[65].dialogue_1_evt_id, prerequisite && fixed ? 116u : nativeTopic);
}
inline std::string topicButton() {
    if (pDialogueWindow)
        for (const auto *button : pDialogueWindow->vButtons)
            if (button->msg == UIMSG_SelectHouseNPCDialogueOption && button->msg_param == std::to_underlying(DIALOGUE_SCRIPTED_LINE_1))
                return button->id;
    return {};
}
inline void talkTopic(EngineController &game, bool fixed, bool press = true) {
    // Native D09 door171 opens house175; these prior-story flags avoid its later topic replacement branches.
    for (int bit : {19, 20, 34, 37, 57})
        pParty->_questBits.reset(static_cast<QuestBit>(bit));
    game.teleportTo(pMapTable->GetMapInfo("d09.blv"), {-1752, 1402, 449}, 0);
    isolate();
    ASSERT_NO_FATAL_FAILURE(clickIndoorEvent(game, 171));
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    ASSERT_NE(window_SpeakInHouse, nullptr);
    ASSERT_EQ(window_SpeakInHouse->houseId(), static_cast<HouseId>(175));
    const auto npc = std::ranges::find(houseNpcs, &pNPCStats->pNPCData[65], &HouseNpcDesc::npc);
    ASSERT_NE(npc, houseNpcs.end());
    const int index = static_cast<int>(npc - houseNpcs.begin());
    if (currentHouseNpc != index) {
        game.pressGuiButton(fmt::format("House_Npc{}", index));
        game.tick();
    }
    ASSERT_EQ(houseNpcs.at(currentHouseNpc).npc, &pNPCStats->pNPCData[65]);
    if (!fixed) {
        EXPECT_TRUE(topicButton().empty());
        return;
    }
    ASSERT_EQ(pNPCStats->pNPCData[65].dialogue_1_evt_id, 116u);
    ASSERT_FALSE(topicButton().empty());
    if (!press)
        return;
    const auto owned = ore_test::ownedItems(*pParty);
    const auto xp = pParty->pCharacters.rosterAt(0).experience;
    const int gold = pParty->GetGold();
    current_npc_text.clear();
    game.pressGuiButton(topicButton());
    game.tick(2);
    // Native global116 is informational only. Its actual click must display its native message, not mutate progress.
    EXPECT_EQ(current_npc_text, pNPCTopics[183].pText);
    EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
    EXPECT_EQ(pParty->GetGold(), gold);
    EXPECT_EQ(pParty->pCharacters.rosterAt(0).experience, xp);
    game.goToGame();
}
inline int guard() {
    for (const Actor &actor : pActors)
        if ((actor.group == 8 || actor.group == 11) && actor.aiState != Removed && actor.aiState != Disabled && actor.hp > 0)
            return actor.id;
    throw Exception("Native Smuggler's Cove has no living guard in its active native group");
}
inline void enterCove(EngineController &game) {
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out02.odm"));
    ASSERT_NO_FATAL_FAILURE(selectReadyHero(game));
    const auto &entrance = engine->_localEventMap.function(501);
    ASSERT_TRUE(std::ranges::any_of(entrance, [](const EvtInstruction &ir) {
        return ir.opcode == EVENT_MoveToMap && pMapTable->GetMapInfo(ir.str) == pMapTable->GetMapInfo("d07.blv");
    }));
    int authored = 0, eligible = 0, waterApproaches = 0, pointFailures = 0, pidFailures = 0, clicks = 0;
    std::string lastPointFailure, lastClick, otherScreens;
    for (size_t faceId = 0; faceId < pOutdoor->faces.size(); ++faceId) {
        const BLVFace face = pOutdoor->faces[faceId];
        authored += face.eventId == 501;
        if (face.eventId != 501 || !face.Clickable() || (face.attributes & FACE_EVENT_IS_HINT) ||
            face.facePlane.normal.xy().length() < 0.5f)
            continue;
        ++eligible;
        const Vec3f center = face.boundingBox.center();
        const Vec2f normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
        for (int side : {1, -1}) {
            for (int distance : {100, 180, 250, 320}) {
                Vec3f stand(center.x + side * normal.x * distance, center.y + side * normal.y * distance,
                    face.boundingBox.z1 + 1);
                bool water = false;
                int floorFace = -1;
                stand.z = ODM_GetFloorLevel(stand, &water, &floorFace) + 1;
                if (water) {
                    ++waterApproaches;
                    continue;
                }
                const Vec2f delta = center.xy() - stand.xy();
                const int yaw = std::lround(std::atan2(delta.y, delta.x) * 180 / std::numbers::pi);
                const int aim = std::clamp<int>(std::lround(std::atan2(center.z - stand.z - pParty->eyeLevel,
                    delta.length()) * 180 / std::numbers::pi), -40, 40);
                for (int pitch : {aim, 0, -20, 20}) {
                    pParty->velocity = {};
                    game.teleportTo(engine->_currentLoadedMapId, stand, yaw, pitch);
                    pParty->velocity = {};
                    game.tick(2); // Settle on the original terrain/model floor before picking the entrance.
                    try {
                        game.pointMouseAtFace(faceId);
                    } catch (const Exception &e) {
                        ++pointFailures;
                        lastPointFailure = e.what();
                        continue;
                    }
                    const auto pick = engine->PickMouseForInteraction();
                    if (pick.pid != Pid::face(faceId)) {
                        ++pidFailures;
                        continue;
                    }
                    const auto before = fmt::format("face={} screen={} active={} recovery={} inputBlocked={} pid={}/{} depth={} pos={},{},{}",
                        faceId, std::to_underlying(current_screen_type), pParty->hasActiveCharacter() ? pParty->activeCharacterIndex() : -1,
                        pParty->pCharacters[0].timeToRecovery.ticks(), bool(engineFlags & ENGINE_SKIP_NEXT_USER_INPUT), std::to_underlying(pick.pid.type()), pick.pid.id(), pick.depth,
                        pParty->pos.x, pParty->pos.y, pParty->pos.z);
                    ++clicks;
                    game.pressAndReleaseButton(BUTTON_LEFT);
                    game.tick();
                    const auto firstScreen = current_screen_type;
                    game.tick();
                    if (firstScreen != SCREEN_GAME || current_screen_type != SCREEN_GAME)
                        otherScreens += fmt::format("{}/{};", std::to_underlying(firstScreen), std::to_underlying(current_screen_type));
                    lastClick = fmt::format("{} -> screen1={} screen2={} active={} map={} pos={},{},{}", before,
                        std::to_underlying(firstScreen), std::to_underlying(current_screen_type), pParty->hasActiveCharacter() ? pParty->activeCharacterIndex() : -1,
                        std::to_underlying(engine->_currentLoadedMapId), pParty->pos.x, pParty->pos.y, pParty->pos.z);
                    if (current_screen_type == SCREEN_INPUT_BLV)
                        return;
                    if (current_screen_type != SCREEN_GAME)
                        game.goToGame();
                }
            }
        }
    }
    throw Exception("No original Cove entrance transition: authored={} eligible={} water={} pointFailures={} pidFailures={} clicks={} otherScreens={} lastPoint={} lastClick={}",
        authored, eligible, waterApproaches, pointFailures, pidFailures, clicks, otherScreens, lastPointFailure, lastClick);
}
inline void guardMap(EngineController &game) {
    pParty->_questBits.set(static_cast<QuestBit>(10)); // Declared native pre-crime story branch, not earned hostility.
    pParty->_questBits.reset(static_cast<QuestBit>(231));
    if (engine->_currentLoadedMapId != pMapTable->GetMapInfo("out02.odm"))
        ASSERT_NO_FATAL_FAILURE(portalOut(game));
    ASSERT_NO_FATAL_FAILURE(enterCove(game)); // Native Cove entrance, not a forced reinitialization.
    ASSERT_EQ(current_screen_type, SCREEN_INPUT_BLV);
    game.pressGuiButton("Transition_Yes");
    game.tick();
    game.skipLoadingScreen();
    game.goToGame();
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("d07.blv"));
    const int selected = guard();
    for (Actor &actor : pActors)
        if (actor.id != selected)
            actor.aiState = Removed; // Encounter isolation; native callbacks alone choose/enable group8 versus group11.
}
inline void hitGuard(EngineController &game) {
    const int id = guard();
    auto &actor = pActors[id];
    ASSERT_FALSE(actor.attributes & ACTOR_AGGRESSOR);
    const auto pos = actor.pos;
    game.teleportTo(engine->_currentLoadedMapId, pos + Vec3f(-180, 0, 1), 0, -25);
    ASSERT_NO_FATAL_FAILURE(waitReady(game));
    ASSERT_NO_FATAL_FAILURE(selectReadyHero(game)); // A travel recovery can have selected a stronger companion.
    const int hp = actor.hp;
    const auto owned = ore_test::ownedItems(*pParty);
    const int gold = pParty->GetGold();
    for (int attempt = 0; attempt < 8 && pActors[id].hp == hp; ++attempt) {
        const auto stand = pActors[id].pos + Vec3f(-180, 0, 1);
        ASSERT_NE(pIndoor->GetSector(stand), 0);
        game.teleportTo(engine->_currentLoadedMapId, stand, 0, -25);
        ASSERT_NO_FATAL_FAILURE(selectReadyHero(game));
        game.pointMouseAtActor(id);
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick();
        ASSERT_NO_FATAL_FAILURE(waitReady(game));
    }
    ASSERT_LT(pActors[id].hp, hp);
    ASSERT_GT(pActors[id].hp, 0);
    EXPECT_TRUE(pActors[id].attributes & ACTOR_AGGRESSOR);
    EXPECT_EQ(ore_test::ownedItems(*pParty), owned);
    EXPECT_EQ(pParty->GetGold(), gold);
}
inline void expectGuard(bool hostile) {
    auto &actor = pActors[guard()];
    EXPECT_EQ(static_cast<bool>(actor.attributes & ACTOR_AGGRESSOR), hostile);
    if (hostile)
        EXPECT_EQ(actor.GetActorsRelation(nullptr), HOSTILITY_LONG);
}
inline void observeGuardAI(EngineController &game, bool hostile) {
    const int id = guard();
    const auto pos = pActors[id].pos;
    game.teleportTo(engine->_currentLoadedMapId, pos + Vec3f(-180, 0, 1), 0);
    bool attacked = false;
    for (int frame = 0; frame < 600; ++frame) {
        game.tick();
        const auto state = pActors[id].aiState;
        attacked |= state == AttackingMelee || state == AttackingRanged1 || state == AttackingRanged2 ||
                    state == AttackingRanged3 || state == AttackingRanged4;
        if (attacked)
            break;
    }
    EXPECT_EQ(attacked, hostile);
}
} // namespace quest_repairs_test
