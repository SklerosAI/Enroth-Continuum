#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <functional>
#include <limits>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "MM8JourneyTestHelpers.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/Chest.h"
#include "Engine/Objects/CharacterEnumFunctions.h"
#include "Engine/Objects/Decoration.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Snapshots/CompositeSnapshots.h"
#include "Engine/Tables/ChestTable.h"
#include "Engine/TurnEngine/TurnEngine.h"
#include "Engine/mm7_data.h"
#include "GUI/UI/MM8ChestLayout.h"
#include "GUI/UI/UIChest.h"
#include "GUI/UI/UIRest.h"
#include "GUI/UI/UITransition.h"

namespace dungeon_journey_test {

inline constexpr ItemId book = static_cast<ItemId>(652);
inline constexpr QuestBit acceptedQuest = static_cast<QuestBit>(135);
inline constexpr QuestBit acquiredQuest = static_cast<QuestBit>(136);
inline constexpr HouseId questHouse = static_cast<HouseId>(226);

inline int count(ItemId id) {
    int result = pParty->pPickedItem.itemId == id;
    for (const Character &member : pParty->pCharacters)
        result += std::ranges::distance(member.inventory.entries(id));
    return result;
}

inline void requireOrdinaryWorld() {
    ASSERT_FALSE(engine->config->debug.NoDamage.value());
    ASSERT_FALSE(engine->config->debug.NoActors.value());
    ASSERT_FALSE(engine->config->debug.InfiniteGold.value());
    ASSERT_FALSE(engine->config->debug.AllMagic.value());
    ASSERT_EQ(pParty->uNumDeaths, 0);
    ASSERT_NO_FATAL_FAILURE(journey_test::alive());
}

inline bool healActingCleric(EngineController &game) {
    if (pParty->pCharacters.size() < 2 || !pParty->hasActiveCharacter() || pParty->activeCharacterIndex() != 1)
        return false;
    const Character &cleric = pParty->pCharacters[1];
    const auto body = cleric.getActualSkillValue(SKILL_BODY);
    if (!cleric.CanAct() || cleric.timeToRecovery || !cleric.knowsSpell(SPELL_BODY_FIRST_AID) || !body)
        return false;
    const int cost = pSpellDatas[SPELL_BODY_FIRST_AID].mana_per_skill[body.mastery()];
    if (cleric.mana < cost)
        return false;
    int injured = -1;
    for (size_t active = 0; active < pParty->pCharacters.size(); ++active) {
        const Character &member = pParty->pCharacters[active];
        if (member.IsDead() || member.IsEradicated())
            continue; // Healing doesn't reach them.
        if (member.health < member.GetMaxHealth() * 2 / 3 && (injured < 0 || member.health < pParty->pCharacters[injured].health))
            injured = active;
    }
    if (injured < 0)
        return false;
    const int before = pParty->pCharacters[injured].health;
    game.castSpell(1, SPELL_BODY_FIRST_AID);
    game.tick();
    ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
    journey_test::tap(game, static_cast<PlatformKey>(std::to_underlying(PlatformKey::KEY_DIGIT_1) + injured));
    ASSERT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
    EXPECT_GT(pParty->pCharacters[injured].health, before);
    return true;
}

/**
 * Fights the hostile actors that target the party, one at a time and in turn-based mode, then leaves turn-based mode.
 *
 * @param game                          Game to play.
 * @param spendCloseRangeMagic          Whether casters also spend their mana on actors within melee reach.
 * @param breakOff                      Condition under which the party stops fighting at once, empty to fight on.
 */
inline void defendParty(EngineController &game, bool spendCloseRangeMagic = false, const std::function<bool()> &breakOff = {}) {
    ASSERT_FALSE(pParty->bTurnBasedModeOn);
    bool fought = false;
    for (int encounter = 0; encounter < 24; ++encounter) {
        std::vector<std::pair<float, int>> candidates;
        for (Actor &actor : pActors) {
            const float distance = (actor.pos - pParty->pos).length();
            const bool targetingParty = actor.id >= 0 && static_cast<size_t>(actor.id) < ai_near_actors_targets_pid.size() &&
                ai_near_actors_targets_pid[actor.id].type() == OBJECT_Character;
            const bool indoors = uCurrentlyLoadedLevelType == LEVEL_INDOOR;
            const float range = indoors ? 450 : 700;
            if (!actor.CanAct() || actor.GetActorsRelation(nullptr) == HOSTILITY_FRIENDLY || !targetingParty || distance >= range ||
                (indoors && std::abs(actor.pos.z - pParty->pos.z) > 192))
                continue;
            const Vec3f target = actor.pos + Vec3f(0, 0, actor.height / 2);
            const Vec3f eye = pParty->pos + Vec3f(0, 0, pParty->eyeLevel);
            if (uCurrentlyLoadedLevelType == LEVEL_INDOOR && Check_LOS_Obscurred_Indoors(target, eye))
                continue;
            candidates.emplace_back(distance, actor.id);
        }
        std::ranges::sort(candidates);
        if (candidates.empty())
            break;
        if (!pParty->bTurnBasedModeOn) {
            journey_test::tap(game, PlatformKey::KEY_RETURN);
            ASSERT_TRUE(pParty->bTurnBasedModeOn);
        }
        int target = -1;
        for (const auto &[distance, id] : candidates) {
            try {
                journey_test::aimAtActor(game, id);
                target = id;
                break;
            } catch (const Exception &) {
                // The original geometry can occlude a nearby actor. Never move it or replace the target.
            }
        }
        if (target < 0)
            break;
        fought = true;
        std::printf("Native encounter actor=%d monster=%d family=%d aggressor=%d hp=%d distance=%.0f\n",
            target, std::to_underlying(pActors[target].monsterInfo.id), std::to_underlying(pActors[target].hostilityGroup),
            pActors[target].ActorEnemy(), pActors[target].hp, (pActors[target].pos - pParty->pos).length());
        std::fflush(stdout);
        int lastHealth = pActors[target].hp;
        int unchangedFrames = 0;
        bool approachNeeded = false;
        bool brokeOff = false;
        for (int frame = 0; frame < 2000 && pActors[target].CanAct(); ++frame) {
            if (breakOff && breakOff()) {
                brokeOff = true;
                break;
            }
            if (pActors[target].hp == lastHealth) {
                if (++unchangedFrames >= 128) {
                    approachNeeded = true;
                    break;
                }
            } else {
                lastHealth = pActors[target].hp;
                unchangedFrames = 0;
            }
            ASSERT_NO_FATAL_FAILURE(requireOrdinaryWorld());
            if (frame % 64 == 0) {
                std::printf("Combat frame=%d stage=%d active=%d target-hp=%d", frame, std::to_underlying(pTurnEngine->turn_stage),
                    pParty->hasActiveCharacter() ? pParty->activeCharacterIndex() : -1, pActors[target].hp);
                for (const Character &member : pParty->pCharacters)
                    std::printf(" member=%d/%d", member.health, member.mana);
                std::printf("\n");
                std::fflush(stdout);
            }
            if (pTurnEngine->turn_stage == TE_MOVEMENT) {
                journey_test::tap(game, keyboardActionMapping->keyFor(INPUT_ACTION_PASS));
            } else if (pTurnEngine->turn_stage == TE_ATTACK && !pTurnEngine->pQueue.empty() &&
                       pTurnEngine->pQueue.front().uPackedID.type() == OBJECT_Character && pParty->hasActiveCharacter() &&
                       !pParty->activeCharacter().timeToRecovery) {
                if (healActingCleric(game))
                    continue;
                try {
                    journey_test::aimAtActor(game, target);
                    const int active = pParty->activeCharacterIndex();
                    Character &member = pParty->pCharacters[active];
                    const float meleeDistance = (pActors[target].pos - pParty->pos).length() - pActors[target].radius;
                    const bool inMeleeReach = meleeDistance <= 407.2f;
                    bool cast = false;
                    const bool preferLearnedSpell = spendCloseRangeMagic && member.GetMeleeDamageMaximal() <= 8;
                    for (SpellId spell : {SPELL_DARK_TOXIC_CLOUD, SPELL_FIRE_FIRE_BOLT, SPELL_MIND_MIND_BLAST}) {
                        if (spell == SPELL_DARK_TOXIC_CLOUD && !spendCloseRangeMagic)
                            continue; // Reserve the stronger learned spell for the authored return encounter.
                        if ((inMeleeReach && !preferLearnedSpell) || !member.knowsSpell(spell))
                            continue;
                        const auto skill = member.getActualSkillValue(skillForSpell(spell));
                        if (!skill)
                            continue;
                        const int cost = pSpellDatas[spell].mana_per_skill[skill.mastery()];
                        if (member.mana < cost)
                            continue;
                        const int mana = member.mana;
                        std::printf("Native learned attack active=%d spell=%d cost=%d mana=%d\n", active,
                            std::to_underlying(spell), cost, mana);
                        game.castSpell(active, spell);
                        game.tick();
                        ASSERT_NE(pGUIWindow_CastTargetedSpell, nullptr);
                        game.pointMouseAtActor(target);
                        game.pressAndReleaseButton(BUTTON_LEFT);
                        game.tick(2); // Target publication precedes the actual learned cast by one input frame.
                        ASSERT_EQ(pGUIWindow_CastTargetedSpell, nullptr);
                        EXPECT_LT(member.mana, mana);
                        cast = true;
                        break;
                    }
                    if (!cast) {
                        if (!inMeleeReach && !member.inventory.entry(ITEM_SLOT_BOW))
                            journey_test::tap(game, keyboardActionMapping->keyFor(INPUT_ACTION_PASS));
                        else
                            journey_test::tap(game, keyboardActionMapping->keyFor(INPUT_ACTION_ATTACK), 3);
                    }
                } catch (const Exception &) {
                    journey_test::tap(game, keyboardActionMapping->keyFor(INPUT_ACTION_PASS));
                }
            } else {
                game.tick();
            }
        }
        if (brokeOff) {
            journey_test::phase("native-encounter-broken-off");
            break;
        }
        if (approachNeeded) {
            journey_test::phase("native-encounter-needs-approach");
            break; // Leave turn mode through input and resume walking toward a reachable fighting position.
        }
        ASSERT_FALSE(pActors[target].CanAct()) << "Native encounter did not settle through bounded attack input";
    }
    for (int frame = 0; frame < 600 && pParty->bTurnBasedModeOn; ++frame) {
        if (pTurnEngine->turn_stage == TE_MOVEMENT ||
            (!pTurnEngine->pQueue.empty() && pTurnEngine->pQueue.front().uPackedID.type() == OBJECT_Character))
            journey_test::tap(game, PlatformKey::KEY_RETURN);
        else
            game.tick();
    }
    ASSERT_FALSE(pParty->bTurnBasedModeOn);
    ASSERT_NO_FATAL_FAILURE(requireOrdinaryWorld());
    if (fought)
        journey_test::phase("native-encounters-settled");
}

/**
 * @param target                        Point the party walks toward.
 * @return                              Strafe that steps away from a friendly actor standing against the party on its
 *                                      way to `target`, or a left strafe when nobody does.
 */
inline InputAction sideStep(Vec2f target) {
    const Vec2f heading = target - pParty->pos.xy();
    for (Actor &actor : pActors) {
        const Vec2f offset = actor.pos.xy() - pParty->pos.xy();
        if (!actor.CanAct() || actor.GetActorsRelation(nullptr) != HOSTILITY_FRIENDLY || dot(offset, heading) <= 0 ||
            offset.length() > pParty->radius + actor.radius + 32)
            continue;
        // A friendly actor that walks into the party turns to face it and stands, so it stays until the party steps aside.
        return heading.x * offset.y - heading.y * offset.x > 0 ? INPUT_ACTION_STRAFE_RIGHT : INPUT_ACTION_STRAFE_LEFT;
    }
    return INPUT_ACTION_STRAFE_LEFT;
}

inline void walkToWaypoint(EngineController &game, Vec2f target, float tolerance = 70, bool spendCloseRangeMagic = false) {
    const MapId map = engine->_currentLoadedMapId;
    float best = (target - pParty->pos.xy()).length();
    int stalled = 0;
    for (int step = 0; step < 2400 && (target - pParty->pos.xy()).length() > tolerance; ++step) {
        ASSERT_NO_FATAL_FAILURE(requireOrdinaryWorld());
        if (step % 8 == 0)
            ASSERT_NO_FATAL_FAILURE(defendParty(game, spendCloseRangeMagic));
        ASSERT_EQ(engine->_currentLoadedMapId, map);
        if (current_screen_type == SCREEN_NPC_DIALOGUE)
            journey_test::closeToGame(game);
        ASSERT_EQ(current_screen_type, SCREEN_GAME);
        const int error = journey_test::headingError(target);
        if (std::abs(error) > 60) {
            journey_test::tap(game, error > 0 ? PlatformKey::KEY_LEFT : PlatformKey::KEY_RIGHT);
            continue;
        }
        const float distance = (target - pParty->pos.xy()).length();
        SCOPED_TRACE(fmt::format("walking from ({},{},{}) health={} water={}", pParty->pos.x, pParty->pos.y,
            pParty->pos.z, pParty->pCharacters[0].health,
            uCurrentlyLoadedLevelType == LEVEL_OUTDOOR && pOutdoor->pTerrain.isWaterByPos(pParty->pos)));
        journey_test::tap(game, PlatformKey::KEY_UP, distance < 200 ? 1 : 3);
        ASSERT_NO_FATAL_FAILURE(requireOrdinaryWorld());
        const float remaining = (target - pParty->pos.xy()).length();
        if (remaining + 8 < best) {
            best = remaining;
            stalled = 0;
        } else {
            ++stalled;
        }
        if (stalled == 8)
            journey_test::tap(game, keyboardActionMapping->keyFor(INPUT_ACTION_JUMP));
        if (stalled && stalled % 16 == 0)
            journey_test::tap(game, keyboardActionMapping->keyFor(sideStep(target)), 8);
        if (stalled >= 64) {
            for (const LevelDecoration &decoration : pLevelDecorations)
                if ((decoration.vPosition.xy() - pParty->pos.xy()).length() < 600)
                    std::printf("Nearby native decoration %d at (%.0f,%.0f,%.0f)\n",
                        std::to_underlying(decoration.uDecorationDescID), decoration.vPosition.x,
                        decoration.vPosition.y, decoration.vPosition.z);
            for (Actor &actor : pActors)
                if ((actor.pos.xy() - pParty->pos.xy()).length() < 600)
                    std::printf("Nearby actor %d monster=%d at (%.0f,%.0f,%.0f) radius=%d ai=%d relation=%d\n", actor.id,
                        std::to_underlying(actor.monsterInfo.id), actor.pos.x, actor.pos.y, actor.pos.z, actor.radius,
                        std::to_underlying(actor.aiState), std::to_underlying(actor.GetActorsRelation(nullptr)));
            if (mm8::startupSessionProfile())
                ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, false));
            std::fflush(stdout);
            throw Exception("Dungeon waypoint blocked: map={} party=({},{},{}) target=({},{}) remaining={} health={}/{}",
                std::to_underlying(map), pParty->pos.x, pParty->pos.y, pParty->pos.z, target.x, target.y,
                remaining, pParty->pCharacters[0].health, pParty->pCharacters.back().health);
        }
    }
    ASSERT_LE((target - pParty->pos.xy()).length(), tolerance);
}

inline void walkLeg(EngineController &game, std::string_view label, std::span<const Vec2f> points, float tolerance = 70, bool spendCloseRangeMagic = false) {
    journey_test::phase(label);
    for (size_t index = 0; index < points.size(); ++index) {
        std::printf("Dungeon waypoint %zu/%zu target=(%.0f,%.0f)\n", index + 1, points.size(), points[index].x, points[index].y);
        for (const Character &member : pParty->pCharacters)
            std::printf("  retained member health=%d mana=%d melee=%d..%d\n", member.health, member.mana,
                member.GetMeleeDamageMinimal(), member.GetMeleeDamageMaximal());
        std::fflush(stdout);
        ASSERT_NO_FATAL_FAILURE(requireOrdinaryWorld());
        ASSERT_NO_FATAL_FAILURE(walkToWaypoint(game, points[index], tolerance, spendCloseRangeMagic));
    }
}

inline void checkpoint(EngineController &game, std::string_view label) {
    journey_test::phase(label);
    ASSERT_NO_FATAL_FAILURE(requireOrdinaryWorld());
    const auto previous = Blob::copy(ufs->read("saves/save000.mm8"));
    ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, false));
    EXPECT_EQ(ufs->read("saves/save000.mm8.bak").str(), previous.str());
    const auto saved = journey_test::saved("save000.mm8");
    EXPECT_EQ(pMapTable->GetMapInfo(saved->header().mapName()), engine->_currentLoadedMapId);
    EXPECT_EQ(saved->party()._questBits, pParty->_questBits);
    EXPECT_EQ(saved->party().GetGold(), pParty->GetGold());
    EXPECT_EQ(saved->party().uNumDeaths, 0);
}

/**
 * @param member                        Party member to check.
 * @return                              Whether the member carries an ailment that native rest retains, so that rest
 *                                      restores only part of their HP and SP.
 */
inline bool ailing(const Character &member) {
    return member.conditions.hasAny({CONDITION_ZOMBIE, CONDITION_POISON_WEAK, CONDITION_POISON_MEDIUM,
        CONDITION_POISON_SEVERE, CONDITION_DISEASE_WEAK, CONDITION_DISEASE_MEDIUM, CONDITION_DISEASE_SEVERE});
}

inline void camp(EngineController &game) {
    journey_test::phase("ordinary-camp");
    Time before;
    int food = 0;
    int meal = 0;
    std::vector<int> sleepingMaxHealth;
    for (int attempt = 0; attempt < 4; ++attempt) {
        ASSERT_NO_FATAL_FAILURE(requireOrdinaryWorld());
        journey_test::tap(game, PlatformKey::KEY_R);
        ASSERT_EQ(current_screen_type, SCREEN_REST);
        before = pParty->GetPlayingTime();
        food = pParty->GetFood();
        meal = foodRequiredToRest;
        std::printf("Camp food=%d meal=%d\n", food, meal);
        std::fflush(stdout);
        ASSERT_GE(food, meal);
        game.pressGuiButton("Rest_RestAndHeal");
        game.tick();
        sleepingMaxHealth.clear();
        for (const Character &member : pParty->pCharacters)
            sleepingMaxHealth.push_back(member.GetMaxHealth()); // Sleep displaces an ailment's stat penalty. Regeneration fills to this.
        for (int frame = 0; frame < 200 && remainingRestTime; ++frame)
            game.tick();
        ASSERT_EQ(remainingRestTime, 0_ticks);
        journey_test::closeToGame(game);
        ASSERT_NO_FATAL_FAILURE(requireOrdinaryWorld());
        if (pParty->GetPlayingTime() >= before + Duration::fromHours(8))
            break;
        journey_test::phase("rest-encounter"); // The map's rest encounter woke the party. It fights and lies down again.
        for (int frame = 0; frame < 2400 && CheckActors_proximity(); frame += 8) {
            ASSERT_NO_FATAL_FAILURE(defendParty(game, true));
            game.tick(8);
        }
    }
    ASSERT_GE(pParty->GetPlayingTime(), before + Duration::fromHours(8)); // An interrupted rest cannot donate recovery.
    EXPECT_EQ(pParty->GetFood(), food - meal);
    for (size_t active = 0; active < pParty->pCharacters.size(); ++active) {
        const Character &member = pParty->pCharacters[active];
        if (ailing(member)) {
            // Native rest retains these ailments and can restore only part of max HP/MP. It does not cure poison.
            EXPECT_GT(member.health, 0);
            EXPECT_LE(member.health, sleepingMaxHealth[active]);
            EXPECT_GE(member.mana, 0);
            EXPECT_LE(member.mana, member.GetMaxMana());
        } else {
            EXPECT_EQ(member.health, member.GetMaxHealth());
            EXPECT_EQ(member.mana, member.conditions.has(CONDITION_INSANE) ? 0 : member.GetMaxMana());
        }
        ASSERT_TRUE(member.CanAct());
    }
}

inline void expectLoaded(const MM8StagedSession &expected) {
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo(expected.header().mapName()));
    EXPECT_EQ(uCurrentlyLoadedLevelType, expected.indoors() ? LEVEL_INDOOR : LEVEL_OUTDOOR);
    EXPECT_EQ(pParty->_questBits, expected.party()._questBits);
    EXPECT_EQ(pParty->GetGold(), expected.party().GetGold());
    EXPECT_EQ(pParty->GetBankGold(), expected.party().GetBankGold());
    EXPECT_EQ(pParty->GetFood(), expected.party().GetFood());
    EXPECT_EQ(pParty->uNumDeaths, 0);
    ASSERT_EQ(pParty->pCharacters.size(), expected.party().pCharacters.size());
    ASSERT_EQ(pParty->pCharacters.rosterSize(), expected.party().pCharacters.rosterSize());
    for (size_t active = 0; active < pParty->pCharacters.size(); ++active)
        EXPECT_EQ(pParty->pCharacters.rosterIdAt(active), expected.party().pCharacters.rosterIdAt(active));
    for (size_t active = 0; active < pParty->pCharacters.size(); ++active) {
        EXPECT_EQ(pParty->pCharacters[active].health, expected.party().pCharacters[active].health);
        EXPECT_EQ(pParty->pCharacters[active].mana, expected.party().pCharacters[active].mana);
    }
    for (size_t roster = 0; roster < pParty->pCharacters.rosterSize(); ++roster) {
        const auto &actual = pParty->pCharacters.rosterAt(roster);
        const auto &saved = expected.party().pCharacters.rosterAt(roster);
        EXPECT_EQ(pParty->pCharacters.mm8BindingForRoster(roster).instanceId,
            expected.party().pCharacters.mm8BindingForRoster(roster).instanceId);
        EXPECT_EQ(actual.name, saved.name);
        EXPECT_EQ(actual.classType, saved.classType);
        EXPECT_EQ(actual.uLevel, saved.uLevel);
        EXPECT_EQ(actual.experience, saved.experience);
        EXPECT_EQ(actual.uSkillPoints, saved.uSkillPoints);
        EXPECT_EQ(actual._stats, saved._stats);
        EXPECT_EQ(actual.uCurrentFace, saved.uCurrentFace);
        EXPECT_EQ(actual.uVoiceID, saved.uVoiceID);
        EXPECT_EQ(actual._achievedAwardsBits, saved._achievedAwardsBits);
        for (Condition condition : allConditions())
            EXPECT_EQ(actual.conditions.get(condition), saved.conditions.get(condition));
        EXPECT_EQ(journey_test::inventoryReceipt(actual), journey_test::inventoryReceipt(saved));
        for (int native = 0; native < mm8::kSkillCount; ++native)
            EXPECT_EQ(actual.getSkillValue(*mm8::engineSkill(native)), saved.getSkillValue(*mm8::engineSkill(native)));
        for (int native = 1; native <= 132; ++native)
            if (const auto spell = mm8::engineSpell(native))
                EXPECT_EQ(actual.knowsSpell(*spell), saved.knowsSpell(*spell));
    }
    EXPECT_GE(pParty->GetPlayingTime(), expected.party().playing_time);
}

inline void openQuestHouse(EngineController &game) {
    // The market and northern bank streets have existing ordinary-input regional witnesses. A direct diagonal
    // from either starting point crosses house walls before reaching this eastern residence.
    if (pParty->pos.x < 10000) {
        if (pParty->pos.y > 10000) {
            const std::array<Vec2f, 9> fromBank = {{{4352, 13056}, {4352, 12544}, {5888, 12032},
                {6400, 10300}, {8000, 10300}, {8400, 9450}, {5800, 8800}, {5800, 7600}, {6000, 6240}}};
            ASSERT_NO_FATAL_FAILURE(walkLeg(game, "quest-bank-to-market", fromBank));
        } else {
            const std::array<Vec2f, 2> fromStart = {{{5800, 7600}, {6000, 6240}}};
            ASSERT_NO_FATAL_FAILURE(walkLeg(game, "quest-start-to-market", fromStart));
        }
        const std::array<Vec2f, 6> east = {{{8000, 6240}, {8000, 5500}, {10528, 5500},
            {12000, 5800}, {12508, 5800}, {12508, 6240}}};
        ASSERT_NO_FATAL_FAILURE(walkLeg(game, "quest-eastern-street", east));
    }
    ASSERT_NO_FATAL_FAILURE(journey_test::enterHouse(game, questHouse));
    ASSERT_NO_FATAL_FAILURE(journey_test::resident(game, 34));
}

inline void crossPlate(EngineController &game, int event, Vec2f arrival) {
    ASSERT_EQ(uCurrentlyLoadedLevelType, LEVEL_OUTDOOR);
    if ((pParty->pos.xy() - arrival).length() < 180) {
        journey_test::phase(fmt::format("crossed-plate-{}", event));
        return; // The preceding native route leg may already have stepped onto the active return plate.
    }
    const auto found = std::ranges::min_element(pOutdoor->faces, {}, [event](const BLVFace &face) {
        return face.eventId == event && (face.attributes & FACE_PRESSURE_PLATE) ?
            (face.boundingBox.center().xy() - pParty->pos.xy()).length() : std::numeric_limits<float>::max();
    });
    ASSERT_NE(found, pOutdoor->faces.end());
    ASSERT_EQ(found->eventId, event);
    const Vec2f center = found->boundingBox.center().xy();
    const Vec2f delta = pParty->pos.xy() - center;
    ASSERT_GT(delta.length(), 0);
    ASSERT_NO_FATAL_FAILURE(journey_test::walkTo(game, center + delta / delta.length() * 300, 55, arrival));
    bool arrived = (pParty->pos.xy() - arrival).length() < 180;
    if (!arrived)
        ASSERT_NO_FATAL_FAILURE(journey_test::facePoint(game, center));
    std::printf("Plate %d center=(%.0f,%.0f) height=(%.0f,%.0f) approach=(%.0f,%.0f,%.0f)\n",
        event, center.x, center.y, found->boundingBox.z1, found->boundingBox.z2,
        pParty->pos.x, pParty->pos.y, pParty->pos.z);
    float best = (pParty->pos.xy() - center).length();
    int stalled = 0;
    for (int frame = 0; frame < 180 && !arrived; ++frame) {
        if (frame == 20)
            journey_test::tap(game, keyboardActionMapping->keyFor(INPUT_ACTION_JUMP));
        if (std::abs(journey_test::headingError(center)) > 55)
            ASSERT_NO_FATAL_FAILURE(journey_test::facePoint(game, center));
        journey_test::tap(game, PlatformKey::KEY_UP, 3);
        if (frame % 30 == 0)
            std::printf("Plate frame %d position=(%.0f,%.0f,%.0f) radius=%d jump=%d water=%d\n",
                frame, pParty->pos.x, pParty->pos.y, pParty->pos.z, pParty->radius, pParty->jump_strength,
                pOutdoor->pTerrain.isWaterByPos(pParty->pos));
        ASSERT_NO_FATAL_FAILURE(requireOrdinaryWorld());
        if ((pParty->pos.xy() - arrival).length() < 180) {
            arrived = true;
            break;
        }
        const float distance = (pParty->pos.xy() - center).length();
        if (distance + 8 < best) {
            best = distance;
            stalled = 0;
        } else if (++stalled % 6 == 0) {
            if (stalled == 6) {
                for (const Actor &actor : pActors)
                    if (actor.CanAct() && (actor.pos.xy() - pParty->pos.xy()).length() < 400)
                        std::printf("Plate blocker actor=%d monster=%d position=(%.0f,%.0f,%.0f) ai=%d\n", actor.id,
                            std::to_underlying(actor.monsterInfo.id), actor.pos.x, actor.pos.y, actor.pos.z,
                            std::to_underlying(actor.aiState));
            }
            // Out01's lizardman peasants stand around the second gate's approach.
            const InputAction side = (stalled / 6) % 2 ? INPUT_ACTION_STRAFE_LEFT : INPUT_ACTION_STRAFE_RIGHT;
            journey_test::tap(game, keyboardActionMapping->keyFor(side), journey_test::sideStepFrames(8 + stalled / 3));
        }
    }
    if (!arrived) {
        journey_test::phase("blocked-plate-save");
        ASSERT_NO_FATAL_FAILURE(saveClassProfile(game, false));
    }
    ASSERT_TRUE(arrived) << "Authored plate " << event << " did not reach its native arrival. Party "
        << pParty->pos.x << "," << pParty->pos.y << "," << pParty->pos.z;

    journey_test::phase(fmt::format("crossed-plate-{}", event));
}

inline void templeDoor(EngineController &game, bool entering) {
    const auto &faces = entering ? pOutdoor->faces : pIndoor->faces;
    const auto found = std::ranges::min_element(faces, {}, [](const BLVFace &face) {
        return face.eventId == 501 && face.Clickable() && !(face.attributes & FACE_EVENT_IS_HINT) ?
            (face.boundingBox.center() - pParty->pos).length() : std::numeric_limits<float>::max();
    });
    ASSERT_NE(found, faces.end());
    ASSERT_EQ(found->eventId, 501);
    const size_t index = found - faces.begin();
    ASSERT_NO_FATAL_FAILURE(journey_test::facePoint(game, found->boundingBox.center().xy()));
    journey_test::tap(game, keyboardActionMapping->keyFor(INPUT_ACTION_CENTER_VIEW));
    journey_test::tap(game, PlatformKey::KEY_SPACE);
    if (current_screen_type == SCREEN_GAME) {
        game.pointMouseAtFace(index);
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick();
    }
    ASSERT_EQ(current_screen_type, SCREEN_INPUT_BLV);
    const auto destination = pMapTable->GetMapInfo(entering ? "d05.blv" : "out01.odm");
    auto *transition = dynamic_cast<GUIWindow_IndoorEntryExit *>(pDialogueWindow.get());
    ASSERT_NE(transition, nullptr);
    ASSERT_EQ(transition->destination().map(), destination);
    game.pressGuiButton("Transition_Yes");
    game.tick();
    for (int frame = 0; frame < 120; ++frame) {
        if (pGameLoadingUI_ProgressBar->IsActive())
            game.skipLoadingScreen();
        if (current_screen_type == SCREEN_NPC_DIALOGUE) {
            if (entering && speakingNpcId == 452 && !pParty->_questBits[static_cast<QuestBit>(403)]) {
                const size_t before = pParty->pCharacters.size();
                ASSERT_EQ(before, 4);
                const auto inventory = journey_test::inventoryReceipt(pParty->pCharacters.rosterAt(3));
                journey_test::topic(game, DIALOGUE_SCRIPTED_LINE_1);
                ASSERT_EQ(static_cast<GUIWindow_Dialogue *>(pDialogueWindow.get())->displayedDialogueType(), DIALOGUE_MM8_RECRUIT_OFFER);
                journey_test::topic(game, DIALOGUE_MM8_RECRUIT_JOIN);
                game.tick();
                ASSERT_EQ(pParty->pCharacters.size(), before + 1);
                EXPECT_EQ(pParty->pCharacters.rosterIdAt(before), 3);
                EXPECT_EQ(journey_test::inventoryReceipt(pParty->pCharacters[before]), inventory);
                EXPECT_TRUE(pParty->_questBits[static_cast<QuestBit>(403)]);
            }
            journey_test::closeToGame(game);
        }
        if (engine->_currentLoadedMapId == destination && current_screen_type == SCREEN_GAME &&
            !(engineFlags & ENGINE_SKIP_NEXT_USER_INPUT) && !bDialogueUI_InitializeActor_NPC_ID)
            break;
        game.tick();
    }
    ASSERT_EQ(engine->_currentLoadedMapId, destination);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
    ASSERT_NO_FATAL_FAILURE(requireOrdinaryWorld());
    journey_test::phase(entering ? "entered-temple" : "returned-from-temple");
}

} // namespace dungeon_journey_test
