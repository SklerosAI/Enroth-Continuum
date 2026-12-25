#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <memory>
#include <numbers>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include <utility>

#include "Testing/Extensions/ThrowingAssertions.h"
#include "Testing/Extensions/ExpectExtensions.h"
#include "Testing/Game/TestController.h"
#include "Testing/Game/CommonTapeRecorder.h"
#include "Testing/Game/CharacterTapeRecorder.h"
#include "MM8ProfileTestHelpers.h"

#include "Application/GameConfig.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/Localization.h"
#include "Engine/MM8/MM8SessionFile.h"
#include "Engine/MM8/MM8SessionProfile.h"
#include "Engine/MM8/MM8SessionResources.h"
#include "Engine/MM8/MM8Skills.h"
#include "Engine/MM8/MM8Spells.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/NPC.h"
#include "Engine/Party.h"
#include "Engine/PriceCalculator.h"
#include "Engine/Tables/HouseTable.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "Engine/Snapshots/MM8LiveItems.h"
#include "Engine/Snapshots/MM8SessionHeader.h"
#include "Engine/Snapshots/MM8StagedSession.h"
#include "Engine/Spells/Spells.h"
#include "Engine/Tables/MapTable.h"
#include "GUI/GUIButton.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/ItemGrid.h"
#include "GUI/UI/MM8Paperdoll.h"
#include "GUI/UI/UICharacter.h"
#include "GUI/UI/UIBranchlessDialogue.h"
#include "GUI/UI/UIDialogue.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UISpell.h"
#include "Io/KeyboardActionMapping.h"
#include "Utility/Exception.h"
#include "Utility/Math/TrigLut.h"

namespace journey_test {

// Every state change in this journey is issued through ordinary input. Coordinates, face scripts, physical
// inventory owners and actor state are observations for steering/assertions, never replacement gameplay fixtures.
inline void createJourneyHero(EngineController &game) {
    game.pressGuiButton("MainMenu_NewGame");
    game.tick(2);
    for (int face = 0; face < 30 && pParty->pCharacters[0].classType != CLASS_MM8_KNIGHT; ++face) {
        game.pressGuiButton("PartyCreation_FaceNext");
        game.tick();
    }
    ASSERT_EQ(pParty->pCharacters[0].classType, CLASS_MM8_KNIGHT);
    game.pressGuiButton("PartyCreation_Name");
    game.tick();
    for (PlatformKey key : {PlatformKey::KEY_A, PlatformKey::KEY_R, PlatformKey::KEY_I}) {
        game.pressAndReleaseKey(key);
        game.tick();
    }
    game.pressAndReleaseKey(PlatformKey::KEY_RETURN);
    game.tick();
    game.pressGuiButton("PartyCreation_Skill0");
    game.tick();
    game.pressGuiButton("PartyCreation_Skill2");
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
    ASSERT_TRUE(pParty->pCharacters[0].getSkillValue(SKILL_BOW));
    game.pressGuiButton("PartyCreation_OK");
    game.skipLoadingScreen();
    game.tick(12);
    if (current_screen_type == SCREEN_NPC_DIALOGUE) {
        game.pressAndReleaseKey(PlatformKey::KEY_ESCAPE);
        game.tick(2);
    }
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

inline void phase(std::string_view name) {
    std::printf("MM8 journey phase: %.*s map=%d position=(%.0f,%.0f,%.0f) yaw=%d screen=%d minutes=%lld\n",
        static_cast<int>(name.size()), name.data(), std::to_underlying(engine->_currentLoadedMapId),
        pParty->pos.x, pParty->pos.y, pParty->pos.z, pParty->_viewYaw, std::to_underlying(current_screen_type),
        static_cast<long long>(pParty->GetPlayingTime().toMinutes()));
    std::fflush(stdout);
}

inline void tap(EngineController &game, PlatformKey key, int frames = 1) {
    game.pressKey(key);
    game.tick(frames);
    game.releaseKey(key);
    game.tick();
}

inline void closeToGame(EngineController &game) {
    for (int frame = 0; frame < 8 && current_screen_type != SCREEN_GAME; ++frame)
        tap(game, PlatformKey::KEY_ESCAPE);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

inline void alive() {
    ASSERT_EQ(uGameState, GAME_STATE_PLAYING);
    ASSERT_TRUE(std::ranges::any_of(pParty->pCharacters, [](const Character &member) { return member.CanAct(); }));
}

inline int headingError(Vec2f target) {
    const Vec2f delta = target - pParty->pos.xy();
    const int desired = TrigLUT.atan2(delta.x, delta.y);
    return ((desired - pParty->_viewYaw + 3072) & 2047) - 1024;
}

inline bool turnToward(EngineController &game, Vec2f target) {
    for (int step = 0; step < 80 && std::abs(headingError(target)) > 55; ++step) {
        if (current_screen_type == SCREEN_NPC_DIALOGUE)
            closeToGame(game); // Dagger Wound's authored greeting, acknowledged with Escape.
        tap(game, headingError(target) > 0 ? PlatformKey::KEY_LEFT : PlatformKey::KEY_RIGHT);
    }
    return std::abs(headingError(target)) <= 55;
}

inline void facePoint(EngineController &game, Vec2f target) {
    turnToward(game, target);
    ASSERT_LE(std::abs(headingError(target)), 55);
}

inline int sideStepFrames(int frames) {
    // The steps are sized for a strafe at three quarters of the walk speed. MM8 strafes outdoors at half of it.
    return uCurrentlyLoadedLevelType == LEVEL_OUTDOOR ? (frames * 3 + 1) / 2 : frames;
}

inline void walkTo(EngineController &game, Vec2f target, float tolerance = 100, std::optional<Vec2f> nativeArrival = std::nullopt) {
    const auto arrived = [&] { return nativeArrival && (pParty->pos.xy() - *nativeArrival).length() < 180; };
    const auto reachedTarget = [&] { return (target - pParty->pos.xy()).length() <= tolerance || arrived(); };
    const MapId source = engine->_currentLoadedMapId;
    const int deaths = pParty->uNumDeaths;
    float bestDistance = (target - pParty->pos.xy()).length();
    int stalled = 0;
    for (int step = 0; step < 2400 && !reachedTarget(); ++step) {
        ASSERT_NO_FATAL_FAILURE(alive());
        ASSERT_EQ(pParty->uNumDeaths, deaths) << "A route must not silently continue after party defeat";
        if (current_screen_type == SCREEN_NPC_DIALOGUE)
            closeToGame(game); // Dagger Wound's authored greeting, acknowledged with Escape.
        ASSERT_EQ(current_screen_type, SCREEN_GAME);
        ASSERT_EQ(engine->_currentLoadedMapId, source);
        const Vec2f before = pParty->pos.xy();
        const int error = headingError(target);
        if (std::abs(error) > 60) {
            tap(game, error > 0 ? PlatformKey::KEY_LEFT : PlatformKey::KEY_RIGHT);
            continue;
        }
        game.pressKey(PlatformKey::KEY_UP);
        for (int frame = 0; frame < 3 && !reachedTarget(); ++frame)
            game.tick();
        game.releaseKey(PlatformKey::KEY_UP);
        game.tick();
        if (reachedTarget())
            break;
        const float distance = (target - pParty->pos.xy()).length();
        if (distance + 8 < bestDistance) {
            bestDistance = distance;
            stalled = 0;
        } else {
            ++stalled;
        }
        // Bounded actual side steps can go around a doorframe or decoration. They do not bypass water, walls,
        // collision or map triggers. A route that needs authored waypoints must fail with its exact location.
        if (stalled && stalled % 12 == 0) {
            const InputAction side = (stalled / 12) % 2 ? INPUT_ACTION_STRAFE_LEFT : INPUT_ACTION_STRAFE_RIGHT;
            tap(game, keyboardActionMapping->keyFor(side), sideStepFrames(10 + stalled / 4));
        }
        if (stalled >= 120 && !arrived())
            throw Exception("Journey walking blocked: map={} party=({},{},{}) target=({},{}) distance={} before=({},{})",
                std::to_underlying(source), pParty->pos.x, pParty->pos.y, pParty->pos.z,
                target.x, target.y, distance, before.x, before.y);
    }
    ASSERT_TRUE(reachedTarget());
}

inline void enterHouse(EngineController &game, HouseId house) {
    ASSERT_EQ(uCurrentlyLoadedLevelType, LEVEL_OUTDOOR);
    std::vector<int> doors;
    for (size_t index = 0; index < pOutdoor->faces.size(); ++index) {
        const BLVFace &face = pOutdoor->faces[index];
        if (!face.Clickable() || (face.attributes & FACE_EVENT_IS_HINT) ||
            !engine->_localEventMap.hasEvent(face.eventId) || face.facePlane.normal.xy().length() < 0.5f)
            continue;
        if (std::ranges::any_of(engine->_localEventMap.function(face.eventId), [house](const EvtInstruction &instruction) {
                return instruction.opcode == EVENT_SpeakInHouse && instruction.data.house_id == house;
            }))
            doors.push_back(index);
    }
    ASSERT_FALSE(doors.empty());
    std::ranges::sort(doors, {}, [](int index) { return (pOutdoor->faces[index].boundingBox.center() - pParty->pos).length(); });
    const int index = doors.front();
    const BLVFace &face = pOutdoor->faces[index];
    const Vec3f center = face.boundingBox.center();
    const Vec2f normal = face.facePlane.normal.xy() / face.facePlane.normal.xy().length();
    const Vec2f approach = center.xy() + normal * 220;
    ASSERT_NO_FATAL_FAILURE(walkTo(game, approach));
    ASSERT_NO_FATAL_FAILURE(facePoint(game, center.xy()));
    tap(game, keyboardActionMapping->keyFor(INPUT_ACTION_CENTER_VIEW));
    tap(game, PlatformKey::KEY_SPACE);
    if (current_screen_type == SCREEN_BRANCHLESS_NPC_DIALOG && pGUIWindow_BranchlessDialogue &&
        pGUIWindow_BranchlessDialogue->opcode() == EVENT_Invalid &&
        !pGUIWindow_BranchlessDialogue->continuation() && !pGUIWindow_BranchlessDialogue->mm8Question()) {
        // A nearby NPC catchphrase can intercept Space. Acknowledge it before targeting the actual door.
        tap(game, PlatformKey::KEY_ESCAPE);
    }
    if (current_screen_type == SCREEN_GAME) {
        game.pointMouseAtFace(index);
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick();
    }
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    ASSERT_NE(window_SpeakInHouse, nullptr);
    ASSERT_EQ(window_SpeakInHouse->houseId(), house);
}

inline void resident(EngineController &game, int npc) {
    const auto found = std::ranges::find(houseNpcs, &pNPCStats->pNPCData[npc], &HouseNpcDesc::npc);
    ASSERT_NE(found, houseNpcs.end());
    if (currentHouseNpc == -1) {
        game.pressGuiButton(fmt::format("House_Npc{}", found - houseNpcs.begin()));
        game.tick();
    }
    ASSERT_EQ(houseNpcs[currentHouseNpc].npc, &pNPCStats->pNPCData[npc]);
}

inline void topic(EngineController &game, DialogueId option) {
    ASSERT_NE(pDialogueWindow, nullptr);
    const auto button = std::ranges::find_if(pDialogueWindow->vButtons, [option](const GUIButton *candidate) {
        return candidate->msg_param == std::to_underlying(option);
    });
    ASSERT_NE(button, pDialogueWindow->vButtons.end());
    game.pressGuiButton((*button)->id);
    game.tick();
}

inline void recruit(EngineController &game) {
    phase("walk-to-delivery");
    enterHouse(game, static_cast<HouseId>(173));
    resident(game, 1);
    topic(game, DIALOGUE_SCRIPTED_LINE_2);
    ASSERT_EQ(pNPCStats->pNPCData[1].dialogue_2_evt_id, 21);
    topic(game, DIALOGUE_SCRIPTED_LINE_2);
    ASSERT_EQ(pParty->pPickedItem.itemId, static_cast<ItemId>(617));
    closeToGame(game);
    ASSERT_TRUE(pParty->hasItem(static_cast<ItemId>(617)));
    phase("walk-to-cleric");
    enterHouse(game, static_cast<HouseId>(237));
    resident(game, 32);
    ASSERT_EQ(pNPCStats->pNPCData[32].dialogue_3_evt_id, 12);
    ASSERT_TRUE(pParty->_questBits[static_cast<QuestBit>(7)]);
    ASSERT_FALSE(pParty->_questBits[static_cast<QuestBit>(8)]);
    const auto deliveryCount = [] {
        int count = pParty->pPickedItem.itemId == static_cast<ItemId>(617);
        for (const Character &member : pParty->pCharacters)
            for (InventoryConstEntry entry : member.inventory.entries())
                count += entry->itemId == static_cast<ItemId>(617);
        return count;
    };
    const int messagesBefore = deliveryCount();
    const uint64_t experienceBefore = pParty->pCharacters[0].experience;
    topic(game, DIALOGUE_SCRIPTED_LINE_3); // Native global12 completes delivery before recruitment602/Join.
    EXPECT_FALSE(pParty->_questBits[static_cast<QuestBit>(7)]);
    EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(8)]);
    EXPECT_EQ(pParty->pCharacters[0].experience, experienceBefore + 1500);
    EXPECT_TRUE(pParty->pCharacters[0]._achievedAwardsBits[static_cast<AwardId>(2)]);
    EXPECT_EQ(deliveryCount(), messagesBefore); // Native global12 intentionally keeps message617.
    EXPECT_EQ(pNPCStats->pNPCData[1].dialogue_3_evt_id, 0); // Native global12 uses zero-based topic slot2.
    ASSERT_EQ(pNPCStats->pNPCData[32].dialogue_3_evt_id, 602);
    topic(game, DIALOGUE_SCRIPTED_LINE_3);
    topic(game, DIALOGUE_MM8_RECRUIT_JOIN);
    closeToGame(game);
    ASSERT_EQ(pParty->pCharacters.size(), 2);
    EXPECT_EQ(pParty->pCharacters.rosterIdAt(0), 0);
    EXPECT_EQ(pParty->pCharacters.rosterIdAt(1), 2);
    EXPECT_EQ(pParty->pCharacters[1].classType, CLASS_MM8_CLERIC);
    EXPECT_TRUE(pNPCStats->pNPCData[32].Hired());
    EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(402)]);
    phase("recruited");
}

inline std::vector<std::string> inventoryReceipt(const Character &member) {
    std::vector<std::string> result;
    for (int index = 0; index < member.inventory.capacity(); ++index) {
        const auto entry = member.inventory.entry(index);
        const Item item = entry ? *entry : member.inventory.vacantItem(index);
        const MM8ItemRecord record = captureMM8WorldItem(item, mm8::liveInventoryContext());
        std::string signature(reinterpret_cast<const char *>(record.bytes().data()), record.bytes().size());
        if (entry) {
            const Recti geometry = entry.geometry();
            signature += fmt::format(" zone={} slot={} rect={},{},{},{}", std::to_underlying(entry.zone()),
                std::to_underlying(entry.slot()), geometry.x, geometry.y, geometry.w, geometry.h);
        }
        result.push_back(std::move(signature));
    }
    return result;
}

inline void equipStartingWeapon(EngineController &game) {
    phase("equip-starting-weapon");
    game.goToInventory(0);
    const auto equip = [&](ItemType type, ItemSlot slot) {
        const auto &hero = pParty->pCharacters[0];
        auto entries = hero.inventory.entries();
        const auto found = std::ranges::find_if(entries, [type](auto entry) {
            return entry.zone() == INVENTORY_ZONE_GRID && entry->type() == type;
        });
        ASSERT_NE(found, entries.end());
        const auto entry = *found;
        const ItemId id = entry->itemId;
        const int count = hero.inventory.size();
        const Pointi pixel = characterInventoryGridOrigin(GameTitle::MM8) + entry.geometry().topLeft() * 32 + Pointi(16, 16);
        game.pressAndReleaseButton(BUTTON_LEFT, pixel);
        game.tick();
        ASSERT_EQ(pParty->pPickedItem.itemId, id);
        game.pressAndReleaseButton(BUTTON_LEFT, {540, 180});
        game.tick();
        ASSERT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
        ASSERT_TRUE(hero.inventory.entry(slot));
        EXPECT_EQ(hero.inventory.entry(slot)->itemId, id);
        EXPECT_EQ(hero.inventory.size(), count);
    };
    ASSERT_NO_FATAL_FAILURE(equip(ITEM_TYPE_SINGLE_HANDED, ITEM_SLOT_MAIN_HAND));
    ASSERT_NO_FATAL_FAILURE(equip(ITEM_TYPE_ARMOUR, ITEM_SLOT_ARMOUR));
    ASSERT_NO_FATAL_FAILURE(equip(ITEM_TYPE_BOW, ITEM_SLOT_BOW));
    closeToGame(game);
}

inline void castClericSpell(EngineController &game) {
    phase("cleric-learned-spell");
    const Character &cleric = pParty->pCharacters[1];
    ASSERT_TRUE(cleric.knowsSpell(SPELL_BODY_FIRST_AID));
    ASSERT_TRUE(cleric.getSkillValue(SKILL_BODY));
    const int mana = cleric.mana;
    ASSERT_GT(mana, 0);
    game.castSpell(1, SPELL_BODY_FIRST_AID); // Existing helper clicks the school/spell twice, without granting a spell.
    game.tick(); // The ordinary cast message opens its target window on the next input frame.
    ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
    tap(game, PlatformKey::KEY_DIGIT_1);
    game.tick(3);
    EXPECT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
    EXPECT_LT(cleric.mana, mana);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

inline void aimAtActor(EngineController &game, int target) {
    if (!turnToward(game, pActors[target].pos.xy()))
        throw Exception("Failed to face actor #{}, heading error {}", target, headingError(pActors[target].pos.xy()));
    const Vec3f aim = pActors[target].pos + Vec3f(0, 0, pActors[target].height / 2);
    const float horizontal = std::max(1.0f, (aim - pParty->pos).xy().length());
    const int pitch = std::clamp<int>(std::lround(std::atan2(aim.z - pParty->pos.z - pParty->eyeLevel, horizontal) *
        1024 / std::numbers::pi), -200, 200);
    for (int look = 0; look < 20 && std::abs(pParty->_viewPitch - pitch) > 32; ++look)
        tap(game, keyboardActionMapping->keyFor(pParty->_viewPitch < pitch ? INPUT_ACTION_LOOK_UP : INPUT_ACTION_LOOK_DOWN));
    game.pointMouseAtActor(target);
}

inline void attackAuthoredHostile(EngineController &game, TestController &test, CommonTapeRecorder &tapes,
                                 CharacterTapeRecorder &charTapes) {
    phase("authored-combat");
    if (!pParty->hasActiveCharacter() || pParty->activeCharacterIndex() != 0)
        tap(game, PlatformKey::KEY_DIGIT_1);
    ASSERT_TRUE(engine->config->settings.ShowHits.value());
    const std::string heroName = pParty->pCharacters[0].name;
    const Vec2f returnPlateMin(-768, 4640), returnPlateMax(-256, 5152); // Plate 452 back to the main island.
    const auto crossesReturnPlate = [&](Vec2f from, Vec2f to) {
        const int samples = std::max(1, static_cast<int>((to - from).length() / 32));
        for (int sample = 0; sample <= samples; ++sample) {
            const Vec2f point = from + (to - from) * (static_cast<float>(sample) / samples);
            if (point.x > returnPlateMin.x - 150 && point.x < returnPlateMax.x + 150 &&
                point.y > returnPlateMin.y - 150 && point.y < returnPlateMax.y + 150)
                return true;
        }
        return false;
    };
    auto attackMessages = tapes.uiMessages();
    auto recovery = charTapes.isRecovering(0);
    auto status = tapes.statusBar();
    std::vector<Vec2f> route;
    int approach = 0;
    int unfaced = 0;
    int lastGoal = -1;
    std::string_view stop = "the approach ran out of rounds";
    for (; approach < 24; ++approach) {
        std::vector<std::pair<float, int>> candidates;
        for (Actor &actor : pActors) {
            const float distance = (actor.pos - pParty->pos).length();
            if (actor.CanAct() && actor.GetActorsRelation(nullptr) != HOSTILITY_FRIENDLY && distance < 2500 &&
                actor.pos.z > pParty->pos.z - 200)
                candidates.emplace_back(distance, actor.id);
        }
        std::ranges::sort(candidates);
        int attempts = 0;
        for (const auto &[distance, target] : candidates) {
            if (++attempts > 8)
                break;
            if (!pActors[target].CanAct())
                continue;
            try {
                aimAtActor(game, target);
            } catch (const Exception &) {
                continue; // A shoreline ridge or native bystander may occlude an otherwise nearby actor.
            }
            if (!pActors[target].CanAct() || engine->PickMouseForTargeting().pid != Pid::actor(target))
                continue;
            std::printf("Journey encounter: actor=%d position=(%.0f,%.0f,%.0f) hp=%d\n",
                target, pActors[target].pos.x, pActors[target].pos.y, pActors[target].pos.z, pActors[target].hp);
            const int initialHp = pActors[target].hp;
            const std::string targetName = pActors[target].GetDisplayName();
            const size_t messagesFrom = attackMessages.size(), recoveryFrom = recovery.size(), statusFrom = status.size();
            const auto hasHeroHit = [&] {
                const auto from = status.begin() + statusFrom; // Lines shown before this target don't count.
                for (int damage = 1; damage <= 1024; ++damage) {
                    const auto hit = localization->format(LSTR_S_HITS_S_FOR_LU_DAMAGE, heroName, targetName, damage);
                    const auto kill = localization->format(LSTR_S_INFLICTS_LU_POINTS_KILLING_S, heroName, damage, targetName);
                    const auto shot = localization->format(LSTR_S_SHOOTS_S_FOR_LU_POINTS, heroName, targetName, damage);
                    if (std::find(from, status.end(), hit) != status.end() || std::find(from, status.end(), kill) != status.end() ||
                        std::find(from, status.end(), shot) != status.end())
                        return true;
                }
                return false;
            };
            const auto landed = [&] { return pActors[target].hp < initialHp && hasHeroHit(); };
            test.startTaping();
            int occluded = 0;
            for (int step = 0; step < 600 && !landed(); ++step) {
                ASSERT_NO_FATAL_FAILURE(alive());
                if (!pActors[target].CanAct())
                    break; // Native faction combat may kill an unfought target. Try another living actor afterward.
                if (step > 0) {
                    try {
                        aimAtActor(game, target);
                    } catch (const Exception &) {
                        if (landed() || !pActors[target].CanAct())
                            break;
                        if (++occluded % 8 == 0) {
                            const InputAction side = occluded % 16 ? INPUT_ACTION_STRAFE_LEFT : INPUT_ACTION_STRAFE_RIGHT;
                            tap(game, keyboardActionMapping->keyFor(side), sideStepFrames(3)); // Ordinary movement to regain sight.
                        } else {
                            game.tick();
                        }
                        continue;
                    }
                }
                if (landed() || !pActors[target].CanAct())
                    break;
                ASSERT_EQ(engine->PickMouseForTargeting().pid, Pid::actor(target));
                tap(game, PlatformKey::KEY_A);
            }
            const bool hit = landed();
            test.stopTaping();
            if (hit) {
                bool attacked = false, recovered = false;
                for (size_t entry = messagesFrom; entry < attackMessages.size(); ++entry)
                    attacked |= attackMessages[entry].contains(UIMSG_Attack);
                for (size_t entry = recoveryFrom; entry < recovery.size(); ++entry)
                    recovered |= recovery[entry];
                EXPECT_TRUE(attacked);
                EXPECT_TRUE(recovered);
                EXPECT_TRUE(hasHeroHit()); // Party-specific feedback separates this hit from authored faction combat.
                EXPECT_LT(pActors[target].hp, initialHp);
                tap(game, keyboardActionMapping->keyFor(INPUT_ACTION_CENTER_VIEW));
                for (auto waypoint = route.rbegin(); waypoint != route.rend(); ++waypoint)
                    ASSERT_NO_FATAL_FAILURE(walkTo(game, *waypoint)); // Retrace the approach, which kept clear of the plate.
                phase("combat-hit");
                return;
            }
            // Retarget only after death, so a still-flying shot cannot be misattributed to another identically named actor.
            ASSERT_FALSE(pActors[target].CanAct()) << "Visible target survived the bounded actual-input attack attempt";
        }
        // No hostile is in sight from here. Step toward the nearest one whose way there avoids the plate.
        int goal = -1;
        float goalDistance = 2500;
        for (Actor &actor : pActors) {
            const float distance = (actor.pos - pParty->pos).length();
            if (actor.CanAct() && actor.GetActorsRelation(nullptr) != HOSTILITY_FRIENDLY && distance < goalDistance &&
                (actor.pos - pParty->pos).xy().length() > 200 && !pOutdoor->pTerrain.isWaterByPos(actor.pos) &&
                !crossesReturnPlate(pParty->pos.xy(), actor.pos.xy())) {
                goal = actor.id;
                goalDistance = distance;
            }
        }
        if (goal < 0) {
            stop = "no hostile 200 to 2500 away, off water and with a way clear of the plate";
            break;
        }
        lastGoal = goal;
        if (!turnToward(game, pActors[goal].pos.xy())) {
            ++unfaced;
            continue;
        }
        route.push_back(pParty->pos.xy());
        tap(game, PlatformKey::KEY_UP, 3);
        ASSERT_LT((pParty->pos.xy() - route.back()).length(), 2000) << "The approach must not cross a transport plate";
    }
    std::string report = fmt::format("party=({:.0f},{:.0f},{:.0f}) yaw={} approach rounds={} steps={} unfaced={} "
        "last goal={} stopped because {}. game minutes={} actors={}\n", pParty->pos.x, pParty->pos.y, pParty->pos.z,
        pParty->_viewYaw, approach, route.size(), unfaced, lastGoal, stop, pParty->GetPlayingTime().toMinutes(),
        pActors.size());
    int nearby = 0, live = 0, friendly = 0, beyondRadius = 0, plateSkipped = 0, picked = 0;
    for (Actor &actor : pActors) {
        const float distance = (actor.pos - pParty->pos).length();
        if (distance >= 3000)
            continue;
        ++nearby;
        const MonsterHostility relation = actor.GetActorsRelation(nullptr);
        const bool aboveFloor = actor.pos.z > pParty->pos.z - 200;
        const bool plate = crossesReturnPlate(pParty->pos.xy(), actor.pos.xy());
        std::string pick = "not live";
        if (actor.CanAct()) {
            try {
                aimAtActor(game, actor.id);
                const Pid pid = engine->PickMouseForTargeting().pid;
                pick = pid == Pid::actor(actor.id) ? "picked" :
                    fmt::format("picked type {} id {}", std::to_underlying(pid.type()), pid.id());
            } catch (const Exception &) {
                pick = "unpointable";
            }
            ++live;
            friendly += relation == HOSTILITY_FRIENDLY;
            beyondRadius += relation != HOSTILITY_FRIENDLY && distance >= 2500;
            plateSkipped += relation != HOSTILITY_FRIENDLY && plate;
            picked += relation != HOSTILITY_FRIENDLY && pick == "picked";
        }
        report += fmt::format("  actor={} '{}' at ({:.0f},{:.0f},{:.0f}) distance={:.0f} hp={} canAct={} relation={} "
            "enemy={} ai={} zFilter={} water={} plateSkip={} pick={}\n", actor.id, actor.GetDisplayName(), actor.pos.x,
            actor.pos.y, actor.pos.z, distance, actor.hp, actor.CanAct(), std::to_underlying(relation), actor.ActorEnemy(),
            std::to_underlying(actor.aiState), aboveFloor, pOutdoor->pTerrain.isWaterByPos(actor.pos), plate, pick);
    }
    if (!nearby)
        report += "No actor stands within 3000, so the spawn points may not have produced any by this game time.\n";
    else if (!live)
        report += "Every actor within 3000 is dead or can't act.\n";
    else if (friendly == live)
        report += "Every live actor within 3000 counts as friendly.\n";
    else if (beyondRadius == live - friendly)
        report += "Every live hostile within 3000 stands beyond the 2500 radius.\n";
    else if (plateSkipped == live - friendly)
        report += "The plate rule skipped every live hostile within 3000.\n";
    else if (picked)
        report += "A hostile can be picked now, so it came into sight only after the approach stopped.\n";
    FAIL() << "No nearby live hostile accepted an attributed ordinary-input hit\n" << report;
}

inline void sellStartingSpare(EngineController &game) {
    phase("weapon-shop-sale");
    if (!pParty->hasActiveCharacter() || pParty->activeCharacterIndex() != 0)
        tap(game, PlatformKey::KEY_DIGIT_1);
    enterHouse(game, static_cast<HouseId>(1));
    if (currentHouseNpc == -1) {
        const auto proprietor = std::ranges::find(houseNpcs, HOUSE_PROPRIETOR, &HouseNpcDesc::type);
        ASSERT_NE(proprietor, houseNpcs.end());
        game.pressGuiButton(fmt::format("House_Npc{}", proprietor - houseNpcs.begin()));
        game.tick();
    }
    game.pressGuiButton("HouseDialogue_Option2");
    game.tick();
    game.pressGuiButton("HouseDialogue_Option0");
    game.tick();
    const Character &hero = pParty->pCharacters[0];
    auto entries = hero.inventory.entries();
    const auto spare = std::ranges::find_if(entries, [](auto entry) {
        return entry.zone() == INVENTORY_ZONE_GRID && entry->isWeapon();
    });
    ASSERT_NE(spare, entries.end());
    const auto entry = *spare;
    const ItemId id = entry->itemId;
    const int physical = entry.index();
    const int count = hero.inventory.size();
    const int64_t gold = pParty->GetGold();
    const int quote = PriceCalculator::itemSellingPriceForPlayer(&hero, *entry, houseTable[static_cast<HouseId>(1)].fPriceMultiplier);
    ASSERT_GT(quote, 0);
    const Pointi pixel = characterInventoryGridOrigin(GameTitle::MM8) + entry.geometry().topLeft() * 32 + Pointi(16, 16);
    game.moveMouse(pixel);
    game.tick();
    game.pressAndReleaseButton(BUTTON_LEFT, pixel);
    game.tick();
    EXPECT_EQ(pParty->GetGold(), gold + quote);
    EXPECT_FALSE(hero.inventory.entry(physical));
    EXPECT_EQ(hero.inventory.size(), count - 1);
    EXPECT_EQ(pParty->pPickedItem.itemId, ITEM_NULL);
    EXPECT_NE(hero.inventory.entry(ITEM_SLOT_MAIN_HAND)->itemId, id);
    game.pressAndReleaseButton(BUTTON_LEFT, pixel);
    game.tick();
    EXPECT_EQ(pParty->GetGold(), gold + quote);
    EXPECT_EQ(hero.inventory.size(), count - 1);
    closeToGame(game);
}

inline constexpr Vec2f eastPortalApproach(10112, 4488);
inline const std::vector<Vec2f> startToPortal451 = {{3776, 7616}, {6720, 5056}, {8448, 4352}};
inline const std::vector<Vec2f> portal452ToStart(startToPortal451.rbegin(), startToPortal451.rend());
inline const std::vector<Vec2f> clericToPortal451 = {{14912, 2432}, {13824, 2432}, {10688, 4032}}; // Around a hut and the armor shop.

inline void walkRoute(EngineController &game, const std::vector<Vec2f> &route) {
    for (const Vec2f &waypoint : route)
        ASSERT_NO_FATAL_FAILURE(walkTo(game, waypoint, 160));
}

inline void walkAcrossPad(EngineController &game, bool outbound, const std::vector<Vec2f> &via = {}) {
    phase(outbound ? "walk-to-portal451" : "walk-to-portal452");
    const Vec2f approach = outbound ? eastPortalApproach : Vec2f(-512, 5250);
    const Vec2f pad = outbound ? Vec2f(10112, 4864) : Vec2f(-512, 4896);
    const Vec2f arrival = outbound ? Vec2f(-480, 5432) : Vec2f(10123, 4488);
    ASSERT_NO_FATAL_FAILURE(walkRoute(game, via));
    ASSERT_NO_FATAL_FAILURE(walkTo(game, approach, 70));
    facePoint(game, pad);
    const MapId map = engine->_currentLoadedMapId;
    bool crossed = false;
    for (int step = 0; step < 120; ++step) {
        const Vec2f before = pParty->pos.xy();
        tap(game, PlatformKey::KEY_UP);
        ASSERT_EQ(current_screen_type, SCREEN_GAME);
        ASSERT_EQ(engine->_currentLoadedMapId, map);
        if ((pParty->pos.xy() - before).length() > 2000) {
            crossed = true;
            break;
        }
    }
    ASSERT_TRUE(crossed) << "The authored walk-on plate did not transport the party";
    EXPECT_LT((pParty->pos.xy() - arrival).length(), 180);
    phase(outbound ? "portal451-arrived" : "portal452-returned");
}

inline std::unique_ptr<MM8StagedSession> saved(std::string_view name) {
    auto result = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), name, engine->_mm8SessionResources->view());
    if (!result || result->fromBackup)
        throw Exception("Journey requires the valid primary {}", name);
    return std::move(result->session);
}

inline void expectDurableParty(const Party &actual, const Party &expected) {
    EXPECT_EQ(actual.GetGold(), expected.GetGold());
    EXPECT_EQ(actual.GetBankGold(), expected.GetBankGold());
    EXPECT_EQ(actual._questBits, expected._questBits);
    EXPECT_EQ(actual.GetFood(), expected.GetFood());
    EXPECT_EQ(actual.uNumDeaths, expected.uNumDeaths);
    ASSERT_EQ(actual.pCharacters.size(), 2);
    ASSERT_EQ(actual.pCharacters.size(), expected.pCharacters.size());
    ASSERT_EQ(actual.pCharacters.rosterSize(), expected.pCharacters.rosterSize());
    for (size_t active = 0; active < actual.pCharacters.size(); ++active)
        EXPECT_EQ(actual.pCharacters.rosterIdAt(active), expected.pCharacters.rosterIdAt(active));
    for (size_t roster = 0; roster < actual.pCharacters.rosterSize(); ++roster) {
        SCOPED_TRACE(roster);
        const Character &a = actual.pCharacters.rosterAt(roster);
        const Character &b = expected.pCharacters.rosterAt(roster);
        EXPECT_EQ(actual.pCharacters.mm8BindingForRoster(roster).instanceId, expected.pCharacters.mm8BindingForRoster(roster).instanceId);
        EXPECT_EQ(a.name, b.name);
        EXPECT_EQ(a.classType, b.classType);
        EXPECT_EQ(a.uLevel, b.uLevel);
        EXPECT_EQ(a.experience, b.experience);
        EXPECT_EQ(a._achievedAwardsBits, b._achievedAwardsBits);
        EXPECT_EQ(a.uCurrentFace, b.uCurrentFace);
        EXPECT_EQ(a.uVoiceID, b.uVoiceID);
        EXPECT_EQ(a._stats, b._stats);
        for (int native = 0; native < mm8::kSkillCount; ++native)
            EXPECT_EQ(a.getSkillValue(*mm8::engineSkill(native)), b.getSkillValue(*mm8::engineSkill(native)));
        EXPECT_EQ(inventoryReceipt(a), inventoryReceipt(b));
        for (int native = 1; native <= 132; ++native)
            if (const auto spell = mm8::engineSpell(native))
                EXPECT_EQ(a.knowsSpell(*spell), b.knowsSpell(*spell));
    }
    EXPECT_EQ(actual.pCharacters.rosterIdAt(0), 0);
    EXPECT_EQ(actual.pCharacters.rosterIdAt(1), 2);
    EXPECT_FALSE(actual._questBits[static_cast<QuestBit>(7)]);
    EXPECT_TRUE(actual._questBits[static_cast<QuestBit>(8)]);
    EXPECT_TRUE(actual.pCharacters[0]._achievedAwardsBits[static_cast<AwardId>(2)]);
    EXPECT_TRUE(actual._questBits[static_cast<QuestBit>(402)]);
    EXPECT_TRUE(std::ranges::any_of(actual.pCharacters, [](const Character &member) {
        return static_cast<bool>(member.inventory.find(static_cast<ItemId>(617)));
    }));
}

inline void expectLoaded(const MM8StagedSession &expected) {
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo(expected.header().mapName()));
    ASSERT_FALSE(expected.indoors());
    EXPECT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
    ASSERT_NO_FATAL_FAILURE(expectDurableParty(*pParty, expected.party()));
    for (size_t active = 0; active < pParty->pCharacters.size(); ++active) {
        EXPECT_EQ(pParty->pCharacters[active].health, expected.party().pCharacters[active].health);
        EXPECT_EQ(pParty->pCharacters[active].mana, expected.party().pCharacters[active].mana);
    }
    EXPECT_GE(pParty->GetPlayingTime(), expected.party().playing_time);
    EXPECT_TRUE(pNPCStats->pNPCData[32].Hired());
}

} // namespace journey_test
