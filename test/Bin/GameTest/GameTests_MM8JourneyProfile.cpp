#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <memory>
#include <numbers>
#include <string>
#include <string_view>
#include <vector>
#include <utility>

#include "Testing/Game/GameTest.h"
#include "MM8ProfileTestHelpers.h"
#include "OffscreenCaptureForTest.h"

#include "Application/GameConfig.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Evt/EvtProgram.h"
#include "Engine/Graphics/Indoor.h"
#include "Engine/Graphics/Outdoor.h"
#include "Engine/Graphics/Renderer/NullRenderer.h"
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
#include "GUI/UI/UIDialogue.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UISpell.h"
#include "Io/KeyboardActionMapping.h"
#include "Utility/Exception.h"
#include "Utility/Math/TrigLut.h"

namespace journey_test {

// Every state change in this journey is issued through ordinary input. Coordinates, face scripts, physical
// inventory owners and actor state are observations for steering/assertions, never replacement gameplay fixtures.
static void createJourneyHero(EngineController &game) {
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

static void phase(std::string_view name) {
    std::printf("MM8 journey phase: %.*s map=%d position=(%.0f,%.0f,%.0f) yaw=%d screen=%d\n",
        static_cast<int>(name.size()), name.data(), std::to_underlying(engine->_currentLoadedMapId),
        pParty->pos.x, pParty->pos.y, pParty->pos.z, pParty->_viewYaw, std::to_underlying(current_screen_type));
    std::fflush(stdout);
}

static void tap(EngineController &game, PlatformKey key, int frames = 1) {
    game.pressKey(key);
    game.tick(frames);
    game.releaseKey(key);
    game.tick();
}

static void closeToGame(EngineController &game) {
    for (int frame = 0; frame < 8 && current_screen_type != SCREEN_GAME; ++frame)
        tap(game, PlatformKey::KEY_ESCAPE);
    ASSERT_EQ(current_screen_type, SCREEN_GAME);
}

static void alive() {
    ASSERT_EQ(uGameState, GAME_STATE_PLAYING);
    ASSERT_TRUE(std::ranges::any_of(pParty->pCharacters, [](const Character &member) { return member.CanAct(); }));
}

static int headingError(Vec2f target) {
    const Vec2f delta = target - pParty->pos.xy();
    const int desired = TrigLUT.atan2(delta.x, delta.y);
    return ((desired - pParty->_viewYaw + 3072) & 2047) - 1024;
}

static void facePoint(EngineController &game, Vec2f target) {
    for (int step = 0; step < 80 && std::abs(headingError(target)) > 55; ++step)
        tap(game, headingError(target) > 0 ? PlatformKey::KEY_LEFT : PlatformKey::KEY_RIGHT);
    ASSERT_LE(std::abs(headingError(target)), 55);
}

static void walkTo(EngineController &game, Vec2f target, float tolerance = 100) {
    const MapId source = engine->_currentLoadedMapId;
    const int deaths = pParty->uNumDeaths;
    float bestDistance = (target - pParty->pos.xy()).length();
    int stalled = 0;
    for (int step = 0; step < 2400 && (target - pParty->pos.xy()).length() > tolerance; ++step) {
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
        tap(game, PlatformKey::KEY_UP, 3);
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
            tap(game, keyboardActionMapping->keyFor(side), 10 + stalled / 4);
        }
        if (stalled >= 120)
            throw Exception("Journey walking blocked: map={} party=({},{},{}) target=({},{}) distance={} before=({},{})",
                std::to_underlying(source), pParty->pos.x, pParty->pos.y, pParty->pos.z,
                target.x, target.y, distance, before.x, before.y);
    }
    ASSERT_LE((target - pParty->pos.xy()).length(), tolerance);
}

static void enterHouse(EngineController &game, HouseId house) {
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
    if (current_screen_type == SCREEN_GAME) {
        game.pointMouseAtFace(index);
        game.pressAndReleaseButton(BUTTON_LEFT);
        game.tick();
    }
    ASSERT_EQ(current_screen_type, SCREEN_HOUSE);
    ASSERT_NE(window_SpeakInHouse, nullptr);
    ASSERT_EQ(window_SpeakInHouse->houseId(), house);
}

static void resident(EngineController &game, int npc) {
    const auto found = std::ranges::find(houseNpcs, &pNPCStats->pNPCData[npc], &HouseNpcDesc::npc);
    ASSERT_NE(found, houseNpcs.end());
    if (currentHouseNpc == -1) {
        game.pressGuiButton(fmt::format("House_Npc{}", found - houseNpcs.begin()));
        game.tick();
    }
    ASSERT_EQ(houseNpcs[currentHouseNpc].npc, &pNPCStats->pNPCData[npc]);
}

static void topic(EngineController &game, DialogueId option) {
    ASSERT_NE(pDialogueWindow, nullptr);
    const auto button = std::ranges::find_if(pDialogueWindow->vButtons, [option](const GUIButton *candidate) {
        return candidate->msg_param == std::to_underlying(option);
    });
    ASSERT_NE(button, pDialogueWindow->vButtons.end());
    game.pressGuiButton((*button)->id);
    game.tick();
}

static void recruit(EngineController &game) {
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
    topic(game, DIALOGUE_SCRIPTED_LINE_3);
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

static std::vector<std::string> inventoryReceipt(const Character &member) {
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

static void equipStartingWeapon(EngineController &game) {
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

static void castClericSpell(EngineController &game) {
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

static void aimAtActor(EngineController &game, int target) {
    facePoint(game, pActors[target].pos.xy());
    const Vec3f aim = pActors[target].pos + Vec3f(0, 0, pActors[target].height / 2);
    const float horizontal = std::max(1.0f, (aim - pParty->pos).xy().length());
    const int pitch = std::clamp<int>(std::lround(std::atan2(aim.z - pParty->pos.z - pParty->eyeLevel, horizontal) *
        1024 / std::numbers::pi), -200, 200);
    for (int look = 0; look < 20 && std::abs(pParty->_viewPitch - pitch) > 32; ++look)
        tap(game, keyboardActionMapping->keyFor(pParty->_viewPitch < pitch ? INPUT_ACTION_LOOK_UP : INPUT_ACTION_LOOK_DOWN));
    game.pointMouseAtActor(target);
}

static void attackAuthoredHostile(EngineController &game, TestController &test, CommonTapeRecorder &tapes,
                                 CharacterTapeRecorder &charTapes) {
    phase("authored-combat");
    if (!pParty->hasActiveCharacter() || pParty->activeCharacterIndex() != 0)
        tap(game, PlatformKey::KEY_DIGIT_1);
    std::vector<std::pair<float, int>> candidates;
    for (Actor &actor : pActors) {
        const float distance = (actor.pos - pParty->pos).length();
        if (actor.CanAct() && actor.GetActorsRelation(nullptr) != HOSTILITY_FRIENDLY && distance < 2500 &&
            actor.pos.z > pParty->pos.z - 200)
            candidates.emplace_back(distance, actor.id);
    }
    std::ranges::sort(candidates);
    int target = -1;
    int attempts = 0;
    for (const auto &[distance, candidate] : candidates) {
        if (++attempts > 8)
            break;
        if (!pActors[candidate].CanAct())
            continue;
        try {
            aimAtActor(game, candidate);
        } catch (const Exception &) {
            continue; // A shoreline ridge or native bystander may occlude an otherwise nearby actor.
        }
        if (pActors[candidate].CanAct() && engine->PickMouseForTargeting().pid == Pid::actor(candidate)) {
            target = candidate;
            break;
        }
    }
    ASSERT_GE(target, 0) << "No nearby live hostile accepts an ordinary visible target pick";
    std::printf("Journey encounter: actor=%d position=(%.0f,%.0f,%.0f) hp=%d\n",
        target, pActors[target].pos.x, pActors[target].pos.y, pActors[target].pos.z, pActors[target].hp);
    const int initialHp = pActors[target].hp;
    ASSERT_TRUE(engine->config->settings.ShowHits.value());
    const std::string heroName = pParty->pCharacters[0].name;
    const std::string targetName = pActors[target].GetDisplayName();
    auto attackMessages = tapes.uiMessages();
    auto recovery = charTapes.isRecovering(0);
    auto status = tapes.statusBar();
    const auto hasHeroHit = [&] {
        for (int damage = 1; damage <= 1024; ++damage) {
            const auto hit = localization->format(LSTR_S_HITS_S_FOR_LU_DAMAGE, heroName, targetName, damage);
            const auto kill = localization->format(LSTR_S_INFLICTS_LU_POINTS_KILLING_S, heroName, damage, targetName);
            const auto shot = localization->format(LSTR_S_SHOOTS_S_FOR_LU_POINTS, heroName, targetName, damage);
            if (std::ranges::find(status, hit) != status.end() || std::ranges::find(status, kill) != status.end() ||
                std::ranges::find(status, shot) != status.end())
                return true;
        }
        return false;
    };
    test.startTaping();
    for (int step = 0; step < 600 && pActors[target].CanAct(); ++step) {
        ASSERT_NO_FATAL_FAILURE(alive());
        if (step > 0)
            aimAtActor(game, target);
        ASSERT_EQ(engine->PickMouseForTargeting().pid, Pid::actor(target));
        tap(game, PlatformKey::KEY_A);
        if (pActors[target].hp < initialHp && hasHeroHit())
            break;
    }
    EXPECT_CONTAINS(attackMessages.flatten(), UIMSG_Attack);
    EXPECT_CONTAINS(recovery, true);
    EXPECT_TRUE(hasHeroHit()); // Party-specific damage feedback separates this hit from authored faction combat.
    EXPECT_LT(pActors[target].hp, initialHp);
    tap(game, keyboardActionMapping->keyFor(INPUT_ACTION_CENTER_VIEW));
    phase("combat-hit");
}

static void sellStartingSpare(EngineController &game) {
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

static void walkAcrossPad(EngineController &game, bool outbound) {
    phase(outbound ? "walk-to-portal451" : "walk-to-portal452");
    const Vec2f approach = outbound ? Vec2f(10112, 4488) : Vec2f(-512, 5250);
    const Vec2f pad = outbound ? Vec2f(10112, 4864) : Vec2f(-512, 4896);
    const Vec2f arrival = outbound ? Vec2f(-480, 5432) : Vec2f(10123, 4488);
    walkTo(game, approach, 70);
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

static std::unique_ptr<MM8StagedSession> saved(std::string_view name) {
    auto result = mm8::readSessionFile(GameTitle::MM8, *mm8::startupSessionProfile(), name, engine->_mm8SessionResources->view());
    if (!result || result->fromBackup)
        throw Exception("Journey requires the valid primary {}", name);
    return std::move(result->session);
}

static void expectDurableParty(const Party &actual, const Party &expected) {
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
    EXPECT_TRUE(actual._questBits[static_cast<QuestBit>(402)]);
    EXPECT_TRUE(std::ranges::any_of(actual.pCharacters, [](const Character &member) {
        return static_cast<bool>(member.inventory.find(static_cast<ItemId>(617)));
    }));
}

static void expectLoaded(const MM8StagedSession &expected) {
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

GAME_TEST(MM8JourneyProfile, DISABLED_WriteProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    ASSERT_FALSE(engine->config->debug.NoDamage.value());
    ASSERT_FALSE(engine->config->debug.NoActors.value());
    ASSERT_FALSE(engine->config->debug.InfiniteGold.value());
    journey_test::createJourneyHero(game);
    ASSERT_EQ(pParty->uNumDeaths, 0);
    journey_test::phase("created");
    ASSERT_EQ(pParty->pCharacters[0].classType, CLASS_MM8_KNIGHT);
    ASSERT_EQ(engine->_currentLoadedMapId, pMapTable->GetMapInfo("out01.odm"));
    ASSERT_NO_FATAL_FAILURE(journey_test::equipStartingWeapon(game));
    ASSERT_NO_FATAL_FAILURE(journey_test::sellStartingSpare(game));
    ASSERT_NO_FATAL_FAILURE(journey_test::recruit(game));
    ASSERT_NO_FATAL_FAILURE(journey_test::castClericSpell(game));
    ASSERT_NO_FATAL_FAILURE(journey_test::walkAcrossPad(game, true));
    ASSERT_NO_FATAL_FAILURE(journey_test::attackAuthoredHostile(game, test, tapes, charTapes));
    ASSERT_NO_FATAL_FAILURE(journey_test::walkAcrossPad(game, false));
    game.tick(8); // Flush completed input before opening the ordinary Save menu.
    ASSERT_EQ(pParty->uNumDeaths, 0);
    saveClassProfile(game, true);
    const auto primary = journey_test::saved("save000.mm8");
    ASSERT_NO_FATAL_FAILURE(journey_test::expectLoaded(*primary));
    ASSERT_FALSE(ufs->exists("saves/quicksave0.mm8"));
    journey_test::phase("ordinary-save-written");
}

GAME_TEST(MM8JourneyProfile, DISABLED_ContinueProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto primaryBytes = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto primary = journey_test::saved("save000.mm8");
    loadClassProfile(game, "save000.mm8");
    ASSERT_NO_FATAL_FAILURE(journey_test::expectLoaded(*primary));
    journey_test::phase("fresh-load");
    const Vec3f before = pParty->pos;
    journey_test::tap(game, PlatformKey::KEY_UP, 4);
    EXPECT_GT((pParty->pos - before).xy().length(), 1);
    // A fresh process continues actual movement on the retained roster and timeline.
    ASSERT_NO_FATAL_FAILURE(journey_test::walkAcrossPad(game, true));
    ASSERT_NO_FATAL_FAILURE(journey_test::walkAcrossPad(game, false));
    game.tick(8);
    ASSERT_EQ(pParty->uNumDeaths, primary->party().uNumDeaths);
    journey_test::tap(game, PlatformKey::KEY_F5);
    for (int frame = 0; frame < 24 && !ufs->exists("saves/quicksave0.mm8"); ++frame)
        game.tick();
    ASSERT_TRUE(ufs->exists("saves/quicksave0.mm8"));
    const auto quick = journey_test::saved("quicksave0.mm8");
    ASSERT_NO_FATAL_FAILURE(journey_test::expectLoaded(*quick));
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primaryBytes.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
    journey_test::phase("continued-and-quicksaved");
}

GAME_TEST(MM8JourneyProfile, DISABLED_VerifyRetainedProfile) {
    ASSERT_TRUE(mm8::startupSessionProfile());
    const auto primaryBytes = Blob::copy(ufs->read("saves/save000.mm8"));
    const auto quickBytes = Blob::copy(ufs->read("saves/quicksave0.mm8"));
    const auto primary = journey_test::saved("save000.mm8");
    const auto quick = journey_test::saved("quicksave0.mm8");
    ASSERT_NO_FATAL_FAILURE(journey_test::expectDurableParty(quick->party(), primary->party()));
    loadClassProfile(game, "save000.mm8");
    ASSERT_NO_FATAL_FAILURE(journey_test::expectLoaded(*primary));
    loadClassProfile(game, "quicksave0.mm8");
    ASSERT_NO_FATAL_FAILURE(journey_test::expectLoaded(*quick));
    const int yaw = pParty->_viewYaw;
    journey_test::tap(game, PlatformKey::KEY_LEFT, 3);
    EXPECT_NE(pParty->_viewYaw, yaw);
    EXPECT_EQ(ufs->read("saves/save000.mm8").str(), primaryBytes.str());
    EXPECT_EQ(ufs->read("saves/quicksave0.mm8").str(), quickBytes.str());
    EXPECT_FALSE(ufs->exists("saves/quicksave1.mm8"));
    journey_test::phase("retained-primary-and-quick-verified");
}

GAME_TEST(MM8JourneyProfile, DISABLED_CaptureRecruitedInventory) {
    ASSERT_FALSE(window->isVisible());
    ASSERT_FALSE(window->grabsMouse());
    ASSERT_EQ(dynamic_cast<NullRenderer *>(render), nullptr);
    const char *stem = std::getenv("MM8_JOURNEY_CAPTURE_STEM");
    ASSERT_NE(stem, nullptr);
    const std::string path = std::string(stem) + "-recruited-inventory.png";
    ASSERT_TRUE(isOffscreenCapturePath(path.c_str()));
    journey_test::createJourneyHero(game);
    ASSERT_NO_FATAL_FAILURE(journey_test::recruit(game));
    ASSERT_NO_FATAL_FAILURE(journey_test::equipStartingWeapon(game));
    game.goToInventory(0);
    game.moveMouse({620, 460});
    game.tick();
    const auto frame = drawOffscreenGameFrame(game, true);
    ASSERT_EQ(frame.size(), Sizei(640, 480));
    writeOffscreenCapture(path.c_str(), frame);
}
